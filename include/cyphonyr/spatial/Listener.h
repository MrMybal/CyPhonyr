// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Types.h"
namespace cyphonyr {
inline constexpr std::uint32_t maxListeners = 4;
// Listener state in Large World Coordinates. position is absolute (double); velocity is a
// float m/s vector; orientation maps listener-local axes (+X forward, +Y left, +Z up) to world.
struct ListenerState {
    WorldPos position;
    Quatf orientation;
    Vec3f velocity;
    bool active = true;
};
// Emitter transform (game thread). Velocity feeds Doppler; orientation feeds directivity.
struct EmitterState {
    WorldPos position;
    Vec3f velocity;
    Quatf orientation;
};
// Listener-relative geometry computed once per update in double then narrowed to float.
struct RelativeGeometry {
    Vec3f local;           // emitter position in the listener frame (metres, float)
    Vec3f localVelocity;   // emitter velocity minus listener velocity, listener frame
    float distance = 0;
    float sourceRadial = 0, listenerRadial = 0; // velocities along the listener->source axis
    std::uint32_t listener = 0;
};
// LWC: delta in double, rotate into the listener frame, narrow to float.
[[nodiscard]] inline RelativeGeometry relativeTo(const ListenerState& l, const EmitterState& e,
                                                 std::uint32_t listenerIndex = 0) noexcept {
    RelativeGeometry g;
    const Vec3f world = toRelative(e.position, l.position);
    g.local = rotate(conjugate(l.orientation), world);
    g.localVelocity = rotate(conjugate(l.orientation), e.velocity - l.velocity);
    g.distance = length(g.local);
    if (g.distance > 1e-6f) {
        const Vec3f dir = g.local * (1.f / g.distance);
        g.sourceRadial = dot(rotate(conjugate(l.orientation), e.velocity), dir);
        g.listenerRadial = dot(rotate(conjugate(l.orientation), l.velocity), dir);
    }
    g.listener = listenerIndex;
    return g;
}
} // namespace cyphonyr
