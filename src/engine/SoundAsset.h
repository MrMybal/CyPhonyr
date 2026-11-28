// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/voices/VoicePool.h"
#include "engine/Commands.h"
#include <cydsp/synthesis/SampleData.h>
namespace cyphonyr::detail {
// Immutable once published to the audio thread (registerSound command).
struct SoundAsset {
    SoundDesc desc;
    cydsp::SampleData<float> data;
    std::size_t channels = 0;
    std::uint64_t frames = 0;
    double rateRatio = 1; // asset rate / engine rate
    std::uint32_t slot = noSlot;
    bool looping = false;
    double loopStart = 0, loopEnd = 0;
    bool streamed = false;
};
} // namespace cyphonyr::detail
