# CyPhonyr architecture

## Layers

```
 game thread                         audio thread (device callback / renderOffline)
 ─────────────────────────────       ───────────────────────────────────────────────
 AudioEngine API                     EngineImpl::renderBlock (<= blockFrames)
  ├─ ParameterSystem (RTPC/Switch)    1. drain CommandQueue (SPSC, trivially copyable)
  ├─ EventCatalog → CueState          2. voices: physical slots render, virtual advance
  ├─ voice table + Virtualizer        3. SpatialRenderer (HRTF/Neural/HOA/VBAP,
  ├─ Concurrency groups                  diffraction, early reflections)
  ├─ AcousticEngine ── provider ──┐   4. MusicPlayer (decks, stems, stingers)
  ├─ PhysicsAudioDriver           │   5. HOA field decode per bus
  ├─ StreamManager open/close     │   6. MixerGraph = cydsp::MultiBusGraph
  └─ telemetry / notifications    │      (bus gains, snapshots, ducking, reverb, limiter)
        ▲             │           │   7. TruePeak/Level meters → telemetry queue
        │  Notifications (SPSC)   │
        └─────────────┘           └─ IAcousticGeometryProvider (host / CyphysBridge)
 streaming I/O thread: StreamManager::run() fills lock-free rings (IStreamSource)
```

* **Game thread** owns every registry and allocates freely: sounds (`cydsp::SampleData`),
  cue graphs, instances, emitters, banks. `update(dt)` slews RTPCs, dispatches audio-thread
  notifications (voice ends, music callbacks), re-evaluates cue modulation, runs the
  acoustic ray budget and the physics driver, scores and virtualises voices, then pushes
  compact parameter targets.
* **Audio thread** owns only preallocated state: `AudioVoice[maxVirtualVoices]`,
  `VoiceSlot[maxPhysicalVoices]` (filters, HRTF/Neural renderers, diffraction, path
  renderer), the mixer graph, music decks and the exciter pool.
* **Streaming thread** reads `IStreamSource`s into single-producer/single-consumer rings.

## Data flow of one sound

`postEvent` → `EventCatalog` action → `CueState::resolve` (Random/Sequence/Switch/Blend/Layer)
→ `ResolvedLeaf` per voice → `startVoice` (concurrency, voice slot, optional physical slot)
→ `StartVoiceCommand` → audio voice. Every update: `CueState::evaluate` (blend weights,
bindings) → gain/pitch/lowpass targets → `VoiceParamsCommand` → per-sample ramps.

## Frame, units and math (CySkalyr)

CyPhonyr works in Cyngine's frame and units: +X forward, +Y right, +Z up, left-handed,
1 unit = 1 cm, with CySkalyr's types (`DVec3` for world positions, `Vec3` and `Quat` in f32)
in its public API and inside.

* **LWC.** World positions are `cyskalyr::DVec3` (f64). `detail::relativeGeometry()`
  (`src/core/Geometry.h`) subtracts listener and emitter in f64 with
  `cyskalyr::toCameraRelative` (one rounding to f32), then rotates into the listener frame.
  Distance attenuation, Doppler radial velocities, HRTF/HOA directions and reflection delays
  all use those relative f32 values. `tests/SpatialAcousticRegression.cpp` renders the same
  scene at the origin and 10^8 km away and requires bit-identical output.
* **Exact by default.** Every value that is stored, replayed or compared (gains, distance
  attenuation and Doppler in `src/engine/Propagation.h`, voice scores, tempo maps, bank
  quantisation) uses CySkalyr's exact functions and `roundToI64` / `floorToI64` /
  `ceilToI64`: the same bits on every platform and compiler. The one `cyskalyr::fast` use is
  the per-sample procedural sine, consumed in the block it renders (its phase stays exact).
* **Reproducible randomness.** Random cue picks and procedural noise draw from
  `cysokl::Pcg32`, never `<random>`.
* **CyDSP boundary.** CyDSP is an external dependency that works in metres with +Y left.
  `src/core/DspFrame.h` (`kDspFrame`, a `cyskalyr::FrameConvention`) is the only place where
  positions, directions and lengths are converted, once, when they are handed to CyDSP;
  `tests/FrameBoundaryRegression.cpp` checks it.

## Source map

| Area | Public header | Implementation |
| --- | --- | --- |
| core types | `core/*.h` | `src/core/Status.cpp` |
| façade | `engine/AudioEngine.h` | `src/engine/{AudioEngine,GameThread,AudioThread,Events,GameAcoustics,Banks}.cpp` |
| voices | `voices/*.h` | `src/voices/Voices.cpp` |
| mixer | `mixer/*.h` | `src/mixer/MixerGraph.cpp` |
| events | `events/*.h` | `src/events/{ParameterSystem,CueNodes}.cpp` |
| music | `music/*.h` | `src/music/{TempoMap,MusicPlayer}.cpp` |
| spatial | `spatial/*.h` | `src/spatial/{SpatialRenderer,Exciters}.cpp` |
| banks | `banks/*.h` | `src/banks/{SoundBank,NativeBankCodec,StreamManager}.cpp` |
| device | `device/*.h` | `src/device/{AudioDeviceHost,AudioFiles}.cpp` |
| bridges | `banks/BankSerialization.h`, `bridge/CyphysBridge.h` | `src/bridge/*.cpp` (opt-in) |
