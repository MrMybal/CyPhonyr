// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Real-time contract proof: global operator new/delete are replaced; every allocation made
// while the audio render path runs (renderOffline inside a RealtimeScope) fails the test.
#include "AllocationHook.h"
#include "EngineFixture.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include <cyskalyr/core/Constants.h>
CYPHONYR_INSTALL_ALLOCATION_HOOK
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
} // namespace

CY_TEST(hookDetectsAllocations) {
    const auto before = realtimeAllocations.load();
    {
        RealtimeScope scope;
        // A direct call: a new-expression paired with its delete may be elided (Clang does).
        void* p = ::operator new(sizeof(int));
        ::operator delete(p);
    }
    CY_CHECK(realtimeAllocations.load() == before + 1);
    realtimeAllocations = 0;
    realtimeDeallocations = 0;
}

// Jalon 1 scenario: 2000 moving emitters virtualized onto 64 voices, stealing, snapshots,
// sidechain ducking, bus ramps, telemetry; 2000 blocks of 256 frames.
CY_TEST(voicePoolAndMixerRenderWithoutAllocating) {
    AudioEngine engine;
    EngineConfig cfg;
    cfg.maxPhysicalVoices = 64;
    cfg.maxVirtualVoices = 4096;
    CY_CHECK_OK(engine.initialize(cfg));
    Pcm loop(2, 24000, [](std::size_t ch, std::size_t i) { return float(cyskalyr::sin(double(i) * (.03 + .01 * ch))) * .05f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"loop"}, 44100, true, 0, 0}, loop.view()));
    CY_CHECK_OK(engine.registerConcurrencyGroup({ConcurrencyGroupId{"G"}, 300, StealPolicy::stealQuietest, 0, 5}));
    SnapshotDesc snap;
    snap.id = snapshots::combat;
    snap.buses = {{buses::sfx, -6, 0}, {buses::music, -3, 1200}};
    snap.fadeInMs = 100;
    CY_CHECK_OK(engine.registerSnapshot(snap));
    Lcg rng{1};
    std::vector<EmitterHandle> emitters;
    for (int i = 0; i < 2000; ++i) {
        const DVec3 p{(rng.next() - .5) * 60000, -(rng.next() - .5) * 60000, rng.next() * 1000};
        emitters.push_back(engine.createEmitter({.position = p, .velocity = {float(rng.next() * 400 - 200), 0, 0}}));
        VoiceDesc d;
        if (i % 3 == 0) {
            d.procedural = {ProceduralKind::sine, float(100 + i % 700), .03f};
        } else {
            d.sound = SoundId{"loop"};
            d.pitchSemitones = float(i % 7) - 3;
        }
        d.emitter = emitters.back();
        d.group = i % 5 == 0 ? ConcurrencyGroupId{"G"} : ConcurrencyGroupId{};
        d.reverbSendDb = -12;
        (void)engine.playVoice(d);
    }
    VoiceDesc music;
    music.procedural = {ProceduralKind::sine, 110, .2f};
    music.bus = buses::music;
    (void)engine.playVoice(music);
    cydsp::AudioBuffer<float> out;
    CY_CHECK_OK(fromDsp(out.resize(2, 256)));
    PlayingId dialogue{};
    std::uint64_t worst = 0;
    for (int block = 0; block < 2000; ++block) {
        // ---- game thread work (allowed to allocate) ----
        for (int k = 0; k < 20; ++k) {
            const auto idx = std::size_t(rng.next() * double(emitters.size()));
            (void)engine.setEmitterPosition(emitters[idx], {(rng.next() - .5) * 60000, -(rng.next() - .5) * 60000, 100});
        }
        if (block % 50 == 0)
            CY_CHECK_OK(engine.setListener(0, {.orientation = yaw(-float(block) * .01f), .position = {(rng.next() - .5) * 10000, 0, 0}}));
        if (block == 300)
            CY_CHECK_OK(engine.pushSnapshot(snapshots::combat));
        if (block == 900)
            CY_CHECK_OK(engine.popSnapshot(snapshots::combat));
        if (block == 400) {
            VoiceDesc d;
            d.procedural = {ProceduralKind::noise, 0, .2f};
            d.bus = buses::dialogue;
            d.priority = 255;
            dialogue = engine.playVoice(d);
        }
        if (block == 1200)
            (void)engine.stopVoice(dialogue, 50);
        if (block % 100 == 7)
            (void)engine.setBusVolume(buses::sfx, float(-(block % 400)) / 40.f, 30);
        engine.update(256.0 / 48000.0);
        // ---- audio thread work (must not allocate) ----
        const auto before = realtimeAllocations.load();
        {
            RealtimeScope scope;
            CY_CHECK_OK(engine.renderOffline(out, 256));
        }
        worst = std::max(worst, realtimeAllocations.load() - before);
    }
    CY_CHECK(realtimeAllocations.load() == 0);
    CY_CHECK(realtimeDeallocations.load() == 0);
    CY_CHECK(worst == 0);
    const auto t = engine.telemetry();
    CY_CHECK(t.physicalVoices <= 64 && t.totalVoices > 1900);
    std::printf("    2000 blocks, %u physical / %u total voices, %llu allocations in render\n",
                t.physicalVoices, t.totalVoices, (unsigned long long)realtimeAllocations.load());
}

// Jalon 2 scenario: event instances (blend cue driven by a slewed RTPC), interactive music
// (stems, quantised transitions with tails, stingers, beat callbacks).
CY_TEST(eventsAndMusicRenderWithoutAllocating) {
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize());
    Pcm stem(2, 96000, [](std::size_t ch, std::size_t i) { return float(cyskalyr::sin(double(i) * (.02 + .005 * ch))) * .1f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"stem"}, 48000, false, 0, 0}, stem.view()));
    Pcm sting(1, 4800, [](std::size_t, std::size_t i) { return float(i % 100) / 1000.f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"sting"}, 44100, false, 0, 0}, sting.view()));
    for (const char* id : {"A", "B"}) {
        MusicSegmentDesc seg;
        seg.id = SegmentId{id};
        seg.stems = {{SoundId{"stem"}}, {SoundId{"stem"}, -6}};
        CY_CHECK_OK(engine.registerMusicSegment(seg));
    }
    const RtpcId rpm{"rpm"};
    CY_CHECK_OK(engine.defineRtpc({rpm, 0, 1, 0, 200}));
    EventRegistry reg;
    CueBuilder b(CueId{"Engine"});
    const auto lo = b.procedural({ProceduralKind::sine, 100, .1f}), hi = b.procedural({ProceduralKind::sine, 900, .1f});
    b.root(b.blend(rpm, {{0, 0, .4f, .6f}, {.4f, .6f, 1, 1}}, {lo, hi}));
    CY_CHECK_OK(reg.addCue(b.build()));
    CY_CHECK_OK(reg.addPlayEvent(EventId{"Play_Engine"}, CueId{"Engine"}));
    std::shared_ptr<const EventCatalog> cat;
    CY_CHECK_OK(reg.build(cat));
    CY_CHECK_OK(engine.setCatalog(cat));
    std::uint64_t beats = 0;
    engine.setMusicCallback([&](const MusicEvent&) { ++beats; });
    std::vector<PlayingInstance> instances;
    for (int i = 0; i < 16; ++i)
        instances.push_back(engine.postEvent(EventId{"Play_Engine"}));
    CY_CHECK_OK(engine.playMusic(SegmentId{"A"}));
    cydsp::AudioBuffer<float> out;
    CY_CHECK_OK(fromDsp(out.resize(2, 256)));
    for (int block = 0; block < 3000; ++block) {
        if (block % 200 == 10)
            CY_CHECK_OK(engine.transitionMusic({block % 400 == 10 ? SegmentId{"B"} : SegmentId{"A"}, MusicSync::nextBeat, 300, 20}));
        if (block % 97 == 0)
            CY_CHECK_OK(engine.triggerStinger({SoundId{"sting"}, MusicSync::nextBeat, -6}));
        if (block % 150 == 0)
            CY_CHECK_OK(engine.setMusicStemVolume(1, block % 300 == 0 ? -144.f : 0.f, 250));
        CY_CHECK_OK(engine.setRtpc(rpm, float(block % 500) / 500.f));
        engine.update(256.0 / 48000.0);
        RealtimeScope scope;
        CY_CHECK_OK(engine.renderOffline(out, 256));
    }
    CY_CHECK(realtimeAllocations.load() == 0);
    CY_CHECK(realtimeDeallocations.load() == 0);
    CY_CHECK(beats > 20);
}

// Jalon 4 scenario: streamed voices (threaded read-ahead), banks loaded on the game thread,
// stream voices demoted/promoted: the audio thread only consumes the lock-free rings.
CY_TEST(streamingRenderWithoutAllocating) {
    EngineConfig cfg;
    cfg.maxPhysicalVoices = 4;
    cfg.streaming.ringFrames = 24000;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 96000;
    auto data = std::make_shared<std::vector<float>>(2 * frames);
    for (std::size_t i = 0; i < data->size(); ++i)
        (*data)[i] = float(cyskalyr::sin(double(i) * .01)) * .1f;
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"amb"}, 48000, true, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000);
    }));
    std::vector<PlayingId> ids;
    for (int i = 0; i < 6; ++i) {
        VoiceDesc d;
        d.sound = SoundId{"amb"};
        d.priority = std::uint8_t(100 + i * 10);
        d.pitchSemitones = float(i % 3) * 2.f - 2.f; // exercises the resampling path
        ids.push_back(engine.playVoice(d));
    }
    cydsp::AudioBuffer<float> out;
    CY_CHECK_OK(fromDsp(out.resize(2, 256)));
    for (int block = 0; block < 3000; ++block) {
        if (block % 300 == 150)
            (void)engine.setVoiceGain(ids[std::size_t(block / 300 % 6)], -40);
        if (block % 300 == 0)
            (void)engine.setVoiceGain(ids[std::size_t(block / 300 % 6)], 0);
        engine.update(256.0 / 48000.0);
        RealtimeScope scope;
        CY_CHECK_OK(engine.renderOffline(out, 256));
    }
    CY_CHECK(realtimeAllocations.load() == 0);
    CY_CHECK(realtimeDeallocations.load() == 0);
    CY_CHECK(engine.streamStats().activeStreams == 6);
}

namespace {
// Mock geometry: a wall that moves across the scene, rooms, one image source per voice.
struct MovingWorld : IAcousticGeometryProvider {
    int frame = 0;
    void traceOcclusion(std::span<const OcclusionQuery> q, std::span<OcclusionResult> r) override {
        for (std::size_t i = 0; i < q.size(); ++i) {
            r[i] = {};
            r[i].blocked = (q[i].tag + std::uint32_t(frame / 40)) % 3 == 0;
            r[i].transmission = {.4f, .2f, .05f};
            r[i].hasDiffraction = q[i].tag % 2 == 0;
            r[i].diffraction = {300, 300, 30, 0};
        }
    }
    bool queryRoom(const DVec3& p, AcousticRoomInfo& out) override {
        out = {p.x > 0 ? 2u : 1u, (300 + 50.0 * (frame % 7)) * 1e6, 300 * 1e4, {.2, .3, .4}};
        return true;
    }
    std::uint32_t traceReflections(const DVec3& s, const DVec3&, std::span<ReflectionPath> out) override {
        for (auto& o : out)
            o = {{s.x, s.y - 600, s.z}, {.7f, .6f, .5f}};
        return std::uint32_t(out.size());
    }
};
} // namespace

// Jalon 5 (final) scenario: 64 physical spatial voices (HRTF / NeuralHRTF near, HOA7 far
// field), geometric acoustics (occlusion, diffraction, portals, early reflections, room ->
// reverb), physics impacts & sliding contacts, snapshots, ducking and interactive music:
// 10 000 complete audio blocks without a single dynamic allocation.
CY_TEST(fullEngineTenThousandBlocksWithoutAllocating) {
    EngineConfig cfg;
    cfg.outputMode = OutputMode::binaural;
    cfg.maxPhysicalVoices = 64;
    cfg.maxVirtualVoices = 1024;
    cfg.spatial.hoaOrder = 7;
    cfg.spatial.hoaDistance = 4000;
    cfg.acoustics.raysPerUpdate = 96;
    cfg.acoustics.reflectionsPerVoice = 2;
#ifdef CYPHONYR_TEST_NEURAL_MODEL
    {
        std::ifstream f(CYPHONYR_TEST_NEURAL_MODEL, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        cfg.spatial.neuralModel.resize(bytes.size());
        std::memcpy(cfg.spatial.neuralModel.data(), bytes.data(), bytes.size());
    }
#endif
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    MovingWorld world;
    engine.setAcousticProvider(&world);
    const AcousticRoomInfo rooms[] = {{1, 3e8, 3e6, {.2, .3, .4}}, {2, 3e8, 3e6, {.2, .3, .4}}};
    const AcousticPortalDesc portal[] = {{1, 1, 2, 20, .8, {.6, .4, .2}}};
    CY_CHECK_OK(engine.setAcousticPortals(rooms, portal));
    CY_CHECK_OK(engine.registerPhysicsMaterial({MaterialId{"Steel"}, 480, .4f, 1.3f, ModalSurfaceKind::plate}));
    ImpactSoundRule rule;
    rule.a = MaterialId{"Steel"};
    rule.cooldownMs = 0;
    CY_CHECK_OK(engine.addImpactRule(rule));
    Pcm loop(1, 24000, [](std::size_t, std::size_t i) { return float(cyskalyr::sin(double(i) * .07)) * .05f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"loop"}, 48000, true, 0, 0}, loop.view()));
    Pcm stem(2, 96000, [](std::size_t ch, std::size_t i) { return float(cyskalyr::sin(double(i) * (.01 + .002 * ch))) * .05f; });
    CY_CHECK_OK(engine.registerSound({SoundId{"stem"}, 48000, false, 0, 0}, stem.view()));
    for (const char* id : {"Explore", "Combat"}) {
        MusicSegmentDesc seg;
        seg.id = SegmentId{id};
        seg.stems = {{SoundId{"stem"}}, {SoundId{"stem"}, -3}};
        CY_CHECK_OK(engine.registerMusicSegment(seg));
    }
    SnapshotDesc snap;
    snap.id = snapshots::underwater;
    snap.buses = {{buses::sfx, -6, 900}, {buses::music, -9, 600}};
    CY_CHECK_OK(engine.registerSnapshot(snap));
    Lcg rng{77};
    std::vector<EmitterHandle> emitters;
    for (int i = 0; i < 200; ++i) {
        const double r = 100 + rng.next() * 12000, a = rng.next() * cyskalyr::Constants<double>::twoPi;
        emitters.push_back(engine.createEmitter(
            {.position = {r * cyskalyr::cos(a), -r * cyskalyr::sin(a), 100}, .velocity = {float(rng.next() * 600 - 300), 0, 0}}));
        VoiceDesc d;
        if (i % 2)
            d.sound = SoundId{"loop"};
        else
            d.procedural = {ProceduralKind::sine, float(150 + i * 5), .02f};
        d.emitter = emitters.back();
        d.reverbSendDb = -10;
        d.bus = i % 4 == 0 ? buses::ambience : buses::sfx;
        (void)engine.playVoice(d);
    }
    VoiceDesc dialogue;
    dialogue.procedural = {ProceduralKind::noise, 0, .1f};
    dialogue.bus = buses::dialogue;
    CY_CHECK_OK(engine.playMusic(SegmentId{"Explore"}));
    cydsp::AudioBuffer<float> out;
    CY_CHECK_OK(fromDsp(out.resize(2, 256)));
    std::uint32_t maxHoa = 0, maxHrtf = 0, maxContacts = 0;
    PlayingId talk{};
    for (int block = 0; block < 10000; ++block) {
        world.frame = block;
        for (int k = 0; k < 8; ++k) {
            const auto idx = std::size_t(rng.next() * double(emitters.size()));
            const double r = 100 + rng.next() * 12000, a = rng.next() * cyskalyr::Constants<double>::twoPi;
            (void)engine.setEmitterPosition(emitters[idx], {r * cyskalyr::cos(a), -r * cyskalyr::sin(a), 100});
        }
        CY_CHECK_OK(engine.setListener(0, {.orientation = yaw(-float(block) * .002f),
                                           .position = {cyskalyr::sin(block * .001) * 2000, 0, 0},
                                           .velocity = {100, 0, 0}}));
        if (block % 37 == 0) {
            ContactImpactEvent ev;
            ev.contactId = std::uint64_t(block);
            ev.worldPos = {rng.next() * 1000, -rng.next() * 1000, 0};
            ev.impulse = float(10 + 100 * rng.next()); // kg.cm/s
            ev.materialA = MaterialId{"Steel"};
            (void)engine.onContact(ev);
        }
        if (block % 500 < 200) {
            ContactImpactEvent slide;
            slide.phase = ContactImpactEvent::Phase::persist;
            slide.contactId = 1u << 30;
            slide.worldPos = {300, -100, 0};
            slide.tangentialSlideSpeed = 150; // cm/s
            slide.normalForce = 2000;         // kg.cm/s^2 (20 N)
            slide.materialA = MaterialId{"Steel"};
            (void)engine.onContact(slide);
        }
        if (block % 1000 == 100)
            CY_CHECK_OK(engine.pushSnapshot(snapshots::underwater));
        if (block % 1000 == 600)
            CY_CHECK_OK(engine.popSnapshot(snapshots::underwater));
        if (block % 800 == 50)
            talk = engine.playVoice(dialogue);
        if (block % 800 == 400)
            (void)engine.stopVoice(talk, 30);
        if (block % 700 == 350)
            CY_CHECK_OK(engine.transitionMusic({block % 1400 == 350 ? SegmentId{"Combat"} : SegmentId{"Explore"}, MusicSync::nextBar, 400, 0}));
        engine.update(256.0 / 48000.0);
        {
            RealtimeScope scope;
            CY_CHECK_OK(engine.renderOffline(out, 256));
        }
        const auto t = engine.telemetry();
        maxHoa = std::max(maxHoa, t.hoaVoices);
        maxHrtf = std::max(maxHrtf, t.hrtfVoices + t.neuralVoices);
        maxContacts = std::max(maxContacts, t.contactVoices);
    }
    std::printf("    10000 blocks: max %u HRTF/Neural + %u HOA voices, %u contact voices, %llu allocations\n",
                maxHrtf, maxHoa, maxContacts, (unsigned long long)realtimeAllocations.load());
    CY_CHECK(realtimeAllocations.load() == 0);
    CY_CHECK(realtimeDeallocations.load() == 0);
    CY_CHECK(maxHoa > 0 && maxHrtf > 0 && maxContacts > 0);
    CY_CHECK(engine.telemetry().physicalVoices <= 64);
    CY_CHECK(engine.acousticStats().raysTotal > 0);
}

CY_TEST_MAIN("RealtimeAllocationRegression")
