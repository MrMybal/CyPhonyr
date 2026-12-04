---
id: tracing
title: Trace with CyInsightLib
description: Capture CyPhonyr CPU scopes and runtime counters from your application.
section: Manual
order: 12
revision: 1
parent: runtime
---

## Enable and capture {#enable}

Build with `CYPHONYR_TRACE=ON`, or use the source checkout's helper:

```sh
python scripts/validate.py --trace
build/windows-x64-local-trace/Release/TraceCapture.exe build/example.cytrace
```

Linux uses `build/linux-x64-local-trace/TraceCapture`. The example renders 128 blocks
and writes the supplied `.cytrace` file. `python scripts/build.py --trace` builds
without running the validation suites. Trace builds use a separate directory.

CyPhonyr reuses the application's CyInsightLib target or an installed 0.1.1 package;
otherwise CMake fetches version 0.1.1 (tag `v0.1.1`, commit
`bc844721f2c1be0d037cc506be4f7d0d921329a4`) from its public GitHub repository. An offline
checkout can be supplied through `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB`.

When CyDSP and CyAudioCore are built from source (the local presets), they are
instrumented too and emit into the same session. CyAudioCore 0.2.1 records
`CyAudioCore.AudioFileReader.*` / `AudioFileWriter.*` when CyPhonyr reads or writes audio
files. CyDSP 0.4.7 instruments `Gain`, `Biquad`, `RealFft` and `TimeStretch`, which
CyPhonyr's render path does not call today, so no `CyDSP.` scope appears yet. Set
`CYPHONYR_TRACE_CYDSP=OFF` or `CYPHONYR_TRACE_CYAUDIOCORE=OFF` to leave either out. An
installed package keeps the mode it was built with.

## Application-owned session {#session}

The application starts `cyi::Session` with a `cyi::Config`, while CyPhonyr only emits
into that session. An empty `config.file` enables live-only collection. The runnable
`examples/TraceCapture.cpp` shows startup, frame boundaries and shutdown. Work still
executes when trace startup fails.

Read `session.Read()` on a control/UI thread; it may allocate and lock. Use the
background collector, or call `Pump()` from a control thread when it is disabled.
Destroy the engine and join its audio/streaming workers before `Stop()`. Keep one
compatible shared runtime across the application and its instrumented modules;
Windows needs one `CyInsightLib.dll` beside the executable.

## Scopes and values {#metrics}

Scopes beginning with `CyPhonyr.` cover updates, events, virtualization, banks,
rendering, mixing, music, spatial decoding, streaming and device callbacks. Only
CyPhonyr is instrumented; dependency internals are not included. The application
owns frame boundaries and its own thread names.

At the telemetry interval (50 ms by default), values expose voice counts, block
nanoseconds, front left/right peak/RMS maxima, limiter reduction, promotions/demotions,
command/notification drops and stream statistics. Gauges show the last publishing
engine if several engines coexist. Scopes are separated by site and thread.

Callback failures generate a `CyPhonyr.Device` error log. Check CyInsightLib's
`Snapshot::dropped` to detect exhausted trace buffers; this differs from engine
queue drops. Increase ring/thread capacities before starting the session as needed.
Instrumentation adds CPU work even though producers do not allocate or block.

## Disable tracing {#disable}

`CYPHONYR_TRACE=OFF` is the default: no CyInsightLib lookup/download, runtime link or
evaluation of trace arguments. Rebuild to change modes. `python scripts/validate.py`
validates the normal uninstrumented configuration. Installed trace packages expose
`CyPhonyr_HAS_TRACE=ON` and require a compatible CyInsightLib package at consumption.
