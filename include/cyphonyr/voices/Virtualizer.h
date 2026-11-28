// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Status.h"
#include <cstdint>
#include <span>
#include <vector>
namespace cyphonyr {
struct VirtualizerConfig {
    // Voices whose audibility falls below this level never occupy a physical voice; their
    // playback clock keeps running (virtual voice).
    float inaudibleThresholdDb = -70.f;
    // Score bonus kept by voices already physical, to avoid promotion/demotion flapping.
    float hysteresis = 1.25f;
    // Anti-click micro-fades applied when a voice changes state (5-15 ms recommended).
    float promoteFadeMs = 10.f;
    float demoteFadeMs = 10.f;
};
struct AudibilityInputs {
    float voiceGain = 1;     // instance gain (linear), RTPC/curves included
    float busGain = 1;       // static bus volume estimate (linear)
    float distanceGain = 1;  // attenuation computed from the LWC relative distance
    float occlusionGain = 1; // acoustic occlusion/obstruction estimate
    std::uint8_t priority = 128;
};
// Deterministic priority weighting: +16 priority steps double the score.
[[nodiscard]] float priorityWeight(std::uint8_t priority) noexcept;
[[nodiscard]] float audibility(const AudibilityInputs&) noexcept;
[[nodiscard]] float audibilityScore(const AudibilityInputs&) noexcept;

// Fixed-capacity top-K selector. prepare() allocates; select() never does.
class VoiceSelector {
  public:
    [[nodiscard]] Status prepare(std::size_t maximumCandidates);
    // scores/audible/physical: one entry per candidate. selected[i] receives 1 for the
    // (at most) `budget` best candidates among the audible ones (score ties broken by index
    // for determinism). Voices already physical get the hysteresis bonus.
    [[nodiscard]] Status select(std::span<const float> scores, std::span<const std::uint8_t> audible,
                                std::span<const std::uint8_t> physical, std::size_t budget,
                                float hysteresis, std::span<std::uint8_t> selected) noexcept;

  private:
    std::vector<std::uint32_t> order_;
    std::vector<float> keys_;
};
} // namespace cyphonyr
