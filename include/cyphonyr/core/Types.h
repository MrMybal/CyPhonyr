// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/linear/Quat.h>
#include <cyskalyr/linear/Vec3.h>
#include <type_traits>
namespace cyphonyr {
// Coordinates: Cyngine's frame and units (CySkalyr), the same as every Cyngine library and as
// Unreal Engine: +X forward, +Y right, +Z up, left-handed, 1 unit = 1 cm. Positions in the
// world are cyskalyr::DVec3 (f64, Large World Coordinates); velocities and directions are
// cyskalyr::Vec3 (f32); orientations are cyskalyr::Quat (x, y, z, w), mapping local axes to
// world axes. A positive yaw (rotation about +Z) turns to the right.

// Generational handle: index into a fixed pool + generation counter (ABA-safe reuse).
template <class Tag> struct Handle {
    static constexpr std::uint32_t invalidIndex = 0xffffffffu;
    std::uint32_t index = invalidIndex;
    std::uint32_t generation = 0;
    [[nodiscard]] constexpr bool valid() const noexcept {
        return index != invalidIndex;
    }
    [[nodiscard]] constexpr std::uint64_t packed() const noexcept {
        return (std::uint64_t(generation) << 32) | index;
    }
    [[nodiscard]] static constexpr Handle fromPacked(std::uint64_t v) noexcept {
        return {static_cast<std::uint32_t>(v & 0xffffffffu), static_cast<std::uint32_t>(v >> 32)};
    }
    friend constexpr bool operator==(Handle, Handle) noexcept = default;
};
struct EmitterTag;
struct PlayingTag;
struct ListenerTag;
using EmitterHandle = Handle<EmitterTag>;
using PlayingId = Handle<PlayingTag>;
static_assert(std::is_trivially_copyable_v<EmitterHandle> && sizeof(EmitterHandle) == 8);

// Exact (cyskalyr::pow / log10): the same bits on every platform, gains drive virtualisation.
[[nodiscard]] inline float dbToGain(float db) noexcept {
    return db <= -144.f ? 0.f : cyskalyr::pow(10.f, db * .05f);
}
[[nodiscard]] inline float gainToDb(float gain) noexcept {
    return gain <= 1e-8f ? -160.f : 20.f * cyskalyr::log10(gain);
}

inline constexpr std::size_t maxOutputChannels = 16;
// Output rendering mode. Binaural renders HRTF/NeuralHRTF (+ optional HOA far field) to 2
// channels; stereo/surround use VBAP over the given loudspeaker layout.
enum class OutputMode : std::uint8_t { binaural, stereo, quad, surround51, surround71 };
[[nodiscard]] constexpr std::size_t outputChannelCount(OutputMode m) noexcept {
    switch (m) {
    case OutputMode::binaural:
    case OutputMode::stereo:
        return 2;
    case OutputMode::quad:
        return 4;
    case OutputMode::surround51:
        return 6;
    case OutputMode::surround71:
        return 8;
    }
    return 2;
}
} // namespace cyphonyr
