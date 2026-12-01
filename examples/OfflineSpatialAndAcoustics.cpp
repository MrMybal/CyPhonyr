// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Headless binaural scene in Large World Coordinates: a listener on a spaceship 10^8 km from
// the origin, emitters around it, a geometry provider (walls, a hall, image sources) and a
// moving emitter with Doppler. Rendered offline (no sound card); prints the telemetry and,
// with CyPhonyr::Device, writes "offline_spatial.wav".
#include "cyphonyr/CyPhonyr.h"
#include <cyskalyr/core/Math.h>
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
            r[i].blocked = q[i].source.y - q[i].listener.y > 500; // a bulkhead on the right side (+Y)
            r[i].transmission = {.35f, .15f, .04f};
            r[i].hasDiffraction = true;
            r[i].diffraction = {600, 400, 60, 0}; // cm
        }
    }
    bool queryRoom(const cyskalyr::DVec3&, AcousticRoomInfo& out) override {
        out = {1, 1.8e9, 9e6, {.12, .2, .3}}; // hangar: 1800 m^3, 900 m^2 (in cm^3, cm^2)
        return true;
    }
    std::uint32_t traceReflections(const cyskalyr::DVec3& s, const cyskalyr::DVec3&, std::span<ReflectionPath> out) override {
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = {{s.x, s.y - 1200.0 * double(i + 1), s.z}, {.8f, .6f, .4f}}; // wall on the left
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
    // Cyngine frame: +X forward, +Y right, +Z up, cm. 10^8 km away: LWC keeps sub-millimetre precision.
    const cyskalyr::DVec3 origin{1e13, -2e12, -3e11};
    const auto turnLeft = cyskalyr::Quat::fromAxisAngle(cyskalyr::Vec3::up(), -.2f); // positive yaw turns right
    (void)engine.setListener(0, {.orientation = turnLeft, .position = origin});
    std::vector<EmitterHandle> emitters;
    for (int i = 0; i < 24; ++i) {
        const double a = i * 0.2618, r = 300 + i * 400.0; // a spiral turning to the left
        emitters.push_back(engine.createEmitter({.position = origin + cyskalyr::DVec3{r * cyskalyr::cos(a), -r * cyskalyr::sin(a), 0}}));
        VoiceDesc d;
        d.procedural = {i % 3 ? ProceduralKind::sine : ProceduralKind::noise, 200.f + 40.f * float(i), .05f};
        d.emitter = emitters.back();
        d.reverbSendDb = -10;
        (void)engine.playVoice(d);
    }
    const auto flyby = engine.createEmitter({.position = origin + cyskalyr::DVec3{-8000, -600, 0}, .velocity = {4000, 0, 0}});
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
        (void)engine.setEmitter(flyby, {.position = origin + cyskalyr::DVec3{-8000 + 4000 * t, -600, 0}, .velocity = {4000, 0, 0}});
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
