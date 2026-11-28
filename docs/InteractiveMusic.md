# Interactive music

## Tempo map

`TempoMap` (segments `{startBeat, bpm, beatsPerBar}`) converts beats to frames with
`round(segmentStart + (beat − startBeat) · 60 · rate / bpm)` — computed from the beat, never
accumulated, so there is no drift (frame of beat 100 000 at 128 bpm / 44.1 kHz is exact).
`nextBeatFrame(frame, grid)`, `nextBarFrame`, `barBeatAt` handle tempo/metre changes.

## Segments and stems (vertical layering)

`MusicSegmentDesc { stems (RAM sounds, ≤ 8), tempo, lengthBeats, exitCueBeat, loop, bus }`.
All stems of a segment are read from the same deck clock, so they are sample-synchronous
(the regression sums a stem and its inverse to exactly 0.0). `setMusicStemVolume(stem, dB,
fade)` raises/lowers layers smoothly and persists across segments.

## Transitions (horizontal)

`transitionMusic({target, sync, fadeOutMs, fadeInMs})` with `immediate`, `nextBeat`,
`nextBar`, `exitCue`. The boundary frame is computed on the audio thread from the current
deck; the block is split at that exact sample: the new segment's first sample lands on the
boundary, the previous deck either stops there or keeps playing as a fading post-exit tail
(up to two tails). `triggerStinger({sound, sync})` schedules a one-shot on the next beat/bar.

## Callbacks

Beats, bars, segment starts and stops are pushed by the audio thread and delivered by
`update()` to `setMusicCallback(fn)` on the game thread, with their absolute sample frame.

Validated by `tests/EventAndMusicRegression.cpp` (bar/beat landing sample, stinger on the
beat, tails, exit cue, callbacks on the 24 000-frame grid).
