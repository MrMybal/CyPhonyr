---
id: troubleshooting
title: Troubleshooting and limits
description: Diagnose silence, underruns and integration limitations.
section: Manual
order: 10
revision: 1
parent: overview
---

## No sound {#silence}

Check initialization, bank loading and event statuses. Match event/sound IDs to loaded content. Call `update()` before rendering, allocate enough output frames and match `outputChannels()`.

For live output, check device open/start and sample-rate agreement. The `--null` backend intentionally produces no hardware sound. For silent spatial sources, inspect distance, attenuation, bus gain, physical/virtual state and concurrency. Try a nonspatial procedural cue to isolate output from content.

## Dropouts or rejected operations {#dropouts}

Read telemetry after `update()`. Stream underruns indicate insufficient read-ahead data: inspect source throughput, buffering and I/O scheduling. Queue drops indicate command pressure: reduce redundant updates or enlarge prepared capacity. For `capacity_exceeded`, reduce content pressure or raise configured limits before initialization. Retired resources remain unavailable until render acknowledgement and a subsequent update.

## Compatibility and limits {#limits}

Windows x64/MSVC and Linux x64/GCC are the established targets. macOS, Android and Clang are not validated for this version; an Android helper and preset are provided. Test live hardware on your actual device.

NeuralHRTF receives worker designs asynchronously and is not bit-reproducible. For reproducible offline capture, use analytic HRTF or synchronous neural design, accounting for added render cost. Spatial voices downmix stereo to mono. Early reflections are panned rather than HRTF-rendered. Physics contact voices end on virtualization.

Retiring active music segments/snapshots fades immediately instead of waiting for musical boundaries. CyKive, CyFold and Cyphys bridges are skeletons returning `unsupported` for unimplemented operations.

## Report an issue {#issues}

Use the [issue tracker](https://github.com/MrMybal/CyPhonyr/issues). Include version, platform/compiler, output mode, relevant statuses and a minimal reproducible example. Describe expected and observed behavior without attaching private assets or local configuration.
