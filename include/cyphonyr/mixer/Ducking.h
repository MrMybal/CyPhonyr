// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include <cstddef>
namespace cyphonyr {
inline constexpr std::size_t maxDuckingRules = 8;
// Sidechain ducking: when the `sidechain` bus is active (its peak envelope, measured with a
// cydsp::BallisticsFilter, rises above thresholdDb) the `target` bus is attenuated by up to
// depthDb. The attenuation itself is smoothed in dB with attackMs / releaseMs. The sidechain is wired as a second input bus of the target node in the
// cydsp::MultiBusGraph, so the detector always sees the same block as the target.
struct DuckingRule {
    BusId sidechain{"Dialogue"};
    BusId target{"Music"};
    float depthDb = 9;       // attenuation applied at full activation (positive dB)
    float thresholdDb = -45; // sidechain envelope where ducking starts
    float rangeDb = 6;       // envelope range above threshold to reach full depth
    float attackMs = 15;
    float releaseMs = 350;
};
// Static ducking law: 0 dB below threshold, -depthDb above threshold+range, linear in dB
// between (no discontinuity).
[[nodiscard]] float duckingGainDb(const DuckingRule&, float envelopeDb) noexcept;
} // namespace cyphonyr
