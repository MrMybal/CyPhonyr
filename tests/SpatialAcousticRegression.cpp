// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Jalon 3: LWC spatialisation (HRTF, NeuralHRTF, HOA, VBAP, Doppler), geometric acoustics
// through a mock IAcousticGeometryProvider (occlusion, diffraction, ray budget, rooms ->
// reverb, portals, early reflections) and physics audio (ContactExciter impacts & sliding).
#include "EngineFixture.h"
#include <algorithm>
#include <fstream>
#include <cstring>
#include <iterator>
#include <set>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
EngineConfig config(OutputMode mode) {
    EngineConfig c;
    c.outputMode = mode;
    c.maxPhysicalVoices = 32;
    c.spatial.airAbsorption = false; // isolate the effect under test
    return c;
}
VoiceDesc sineAt(EmitterHandle e, float hz, float amp) {
    VoiceDesc d;
    d.procedural = {ProceduralKind::sine, hz, amp};
    d.emitter = e;
    d.attenuation.minDistance = 100000; // 1 km: no distance attenuation unless asked
    d.attenuation.maxDistance = 200000;
    return d;
}
double channelEnergy(const Session& s, std::size_t ch, double a, double b) {
    return energy(s.channel(ch, a, b));
}
// Lag (in samples) of `y` relative to `x` maximising the cross-correlation.
int bestLag(std::span<const float> x, std::span<const float> y, int maxLag) {
    double best = -1e300;
    int arg = 0;
    for (int lag = -maxLag; lag <= maxLag; ++lag) {
        double acc = 0;
        for (std::size_t i = std::size_t(maxLag); i + std::size_t(maxLag) < x.size(); ++i)
            acc += double(x[i]) * y[std::size_t(std::ptrdiff_t(i) + lag)];
        if (acc > best) {
            best = acc;
            arg = lag;
        }
    }
    return arg;
}

struct MockProvider : IAcousticGeometryProvider {
    bool wall = false, diffraction = false;
    std::array<float, 3> transmission{.3f, .12f, .03f};
    DiffractionEdge edge{400, 400, 50, 0};
    std::uint64_t rays = 0;
    std::set<std::uint32_t> tags;
    std::uint32_t maxBatch = 0;
    bool indoor = false;
    AcousticRoomInfo room;
    std::uint32_t sourceRoom = 0; // portal scenario: source room id (0 = same as listener)
    double sourceRoomX = 1e300;    // sources beyond this x (cm) are in `sourceRoom`
    std::vector<ReflectionPath> reflections;
    void traceOcclusion(std::span<const OcclusionQuery> q, std::span<OcclusionResult> r) override {
        rays += q.size();
        maxBatch = std::max<std::uint32_t>(maxBatch, std::uint32_t(q.size()));
        for (std::size_t i = 0; i < q.size(); ++i) {
            tags.insert(q[i].tag);
            r[i] = {};
            r[i].blocked = wall;
            r[i].transmission = transmission;
            r[i].hasDiffraction = diffraction;
            r[i].diffraction = edge;
        }
    }
    bool queryRoom(const DVec3& p, AcousticRoomInfo& out) override {
        if (!indoor)
            return false;
        out = room;
        if (sourceRoom && p.x > sourceRoomX)
            out.roomId = sourceRoom;
        return true;
    }
    std::uint32_t traceReflections(const DVec3&, const DVec3&, std::span<ReflectionPath> out) override {
        const auto n = std::min(out.size(), reflections.size());
        for (std::size_t i = 0; i < n; ++i)
            out[i] = reflections[i];
        return std::uint32_t(n);
    }
};
} // namespace

CY_TEST(lwcScenesAreBitIdenticalAt1e8km) {
    auto render = [](double origin) {
        AudioEngine engine;
        (void)engine.initialize(config(OutputMode::binaural));
        const DVec3 base{origin, origin * .5, origin * .25};
        (void)engine.setListener(0, {.orientation = yaw(-.3f), .position = base, .velocity = {0, -200, 0}});
        // Offsets exactly representable at 1e13 cm: the double subtraction is exact.
        const auto e = engine.createEmitter({.position = base + DVec3{300, -150, 25}, .velocity = {-500, 0, 0}});
        auto d = sineAt(e, 500, .3f);
        d.attenuation.minDistance = 100;
        (void)engine.playVoice(d);
        const auto e2 = engine.createEmitter({.position = base + DVec3{-0.09765625, -200, 0}}); // ~1 mm
        (void)engine.playVoice(sineAt(e2, 900, .2f));
        Session s(engine, .5);
        s.runUntil(.5);
        return std::vector<float>(s.recording.block().channel(0).begin(), s.recording.block().channel(0).end());
    };
    const auto near = render(0), far = render(1e13); // 10^8 km in cm
    CY_CHECK(near == far);
    CY_CHECK(peak(near) > .05);
}

CY_TEST(binauralHrtfLevelAndTimeDifferences) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(config(OutputMode::binaural)));
    const auto left = engine.createEmitter({.position = {0, -200, 0}}); // left is -Y
    VoiceDesc d;
    d.procedural = {ProceduralKind::noise, 0, .3f};
    d.emitter = left;
    d.attenuation.minDistance = 10000;
    const auto id = engine.playVoice(d);
    Session s(engine, 1.0);
    s.runUntil(1.0);
    CY_CHECK(engine.voiceSpatialMode(id) == SpatialMode::hrtf);
    CY_CHECK(engine.telemetry().hrtfVoices == 1);
    const double ild = toDb(cyskalyr::sqrt(channelEnergy(s, 0, .2, 1) / channelEnergy(s, 1, .2, 1)));
    CY_CHECK(ild > 3); // left ear louder
    const int lag = bestLag(s.channel(0, .2, .6), s.channel(1, .2, .6), 48);
    CY_CHECK(lag >= 10 && lag <= 40); // right ear later by ~0.2-0.8 ms
    CY_CHECK_OK(engine.setEmitterPosition(left, {0, 200, 0}));
    Session r(engine, 1.0);
    r.runUntil(1.0);
    CY_CHECK(toDb(cyskalyr::sqrt(channelEnergy(r, 1, .2, 1) / channelEnergy(r, 0, .2, 1))) > 3);
}

CY_TEST(dopplerShiftMatchesTheory) {
    for (const float v : {-3430.f, 3430.f}) { // cm/s
        AudioEngine engine;
        CY_CHECK_OK(engine.initialize(config(OutputMode::stereo)));
        const auto e = engine.createEmitter({.position = {2000, 0, 0}, .velocity = {v, 0, 0}});
        (void)engine.playVoice(sineAt(e, 1000, .4f));
        Session s(engine, 1.0);
        s.runUntil(1.0);
        const auto ch = s.channel(0, .3, 1.0);
        std::size_t crossings = 0;
        for (std::size_t i = 1; i < ch.size(); ++i)
            crossings += (ch[i - 1] < 0) != (ch[i] < 0);
        const double hz = double(crossings) * .5 * 48000 / double(ch.size());
        const double expected = 1000 * 34300.0 / (34300.0 + v); // approaching (v < 0) -> higher
        CY_CHECK_NEAR(hz, expected, expected * .01);
    }
}

CY_TEST(vbapSurroundRouting) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(config(OutputMode::surround51)));
    CY_CHECK(engine.outputChannels() == 6);
    const auto e = engine.createEmitter({.position = {500 * cyskalyr::cos(.5236), -500 * cyskalyr::sin(.5236), 0}}); // front left
    const auto id = engine.playVoice(sineAt(e, 300, .5f));
    Session s(engine, .6);
    s.runUntil(.3);
    CY_CHECK(engine.voiceSpatialMode(id) == SpatialMode::vbap);
    const double l = channelEnergy(s, 0, .1, .3);
    for (std::size_t ch = 1; ch < 6; ++ch)
        CY_CHECK(toDb(cyskalyr::sqrt(channelEnergy(s, ch, .1, .3) / l)) < -20);
    CY_CHECK_OK(engine.setEmitterPosition(e, {500 * cyskalyr::cos(1.9199), 500 * cyskalyr::sin(1.9199), 0})); // 110 deg right
    s.runUntil(.6);
    const double rs = channelEnergy(s, 5, .45, .6);
    for (std::size_t ch = 0; ch < 5; ++ch)
        CY_CHECK(toDb(cyskalyr::sqrt(channelEnergy(s, ch, .45, .6) / rs)) < -20);
    CY_CHECK(channelEnergy(s, 3, 0, .6) == 0); // LFE untouched
}

CY_TEST(hoaFarFieldAndHrtfNearField) {
    auto cfg = config(OutputMode::binaural);
    cfg.spatial.hoaDistance = 5000;
    cfg.spatial.hoaOrder = 3;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    const auto nearE = engine.createEmitter({.position = {500, 0, 0}});
    const auto farE = engine.createEmitter({.position = {0, -20000, 0}}); // far, on the left
    const auto nearV = engine.playVoice(sineAt(nearE, 2000, .0f));
    VoiceDesc fd;
    fd.procedural = {ProceduralKind::noise, 0, .4f};
    fd.emitter = farE;
    fd.attenuation.minDistance = 100000;
    const auto farV = engine.playVoice(fd);
    Session s(engine, 1.0);
    s.runUntil(1.0);
    CY_CHECK(engine.voiceSpatialMode(nearV) == SpatialMode::hrtf);
    CY_CHECK(engine.voiceSpatialMode(farV) == SpatialMode::hoa);
    const auto t = engine.telemetry();
    CY_CHECK(t.hoaVoices == 1 && t.hrtfVoices == 1);
    CY_CHECK(toDb(cyskalyr::sqrt(channelEnergy(s, 0, .3, 1) / channelEnergy(s, 1, .3, 1))) > 2); // still left
    // Moving inside the HOA radius switches back to HRTF (crossfaded, no click).
    CY_CHECK_OK(engine.setEmitterPosition(farE, {0, -1000, 0}));
    Session s2(engine, .5);
    s2.runUntil(.5);
    CY_CHECK(engine.voiceSpatialMode(farV) == SpatialMode::hrtf);
}

CY_TEST(neuralHrtfWhenAModelIsSupplied) {
#ifdef CYPHONYR_TEST_NEURAL_MODEL
    std::ifstream f(CYPHONYR_TEST_NEURAL_MODEL, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CY_CHECK(!bytes.empty());
    auto cfg = config(OutputMode::binaural);
    cfg.spatial.neuralModel.resize(bytes.size());
    std::memcpy(cfg.spatial.neuralModel.data(), bytes.data(), bytes.size());
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    const auto e = engine.createEmitter({.position = {0, -300, 0}}); // left
    VoiceDesc d;
    d.procedural = {ProceduralKind::noise, 0, .3f};
    d.emitter = e;
    d.attenuation.minDistance = 10000;
    const auto id = engine.playVoice(d);
    Session s(engine, 1.0);
    s.runUntil(1.0);
    CY_CHECK(engine.voiceSpatialMode(id) == SpatialMode::neuralHrtf);
    CY_CHECK(engine.telemetry().neuralVoices == 1);
    CY_CHECK(toDb(cyskalyr::sqrt(channelEnergy(s, 0, .2, 1) / channelEnergy(s, 1, .2, 1))) > 3);
#else
    std::printf("    no NeuralHRTF model available at configure time: skipped\n");
#endif
}

namespace {
struct TwoTone {
    AudioEngine engine;
    MockProvider provider;
    EmitterHandle e;
    explicit TwoTone(EngineConfig cfg = config(OutputMode::stereo)) {
        (void)engine.initialize(cfg);
        engine.setAcousticProvider(&provider);
        e = engine.createEmitter({.position = {800, 0, 0}});
        (void)engine.playVoice(sineAt(e, 200, .3f));
        (void)engine.playVoice(sineAt(e, 6000, .3f));
    }
    std::pair<double, double> measure(double seconds = .8) {
        Session s(engine, seconds);
        s.runUntil(seconds);
        return {toneAmplitude(s.channel(0, seconds - .3, seconds), 200, 48000),
                toneAmplitude(s.channel(0, seconds - .3, seconds), 6000, 48000)};
    }
};
} // namespace

CY_TEST(occludingWallChangesLevelAndSpectrum) {
    TwoTone t;
    const auto [lowOpen, highOpen] = t.measure();
    t.provider.wall = true;
    const auto [lowWall, highWall] = t.measure();
    const double dLow = toDb(lowWall / lowOpen), dHigh = toDb(highWall / highOpen);
    CY_CHECK_NEAR(dLow, toDb(.3), 1.0);  // transmission of the low band
    CY_CHECK(dHigh < dLow - 10);         // and a darker spectrum
    CY_CHECK(t.engine.acousticStats().occludedVoices == 2);
    t.provider.wall = false;
    const auto [lowBack, highBack] = t.measure();
    CY_CHECK_NEAR(toDb(lowBack / lowOpen), 0, .3);
    CY_CHECK_NEAR(toDb(highBack / highOpen), 0, .5);
}

CY_TEST(diffractionAroundTheObstacle) {
    TwoTone t;
    const auto [lowOpen, highOpen] = t.measure();
    t.provider.wall = true;
    const auto [lowWall, highWall] = t.measure();
    t.provider.diffraction = true;
    const auto [lowDiff, highDiff] = t.measure();
    CY_CHECK(t.engine.acousticStats().diffractedVoices == 2);
    CY_CHECK(lowDiff > lowWall && highDiff > highWall); // bending around beats transmission
    CY_CHECK(lowDiff < lowOpen && highDiff < highOpen);
    CY_CHECK(toDb(highDiff / highOpen) < toDb(lowDiff / lowOpen) - 3); // high frequencies shadowed
}

CY_TEST(rayBudgetIsAmortisedRoundRobin) {
    auto cfg = config(OutputMode::stereo);
    cfg.acoustics.raysPerUpdate = 16;
    cfg.acoustics.reflectionsPerVoice = 0;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    MockProvider p;
    engine.setAcousticProvider(&p);
    for (int i = 0; i < 100; ++i) {
        const auto e = engine.createEmitter({.position = {200.0 + 100 * i, -100.0 * (i % 7), 0}});
        (void)engine.playVoice(sineAt(e, 100 + float(i), .001f));
    }
    std::uint32_t worst = 0;
    Session s(engine, .5);
    s.runUntil(.5, [&](std::size_t) { worst = std::max(worst, engine.acousticStats().raysLastUpdate); });
    CY_CHECK(worst <= 16 && p.maxBatch <= 16);
    CY_CHECK(engine.acousticStats().raysLastUpdate == 16);
    CY_CHECK(p.tags.size() >= 32); // the nearest 32 voices were all visited (round-robin)
}

CY_TEST(roomSizeDrivesTheReverb) {
    auto tail = [](double volume, double surface, double absorption) {
        auto cfg = config(OutputMode::stereo);
        AudioEngine engine;
        (void)engine.initialize(cfg);
        MockProvider p;
        p.indoor = true;
        p.room = {7, volume, surface, {absorption, absorption, absorption}}; // cm^3, cm^2
        engine.setAcousticProvider(&p);
        Pcm click(1, 96000, [](std::size_t, std::size_t i) { return i == 48000 ? .9f : 0.f; });
        (void)engine.registerSound({SoundId{"click"}, 48000, false, 0, 0}, click.view());
        VoiceDesc d;
        d.sound = SoundId{"click"};
        d.reverbSendDb = 0;
        (void)engine.playVoice(d);
        Session s(engine, 2.0);
        s.runUntil(2.0);
        return std::pair{energy(s.channel(0, 1.4, 2.0)), engine.acousticStats().reverbDecaySeconds};
    };
    const auto [hall, hallDecay] = tail(8e9, 2.4e7, .08);  // 8000 m^3, 2400 m^2
    const auto [closet, closetDecay] = tail(2e7, 4.5e5, .6); // 20 m^3, 45 m^2
    CY_CHECK(hallDecay > 2 * closetDecay);
    CY_CHECK(toDb(cyskalyr::sqrt(hall / std::max(closet, 1e-30))) > 10);
}

CY_TEST(portalsTransferBetweenRooms) {
    TwoTone t;
    const auto [lowOpen, highOpen] = t.measure();
    (void)highOpen;
    const AcousticRoomInfo rooms[] = {{1, 2e8, 2.2e6, {.2, .3, .4}}, {2, 2e8, 2.2e6, {.2, .3, .4}}};
    const AcousticPortalDesc portal[] = {{1, 1, 2, 10, 1, {.5, .25, .1}}};
    CY_CHECK_OK(t.engine.setAcousticPortals(rooms, portal));
    t.provider.indoor = true;
    t.provider.room = rooms[0];
    t.provider.sourceRoom = 2;
    t.provider.sourceRoomX = 400; // the emitter (x = 800 cm) is in room 2
    const auto [lowPortal, highPortal] = t.measure();
    CY_CHECK_NEAR(toDb(lowPortal / lowOpen), toDb(.5), 1.0);
    CY_CHECK(highPortal < lowPortal);
}

CY_TEST(earlyReflectionArrivesAtTheImageSourceDelay) {
    auto cfg = config(OutputMode::stereo);
    cfg.acoustics.reflectionsPerVoice = 1;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    MockProvider p;
    p.reflections.push_back({{200, -1358.33, 0}, {.9f, .9f, .9f}}); // path 13.73 m vs 2 m direct
    engine.setAcousticProvider(&p);
    Pcm click(1, 96000, [](std::size_t, std::size_t i) { return i == 24000 ? .9f : 0.f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"click"}, 48000, false, 0, 0}, click.view()));
    const auto e = engine.createEmitter({.position = {200, 0, 0}});
    VoiceDesc d;
    d.sound = SoundId{"click"};
    d.emitter = e;
    (void)engine.playVoice(d);
    Session s(engine, 1.0);
    s.runUntil(1.0);
    CY_CHECK(engine.acousticStats().reflectingVoices == 1);
    const auto out = s.recording.block().channel(0);
    std::size_t direct = 0;
    for (std::size_t i = 0; i < 30000; ++i)
        if (cyskalyr::abs(out[i]) > cyskalyr::abs(out[direct]))
            direct = i;
    std::size_t echo = direct + 480;
    for (std::size_t i = direct + 480; i < direct + 4800; ++i)
        if (cyskalyr::abs(out[i]) > cyskalyr::abs(out[echo]))
            echo = i;
    const double expected = (cyskalyr::sqrt(200.0 * 200.0 + 1358.33 * 1358.33) - 200.0) / 34300.0 * 48000.0;
    CY_CHECK_NEAR(double(echo - direct), expected, 48);  // within 1 ms
    CY_CHECK(cyskalyr::abs(out[echo]) > 1e-4);
}

namespace {
struct Physics {
    AudioEngine engine;
    Physics() {
        (void)engine.initialize(config(OutputMode::stereo));
        (void)engine.registerPhysicsMaterial({MaterialId{"Steel"}, 520, .5f, 1.3f, ModalSurfaceKind::plate});
        ImpactSoundRule rule;
        rule.a = MaterialId{"Steel"};
        rule.minImpulse = 2; // kg.cm/s (0.02 N.s)
        rule.cooldownMs = 50;
        (void)engine.addImpactRule(rule);
    }
    ContactImpactEvent impact(std::uint64_t id, float impulse) const {
        ContactImpactEvent ev;
        ev.contactId = id;
        ev.worldPos = {200, 0, 0};
        ev.impulse = impulse;
        ev.relativeNormalSpeed = 300;
        ev.materialA = MaterialId{"Steel"};
        ev.materialB = MaterialId{"Wood"};
        return ev;
    }
};
} // namespace

CY_TEST(impactEnergyFollowsTheImpulse) {
    Physics ph;
    Session s(ph.engine, 3.0);
    CY_CHECK_OK(ph.engine.onContact(ph.impact(1, 50)));  // kg.cm/s (0.5 N.s)
    s.runUntil(1.5);
    CY_CHECK_OK(ph.engine.onContact(ph.impact(2, 100))); // 1 N.s
    s.runUntil(3.0);
    const double a = peak(s.channel(0, 0, 1.4)), b = peak(s.channel(0, 1.5, 2.9));
    std::printf("    impact peaks: %.4f (50 kg.cm/s) / %.4f (100 kg.cm/s)\n", a, b);
    CY_CHECK(a > 1e-3);
    CY_CHECK_NEAR(b / a, 2.0, .1); // linear in impulse => energy ~ impulse^2
    CY_CHECK_NEAR(energy(s.channel(0, 1.5, 2.9)) / energy(s.channel(0, 0, 1.4)), 4.0, .4);
    CY_CHECK(ph.engine.physicsAudioStats().impactsPlayed == 2);
    CY_CHECK(ph.engine.onContact(ph.impact(2, 100)) == Status::ok); // other cooldown window passed
    CY_CHECK(ph.engine.onContact(ph.impact(2, 100)) == Status::rejected); // cooldown
    CY_CHECK(ph.engine.onContact(ph.impact(3, .1f)) == Status::rejected); // below threshold
    auto unknown = ph.impact(4, 100);
    unknown.materialA = unknown.materialB = MaterialId{"Glass"};
    CY_CHECK(ph.engine.onContact(unknown) == Status::not_found);
}

CY_TEST(slidingFrictionIsContinuous) {
    Physics ph;
    Session s(ph.engine, 3.0, 480);
    ContactImpactEvent slide = ph.impact(9, 0);
    slide.phase = ContactImpactEvent::Phase::persist;
    slide.tangentialSlideSpeed = 120; // cm/s
    slide.normalForce = 3000;         // kg.cm/s^2 (30 N)
    s.runUntil(1.5, [&](std::size_t) { (void)ph.engine.onContact(slide); });
    CY_CHECK(ph.engine.physicsAudioStats().activeSlides == 1);
    const double mid = rms(s.channel(0, .5, 1.4));
    CY_CHECK(mid > 1e-4);
    CY_CHECK(rms(s.channel(0, .5, .9)) > .3 * rms(s.channel(0, 1.0, 1.4))); // sustained, not a one-shot
    slide.phase = ContactImpactEvent::Phase::end;
    CY_CHECK_OK(ph.engine.onContact(slide));
    s.runUntil(3.0);
    CY_CHECK(rms(s.channel(0, 2.5, 3.0)) < mid * 1e-2);
    CY_CHECK(ph.engine.physicsAudioStats().activeSlides == 0);
    CY_CHECK(ph.engine.telemetry().contactVoices == 0);
}

CY_TEST_MAIN("SpatialAcousticRegression")
