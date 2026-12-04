# CyPhonyr 0.2.2 — consumer hand-off (Cyngine · CyOrbe · CyGameSDK)

This is the integration contract. Everything listed here is implemented and covered by the
regression suites ([Validation.md](Validation.md)). Coming from 0.1: [MigrationTo0.2.md](MigrationTo0.2.md).

## 1. Package

```cmake
find_package(CyPhonyr 0.2 CONFIG REQUIRED)      # pulls CySkalyr 0.11.1+ (and CySokl 0.3.1+), CyDSP 0.4.7+, CyAudioCore 0.2.1+ (Devices, Files)
target_link_libraries(engine PRIVATE CyPhonyr::CyPhonyr)   # Core + Device
target_link_libraries(server PRIVATE CyPhonyr::Core)       # headless (dedicated server, tools, CI)
```

* Static libraries, C++20, MSVC `/W4` and GCC/Clang `-Wall -Wextra -Wpedantic` clean.
* CySkalyr's types are CyPhonyr's types (`cyskalyr::DVec3`, `Vec3`, `Quat`): CySkalyr and
  CySokl are linked PUBLIC and must be the same copy (static or shared) as the rest of the
  process. Their prefixes go on `CMAKE_PREFIX_PATH` with CyPhonyr's.
* Install prefix layout (`cmake --install build/windows-x64-local --prefix build/install`):
  `include/cyphonyr`, `include/cydsp`, `include/cyaudio`, `lib/*.lib`,
  `lib/cmake/{CyPhonyr,CyDSP,CyAudioCore}`, `share/CyPhonyr/{LICENSE,manifest.json,docs,Documentation}`.
* Never linked: `CyAudioCore::Plugins`, plugin worker, CyKive, CyFold, Cyphys.
* Umbrella header: `#include <cyphonyr/CyPhonyr.h>`; device: `cyphonyr/device/AudioDeviceHost.h`,
  `cyphonyr/device/AudioFiles.h`.

## 2. Threading contract

| Thread | May call |
| --- | --- |
| game / main | every `AudioEngine` method except the two render functions; `initialize`/`shutdown` with the audio thread stopped |
| audio | `renderAudioBlock(AudioBlock<float>)` (device callback) or `renderOffline(buffer, frames)` |
| loading | `loadBankFile`, `saveBankFile`, `importSoundFile` (pure I/O, no engine access) |
| physics | nothing directly: queue contacts (e.g. `bridges::CyphysContactForwarder`) and flush them on the game thread before `update()` |

The engine is single-producer/single-consumer: one game thread, one audio thread. The
audio path never allocates, locks, performs I/O or throws.

## 3. Frame loop (game thread)

```cpp
engine.setListener(0, {.orientation = cameraRotation, .position = cameraPosition, .velocity = cameraVelocity});
for (auto& e : movedEmitters)
    engine.setEmitter(e.handle, {.orientation = e.rotation, .position = e.position, .velocity = e.velocity});
engine.setRtpc(RtpcId{"engine_rpm"}, rpm, vehicleEmitter);
physicsContacts.flush(engine);           // optional
engine.update(dt);                        // scoring, virtualisation, acoustics, callbacks
const Telemetry t = engine.telemetry();  // HUD / profiler
```

Cyngine's frame and units throughout: +X forward, +Y right, +Z up, left-handed, 1 unit =
1 cm. Positions are `cyskalyr::DVec3` (f64) end to end — pass the ECS/world transforms
(`DTransform` position, `Quat` rotation) as is; velocities are cm/s. The engine subtracts in
f64 (`cyskalyr::toCameraRelative`) and spatialises in f32 relative to the nearest listener
(up to `maxListeners` = 4 for split-screen). Nothing is converted at the API: the only unit
conversion is internal, at the CyDSP boundary (metres, +Y left).

## 4. Output

* Live: `AudioDeviceHost host; host.open(engine, {.periodFrames = 256}); host.start();`
  (Cyngine owns the host; the engine sample rate must match the device rate).
* Offline (cinematics, CI, server-side capture): `engine.renderOffline(buffer, frames)`
  in a loop with `update()` — bit-exact and reproducible.
* `OutputMode`: `binaural` (HRTF/NeuralHRTF/HOA, VR & headphones), `stereo`, `quad`,
  `surround51`, `surround71` (VBAP).

## 5. Content pipeline

* Authoring: build `SoundBankData` (sounds via `importSoundFile`, `CueBuilder` graphs,
  `EventDesc`, RTPCs, switches, snapshots, music segments, concurrency groups) →
  `saveBankFile("level.cybank")` (`.cybank` format 2, distances in cm, CRC-32 per section,
  atomic write). Format 1 files (0.1) are refused with `version_mismatch`;
  `NativeBankCodec::checkHeader()` explains why.
* Runtime: `loadBankFile` (loading thread) → `engine.loadBank` (game thread) → events are
  available; `unloadBank` releases sounds and rebuilds the catalogue.
* Ids are FNV-1a 64 (`EventId{"Play_Footstep"}`) — stable across platforms and runs; store
  the 64-bit values in ECS components and network packets.
* Streams (music, ambiences): `SoundStorage::stream` in banks or `registerStreamFile`;
  resampled on the fly (source rate within ×0.5–×2 of the engine rate), pitch and Doppler
  supported.

## 6. ECS mapping (CyOrbe)

| Component / system | CyPhonyr call |
| --- | --- |
| `AudioEmitter { EmitterHandle h; }` created/destroyed with the entity | `createEmitter` / `destroyEmitter` (voices keep the last transform) |
| transform sync system (batched, game thread) | `setEmitter` |
| `AudioListener` (camera entity) | `setListener(index, …)` |
| gameplay events | `postEvent(EventId, emitter)` → keep the `PlayingInstance` if it must be stopped / modulated |
| per-entity parameters | `setRtpc(id, v, emitter)`, `setSwitch(group, v, emitter)`, `PlayingInstance::setRtpc` |
| physics contacts | `onContact(ContactImpactEvent)` — impulse kg.cm/s, speeds cm/s, force kg.cm/s² |

## 7. Editor & inspectors (CyGameSDK / CyUI)

* `engine.catalog()` (immutable, hot-swappable with `setCatalog`) lists cues and events.
* `telemetry()`: physical/virtual voices, voices per spatial mode, master true peak/RMS,
  ducking, limiter reduction, block timings, queue drops, stream underruns.
* `acousticStats()`, `physicsAudioStats()`, `streamStats()`, `voiceSpatialMode(id)`.
* `setMusicCallback` delivers beat/bar/segment events with sample-exact frames for UI sync.

## 8. Future bridges (OFF today)

| Option | Target | Interface it implements |
| --- | --- | --- |
| `CYPHONYR_ENABLE_CYKIVE` | `CyPhonyr::CyKive` | `ISoundBankCodec` (`bridges::makeCyKiveBankCodec`, binary or JSON) |
| `CYPHONYR_ENABLE_CYFOLD` | `CyPhonyr::CyFold` | `IPayloadCompressor` (`bridges::makeCyFoldCompressor`, Structured/Balanced) |
| `CYPHONYR_ENABLE_CYPHYS` | `CyPhonyr::CyphysBridge` | `IAcousticGeometryProvider` (Visibility raycasts) + `CyphysContactForwarder` |

They are skeletons that compile today (compile-only check) and return `unsupported`
until the libraries are finalised; enabling an option requires the matching package
through `find_package`. Custom implementations of the three interfaces can be injected now
(mocks in `tests/BanksAndStreamingRegression.cpp`).

## 9. Defaults worth knowing

`sampleRate` 48 000, `blockFrames` 256, 64 physical / 4 096 virtual voices, mixer
Master(limiter −1 dBFS) ← SFX, Music, Dialogue, Ambience, UI, Reverb; Dialogue ducks Music
by 9 dB; RTPC ramps 20 ms; promotion/demotion fades 10 ms; attenuation 100 → 20 000 cm; HOA
order 3 beyond 6 000 cm (SFX/Ambience buses); NeuralHRTF below 4 000 cm when a model is given
(designs on a worker thread); 64 rays per update, up to 50 000 cm; speed of sound 34 300 cm/s.

## 10. Known limitations (0.2.2)

* With `neuralDesignThread` (default) NeuralHRTF designs land asynchronously: offline renders
  using NeuralHRTF are not bit-reproducible (set it to false for reproducible captures).
* Unregistering a segment or snapshot that is in use fades it out (it does not wait for a
  musical boundary).
* Spatial voices downmix stereo assets to mono; reflections are panned (not HRTF-rendered).
* Contact (physics) voices end when virtualised.
* Validated on Windows x64 (MSVC, clang-cl, MSVC ASan, clang-cl ASan + UBSan) and Linux x64
  (GCC 13, Clang 18, both with ASan + UBSan). Android arm64 is cross-compiled and linked but
  its tests are not run on a device; macOS is not built.
