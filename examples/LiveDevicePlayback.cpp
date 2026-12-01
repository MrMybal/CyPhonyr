// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Live playback through CyPhonyr::Device (CyAudioCore::Devices / miniaudio, plugins OFF).
//   LiveDevicePlayback            -> default output device, 5 s orbiting source
//   LiveDevicePlayback --null     -> miniaudio null backend (no sound card required)
//   LiveDevicePlayback --list     -> enumerate output devices
#include "cyphonyr/CyPhonyr.h"
#include "cyphonyr/device/AudioDeviceHost.h"
#include <chrono>
#include <cyskalyr/core/Math.h>
#include <cstdio>
#include <cstring>
#include <thread>
using namespace cyphonyr;

int main(int argc, char** argv) {
    bool null = false, list = false;
    for (int i = 1; i < argc; ++i) {
        null = null || std::strcmp(argv[i], "--null") == 0;
        list = list || std::strcmp(argv[i], "--list") == 0;
    }
    if (list) {
        std::vector<OutputDeviceInfo> devices;
        if (AudioDeviceHost::enumerateOutputs(devices, null) != Status::ok)
            return 1;
        for (const auto& d : devices)
            std::printf("%s %s\n", d.isDefault ? "*" : " ", d.name.c_str());
        return 0;
    }
    EngineConfig cfg;
    cfg.outputMode = OutputMode::binaural;
    AudioEngine engine;
    if (engine.initialize(cfg) != Status::ok)
        return 1;
    const auto e = engine.createEmitter({.position = {200, 0, 0}}); // 2 m ahead (cm)
    VoiceDesc d;
    d.procedural = {ProceduralKind::sine, 440, .2f};
    d.emitter = e;
    (void)engine.playVoice(d);
    AudioDeviceHost host;
    DeviceHostConfig dc;
    dc.nullBackend = null;
    if (const auto s = host.open(engine, dc); s != Status::ok) {
        std::printf("cannot open the output device: %s\n", toString(s));
        return 1;
    }
    (void)host.start();
    const auto start = std::chrono::steady_clock::now();
    for (;;) { // game loop at ~60 Hz: the device thread calls renderAudioBlock()
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (t > 5)
            break;
        (void)engine.setEmitter(e, {.position = {200 * cyskalyr::cos(t * 2), 200 * cyskalyr::sin(t * 2), 0}}); // circling clockwise
        engine.update(1.0 / 60.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    (void)host.stop();
    const auto st = host.stats();
    host.close();
    std::printf("%u callbacks, %u errors, %u xruns, max callback %.0f us, %llu frames rendered\n", st.callbacks,
                st.callbackErrors, st.xruns, double(st.maximumCallbackNanoseconds) / 1000.0,
                (unsigned long long)engine.renderedFrames());
    return 0;
}
