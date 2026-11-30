// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Types.h"
#include <cyskalyr/linear/Forward.h>
namespace cyphonyr {
inline constexpr std::uint32_t maxListeners = 4;
// Listener in Large World Coordinates (Cyngine frame, cm). Members go from the most aligned
// (Quat, 16 bytes) to the least: no padding. Designated initialisers read best:
//   engine.setListener(0, {.orientation = q, .position = p});
struct ListenerState {
    cyskalyr::Quat orientation{};  // listener-local axes (+X forward, +Y right, +Z up) -> world
    cyskalyr::DVec3 position{};    // cm, absolute
    cyskalyr::Vec3 velocity{};     // cm/s
    bool active = true;
};
// Emitter transform (game thread). Velocity feeds Doppler; orientation feeds directivity.
struct EmitterState {
    cyskalyr::Quat orientation{};
    cyskalyr::DVec3 position{}; // cm, absolute
    cyskalyr::Vec3 velocity{};  // cm/s
};
} // namespace cyphonyr
