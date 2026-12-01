// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Frame and unit boundary: CyPhonyr speaks Cyngine's frame (CySkalyr: +X forward, +Y right,
// +Z up, cm) everywhere, and converts once for CyDSP, which works in metres with +Y on the left.
#include "TestHarness.h"
#include "core/DspFrame.h"
#include "cyphonyr/CyPhonyr.h"
#include "engine/Propagation.h"
#include <cyskalyr/core/Constants.h>
using namespace cyphonyr;
using namespace cyphonyr::detail;

CY_TEST(emitterOnTheLeftIsAtNegativeY) {
    const ListenerState listener{.position = {1000, 0, 0}};
    const auto g = relativeGeometry(listener, EmitterState{.position = {1000, -200, 0}});
    CY_CHECK(g.local == (Vec3{0, -200, 0}));
    CY_CHECK(g.distance == 200.f);
    // CyDSP receives the same direction in its own frame: left = +Y.
    const cydsp::Vec3 d = directionToDsp(directionOf(g.local));
    CY_CHECK(d.x == 0 && d.y == 1 && d.z == 0);
    CY_CHECK(directionFromDsp(d) == (Vec3{0, -1, 0}));
    CY_CHECK(metresForDsp(34300) == 343);
    CY_CHECK(squareMetresForDsp(1.2e6) == 120 && cubicMetresForDsp(1e8) == 100);
}

CY_TEST(listenerYawTurnsToTheRight) {
    // Facing +Y (a positive yaw of 90 degrees), an emitter straight ahead of the listener is at
    // world +Y, and an emitter at world +X is on the listener's left.
    const ListenerState l{.orientation = Quat::fromAxisAngle(Vec3::up(), cyskalyr::kHalfPi)};
    const auto ahead = relativeGeometry(l, EmitterState{.position = {0, 500, 0}});
    CY_CHECK_NEAR(ahead.local.x, 500.f, 1e-3f);
    CY_CHECK_NEAR(ahead.local.y, 0.f, 1e-3f);
    const auto side = relativeGeometry(l, EmitterState{.position = {500, 0, 0}});
    CY_CHECK_NEAR(side.local.y, -500.f, 1e-3f);
}

CY_TEST(loudspeakersAreExactAtCardinalAngles) {
    const auto s71 = speakerLayout(OutputMode::surround71);
    CY_CHECK(s71.size() == 8);
    CY_CHECK(s71[2] == Vec3::forward());       // centre
    CY_CHECK(s71[4] == (Vec3{0, -1, 0}));      // side left (+90 degrees): exactly lateral, -Y
    CY_CHECK(s71[5] == Vec3::right());         // side right
    CY_CHECK(s71[0].y < 0 && s71[1].y > 0);    // front left at -Y, front right at +Y
    CY_CHECK(cyskalyr::length(s71[3]) == 0.f); // LFE
}

CY_TEST(distanceGainAndDopplerInCentimetres) {
    const Attenuation inverse{DistanceCurve::inverse, 100, 20000, 1};
    CY_CHECK(distanceGain(inverse, 50) == 1.f);                      // inside the reference radius
    CY_CHECK(distanceGain(inverse, 200) == .5f);                     // twice the reference distance
    CY_CHECK(distanceGain(inverse, 1e9f) == float(100.0 / 20000.0)); // clamped at the maximum
    const Attenuation linear{DistanceCurve::linear, 100, 300, 1};
    CY_CHECK(distanceGain(linear, 200) == .5f);
    CY_CHECK(distanceGain(Attenuation{}, 400) == .25f); // defaults: 1 m reference
    DopplerModel doppler;
    CY_CHECK(doppler.prepare(34300, 1, 12));
    CY_CHECK(doppler.ratio(0, 0) == 1.f);
    CY_CHECK(doppler.ratio(-3430, 0) == float(34300.0 / (34300.0 - 3430.0)));           // source approaching
    CY_CHECK(doppler.ratio(1e7, 0) == float(34300.0 / (34300.0 + .95 * 34300.0))); // clamped at .95 c
    CY_CHECK(!doppler.prepare(99, 1, 12));                                             // below 1 m/s
}

CY_TEST(listenerRoundTripsThroughTheEngine) {
    AudioEngine engine;
    EngineConfig c;
    c.outputMode = OutputMode::stereo;
    CY_CHECK_OK(engine.initialize(c));
    const ListenerState in{Quat::fromAxisAngle(Vec3::up(), .5f), {1250, -325, 100}, {100, 200, 0}, true};
    CY_CHECK_OK(engine.setListener(0, in));
    const ListenerState out = engine.listener(0);
    CY_CHECK(out.position == in.position && out.velocity == in.velocity);
    CY_CHECK_NEAR(out.orientation.w, in.orientation.w, 1e-7f);
    CY_CHECK_NEAR(out.orientation.z, in.orientation.z, 1e-7f);
}

CY_TEST_MAIN("FrameBoundaryRegression")
