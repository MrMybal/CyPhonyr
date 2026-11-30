// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include <cstdint>
#include <span>
namespace cyphonyr {
// What happens when a concurrency group is full and a new instance is requested.
enum class StealPolicy : std::uint8_t {
    rejectNew,     // keep the playing instances, refuse the new one
    stealOldest,   // stop the instance started first
    stealQuietest, // stop the instance with the lowest audibility
    stealFarthest, // stop the instance farthest from the listener
};
struct ConcurrencyGroupDesc {
    ConcurrencyGroupId id;
    std::uint32_t maxInstances = 8;
    StealPolicy policy = StealPolicy::stealOldest;
    float cooldownMs = 0;    // minimum time between two accepted starts (0 = none)
    float stealFadeMs = 10;  // fade applied to a stolen instance (anti-click)
};
struct ConcurrencyCandidate {
    std::uint32_t voice = 0;
    std::uint64_t startOrder = 0; // monotonic start counter (older = smaller)
    float audibility = 0;
    float distance = 0; // cm
};
enum class ConcurrencyDecision : std::uint8_t { accept, reject, acceptAndSteal };
// Pure, allocation-free policy evaluation. `victim` receives the voice to stop when the
// decision is acceptAndSteal. A new instance quieter than every candidate is rejected under
// stealQuietest (stealing would make the mix quieter, never louder).
[[nodiscard]] ConcurrencyDecision resolveConcurrency(const ConcurrencyGroupDesc&,
                                                     std::span<const ConcurrencyCandidate> active,
                                                     float newAudibility, float newDistance,
                                                     double nowSeconds, double lastStartSeconds,
                                                     std::uint32_t& victim) noexcept;
} // namespace cyphonyr
