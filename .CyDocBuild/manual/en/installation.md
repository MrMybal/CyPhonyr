---
id: installation
title: Build and install
description: Configure dependencies, CMake targets and the installed package.
section: Manual
order: 1
revision: 3
parent: overview
---

## Requirements {#requirements}

Use CMake 3.24+, a C++20 compiler and Python 3 for helper scripts. Windows presets use Visual Studio 2022; Linux presets use Ninja. Core requires CySkalyr 0.12.0 or later (which brings CySokl 0.3.1) and CyDSP 0.4.7 or a later 0.4.x. Device adds CyAudioCore 0.2.1 or a later 0.2.x, Devices and Files only. Development uses CySkalyr 0.12.0, CySokl 0.3.1, CyDSP 0.4.7 and CyAudioCore 0.2.1. Windows x64 is validated with MSVC and clang-cl, Linux x64 with GCC 13 and Clang 18; Android arm64 builds with NDK r27.

## Build {#build}

~~~sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
~~~

After installing dependencies into a common prefix, build on Windows:

~~~sh
python scripts/build.py --preset windows-x64 --prefix-path /path/to/prefix --install
~~~

On Linux, use `linux-x64`. The prefix contains installed dependency packages (CySokl, CySkalyr, CyDSP, CyAudioCore), not their source trees. The script installs into `build/install`.

For dependency source checkouts at arbitrary locations:

~~~sh
python scripts/build.py --preset windows-x64 -D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore --install
~~~

The `windows-x64-local` and `linux-x64-local` presets expect CyDSP and CyAudioCore two directories above the CyPhonyr root, CySokl and CySkalyr next to it, and enable regression targets. To build Core alone, add `-D CYPHONYR_BUILD_DEVICE=OFF`.

## Consume the package {#consume}

~~~cmake
find_package(CyPhonyr 0.2 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
~~~

| Target | Content |
| --- | --- |
| `CyPhonyr::Core` | Engine and offline rendering; CySkalyr and CyDSP |
| `CyPhonyr::Device` | Hardware output and files; includes Core |
| `CyPhonyr::CyPhonyr` | Core and Device when built |

Point the consumer's `CMAKE_PREFIX_PATH` at the installation and at the CySkalyr and CySokl prefixes. CySkalyr's types appear in the API: link the same CySkalyr build (static or shared) as the rest of your process. Include `<cyphonyr/CyPhonyr.h>`. The installed reader is `share/CyPhonyr/Documentation/Documentation.html`; keep its entire directory together.

## Options and examples {#options}

`CYPHONYR_BUILD_EXAMPLES`, `CYPHONYR_BUILD_TESTS` and `CYPHONYR_BUILD_MEASUREMENTS` default to OFF. Examples are `LiveDevicePlayback`, `OfflineSpatialAndAcoustics`, `InteractiveMusicAndSnapshots` and `PhysicsImpactContactExciter`.

`CYPHONYR_ENABLE_CYKIVE`, `CYPHONYR_ENABLE_CYFOLD` and `CYPHONYR_ENABLE_CYPHYS` default to OFF. These skeleton bridges require matching packages and return `unsupported` for unimplemented operations. Use the native bank codec or your own interfaces today.

## Upgrading from 0.1 {#upgrade}

Version 0.2 adopts Cyngine's frame and units. Nothing is converted at the API: convert your values once where they enter your application.

| Topic | 0.1 | 0.2 |
| --- | --- | --- |
| Axes | +X forward, +Y left, +Z up, right-handed | +X forward, +Y right, +Z up, left-handed |
| Lengths, speeds | metres, m/s | centimetres, cm/s |
| Physics | N.s, N | kg.cm/s, kg.cm/s² (×100); `physics_impulse` RTPC ×100 |
| Types | `WorldPos`, `Vec3f`, `Quatf`, `yawRotation()` | `cyskalyr::DVec3`, `cyskalyr::Vec3`, `cyskalyr::Quat`, `Quat::fromAxisAngle()` |
| Banks | `.cybank` format 1 | format 2; format 1 is refused with `version_mismatch` |

Distances in configuration and content are 100 times larger: attenuation defaults to 100–20,000 cm, `neuralDistance` 4,000 cm, `hoaDistance` 6,000 cm, `speedOfSound` 34,300 cm/s. `AcousticRoomInfo::volume` (cm³), `AcousticRoomInfo::surfaceArea` (cm²) and `AcousticPortalDesc::length` (cm) replace the members named after metres. Initialize `ListenerState` and `EmitterState` with designated initializers. Rebuild every bank with 0.2. With the same seed, Random cue nodes pick a different sequence than 0.1.
