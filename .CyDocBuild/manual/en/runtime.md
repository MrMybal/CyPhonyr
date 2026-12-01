---
id: runtime
title: Runtime and threading
description: Connect game updates, audio rendering and resource lifetime.
section: Manual
order: 3
revision: 2
parent: overview
---

## Thread ownership {#threads}

Use one game/control producer and one audio consumer. Lock-free SPSC queues transfer commands, notifications and telemetry. Initialize and shut down with the audio thread stopped.

| Thread | Responsibilities |
| --- | --- |
| Game | Register content; create emitters; set parameters; call `update(dt)` |
| Audio | Call `renderAudioBlock(out)` or `renderOffline(buffer, frames)` |
| Loading | Read/write banks and import audio; hand completed data to the game thread |
| Physics | Queue contacts for the game thread to call `onContact()` |

The audio path uses prepared storage and must not allocate, lock, perform I/O or throw. Allocate output buffers and prepare custom DSP beforehand. Render functions return `Status`; handle failures outside the callback.

## Game frame {#frame-loop}

Set listener/emitter transforms and gameplay parameters, forward queued physics contacts, then call `update(dt)`. It scores voices, runs the acoustic budget, updates modulation, dispatches notifications and reclaims acknowledged resources.

Positions are `cyskalyr::DVec3` in centimetres, in Cyngine's frame (+X forward, +Y right, +Z up). Pass world transforms without narrowing them to float. The engine subtracts positions in double, rotates into listener space, then converts to float. Velocities are `cyskalyr::Vec3` in cm/s and orientations `cyskalyr::Quat`. Up to four listeners are supported.

~~~cpp
// Game thread; transform values come from the host.
engine.setListener(0, {.orientation = cameraRot, .position = cameraPos, .velocity = cameraVel});
engine.setRtpc(cyphonyr::RtpcId{"engine_rpm"}, rpm, vehicleEmitter);
engine.update(dt);
const auto levels = engine.telemetry();
~~~

## Output and lifetime {#lifetime}

`renderAudioBlock()` overwrites a block with `outputChannels()` channels. Host callbacks are split into chunks of at most `blockFrames`. `renderOffline()` requires a preallocated buffer of sufficient size.

`unregisterSound()`, `unregisterSnapshot()` and `unregisterMusicSegment()` retire resources through the audio thread. Snapshots and active segments fade before acknowledgement. Continue rendering and calling `update()` to complete reclamation; do not assume immediate reuse of IDs.

A geometry provider must outlive the engine or be detached with `setAcousticProvider(nullptr)`. Stop the audio device before `shutdown()`. Inspect drops and underruns through [telemetry](doc:voices#telemetry).
