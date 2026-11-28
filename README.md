<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual · local HTML</a><br>
      <a href="https://github.com/MrMybal/CyPhonyr">Repository</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CyPhonyr</strong><br><sub>C++20 game audio</sub></td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.1.1</strong></a><br><strong>IN DEVELOPMENT</strong></p>
      <p><sub>Source distribution<br>Windows x64 · Linux x64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyPhonyr</h1>

A standalone 3D game audio engine for **Cyngine** and other C++20 applications. Static libraries for game and engine developers: gameplay events, voice virtualization, mixing, interactive music and large-world spatial audio.

> **IN DEVELOPMENT · 0.1.1**
>
> Integrate from source. The optional CyKive, CyFold and Cyphys bridges remain skeletons. See the [version notes and limitations](VERSION.md) and [issue tracker](https://github.com/MrMybal/CyPhonyr/issues).

## About CyPhonyr

Describe a sound once as a cue graph, expose it through an event, and drive its parameters from gameplay. The engine selects audible voices, mixes them through buses and snapshots, and synchronizes music transitions to exact sample boundaries. It can render through a hardware device or produce PCM offline without a sound card.

World positions remain double precision until converted to listener-relative coordinates. Host geometry supplies acoustic paths and rooms; physics contacts can drive synthesized impacts and sliding. CyPhonyr runs independently of Cyngine, CyKive, CyFold and Cyphys.

## Features

- **Events and cues:** weighted random/no-repeat, sequence, switch, blend and layer nodes; RTPC curves and smoothing; catalog hot swapping.
- **Voices and mix:** bounded physical DSP pool, virtual clocks, concurrency policies, hierarchical buses, stacked snapshots, ducking, reverb, limiter and telemetry.
- **Interactive music:** synchronized RAM stems, tempo maps, beat/bar/exit-cue transitions, stingers and sample-frame callbacks.
- **Spatial audio:** analytic HRTF, optional worker-designed NeuralHRTF, HOA up to order 7, speaker VBAP, Doppler and air absorption.
- **Acoustics and contacts:** occlusion, diffraction, portals, rooms, early reflections, impacts and persistent sliding.
- **Content:** native `.cybank` files, CRC validation, deferred unloading and read-ahead streaming with resampling, pitch and Doppler.

---

## Installation

Build from source with **CMake 3.24+**, a **C++20 compiler** and **Python 3** for the helper scripts. Windows presets target Visual Studio 2022; Linux presets use Ninja. Windows x64/MSVC and Linux x64/GCC are the established targets. macOS, Android and Clang remain unvalidated for this version.

Install these dependencies first, or supply their source directories:

| Dependency | Scope |
| --- | --- |
| [CyDSP](https://github.com/MrMybal/CyDSP) 0.4.x · development 0.4.6 | Required DSP kernels |
| [CyAudioCore](https://github.com/MrMybal/CyAudioCore) 0.2.x · development 0.2.0 | Device and Files; plugins and plugin worker OFF |

Open [Documentation/Documentation.html](Documentation/Documentation.html#/en/overview) from the downloaded checkout for the full English/French manual. Keep its `DocData/` directory alongside it; reading needs no server or Node.js. GitHub's file view does not execute the HTML reader.

## Source, build and integration

```sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
python scripts/build.py --preset windows-x64 --prefix-path /path/to/dependency-prefix --install
```

Use `--preset linux-x64` on Linux. For arbitrary dependency checkouts, replace `--prefix-path` with `-D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore`.

<details>
<summary>Local presets and validation</summary>

The `windows-x64-local` and `linux-x64-local` presets expect CyDSP and CyAudioCore two directories above the CyPhonyr root. The Windows local preset enables tests, examples and measurements.

```sh
python scripts/build.py
python scripts/validate.py --measure
```

See the [developer validation guide](docs/Validation.md) for regression suites and platform results. Android has a preset and `scripts/build_android.py`; target validation is still required.

</details>

Consume the installed package by setting `CMAKE_PREFIX_PATH` to its prefix:

```cmake
find_package(CyPhonyr 0.1 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
```

| Target | Content |
| --- | --- |
| `CyPhonyr::Core` | Whole engine and offline rendering; CyDSP only |
| `CyPhonyr::Device` | Core plus device output and audio files |
| `CyPhonyr::CyPhonyr` | Core plus Device when built |
| `CyPhonyr::CyKive` / `CyFold` / `CyphysBridge` | Optional bridge skeletons, OFF by default |

Start with the [complete first-sound example](Documentation/Documentation.html#/en/quickstart/first-sound) and [runtime contract](Documentation/Documentation.html#/en/runtime/threads). Configure Core alone with `CYPHONYR_BUILD_DEVICE=OFF`. Runtime control uses one game thread and one audio thread; preallocate buffers before rendering.

---

## License

CyPhonyr uses the [MIT license](LICENSE), copyright © 2026 MrMybal CyberAlien. Preserve the full notices supplied with dependencies and the [documentation component notices](third_party/DocumentationNotices.md).

| Library · source | License · terms | Use / scope |
| --- | --- | --- |
| [CyDSP](https://github.com/MrMybal/CyDSP) | [MIT](https://github.com/MrMybal/CyDSP/blob/main/LICENSE) and [component notices](https://github.com/MrMybal/CyDSP/tree/main/third_party/licenses) | Required engine DSP; adapted algorithms and optional SOFA components retain their notices |
| [CyAudioCore](https://github.com/MrMybal/CyAudioCore) | [MIT](https://github.com/MrMybal/CyAudioCore/blob/main/LICENSE) and [component notices](https://github.com/MrMybal/CyAudioCore/tree/main/third_party/licenses) | Device/Files only; miniaudio uses MIT-0; CHOC codecs retain ISC, BSD-3-Clause and minimp3 public-domain terms |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](third_party/licenses/CyDoc.txt) | Offline documentation reader and generation; separate from engine runtime |
| [marked](https://github.com/markedjs/marked), [PrismJS](https://github.com/PrismJS/prism), [esbuild](https://github.com/evanw/esbuild) | [MIT notices](third_party/DocumentationNotices.md) | Documentation generation only |

## References and links

- [English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview).
- [Version notes](VERSION.md) · [Integration contract](docs/ConsumerHandoff.md) · [Architecture](docs/Architecture.md).
- [Source repository](https://github.com/MrMybal/CyPhonyr) · [Issue tracker](https://github.com/MrMybal/CyPhonyr/issues).
