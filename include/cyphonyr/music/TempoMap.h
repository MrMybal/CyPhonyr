// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Status.h"
#include <cstdint>
#include <span>
#include <vector>
namespace cyphonyr {
struct TempoSegment {
    double startBeat = 0; // first beat ruled by this tempo (segments sorted, first at 0)
    double bpm = 120;
    std::uint32_t beatsPerBar = 4;
};
struct BarBeat {
    std::uint64_t bar = 0;  // 0-based
    std::uint32_t beat = 0; // 0-based within the bar
};
// Sample-exact tempo map. Every frame position is computed directly from the beat position
// (never accumulated block after block), so stems and transitions cannot drift.
class TempoMap {
  public:
    [[nodiscard]] Status prepare(double sampleRate, std::span<const TempoSegment>);
    [[nodiscard]] Status prepare(double sampleRate, double bpm, std::uint32_t beatsPerBar = 4) {
        const TempoSegment s{0, bpm, beatsPerBar};
        return prepare(sampleRate, std::span<const TempoSegment>(&s, 1));
    }
    [[nodiscard]] double framesPerBeat(double beat = 0) const noexcept;
    [[nodiscard]] double beatAtFrame(std::uint64_t frame) const noexcept;
    // Frame where `beat` starts: round(segmentStart + (beat - startBeat) * 60 * rate / bpm).
    [[nodiscard]] std::uint64_t frameAtBeat(double beat) const noexcept;
    // First grid boundary at or after `frame` (gridBeats = 1 -> beat, 0.5 -> eighth...).
    [[nodiscard]] std::uint64_t nextBeatFrame(std::uint64_t frame, double gridBeats = 1) const noexcept;
    [[nodiscard]] std::uint64_t nextBarFrame(std::uint64_t frame) const noexcept;
    [[nodiscard]] BarBeat barBeatAt(std::uint64_t frame) const noexcept;
    [[nodiscard]] double barStartBeat(std::uint64_t bar) const noexcept;
    [[nodiscard]] double sampleRate() const noexcept {
        return rate_;
    }
    [[nodiscard]] bool prepared() const noexcept {
        return !segments_.empty();
    }

  private:
    struct Segment {
        TempoSegment tempo;
        double startFrame = 0; // exact (unrounded)
        double startBar = 0;   // bar index at startBeat (may be fractional if misaligned)
    };
    std::size_t segmentAtBeat(double beat) const noexcept;
    std::size_t segmentAtFrame(double frame) const noexcept;
    std::vector<Segment> segments_;
    double rate_ = 48000;
};
} // namespace cyphonyr
