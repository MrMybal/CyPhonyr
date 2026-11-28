// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CyPhonyr::Device smoke test on the miniaudio *null* backend: a real callback thread drives
// AudioEngine::renderAudioBlock() with no sound card present.
#include "TestHarness.h"
#include "cyphonyr/CyPhonyr.h"
#include "cyphonyr/device/AudioDeviceHost.h"
#include <chrono>
#include <thread>
using namespace cyphonyr;

CY_TEST(nullBackendDrivesEngine) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize());
    CY_CHECK_OK(engine.setDebugTone(440, -20));
    AudioDeviceHost host;
    DeviceHostConfig cfg;
    cfg.nullBackend = true;
    const auto opened = host.open(engine, cfg);
    if (opened != Status::ok) {
        std::printf("    null backend unavailable here (%s): skipped\n", toString(opened));
        return;
    }
    CY_CHECK_OK(host.start());
    for (int i = 0; i < 100 && engine.renderedFrames() < 4800; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CY_CHECK_OK(host.stop());
    host.close();
    CY_CHECK(engine.renderedFrames() >= 4800);
}

CY_TEST_MAIN("DeviceNullBackend")
