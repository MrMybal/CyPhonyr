// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Jalon 2: RTPC curves & smoothing, Switch/State, cue graphs (Random no-repeat, Sequence,
// Switch, Blend, Layer), events, playing instances, tempo map, interactive music.
#include "EngineFixture.h"
#include <algorithm>
#include <set>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
const RtpcId rpm{"engine_rpm"};
const SwitchGroupId surface{"Surface"};
const SwitchValueId grass{"Grass"}, concrete{"Concrete"}, metal{"Metal"};
Pcm dcPcm(std::size_t frames, float v, std::size_t channels = 2) {
    return Pcm(channels, frames, [v](std::size_t, std::size_t) { return v; });
}
} // namespace

CY_TEST(curvesAreMonotoneAndExact) {
    RtpcCurve lin{CurveShape::linear, {{0, -24}, {1, 0}}};
    CY_CHECK_NEAR(lin.evaluate(.5f), -12, 1e-5);
    CY_CHECK_NEAR(lin.evaluate(-3), -24, 0);
    CY_CHECK_NEAR(lin.evaluate(9), 0, 0);
    RtpcCurve ex{CurveShape::exponential, {{0, 0}, {1, 1}}};
    RtpcCurve lg{CurveShape::logarithmic, {{0, 0}, {1, 1}}};
    CY_CHECK(ex.evaluate(.5f) < .5f && lg.evaluate(.5f) > .5f);
    CY_CHECK_NEAR(ex.evaluate(1), 1, 1e-6);
    CY_CHECK_NEAR(lg.evaluate(1), 1, 1e-6);
    RtpcCurve sp{CurveShape::piecewiseSpline, {{0, 0}, {.5f, .9f}, {.6f, .95f}, {1, 1}}};
    float prev = -1;
    bool monotone = true, bounded = true;
    for (int i = 0; i <= 1000; ++i) {
        const float y = sp.evaluate(float(i) / 1000.f);
        monotone = monotone && y >= prev - 1e-6f;
        bounded = bounded && y >= -1e-6f && y <= 1 + 1e-6f;
        prev = y;
    }
    CY_CHECK(monotone && bounded);
    CY_CHECK_NEAR(sp.evaluate(.5f), .9f, 1e-5);
    RtpcCurve bad{CurveShape::linear, {{1, 0}, {0, 1}}};
    CY_CHECK(bad.validate() != Status::ok);
    CY_CHECK_NEAR(RtpcCurve{}.evaluate(.3f), .3f, 0); // identity
}

CY_TEST(parameterPrecedenceAndSmoothing) {
    ParameterSystem p;
    CY_CHECK_OK(p.defineRtpc({rpm, 0, 1, .25f, 100}));
    CY_CHECK_NEAR(p.value(rpm), .25, 0);
    CY_CHECK_OK(p.setGlobal(rpm, 5)); // clamped to 1, slewed
    CY_CHECK_NEAR(p.globalTarget(rpm), 1, 0);
    CY_CHECK_NEAR(p.value(rpm), .25, 0);
    p.advance(.1); // one time constant
    CY_CHECK_NEAR(p.value(rpm), 1 - .75 * cyskalyr::exp(-1.0), 1e-4);
    const EmitterHandle e{7, 1};
    CY_CHECK_OK(p.setForEmitter(e, rpm, .1f));
    CY_CHECK_NEAR(p.value(rpm, e), .1, 1e-7);
    CY_CHECK(p.setGlobal(RtpcId{"unknown"}, 1) == Status::not_found);
    CY_CHECK_OK(p.defineSwitchGroup({surface, grass}));
    CY_CHECK(p.switchValue(surface) == grass);
    CY_CHECK_OK(p.setState(surface, metal));
    CY_CHECK(p.switchValue(surface, e) == metal);
    CY_CHECK_OK(p.setSwitch(surface, concrete, e));
    CY_CHECK(p.switchValue(surface, e) == concrete && p.switchValue(surface) == metal);
    p.clearEmitter(e);
    CY_CHECK(p.switchValue(surface, e) == metal);
}

CY_TEST(randomNeverRepeats) {
    CueBuilder b(CueId{"Shots"});
    std::vector<std::uint32_t> kids;
    for (int i = 0; i < 4; ++i)
        kids.push_back(b.wave(SoundId{std::uint64_t(100 + i)}));
    const auto r = b.random(kids, 1);
    b.root(r);
    const auto cue = b.build();
    CY_CHECK_OK(cue.validate());
    CueState st;
    CY_CHECK_OK(st.prepare(cue, 1234));
    CueContext ctx;
    std::vector<ResolvedLeaf> leaves;
    std::uint32_t last = noCueNode;
    std::set<std::uint32_t> used;
    bool repeated = false;
    for (int i = 0; i < 1000; ++i) {
        leaves.clear();
        CY_CHECK_OK(st.resolve(cue, ctx, leaves));
        CY_CHECK(leaves.size() == 1);
        repeated = repeated || leaves[0].node == last;
        last = leaves[0].node;
        used.insert(last);
    }
    CY_CHECK(!repeated);
    CY_CHECK(used.size() == 4);
    // avoidRepeat = 3 with 4 children: every window of 4 consecutive picks is a permutation.
    auto cue3 = cue;
    cue3.nodes[r].avoidRepeat = 3;
    CueState st3;
    CY_CHECK_OK(st3.prepare(cue3, 99));
    std::vector<std::uint32_t> picks;
    for (int i = 0; i < 400; ++i) {
        leaves.clear();
        CY_CHECK_OK(st3.resolve(cue3, ctx, leaves));
        picks.push_back(leaves[0].node);
    }
    bool windows = true;
    for (std::size_t i = 0; i + 4 <= picks.size(); ++i)
        windows = windows && std::set<std::uint32_t>(picks.begin() + std::ptrdiff_t(i), picks.begin() + std::ptrdiff_t(i + 4)).size() == 4;
    CY_CHECK(windows);
    // Weights (no anti-repetition): zero-weight children never play, 1:3 ratio otherwise.
    auto w = cue;
    w.nodes[r].avoidRepeat = 0;
    w.nodes[r].weights = {1, 0, 0, 3};
    CueState sw;
    CY_CHECK_OK(sw.prepare(w, 5));
    int counts[4]{};
    for (int i = 0; i < 4000; ++i) {
        leaves.clear();
        CY_CHECK_OK(sw.resolve(w, ctx, leaves));
        ++counts[leaves[0].node];
    }
    CY_CHECK(counts[1] == 0 && counts[2] == 0);
    CY_CHECK_NEAR(double(counts[3]) / counts[0], 3.0, 0.35);
}

CY_TEST(sequenceCycles) {
    CueBuilder b(CueId{"Seq"});
    const auto a = b.wave(SoundId{"a"}), c = b.wave(SoundId{"b"}), d = b.wave(SoundId{"c"});
    b.root(b.sequence({a, c, d}, true));
    auto cue = b.build();
    CueState st;
    CY_CHECK_OK(st.prepare(cue, 1));
    std::vector<ResolvedLeaf> l;
    std::vector<std::uint32_t> got;
    for (int i = 0; i < 7; ++i) {
        l.clear();
        CY_CHECK_OK(st.resolve(cue, {}, l));
        got.push_back(l[0].node);
    }
    CY_CHECK((got == std::vector<std::uint32_t>{a, c, d, a, c, d, a}));
    cue.nodes[cue.root].sequenceLoop = false;
    CueState once;
    CY_CHECK_OK(once.prepare(cue, 1));
    got.clear();
    for (int i = 0; i < 5; ++i) {
        l.clear();
        CY_CHECK_OK(once.resolve(cue, {}, l));
        got.push_back(l[0].node);
    }
    CY_CHECK((got == std::vector<std::uint32_t>{a, c, d, d, d}));
}

CY_TEST(cueValidationRejectsBrokenGraphs) {
    CueBuilder b(CueId{"Bad"});
    const auto w = b.wave(SoundId{"x"});
    const auto l = b.layer({w});
    b.node(w).children = {l}; // wave with children + cycle
    b.root(l);
    CY_CHECK(b.build().validate() != Status::ok);
    CueBuilder s(CueId{"BadSwitch"});
    const auto x = s.wave(SoundId{"x"});
    s.root(s.switchOn(surface, {grass, concrete}, {x}));
    CY_CHECK(s.build().validate() != Status::ok);
    EventRegistry reg;
    CY_CHECK_OK(reg.addPlayEvent(EventId{"Play_Missing"}, CueId{"Missing"}));
    std::shared_ptr<const EventCatalog> cat;
    CY_CHECK(reg.build(cat) == Status::not_found);
}

namespace {
struct World {
    AudioEngine engine;
    std::shared_ptr<const EventCatalog> catalog;
    World() {
        EngineConfig cfg;
        cfg.maxPhysicalVoices = 32;
        (void)engine.initialize(cfg);
        for (auto [name, v] : {std::pair{"grass", .1f}, {"concrete", .2f}, {"metal", .3f}}) {
            auto pcm = dcPcm(48000, v, 1);
            (void)engine.registerSound({SoundId{name}, 48000, true, 0, 0}, pcm.view());
        }
        (void)engine.defineSwitchGroup({surface, grass});
        (void)engine.defineRtpc({rpm, 0, 1, 0, 400});
        (void)engine.defineRtpc({RtpcId{"health"}, 0, 1, 1, 0});
        (void)engine.defineRtpc({RtpcId{"muffle"}, 0, 1, 0, 0});
        EventRegistry reg;
        CueBuilder steps(CueId{"Footstep"});
        const auto g = steps.wave(SoundId{"grass"}), c = steps.wave(SoundId{"concrete"}), m = steps.wave(SoundId{"metal"});
        steps.root(steps.switchOn(surface, {grass, concrete, metal}, {g, c, m}, 0));
        steps.desc().spatial = false;
        (void)reg.addCue(steps.build());
        CueBuilder eng(CueId{"Engine"});
        const auto low = eng.procedural({ProceduralKind::sine, 150, .5f});
        const auto high = eng.procedural({ProceduralKind::sine, 2500, .5f});
        eng.root(eng.blend(rpm, {{0, 0, .4f, .6f}, {.4f, .6f, 1, 1}}, {low, high}));
        eng.desc().spatial = false;
        (void)reg.addCue(eng.build());
        CueBuilder hp(CueId{"HealthTone"});
        const auto t = hp.procedural({ProceduralKind::sine, 4000, .5f});
        hp.node(t).bindings.push_back({RtpcId{"health"}, CueTarget::volumeDb, {CurveShape::linear, {{0, -24}, {1, 0}}}});
        hp.node(t).bindings.push_back({RtpcId{"muffle"}, CueTarget::lowpassHz, {CurveShape::linear, {{0, 0}, {.01f, 20000}, {1, 400}}}});
        hp.desc().spatial = false;
        (void)reg.addCue(hp.build());
        (void)reg.addPlayEvent(EventId{"Play_Footstep"}, CueId{"Footstep"});
        (void)reg.addPlayEvent(EventId{"Play_Engine"}, CueId{"Engine"});
        (void)reg.addPlayEvent(EventId{"Play_Health"}, CueId{"HealthTone"});
        EventDesc enter;
        enter.id = EventId{"Enter_Metal_Room"};
        EventAction a;
        a.type = ActionType::setState;
        a.group = surface;
        a.value = metal;
        enter.actions.push_back(a);
        a = {};
        a.type = ActionType::setRtpc;
        a.rtpc = rpm;
        a.number = .75f;
        enter.actions.push_back(a);
        a = {};
        a.type = ActionType::playCue;
        a.cue = CueId{"Footstep"};
        enter.actions.push_back(a);
        (void)reg.addEvent(enter);
        (void)reg.build(catalog);
        (void)engine.setCatalog(catalog);
    }
    SoundId soundOf(const PlayingInstance& p) {
        PlayingId v[4];
        return engine.instanceVoices(p.id(), v, 4) ? engine.voiceSound(v[0]) : SoundId{};
    }
};
} // namespace

CY_TEST(switchSelectsPerEmitterSurface) {
    World w;
    auto a = w.engine.createEmitter(), b = w.engine.createEmitter();
    CY_CHECK_OK(w.engine.setSwitch(surface, concrete, b));
    Status s;
    auto pa = w.engine.postEvent(EventId{"Play_Footstep"}, a, &s);
    CY_CHECK(s == Status::ok && pa.isPlaying());
    auto pb = w.engine.postEvent(EventId{"Play_Footstep"}, b);
    CY_CHECK(w.soundOf(pa) == SoundId{"grass"});    // default value
    CY_CHECK(w.soundOf(pb) == SoundId{"concrete"}); // emitter scoped
    auto pc = w.engine.postEvent(EventId{"Enter_Metal_Room"}, a);
    CY_CHECK(w.soundOf(pc) == SoundId{"metal"}); // state set by the same event, before playCue
    CY_CHECK_NEAR(w.engine.parameters().globalTarget(rpm), .75, 1e-6);
    (void)w.engine.postEvent(EventId{"Nope"}, a, &s);
    CY_CHECK(s == Status::not_found);
}

CY_TEST(blendCrossfadeFollowsSmoothedRtpc) {
    World w;
    auto inst = w.engine.postEvent(EventId{"Play_Engine"});
    CY_CHECK(inst.voiceCount() == 2);
    Session session(w.engine, 3.0, 480);
    session.runUntil(1.0);
    const double lowA = toneAmplitude(session.channel(0, .5, 1.0), 150, 48000);
    const double highA = toneAmplitude(session.channel(0, .5, 1.0), 2500, 48000);
    CY_CHECK_NEAR(lowA, .5 * .70710678, 3e-3);
    CY_CHECK(highA < 1e-3);
    CY_CHECK_OK(w.engine.setRtpc(rpm, 1));
    session.runUntil(3.0);
    CY_CHECK(toneAmplitude(session.channel(0, 2.5, 3.0), 150, 48000) < 1e-3);
    CY_CHECK_NEAR(toneAmplitude(session.channel(0, 2.5, 3.0), 2500, 48000), .5 * .70710678, 3e-3);
    // Smoothness: the 2500 Hz envelope, measured over 10 ms windows, rises gradually.
    double prev = 0, worstJump = 0;
    int windowsInTransition = 0;
    for (double t = 1.0; t < 2.0; t += .01) {
        const double a = toneAmplitude(session.channel(0, t, t + .01), 2500, 48000);
        worstJump = std::max(worstJump, a - prev);
        if (a > .02 && a < .33)
            ++windowsInTransition;
        prev = a;
    }
    CY_CHECK(worstJump < .06);          // < 17 % of full scale per 10 ms
    CY_CHECK(windowsInTransition >= 8); // the crossfade lasts >= 80 ms (400 ms slew)
}

CY_TEST(equalPowerBlendAtCrossover) {
    CY_CHECK_NEAR(CueState::blendWeight({0, 0, .4f, .6f}, .5f), cyskalyr::sqrt(.5), 1e-5);
    CY_CHECK_NEAR(CueState::blendWeight({.4f, .6f, 1, 1}, .5f), cyskalyr::sqrt(.5), 1e-5);
    CY_CHECK_NEAR(CueState::blendWeight({.4f, .6f, 1, 1}, .3f), 0, 0);
    CY_CHECK_NEAR(CueState::blendWeight({0, 0, 1, 1}, 0), 1, 0);
}

CY_TEST(rtpcBindingsDriveVolumeAndLowpass) {
    World w;
    auto inst = w.engine.postEvent(EventId{"Play_Health"});
    Session session(w.engine, 3.0);
    session.runUntil(.5);
    const double full = toneAmplitude(session.channel(0, .3, .5), 4000, 48000);
    CY_CHECK_NEAR(full, .5 * .70710678, 3e-3);
    CY_CHECK_OK(w.engine.setRtpc(RtpcId{"health"}, .5f)); // -12 dB
    session.runUntil(1.0);
    CY_CHECK_NEAR(toDb(toneAmplitude(session.channel(0, .8, 1.0), 4000, 48000) / full), -12, .1);
    // Instance-scoped override beats the global value.
    CY_CHECK_OK(inst.setRtpc(RtpcId{"health"}, 0)); // -24 dB on this instance only
    session.runUntil(1.5);
    CY_CHECK_NEAR(toDb(toneAmplitude(session.channel(0, 1.3, 1.5), 4000, 48000) / full), -24, .1);
    CY_CHECK_OK(inst.setRtpc(RtpcId{"health"}, 1));
    CY_CHECK_OK(w.engine.setRtpc(RtpcId{"muffle"}, 1)); // lowpass 400 Hz on a 4 kHz tone
    session.runUntil(3.0);
    CY_CHECK(toDb(toneAmplitude(session.channel(0, 2.5, 3.0), 4000, 48000) / full) < -30);
}

CY_TEST(instanceStopAndCatalogHotSwap) {
    World w;
    auto inst = w.engine.postEvent(EventId{"Play_Engine"});
    Session session(w.engine, 1.5);
    session.runUntil(.2);
    // Swap in a catalogue without the Engine cue: the playing instance is unaffected.
    EventRegistry reg;
    CueBuilder only(CueId{"Other"});
    only.root(only.procedural({ProceduralKind::sine, 300, .1f}));
    CY_CHECK_OK(reg.addCue(only.build()));
    CY_CHECK_OK(reg.addPlayEvent(EventId{"Play_Other"}, CueId{"Other"}));
    std::shared_ptr<const EventCatalog> next;
    CY_CHECK_OK(reg.build(next));
    CY_CHECK_OK(w.engine.setCatalog(next));
    w.catalog.reset(); // the engine no longer references the old catalogue either
    session.runUntil(.6);
    CY_CHECK(inst.isPlaying());
    CY_CHECK(toneAmplitude(session.channel(0, .4, .6), 150, 48000) > .3);
    Status s;
    (void)w.engine.postEvent(EventId{"Play_Engine"}, {}, &s);
    CY_CHECK(s == Status::not_found);
    CY_CHECK_OK(inst.stop(50));
    session.runUntil(1.0);
    CY_CHECK(!inst.isPlaying());
    CY_CHECK(peak(session.channel(0, .8, 1.0)) < 1e-6);
}

CY_TEST(tempoMapIsSampleExact) {
    TempoMap t;
    CY_CHECK_OK(t.prepare(48000, 120, 4));
    CY_CHECK(t.frameAtBeat(1) == 24000);
    CY_CHECK(t.nextBeatFrame(1) == 24000);
    CY_CHECK(t.nextBeatFrame(24000) == 24000);
    CY_CHECK(t.nextBeatFrame(24001) == 48000);
    CY_CHECK(t.nextBeatFrame(1, .5) == 12000);
    CY_CHECK(t.nextBarFrame(1) == 96000);
    CY_CHECK(t.nextBarFrame(0) == 0);
    CY_CHECK(t.barBeatAt(96000).bar == 1 && t.barBeatAt(96000).beat == 0);
    CY_CHECK(t.barBeatAt(95999).bar == 0 && t.barBeatAt(95999).beat == 3);
    TempoMap odd;
    CY_CHECK_OK(odd.prepare(44100, 128, 4));
    CY_CHECK(odd.frameAtBeat(100000) == std::uint64_t(cyskalyr::roundToI64(100000.0 * 60 * 44100 / 128))); // no drift
    const TempoSegment segs[] = {{0, 120, 4}, {8, 60, 3}};
    TempoMap change;
    CY_CHECK_OK(change.prepare(48000, segs));
    CY_CHECK(change.frameAtBeat(9) == 8 * 24000 + 48000);
    CY_CHECK(change.barBeatAt(change.frameAtBeat(8)).bar == 2);
    CY_CHECK(change.barBeatAt(change.frameAtBeat(11)).bar == 3);
    CY_CHECK(change.nextBarFrame(change.frameAtBeat(8) + 1) == change.frameAtBeat(11));
}

namespace {
struct MusicWorld {
    AudioEngine engine;
    std::vector<MusicEvent> events;
    MusicWorld() {
        (void)engine.initialize();
        engine.setMusicCallback([this](const MusicEvent& e) { events.push_back(e); });
    }
    std::uint64_t startOf(SegmentId id) const {
        for (const auto& e : events)
            if (e.kind == MusicEvent::Kind::segmentStarted && e.segment == id)
                return e.frame;
        return ~0ull;
    }
};
} // namespace

CY_TEST(stemsAreSampleSynchronous) {
    MusicWorld m;
    constexpr std::size_t len = 96000;
    Pcm up(1, len, [](std::size_t, std::size_t i) { return float(cyskalyr::sin(double(i) * .01)) * .4f; });
    Pcm down(1, len, [](std::size_t, std::size_t i) { return -float(cyskalyr::sin(double(i) * .01)) * .4f; });
    CY_CHECK_OK(m.engine.registerSound({SoundId{"up"}, 48000, false, 0, 0}, up.view()));
    CY_CHECK_OK(m.engine.registerSound({SoundId{"down"}, 48000, false, 0, 0}, down.view()));
    MusicSegmentDesc seg;
    seg.id = SegmentId{"Cancel"};
    seg.stems = {{SoundId{"up"}}, {SoundId{"down"}}};
    CY_CHECK_OK(m.engine.registerMusicSegment(seg));
    CY_CHECK(m.engine.unregisterSound(SoundId{"up"}) == Status::busy); // pinned by the segment
    CY_CHECK_OK(m.engine.playMusic(SegmentId{"Cancel"}));
    Session session(m.engine, 4.0, 1000);
    session.runUntil(4.0); // > 2 loops
    CY_CHECK(peak(session.channel(0, 0, 4.0)) == 0.0); // exact cancellation: same clock for both
    // Vertical layering: fading the second stem out reveals the first, without a step.
    CY_CHECK_OK(m.engine.setMusicStemVolume(1, -144, 200));
    Session tail(m.engine, 1.0, 1000);
    tail.runUntil(1.0);
    CY_CHECK_NEAR(peak(tail.channel(0, .6, 1.0)), .4 * .70710678, 2e-3);
    CY_CHECK(maxStep(tail.channel(0, 0, 1.0)) < .01);
}

CY_TEST(transitionsLandExactlyOnBeatAndBar) {
    MusicWorld m;
    auto a = dcPcm(192000, .25f);
    Pcm b(2, 192000, [](std::size_t, std::size_t i) { return i == 0 ? .8f : .5f; });
    Pcm sting(2, 4800, [](std::size_t, std::size_t i) { return i == 0 ? .125f : 0.f; });
    CY_CHECK_OK(m.engine.registerSound({SoundId{"A"}, 48000, false, 0, 0}, a.view()));
    CY_CHECK_OK(m.engine.registerSound({SoundId{"B"}, 48000, false, 0, 0}, b.view()));
    CY_CHECK_OK(m.engine.registerSound({SoundId{"Sting"}, 48000, false, 0, 0}, sting.view()));
    MusicSegmentDesc sa;
    sa.id = SegmentId{"A"};
    sa.stems = {{SoundId{"A"}}};
    CY_CHECK_OK(m.engine.registerMusicSegment(sa));
    MusicSegmentDesc sb = sa;
    sb.id = SegmentId{"B"};
    sb.stems = {{SoundId{"B"}}};
    CY_CHECK_OK(m.engine.registerMusicSegment(sb));
    CY_CHECK_OK(m.engine.playMusic(SegmentId{"A"}));
    Session session(m.engine, 6.0, 1000);
    session.runUntil(.3);
    const auto s0 = m.startOf(SegmentId{"A"});
    CY_CHECK(s0 != ~0ull);
    // Stinger on the next beat: its marker lands on beat 1 of A.
    CY_CHECK_OK(m.engine.triggerStinger({SoundId{"Sting"}, MusicSync::nextBeat, 0}));
    CY_CHECK_OK(m.engine.transitionMusic({SegmentId{"B"}, MusicSync::nextBar, 0, 0}));
    session.runUntil(3.0);
    const auto out = session.recording.block().channel(0);
    const std::size_t beat1 = std::size_t(s0 + 24000), bar1 = std::size_t(s0 + 96000);
    CY_CHECK_NEAR(out[beat1 - 1], .25, 1e-6);
    CY_CHECK_NEAR(out[beat1], .25 + .125, 1e-6); // stinger exactly on the beat
    CY_CHECK_NEAR(out[beat1 + 1], .25, 1e-6);
    CY_CHECK_NEAR(out[bar1 - 1], .25, 1e-6); // last sample of A
    CY_CHECK_NEAR(out[bar1], .8, 1e-6);      // first sample of B: exactly on the bar
    CY_CHECK_NEAR(out[bar1 + 1], .5, 1e-6);
    CY_CHECK(m.startOf(SegmentId{"B"}) == s0 + 96000);
    // Beat callbacks from A then B, sample exact and in order.
    std::vector<std::uint64_t> beatFrames;
    for (const auto& e : m.events)
        if (e.kind == MusicEvent::Kind::beat || e.kind == MusicEvent::Kind::bar)
            beatFrames.push_back(e.frame);
    CY_CHECK(beatFrames.size() >= 6);
    bool exact = true;
    for (std::size_t i = 0; i < beatFrames.size(); ++i)
        exact = exact && beatFrames[i] == s0 + 24000 * i;
    CY_CHECK(exact);
    std::size_t bars = 0;
    for (const auto& e : m.events)
        bars += e.kind == MusicEvent::Kind::bar;
    CY_CHECK(bars >= 2);
    // Next-beat transition back to A with a 500 ms post-exit tail of B.
    const auto beforeCount = m.events.size();
    (void)beforeCount;
    CY_CHECK_OK(m.engine.transitionMusic({SegmentId{"A"}, MusicSync::nextBeat, 500, 0}));
    session.runUntil(6.0);
    const auto sA2 = m.startOf(SegmentId{"A"}) == s0 ? [&] {
        std::uint64_t f = ~0ull;
        for (const auto& e : m.events)
            if (e.kind == MusicEvent::Kind::segmentStarted && e.segment == SegmentId{"A"} && e.frame != s0)
                f = e.frame;
        return f;
    }() : ~0ull;
    CY_CHECK(sA2 != ~0ull);
    CY_CHECK((sA2 - (s0 + 96000)) % 24000 == 0); // on a beat of B
    CY_CHECK(out[std::size_t(sA2) + 4800] > .25f + .1f); // B's tail is still sounding
    CY_CHECK_NEAR(out[std::size_t(sA2) + 30000], .25, 1e-6); // tail over after 500 ms
}

CY_TEST(exitCueAndStop) {
    MusicWorld m;
    auto a = dcPcm(96000, .25f);
    CY_CHECK_OK(m.engine.registerSound({SoundId{"A"}, 48000, false, 0, 0}, a.view()));
    MusicSegmentDesc sa;
    sa.id = SegmentId{"A"};
    sa.stems = {{SoundId{"A"}}};
    sa.exitCueBeat = 3; // exit on the 4th beat
    CY_CHECK_OK(m.engine.registerMusicSegment(sa));
    MusicSegmentDesc sb = sa;
    sb.id = SegmentId{"B"};
    sb.exitCueBeat = 0;
    CY_CHECK_OK(m.engine.registerMusicSegment(sb));
    CY_CHECK_OK(m.engine.playMusic(SegmentId{"A"}));
    Session session(m.engine, 3.0, 1000);
    session.runUntil(.1);
    CY_CHECK_OK(m.engine.transitionMusic({SegmentId{"B"}, MusicSync::exitCue, 0, 0}));
    session.runUntil(2.0);
    CY_CHECK(m.startOf(SegmentId{"B"}) == m.startOf(SegmentId{"A"}) + 72000);
    CY_CHECK_OK(m.engine.stopMusic(100));
    session.runUntil(3.0);
    CY_CHECK(peak(session.channel(0, 2.5, 3.0)) == 0);
    bool stopped = false;
    for (const auto& e : m.events)
        stopped = stopped || e.kind == MusicEvent::Kind::stopped;
    CY_CHECK(stopped);
}

CY_TEST_MAIN("EventAndMusicRegression")
