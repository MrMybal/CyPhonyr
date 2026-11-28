#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Configure + build CyPhonyr with a CMake preset (no download, no global flags).

Examples:
  python scripts/build.py                       # windows-x64-local / linux-x64-local
  python scripts/build.py --preset windows-x64 --prefix-path D:/sdk   # installed CyDSP/CyAudioCore
  python scripts/build.py --install             # + cmake --install into build/install
"""
import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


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
    p.add_argument("-D", dest="defines", action="append", default=[], help="extra -D cache entries")
    args = p.parse_args()
    cmake = find_cmake()
    configure = [cmake, "--preset", args.preset]
    if args.prefix_path:
        configure.append(f"-DCMAKE_PREFIX_PATH={args.prefix_path}")
    configure += [f"-D{d}" for d in args.defines]
    run(configure, cwd=ROOT)
    build_dir = ROOT / "build" / args.preset
    run([cmake, "--build", build_dir, "--config", args.config, "--parallel"], cwd=ROOT)
    if args.install:
        run([cmake, "--install", build_dir, "--config", args.config, "--prefix", ROOT / "build" / "install"], cwd=ROOT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
