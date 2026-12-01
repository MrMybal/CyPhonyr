// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Explicit CPU measurements (CYPHONYR_BUILD_MEASUREMENTS=ON, never run by CTest): audio
// callback cost (mean / p50 / p99 / max, microseconds) at 48 kHz / 256 frames, and the
// real-time margin = block budget / p99. Offline, no sound card.
#include "EngineFixture.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include <cyskalyr/core/Constants.h>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
struct Lcg {
    std::uint64_t s;
    double next() {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return double(s >> 11) * (1.0 / 9007199254740992.0);
    }
};
struct Walls final : IAcousticGeometryProvider {
    void traceOcclusion(std::span<const OcclusionQuery> q, std::span<OcclusionResult> r) override {
        for (std::size_t i = 0; i < q.size(); ++i) {
            r[i] = {};
            r[i].blocked = q[i].tag % 3 == 0;
            r[i].transmission = {.4f, .2f, .05f};
            r[i].hasDiffraction = q[i].tag % 6 == 0;
            r[i].diffraction = {300, 300, 40, 0};
        }
    }
    bool queryRoom(const DVec3&, AcousticRoomInfo& out) override {
        out = {1, 8e8, 6e6, {.15, .25, .35}};
        return true;
    }
    std::uint32_t traceReflections(const DVec3& s, const DVec3&, std::span<ReflectionPath> out) override {
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = {{s.x + 400.0 * double(i + 1), s.y + 300, s.z}, {.7f, .6f, .5f}};
        return std::uint32_t(out.size());
    }
};
struct Scenario {
    const char* name;
    OutputMode mode;
    unsigned hoaOrder;
    int nearVoices, farVoices;
    bool acoustics, neural;
};
std::vector<std::byte> neuralModel() {
#ifdef CYPHONYR_TEST_NEURAL_MODEL
    std::ifstream f(CYPHONYR_TEST_NEURAL_MODEL, std::ios::binary);
    std::vector<char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<std::byte> out(b.size());
    std::memcpy(out.data(), b.data(), b.size());
    return out;
#else
    return {};
#endif
}
void run(const Scenario& sc, int blocks) {
    EngineConfig cfg;
    cfg.outputMode = sc.mode;
    cfg.maxPhysicalVoices = 64;
    cfg.maxVirtualVoices = 4096;
    cfg.spatial.hoaOrder = sc.hoaOrder;
    cfg.spatial.hoaDistance = 5000;
    cfg.acoustics.reflectionsPerVoice = sc.acoustics ? 2 : 0;
    cfg.acoustics.reflectionVoices = 8;
    if (sc.neural) {
        cfg.spatial.neuralModel = neuralModel();
        if (cfg.spatial.neuralModel.empty()) {
            std::printf("%-44s skipped (no NeuralHRTF model)\n", sc.name);
            return;
        }
    }
    AudioEngine engine;
    if (engine.initialize(cfg) != Status::ok) {
        std::printf("%-44s initialization failed\n", sc.name);
        return;
    }
    Walls walls;
    if (sc.acoustics)
        engine.setAcousticProvider(&walls);
    Pcm loop(1, 48000, [](std::size_t, std::size_t i) { return float(cyskalyr::sin(double(i) * .05)) * .02f; });
    (void)engine.registerSound({SoundId{"loop"}, 48000, true, 0, 0}, loop.view());
    Lcg rng{3};
    std::vector<EmitterHandle> emitters;
    std::vector<double> radii;
    auto spawn = [&](double rmin, double rmax) {
        const double r = rmin + rng.next() * (rmax - rmin), a = rng.next() * cyskalyr::Constants<double>::twoPi;
        radii.push_back(r);
        emitters.push_back(engine.createEmitter(
            {.position = {r * cyskalyr::cos(a), -r * cyskalyr::sin(a), rng.next() * 400 - 200}, .velocity = {100, 0, 0}}));
        VoiceDesc d;
        d.sound = SoundId{"loop"};
        d.emitter = emitters.back();
        d.reverbSendDb = -9;
        d.attenuation.maxDistance = 40000;
        (void)engine.playVoice(d);
    };
    for (int i = 0; i < sc.nearVoices; ++i)
        spawn(200, 3800);
    for (int i = 0; i < sc.farVoices; ++i)
        spawn(7000, 30000);
    cydsp::AudioBuffer<float> out;
    (void)out.resize(engine.outputChannels(), 256);
    std::vector<double> us, game;
    us.reserve(std::size_t(blocks));
    game.reserve(std::size_t(blocks));
    for (int b = 0; b < blocks + 200; ++b) {
        for (int k = 0; k < 4; ++k) { // moving sources (same distance ring, new direction)
            const auto idx = std::size_t(rng.next() * double(emitters.size()));
            const auto p = radii[idx];
            const double a = rng.next() * cyskalyr::Constants<double>::twoPi;
            (void)engine.setEmitterPosition(emitters[idx], {p * cyskalyr::cos(a), -p * cyskalyr::sin(a), 0});
        }
        (void)engine.setListener(0, {.orientation = yaw(-float(b) * .01f)});
        const auto g0 = std::chrono::steady_clock::now();
        engine.update(256.0 / 48000.0); // game thread: virtualisation, geometry, acoustics
        const auto t0 = std::chrono::steady_clock::now();
        (void)engine.renderOffline(out, 256);
        const auto t1 = std::chrono::steady_clock::now();
        if (b >= 200) { // warm-up excluded
            us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
            game.push_back(std::chrono::duration<double, std::micro>(t0 - g0).count());
        }
    }
    std::sort(game.begin(), game.end());
    const double game50 = game[game.size() / 2], game99 = game[game.size() * 99 / 100];
    std::vector<double> sorted = us;
    std::sort(sorted.begin(), sorted.end());
    double mean = 0;
    for (double v : us)
        mean += v;
    mean /= double(us.size());
    const double p50 = sorted[sorted.size() / 2], p99 = sorted[sorted.size() * 99 / 100], mx = sorted.back();
    const double budget = 256.0 / 48000.0 * 1e6;
    const auto t = engine.telemetry();
    std::printf("%-44s phys %2u (hrtf %2u neural %2u hoa %2u vbap %2u)  mean %7.1f  p50 %7.1f  p99 %7.1f  max %7.1f us"
                "  margin x%.2f | update p50 %6.1f p99 %6.1f us\n",
                sc.name, t.physicalVoices, t.hrtfVoices, t.neuralVoices, t.hoaVoices, t.vbapVoices, mean, p50, p99, mx,
                budget / p99, game50, game99);
    std::printf("MEASURE name=\"%s\" mean_us=%.2f p50_us=%.2f p99_us=%.2f max_us=%.2f budget_us=%.2f margin=%.3f"
                " update_p50_us=%.2f update_p99_us=%.2f\n",
                sc.name, mean, p50, p99, mx, budget, budget / p99, game50, game99);
    std::fflush(stdout);
}
} // namespace

int main(int argc, char** argv) {
    int blocks = 2000;
    const char* only = nullptr; // --only <text>: the scenarios whose name contains <text>
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--blocks") == 0 && i + 1 < argc)
            blocks = std::max(100, std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--only") == 0 && i + 1 < argc)
            only = argv[++i];
    }
    std::printf("CyPhonyr %s measurements: 48 kHz, 256-frame blocks (budget %.1f us), %d blocks per scenario\n",
                versionString, 256.0 / 48000.0 * 1e6, blocks);
    const Scenario scenarios[] = {
        {"64 voices HRTF + HOA7 field + reverb", OutputMode::binaural, 7, 64, 0, false, false},
        {"32 HRTF + 32 far HOA7 + reverb", OutputMode::binaural, 7, 32, 32, false, false},
        {"64 voices HRTF + HOA7 + acoustics/reflections", OutputMode::binaural, 7, 64, 32, true, false},
        {"64 voices NeuralHRTF (worker designs) + HOA7", OutputMode::binaural, 7, 64, 0, false, true},
        {"64 voices HRTF + HOA3 + reverb", OutputMode::binaural, 3, 64, 0, false, false},
        {"64 voices VBAP 7.1 + reverb", OutputMode::surround71, 0, 64, 0, false, false},
        {"2000 emitters -> 64 voices (virtualisation)", OutputMode::binaural, 3, 1000, 1000, false, false},
    };
    for (const auto& s : scenarios)
        if (!only || std::strstr(s.name, only))
            run(s, blocks);
    return 0;
}
