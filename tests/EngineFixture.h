// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Offline session helper: renders an engine into a long in-memory recording while calling
// update() at a fixed game-frame rate. No sound card, fully deterministic.
#pragma once
#include "TestHarness.h"
#include "cyphonyr/CyPhonyr.h"
#include <functional>
#include <vector>
namespace cyphonyr::test {
// Scenes are written in Cyngine's frame and units: +X forward, +Y right, +Z up, cm.
using cyskalyr::DVec3;
using cyskalyr::Quat;
using cyskalyr::Vec3;
// Rotation about +Z; a positive angle turns to the right.
inline Quat yaw(float radians) noexcept {
    return Quat::fromAxisAngle(Vec3::up(), radians);
}
struct Session {
    AudioEngine& engine;
    cydsp::AudioBuffer<float> recording;
    cydsp::AudioBuffer<float> block;
    std::size_t cursor = 0, updateFrames;
    double rate;
    Session(AudioEngine& e, double seconds, std::size_t updateEvery = 960)
        : engine(e), updateFrames(updateEvery), rate(e.config().sampleRate) {
        (void)recording.resize(e.outputChannels(), std::size_t(seconds * rate) + 1);
        (void)block.resize(e.outputChannels(), updateEvery);
    }
    [[nodiscard]] std::size_t frames() const {
        return recording.block().frames();
    }
    [[nodiscard]] std::size_t at(double seconds) const {
        return std::size_t(seconds * rate);
    }
    // Renders until `seconds` (absolute recording time), one update() per game frame.
    void runUntil(double seconds, const std::function<void(std::size_t)>& perFrame = {}) {
        const std::size_t end = std::min(frames(), at(seconds));
        while (cursor < end) {
            const std::size_t n = std::min(updateFrames, end - cursor);
            if (perFrame)
                perFrame(cursor);
            engine.update(double(n) / rate);
            auto b = block.block(n);
            (void)engine.renderAudioBlock(b);
            for (std::size_t ch = 0; ch < engine.outputChannels(); ++ch) {
                auto src = b.channel(ch);
                auto dst = recording.block().channel(ch);
                std::copy(src.begin(), src.end(), dst.begin() + std::ptrdiff_t(cursor));
            }
            cursor += n;
        }
    }
    [[nodiscard]] std::span<const float> channel(std::size_t ch, double from, double to) const {
        const auto a = at(from), b = std::min(frames(), at(to));
        return recording.block().channel(ch).subspan(a, b - a);
    }
};
// Planar PCM helper.
struct Pcm {
    cydsp::AudioBuffer<float> buffer;
    Pcm(std::size_t channels, std::size_t frames, const std::function<float(std::size_t, std::size_t)>& f) {
        (void)buffer.resize(channels, frames);
        for (std::size_t ch = 0; ch < channels; ++ch)
            for (std::size_t i = 0; i < frames; ++i)
                buffer.block().channel(ch)[i] = f(ch, i);
    }
    [[nodiscard]] cydsp::AudioBlock<const float> view() const {
        return buffer.block();
    }
};
} // namespace cyphonyr::test
