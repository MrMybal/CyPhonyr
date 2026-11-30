// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include <cyphonyr/CyPhonyr.h>
#include <cstdio>
int main() {
    cyphonyr::AudioEngine engine;
    if (engine.initialize() != cyphonyr::Status::ok)
        return 1;
    cyphonyr::SoundBankData bank;
    bank.id = cyphonyr::BankId{"Consumer"};
    cyphonyr::CueBuilder cue(cyphonyr::CueId{"Tone"});
    cue.root(cue.procedural({cyphonyr::ProceduralKind::sine, 440, .25f}));
    cue.desc().spatial = false;
    bank.cues.push_back(cue.build());
    cyphonyr::EventDesc ev;
    ev.id = cyphonyr::EventId{"Play_Tone"};
    cyphonyr::EventAction a;
    a.cue = cyphonyr::CueId{"Tone"};
    ev.actions.push_back(a);
    bank.events.push_back(ev);
    if (engine.loadBank(bank) != cyphonyr::Status::ok || !engine.postEvent(cyphonyr::EventId{"Play_Tone"}).isPlaying())
        return 2;
    // CySkalyr types are CyPhonyr's own (Cyngine frame, cm): no conversion at the boundary.
    const auto emitter = engine.createEmitter({.position = cyskalyr::DVec3{300, -100, 0}});
    if (!emitter.valid() || engine.setEmitterPosition(emitter, {400, -100, 0}) != cyphonyr::Status::ok)
        return 6;
    cydsp::AudioBuffer<float> out;
    if (out.resize(2, 48000) != cydsp::Status::ok)
        return 3;
    engine.update(0.0);
    if (engine.renderOffline(out, 48000) != cyphonyr::Status::ok)
        return 4;
    float peak = 0;
    for (float v : out.block().channel(0))
        peak = v > peak ? v : peak;
    std::printf("CyPhonyr %s consumer OK, peak %.3f\n", cyphonyr::versionString, peak);
    return peak > .1f ? 0 : 5;
}
