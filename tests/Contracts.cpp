// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Jalon 0 contracts: stable IDs, LWC types, generational handles, lock-free SPSC channel,
// deterministic offline rendering without any sound card.
#include "TestHarness.h"
#include "cyphonyr/CyPhonyr.h"
#include <cyskalyr/lwc/WorldCoords.h>
#include <cstring>
#include <thread>
#include <cyskalyr/core/Constants.h>
using namespace cyphonyr;
using namespace cyphonyr::test;

CY_TEST(versionIsConsistent) {
    static_assert(versionMajor == CYPHONYR_VERSION_MAJOR);
    CY_CHECK(std::strcmp(versionString, "0.2.0") == 0);
}

CY_TEST(idsAreStableAndTyped) {
    static_assert(fnv1a64("") == 0xcbf29ce484222325ull);
    static_assert(fnv1a64("a") == 0xaf63dc4c8601ec8cull);
    static_assert(fnv1a64("foobar") == 0x85944171f73967e8ull);
    using namespace cyphonyr::literals;
    constexpr EventId play{"Play_Footstep"};
    static_assert(play.value == "Play_Footstep"_hash);
    static_assert(EventId{"Play_Footstep"} == play);
    static_assert(EventId{"Play_Footsteps"} != play);
    static_assert(!EventId{}.valid() && play.valid());
    static_assert(!std::is_convertible_v<EventId, BusId>);
    CY_CHECK(IdHash{}(play) == IdHash{}(EventId{"Play_Footstep"}));
    // Frozen value: banks and tools persist these numbers, they must never change.
    CY_CHECK(BusId{"Master"}.value == fnv1a64("Master"));
}

CY_TEST(statusVocabulary) {
    CY_CHECK(std::strcmp(toString(Status::ok), "ok") == 0);
    CY_CHECK(std::strcmp(toString(Status::queue_full), "queue_full") == 0);
    CY_CHECK(fromDsp(cydsp::Status::ok) == Status::ok);
    CY_CHECK(fromDsp(cydsp::Status::allocation_failed) == Status::out_of_memory);
    CY_CHECK(fromDsp(cydsp::Status::channel_mismatch) == Status::invalid_argument);
}

CY_TEST(handlesAreGenerational) {
    EmitterHandle h{};
    CY_CHECK(!h.valid());
    EmitterHandle a{3, 1}, b{3, 2};
    CY_CHECK(a.valid() && a != b);
    CY_CHECK(EmitterHandle::fromPacked(b.packed()) == b);
    static_assert(std::is_trivially_copyable_v<PlayingId>);
}

CY_TEST(lwcRelativePrecision) {
    // 10^8 km from the origin (10^13 cm): world coordinates in double, relative offset in float.
    const double far = 1e13;
    const cyskalyr::DVec3 listener{far, -far, far * .5};
    const cyskalyr::DVec3 emitter = listener + cyskalyr::DVec3{125, -0.05, 200};
    const cyskalyr::Vec3 rel = cyskalyr::toCameraRelative(emitter, listener);
    CY_CHECK_NEAR(rel.x, 125, 1e-2);
    CY_CHECK_NEAR(rel.y, -0.05, 1e-2); // sub-millimetre
    CY_CHECK_NEAR(rel.z, 200, 1e-2);
    // The naive float path is visibly wrong at that distance.
    const float naive = float(emitter.x) - float(listener.x);
    CY_CHECK(cyskalyr::abs(naive - 125.f) > 100.0f);
}

CY_TEST(quaternionRotation) {
    const auto yaw90 = cyskalyr::Quat::fromAxisAngle(cyskalyr::Vec3::up(), cyskalyr::kHalfPi);
    const auto v = cyskalyr::rotate(yaw90, cyskalyr::Vec3::forward()); // a positive yaw turns right
    CY_CHECK_NEAR(v.x, 0, 1e-6);
    CY_CHECK_NEAR(v.y, 1, 1e-6);
    const auto back = cyskalyr::rotate(cyskalyr::conjugate(yaw90), v);
    CY_CHECK_NEAR(back.x, 1, 1e-6);
    CY_CHECK_NEAR(dbToGain(-6.0206f), .5f, 1e-4);
    CY_CHECK_NEAR(gainToDb(.5f), -6.0206f, 1e-3);
}

struct Pod {
    std::uint64_t seq;
    float payload[6];
};

CY_TEST(spscQueueContract) {
    CommandQueue<Pod> q;
    CY_CHECK_OK(q.prepare(8));
    CY_CHECK(q.capacity() == 8);
    for (std::uint64_t i = 0; i < 8; ++i)
        CY_CHECK(q.push(Pod{i, {}}));
    CY_CHECK(!q.push(Pod{99, {}}));
    CY_CHECK(q.dropped() == 1);
    Pod p{};
    for (std::uint64_t i = 0; i < 8; ++i) {
        CY_CHECK(q.pop(p));
        CY_CHECK(p.seq == i);
    }
    CY_CHECK(!q.pop(p));
}

CY_TEST(spscQueueTwoThreadsOrdered) {
    CommandQueue<Pod> q;
    CY_CHECK_OK(q.prepare(1024));
    constexpr std::uint64_t count = 500000;
    std::thread producer([&] {
        for (std::uint64_t i = 0; i < count;) {
            if (q.push(Pod{i, {float(i)}}))
                ++i;
            else
                std::this_thread::yield();
        }
    });
    std::uint64_t expected = 0;
    bool ordered = true;
    Pod p{};
    while (expected < count) {
        if (q.pop(p)) {
            ordered = ordered && p.seq == expected && p.payload[0] == float(expected);
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    CY_CHECK(ordered);
}

CY_TEST(engineLifecycleAndValidation) {
    AudioEngine engine;
    cydsp::AudioBuffer<float> out;
    CY_CHECK_OK(fromDsp(out.resize(2, 512)));
    CY_CHECK(engine.renderOffline(out, 512) == Status::not_initialized);
    EngineConfig bad;
    bad.blockFrames = 0;
    CY_CHECK(engine.initialize(bad) == Status::invalid_argument);
    CY_CHECK_OK(engine.initialize());
    CY_CHECK(engine.initialize() == Status::already_initialized);
    CY_CHECK(engine.outputChannels() == 2);
    cydsp::AudioBuffer<float> mono;
    CY_CHECK_OK(fromDsp(mono.resize(1, 64)));
    CY_CHECK(engine.renderOffline(mono, 64) == Status::invalid_argument);
    CY_CHECK(engine.renderOffline(out, 1024) == Status::invalid_argument); // too short buffer
    CY_CHECK_OK(engine.renderOffline(out, 512));
    CY_CHECK(peak(out.block().channel(0)) == 0); // silence by default
    engine.shutdown();
    CY_CHECK(!engine.initialized());
}

static double zeroCrossingHz(std::span<const float> s, double rate) {
    std::size_t crossings = 0;
    for (std::size_t i = 1; i < s.size(); ++i)
        if ((s[i - 1] < 0) != (s[i] < 0))
            ++crossings;
    return double(crossings) * .5 * rate / double(s.size());
}

CY_TEST(offlineTestToneWithoutSoundCard) {
    AudioEngine engine;
    EngineConfig cfg;
    cfg.blockFrames = 128;
    CY_CHECK_OK(engine.initialize(cfg));
    CY_CHECK_OK(engine.setDebugTone(1000, -6.0206f));
    cydsp::AudioBuffer<float> out;
    constexpr std::size_t frames = 48000;
    CY_CHECK_OK(fromDsp(out.resize(2, frames)));
    // Host blocks larger than the engine quantum are split internally.
    CY_CHECK_OK(engine.renderOffline(out, frames));
    CY_CHECK(engine.renderedFrames() == frames);
    const auto steady = span(out, 0, 4800, frames - 4800);
    CY_CHECK_NEAR(rms(steady), .5 / cyskalyr::sqrt(2.0), 2e-3);
    CY_CHECK_NEAR(zeroCrossingHz(steady, 48000), 1000, 2);
    // Fade-in: no click on the first samples.
    CY_CHECK(maxStep(span(out, 0, 0, 480)) < .07);
    // Left/right identical (diagnostic tone is centred).
    CY_CHECK(rms(span(out, 1, 4800, 1000)) == rms(span(out, 0, 4800, 1000)));
}

CY_TEST(offlineRenderingIsDeterministic) {
    auto renderOnce = [](std::size_t hostBlock) {
        AudioEngine engine;
        EngineConfig cfg;
        cfg.blockFrames = 256;
        (void)engine.initialize(cfg);
        (void)engine.setDebugTone(440, -12);
        cydsp::AudioBuffer<float> out;
        (void)out.resize(2, 12000);
        cydsp::AudioBuffer<float> tmp;
        (void)tmp.resize(2, hostBlock);
        for (std::size_t at = 0; at < 12000; at += hostBlock) {
            (void)engine.renderOffline(tmp, hostBlock);
            for (std::size_t ch = 0; ch < 2; ++ch)
                for (std::size_t i = 0; i < hostBlock; ++i)
                    out.block().channel(ch)[at + i] = tmp.block().channel(ch)[i];
        }
        return out;
    };
    auto a = renderOnce(240), b = renderOnce(240), c = renderOnce(400); // 12000 = 50*240 = 30*400
    bool identical = true, hostIndependent = true;
    for (std::size_t i = 0; i < 12000; ++i) {
        identical = identical && a.block().channel(0)[i] == b.block().channel(0)[i];
        hostIndependent = hostIndependent && a.block().channel(0)[i] == c.block().channel(0)[i];
    }
    CY_CHECK(identical);
    CY_CHECK(hostIndependent);
}

CY_TEST_MAIN("Contracts")
