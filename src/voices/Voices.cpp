// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/voices/Concurrency.h"
#include "cyphonyr/voices/Virtualizer.h"
#include <algorithm>
#include <array>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <new>
namespace cyphonyr {
namespace {
// 2^((p - 128) / 16) for the 256 priorities, evaluated at compile time: CySkalyr's exact exp2 gives
// the same bits there as at run time, and the scoring of every voice at every update reads a table.
constexpr std::array<float, 256> priorityWeights = [] {
    std::array<float, 256> table{};
    for (int p = 0; p < 256; ++p)
        table[std::size_t(p)] = cyskalyr::exp2((float(p) - 128.f) / 16.f);
    return table;
}();
} // namespace
float priorityWeight(std::uint8_t priority) noexcept {
    return priorityWeights[priority];
}
float audibility(const AudibilityInputs& in) noexcept {
    return cyskalyr::max(0.f, in.voiceGain * in.busGain * in.distanceGain * in.occlusionGain);
}
float audibilityScore(const AudibilityInputs& in) noexcept {
    return audibility(in) * priorityWeight(in.priority);
}

Status VoiceSelector::prepare(std::size_t maximumCandidates) {
    try {
        order_.resize(maximumCandidates);
        keys_.resize(maximumCandidates);
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    return Status::ok;
}

Status VoiceSelector::select(std::span<const float> scores, std::span<const std::uint8_t> audible,
                             std::span<const std::uint8_t> physical, std::size_t budget,
                             float hysteresis, std::span<std::uint8_t> selected) noexcept {
    const auto n = scores.size();
    if (audible.size() != n || physical.size() != n || selected.size() != n || n > order_.size())
        return Status::invalid_argument;
    std::size_t candidates = 0;
    for (std::size_t i = 0; i < n; ++i) {
        selected[i] = 0;
        if (!audible[i])
            continue;
        keys_[i] = scores[i] * (physical[i] ? hysteresis : 1.f);
        order_[candidates++] = static_cast<std::uint32_t>(i);
    }
    const auto better = [this](std::uint32_t a, std::uint32_t b) noexcept {
        return keys_[a] != keys_[b] ? keys_[a] > keys_[b] : a < b;
    };
    const auto take = std::min(budget, candidates);
    if (take < candidates)
        std::nth_element(order_.begin(), order_.begin() + std::ptrdiff_t(take),
                         order_.begin() + std::ptrdiff_t(candidates), better);
    for (std::size_t k = 0; k < take; ++k)
        selected[order_[k]] = 1;
    return Status::ok;
}

ConcurrencyDecision resolveConcurrency(const ConcurrencyGroupDesc& group,
                                       std::span<const ConcurrencyCandidate> active,
                                       float newAudibility, float newDistance, double now,
                                       double lastStart, std::uint32_t& victim) noexcept {
    if (group.cooldownMs > 0 && lastStart > -1e300 && (now - lastStart) * 1000.0 < group.cooldownMs)
        return ConcurrencyDecision::reject;
    if (active.size() < group.maxInstances)
        return ConcurrencyDecision::accept;
    if (active.empty() || group.policy == StealPolicy::rejectNew)
        return ConcurrencyDecision::reject;
    std::size_t pick = 0;
    for (std::size_t i = 1; i < active.size(); ++i) {
        const auto& a = active[i];
        const auto& b = active[pick];
        bool better = false;
        switch (group.policy) {
        case StealPolicy::stealOldest:
            better = a.startOrder < b.startOrder;
            break;
        case StealPolicy::stealQuietest:
            better = a.audibility < b.audibility ||
                     (a.audibility == b.audibility && a.startOrder < b.startOrder);
            break;
        case StealPolicy::stealFarthest:
            better = a.distance > b.distance ||
                     (a.distance == b.distance && a.startOrder < b.startOrder);
            break;
        case StealPolicy::rejectNew:
            break;
        }
        if (better)
            pick = i;
    }
    if (group.policy == StealPolicy::stealQuietest && newAudibility < active[pick].audibility)
        return ConcurrencyDecision::reject;
    if (group.policy == StealPolicy::stealFarthest && newDistance > active[pick].distance)
        return ConcurrencyDecision::reject;
    victim = active[pick].voice;
    return ConcurrencyDecision::acceptAndSteal;
}
} // namespace cyphonyr
