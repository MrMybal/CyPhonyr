#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Full CyPhonyr validation (offline audio, no sound card):
The optional --trace mode may fetch CyInsightLib during its first configuration.

  0. build the CySkalyr + CySokl packages from their last commit (scripts/deps.py: static or
     --shared, never mixed; instrumented too with --asan)
  1. configure + build (tests, measurements, examples) and count CyPhonyr warnings
  2. run every CTest regression (Contracts ... RealtimeAllocationRegression); Android is
     cross-compiled and linked only
  3. optional CPU measurements (--measure)
  4. cmake --install into build/install[-<variant>], check that no plugin / MIDI-DAW target is exported
  5. build + run an external consumer with find_package(CyPhonyr CONFIG REQUIRED)
  6. write build/validation[-<variant>].json

Toolchains: msvc, clang-cl (Windows), gcc, clang (Linux), android (NDK arm64-v8a, from Windows
or Linux). --asan: AddressSanitizer, plus UndefinedBehaviorSanitizer except with msvc (cl has
none); every library of the process is instrumented, and the first report fails the test.
Sanitized builds skip the install and the consumer (the instrumented archives need the
sanitizer runtime at link time).

  python scripts/validate.py                                  # msvc / gcc, Release, static
  python scripts/validate.py --config Debug --shared
  python scripts/validate.py --toolchain clang-cl --config RelWithDebInfo --asan
  python scripts/validate.py --toolchain android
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
from deps import commits, default_toolchain, generator_args, prefixes, runtime_dirs, toolchain_environment  # noqa: E402

WINDOWS = platform.system() == "Windows"


BUILD_ENV: dict | None = None  # environment of every configure / build step (vcvars64 for clang-cl)


def run(cmd, log=None, check=True, env=None):
    env = env if env is not None else BUILD_ENV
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


def cached_compiler(build: Path) -> Path | None:
    """The C++ compiler CMake selected (the Visual Studio generators do not cache it)."""
    for info in sorted(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")):
        for line in info.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith('set(CMAKE_CXX_COMPILER "'):
                return Path(line.split('"')[1])
    return None


def sanitizer_runtime_dirs(build: Path) -> list[Path]:
    """Windows: folders holding the dynamic ASan runtime of the compiler that built `build`."""
    compiler = cached_compiler(build)
    if compiler is None:
        return []
    found = [compiler.parent] if any(compiler.parent.glob("clang_rt.asan*_dynamic-x86_64.dll")) else []
    found += [d for d in compiler.parent.parent.glob("lib/clang/*/lib/windows")
              if any(d.glob("clang_rt.asan_dynamic-x86_64.dll"))]
    return found


def executable(build: Path, config: str, name: str) -> Path:
    multi = build / config / f"{name}.exe"  # Visual Studio generators put each configuration apart
    return multi if multi.exists() else (build / f"{name}.exe" if WINDOWS else build / name)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--toolchain", choices=["msvc", "clang-cl", "gcc", "clang", "android"], default=default_toolchain())
    p.add_argument("--config", default="Release")
    p.add_argument("--shared", action="store_true", help="link the shared CySkalyr / CySokl packages")
    p.add_argument("--asan", action="store_true", help="AddressSanitizer (+ UBSan except with msvc)")
    p.add_argument("--measure", action="store_true", help="also run cyphonyr_measurements")
    p.add_argument("--trace", action="store_true", help="validate CyInsightLib tracing and installed runtime")
    p.add_argument("--fresh", action="store_true", help="delete the build directory first")
    args = p.parse_args()
    global BUILD_ENV
    BUILD_ENV = toolchain_environment(args.toolchain)
    android = args.toolchain == "android"
    cmake = find_cmake()
    ctest = str(Path(cmake).with_name("ctest" + (".exe" if WINDOWS else "")))
    preset = "windows-x64-local" if WINDOWS else "linux-x64-local"
    # Each variant gets its own build tree: a cached CySkalyr_DIR or compiler never goes stale.
    parts = [args.toolchain] if args.toolchain != default_toolchain() else []
    parts += [args.config.lower()] if args.config != "Release" else []
    parts += ["shared"] if args.shared else []
    parts += ["asan"] if args.asan else []
    parts += ["trace"] if args.trace else []
    variant = "".join("-" + x for x in parts)
    build = ROOT / "build" / (("android-arm64" + variant.replace("-android", "")) if android else preset + variant)
    if not WINDOWS:  # build/ may be shared with a Windows checkout (WSL): keep logs and prefixes apart
        variant = "-linux" + variant
    logs = ROOT / "build" / ("logs" + variant)
    logs.mkdir(parents=True, exist_ok=True)
    if args.fresh and build.exists():
        shutil.rmtree(build)
    report = {"toolchain": args.toolchain, "config": args.config, "shared": args.shared, "asan": args.asan,
              "trace": args.trace,
              "started": time.strftime("%Y-%m-%dT%H:%M:%S")}

    deps = prefixes(args.config, args.shared, args.asan, args.toolchain)
    report["dependency_commits"] = commits()  # CySkalyr and CySokl are built from these commits
    report["cyskalyr_prefixes"] = [str(d) for d in deps]
    prefix_path = ";".join(d.as_posix() for d in deps)

    sources = ROOT.parent.parent
    if args.toolchain in ("android", "clang-cl"):  # Ninja toolchains: the local preset's settings, spelled out
        configure = [cmake, "-S", ROOT, "-B", build, *generator_args(args.toolchain, args.config),
                     f"-DCYPHONYR_CYDSP_SOURCE_DIR={(sources / 'CyDSP').as_posix()}",
                     f"-DCYPHONYR_CYAUDIOCORE_SOURCE_DIR={(sources / 'CyAudioCore').as_posix()}",
                     "-DCYAUDIOCORE_BUILD_PLUGINS=OFF", "-DCYPHONYR_BUILD_TESTS=ON", "-DCYPHONYR_BUILD_EXAMPLES=ON",
                     "-DCYPHONYR_BUILD_MEASUREMENTS=ON"]
        if android:
            configure.append(f"-DCMAKE_FIND_ROOT_PATH={prefix_path}")
    else:
        configure = [cmake, "--preset", preset, "-B", build, f"-DCMAKE_BUILD_TYPE={args.config}"]
        if args.toolchain in ("gcc", "clang"):
            configure.append("-DCMAKE_CXX_COMPILER=" + ("clang++" if args.toolchain == "clang" else "g++"))
    configure += [f"-DCMAKE_PREFIX_PATH={prefix_path}", f"-DCYPHONYR_SANITIZE_ADDRESS={'ON' if args.asan else 'OFF'}"]
    configure += [f"-DCYPHONYR_TRACE={'ON' if args.trace else 'OFF'}"]
    run(configure, logs / "configure.log")
    _, out = run([cmake, "--build", build, "--config", args.config, "--parallel"], logs / "build.log")
    own = [l for l in out.splitlines() if re.search(r"warning", l, re.I) and "_deps" not in l
           and ("CyPhonyr" in l or "cyphonyr" in l) and "warning(s)" not in l]
    report["cyphonyr_warnings"] = len(own)
    for l in own[:20]:
        print("WARNING:", l)

    run_env = dict(BUILD_ENV)
    if WINDOWS:
        extra = runtime_dirs(deps) + (sanitizer_runtime_dirs(build) if args.asan else [])
        if args.trace:
            extra.append(executable(build, args.config, "TraceCapture").parent)
        run_env["PATH"] = os.pathsep.join([*(str(d) for d in extra), run_env.get("PATH", "")])
    if args.asan:
        run_env["ASAN_OPTIONS"] = "detect_leaks=" + ("0" if WINDOWS else "1") + ":abort_on_error=1"
        run_env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=1"

    if android:
        # Cross-compiled: every test and example is compiled AND linked for arm64-v8a, none runs here.
        built = sorted(x.name for x in build.iterdir() if x.is_file() and os.access(x, os.X_OK)
                       and (x.name.endswith("Regression") or x.name in ("Contracts", "CySkalyrLink")))
        report["tests"] = {"passed_percent": 0, "failed": 0, "total": 0, "linked_not_run": built}
        print("cross-compiled tests (not run):", ", ".join(built))
    else:
        code, out = run([ctest, "--test-dir", build, "-C", args.config, "--output-on-failure"], logs / "ctest.log",
                        check=False, env=run_env)
        m = re.search(r"(\d+)% tests passed, (\d+) tests failed out of (\d+)", out)
        report["tests"] = {"passed_percent": int(m.group(1)) if m else 0, "failed": int(m.group(2)) if m else -1,
                           "total": int(m.group(3)) if m else 0}
        print(out[-1500:])

    if args.measure and not android:
        _, out = run([executable(build, args.config, "cyphonyr_measurements")], logs / "measurements.log", env=run_env)
        report["measurements"] = [dict(re.findall(r'(\w+)=("[^"]*"|\S+)', l)) for l in out.splitlines() if l.startswith("MEASURE")]
        print("\n".join(l for l in out.splitlines() if not l.startswith("MEASURE")))

    forbidden, code = [], 0
    if args.asan:
        report["install"] = report["consumer"] = "skipped (sanitized build)"
    else:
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
        if android:
            gen = [*generator_args("android", args.config), f"-DCMAKE_FIND_ROOT_PATH={prefix.as_posix()};{prefix_path}"]
        elif WINDOWS:
            gen = generator_args(args.toolchain, args.config)
        else:
            gen = ["-DCMAKE_CXX_COMPILER=" + ("clang++" if args.toolchain == "clang" else "g++")]
        run([cmake, "-S", ROOT / "tests/consumer", "-B", consumer, *gen,
             f"-DCMAKE_PREFIX_PATH={prefix.as_posix()};{prefix_path}", f"-DCMAKE_BUILD_TYPE={args.config}"],
            logs / "consumer-configure.log")
        run([cmake, "--build", consumer, "--config", args.config], logs / "consumer-build.log")
        if android:
            report["consumer"] = {"exit": 0, "output": "cross-compiled and linked (not run)"}
        else:
            code, out = run([executable(consumer, args.config, "cyphonyr_consumer")], logs / "consumer-run.log",
                            check=False, env=run_env)
            report["consumer"] = {"exit": code, "output": out.strip()}
            print(out.strip())

    ok = (report["cyphonyr_warnings"] == 0 and report["tests"]["failed"] == 0 and not forbidden
          and (args.asan or not report["install"]["plugin_library_installed"]) and code == 0
          and (android or report["tests"]["total"] > 0))
    report["result"] = "PASS" if ok else "FAIL"
    (ROOT / "build" / f"validation{variant}.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"\nvalidation {report['result']} -> build/validation{variant}.json")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
