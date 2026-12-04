#!/usr/bin/env python3
# Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
"""Builds the CySkalyr + CySokl packages CyPhonyr is configured against, from their LAST COMMIT.

  python scripts/deps.py [--config Debug] [--shared] [--asan] [--toolchain clang-cl]
  -> prints the CMAKE_PREFIX_PATH (CySkalyr prefix;CySokl prefix)

- Sources: `git archive HEAD` of the sibling checkouts (CYSKALYR_SOURCE_DIR / CYSOKL_SOURCE_DIR,
  default ../CySkalyr and ../CySokl), extracted into build/deps/src/<name>-<commit>. Uncommitted
  work in those checkouts is never built, and their own build/ prefixes are never read (another
  task may be rewriting them).
- Builds and installs go to build/deps/<host>-<toolchain>-<config>[-shared][-asan]/ of THIS
  repository; a variant is rebuilt only when the commit or the options change.
- CYSKALYR_PREFIX and CYSOKL_PREFIX (both set): installed packages used as they are instead.
- A shared CySkalyr always goes with a shared CySokl, a static one with a static CySokl.

Toolchains: msvc (Windows default), clang-cl (Windows), gcc (Linux default), clang (Linux),
android (NDK, arm64-v8a, API 24; found through ANDROID_NDK_HOME / ANDROID_NDK_ROOT or the newest
<sdk>/ndk/* of ANDROID_HOME / ANDROID_SDK_ROOT / %LOCALAPPDATA%/Android/Sdk).
"""
import argparse
import os
import platform
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import ROOT, find_cmake, msvc_environment  # noqa: E402

REQUIRED = {"CySokl": (0, 3, 1), "CySkalyr": (0, 12, 0)}
WINDOWS = platform.system() == "Windows"
ANDROID_ABI, ANDROID_API = "arm64-v8a", "android-24"


def package_version(prefix: Path, name: str):
    for version_file in prefix.rglob(f"{name}ConfigVersion.cmake"):
        for line in version_file.read_text(encoding="utf-8").splitlines():
            if line.strip().startswith('set(PACKAGE_VERSION "'):
                return tuple(int(x) for x in line.split('"')[1].split("."))
    return None


def usable(prefix: Path, name: str) -> bool:
    version = package_version(prefix, name) if prefix.exists() else None
    return version is not None and version[0] == REQUIRED[name][0] and version[:3] >= REQUIRED[name]


def source_dir(name: str) -> Path:
    env = os.environ.get(f"{name.upper()}_SOURCE_DIR")
    path = Path(env) if env else ROOT.parent / name
    if not (path / ".git").exists():
        sys.exit(f"error: no {name} git checkout in {path} (set {name.upper()}_SOURCE_DIR)")
    return path.resolve()


def git(repo: Path, *args: str) -> str:
    proc = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        sys.exit(f"error: git {' '.join(args)} failed in {repo}: {proc.stderr.strip()}")
    return proc.stdout.strip()


def committed_sources(name: str) -> tuple[str, Path]:
    """The last commit of the checkout, exported once into build/deps/src/<name>-<commit>."""
    repo = source_dir(name)
    commit = git(repo, "rev-parse", "HEAD")
    dest = ROOT / "build" / "deps" / "src" / f"{name.lower()}-{commit[:12]}"
    if not (dest / "CMakeLists.txt").exists():
        tmp = dest.with_name(dest.name + ".tmp")
        shutil.rmtree(tmp, ignore_errors=True)
        tmp.mkdir(parents=True)
        archive = tmp.with_suffix(".tar")
        git(repo, "archive", "--format=tar", "-o", str(archive), commit)
        with tarfile.open(archive) as tar:  # our own repository, exported by git
            if hasattr(tarfile, "data_filter"):
                tar.extractall(tmp, filter="data")
            else:
                tar.extractall(tmp)
        archive.unlink()
        shutil.rmtree(dest, ignore_errors=True)
        tmp.rename(dest)
    return commit, dest


def find_ndk() -> Path:
    for candidate in (os.environ.get("ANDROID_NDK_HOME"), os.environ.get("ANDROID_NDK_ROOT")):
        if candidate and (Path(candidate) / "build/cmake/android.toolchain.cmake").exists():
            return Path(candidate)
    sdks = [os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT")]
    if os.environ.get("LOCALAPPDATA"):
        sdks.append(str(Path(os.environ["LOCALAPPDATA"]) / "Android" / "Sdk"))
    for sdk in filter(None, sdks):
        ndk = Path(sdk) / "ndk"
        if ndk.is_dir():
            versions = sorted((p for p in ndk.iterdir() if (p / "build/cmake/android.toolchain.cmake").exists()),
                              key=lambda p: [int(x) if x.isdigit() else 0 for x in p.name.split(".")])
            if versions:
                return versions[-1]
    sys.exit("error: Android NDK not found (set ANDROID_NDK_HOME)")


def default_toolchain() -> str:
    return "msvc" if WINDOWS else "gcc"


def toolchain_environment(toolchain: str) -> dict:
    """Environment the toolchain's CMake / compiler must run in (vcvars64 for clang-cl)."""
    return msvc_environment() if toolchain == "clang-cl" else dict(os.environ)


def generator_args(toolchain: str, config: str) -> list[str]:
    """CMake configure arguments selecting the compiler of a toolchain."""
    if toolchain == "msvc":
        return ["-G", "Visual Studio 17 2022", "-A", "x64"]
    if toolchain == "clang-cl":  # Ninja + clang-cl inside vcvars64 (MSBuild's ClangCL toolset is optional)
        return ["-G", "Ninja", "-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl",
                f"-DCMAKE_BUILD_TYPE={config}"]
    ninja = ["-G", "Ninja"] if shutil.which("ninja") else []
    if toolchain == "android":
        ndk = find_ndk()
        return ninja + [f"-DCMAKE_TOOLCHAIN_FILE={(ndk / 'build/cmake/android.toolchain.cmake').as_posix()}",
                        f"-DANDROID_ABI={ANDROID_ABI}", f"-DANDROID_PLATFORM={ANDROID_API}",
                        f"-DCMAKE_BUILD_TYPE={config}"]
    compiler = {"gcc": "g++", "clang": "clang++"}[toolchain]
    return ninja + [f"-DCMAKE_CXX_COMPILER={compiler}", f"-DCMAKE_BUILD_TYPE={config}"]


def build_variant(name: str, commit: str, source: Path, variant: Path, config: str, shared: bool, asan: bool,
                  toolchain: str, prefix_path: list[Path]) -> Path:
    prefix = variant / "prefix"
    stamp = variant / "commit.txt"
    stamp_value = "|".join([commit, config, str(shared), str(asan), toolchain, *(str(p) for p in prefix_path)])
    if stamp.exists() and stamp.read_text(encoding="utf-8").strip() == stamp_value and usable(prefix, name):
        return prefix
    print(f"-- building {name} {commit[:12]} ({toolchain} {config}{' shared' if shared else ''}"
          f"{' asan' if asan else ''}) into {variant.relative_to(ROOT).as_posix()}", file=sys.stderr, flush=True)
    for stale in (variant / "build", prefix):
        shutil.rmtree(stale, ignore_errors=True)
    upper = name.upper()
    cmake = find_cmake()
    cmd = [cmake, "-S", source, "-B", variant / "build", *generator_args(toolchain, config),
           f"-D{upper}_BUILD_TESTS=OFF", f"-D{upper}_BUILD_EXAMPLES=OFF", f"-D{upper}_BUILD_MEASUREMENTS=OFF",
           f"-D{upper}_INSTALL=ON", f"-D{upper}_BUILD_SHARED={'ON' if shared else 'OFF'}",
           f"-D{upper}_SANITIZE_ADDRESS={'ON' if asan else 'OFF'}"]
    if prefix_path:
        cmd.append("-DCMAKE_PREFIX_PATH=" + ";".join(p.as_posix() for p in prefix_path))
        cmd.append("-DCMAKE_FIND_ROOT_PATH=" + ";".join(p.as_posix() for p in prefix_path))  # Android sysroot
    env = toolchain_environment(toolchain)
    for step in (cmd, [cmake, "--build", variant / "build", "--config", config, "--parallel"],
                 [cmake, "--install", variant / "build", "--config", config, "--prefix", prefix]):
        proc = subprocess.run([str(c) for c in step], capture_output=True, text=True, errors="replace", env=env)
        if proc.returncode != 0:
            print((proc.stdout + proc.stderr)[-6000:], file=sys.stderr)
            sys.exit(f"error: building {name} failed ({proc.returncode})")
    if not usable(prefix, name):
        sys.exit(f"error: {name} built into {prefix} but no usable package was installed")
    stamp.write_text(stamp_value, encoding="utf-8")
    return prefix


def prefixes(config: str = "Release", shared: bool = False, asan: bool = False, toolchain: str | None = None) -> list[Path]:
    """[CySkalyr prefix, CySokl prefix] matching the configuration, built from the last commits."""
    explicit = [os.environ.get("CYSKALYR_PREFIX"), os.environ.get("CYSOKL_PREFIX")]
    if all(explicit):
        found = [Path(p).resolve() for p in explicit]
        for prefix, name in zip(found, ("CySkalyr", "CySokl")):
            if not usable(prefix, name):
                sys.exit(f"error: no {name} {'.'.join(map(str, REQUIRED[name]))} package in {prefix}")
        return found
    toolchain = toolchain or default_toolchain()
    host = "android" if toolchain == "android" else ("windows" if WINDOWS else "linux")
    tag = "-".join([host, toolchain, config.lower()] + (["shared"] if shared else []) + (["asan"] if asan else []))
    base = ROOT / "build" / "deps" / tag
    sokl_commit, sokl_src = committed_sources("CySokl")
    skalyr_commit, skalyr_src = committed_sources("CySkalyr")
    cysokl = build_variant("CySokl", sokl_commit, sokl_src, base / "cysokl", config, shared, asan, toolchain, [])
    cyskalyr = build_variant("CySkalyr", skalyr_commit, skalyr_src, base / "cyskalyr", config, shared, asan,
                             toolchain, [cysokl])
    return [cyskalyr, cysokl]


def commits() -> dict[str, str]:
    return {name: git(source_dir(name), "rev-parse", "HEAD") for name in ("CySkalyr", "CySokl")}


def runtime_dirs(found: list[Path]) -> list[Path]:
    """Directories holding the shared libraries a process must find at run time (Windows PATH)."""
    return [p / "bin" for p in found if (p / "bin").exists()]


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--config", default="Release")
    p.add_argument("--shared", action="store_true")
    p.add_argument("--asan", action="store_true")
    p.add_argument("--toolchain", choices=["msvc", "clang-cl", "gcc", "clang", "android"])
    args = p.parse_args()
    print(";".join(q.as_posix() for q in prefixes(args.config, args.shared, args.asan, args.toolchain)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
