# Voices, virtualisation, concurrency and mixer

## Voices

`EngineConfig::maxVirtualVoices` (default 4096) voice records and `maxPhysicalVoices`
(default 64) DSP slots. A voice is **physical** when it owns a slot (renders audio) and
**virtual** otherwise: its clock keeps running (sample position, procedural phase, stream
consumption), so a promotion resumes exactly where the sound would be.

## Scoring (game thread, every `update`)

`audibility = voiceGain × busGain × distanceGain(LWC relative distance in cm,
detail::distanceGain) × occlusionGain`, `score = audibility × 2^((priority − 128)/16)`
(a 256-entry table built at compile time with `cyskalyr::exp2`; the bus gains are cached and
refreshed by `setBusVolume`). Every term uses CySkalyr's exact functions, so the same scene
selects the same physical voices on every platform. Voices under
`VirtualizerConfig::inaudibleThresholdDb` (−70 dB) never take a slot. `VoiceSelector`
picks the best `maxPhysicalVoices` with `nth_element` (deterministic tie-break by index);
physical voices get a ×1.25 hysteresis bonus.

Transitions are click-free: demotion fades the slot gain to 0 over `demoteFadeMs` (10 ms)
before releasing it, promotion fades in over `promoteFadeMs`. Slots are handed back to the
game thread by notification, so a slot is never shared.

## Concurrency groups

`ConcurrencyGroupDesc { maxInstances, policy, cooldownMs, stealFadeMs }` with policies
`rejectNew`, `stealOldest`, `stealQuietest` (rejects a quieter newcomer), `stealFarthest`.
When the global voice table is full the weakest voice is retired and the request reports
`capacity_exceeded`.

## Mixer

`MixerDesc` (default: Master[limiter] ← SFX, Music, Dialogue, Ambience, UI, Reverb[FDN]) is
compiled into a `cydsp::MultiBusGraph`: one external input and one node per bus, child →
parent edges, aux sends, and a sidechain input bus for each `DuckingRule`. A node applies,
in order: reverb (`FdnReverb`, 100 % wet), snapshot lowpass (`TptFilter`), ducking, a
per-sample gain ramp (volume + snapshots + ducking), and the master limiter (`Dynamics`).

* **Snapshots** stack; each has a weight ramped per block toward 0/1 (fade times);
  volume offsets add (weighted dB), cutoffs combine as the lowest weighted log-cutoff.
* **Ducking**: peak `BallisticsFilter` on the sidechain → static law
  (`duckingGainDb`) → dB smoothing with attack/release.
* **Telemetry** (`AudioEngine::telemetry()`): voices per state/mode, master true peak
  (4× oversampled) and RMS, ducking dB, limiter reduction, block timings, queue drops,
  stream underruns.

Validated by `tests/VoiceAndMixerRegression.cpp`: 2 000 emitters → exactly the 32 nearest
physical, virtual clocks within 2e-5, click-free demotion/snapshots, −9 dB ducking ± 0.5 dB,
every concurrency policy, bit-exact reruns.
