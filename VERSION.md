# CyPhonyr versions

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
