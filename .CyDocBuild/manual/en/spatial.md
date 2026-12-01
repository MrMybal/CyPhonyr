---
id: spatial
title: Spatial audio and acoustics
description: Select output modes and connect geometry and physics contacts.
section: Manual
order: 7
revision: 2
parent: runtime
---

## Output modes {#outputs}

Set `EngineConfig::outputMode` before initialization: `binaural`, `stereo`, `quad`, `surround51` or `surround71`. Output channel count follows this setting.

| Path | Behavior |
| --- | --- |
| Near binaural | Analytic HRTF; no dataset required |
| Near binaural with a CYHRTF02 model | NeuralHRTF below `neuralDistance` (default 4,000 cm) |
| Far binaural on HOA buses | Shared ACN/SN3D ambisonic field, order up to 7; default order 3 beyond 6,000 cm |
| Speakers | Two-dimensional VBAP; LFE excluded from spatial panning |

Provide model bytes through `SpatializerConfig::neuralModel`. Predictions/filter design normally run on a worker; analytic HRTF is used until a design arrives. Asynchronous designs prevent bit-reproducibility. Synchronous design helps offline capture but adds render cost.

Mode changes crossfade. Doppler uses source/listener radial velocities and modifies pitch, including streams. Air absorption adds distance-dependent lowpass filtering. Spatial stereo assets downmix to mono.

## Geometry {#geometry}

Implement `IAcousticGeometryProvider::traceOcclusion()` and optionally `queryRoom()` and `traceReflections()`. Install with `setAcousticProvider()` and keep the provider alive until detached or engine shutdown.

Nearby audible voices are visited round-robin within `AcousticConfig::raysPerUpdate` (default 64). Low/mid/high transmission determines smoothed occlusion gain/filtering. Supplying an obstacle edge enables diffraction. `setAcousticPortals()` connects rooms; listener-room properties drive reverb. Image-source early reflections add delayed, directionally panned paths.

## Physics audio {#physics}

Register `PhysicsMaterialDesc` values, add material-pair `ImpactSoundRule` values, then forward `ContactImpactEvent` on the game thread. Contacts use units derived from the centimetre: impulse in kg.cm/s (1 N.s = 100 kg.cm/s), speeds in cm/s, normal force in kg.cm/s². Impacts above threshold trigger a contact exciter and modal resonator. Persistent contacts above the slide threshold drive sliding/rolling; end events or 250 ms without updates release them.

Rules set thresholds/cooldowns and may trigger a cue with `physics_impulse` as an instance RTPC. Contact voices end on virtualization. Queue contacts from the physics thread. CyphysBridge remains a skeleton; custom providers and forwarding are usable now.
