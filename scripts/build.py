#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Configure + build CyPhonyr with a CMake preset (optional CyInsightLib tracing).

Examples:
  python scripts/build.py                       # windows-x64-local / linux-x64-local
  python scripts/build.py --preset windows-x64 --prefix-path D:/sdk   # installed CyDSP/CyAudioCore
  python scripts/build.py --install             # + cmake --install into build/install
  python scripts/build.py --trace               # separate build tree; CyInsightLib may be fetched
"""
import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def visual_studio_root() -> Path | None:
    vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    if not vswhere.exists():
        return None
    out = subprocess.run([str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
                         capture_output=True, text=True, check=False).stdout.strip()
    return Path(out) if out else None


_MSVC_ENV: dict | None = None


def msvc_environment() -> dict:
    """The x64 developer environment (vcvars64) plus Visual Studio's LLVM and Ninja: what clang-cl
    needs when CMake drives it through Ninja instead of MSBuild."""
    global _MSVC_ENV
    if _MSVC_ENV is None:
        env = dict(os.environ)
        vs = visual_studio_root()
        if vs is None:
            sys.exit("Visual Studio not found (vswhere)")
        vcvars = vs / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
        out = subprocess.run(f'cmd /s /c ""{vcvars}" >nul && set"', capture_output=True, text=True, shell=True,
                             check=True)
        for line in out.stdout.splitlines():
            key, sep, value = line.partition("=")
            if sep:
                env[key] = value
        key = next((k for k in env if k.upper() == "PATH"), "PATH")
        extra = [vs / "VC" / "Tools" / "Llvm" / "x64" / "bin",
                 vs / "Common7" / "IDE" / "CommonExtensions" / "Microsoft" / "CMake" / "Ninja",
                 vs / "Common7" / "IDE" / "CommonExtensions" / "Microsoft" / "CMake" / "CMake" / "bin"]
        env[key] = os.pathsep.join([str(x) for x in extra if x.exists()] + [env.get(key, "")])
        _MSVC_ENV = env
    return _MSVC_ENV


def find_cmake() -> str:
    exe = shutil.which("cmake")
    if exe:
        return exe
    if platform.system() == "Windows":
        vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if vswhere.exists():
            out = subprocess.run([str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
                                 capture_output=True, text=True, check=False).stdout.strip()
            candidate = Path(out) / "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
            if candidate.exists():
                return str(candidate)
    sys.exit("cmake not found (install CMake >= 3.24 or Visual Studio 2022 with the CMake component)")


def run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def main() -> int:
    default = "windows-x64-local" if platform.system() == "Windows" else "linux-x64-local"
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--preset", default=default)
    p.add_argument("--config", default="Release")
    p.add_argument("--prefix-path", help="CMAKE_PREFIX_PATH for installed CyDSP / CyAudioCore packages")
    p.add_argument("--install", action="store_true", help="install into build/install")
    p.add_argument("--trace", action="store_true", help="enable CyInsightLib in a separate -trace build")
    p.add_argument("-D", dest="defines", action="append", default=[], help="extra -D cache entries")
    args = p.parse_args()
    cmake = find_cmake()
    suffix = "-trace" if args.trace else ""
    build_dir = ROOT / "build" / (args.preset + suffix)
    configure = [cmake, "--preset", args.preset, "-B", build_dir,
                 f"-DCYPHONYR_TRACE={'ON' if args.trace else 'OFF'}"]
    if args.prefix_path:
        configure.append(f"-DCMAKE_PREFIX_PATH={args.prefix_path}")
    configure += [f"-D{d}" for d in args.defines]
    run(configure, cwd=ROOT)
    run([cmake, "--build", build_dir, "--config", args.config, "--parallel"], cwd=ROOT)
    if args.install:
        run([cmake, "--install", build_dir, "--config", args.config, "--prefix", ROOT / "build" / ("install" + suffix)], cwd=ROOT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
