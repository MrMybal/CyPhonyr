---
id: music
title: Interactive music
description: Synchronize stems, transitions and stingers to the sample grid.
section: Manual
order: 6
revision: 1
parent: runtime
---

## Segments and stems {#segments}

`MusicSegmentDesc` contains up to eight RAM stems, a tempo map, length in beats, exit cue, loop flag and bus. Register with `registerMusicSegment()` and start with `playMusic()`. Stems share a deck clock and remain sample-synchronous.

`setMusicStemVolume(index, dB, fadeMs)` smoothly changes a layer and persists across segments. Prepare matching stem lengths and musical alignment. See `InteractiveMusicAndSnapshots` for a complete example.

## Scheduling {#transitions}

`TempoMap` converts beats directly into absolute frames, avoiding accumulated rounding drift. It supports tempo/metre changes, with `nextBeatFrame()`, `nextBarFrame()` and `barBeatAt()` helpers.

`transitionMusic()` selects a target, synchronization and fade durations. `MusicSync` accepts `immediate`, `nextBeat`, `nextBar` and `exitCue`. The audio block splits at the exact transition sample. The previous deck can continue as a fading tail; up to two tails are supported.

`triggerStinger()` schedules a one-shot at the chosen boundary. `stopMusic(fadeMs)` fades the decks. A stinger is a sound; a segment groups synchronized stems.

## Callbacks and retirement {#callbacks}

`setMusicCallback()` receives beat, bar and segment notifications on the game thread during `update()`, with their absolute sample frame. Delivery occurs at a later game frame; use the sample-frame value for exact timing.

`unregisterMusicSegment()` fades decks using the segment, waits for audio acknowledgement and unpins its stems. This does not wait for a beat/bar. Bank unload also retires segments and snapshots. Continue rendering and updating through deferred reclamation.
