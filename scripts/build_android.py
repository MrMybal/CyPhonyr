#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Cross-compile CyPhonyr for Android ARM64 (static libraries, no tests executed).

Requires the Android NDK (ANDROID_NDK_HOME or --ndk) and Ninja. CyDSP / CyAudioCore are
taken from sibling checkouts (--cydsp / --cyaudiocore) or from an installed prefix.
  python scripts/build_android.py --ndk C:/Android/Sdk/ndk/27.0.12077973
"""
import argparse
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import ROOT, find_cmake, run  # noqa: E402


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--ndk", default=os.environ.get("ANDROID_NDK_HOME") or os.environ.get("ANDROID_NDK_ROOT"))
    p.add_argument("--abi", default="arm64-v8a")
    p.add_argument("--platform", default="android-24")
    p.add_argument("--cydsp", default=str(ROOT.parents[1] / "CyDSP"))
    p.add_argument("--cyaudiocore", default=str(ROOT.parents[1] / "CyAudioCore"))
    p.add_argument("--prefix-path", help="installed Android CyDSP/CyAudioCore packages instead of sources")
    p.add_argument("--no-device", action="store_true", help="build CyPhonyr::Core only")
    args = p.parse_args()
    if not args.ndk or not Path(args.ndk).exists():
        sys.exit("Android NDK not found: pass --ndk or set ANDROID_NDK_HOME")
    ninja = shutil.which("ninja")
    if not ninja:
        sys.exit("ninja not found on PATH")
    cmake = find_cmake()
    build = ROOT / "build" / f"android-{args.abi}"
    cmd = [cmake, "-S", ROOT, "-B", build, "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja}",
           f"-DCMAKE_TOOLCHAIN_FILE={Path(args.ndk) / 'build/cmake/android.toolchain.cmake'}",
           f"-DANDROID_ABI={args.abi}", f"-DANDROID_PLATFORM={args.platform}", "-DCMAKE_BUILD_TYPE=Release",
           "-DCYPHONYR_BUILD_TESTS=OFF", "-DCYAUDIOCORE_BUILD_PLUGINS=OFF",
           f"-DCYPHONYR_BUILD_DEVICE={'OFF' if args.no_device else 'ON'}"]
    if args.prefix_path:
        cmd.append(f"-DCMAKE_PREFIX_PATH={args.prefix_path}")
    else:
        cmd += [f"-DCYPHONYR_CYDSP_SOURCE_DIR={args.cydsp}", f"-DCYPHONYR_CYAUDIOCORE_SOURCE_DIR={args.cyaudiocore}"]
    run(cmd, cwd=ROOT)
    run([cmake, "--build", build, "--parallel"], cwd=ROOT)
    print(f"Android {args.abi} static libraries in {build}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
