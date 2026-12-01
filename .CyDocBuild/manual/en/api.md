---
id: api
title: Public API map
description: Find public headers, entry points and error contracts.
section: Manual
order: 9
revision: 2
parent: overview
---

## Headers and modules {#headers}

The umbrella header is `<cyphonyr/CyPhonyr.h>`. Device helpers require explicit headers and the Device target. `AudioEngine::impl()` is an internal extension hook, not a stable integration contract.

| Header under `cyphonyr/` | Main API |
| --- | --- |
| `engine/AudioEngine.h` | `AudioEngine`, `EngineConfig`, lifecycle, update and rendering |
| `core/Types.h`, `core/Hash.h`, `core/Status.h` | Frame and units, handles, typed IDs, `Status`, `toString()`; positions and rotations are CySkalyr's `DVec3`, `Vec3` and `Quat` |
| `events/EventRegistry.h`, `events/CueNodes.h` | Catalogs, events, cues and `CueBuilder` |
| `events/PlayingInstance.h`, `events/ParameterSystem.h` | Instance control, RTPCs, switches and states |
| `voices/VoicePool.h`, `voices/Virtualizer.h`, `voices/Concurrency.h` | Voice descriptions, selection and concurrency |
| `mixer/BusTree.h`, `mixer/Snapshot.h`, `mixer/Telemetry.h` | Routing, snapshots and telemetry |
| `music/InteractiveMusic.h`, `music/TempoMap.h` | Segments, transitions, stingers and musical timing |
| `spatial/Spatializer.h`, `spatial/Listener.h` | Output configuration and listeners |
| `spatial/AcousticEngine.h`, `spatial/PhysicsAudioDriver.h` | Geometry, rooms, portals and contacts |
| `banks/SoundBank.h`, `banks/BankSerialization.h`, `banks/StreamManager.h` | Banks, codecs, compression and stream sources |
| `device/AudioDeviceHost.h`, `device/AudioFiles.h` | Device lifecycle and audio file helpers |

## Main signatures {#signatures}

These declarations belong to `cyphonyr::AudioEngine`:

```cpp
Status initialize(const EngineConfig& = {});
void update(double deltaSeconds);
PlayingInstance postEvent(EventId, EmitterHandle emitter = {}, Status* status = nullptr) noexcept;
Status loadBank(const SoundBankData&);
Status unloadBank(BankId);
Status renderAudioBlock(cydsp::AudioBlock<float> out) noexcept;
Status renderOffline(cydsp::AudioBuffer<float>& out, std::size_t numFrames) noexcept;
void shutdown() noexcept;
```

`deltaSeconds` is elapsed game time. `postEvent()` optionally reports why no instance starts. Output must have the engine's channel count and sufficient allocated frames. Initialize/shutdown with audio stopped; control on the game thread and render on one audio thread.

## Results and identifiers {#status}

Check `Status::ok` or `succeeded(status)`; `toString(status)` provides its name. Common failures are `invalid_argument`, `not_initialized`, `not_found`, `capacity_exceeded`, `queue_full`, `busy`, file/format errors and `unsupported`. Handle errors on the control side without logging or throwing from the callback.

Emitter handles are generational: retain returned handles and reject stale values. Event, sound, cue, bus and bank IDs are typed 64-bit values; consistently reuse literal names. See the [runtime contract](doc:runtime#lifetime) for lifetime rules.
