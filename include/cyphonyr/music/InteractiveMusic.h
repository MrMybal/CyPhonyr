// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/music/TempoMap.h"
#include <cstdint>
#include <functional>
#include <vector>
namespace cyphonyr {
inline constexpr std::size_t maxMusicStems = 8;
enum class MusicSync : std::uint8_t {
    immediate, // at the next audio block start
    nextBeat,
    nextBar,
    exitCue,   // the segment's exit cue (end of segment by default)
};
struct MusicStemDesc {
    SoundId sound; // registered RAM sound (stems of a segment share their length)
    float volumeDb = 0;
};
// A segment = vertical stems played from one sample-exact clock + a tempo map.
struct MusicSegmentDesc {
    SegmentId id;
    std::vector<MusicStemDesc> stems;
    std::vector<TempoSegment> tempo{TempoSegment{0, 120, 4}};
    double lengthBeats = 0;  // 0 = length of the first stem
    double exitCueBeat = 0;  // 0 = segment end
    bool loop = true;
    BusId bus{"Music"};
};
struct MusicTransition {
    SegmentId target;
    MusicSync sync = MusicSync::nextBar;
    float fadeOutMs = 0; // post-exit tail of the previous segment (0 = cut at the boundary)
    float fadeInMs = 0;
};
struct StingerDesc {
    SoundId sound;
    MusicSync sync = MusicSync::nextBeat;
    float volumeDb = 0;
};
struct MusicEvent {
    enum class Kind : std::uint8_t { beat, bar, segmentStarted, stinger, stopped };
    Kind kind = Kind::beat;
    SegmentId segment;
    std::uint64_t bar = 0;
    std::uint32_t beat = 0;
    std::uint64_t frame = 0; // absolute engine frame (sample-exact)
};
// Called from AudioEngine::update() on the game thread (never from the audio thread).
using MusicCallback = std::function<void(const MusicEvent&)>;
} // namespace cyphonyr
