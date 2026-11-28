// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
namespace cyphonyr {
// Coordinate convention (shared with CyDSP): right-handed metres, +X forward, +Y left, +Z up.
// Orientation quaternions map listener/emitter-local vectors into world space.

// Single-precision vector: only ever used for quantities RELATIVE to a listener (or for
// velocities), so magnitude stays small and float precision is sufficient.
struct Vec3f {
    float x = 0, y = 0, z = 0;
};
[[nodiscard]] constexpr Vec3f operator+(Vec3f a, Vec3f b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
[[nodiscard]] constexpr Vec3f operator-(Vec3f a, Vec3f b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
[[nodiscard]] constexpr Vec3f operator*(Vec3f a, float s) noexcept {
    return {a.x * s, a.y * s, a.z * s};
}
[[nodiscard]] constexpr float dot(Vec3f a, Vec3f b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
[[nodiscard]] inline float length(Vec3f a) noexcept {
    return std::sqrt(dot(a, a));
}

// Large-World-Coordinates position: double precision, absolute world space.
struct WorldPos {
    double x = 0, y = 0, z = 0;
};
[[nodiscard]] constexpr WorldPos operator+(WorldPos a, WorldPos b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
[[nodiscard]] constexpr WorldPos operator-(WorldPos a, WorldPos b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
[[nodiscard]] constexpr WorldPos operator*(WorldPos a, double s) noexcept {
    return {a.x * s, a.y * s, a.z * s};
}
[[nodiscard]] inline double distance(WorldPos a, WorldPos b) noexcept {
    const auto d = a - b;
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}
// LWC rule: the subtraction happens in double, only the (small) result is narrowed to float.
[[nodiscard]] constexpr Vec3f toRelative(WorldPos position, WorldPos origin) noexcept {
    return {static_cast<float>(position.x - origin.x), static_cast<float>(position.y - origin.y),
            static_cast<float>(position.z - origin.z)};
}

struct Quatf {
    float w = 1, x = 0, y = 0, z = 0;
};
[[nodiscard]] constexpr Quatf conjugate(Quatf q) noexcept {
    return {q.w, -q.x, -q.y, -q.z};
}
// Rotates v by the unit quaternion q (q * v * q^-1).
[[nodiscard]] constexpr Vec3f rotate(Quatf q, Vec3f v) noexcept {
    const Vec3f u{q.x, q.y, q.z};
    const Vec3f t{2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z),
                  2 * (u.x * v.y - u.y * v.x)};
    const Vec3f c{u.y * t.z - u.z * t.y, u.z * t.x - u.x * t.z, u.x * t.y - u.y * t.x};
    return {v.x + q.w * t.x + c.x, v.y + q.w * t.y + c.y, v.z + q.w * t.z + c.z};
}
[[nodiscard]] inline Quatf normalize(Quatf q) noexcept {
    const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    if (!(n > 0))
        return {};
    return {q.w / n, q.x / n, q.y / n, q.z / n};
}
// Rotation of `radians` about +Z (yaw, counter-clockwise seen from above).
[[nodiscard]] inline Quatf yawRotation(float radians) noexcept {
    return {std::cos(radians * .5f), 0, 0, std::sin(radians * .5f)};
}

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

[[nodiscard]] inline float dbToGain(float db) noexcept {
    return db <= -144.f ? 0.f : std::pow(10.f, db * .05f);
}
[[nodiscard]] inline float gainToDb(float gain) noexcept {
    return gain <= 1e-8f ? -160.f : 20.f * std::log10(gain);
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
