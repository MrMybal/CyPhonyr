---
id: banks
title: Sound banks and streaming
description: Package content, stream long assets and unload resources.
section: Manual
order: 8
revision: 1
parent: runtime
---

## Content pipeline {#pipeline}

Build `SoundBankData` with sounds, cues, events, RTPCs, switches, snapshots, concurrency groups and music segments. Device's `importSoundFile()` imports audio. `saveBankFile()` writes native `.cybank` v1 with per-section CRC-32 and atomic saving.

Read with `loadBankFile()` on a loading thread, then call `engine.loadBank()` on the game thread. Check each `Status`. Loading registers content and merges cues/events into the immutable engine catalog. The native codec requires neither CyKive nor CyFold.

`unloadBank()` stops instances started by the bank's cues, removes catalog entries, retires sounds/segments/snapshots and unpins stems after acknowledgement. Continue the [frame and render loop](doc:runtime#lifetime) through deferred reclamation.

## RAM or streaming {#streaming}

`registerSound()` copies planar PCM into prepared sample data on the game thread. Use RAM for short effects and music stems. Long ambiences can use `SoundStorage::stream`, `registerStreamFile()` (Device), or `registerStreamSound()` with a custom `StreamSourceFactory`.

Each voice opens its own source on the game thread. `StreamManager` fills read-ahead SPSC rings on its I/O thread; the callback consumes them without taking the I/O mutex. Synchronous filling is available for controlled offline workflows.

Streams resample to engine rate with pitch and Doppler. Keep source rates between half and twice the engine rate for the designed headroom. Unity ratio uses a direct copy path. Inspect `streamStats()` and size read-ahead buffers for source latency.

## Extension interfaces {#extensions}

`ISoundBankCodec` replaces serialization; `IPayloadCompressor` provides compression. Inject custom implementations without bridge targets. Header/CRC failures return `format_error`, `version_mismatch` or `checksum_mismatch`; handle loading failures before publishing content to the engine.
