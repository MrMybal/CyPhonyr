// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Jalon 4: self-contained .cybank banks (round trip, corruption, file I/O), extension points
// injected with mocks (ISoundBankCodec, IPayloadCompressor, IAcousticGeometryProvider), and
// read-ahead streaming (synchronous bit-exact, threaded without underrun, underrun reporting,
// loops, virtual stream voices). 100 % standalone: no CyKive / CyFold / Cyphys.
#include "EngineFixture.h"
#include <chrono>
#include <cstring>
#include <filesystem>
#include <thread>
#include <cyskalyr/core/Constants.h>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
std::filesystem::path outputDir() {
#ifdef CYPHONYR_TEST_OUTPUT_DIR
    std::filesystem::path p = CYPHONYR_TEST_OUTPUT_DIR;
#else
    std::filesystem::path p = "test-output";
#endif
    std::filesystem::create_directories(p);
    return p;
}
BankSound planarSound(SoundId id, std::size_t channels, std::size_t frames, float (*f)(std::size_t, std::size_t),
                      SampleFormat fmt = SampleFormat::float32, SoundStorage storage = SoundStorage::ram,
                      bool loop = false) {
    std::vector<float> data(channels * frames);
    std::vector<const float*> ptrs(channels);
    for (std::size_t ch = 0; ch < channels; ++ch) {
        for (std::size_t i = 0; i < frames; ++i)
            data[ch * frames + i] = f(ch, i);
        ptrs[ch] = data.data() + ch * frames;
    }
    return BankSound::fromPlanar({id, 48000, loop, 0, 0}, ptrs, frames, fmt, storage);
}
SoundBankData sampleBank() {
    SoundBankData b;
    b.id = BankId{"Bank_Main"};
    b.name = "Main bank";
    b.contentVersion = 7;
    b.sounds.push_back(planarSound(SoundId{"beep"}, 1, 4800, [](std::size_t, std::size_t i) { return float(cyskalyr::sin(double(i) * .1)) * .5f; }));
    b.sounds.push_back(planarSound(SoundId{"pad"}, 2, 9600, [](std::size_t ch, std::size_t i) { return float(i % 200) / 400.f * (ch ? -1.f : 1.f); }, SampleFormat::int16));
    b.sounds.push_back(planarSound(SoundId{"music"}, 2, 96000, [](std::size_t ch, std::size_t i) { return float(cyskalyr::sin(double(i) * (.01 + ch * .002))) * .2f; }, SampleFormat::float32, SoundStorage::stream, true));
    CueBuilder c(CueId{"Beep"});
    const auto w = c.wave(SoundId{"beep"}, -3, 1);
    const auto p = c.procedural({ProceduralKind::sine, 440, .1f});
    const auto r = c.random({w, p}, 1, {2, 1});
    const auto s = c.switchOn(SwitchGroupId{"Surface"}, {SwitchValueId{"Grass"}, SwitchValueId{"Rock"}}, {r, w}, 0);
    c.node(s).bindings.push_back({RtpcId{"rpm"}, CueTarget::lowpassHz, {CurveShape::piecewiseSpline, {{0, 200}, {.5f, 4000}, {1, 20000}}}});
    const auto bl = c.blend(RtpcId{"rpm"}, {{0, 0, .4f, .6f}, {.4f, .6f, 1, 1}}, {s, p});
    c.root(c.sequence({c.layer({bl}), w}, true));
    c.desc().bus = buses::sfx;
    c.desc().priority = 99;
    c.desc().reverbSendDb = -12;
    c.desc().spatial = false;
    b.cues.push_back(c.build());
    EventDesc ev;
    ev.id = EventId{"Play_Beep"};
    EventAction a;
    a.type = ActionType::setRtpc;
    a.rtpc = RtpcId{"rpm"};
    a.number = .25f;
    ev.actions.push_back(a);
    a = {};
    a.type = ActionType::playCue;
    a.cue = CueId{"Beep"};
    ev.actions.push_back(a);
    b.events.push_back(ev);
    EventDesc mus;
    mus.id = EventId{"Play_Music"};
    a = {};
    a.type = ActionType::playMusic;
    a.segment = SegmentId{"Theme"};
    a.sync = MusicSync::immediate;
    a.fadeMs = 0;
    mus.actions.push_back(a);
    b.events.push_back(mus);
    b.rtpcs.push_back({RtpcId{"rpm"}, 0, 1, 0, 50});
    b.switchGroups.push_back({SwitchGroupId{"Surface"}, SwitchValueId{"Grass"}});
    b.snapshots.push_back({snapshots::pause, {{buses::sfx, -20, 300}}, 100, 200});
    MusicSegmentDesc seg;
    seg.id = SegmentId{"Theme"};
    seg.stems = {{SoundId{"pad"}, -2}};
    seg.tempo = {{0, 100, 3}, {6, 140, 4}};
    seg.exitCueBeat = 3;
    b.segments.push_back(seg);
    b.concurrency.push_back({ConcurrencyGroupId{"UI"}, 3, StealPolicy::stealQuietest, 25, 7});
    return b;
}
std::vector<std::byte> encode(const SoundBankData& b, IPayloadCompressor* c = nullptr) {
    NativeBankCodec codec;
    std::vector<std::byte> out;
    (void)codec.encode(b, out, c);
    return out;
}

// Run-length "compressor" mock (stable id), exercising the IPayloadCompressor path.
struct RleCompressor final : IPayloadCompressor {
    int compressCalls = 0, decompressCalls = 0;
    std::uint32_t id() const noexcept override {
        return fourcc('M', 'R', 'L', 'E');
    }
    Status compress(std::span<const std::byte> in, std::vector<std::byte>& out) override {
        ++compressCalls;
        out.clear();
        for (std::size_t i = 0; i < in.size();) {
            std::size_t n = 1;
            while (i + n < in.size() && in[i + n] == in[i] && n < 255)
                ++n;
            out.push_back(std::byte(n));
            out.push_back(in[i]);
            i += n;
        }
        return Status::ok;
    }
    Status decompress(std::span<const std::byte> in, std::span<std::byte> out) override {
        ++decompressCalls;
        std::size_t at = 0;
        for (std::size_t i = 0; i + 1 < in.size(); i += 2)
            for (std::size_t k = 0; k < std::size_t(in[i]); ++k) {
                if (at >= out.size())
                    return Status::format_error;
                out[at++] = in[i + 1];
            }
        return at == out.size() ? Status::ok : Status::format_error;
    }
};
// Codec mock wrapping the native one (ISoundBankCodec injection).
struct CountingCodec final : ISoundBankCodec {
    NativeBankCodec inner;
    int encodes = 0, decodes = 0;
    std::uint32_t id() const noexcept override {
        return fourcc('M', 'O', 'C', 'K');
    }
    const char* name() const noexcept override {
        return "mock";
    }
    Status encode(const SoundBankData& b, std::vector<std::byte>& out, IPayloadCompressor* c) override {
        ++encodes;
        return inner.encode(b, out, c);
    }
    Status decode(std::span<const std::byte> in, SoundBankData& out, const CompressorRegistry& r) override {
        ++decodes;
        return inner.decode(in, out, r);
    }
};
} // namespace

CY_TEST(nativeBankRoundTripIsLossless) {
    const auto bank = sampleBank();
    const auto bytes = encode(bank);
    CY_CHECK(bytes.size() > 400000);
    NativeBankCodec codec;
    SoundBankData back;
    CY_CHECK_OK(codec.decode(bytes, back, {}));
    CY_CHECK(encode(back) == bytes); // every field survives (re-encoding is byte-identical)
    CY_CHECK(back.id == bank.id && back.name == "Main bank" && back.contentVersion == 7);
    CY_CHECK(back.sounds.size() == 3 && back.sounds[2].storage == SoundStorage::stream && back.sounds[2].desc.loop);
    CY_CHECK(back.sounds[1].format == SampleFormat::int16 && back.sounds[1].payload == bank.sounds[1].payload);
    CY_CHECK(back.cues.size() == 1 && back.cues[0].nodes.size() == bank.cues[0].nodes.size());
    CY_CHECK_OK(back.cues[0].validate());
    CY_CHECK(back.cues[0].nodes[3].bindings[0].curve.points.size() == 3);
    CY_CHECK(back.events[0].actions[0].type == ActionType::setRtpc && back.events[0].actions[0].number == .25f);
    CY_CHECK(back.segments[0].tempo.size() == 2 && back.segments[0].tempo[1].bpm == 140);
    CY_CHECK(back.concurrency[0].policy == StealPolicy::stealQuietest && back.concurrency[0].maxInstances == 3);
    CY_CHECK(back.snapshots[0].buses[0].lowpassHz == 300);
    std::vector<float> pcm;
    CY_CHECK_OK(back.sounds[0].decode(pcm));
    CY_CHECK(pcm.size() == 4800 && pcm[10] == float(cyskalyr::sin(1.0)) * .5f); // float32 bit exact
    CY_CHECK_OK(back.sounds[1].decode(pcm));
    CY_CHECK_NEAR(pcm[150], 150.f / 400.f, 1.f / 32767.f); // int16 quantisation bound
}

CY_TEST(corruptionAndVersionsAreDetected) {
    const auto bytes = encode(sampleBank());
    NativeBankCodec codec;
    SoundBankData out;
    auto flipped = bytes;
    flipped[flipped.size() / 2] ^= std::byte{0x40};
    CY_CHECK(codec.decode(flipped, out, {}) == Status::checksum_mismatch);
    CY_CHECK(codec.decode(std::span(bytes).first(bytes.size() - 100), out, {}) == Status::format_error);
    auto magic = bytes;
    magic[0] = std::byte{'X'};
    CY_CHECK(codec.decode(magic, out, {}) == Status::format_error);
    auto future = bytes;
    future[8] = std::byte{9}; // format version 9
    CY_CHECK(codec.decode(future, out, {}) == Status::version_mismatch);
    CY_CHECK(NativeBankCodec::checkHeader(future).fileVersion == 9);
    // Format 1 (CyPhonyr 0.1, metres) is refused with an explanation, never converted.
    CY_CHECK(bytes[8] == std::byte{2} && NativeBankCodec::checkHeader(bytes).status == Status::ok);
    auto old = bytes;
    old[8] = std::byte{1};
    CY_CHECK(codec.decode(old, out, {}) == Status::version_mismatch);
    const auto check = NativeBankCodec::checkHeader(old);
    CY_CHECK(check.status == Status::version_mismatch && check.fileVersion == 1);
    CY_CHECK(std::strstr(check.message, "format 1") != nullptr && std::strstr(check.message, "rebuild") != nullptr);
    std::printf("    format 1 refused: %s\n", check.message);
    CY_CHECK(codec.decode(std::span(bytes).first(10), out, {}) == Status::format_error);
}

CY_TEST(bankFilesRoundTripAtomically) {
    const auto path = outputDir() / "main.cybank";
    const auto bank = sampleBank();
    CY_CHECK_OK(saveBankFile(bank, path));
    CY_CHECK(std::filesystem::file_size(path) == encode(bank).size());
    SoundBankData back;
    CY_CHECK_OK(loadBankFile(path, back));
    CY_CHECK(encode(back) == encode(bank));
    CY_CHECK(loadBankFile(outputDir() / "missing.cybank", back) == Status::io_error);
}

CY_TEST(payloadCompressorInjection) {
    SoundBankData bank;
    bank.id = BankId{"Quiet"};
    bank.sounds.push_back(planarSound(SoundId{"silence"}, 2, 48000, [](std::size_t, std::size_t) { return 0.f; }));
    RleCompressor rle;
    const auto raw = encode(bank), packed = encode(bank, &rle);
    CY_CHECK(rle.compressCalls == 1);
    CY_CHECK(packed.size() * 50 < raw.size());
    NativeBankCodec codec;
    SoundBankData out;
    CY_CHECK(codec.decode(packed, out, {}) == Status::unsupported); // compressor not provided
    CompressorRegistry reg;
    reg.add(&rle);
    CY_CHECK_OK(codec.decode(packed, out, reg));
    CY_CHECK(rle.decompressCalls == 1);
    CY_CHECK(encode(out) == raw);
}

CY_TEST(bankCodecInjectionAndEngineLoad) {
    CountingCodec mock;
    const auto path = outputDir() / "mock.bank";
    CY_CHECK_OK(saveBankFile(sampleBank(), path, &mock));
    SoundBankData bank;
    CY_CHECK_OK(loadBankFile(path, bank, &mock));
    CY_CHECK(mock.encodes == 1 && mock.decodes == 1);
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize());
    CY_CHECK_OK(engine.loadBank(bank));
    CY_CHECK(engine.loadBank(bank) == Status::rejected);
    CY_CHECK(engine.isBankLoaded(BankId{"Bank_Main"}));
    CY_CHECK(engine.hasSound(SoundId{"beep"}) && engine.hasSound(SoundId{"music"}));
    CY_CHECK(engine.parameters().hasRtpc(RtpcId{"rpm"}));
    Status s;
    auto inst = engine.postEvent(EventId{"Play_Beep"}, {}, &s);
    CY_CHECK(s == Status::ok && inst.isPlaying());
    CY_CHECK_NEAR(engine.parameters().globalTarget(RtpcId{"rpm"}), .25, 1e-6);
    (void)engine.postEvent(EventId{"Play_Music"}, {}, &s);
    CY_CHECK(s == Status::ok);
    CY_CHECK_OK(engine.pushSnapshot(snapshots::pause));
    Session session(engine, .5);
    session.runUntil(.5);
    CY_CHECK(peak(session.channel(0, 0, .5)) > .01);
    CY_CHECK_OK(engine.unloadBank(BankId{"Bank_Main"}));
    CY_CHECK(!engine.isBankLoaded(BankId{"Bank_Main"}));
    CY_CHECK(!engine.hasSound(SoundId{"beep"}));
    (void)engine.postEvent(EventId{"Play_Beep"}, {}, &s);
    CY_CHECK(s == Status::not_found);
    CY_CHECK(engine.unloadBank(BankId{"Bank_Main"}) == Status::not_found);
    // Segment and snapshot fade out on the audio thread, then everything is released.
    Session after(engine, .6);
    after.runUntil(.6);
    CY_CHECK(!engine.hasSound(SoundId{"pad"}));
    CY_CHECK(engine.pushSnapshot(snapshots::pause) == Status::not_found);
    CY_CHECK(engine.playMusic(SegmentId{"Theme"}) == Status::not_found);
    CY_CHECK(rms(after.channel(0, .5, .6)) < .1 * rms(after.channel(0, 0, .05))); // only the reverb tail decays
    CY_CHECK(engine.telemetry().totalVoices == 0);
    CY_CHECK_OK(engine.loadBank(bank)); // ids are free again: the bank reloads cleanly
    CY_CHECK(engine.hasSound(SoundId{"pad"}));
}

CY_TEST(geometryProviderInjection) {
    struct CountingProvider : IAcousticGeometryProvider {
        int calls = 0;
        void traceOcclusion(std::span<const OcclusionQuery> q, std::span<OcclusionResult> r) override {
            ++calls;
            for (std::size_t i = 0; i < q.size(); ++i) {
                r[i] = {};
                r[i].blocked = true;
                r[i].transmission = {.1f, .1f, .1f};
            }
        }
    } provider;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize());
    const auto e = engine.createEmitter({.position = {500, 0, 0}});
    VoiceDesc d;
    d.procedural = {ProceduralKind::sine, 300, .3f};
    d.emitter = e;
    d.attenuation.minDistance = 10000;
    (void)engine.playVoice(d);
    Session open(engine, .3);
    open.runUntil(.3);
    const double a = rms(open.channel(0, .1, .3));
    engine.setAcousticProvider(&provider);
    Session closed(engine, .6);
    closed.runUntil(.6);
    CY_CHECK(provider.calls > 10);
    CY_CHECK_NEAR(toDb(rms(closed.channel(0, .4, .6)) / a), -20, 1);
    engine.setAcousticProvider(nullptr);
    Session back(engine, .6);
    back.runUntil(.6);
    CY_CHECK_NEAR(toDb(rms(back.channel(0, .4, .6)) / a), 0, .3);
}

namespace {
float rampValue(std::size_t ch, std::size_t i) {
    return float(double(i % 480000) / 480000.0) * (ch ? -.5f : .5f); // below the -1 dBFS limiter
}
std::shared_ptr<std::vector<float>> rampData(std::size_t frames) {
    auto d = std::make_shared<std::vector<float>>(2 * frames);
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (std::size_t i = 0; i < frames; ++i)
            (*d)[ch * frames + i] = rampValue(ch, i);
    return d;
}
bool outputIsRamp(const Session& s, std::size_t first, std::size_t count, std::size_t start, double tol = 0) {
    const auto l = s.recording.block().channel(0), r = s.recording.block().channel(1);
    for (std::size_t t = first; t < first + count; ++t) {
        const float e = rampValue(0, t - start);
        if (cyskalyr::abs(l[t] - e) > tol || cyskalyr::abs(r[t] + e) > tol)
            return false;
    }
    return true;
}
} // namespace

CY_TEST(synchronousStreamingIsBitExact) {
    EngineConfig cfg;
    cfg.streaming.synchronous = true;
    cfg.streaming.ringFrames = 8192;
    cfg.streaming.chunkFrames = 1024;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 480000;
    auto data = rampData(frames);
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"ramp"}, 48000, false, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000);
    }));
    CY_CHECK(engine.registerStreamSound({SoundId{"lofi"}, 8000, false, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 8000);
    }) == Status::unsupported); // outside the resampler envelope
    VoiceDesc d;
    d.sound = SoundId{"ramp"};
    d.bus = buses::music;
    const auto id = engine.playVoice(d);
    CY_CHECK(engine.streamStats().activeStreams == 1);
    Session s(engine, 10.5, 960);
    s.runUntil(10.5);
    CY_CHECK(outputIsRamp(s, 0, frames, 0));
    CY_CHECK(engine.streamStats().underrunEvents == 0);
    CY_CHECK(!engine.isPlaying(id)); // ended at the end of the stream
    CY_CHECK(engine.streamStats().activeStreams == 0);
    CY_CHECK(peak(s.channel(0, 10.1, 10.5)) == 0);
}

CY_TEST(threadedStreamingWithoutUnderrun) {
    EngineConfig cfg;
    cfg.streaming.ringFrames = 48000;
    cfg.streaming.chunkFrames = 4096;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 480000;
    auto data = rampData(frames);
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"ramp"}, 48000, false, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000, 2.0); // slow "disk"
    }));
    VoiceDesc d;
    d.sound = SoundId{"ramp"};
    (void)engine.playVoice(d);
    Session s(engine, 10.0, 960);
    // ~4x real time: 20 ms of audio every 5 ms of wall clock.
    s.runUntil(10.0, [](std::size_t) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); });
    CY_CHECK(engine.streamStats().underrunEvents == 0);
    CY_CHECK(engine.telemetry().streamUnderruns == 0);
    CY_CHECK(outputIsRamp(s, 0, s.at(9.9), 0));
}

CY_TEST(underrunsAreReportedNotFatal) {
    EngineConfig cfg;
    cfg.streaming.ringFrames = 512;
    cfg.streaming.chunkFrames = 256;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 480000;
    auto data = rampData(frames);
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"slow"}, 48000, false, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000, 30.0);
    }));
    VoiceDesc d;
    d.sound = SoundId{"slow"};
    (void)engine.playVoice(d);
    Session s(engine, 1.0, 960);
    s.runUntil(1.0); // as fast as possible: the starving stream underruns
    CY_CHECK(engine.streamStats().underrunEvents > 0);
    CY_CHECK(engine.telemetry().streamUnderruns > 0);
    CY_CHECK(engine.telemetry().totalVoices == 1); // still alive, silence where data was missing
}

CY_TEST(loopedStreamIsSeamless) {
    EngineConfig cfg;
    cfg.streaming.synchronous = true;
    cfg.streaming.ringFrames = 4096;
    cfg.streaming.chunkFrames = 700;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 1000;
    auto data = std::make_shared<std::vector<float>>(2 * frames);
    for (std::size_t i = 0; i < 2 * frames; ++i)
        (*data)[i] = float(i % frames) / float(frames) * .5f;
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"saw"}, 48000, true, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000);
    }));
    VoiceDesc d;
    d.sound = SoundId{"saw"};
    (void)engine.playVoice(d);
    Session s(engine, 1.0, 960);
    s.runUntil(1.0);
    const auto out = s.recording.block().channel(0);
    bool periodic = true;
    for (std::size_t t = 0; t < 47000; ++t)
        periodic = periodic && out[t] == float(t % frames) / float(frames) * .5f;
    CY_CHECK(periodic);
}

CY_TEST(virtualStreamVoiceKeepsItsClock) {
    EngineConfig cfg;
    cfg.maxPhysicalVoices = 1;
    cfg.streaming.synchronous = true;
    cfg.streaming.ringFrames = 8192;
    AudioEngine engine;
    CY_CHECK_OK(engine.initialize(cfg));
    constexpr std::size_t frames = 480000;
    auto data = rampData(frames);
    CY_CHECK_OK(engine.registerStreamSound({SoundId{"ramp"}, 48000, false, 0, 0}, 2, frames, [=] {
        return std::make_unique<MemoryStreamSource>(data, 2, frames, 48000);
    }));
    VoiceDesc a;
    a.sound = SoundId{"ramp"};
    a.priority = 100;
    const auto ida = engine.playVoice(a);
    Session s(engine, 3.0, 960);
    s.runUntil(.5);
    VoiceDesc b;
    b.procedural = {ProceduralKind::dc, 0, 0};
    b.priority = 220;
    const auto idb = engine.playVoice(b);
    s.runUntil(1.5);
    CY_CHECK(!engine.isPhysical(ida));
    CY_CHECK_OK(engine.stopVoice(idb, 5));
    s.runUntil(3.0);
    CY_CHECK(engine.isPhysical(ida));
    CY_CHECK(outputIsRamp(s, s.at(2.5), s.at(.5), 0)); // stream consumed while virtual
}

CY_TEST(resampledStreamsFollowRatePitchAndDoppler) {
    auto measure = [](float semitones, float velocity) {
        EngineConfig cfg;
        cfg.streaming.synchronous = true;
        cfg.streaming.ringFrames = 16384;
        cfg.spatial.airAbsorption = false;
        AudioEngine engine;
        (void)engine.initialize(cfg);
        constexpr std::size_t frames = 441000; // 10 s at 44.1 kHz
        auto data = std::make_shared<std::vector<float>>(2 * frames);
        for (std::size_t i = 0; i < frames; ++i)
            (*data)[i] = (*data)[frames + i] = float(cyskalyr::sin(cyskalyr::Constants<double>::twoPi * 1000.0 * double(i) / 44100.0)) * .3f;
        (void)engine.registerStreamSound({SoundId{"tone"}, 44100, false, 0, 0}, 2, frames, [=] {
            return std::make_unique<MemoryStreamSource>(data, 2, frames, 44100);
        });
        VoiceDesc d;
        d.sound = SoundId{"tone"};
        d.pitchSemitones = semitones;
        if (velocity != 0) {
            d.emitter = engine.createEmitter({.position = {2000, 0, 0}, .velocity = {velocity, 0, 0}});
            d.attenuation.minDistance = 10000;
        }
        (void)engine.playVoice(d);
        Session s(engine, 1.5, 960);
        s.runUntil(1.5);
        const auto ch = s.channel(0, .5, 1.5);
        std::size_t crossings = 0;
        for (std::size_t i = 1; i < ch.size(); ++i)
            crossings += (ch[i - 1] < 0) != (ch[i] < 0);
        return std::pair{double(crossings) * .5 * 48000 / double(ch.size()), engine.streamStats().underrunEvents};
    };
    const auto [base, u0] = measure(0, 0);        // 44.1 kHz source on a 48 kHz engine
    const auto [octave, u1] = measure(12, 0);     // pitch shifted stream
    const auto [doppler, u2] = measure(0, -3430); // approaching spatial stream (cm/s)
    CY_CHECK_NEAR(base, 1000, 5);
    CY_CHECK_NEAR(octave, 2000, 10);
    CY_CHECK_NEAR(doppler, 1000 * 34300.0 / (34300.0 - 3430.0), 10);
    CY_CHECK(u0 == 0 && u1 == 0 && u2 == 0);
}

CY_TEST_MAIN("BanksAndStreamingRegression")
