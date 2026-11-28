// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
namespace cyphonyr {
inline constexpr std::size_t maxTelemetryDuckers = 8;
// Snapshot published by the audio thread through a lock-free queue (latest wins) and read
// by the game thread after update(). Master levels come from cydsp::TruePeakMeter (4x
// oversampled intersample peak) and cydsp::LevelMeter (RMS window).
struct Telemetry {
    std::uint32_t physicalVoices = 0, virtualVoices = 0, totalVoices = 0;
    std::uint32_t streamingVoices = 0, procedurals = 0;
    std::array<float, 2> masterTruePeakDbtp{-160.f, -160.f};
    std::array<float, 2> masterRmsDb{-160.f, -160.f};
    float limiterReductionDb = 0;
    std::array<float, maxTelemetryDuckers> duckingDb{};
    std::uint64_t framesRendered = 0, blocksRendered = 0;
    std::uint64_t lastBlockNanoseconds = 0, maxBlockNanoseconds = 0;
    std::uint64_t commandsDropped = 0;   // game -> audio queue overflow
    std::uint64_t notificationsDropped = 0;
    std::uint32_t streamUnderruns = 0;
    std::uint32_t promotions = 0, demotions = 0; // cumulative
    std::uint32_t hrtfVoices = 0, neuralVoices = 0, hoaVoices = 0, vbapVoices = 0;
    std::uint32_t contactVoices = 0;
};
} // namespace cyphonyr
