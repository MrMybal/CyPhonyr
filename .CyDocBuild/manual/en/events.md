---
id: events
title: Events, cues and RTPCs
description: Build reusable sound behavior controlled by gameplay.
section: Manual
order: 4
revision: 1
parent: runtime
---

## Catalog and instances {#catalog}

Build an `EventCatalog` with `EventRegistry` and publish it through `setCatalog()`, or load a bank containing events. The catalog is immutable; hot-swapping leaves existing instances attached to their original catalog.

`postEvent(EventId, emitter)` executes ordered actions and returns a `PlayingInstance` grouping voices started by its cue actions. Keep it to stop the instance, override RTPCs or move it. IDs such as `EventId{"Play_Footstep"}` use stable 64-bit FNV-1a hashes.

Actions play/stop cues, set switches/states/RTPCs, push/pop snapshots, change bus volume and control music. Check the optional status output if event posting fails.

## Cue graphs {#cues}

`CueDesc` stores a flat array of nodes, child indices and a root. `CueBuilder` helps construct it. A cue also defines bus, priority, concurrency group, attenuation, reverb send, fade-in and spatial behavior.

| Node | Behavior |
| --- | --- |
| `wave` | RAM or streamed sound |
| `procedural` | Sine, noise or DC |
| `random` | Weighted selection; `avoidRepeat` excludes recent choices |
| `sequence` | Advance per trigger; loop or hold the final child |
| `switchNode` | Select by emitter/global switch, with a default child |
| `blend` | Equal-power crossfade over an RTPC |
| `layer` | Play all children |

Volume/pitch may have per-trigger random variations. Random/sequence state persists per cue, seeded by `EngineConfig::randomSeed`. `ParameterBinding` maps RTPC curves to volume, pitch, lowpass or reverb send. Static values resolve at trigger time; blend weights and bindings update each game frame.

## Parameters {#parameters}

Define ranges, defaults and smoothing with `RtpcDesc`. Override precedence is instance, emitter, then global. `setRtpc()` sets a target; game-side smoothing and per-sample gain/pitch ramps prevent abrupt steps. The default audio ramp is 20 ms.

Curves support linear, exponential, logarithmic and monotone piecewise spline interpolation. Switch groups have defaults. `setSwitch()` can target an emitter; `setState()` is global. For a vehicle, use an emitter RTPC for RPM and a switch for surface material.
