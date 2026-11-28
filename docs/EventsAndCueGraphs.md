# Events, cue graphs and parameters

## Events

`EventDesc { id, actions[] }`; `AudioEngine::postEvent(id, emitter)` executes the actions in
order on the game thread and returns a `PlayingInstance` (all voices started by its
`playCue` actions):

| Action | Effect |
| --- | --- |
| `playCue` | resolves a cue graph into voices (spatial on the event emitter if `CueDesc::spatial`) |
| `stopCue` | stops instances of a cue (same emitter, or all) |
| `setSwitch` / `setState` | emitter-scoped switch / global state |
| `setRtpc` | global RTPC target |
| `pushSnapshot` / `popSnapshot` / `setBusVolume` | mixer |
| `playMusic` / `transitionMusic` / `triggerStinger` / `setStemVolume` / `stopMusic` | interactive music |

`EventRegistry` builds an immutable `EventCatalog` (validated). `setCatalog()` hot-swaps it;
playing instances keep a `shared_ptr` to the catalogue they came from. Loaded banks rebuild
the engine catalogue automatically.

## Cue graphs

A `CueDesc` is a flat node array (children by index, `root`), plus routing (`bus`,
`priority`, `group`, `attenuation`, `reverbSendDb`, `fadeInMs`, `spatial`). `CueBuilder`
helps author it.

| Node | Behaviour |
| --- | --- |
| `wave` | RAM or streamed sound |
| `procedural` | sine / noise / DC generators (contact voices come from the physics driver) |
| `random` | weighted pick; `avoidRepeat` excludes the last N picks (clamped to count-1) |
| `sequence` | next child per trigger, looping or holding the last |
| `switchNode` | child by switch value (emitter scope, global fallback, default child) |
| `blend` | all children play; per-child `BlendRange` equal-power crossfade over an RTPC |
| `layer` | all children play |

Every node has static `volumeDb`/`pitchSemitones`, per-trigger random variations, and
`ParameterBinding`s (RTPC → `RtpcCurve` → volume dB / pitch / lowpass Hz / reverb send).
Static values are fixed at trigger time (`ResolvedLeaf`); blend weights and bindings are
re-evaluated every `update()` (`CueState::evaluate`). Random/sequence state persists per cue
and is seeded deterministically (`EngineConfig::randomSeed`).

## Parameters

* `RtpcDesc { min, max, default, smoothingMs }` — global target slewed on the game thread
  (one-pole), then every resulting gain/pitch target is ramped per sample on the audio
  thread (`EngineConfig::parameterRampMs`, 20 ms): no zipper noise.
* Precedence: instance override (`PlayingInstance::setRtpc`) > emitter override > global.
* Curves: `linear`, `exponential`, `logarithmic`, `piecewiseSpline` (monotone cubic,
  no overshoot).
* Switch groups have a default value; states are global switches.

Validated by `tests/EventAndMusicRegression.cpp` (no-repeat windows, weighted ratios,
sequence order, switch scopes, smoothed blend crossfade, bindings, hot swap).
