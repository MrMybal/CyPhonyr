---
id: installation
title: Build and install
description: Configure dependencies, CMake targets and the installed package.
section: Manual
order: 1
revision: 1
parent: overview
---

## Requirements {#requirements}

Use CMake 3.24+, a C++20 compiler and Python 3 for helper scripts. Windows presets use Visual Studio 2022; Linux presets use Ninja. Core requires CyDSP 0.4.x. Device adds CyAudioCore 0.2.x, Devices and Files only. Development uses CyDSP 0.4.6 and CyAudioCore 0.2.0.

## Build {#build}

~~~sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
~~~

After installing dependencies into a common prefix, build on Windows:

~~~sh
python scripts/build.py --preset windows-x64 --prefix-path /path/to/prefix --install
~~~

On Linux, use `linux-x64`. The prefix contains installed dependency packages, not their source trees. The script installs into `build/install`.

For dependency source checkouts at arbitrary locations:

~~~sh
python scripts/build.py --preset windows-x64 -D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore --install
~~~

The `windows-x64-local` and `linux-x64-local` presets expect CyDSP and CyAudioCore two directories above the CyPhonyr root and enable regression targets. To build Core alone, add `-D CYPHONYR_BUILD_DEVICE=OFF`.

## Consume the package {#consume}

~~~cmake
find_package(CyPhonyr 0.1 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
~~~

| Target | Content |
| --- | --- |
| `CyPhonyr::Core` | Engine and offline rendering; CyDSP |
| `CyPhonyr::Device` | Hardware output and files; includes Core |
| `CyPhonyr::CyPhonyr` | Core and Device when built |

Point the consumer's `CMAKE_PREFIX_PATH` at the installation. Include `<cyphonyr/CyPhonyr.h>`. The installed reader is `share/CyPhonyr/Documentation/Documentation.html`; keep its entire directory together.

## Options and examples {#options}

`CYPHONYR_BUILD_EXAMPLES`, `CYPHONYR_BUILD_TESTS` and `CYPHONYR_BUILD_MEASUREMENTS` default to OFF. Examples are `LiveDevicePlayback`, `OfflineSpatialAndAcoustics`, `InteractiveMusicAndSnapshots` and `PhysicsImpactContactExciter`.

`CYPHONYR_ENABLE_CYKIVE`, `CYPHONYR_ENABLE_CYFOLD` and `CYPHONYR_ENABLE_CYPHYS` default to OFF. These skeleton bridges require matching packages and return `unsupported` for unimplemented operations. Use the native bank codec or your own interfaces today.
