// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Physics audio: rigid-body contacts (as a physics engine such as Cyphys would report them)
// drive cydsp::ContactExciter + cydsp::ModalResonator voices: impacts scale with the real
// impulse, a crate slides across the floor (continuous friction), and a cue is layered on
// heavy impacts through the "physics_impulse" instance RTPC.
#include "cyphonyr/CyPhonyr.h"
#include <cmath>
#include <cstdio>
using namespace cyphonyr;

int main() {
    AudioEngine engine;
    if (engine.initialize() != Status::ok)
        return 1;
    (void)engine.registerPhysicsMaterial({MaterialId{"Steel"}, 520, .9f, 1.3f, ModalSurfaceKind::plate, .2f, 4e4f});
    (void)engine.registerPhysicsMaterial({MaterialId{"Wood"}, 180, .25f, 1.6f, ModalSurfaceKind::plate, .5f, 8e3f, .6f, .5f});
    // A thud cue whose level follows the impulse (0..4 N.s -> -24..0 dB).
    EventRegistry reg;
    CueBuilder thud(CueId{"Thud"});
    const auto n = thud.procedural({ProceduralKind::noise, 0, .2f});
    thud.node(n).bindings.push_back({physicsImpulseRtpc, CueTarget::volumeDb, {CurveShape::linear, {{0, -24}, {4, 0}}}});
    thud.node(n).bindings.push_back({physicsImpulseRtpc, CueTarget::lowpassHz, {CurveShape::linear, {{0, 300}, {4, 2500}}}});
    thud.root(n);
    thud.desc().fadeInMs = 1;
    (void)reg.addCue(thud.build());
    std::shared_ptr<const EventCatalog> cat;
    (void)reg.build(cat);
    (void)engine.setCatalog(cat);
    ImpactSoundRule steel;
    steel.a = MaterialId{"Steel"};
    steel.cue = CueId{"Thud"};
    (void)engine.addImpactRule(steel);
    ImpactSoundRule wood;
    wood.a = MaterialId{"Wood"};
    (void)engine.addImpactRule(wood);

    cydsp::AudioBuffer<float> out;
    (void)out.resize(2, 480);
    for (int frame = 0; frame < 400; ++frame) { // 4 s at 100 physics/game steps per second
        const double t = frame * .01;
        if (frame % 50 == 0) { // a steel bolt bouncing, losing energy
            ContactImpactEvent hit;
            hit.contactId = std::uint64_t(frame);
            hit.worldPos = {2, -1, 0};
            hit.impulse = float(2.0 * std::exp(-t));
            hit.relativeNormalSpeed = 4;
            hit.materialA = MaterialId{"Steel"};
            hit.materialB = MaterialId{"Wood"};
            (void)engine.onContact(hit);
        }
        if (frame >= 100 && frame < 300) { // a wooden crate pushed across the floor
            ContactImpactEvent slide;
            slide.phase = ContactImpactEvent::Phase::persist;
            slide.contactId = 777;
            slide.worldPos = {-1 + (t - 1), 3, 0};
            slide.tangentialSlideSpeed = float(.6 + .4 * std::sin(t * 3));
            slide.normalForce = 120;
            slide.materialA = MaterialId{"Wood"};
            (void)engine.onContact(slide);
        }
        if (frame == 300) {
            ContactImpactEvent end;
            end.phase = ContactImpactEvent::Phase::end;
            end.contactId = 777;
            end.materialA = MaterialId{"Wood"};
            (void)engine.onContact(end);
        }
        engine.update(.01);
        (void)engine.renderOffline(out, 480);
        if (frame % 50 == 49) {
            const auto s = engine.physicsAudioStats();
            std::printf("t=%.1fs impacts %llu cues %llu slides %u exciters %u | master %6.1f dB RMS\n", t + .01,
                        (unsigned long long)s.impactsPlayed, (unsigned long long)s.cuesPlayed, s.activeSlides,
                        s.activeExciters, engine.telemetry().masterRmsDb[0]);
        }
    }
    return 0;
}
