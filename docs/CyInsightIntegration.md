# CyInsightLib tracing in CyPhonyr

CyPhonyr optionally emits CPU scopes, numeric observations and callback errors into
the application's CyInsightLib session. Only CyPhonyr sources are instrumented.
The engine never starts a session, owns a trace file or calls `Read()`/`Pump()`.

## Build and capture

```sh
python scripts/validate.py --trace
build/windows-x64-local-trace/Release/TraceCapture.exe build/example.cytrace
```

Use the existing dependency layout described in the README. The validation script
builds the normal dependencies, runs the suites and installs to `build/install-trace`.
`python scripts/build.py --trace` performs just configure/build; `--install` also
installs. Linux uses `build/linux-x64-local-trace/TraceCapture` instead of the Windows
executable. Trace files are ignored by Git.

The equivalent CMake switch is `-DCYPHONYR_TRACE=ON`. Use a separate build directory
from an uninstrumented build. Tracing is independent of Debug/Release optimization.

CyPhonyr first reuses an existing `CyInsightLib::CyInsightLib` target, then searches
for an installed CyInsightLib 0.1.0 package. Otherwise it fetches
`https://github.com/MrMybal/CyInsightLib.git` at
`fc67532b4e4d4a848820e537b594ccb003ef3895`, the revision in the
[integration guide](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).
Git's credential manager handles access to this private repository. No credential
belongs in CMake. `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` can point at an already
checked-out copy of that revision for offline configuration.

The fetched runtime is shared. Its settings are scoped to its configuration;
CyPhonyr does not enable instrumentation in CyDSP, CyAudioCore, CySkalyr or CySokl.
An embedding application should provide its common runtime before adding CyPhonyr:

```cmake
# The application has already provided CyInsightLib::CyInsightLib.
set(CYPHONYR_TRACE ON CACHE BOOL "Trace CyPhonyr")
add_subdirectory(CyPhonyr)
target_link_libraries(app PRIVATE CyPhonyr::CyPhonyr CyInsightLib::CyInsightLib)
```

## Own the session in the application

See `examples/TraceCapture.cpp` for a runnable host. Include
`<CyInsightLib/CyInsight.hpp>` in the application and start a `cyi::Session` before
the work to measure. Set `cyi::Config::file` to a `.cytrace` path, or leave it empty
for live collection only. Work must still execute if `Start()` fails.

Only the application defines `CYI_FRAME_BEGIN`/`CYI_FRAME_END`; CyPhonyr preserves
these frame boundaries and the host's thread names. Its owned streaming and neural
workers are named `CyPhonyr.Streaming` and `CyPhonyr.NeuralHRTF`.

Read live statistics with `session.Read()` on a control/UI thread. This operation
may allocate and lock; never call it from an audio callback. With
`background_thread=false`, call `Pump()` from the control thread. Destroy the engine
and stop/join its device and workers before `session.Stop()`, and finish collection
before unloading instrumented modules.

## What is recorded

Scopes use the `CyPhonyr.` prefix: game updates, virtualization, event modulation,
bank/file loading, rendering, voice processing, music, spatial decoding, mixing,
streaming and device callbacks. There are no per-sample or per-voice scopes.
`CyPhonyr.Device` logs callback render failures.

At the engine's telemetry cadence (50 ms by default), values report physical and
virtual voices, block nanoseconds, front left/right true peak/RMS maxima, limiter reduction,
promotions/demotions, queue drops and stream underruns/active streams. These gauges
show the last publishing engine when several engines share a process. Scope
statistics remain separated by site and thread.

CyInsightLib preallocates producer rings at `Start()`. Its producers are bounded
and nonblocking; the integration test checks first-call audio allocations and
bit-identical PCM with an active session. Tracing still adds CPU work. Size
`events_per_thread` and `max_threads` for the workload, and inspect
`Snapshot::dropped` separately from CyPhonyr's queue/stream counters.

## Packages, deployment and disabling

An instrumented installed package exposes `CyPhonyr_HAS_TRACE=ON` and resolves
`find_dependency(CyInsightLib 0.1.0 CONFIG)`. All modules must resolve the same
compatible runtime. On Windows deploy one `CyInsightLib.dll` beside the application;
the repository's examples/tests copy it there. Linux uses the application's
RPATH/loader configuration; Android packages one compatible `.so` per ABI.
CyInsightLib is MIT; preserve its distributed license.

`CYPHONYR_TRACE` defaults to OFF. OFF does not look up or fetch CyInsightLib, does not
link its runtime and does not evaluate instrumentation arguments. Rebuild an
instrumented archive to remove tracing; starting/stopping a session cannot change
its compile-time mode. `python scripts/validate.py` explicitly validates OFF in the
normal build tree. `TraceDisabled` checks disabled argument evaluation and
`TraceIntegrationRegression` checks live/file capture, PCM, real-time allocation
and the Device callback when enabled. The installed consumer also checks that
the host and library use one session.
