// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Jalon 1: voice pool, virtualization, concurrency, hierarchical mixer, snapshots, ducking,
// telemetry. Offline deterministic (renderOffline/renderAudioBlock), no sound card.
#include "EngineFixture.h"
#include <algorithm>
#include <numeric>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
EngineConfig smallConfig(std::uint32_t physical, std::uint32_t virtualVoices = 4096) {
    EngineConfig c;
    c.maxPhysicalVoices = physical;
    c.maxVirtualVoices = virtualVoices;
    return c;
}
VoiceDesc sine(float hz, float amp, BusId bus = buses::sfx) {
    VoiceDesc d;
    d.procedural = {ProceduralKind::sine, hz, amp};
    d.bus = bus;
    return d;
}
struct Lcg {
    std::uint64_t s;
    double next() {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return double(s >> 11) * (1.0 / 9007199254740992.0);
    }
};
} // namespace

CY_TEST(twoThousandEmittersThirtyTwoVoices) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(32)));
    Lcg rng{42};
    std::vector<EmitterHandle> emitters;
    std::vector<PlayingId> ids;
    std::vector<double> dist;
    std::vector<DVec3> pos;
    for (int i = 0; i < 2000; ++i) {
        const double r = 200 + rng.next() * 80000, a = rng.next() * cyskalyr::Constants<double>::twoPi; // cm
        const DVec3 p{r * cyskalyr::cos(a), -r * cyskalyr::sin(a), 0};
        auto e = engine.createEmitter({.position = p});
        CY_CHECK(e.valid());
        VoiceDesc d = sine(220 + float(i % 50) * 7, .05f);
        d.emitter = e;
        d.attenuation.maxDistance = 200000;
        Status s;
        ids.push_back(engine.playVoice(d, &s));
        CY_CHECK(s == Status::ok);
        emitters.push_back(e);
        dist.push_back(r);
        pos.push_back(p);
    }
    Session session(engine, 2.0);
    std::uint32_t maxPhysical = 0;
    session.runUntil(1.0, [&](std::size_t) { maxPhysical = std::max(maxPhysical, engine.telemetry().physicalVoices); });
    const auto t = engine.telemetry();
    CY_CHECK(t.totalVoices == 2000);
    CY_CHECK(t.physicalVoices == 32);
    CY_CHECK(t.virtualVoices == 1968);
    CY_CHECK(maxPhysical <= 32);
    // The 32 physical voices are exactly the 32 nearest emitters (equal priority/gain).
    std::vector<std::size_t> order(dist.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](auto a, auto b) { return dist[a] < dist[b]; });
    int nearestPhysical = 0, physicalCount = 0;
    for (std::size_t k = 0; k < order.size(); ++k) {
        const bool phys = engine.isPhysical(ids[order[k]]);
        physicalCount += phys;
        if (k < 32)
            nearestPhysical += phys;
    }
    CY_CHECK(nearestPhysical == 32);
    CY_CHECK(physicalCount == 32);
    // Teleport the listener 1 km away: the physical set follows, never above budget.
    CY_CHECK_OK(engine.setListener(0, {.position = {100000, 0, 0}}));
    session.runUntil(2.0, [&](std::size_t) { maxPhysical = std::max(maxPhysical, engine.telemetry().physicalVoices); });
    CY_CHECK(maxPhysical <= 32);
    CY_CHECK(engine.telemetry().physicalVoices == 32);
    std::vector<double> dist2(pos.size());
    for (std::size_t i = 0; i < pos.size(); ++i)
        dist2[i] = cyskalyr::distance(pos[i], DVec3{100000, 0, 0});
    std::sort(order.begin(), order.end(), [&](auto a, auto b) { return dist2[a] < dist2[b]; });
    int nearest2 = 0;
    for (std::size_t k = 0; k < 32; ++k)
        nearest2 += engine.isPhysical(ids[order[k]]);
    CY_CHECK(nearest2 == 32);
}

CY_TEST(virtualVoiceKeepsItsClock) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(1)));
    constexpr std::size_t len = 480000;
    Pcm ramp(2, len, [](std::size_t, std::size_t i) { return float(double(i) / double(len)); });
    CY_CHECK_OK(engine.registerSound({SoundId{"ramp"}, 48000, false, 0, 0}, ramp.view()));
    Session session(engine, 4.0, 960);
    VoiceDesc a;
    a.sound = SoundId{"ramp"};
    a.priority = 100;
    const auto idA = engine.playVoice(a);
    const std::size_t startFrame = session.cursor; // processed at the next block start
    CY_CHECK(engine.isPhysical(idA));
    session.runUntil(0.5);
    VoiceDesc b;
    b.procedural = {ProceduralKind::dc, 0, 0}; // silent but audible-by-gain, high priority
    b.priority = 200;
    const auto idB = engine.playVoice(b);
    session.runUntil(1.5);
    CY_CHECK(!engine.isPhysical(idA)); // demoted to virtual
    CY_CHECK(engine.isPhysical(idB));
    CY_CHECK(peak(session.channel(0, 0.7, 1.5)) < 1e-6); // A inaudible while virtual
    CY_CHECK_OK(engine.stopVoice(idB, 5));
    session.runUntil(3.0);
    CY_CHECK(engine.isPhysical(idA));
    // After the promotion fade the ramp value equals the elapsed time: the virtual clock ran.
    const auto out = session.recording.block().channel(0);
    double worst = 0;
    for (std::size_t t = session.at(2.5); t < session.at(3.0); ++t)
        worst = std::max(worst, cyskalyr::abs(double(out[t]) - double(t - startFrame) / double(len)));
    CY_CHECK(worst < 2e-5);
    // Promotion is a fade, not a step.
    CY_CHECK(maxStep(session.channel(0, 1.5, 2.5)) < 1e-3);
    const auto tel = engine.telemetry();
    CY_CHECK(tel.promotions >= 1 && tel.demotions >= 1);
}

CY_TEST(demotionIsClickFree) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(1)));
    Session session(engine, 1.0, 480);
    auto low = sine(440, .5f);
    low.priority = 100;
    (void)engine.playVoice(low);
    session.runUntil(0.3);
    auto high = sine(440, 0.f);
    high.priority = 250;
    (void)engine.playVoice(high);
    session.runUntil(1.0);
    // A 440 Hz sine of 0.5*0.707 has a max slope of ~0.0204/sample; a hard cut would be 0.35.
    CY_CHECK(maxStep(session.channel(0, 0.25, 0.6)) < 0.025);
    CY_CHECK(peak(session.channel(0, 0.6, 1.0)) < 1e-6);
}

CY_TEST(busHierarchyAndVolumes) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(8)));
    Pcm dc(2, 48000, [](std::size_t, std::size_t) { return .5f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"dc"}, 48000, true, 0, 0}, dc.view()));
    VoiceDesc d;
    d.sound = SoundId{"dc"};
    (void)engine.playVoice(d);
    Session session(engine, 2.0);
    session.runUntil(0.3);
    CY_CHECK_NEAR(session.channel(0, 0.2, 0.3)[0], .5, 1e-4);
    CY_CHECK_OK(engine.setBusVolume(buses::sfx, -6.0206f, 0));
    session.runUntil(0.6);
    CY_CHECK_NEAR(session.channel(0, 0.5, 0.6)[0], .25, 1e-4);
    CY_CHECK_OK(engine.setBusVolume(buses::master, -6.0206f, 100));
    session.runUntil(1.0);
    CY_CHECK_NEAR(session.channel(1, 0.9, 1.0)[0], .125, 1e-4);
    CY_CHECK(maxStep(session.channel(0, 0.6, 0.8)) < 1e-3); // ramped, no zipper step
    CY_CHECK(engine.setBusVolume(BusId{"Nope"}, 0) == Status::not_found);
}

CY_TEST(snapshotTransitionsAreSmooth) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(8)));
    Pcm dc(2, 48000, [](std::size_t, std::size_t) { return .5f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"dc"}, 48000, true, 0, 0}, dc.view()));
    SnapshotDesc under;
    under.id = snapshots::underwater;
    under.buses = {{buses::music, -12, 800}};
    under.fadeInMs = 200;
    under.fadeOutMs = 400;
    CY_CHECK_OK(engine.registerSnapshot(under));
    CY_CHECK(engine.registerSnapshot(under) == Status::rejected);
    VoiceDesc d;
    d.sound = SoundId{"dc"};
    d.bus = buses::music;
    (void)engine.playVoice(d);
    Session session(engine, 3.0);
    session.runUntil(0.5);
    CY_CHECK_NEAR(session.channel(0, 0.4, 0.5)[0], .5, 1e-3);
    CY_CHECK_OK(engine.pushSnapshot(snapshots::underwater));
    session.runUntil(1.5);
    CY_CHECK_NEAR(session.channel(0, 1.4, 1.5)[0], .5 * cyskalyr::pow(10.0, -12.0 / 20.0), 2e-3);
    CY_CHECK(maxStep(session.channel(0, 0.4, 1.5)) < 2e-4); // 200 ms crossfade, no click
    CY_CHECK_OK(engine.popSnapshot(snapshots::underwater));
    session.runUntil(3.0);
    CY_CHECK_NEAR(session.channel(0, 2.8, 3.0)[0], .5, 2e-3);
    CY_CHECK(maxStep(session.channel(0, 1.5, 3.0)) < 2e-4);
}

CY_TEST(snapshotLowpassFiltersMusic) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(8)));
    SnapshotDesc under;
    under.id = snapshots::underwater;
    under.buses = {{buses::music, 0, 500}};
    under.fadeInMs = 50;
    CY_CHECK_OK(engine.registerSnapshot(under));
    (void)engine.playVoice(sine(6000, .5f, buses::music));
    Session session(engine, 1.5);
    session.runUntil(0.5);
    const double open = toneAmplitude(session.channel(0, 0.3, 0.5), 6000, 48000);
    CY_CHECK_OK(engine.pushSnapshot(snapshots::underwater));
    session.runUntil(1.5);
    const double closed = toneAmplitude(session.channel(0, 1.2, 1.5), 6000, 48000);
    CY_CHECK(toDb(closed / open) < -30);
}

CY_TEST(dialogueDucksMusicByNineDb) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(8)));
    (void)engine.playVoice(sine(200, .25f, buses::music));
    Session session(engine, 5.0);
    session.runUntil(1.0);
    const auto dlg = engine.playVoice(sine(1000, .5f, buses::dialogue));
    float duckSeen = 0;
    session.runUntil(3.0, [&](std::size_t) { duckSeen = std::min(duckSeen, engine.telemetry().duckingDb[0]); });
    CY_CHECK_OK(engine.stopVoice(dlg, 20));
    session.runUntil(5.0);
    const double base = toneAmplitude(session.channel(0, 0.5, 1.0), 200, 48000);
    const double ducked = toneAmplitude(session.channel(0, 1.5, 2.9), 200, 48000);
    const double released = toneAmplitude(session.channel(0, 4.5, 5.0), 200, 48000);
    CY_CHECK_NEAR(toDb(ducked / base), -9.0, 0.5);
    CY_CHECK_NEAR(toDb(released / base), 0.0, 0.2);
    CY_CHECK_NEAR(duckSeen, -9.0, 0.5);
    // The dialogue itself is untouched by its own sidechain.
    CY_CHECK_NEAR(toneAmplitude(session.channel(0, 1.5, 2.9), 1000, 48000), .5 * .70710678, 5e-3);
}

CY_TEST(concurrencyPolicies) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(16)));
    CY_CHECK_OK(engine.registerConcurrencyGroup({ConcurrencyGroupId{"Steps"}, 4, StealPolicy::stealOldest, 0, 5}));
    CY_CHECK_OK(engine.registerConcurrencyGroup({ConcurrencyGroupId{"Shots"}, 2, StealPolicy::rejectNew, 0, 5}));
    CY_CHECK_OK(engine.registerConcurrencyGroup({ConcurrencyGroupId{"Cool"}, 8, StealPolicy::rejectNew, 100, 5}));
    CY_CHECK_OK(engine.registerConcurrencyGroup({ConcurrencyGroupId{"Quiet"}, 2, StealPolicy::stealQuietest, 0, 5}));
    std::vector<PlayingId> steps;
    for (int i = 0; i < 6; ++i) {
        auto d = sine(300, .01f);
        d.group = ConcurrencyGroupId{"Steps"};
        Status s;
        steps.push_back(engine.playVoice(d, &s));
        CY_CHECK(s == Status::ok);
    }
    Session session(engine, 1.0);
    session.runUntil(0.1);
    CY_CHECK(!engine.isPlaying(steps[0]) && !engine.isPlaying(steps[1]));
    for (int i = 2; i < 6; ++i)
        CY_CHECK(engine.isPlaying(steps[std::size_t(i)]));
    auto shot = sine(300, .01f);
    shot.group = ConcurrencyGroupId{"Shots"};
    Status s;
    (void)engine.playVoice(shot, &s);
    (void)engine.playVoice(shot, &s);
    CY_CHECK(s == Status::ok);
    const auto third = engine.playVoice(shot, &s);
    CY_CHECK(s == Status::rejected && !third.valid());
    auto cool = sine(300, .01f);
    cool.group = ConcurrencyGroupId{"Cool"};
    (void)engine.playVoice(cool, &s);
    CY_CHECK(s == Status::ok);
    (void)engine.playVoice(cool, &s);
    CY_CHECK(s == Status::rejected); // within 100 ms cooldown
    session.runUntil(0.3);
    (void)engine.playVoice(cool, &s);
    CY_CHECK(s == Status::ok);
    auto q = sine(300, .01f);
    q.group = ConcurrencyGroupId{"Quiet"};
    q.gainDb = -20;
    const auto q1 = engine.playVoice(q);
    q.gainDb = -10;
    const auto q2 = engine.playVoice(q);
    q.gainDb = -30; // quieter than everything: rejected
    (void)engine.playVoice(q, &s);
    CY_CHECK(s == Status::rejected);
    q.gainDb = 0; // louder: steals the quietest (q1)
    const auto q3 = engine.playVoice(q, &s);
    CY_CHECK(s == Status::ok);
    session.runUntil(0.5);
    CY_CHECK(!engine.isPlaying(q1) && engine.isPlaying(q2) && engine.isPlaying(q3));
    auto unknown = sine(300, .01f);
    unknown.group = ConcurrencyGroupId{"Unknown"};
    (void)engine.playVoice(unknown, &s);
    CY_CHECK(s == Status::not_found);
}

CY_TEST(oneShotEndsAndSoundUnregisters) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(4)));
    Pcm click(1, 4800, [](std::size_t, std::size_t i) { return i < 10 ? .5f : 0.f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"click"}, 48000, false, 0, 0}, click.view()));
    Pcm loop(1, 4800, [](std::size_t, std::size_t i) { return float(cyskalyr::sin(i * .05)); });
    CY_CHECK_OK(engine.registerSound({SoundId{"loop"}, 48000, true, 0, 0}, loop.view()));
    VoiceDesc d;
    d.sound = SoundId{"click"};
    const auto oneShot = engine.playVoice(d);
    d.sound = SoundId{"loop"};
    const auto looping = engine.playVoice(d);
    Session session(engine, 1.0);
    session.runUntil(0.3);
    CY_CHECK(!engine.isPlaying(oneShot)); // 100 ms sound ended by itself
    CY_CHECK(engine.isPlaying(looping));
    CY_CHECK_OK(engine.unregisterSound(SoundId{"loop"}));
    CY_CHECK(!engine.hasSound(SoundId{"loop"}));
    session.runUntil(0.5);
    CY_CHECK(!engine.isPlaying(looping));
    Status s;
    (void)engine.playVoice(d, &s);
    CY_CHECK(s == Status::not_found);
    CY_CHECK(engine.telemetry().totalVoices == 0);
}

CY_TEST(telemetryReportsMasterLevels) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(smallConfig(4)));
    (void)engine.playVoice(sine(1000, .5f)); // centred mono -> 0.354 per channel
    Session session(engine, 0.5);
    session.runUntil(0.5);
    const auto t = engine.telemetry();
    CY_CHECK_NEAR(t.masterTruePeakDbtp[0], toDb(.5 * .70710678), 0.3);
    CY_CHECK_NEAR(t.masterRmsDb[0], toDb(.5 * .5), 0.3);
    CY_CHECK(t.physicalVoices == 1 && t.totalVoices == 1);
    CY_CHECK(t.blocksRendered > 0 && t.maxBlockNanoseconds > 0);
    CY_CHECK(t.commandsDropped == 0);
}

CY_TEST(mixerDescValidation) {
    auto m = MixerDesc::defaults();
    CY_CHECK_OK(m.validate());
    auto cyc = m;
    cyc.buses[0].parent = buses::sfx; // master -> sfx -> master
    CY_CHECK(cyc.validate() != Status::ok);
    auto dup = m;
    dup.buses.push_back(dup.buses[1]);
    CY_CHECK(dup.validate() != Status::ok);
    AudioEngine engine;
    EngineConfig cfg;
    cfg.mixer = cyc;
    CY_CHECK(engine.initialize(cfg) != Status::ok);
}

CY_TEST(renderingIsBitExactAcrossRuns) {
    auto run = [] {
        AudioEngine engine;
        (void)engine.initialize(smallConfig(16));
        Lcg rng{7};
        for (int i = 0; i < 300; ++i) {
            const DVec3 p{(rng.next() - .5) * 20000, -(rng.next() - .5) * 20000, 0};
            auto e = engine.createEmitter({.position = p});
            VoiceDesc d = sine(100 + float(i), .02f);
            d.emitter = e;
            (void)engine.playVoice(d);
        }
        Session session(engine, 0.5);
        session.runUntil(0.5);
        std::vector<float> v(session.recording.block().channel(0).begin(), session.recording.block().channel(0).end());
        return v;
    };
    CY_CHECK(run() == run());
}

CY_TEST_MAIN("VoiceAndMixerRegression")
