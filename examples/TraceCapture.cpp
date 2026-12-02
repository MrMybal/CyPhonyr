// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/CyPhonyr.h"
#include <cstdio>
#if CYPHONYR_TRACE
#include <CyInsightLib/CyInsight.hpp>
#endif

// The application owns the session; CyPhonyr only emits into it.
static int renderScene() {
    cyphonyr::AudioEngine engine;
    cyphonyr::EngineConfig config;
    config.streaming.synchronous = true;
    if (engine.initialize(config) != cyphonyr::Status::ok)
        return 1;
    cyphonyr::VoiceDesc tone;
    tone.procedural = {cyphonyr::ProceduralKind::sine, 440, .1f};
    if (!engine.playVoice(tone).valid())
        return 2;
    cydsp::AudioBuffer<float> output;
    if (output.resize(2, 256) != cydsp::Status::ok)
        return 3;
    for (std::uint64_t frame = 0; frame < 128; ++frame) {
#if CYPHONYR_TRACE
        CYI_FRAME_BEGIN(frame);
#endif
        engine.update(256.0 / config.sampleRate);
        if (engine.renderOffline(output, 256) != cyphonyr::Status::ok)
            return 4;
#if CYPHONYR_TRACE
        CYI_FRAME_END();
#endif
    }
    // Destruction stops the library's workers before the application ends tracing.
    return 0;
}

int main(int argc, char** argv) {
#if CYPHONYR_TRACE
    cyi::Session session;
    cyi::Config config;
    config.file = argc > 1 ? argv[1] : "CyPhonyr.cytrace";
    config.events_per_thread = 16384;
    std::string error;
    const bool tracing = session.Start(config, error);
    if (!tracing)
        std::fprintf(stderr, "Trace unavailable: %s\n", error.c_str());
    CYI_THREAD_NAME("Application");
#else
    (void)argc;
    (void)argv;
#endif
    const int result = renderScene();
#if CYPHONYR_TRACE
    session.Stop();
    if (tracing) {
        const auto snapshot = session.Read();
        std::printf("Trace: %s, events: %llu, dropped: %llu\n", config.file.c_str(),
                    static_cast<unsigned long long>(snapshot.events),
                    static_cast<unsigned long long>(snapshot.dropped));
        if (!snapshot.error.empty())
            std::fprintf(stderr, "%s\n", snapshot.error.c_str());
        if (result == 0 && (!snapshot.error.empty() || snapshot.dropped != 0))
            return 5;
    }
    if (!tracing && result == 0)
        return 5;
#else
    std::puts("CyPhonyr rendered 128 blocks (tracing disabled).");
#endif
    return result;
}
