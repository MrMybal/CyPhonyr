# Toolchains

CyPhonyr uses the platform toolchains directly; no custom toolchain file is required.

* Android ARM64: the NDK file `$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake`
  (preset `android-arm64`, or `python scripts/build_android.py --ndk <path>`).
* Windows ARM64 / x86, Linux, macOS: native CMake generators (see `CMakePresets.json`).

Never add global ISA flags (`-march=native`, `/arch:AVX2`, fast-math): CyDSP selects SIMD
kernels per translation unit at run time.
