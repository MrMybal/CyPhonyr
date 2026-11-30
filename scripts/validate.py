#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Full CyPhonyr validation (offline, no sound card, no network):

  0. resolve the CySkalyr + CySokl packages (scripts/deps.py: static or --shared, never mixed)
  1. configure + build (tests, measurements, examples) and count CyPhonyr warnings
  2. run every CTest regression (Contracts ... RealtimeAllocationRegression)
  3. optional CPU measurements (--measure)
  4. cmake --install into build/install[-<variant>], check that no plugin / MIDI-DAW target is exported
  5. build + run an external consumer with find_package(CyPhonyr CONFIG REQUIRED)
  6. write build/validation.json
"""
import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import ROOT, find_cmake  # noqa: E402
from deps import commits, prefixes, runtime_dirs  # noqa: E402


def run(cmd, log=None, check=True, env=None):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    proc = subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True, errors="replace",
                          env=env)
    out = proc.stdout + proc.stderr
    if log:
        Path(log).write_text(out, encoding="utf-8")
    if check and proc.returncode != 0:
        print(out[-6000:])
        sys.exit(f"command failed ({proc.returncode})")
    return proc.returncode, out


def main() -> int:
    default = "windows-x64-local" if platform.system() == "Windows" else "linux-x64-local"
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--preset", default=default)
    p.add_argument("--config", default="Release")
    p.add_argument("--measure", action="store_true", help="also run cyphonyr_measurements")
    p.add_argument("--fresh", action="store_true", help="delete the build directory first")
    p.add_argument("--shared", action="store_true", help="link the shared CySkalyr / CySokl packages")
    args = p.parse_args()
    cmake = find_cmake()
    ctest = str(Path(cmake).with_name("ctest" + (".exe" if platform.system() == "Windows" else "")))
    # Each dependency variant gets its own build tree: a cached CySkalyr_DIR never goes stale.
    variant = "" if (args.config == "Release" and not args.shared) else \
        "-" + args.config.lower() + ("-shared" if args.shared else "")
    build = ROOT / "build" / (args.preset + variant)
    logs = ROOT / "build" / ("logs" + variant)
    logs.mkdir(parents=True, exist_ok=True)
    if args.fresh and build.exists():
        shutil.rmtree(build)
    report = {"preset": args.preset, "config": args.config, "shared": args.shared,
              "started": time.strftime("%Y-%m-%dT%H:%M:%S")}

    deps = prefixes(args.config, args.shared)
    report["dependency_commits"] = commits()  # CySkalyr and CySokl are built from these commits
    report["cyskalyr_prefixes"] = [str(d) for d in deps]
    prefix_path = ";".join(d.as_posix() for d in deps)
    run_env = dict(os.environ)
    if platform.system() == "Windows":
        run_env["PATH"] = os.pathsep.join([*(str(d) for d in runtime_dirs(deps)), run_env.get("PATH", "")])
    run([cmake, "--preset", args.preset, "-B", build, f"-DCMAKE_PREFIX_PATH={prefix_path}"], logs / "configure.log")
    _, out = run([cmake, "--build", build, "--config", args.config, "--parallel"], logs / "build.log")
    own = [l for l in out.splitlines() if re.search(r"warning", l, re.I) and "_deps" not in l
           and ("CyPhonyr" in l or "cyphonyr" in l) and "warning(s)" not in l]
    report["cyphonyr_warnings"] = len(own)
    for l in own[:20]:
        print("WARNING:", l)

    code, out = run([ctest, "--test-dir", build, "-C", args.config, "--output-on-failure"], logs / "ctest.log", check=False)
    m = re.search(r"(\d+)% tests passed, (\d+) tests failed out of (\d+)", out)
    report["tests"] = {"passed_percent": int(m.group(1)) if m else 0, "failed": int(m.group(2)) if m else -1,
                       "total": int(m.group(3)) if m else 0}
    print(out[-1500:])

    if args.measure:
        exe = build / args.config / "cyphonyr_measurements.exe" if platform.system() == "Windows" else build / "cyphonyr_measurements"
        _, out = run([exe], logs / "measurements.log", env=run_env)
        report["measurements"] = [dict(re.findall(r'(\w+)=("[^"]*"|\S+)', l)) for l in out.splitlines() if l.startswith("MEASURE")]
        print("\n".join(l for l in out.splitlines() if not l.startswith("MEASURE")))

    prefix = ROOT / "build" / ("install" + variant)
    if prefix.exists():
        shutil.rmtree(prefix)
    run([cmake, "--install", build, "--config", args.config, "--prefix", prefix], logs / "install.log")
    targets = (prefix / "lib/cmake/CyPhonyr/CyPhonyrTargets.cmake").read_text(encoding="utf-8")
    forbidden = [t for t in ("CyAudioCore::Plugins", "PluginWorker", "CyKive::", "CyFold::", "Cyphys::") if t in targets]
    report["install"] = {"prefix": str(prefix), "forbidden_dependencies": forbidden,
                         "plugin_library_installed": any(prefix.glob("lib/*Plugins*"))}

    consumer = ROOT / "build" / ("consumer" + variant)
    if consumer.exists():
        shutil.rmtree(consumer)
    gen = ["-G", "Visual Studio 17 2022", "-A", "x64"] if platform.system() == "Windows" else []
    run([cmake, "-S", ROOT / "tests/consumer", "-B", consumer, *gen, f"-DCMAKE_PREFIX_PATH={prefix.as_posix()};{prefix_path}",
         f"-DCMAKE_BUILD_TYPE={args.config}"], logs / "consumer-configure.log")
    run([cmake, "--build", consumer, "--config", args.config], logs / "consumer-build.log")
    exe = consumer / args.config / "cyphonyr_consumer.exe" if platform.system() == "Windows" else consumer / "cyphonyr_consumer"
    code, out = run([exe], logs / "consumer-run.log", check=False, env=run_env)
    report["consumer"] = {"exit": code, "output": out.strip()}
    print(out.strip())

    ok = (report["cyphonyr_warnings"] == 0 and report["tests"]["failed"] == 0 and not forbidden
          and not report["install"]["plugin_library_installed"] and code == 0)
    report["result"] = "PASS" if ok else "FAIL"
    (ROOT / "build" / f"validation{variant}.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"\nvalidation {report['result']} -> build/validation{variant}.json")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
