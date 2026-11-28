# CyPhonyr

3D game audio engine for **Cyngine** — C++20, MIT, static libraries. Events, cue graphs and
RTPCs, voice virtualisation for very large worlds (LWC), hierarchical mixer with snapshots
and sidechain ducking, sample-exact interactive music, binaural/HOA/VBAP spatialisation,
geometric acoustics and physics-driven audio, self-contained `.cybank` sound banks with
read-ahead streaming.

CyPhonyr is **standalone**. Its only dependencies are the Cy audio libraries:

| Dependency | Used for |
| --- | --- |
| [CyDSP](https://github.com/MrMybal/CyDSP) `CyDSP::CyDSP` (0.4.x) | every DSP kernel: `SpatialRendering` (HrirBinaural, HoaBinaural, VbapLayout, ambisonics), `NeuralHrtf`, `Doppler`, `AcousticPaths`, `AcousticRooms`, `Diffraction`, `FdnReverb`, `HybridReverb`, `MultiBusGraph`, `Dynamics`, `TptFilter`, `ContactExciter`, `ModalResonator`, `TruePeakMeter`, `LevelMeter`, `SampleData`, `SpscQueue` |
| [CyAudioCore](https://github.com/MrMybal/CyAudioCore) `CyAudioCore::Devices` + `CyAudioCore::Files` (0.2.x) | hardware output (miniaudio) and audio files — always configured with `CYAUDIOCORE_BUILD_PLUGINS=OFF` (no VST3/CLAP/LV2, no plugin worker, no DAW sources) |

`CyKive`, `CyFold` and `Cyphys` are **not** required: they plug in later through
`ISoundBankCodec`, `IPayloadCompressor` and `IAcousticGeometryProvider`
(`CYPHONYR_ENABLE_CYKIVE/CYFOLD/CYPHYS`, all `OFF`).

## Targets

| Target | Content |
| --- | --- |
| `CyPhonyr::Core` | the whole engine (offline rendering included) — depends on `CyDSP::CyDSP` only |
| `CyPhonyr::Device` | `AudioDeviceHost` (live output), audio file import/streaming |
| `CyPhonyr::CyPhonyr` | `Core` + `Device` |
| `CyPhonyr::CyKive` / `CyFold` / `CyphysBridge` | opt-in bridge skeletons (OFF) |

## Build

```powershell
python scripts/build.py                  # preset windows-x64-local: sibling CyDSP/CyAudioCore checkouts, tests ON
python scripts/validate.py --measure     # build + 8 regression suites + measurements + install + consumer
```

Installed packages instead of checkouts: `cmake --preset windows-x64 -DCMAKE_PREFIX_PATH=<prefix>`.
Consume with:

```cmake
find_package(CyPhonyr 0.1 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)   # or CyPhonyr::Core for headless
```

## Thirty-second tour

```cpp
cyphonyr::AudioEngine engine;
engine.initialize({.outputMode = cyphonyr::OutputMode::binaural});
cyphonyr::SoundBankData bank;
cyphonyr::loadBankFile("main.cybank", bank);         // game/loading thread
engine.loadBank(bank);
auto ship = engine.createEmitter({{1e11, 0, 0}});     // world position in double (LWC)
auto shot = engine.postEvent(cyphonyr::EventId{"Play_Laser"}, ship);
// every frame (game thread)
engine.setListener(0, {cameraPos, cameraRot, cameraVel});
engine.update(dt);
// audio thread: AudioDeviceHost calls engine.renderAudioBlock(), or headless:
engine.renderOffline(buffer, 256);
```

Documentation: [docs/Architecture.md](docs/Architecture.md), [docs/RealtimeContract.md](docs/RealtimeContract.md),
[docs/EventsAndCueGraphs.md](docs/EventsAndCueGraphs.md), [docs/VoiceVirtualization.md](docs/VoiceVirtualization.md),
[docs/AcousticsAndPhysicsAudio.md](docs/AcousticsAndPhysicsAudio.md), [docs/InteractiveMusic.md](docs/InteractiveMusic.md),
[docs/Validation.md](docs/Validation.md), [docs/ConsumerHandoff.md](docs/ConsumerHandoff.md).

License: MIT, Copyright (c) 2026 MrMybal CyberAlien.
