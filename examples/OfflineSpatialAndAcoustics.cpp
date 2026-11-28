// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Headless binaural scene in Large World Coordinates: a listener on a spaceship 10^8 km from
// the origin, emitters around it, a geometry provider (walls, a hall, image sources) and a
// moving emitter with Doppler. Rendered offline (no sound card); prints the telemetry and,
// with CyPhonyr::Device, writes "offline_spatial.wav".
#include "cyphonyr/CyPhonyr.h"
#include <cmath>
#include <cstdio>
#include <vector>
#if CYPHONYR_HAS_DEVICE
#include <cyaudio/io/AudioFile.h>
#endif
using namespace cyphonyr;

namespace {
struct Ship final : IAcousticGeometryProvider {
    void traceOcclusion(std::span<const OcclusionQuery> q, std::span<OcclusionResult> r) override {
        for (std::size_t i = 0; i < q.size(); ++i) {
            r[i] = {};
            r[i].blocked = q[i].source.y - q[i].listener.y < -5; // a bulkhead on the right side
            r[i].transmission = {.35f, .15f, .04f};
            r[i].hasDiffraction = true;
            r[i].diffraction = {6, 4, .6f, 0};
        }
    }
    bool queryRoom(const WorldPos&, AcousticRoomInfo& out) override {
        out = {1, 1800, 900, {.12, .2, .3}}; // hangar
        return true;
    }
    std::uint32_t traceReflections(const WorldPos& s, const WorldPos&, std::span<ReflectionPath> out) override {
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = {{s.x, s.y + 12.0 * double(i + 1), s.z}, {.8f, .6f, .4f}};
        return std::uint32_t(out.size());
    }
};
} // namespace

int main() {
    EngineConfig cfg;
    cfg.outputMode = OutputMode::binaural;
    cfg.spatial.hoaOrder = 5;
    cfg.acoustics.reflectionsPerVoice = 2;
    AudioEngine engine;
    if (engine.initialize(cfg) != Status::ok)
        return 1;
    Ship ship;
    engine.setAcousticProvider(&ship);
    const WorldPos origin{1e11, 2e10, -3e9}; // 10^8 km away: LWC keeps sub-millimetre precision
    (void)engine.setListener(0, {origin, yawRotation(.2f), {0, 0, 0}, true});
    std::vector<EmitterHandle> emitters;
    for (int i = 0; i < 24; ++i) {
        const double a = i * 0.2618, r = 3 + i * 4.0;
        emitters.push_back(engine.createEmitter({origin + WorldPos{r * std::cos(a), r * std::sin(a), 0}, {}, {}}));
        VoiceDesc d;
        d.procedural = {i % 3 ? ProceduralKind::sine : ProceduralKind::noise, 200.f + 40.f * float(i), .05f};
        d.emitter = emitters.back();
        d.reverbSendDb = -10;
        (void)engine.playVoice(d);
    }
    const auto flyby = engine.createEmitter({origin + WorldPos{-80, 6, 0}, {40, 0, 0}, {}});
    VoiceDesc jet;
    jet.procedural = {ProceduralKind::sine, 600, .3f};
    jet.emitter = flyby;
    (void)engine.playVoice(jet);

    constexpr std::size_t seconds = 4, rate = 48000, block = 960;
    cydsp::AudioBuffer<float> out, all;
    (void)out.resize(2, block);
    (void)all.resize(2, seconds * rate);
    for (std::size_t at = 0; at < seconds * rate; at += block) {
        const double t = double(at) / rate;
        (void)engine.setEmitter(flyby, {origin + WorldPos{-80 + 40 * t, 6, 0}, {40, 0, 0}, {}});
        engine.update(double(block) / rate);
        (void)engine.renderOffline(out, block);
        for (std::size_t ch = 0; ch < 2; ++ch)
            std::copy(out.block().channel(ch).begin(), out.block().channel(ch).end(), all.block().channel(ch).begin() + std::ptrdiff_t(at));
    }
    const auto tel = engine.telemetry();
    const auto ac = engine.acousticStats();
    std::printf("voices: %u physical (%u HRTF, %u HOA), %u total\n", tel.physicalVoices, tel.hrtfVoices, tel.hoaVoices,
                tel.totalVoices);
    std::printf("acoustics: %llu rays, %u occluded, %u diffracted, %u with reflections, reverb %.2f s\n",
                (unsigned long long)ac.raysTotal, ac.occludedVoices, ac.diffractedVoices, ac.reflectingVoices,
                ac.reverbDecaySeconds);
    std::printf("master: %.1f dBTP, %.1f dB RMS, block max %.0f us\n", tel.masterTruePeakDbtp[0], tel.masterRmsDb[0],
                double(tel.maxBlockNanoseconds) / 1000.0);
#if CYPHONYR_HAS_DEVICE
    cyaudio::AudioFileWriter writer;
    cyaudio::AudioFileInfo info;
    info.sampleRate = rate;
    info.channels = 2;
    info.encoding = cyaudio::AudioEncoding::pcm24;
    if (writer.open("offline_spatial.wav", cyaudio::AudioFileFormat::wav, info) == cyaudio::Status::ok) {
        for (std::size_t at = 0; at < seconds * rate; at += 4000) {
            const float* p[2] = {all.block().channel(0).data() + at, all.block().channel(1).data() + at};
            (void)writer.write(cydsp::AudioBlock<const float>(p, 2, 4000));
        }
        (void)writer.close();
        std::printf("wrote offline_spatial.wav\n");
    }
#endif
    return 0;
}
