# Spatialisation, acoustics and physics audio

## Spatial renderers (`SpatialMode`)

| Output | Mode | CyDSP module |
| --- | --- | --- |
| `binaural` near | `hrtf` | `HrirBinaural` on a shared `HrtfSet` built from `analyticHrirs` on a spherical Fibonacci grid (no data file needed) |
| `binaural` near (< `neuralDistance`) with a model | `neuralHrtf` | `NeuralBinaural` + `NeuralHrtfModel` (CYHRTF02 bytes in `SpatializerConfig::neuralModel`); `predict` + `designNeuralHrtf` run on a worker thread, designs are published lock-free and applied with `setDesign` (analytic HRTF until the first design) |
| `binaural` far (> `hoaDistance`, bus `spatialHoa`) | `hoa` | `ambisonicCoefficients` (ACN/SN3D, order ≤ 7) into a per-bus field, one `HoaBinaural` decode per bus — constant cost |
| stereo / quad / 5.1 / 7.1 | `vbap` | `VbapLayout` (2D, nearest fallback; LFE excluded) |

Mode changes are crossfaded over one block. Direction updates use the renderer transition
(`directionTransitionMs`). Doppler: `detail::DopplerModel` (`src/engine/Propagation.h`,
the formula of `cydsp::DopplerPlan` in cm/s with exact functions) with source/listener
radial velocities in the listener frame, folded into the voice pitch. Air absorption:
`cydsp::airMedium` + `acousticTravel` → per-voice lowpass (distances converted to metres at
the CyDSP boundary, `src/core/DspFrame.h`).

## Geometric acoustics (`IAcousticGeometryProvider`)

The host implements `traceOcclusion` (batched), optionally `queryRoom` and
`traceReflections`. Every update the engine takes the nearest audible spatial voices and
visits them round-robin within `AcousticConfig::raysPerUpdate` (occlusion = 1 ray, each
reflection = 1, portal room query = 1).

* **Occlusion**: band transmission (250 Hz / 2 kHz / 8 kHz) → gain (low band) + lowpass
  matched to the high/low ratio, smoothed (`occlusionSmoothingMs`) then ramped.
* **Diffraction**: when a blocked path has an edge, `cydsp::DiffractionFilter` (thin-screen)
  replaces the transmission path (crossfaded).
* **Portals**: `setAcousticPortals(rooms, portals)` prepares a `cydsp::AcousticPortalGraph`;
  sources in another room get the routed band gains.
* **Rooms → reverb**: `cydsp::estimateRoomResponse` (Eyring) of the listener room drives the
  reverb bus `FdnReverb` parameters.
* **Early reflections**: image sources → `cydsp::AcousticPathRenderer` per slot (relative
  delay, distance spread, wall band gains), panned by arrival direction.

`CyPhonyr::CyphysBridge` (OFF) will implement the provider with Cyphys
`QueryComplexity::Visibility` raycasts; Core never depends on it.

## Physics audio

`registerPhysicsMaterial` (modal fundamental, decay, plate/membrane, mass, stiffness,
friction, roughness) + `addImpactRule(materialA, materialB|any)` + `onContact(event)`:

* impacts (`begin`, impulse ≥ `minImpulse`, per-contact cooldown) start a contact voice:
  `cydsp::ContactExciter::strike(impulse)` → `cydsp::ModalResonator` → normal spatial
  voice. Output is linear in the impulse (energy ∝ impulse²; tested ratio 2.00 for 2×).
* persistent contacts above `slideThreshold` drive a continuous sliding/rolling exciter
  (normal force, slide speed), released on `end` or after 250 ms without updates.
* optional cue per rule, started with the instance RTPC `physics_impulse` = impulse.

Validated by `tests/SpatialAcousticRegression.cpp`.

Physics quantities are in units derived from the centimetre (as everywhere in Cyngine):
impulse kg.cm/s (1 N.s = 100 kg.cm/s), speeds cm/s, normal force kg.cm/s² (1 N = 100
kg.cm/s²), stiffness kg/s² (the same number as N/m), roughness spacing cm. They are converted
to SI once, when the exciter is driven (`src/core/DspFrame.h`).
