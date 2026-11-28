# Real-time contract

`AudioEngine::renderAudioBlock()` / `renderOffline()` (the audio callback path) never:

* allocates or frees memory (`new`, `delete`, `malloc`, container growth),
* locks a mutex, waits on a condition variable or performs a system call that may block,
* touches a file, a socket or the console,
* throws (every function on the path is `noexcept`; errors are `Status` values).

## How it is enforced

| Mechanism | Where |
| --- | --- |
| Every container sized in `initialize()` (`reserve`/`resize`), dense lists swap-removed | `src/engine/AudioEngine.cpp` |
| Game → audio: `CommandQueue<Command>` on `cydsp::SpscQueue` (128-byte POD commands) | `core/CommandQueue.h`, `src/engine/Commands.h` |
| Audio → game: `CommandQueue<Notification>` + `CommandQueue<Telemetry>` | `src/engine/AudioThread.cpp` |
| Immutable data published by pointer, reclaimed after an audio acknowledgement (sounds, snapshots, segments) | `unregisterSound` → `soundReleased` |
| CyDSP processors prepared up-front; only `process/reset/set*` are called on the audio thread (CyDSP contract) | `src/spatial`, `src/mixer` |
| Streaming: lock-free SPSC rings with atomic frame counters; the audio thread never takes the I/O mutex | `src/banks/StreamManager.cpp` |
| NeuralHRTF predict + filter design on a worker thread (SPSC requests/results); the callback only applies designs | `src/spatial/SpatialRenderer.cpp` |
| Streams resampled from the ring with a per-stream prepared `cydsp::Resampler` | `StreamManager::readResampled` |
| Snapshot / segment removal: fade on the audio thread, acknowledgement, then release on the game thread | `retireSnapshot`, `musicForget` |

## Proof

`tests/RealtimeAllocationRegression.cpp` replaces every global `operator new/delete`
(plain, array, nothrow, aligned) and counts calls made inside a `RealtimeScope` wrapped
around `renderOffline()`. It fails on the first allocation. Scenarios:

1. 2 000 moving emitters virtualised onto 64 voices, stealing, snapshots, ducking (2 000 blocks)
2. 16 blend-cue instances driven by a slewed RTPC + interactive music (3 000 blocks)
3. streamed voices with threaded read-ahead, demotions/promotions (3 000 blocks)
4. **10 000 complete blocks**: 64 physical spatial voices (HRTF + NeuralHRTF near, HOA order 7
   far field), occlusion/diffraction/portals/early reflections/room reverb, physics impacts
   and sliding contacts, snapshots, ducking, music transitions.

Result: **0 allocation, 0 deallocation** in every scenario.

## Budgets

Measured by `tests/Measurements.cpp` (48 kHz, 256 frames = 5 333 µs) — see
[Validation.md](Validation.md). Game-side costs (ray budget `AcousticConfig::raysPerUpdate`,
virtualisation O(N) + `nth_element`) are outside the callback.

## Rules for contributors

* Anything that may allocate goes on the game thread and is handed over as a pointer to an
  immutable object or as a command.
* New audio-thread state must be sized in `initialize()` and covered by the allocation test.
* Audio-thread functions are `noexcept`; ignore or count failures, never throw.
