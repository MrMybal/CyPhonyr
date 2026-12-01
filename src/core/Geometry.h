// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Listener-relative geometry, in Cyngine's frame and units (CySkalyr): +X forward, +Y right,
// +Z up, left-handed, 1 unit = 1 cm. World positions in f64, everything relative to a listener
// in f32 (one rounding, cyskalyr::toCameraRelative). Every computation uses CySkalyr's exact
// functions: the results are the same bits on every platform.
#pragma once
#include "cyphonyr/spatial/Listener.h"
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <cyskalyr/linear/Quat.h>
#include <cyskalyr/linear/Vec3.h>
#include <cyskalyr/lwc/WorldCoords.h>
#include <cstdint>
namespace cyphonyr::detail {
using cyskalyr::DVec3;
using cyskalyr::Quat;
using cyskalyr::Vec3;

// Emitter seen from a listener, computed once per update in f64 then narrowed to f32.
struct Geometry {
    Vec3 local;         // emitter position in the listener frame, cm
    Vec3 localVelocity; // emitter velocity minus listener velocity, listener frame, cm/s
    float distance = 0; // cm
    float sourceRadial = 0, listenerRadial = 0; // velocities along the listener->source axis, cm/s
    std::uint32_t listener = 0;
};

// Scalar on purpose: cyskalyr::worldToCameraRelative over every voice at once (same bits) was
// measured at no gain in update() (2000 emitters: p50 380.8 against 380.7 us); the subtraction is
// about 1 ns of the ~190 ns each voice costs.
[[nodiscard]] inline Geometry relativeGeometry(const ListenerState& l, const EmitterState& e,
                                               std::uint32_t listenerIndex = 0) noexcept {
    Geometry g;
    const Quat toLocal = cyskalyr::conjugate(l.orientation);
    g.local = cyskalyr::rotate(toLocal, cyskalyr::toCameraRelative(e.position, l.position));
    g.localVelocity = cyskalyr::rotate(toLocal, e.velocity - l.velocity);
    g.distance = cyskalyr::length(g.local);
    if (g.distance > 1e-4f) { // 1 micrometre
        const Vec3 dir = g.local * (1.f / g.distance);
        g.sourceRadial = cyskalyr::dot(cyskalyr::rotate(toLocal, e.velocity), dir);
        g.listenerRadial = cyskalyr::dot(cyskalyr::rotate(toLocal, l.velocity), dir);
    }
    g.listener = listenerIndex;
    return g;
}

// Unit direction of a listener-relative vector (cm); straight ahead when shorter than 1 micrometre.
[[nodiscard]] inline Vec3 directionOf(const Vec3& v) noexcept {
    return cyskalyr::normalizeOr(v, Vec3::forward(), 1e-4f);
}
} // namespace cyphonyr::detail
