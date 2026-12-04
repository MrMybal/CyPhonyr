# CyPhonyr versions

## 0.2.3 — 2026-12-04

Dependency update. No API, file format or behaviour change.

* Requires CySkalyr 0.12.0+ (`find_package`, the installed `CyPhonyrConfig.cmake`,
  `scripts/deps.py` and the `CySkalyrLink` suite). CySokl stays at 0.3.1, CyDSP at 0.4.7 and
  CyAudioCore at 0.2.1. Validated with CySkalyr `a1414a4` (0.12.0), CySokl `a2a6c2d` (0.3.1),
  CyDSP `9eb42b9` and CyAudioCore `4324ee3`; every `build/deps/` prefix was rebuilt from them.
* CySkalyr 0.12.0 changes no result of 0.11, and CyPhonyr gives the same bits: the digests of
  the 19 offline scenes are those of 0.2.1 under MSVC, GCC and Clang. CyPhonyr does not use
  the new `Vec3A` / `Vec3Wide` types yet.
* The `CyPhonyr::CyKive` bridge skeleton (OFF by default) builds and passes the suites against
  CyKive 0.5.0 built on the same CySkalyr and CySokl.

## 0.2.2 — 2026-12-04

Dependency update. No API, file format or behaviour change.

* Requires CySkalyr 0.11.1+ (which brings CySokl 0.3.1+), CyDSP 0.4.7+ and, for Device,
  CyAudioCore 0.2.1+ (`find_package`, the installed `CyPhonyrConfig.cmake` and
  `scripts/deps.py`, which now compares the patch number too). Validated with CySokl
  `b9a4545` (0.3.1), CySkalyr `24ba251` (0.11.1), CyDSP `9eb42b9` (0.4.7) and CyAudioCore
  `4324ee3` (0.2.1).
* Optional tracing pins CyInsightLib 0.1.1 (tag `v0.1.1`, commit `bc84472`, now a public
  repository) and asks for 0.1.1 from an installed package. The fetch is declared with
  `OVERRIDE_FIND_PACKAGE`, so dependencies built in the same tree find the same runtime.
* With `CYPHONYR_TRACE=ON`, CyDSP and CyAudioCore built from source are instrumented too
  (`CYPHONYR_TRACE_CYDSP`, `CYPHONYR_TRACE_CYAUDIOCORE`, both ON) and emit into the same
  session. CyPhonyr's render path calls none of the four CyDSP classes 0.4.7 instruments, so
  only CyAudioCore's file scopes show up next to CyPhonyr's today. Installed packages keep the mode they were built with.
* The `CyPhonyr::CyKive` bridge skeleton (OFF by default) builds and passes the suites
  against CyKive 0.4.1 built on the same CySkalyr and CySokl.

## 0.2.1 — 2026-12-01

Validation against CySkalyr 0.10.0. No API, file format or behaviour change.

* Validated with CySkalyr 0.10.0 (`cb58923`) and CySokl `6893421`: 10/10 suites and 0
  warning in all 13 variants. The digests of the 19 offline scenes are those of 0.2.0 with
  MSVC and GCC. CyPhonyr calls none of the two pose functions 0.10.0 changes.
* Rendering CPU against CySkalyr 0.10.0 and 0.8.0, same sources, interleaved runs: p50
  within −1.6 % to +0.7 % (measurement noise).
* The `CyPhonyr::CyKive` bridge skeleton (OFF by default) configures, builds and passes the
  suites against CyKive 0.4.0 built on the same CySkalyr and CySokl.

## 0.2.0 — 2026-12-01

Port onto CySkalyr, Cyngine's shared math library. **Breaking**: see the
[migration guide](docs/MigrationTo0.2.md).

* One frame and one unit for every Cyngine library: +X forward, **+Y right**, +Z up,
  left-handed, **1 unit = 1 cm** (0.1: +Y left, right-handed, metres). Physics quantities
  in units derived from the centimetre (impulse kg.cm/s, force kg.cm/s²): the
  `physics_impulse` RTPC is 100 times its former value. The only conversion is internal, at
  the CyDSP boundary.
* CySkalyr's types in the public API: `cyskalyr::DVec3` for world positions, `Vec3`, `Quat`.
  `WorldPos`, `Vec3f`, `Quatf`, `yawRotation` and their helpers are removed, without
  aliases. `AcousticRoomInfo::volume` / `surfaceArea` and `AcousticPortalDesc::length`
  replace the members named after metres. `ListenerState` / `EmitterState` list their
  members from the most aligned (use designated initialisers).
* `.cybank` format 2 (distances in cm). Format 1 is refused with `version_mismatch`;
  `NativeBankCodec::checkHeader()` says why.
* Exact by default: gains, distance attenuation, Doppler, voice scoring, tempo maps and
  sample quantisation use CySkalyr's exact functions and saturating `roundToI64` family —
  the same voices are selected and the same bits rendered on every platform and compiler
  (except CyDSP's binaural filters). Random cue picks and procedural noise use
  `cysokl::Pcg32`: with the same seed, Random nodes pick differently from 0.1.
* `update()` with 2 000 emitters: 253 µs p50, against 294 µs in 0.1.1 (bus gains cached,
  priority weights tabulated at compile time); rendering within +1.2 % of 0.1.1.
* Requires CySkalyr 0.7+ (validated with 0.8.0) and CySokl 0.2+, linked PUBLIC.
* Validation: `scripts/validate.py --toolchain msvc|clang-cl|gcc|clang|android`, `--asan`
  (AddressSanitizer, plus UBSan with clang-cl, GCC and Clang), `--shared`; Android arm64 is
  cross-compiled and linked. `scripts/deps.py` builds CySokl and CySkalyr from their last
  commit for every variant. New suites `CySkalyrLink` and `FrameBoundaryRegression` (10 in
  all).

## 0.1.1 — 2026-11-28

* Linux x64 validated (Ubuntu 24.04, GCC 13, `-Wall -Wextra -Wpedantic`): 8/8 suites, 0 warning.
  Test portability fixes (`<cstddef>`, lambda captures).
* NeuralHRTF filter design moved to a worker thread (`SpatializerConfig::neuralDesignThread`,
  default on): the audio thread only applies published designs; voices use the analytic HRTF
  until their first design lands. 64 NeuralHRTF voices: p99 10.4 ms -> 3.2 ms per 256-frame
  block. Defaults: `neuralDistance` 40 m, `neuralUpdateDegrees` 2, replay history 128 frames.
* Streamed sounds are resampled (`cydsp::Resampler`, variable ratio ×0.25–×4): any source
  rate within an octave of headroom, pitch and Doppler now apply to streams. Unity-ratio
  streams keep the bit-exact copy path.
* `unregisterSnapshot` and `unregisterMusicSegment` (fade, audio-thread acknowledgement, then
  release); `unloadBank` now releases the bank's segments, snapshots, pinned stems and stops
  the instances started from its cues.

## 0.1.0 — 2026-11-28

First complete implementation of the architecture plan (milestones 0 → 5).

* Milestone 0 — CMake package (`CyPhonyr::Core`, `CyPhonyr::Device`, `CyPhonyr::CyPhonyr`),
  CyDSP 0.4.6 + CyAudioCore 0.2.0 (`Devices`/`Files`, plugins OFF), core types (LWC
  `WorldPos`, `Vec3f`, generational handles, FNV-1a ids, `Status`), lock-free `CommandQueue`
  on `cydsp::SpscQueue`, deterministic offline rendering, `AudioDeviceHost`.
* Milestone 1 — voice pool + virtualisation (thousands of emitters on 32–128 physical
  voices, running virtual clocks, 10 ms anti-click promotion/demotion), concurrency groups,
  hierarchical mixer on `cydsp::MultiBusGraph`, stacked snapshots, sidechain ducking,
  limiter, telemetry.
* Milestone 2 — RTPC curves/smoothing, Switch/State, cue graphs (Wave, Random no-repeat,
  Sequence, Switch, Blend, Layer, Procedural), event catalogue (hot swap), playing
  instances, sample-exact tempo map and interactive music (stems, quantised transitions,
  tails, stingers, beat/bar callbacks).
* Milestone 3 — LWC spatialisation (HRTF, NeuralHRTF, HOA up to order 7, VBAP, Doppler, air
  absorption), geometric acoustics behind `IAcousticGeometryProvider` (ray budget,
  occlusion, diffraction, portals, rooms → reverb, early reflections), physics audio
  (`ContactExciter` + `ModalResonator` impacts and sliding).
* Milestone 4 — self-contained `.cybank` v1 codec, `ISoundBankCodec` / `IPayloadCompressor`,
  read-ahead `StreamManager` (threaded or synchronous), audio file import/streaming
  (Device), CyKive / CyFold / Cyphys bridge skeletons (OFF).
* Milestone 5 — real-time allocation proof (10 000 blocks), measurements, scripts,
  examples, consumer hand-off.

## Known limitations and issue tracking

CyPhonyr is distributed as development sources. Windows x64 (MSVC, clang-cl) and Linux x64 (GCC, Clang) are validated, also under sanitizers; Android arm64 is built but its tests are not run on a device; macOS is not built. Real hardware playback needs device-specific testing.

* Worker-designed NeuralHRTF is asynchronous and not bit-reproducible. Use analytic HRTF or synchronous design for reproducible offline captures, accounting for render cost.
* Spatial voices downmix stereo assets to mono; early reflections are panned rather than HRTF-rendered.
* Physics contact voices end when virtualized. Segment/snapshot retirement fades immediately rather than waiting for musical boundaries.
* CyKive, CyFold and Cyphys bridge targets are skeletons, OFF by default, and return `unsupported` where not implemented.

Use the [issue tracker](https://github.com/MrMybal/CyPhonyr/issues) for confirmed bugs and new reports. These notes describe limitations rather than a complete bug inventory.
