// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "AllocationHook.h"
#include "TestHarness.h"
#include "cyphonyr/CyPhonyr.h"
#include <CyInsightLib/Trace.hpp>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <set>
#include <thread>
#include <vector>
#if CYPHONYR_HAS_DEVICE
#include "cyphonyr/device/AudioDeviceHost.h"
#endif
CYPHONYR_INSTALL_ALLOCATION_HOOK
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
constexpr std::size_t traceBlockCount = 64, traceBlockFrames = 256;
std::vector<float> renderScene() {
    AudioEngine engine;
    EngineConfig config;
    config.streaming.synchronous = true;
    CY_CHECK_OK(engine.initialize(config));
    SoundBankData bank;
    bank.id = BankId{"TraceScene"};
    CueBuilder cue(CueId{"Tone"});
    cue.root(cue.procedural({ProceduralKind::sine, 440, .1f}));
    cue.desc().spatial = false;
    bank.cues.push_back(cue.build());
    EventDesc event;
    event.id = EventId{"Play_Tone"};
    EventAction action;
    action.cue = CueId{"Tone"};
    event.actions.push_back(action);
    bank.events.push_back(event);
    CY_CHECK_OK(engine.loadBank(bank));
    CY_CHECK(engine.postEvent(event.id).isPlaying());
    engine.update(0);
    cydsp::AudioBuffer<float> out;
    CY_CHECK(out.resize(2, traceBlockFrames) == cydsp::Status::ok);
    std::vector<float> pcm(traceBlockCount * traceBlockFrames * 2);
    std::thread audio([&] {
        for (std::size_t block = 0; block < traceBlockCount; ++block) {
            Status status;
            {
                // Includes first-use registration on a new audio thread.
                RealtimeScope realtime;
                if (block == 0)
                    CYI_THREAD_NAME("Application.Audio");
                status = engine.renderOffline(out, traceBlockFrames);
            }
            CY_CHECK_OK(status);
            for (std::size_t ch = 0; ch < 2; ++ch)
                std::memcpy(pcm.data() + (block * 2 + ch) * traceBlockFrames,
                            out.block().channel(ch).data(), traceBlockFrames * sizeof(float));
        }
    });
    audio.join();
    engine.update(double(traceBlockCount * traceBlockFrames) / config.sampleRate);
    CY_CHECK_OK(engine.unloadBank(bank.id));
    engine.shutdown();
    return pcm;
}
struct Visitor : cyi::TraceVisitor {
    std::set<std::string> sites;
    std::uint64_t scopes = 0, framesStarted = 0, framesEnded = 0;
    void Site(const cyi::SiteInfo& site) override { sites.insert(site.name); }
    void Event(const cyi::TraceEvent& event) override {
        scopes += event.kind == cyi::Kind::Scope;
        framesStarted += event.kind == cyi::Kind::FrameBegin;
        framesEnded += event.kind == cyi::Kind::FrameEnd;
    }
};
} // namespace

CY_TEST(applicationSessionReceivesLibraryScopesWithoutChangingPcmOrAllocating) {
    const auto reference = renderScene(); // Instrumented binary with no active session.
    std::filesystem::create_directories(CYPHONYR_TEST_OUTPUT_DIR);
    cyi::Session session;
    cyi::Config config;
    config.file = (std::filesystem::path(CYPHONYR_TEST_OUTPUT_DIR) / "CyPhonyr.cytrace").string();
    config.background_thread = false;
    config.max_threads = 8;
    config.events_per_thread = 4096;
    std::string error;
    CY_CHECK(session.Start(config, error));
    CYI_THREAD_NAME("Application.Game");
    realtimeAllocations = 0;
    realtimeDeallocations = 0;
    CYI_FRAME_BEGIN(42);
    const auto captured = renderScene();
    CYI_FRAME_END();
    CY_CHECK(realtimeAllocations.load() == 0);
    CY_CHECK(realtimeDeallocations.load() == 0);
    CY_CHECK(reference.size() == captured.size());
    CY_CHECK(std::memcmp(reference.data(), captured.data(), reference.size() * sizeof(float)) == 0);
    session.Pump();
    const auto live = session.Read();
    CY_CHECK(live.error.empty());
    CY_CHECK(live.dropped == 0 && live.live_dropped == 0);
    CY_CHECK(!live.latest_scopes.empty() && !live.values.empty());
    bool voices = false;
    for (const auto& value : live.values)
        if (value.name == "CyPhonyr.Voices.physical") {
            voices = true;
            CY_CHECK(value.value.AsUnsigned() == 1);
        }
    CY_CHECK(voices);
    session.Stop();
    Visitor visitor;
    cyi::TraceSummary summary;
    CY_CHECK(cyi::ReadTrace(config.file, visitor, summary, error));
    CY_CHECK(summary.complete && summary.dropped == 0 && summary.oversized == 0);
    CY_CHECK(visitor.scopes >= traceBlockCount && visitor.framesStarted == 1 &&
             visitor.framesEnded == 1);
    for (const char* name :
         {"CyPhonyr.Audio.block", "CyPhonyr.Audio.voices", "CyPhonyr.Audio.mix",
          "CyPhonyr.Game.update", "CyPhonyr.Banks.load", "CyPhonyr.Events.postEvent"})
        CY_CHECK(visitor.sites.count(name) != 0);
}

#if CYPHONYR_HAS_DEVICE
CY_TEST(applicationSessionReceivesDeviceCallbacksAndStreamingWorker) {
    cyi::Session session;
    cyi::Config config;
    config.background_thread = false;
    config.events_per_thread = 4096;
    config.max_threads = 8;
    std::string error;
    CY_CHECK(session.Start(config, error));
    {
        AudioEngine engine;
        CY_CHECK_OK(engine.initialize());
        CY_CHECK_OK(engine.setDebugTone(440, -30));
        AudioDeviceHost host;
        DeviceHostConfig device;
        device.nullBackend = true;
        CY_CHECK_OK(host.open(engine, device));
        CY_CHECK_OK(host.start());
        for (int i = 0; i < 100 && engine.renderedFrames() < 1024; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CY_CHECK_OK(host.stop());
        host.close();
        CY_CHECK(engine.renderedFrames() >= 1024);
        engine.shutdown();
    }
    session.Stop();
    const auto live = session.Read();
    CY_CHECK(live.error.empty() && live.dropped == 0);
    bool callback = false, streaming = false;
    for (const auto& scope : live.latest_scopes) {
        callback |= scope.name == "CyPhonyr.Device.callback";
        streaming |= scope.name == "CyPhonyr.Streaming.pump";
    }
    CY_CHECK(callback && streaming);
}
#endif
CY_TEST_MAIN("TraceIntegrationRegression")
