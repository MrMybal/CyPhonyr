# Validation

All validation is offline and deterministic: no sound card (the only device test uses the
miniaudio *null* backend), no network, no file outside the build tree.

```powershell
python scripts/validate.py --fresh --measure            # MSVC Release, writes build/validation.json
python scripts/validate.py --shared                     # CySokl, CySkalyr and CyPhonyr's dependencies as shared libraries
python scripts/validate.py --config Debug --asan        # MSVC AddressSanitizer
python scripts/validate.py --toolchain clang-cl --config RelWithDebInfo --asan   # ASan + UBSan
python scripts/validate.py --toolchain android          # NDK cross-compilation (built and linked, not run)
python3 scripts/validate.py --toolchain gcc|clang [--config Debug --asan]          # Linux
```

`validate.py` configures, builds (warnings are errors), runs CTest, installs and builds the
external consumer (`tests/consumer`, skipped for sanitizer and Android variants), then writes
`build/validation[-variant].json` with the compiler, the tests and the commits of CySokl and
CySkalyr it used. `scripts/deps.py` builds those two from the **last commit** of their
checkouts (`git archive HEAD`, never the working tree) into
`build/deps/<host>-<toolchain>-<config>[-shared][-asan]/`.

| Option | Effect |
| --- | --- |
| `--toolchain` | `msvc` (Visual Studio generator), `clang-cl` (Ninja in the VS environment), `gcc`, `clang` (Linux, Ninja), `android` (NDK r27, arm64-v8a, API 24) |
| `--config` | `Release` (default), `Debug`, `RelWithDebInfo` |
| `--shared` | CySokl and CySkalyr as shared libraries |
| `--asan` | MSVC: `/fsanitize=address`; clang-cl, GCC, Clang: `-fsanitize=address,undefined -fno-sanitize-recover=all`. CyDSP and CyAudioCore are instrumented too; the test timeout rises to 3 600 s |
| `--measure` | also runs `cyphonyr_measurements` (CPU per block and per `update()`) |

## Regression suites (CTest)

| Suite | Milestone | Checks |
| --- | --- | --- |
| `Contracts` | 0 | FNV-1a ids (frozen values), typed ids, LWC precision at 10^13 cm, quaternions, SPSC FIFO (500 000 items, 2 threads), engine lifecycle/validation, offline test tone (level, frequency, fade-in), bit-exact determinism independent of the host block size |
| `DeviceNullBackend` | 0 | `AudioDeviceHost` drives the engine from a real callback thread (null backend) |
| `VoiceAndMixerRegression` | 1 | 2 000 emitters → exactly the 32 nearest physical (and after teleporting the listener), virtual clock continuity (< 2e-5), click-free demotion, bus hierarchy & ramps, snapshot crossfades (max step < 2e-4) and lowpass (< −30 dB at 6 kHz), dialogue ducking −9 dB ± 0.5 and release, every concurrency policy & cooldown, one-shot end, sound unregistration, telemetry levels, mixer validation, bit-exact reruns |
| `EventAndMusicRegression` | 2 | curves (monotone spline), RTPC precedence & slew, Random no-repeat (1 and 3-window), weights 1:3, Sequence, graph validation, per-emitter Switch & State, smoothed Blend crossfade (≥ 80 ms, ≤ 17 % per 10 ms), equal-power crossover, volume/lowpass bindings & instance RTPC, instance stop & catalogue hot swap, tempo map exactness (no drift, tempo changes), sample-synchronous stems (exact cancellation), stinger on the beat, transition on the bar to the sample, beat callbacks on the exact grid, post-exit tail, exit cue, stop |
| `SpatialAcousticRegression` | 3 | bit-identical scenes at the origin and 10^8 km, HRTF ILD > 3 dB and ITD 10–40 samples (source on the right is louder on the right), Doppler ±1 % of theory, VBAP 5.1 routing (> 20 dB isolation, LFE silent), HOA far field / HRTF near field, NeuralHRTF with the real CYHRTF02 model, wall occlusion (low band −10.5 dB, high band ≥ 10 dB darker), diffraction between open and occluded, ray budget ≤ 16 with round-robin coverage, hall vs closet reverb (decay > 2×, tail > 10 dB), portals, early reflection at the image-source delay ± 1 ms, impact output ∝ impulse (ratio 2.00), cooldown/threshold, continuous sliding |
| `BanksAndStreamingRegression` | 4 | `.cybank` format 2 lossless round trip (byte-identical re-encode), CRC/truncation/magic detection, format 1 and future formats refused with `version_mismatch` and explained by `checkHeader()`, atomic file save/load, `IPayloadCompressor` mock (RLE), `ISoundBankCodec` mock, engine load/unload of a bank, `IAcousticGeometryProvider` mock, synchronous streaming bit-exact over 10 s, threaded streaming with a slow source and zero underrun, underrun reporting, seamless loops, virtual stream voice clock, resampled streams (44.1 kHz source, +12 semitones, Doppler within ±0.5 %), bank unload releasing segments/snapshots/stems and stopping its instances |
| `DeviceFilesRegression` | 4 | WAV written with `CyAudioCore::Files`, imported into a bank, loaded in RAM and streamed from disk sample-exact |
| `RealtimeAllocationRegression` | 1 → 5 | global `operator new/delete` hook: 0 allocation in 4 scenarios, including **10 000 full blocks** (64 spatial voices HRTF/NeuralHRTF + HOA7, acoustics, physics, snapshots, ducking, music) |
| `CySkalyrLink` | 0.2 | the CySkalyr and CySokl headers match the libraries linked into the process (one copy of each, static or shared); CySkalyr ≥ 0.12 |
| `FrameBoundaryRegression` | 0.2 | Cyngine frame at the API (+Y right, positive yaw turns right, loudspeakers at −Y on the left), conversion to CyDSP's frame at the one boundary, distance attenuation and Doppler in cm with exact values, listener round trip through the engine |

A compile-only target (`cyphonyr_bridge_skeleton_checks`) keeps the CyKive / CyFold /
Cyphys bridge skeletons compiling without their libraries.

## Results — 0.2.3, 2026-12-04

Dependencies: CySkalyr `a1414a4` (0.12.0) and CySokl `a2a6c2d` (0.3.1), rebuilt from their
last commit into every `build/deps/` prefix used below; CyDSP `9eb42b9` (0.4.7) and
CyAudioCore `4324ee3` (0.2.1) from their checkouts; CyInsightLib `bc84472` (0.1.1) fetched
from GitHub for the trace variant. The same 14 variants as 0.2.2 (table below): **0 CyPhonyr
warning**, all suites pass (11 entries, 12 in the trace build), consumer built and run where
the table says so; Android cross-compiled and linked, not run.

Reproducibility: the digests of the 19 offline scenes are identical to 0.2.1 with MSVC
Release and GCC Release, `spatial.binaural.render` included, and Clang Release (new in this
check) gives the GCC digests. CySkalyr 0.12.0 changes no result, as it states.

CyKive bridge: CyKive 0.5.0 (`66360a6`, built on CySkalyr 0.12) on the same CySkalyr and
CySokl prefixes, CyPhonyr configured with `CYPHONYR_ENABLE_CYKIVE=ON` (MSVC Release): builds,
links, all suites pass.

Not replayed for 0.2.3: the CPU measurements. No CyPhonyr source changed, and CyPhonyr does
not use the types 0.12.0 adds; the 0.2.1 figures remain the reference.

## Results — 0.2.2, 2026-12-04

Dependencies: CySokl `b9a4545` (0.3.1) and CySkalyr `24ba251` (0.11.1), rebuilt from their
last commit into every `build/deps/` prefix used below; CyDSP `9eb42b9` (0.4.7) and
CyAudioCore `4324ee3` (0.2.1) from their checkouts; CyInsightLib `bc84472` (0.1.1) fetched
from GitHub for the trace variant. Every variant: **0 CyPhonyr warning**, all suites pass
(11 entries: the 10 suites plus `TraceDisabled`; 12 with `TraceIntegrationRegression` in the
trace build), consumer built and run.

| Platform | Toolchain | Variants |
| --- | --- | --- |
| Windows 10 x64 | MSVC 19.40 (VS 2022) | Release, Release shared, Debug, Debug shared (consumer built and run); Debug + ASan; Release + `--trace` (CyDSP and CyAudioCore instrumented, the installed consumer shares the session) |
| Windows 10 x64 | clang-cl 19.1.5 (VS 2022 LLVM), Ninja | Release (consumer built and run); RelWithDebInfo + ASan + UBSan |
| Linux x64, Ubuntu 24.04 (WSL2) | GCC 13.3, Ninja | Release, Release shared (consumer built and run); Debug + ASan + UBSan |
| Linux x64, Ubuntu 24.04 (WSL2) | Clang 18.1.3, Ninja | Release (consumer built and run); Debug + ASan + UBSan |
| Android arm64-v8a, API 24 | NDK 27.2 (Clang 18.0.3), Ninja | Release: library, 9 test programs and consumer cross-compiled and linked, **not run** |

CyKive bridge: CyKive 0.4.1 (`a972acb`) built on the same CySkalyr and CySokl prefixes,
CyPhonyr configured with `CYPHONYR_ENABLE_CYKIVE=ON` (MSVC Release): builds, links, all
suites pass. Not part of `validate.py`.

Not replayed for 0.2.2: the scene digests and the CPU measurements. No CyPhonyr source
changed; the 0.2.1 figures below remain the reference.

## Results — 0.2.1, 2026-12-01

Dependencies built from their last commit: CySkalyr `a5263db` (0.10.0, the sources of `cb58923`:
the commit after it only changes documentation), CySokl `6893421`.
Every variant: **0 CyPhonyr warning**, and **10/10 suites** wherever tests run (MSVC `/W4 /permissive-`, GCC/Clang
`-Wall -Wextra -Wpedantic`, warnings as errors).

| Platform | Toolchain | Variants |
| --- | --- | --- |
| Windows 10 x64 | MSVC 19.40 (VS 2022) | Release, Release shared, Debug, Debug shared (consumer built and run); Debug + ASan |
| Windows 10 x64 | clang-cl 19.1.5 (VS 2022 LLVM), Ninja | Release (consumer built and run); RelWithDebInfo + ASan + UBSan |
| Linux x64, Ubuntu 24.04 (WSL2) | GCC 13.3, Ninja | Release, Release shared (consumer built and run); Debug + ASan + UBSan |
| Linux x64, Ubuntu 24.04 (WSL2) | Clang 18.1.3, Ninja | Release (consumer built and run); Debug + ASan + UBSan |
| Android arm64-v8a, API 24 | NDK 27.2 (Clang 18.0.3), Ninja | Release: library, 9 test programs (all but `DeviceNullBackend`) and consumer cross-compiled and linked, **not run** |

Reproducibility: the digests of 19 offline scenes (renders, voice selection, statistics) are
identical between MSVC Release and GCC Release except `spatial.binaural.render`, whose
filters come from CyDSP. They are unchanged between CySkalyr 0.7, 0.8 and 0.10.

CyKive bridge: CyKive 0.4.0 (`050b05a`, with its CySkalyr adapters) built on the same
CySkalyr and CySokl prefixes, then CyPhonyr configured with `CYPHONYR_ENABLE_CYKIVE=ON`
(MSVC Release): the skeleton builds and links, 10/10 suites. Not part of `validate.py`.

Install: CyPhonyr + CyDSP + CyAudioCore packages, no plugin library, no
plugin/MIDI-DAW/CyKive/CyFold/Cyphys dependency in the exported targets; the external
consumer finds CyPhonyr, CySkalyr and CySokl with `find_package`.

### CPU (`cyphonyr_measurements`, Windows, MSVC Release, 48 kHz, 256 frames, budget 5 333 µs, 2 000 blocks)

Measured with 0.2.0 on CySkalyr 0.8.0, best of three runs, interleaved with the 0.1.1 build
on the same machine:

| Scenario | p50 µs | p99 µs | margin (budget / p99) | 0.1.1 p50 µs |
| --- | ---: | ---: | ---: | ---: |
| 64 voices HRTF + HOA7 field + reverb | 1 176 | 1 393 | ×3.8 | 1 169 |
| 32 HRTF + 32 far HOA7 + reverb | 1 198 | 1 423 | ×3.7 | 1 194 |
| 64 voices HRTF + HOA7 + acoustics/reflections | 1 273 | 1 486 | ×3.6 | 1 272 |
| 64 voices NeuralHRTF (worker designs) + HOA7 | 1 815 | 2 478 | ×2.2 | — |
| 64 voices HRTF + HOA3 + reverb | 971 | 1 117 | ×4.8 | 963 |
| 64 voices VBAP 7.1 + reverb | 467 | 536 | ×9.9 | 463 |
| 2 000 emitters → 64 voices | 1 021 | 1 129 | ×4.7 | 1 009 |

`update()` on the game thread, 2 000 emitters (scoring and virtualisation): **253 µs p50**
against 294 µs for 0.1.1; 10–19 µs in the 64-voice scenarios, as in 0.1.1. Rendering stays
within +1.2 % of 0.1.1 at p50 (exact gains and Doppler, same DSP); p99 moves with the load of
the machine. The 0.1.1 measurement build finds no NeuralHRTF model, hence no comparison on
that row. With CySkalyr 0.10.0 (0.2.1), the same sources measured in interleaved runs
against a CySkalyr 0.8.0 build stay within −1.6 % to +0.7 % at p50, and `update()` with
2 000 emitters within 255–258 µs: no change beyond noise.

## Not covered here

* The Android arm64 build is cross-compiled and linked only: its tests have not been run on
  a device. macOS is not built.
* NeuralHRTF renders with the worker thread are not bit-reproducible (designs land
  asynchronously); the regression only checks interaural cues for that path.
* Live hardware output was only exercised through the null backend
  (`LiveDevicePlayback --null`); real-device playback is manual.
* The CyKive / CyFold / Cyphys bridges are skeletons (OFF): compiled, never linked.
