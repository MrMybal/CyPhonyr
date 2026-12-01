// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/music/TempoMap.h"
#include <cyskalyr/core/Scalar.h>
#include <new>
namespace cyphonyr {
namespace {
constexpr double eps = 1e-9;
}
Status TempoMap::prepare(double sampleRate, std::span<const TempoSegment> tempo) {
    if (!(sampleRate > 0) || tempo.empty() || tempo.front().startBeat != 0)
        return Status::invalid_argument;
    std::vector<Segment> next;
    try {
        next.reserve(tempo.size());
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    for (std::size_t i = 0; i < tempo.size(); ++i) {
        const auto& t = tempo[i];
        if (!(t.bpm > 0 && t.bpm < 2000) || t.beatsPerBar == 0)
            return Status::invalid_argument;
        Segment s;
        s.tempo = t;
        if (i) {
            const auto& p = next.back();
            if (!(t.startBeat > p.tempo.startBeat))
                return Status::invalid_argument;
            const double beats = t.startBeat - p.tempo.startBeat;
            s.startFrame = p.startFrame + beats * 60.0 * sampleRate / p.tempo.bpm;
            s.startBar = p.startBar + beats / p.tempo.beatsPerBar;
        }
        next.push_back(s);
    }
    segments_.swap(next);
    rate_ = sampleRate;
    return Status::ok;
}
std::size_t TempoMap::segmentAtBeat(double beat) const noexcept {
    std::size_t i = 0;
    while (i + 1 < segments_.size() && beat >= segments_[i + 1].tempo.startBeat - eps)
        ++i;
    return i;
}
std::size_t TempoMap::segmentAtFrame(double frame) const noexcept {
    std::size_t i = 0;
    while (i + 1 < segments_.size() && frame >= segments_[i + 1].startFrame - eps)
        ++i;
    return i;
}
double TempoMap::framesPerBeat(double beat) const noexcept {
    if (segments_.empty())
        return 0;
    return 60.0 * rate_ / segments_[segmentAtBeat(beat)].tempo.bpm;
}
double TempoMap::beatAtFrame(std::uint64_t frame) const noexcept {
    if (segments_.empty())
        return 0;
    const auto& s = segments_[segmentAtFrame(double(frame))];
    return s.tempo.startBeat + (double(frame) - s.startFrame) * s.tempo.bpm / (60.0 * rate_);
}
std::uint64_t TempoMap::frameAtBeat(double beat) const noexcept {
    if (segments_.empty() || beat <= 0)
        return 0;
    const auto& s = segments_[segmentAtBeat(beat)];
    return std::uint64_t(cyskalyr::roundToI64(s.startFrame + (beat - s.tempo.startBeat) * 60.0 * rate_ / s.tempo.bpm));
}
std::uint64_t TempoMap::nextBeatFrame(std::uint64_t frame, double grid) const noexcept {
    if (segments_.empty() || !(grid > 0))
        return frame;
    const double b = beatAtFrame(frame);
    double n = cyskalyr::ceil(b / grid - eps);
    std::uint64_t f = frameAtBeat(n * grid);
    while (f < frame) {
        n += 1;
        f = frameAtBeat(n * grid);
    }
    return f;
}
double TempoMap::barStartBeat(std::uint64_t bar) const noexcept {
    if (segments_.empty())
        return 0;
    std::size_t i = 0;
    while (i + 1 < segments_.size() && double(bar) >= segments_[i + 1].startBar - eps)
        ++i;
    const auto& s = segments_[i];
    return s.tempo.startBeat + (double(bar) - s.startBar) * s.tempo.beatsPerBar;
}
BarBeat TempoMap::barBeatAt(std::uint64_t frame) const noexcept {
    if (segments_.empty())
        return {};
    const double b = beatAtFrame(frame) + 1e-7;
    const auto& s = segments_[segmentAtBeat(b)];
    const double barF = s.startBar + (b - s.tempo.startBeat) / s.tempo.beatsPerBar;
    BarBeat r;
    r.bar = std::uint64_t(cyskalyr::floorToI64(barF + eps));
    r.beat = std::uint32_t(cyskalyr::floorToI64(b - barStartBeat(r.bar) + eps));
    return r;
}
std::uint64_t TempoMap::nextBarFrame(std::uint64_t frame) const noexcept {
    if (segments_.empty())
        return frame;
    const auto bb = barBeatAt(frame);
    const auto start = frameAtBeat(barStartBeat(bb.bar));
    if (start >= frame)
        return start;
    return frameAtBeat(barStartBeat(bb.bar + 1));
}
} // namespace cyphonyr
