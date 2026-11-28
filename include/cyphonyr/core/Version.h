// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
// Keep in step with project(CyPhonyr VERSION ...) in CMakeLists.txt.
#define CYPHONYR_VERSION_MAJOR 0
#define CYPHONYR_VERSION_MINOR 1
#define CYPHONYR_VERSION_PATCH 1
#define CYPHONYR_VERSION_STRING "0.1.1"
namespace cyphonyr {
inline constexpr int versionMajor = CYPHONYR_VERSION_MAJOR;
inline constexpr int versionMinor = CYPHONYR_VERSION_MINOR;
inline constexpr int versionPatch = CYPHONYR_VERSION_PATCH;
inline constexpr const char* versionString = CYPHONYR_VERSION_STRING;
} // namespace cyphonyr
