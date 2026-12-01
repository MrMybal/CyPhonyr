// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Interactive music + mixer states, entirely data driven through a .cybank built in memory:
// "Explore" and "Combat" segments (vertical stems), a bar-quantised transition, a stinger on
// the next beat, the "Underwater" snapshot (lowpass + attenuation) and dialogue ducking.
#include "cyphonyr/CyPhonyr.h"
#include <cyskalyr/core/Math.h>
#include <cstdio>
#include <vector>
#include <cyskalyr/core/Constants.h>
using namespace cyphonyr;

namespace {
BankSound tone(const char* id, double hz, float amp, std::size_t frames, SoundStorage storage = SoundStorage::ram) {
    std::vector<float> l(frames), r(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        l[i] = amp * float(cyskalyr::sin(cyskalyr::Constants<double>::twoPi * hz * double(i) / 48000.0));
        r[i] = l[i] * .8f;
    }
    const float* p[2] = {l.data(), r.data()};
    return BankSound::fromPlanar({SoundId{id}, 48000, false, 0, 0}, p, frames, SampleFormat::int16, storage);
}
} // namespace

int main() {
    SoundBankData bank;
    bank.id = BankId{"Music"};
    bank.name = "Interactive music demo";
    const std::size_t bars2 = 4 * 4 * 24000; // 4 bars of 4/4 at 120 bpm
    bank.sounds.push_back(tone("explore_pad", 110, .15f, bars2));
    bank.sounds.push_back(tone("explore_lead", 440, .05f, bars2));
    bank.sounds.push_back(tone("combat_drums", 80, .2f, bars2));
    bank.sounds.push_back(tone("sting", 880, .2f, 12000));
    bank.sounds.push_back(tone("voice", 300, .2f, 48000));
    bank.segments.push_back({SegmentId{"Explore"}, {{SoundId{"explore_pad"}}, {SoundId{"explore_lead"}, -6}}, {{0, 120, 4}}, 0, 0, true, buses::music});
    bank.segments.push_back({SegmentId{"Combat"}, {{SoundId{"combat_drums"}}}, {{0, 120, 4}}, 0, 0, true, buses::music});
    bank.snapshots.push_back({snapshots::underwater, {{buses::music, -6, 700}, {buses::sfx, -9, 500}}, 300, 600});
    CueBuilder vo(CueId{"Dialogue"});
    vo.root(vo.wave(SoundId{"voice"}));
    vo.desc().bus = buses::dialogue;
    vo.desc().spatial = false;
    bank.cues.push_back(vo.build());
    EventDesc talk{EventId{"Play_Dialogue"}, {}};
    EventAction a;
    a.type = ActionType::playCue;
    a.cue = CueId{"Dialogue"};
    talk.actions.push_back(a);
    bank.events.push_back(talk);

    NativeBankCodec codec;
    std::vector<std::byte> bytes;
    SoundBankData loaded;
    if (codec.encode(bank, bytes, nullptr) != Status::ok || codec.decode(bytes, loaded, {}) != Status::ok)
        return 1;
    std::printf("bank: %zu bytes, %zu sounds, %zu segments\n", bytes.size(), loaded.sounds.size(), loaded.segments.size());

    AudioEngine engine;
    if (engine.initialize() != Status::ok || engine.loadBank(loaded) != Status::ok)
        return 1;
    engine.setMusicCallback([](const MusicEvent& e) {
        if (e.kind == MusicEvent::Kind::bar)
            std::printf("  bar %llu @ frame %llu\n", (unsigned long long)e.bar, (unsigned long long)e.frame);
        else if (e.kind == MusicEvent::Kind::segmentStarted)
            std::printf("  segment started @ frame %llu\n", (unsigned long long)e.frame);
    });
    (void)engine.playMusic(SegmentId{"Explore"});
    cydsp::AudioBuffer<float> out;
    (void)out.resize(2, 960);
    for (int frame = 0; frame < 600; ++frame) { // 12 s at 50 updates/s
        if (frame == 100)
            (void)engine.setMusicStemVolume(1, 0, 2000); // bring the lead in
        if (frame == 200) {
            (void)engine.transitionMusic({SegmentId{"Combat"}, MusicSync::nextBar, 800, 0});
            (void)engine.triggerStinger({SoundId{"sting"}, MusicSync::nextBeat, 0});
        }
        if (frame == 300)
            (void)engine.postEvent(EventId{"Play_Dialogue"}); // ducks the music
        if (frame == 400)
            (void)engine.pushSnapshot(snapshots::underwater);
        if (frame == 520)
            (void)engine.popSnapshot(snapshots::underwater);
        engine.update(0.02);
        (void)engine.renderOffline(out, 960);
        if (frame % 100 == 99) {
            const auto t = engine.telemetry();
            std::printf("t=%4.1fs master %6.1f dB RMS, ducking %5.1f dB\n", (frame + 1) * .02, t.masterRmsDb[0], t.duckingDb[0]);
        }
    }
    return 0;
}
