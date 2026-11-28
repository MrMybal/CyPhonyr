---
id: voices
title: Voices and mixing
description: Budget voices, manage concurrency and shape the mix.
section: Manual
order: 5
revision: 1
parent: runtime
---

## Physical and virtual voices {#virtualization}

Defaults are 64 physical voices, 4,096 voice records and 8,192 emitters. Physical voices own DSP slots. Virtual voices retain their clocks, resuming at the current position on promotion.

Each `update()` scores voices by audibility and priority. Voices below the default -70 dB threshold stay virtual. Hysteresis favors existing physical voices. Promotion/demotion use 10 ms fades by default. Set capacities and `VirtualizerConfig` before initialization.

## Concurrency {#concurrency}

`ConcurrencyGroupDesc` limits instances and sets cooldown and steal fades. Policies are `rejectNew`, `stealOldest`, `stealQuietest` and `stealFarthest`. The quietest policy may reject a quieter newcomer. Global exhaustion can return `capacity_exceeded`; handle failure when starting sounds.

## Buses, snapshots and ducking {#mixer}

SFX, Music, Dialogue, Ambience, UI and Reverb route into Master by default. Master has a limiter; Reverb uses an FDN. `MixerDesc` defines parents, sends and ducking rules at initialization.

`setBusVolume()` ramps gain. `registerSnapshot()` defines bus offsets and lowpass changes; `pushSnapshot()` and `popSnapshot()` crossfade contributions. Stacked volume offsets add in weighted dB; cutoffs combine by the lowest weighted logarithmic cutoff. `unregisterSnapshot()` fades and retires the data.

Ducking measures a sidechain bus and smooths gain with attack/release. Dialogue ducks Music by 9 dB by default. Use snapshots for pause/underwater states and ducking to preserve speech clarity.

## Telemetry {#telemetry}

Read `telemetry()` on the game thread after `update()`: voice states/modes, master true peak/RMS, limiter reduction, ducking, block timings, queue drops and stream underruns. `streamStats()`, `acousticStats()` and `physicsAudioStats()` add subsystem detail.

For command drops, reduce traffic or enlarge the prepared queue. For stream underruns, inspect source I/O and read-ahead capacity before increasing physical voices.
