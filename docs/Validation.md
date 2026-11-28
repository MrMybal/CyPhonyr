# Validation

All validation is offline and deterministic: no sound card (the only device test uses the
miniaudio *null* backend), no network, no file outside the build tree.

```powershell
python scripts/validate.py --fresh --measure   # writes build/validation.json
```

## Regression suites (CTest)

| Suite | Milestone | Checks |
| --- | --- | --- |
| `Contracts` | 0 | FNV-1a ids (frozen values), typed ids, LWC precision at 1e11 m, quaternions, SPSC FIFO (500 000 items, 2 threads), engine lifecycle/validation, offline test tone (level, frequency, fade-in), bit-exact determinism independent of the host block size |
| `DeviceNullBackend` | 0 | `AudioDeviceHost` drives the engine from a real callback thread (null backend) |
| `VoiceAndMixerRegression` | 1 | 2 000 emitters → exactly the 32 nearest physical (and after teleporting the listener), virtual clock continuity (< 2e-5), click-free demotion, bus hierarchy & ramps, snapshot crossfades (max step < 2e-4) and lowpass (< −30 dB at 6 kHz), dialogue ducking −9 dB ± 0.5 and release, every concurrency policy & cooldown, one-shot end, sound unregistration, telemetry levels, mixer validation, bit-exact reruns |
| `EventAndMusicRegression` | 2 | curves (monotone spline), RTPC precedence & slew, Random no-repeat (1 and 3-window), weights 1:3, Sequence, graph validation, per-emitter Switch & State, smoothed Blend crossfade (≥ 80 ms, ≤ 17 % per 10 ms), equal-power crossover, volume/lowpass bindings & instance RTPC, instance stop & catalogue hot swap, tempo map exactness (no drift, tempo changes), sample-synchronous stems (exact cancellation), stinger on the beat, transition on the bar to the sample, beat callbacks on the exact grid, post-exit tail, exit cue, stop |
| `SpatialAcousticRegression` | 3 | bit-identical scenes at the origin and 10^8 km, HRTF ILD > 3 dB and ITD 10–40 samples, Doppler ±1 % of theory, VBAP 5.1 routing (> 20 dB isolation, LFE silent), HOA far field / HRTF near field, NeuralHRTF with the real CYHRTF02 model, wall occlusion (low band −10.5 dB, high band ≥ 10 dB darker), diffraction between open and occluded, ray budget ≤ 16 with round-robin coverage, hall vs closet reverb (decay > 2×, tail > 10 dB), portals, early reflection at the image-source delay ± 1 ms, impact output ∝ impulse (ratio 2.00), cooldown/threshold, continuous sliding |
| `BanksAndStreamingRegression` | 4 | `.cybank` lossless round trip (byte-identical re-encode), CRC/truncation/magic/version detection, atomic file save/load, `IPayloadCompressor` mock (RLE), `ISoundBankCodec` mock, engine load/unload of a bank, `IAcousticGeometryProvider` mock, synchronous streaming bit-exact over 10 s, threaded streaming with a slow source and zero underrun, underrun reporting, seamless loops, virtual stream voice clock |
| `DeviceFilesRegression` | 4 | WAV written with `CyAudioCore::Files`, imported into a bank, loaded in RAM and streamed from disk sample-exact |
| `RealtimeAllocationRegression` | 1 → 5 | global `operator new/delete` hook: 0 allocation in 4 scenarios, including **10 000 full blocks** (64 spatial voices HRTF/NeuralHRTF + HOA7, acoustics, physics, snapshots, ducking, music) |

A compile-only target (`cyphonyr_bridge_skeleton_checks`) keeps the CyKive / CyFold /
Cyphys bridge skeletons compiling without their libraries.

## Results — 2026-11-28, Windows 10 x64, MSVC 19.40 (VS 2022), CMake 3.31

* Fresh Release build: **0 CyPhonyr warning** (`/W4 /permissive-`), 8/8 suites passed.
* Debug build (CyDSP assertions active): 8/8 suites passed.
* `cmake --install … --prefix build/install`: CyPhonyr + CyDSP + CyAudioCore packages,
  no plugin library, no plugin/MIDI-DAW/CyKive/CyFold/Cyphys dependency in the exported
  targets; external consumer (`tests/consumer`) configured with `find_package`, built and run.

### CPU (`cyphonyr_measurements`, 48 kHz, 256 frames, budget 5 333 µs, 2 000 blocks)

| Scenario | mean µs | p99 µs | margin (budget / p99) |
| --- | ---: | ---: | ---: |
| 64 voices HRTF + HOA7 field + reverb | 1 216 | 1 947 | ×2.74 |
| 32 HRTF + 32 far HOA7 + reverb | 1 223 | 1 821 | ×2.93 |
| 64 voices HRTF + HOA7 + acoustics/reflections | 1 284 | 2 033 | ×2.62 |
| 16 NeuralHRTF (< 12 m) + 48 HRTF + HOA7 | 1 719 | 2 495 | ×2.14 |
| 64 voices HRTF + HOA3 + reverb | 924 | 1 286 | ×4.15 |
| 64 voices VBAP 7.1 + reverb | 506 | 688 | ×7.76 |
| 2 000 emitters → 64 voices | 946 | 1 216 | ×4.39 |

Single-threaded render on the measuring machine; numbers vary with the CPU and its load.
NeuralHRTF redesigns filters on direction changes, hence the `neuralDistance` /
`neuralUpdateDegrees` limits (64 NeuralHRTF voices rotating every block exceed the budget).

## Not covered here

* Linux, macOS, Android builds were not executed in this session (presets and
  `scripts/build_android.py` are provided; CyDSP/CyAudioCore support those platforms).
* Live hardware output was only exercised through the null backend
  (`LiveDevicePlayback --null`); real-device playback is manual.
* The CyKive / CyFold / Cyphys bridges are skeletons (OFF): compiled, never linked.
