// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include <compare>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace cyphonyr {
// 64-bit FNV-1a: deterministic across platforms/compilers/runs, usable at compile time.
// IDs are stable identifiers for banks, tools and network replication.
[[nodiscard]] constexpr std::uint64_t fnv1a64(std::string_view text) noexcept {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (char c : text) {
        h ^= static_cast<std::uint8_t>(c);
        h *= 0x100000001b3ull;
    }
    return h;
}
// Strongly typed 64-bit identifier. Zero is the invalid id.
template <class Tag> struct Id {
    std::uint64_t value = 0;
    constexpr Id() noexcept = default;
    constexpr explicit Id(std::uint64_t v) noexcept : value(v) {}
    constexpr explicit Id(std::string_view name) noexcept : value(fnv1a64(name)) {}
    [[nodiscard]] constexpr bool valid() const noexcept {
        return value != 0;
    }
    friend constexpr bool operator==(Id, Id) noexcept = default;
    friend constexpr auto operator<=>(Id, Id) noexcept = default;
};
struct IdHash {
    template <class Tag> [[nodiscard]] std::size_t operator()(Id<Tag> id) const noexcept {
        return static_cast<std::size_t>(id.value ^ (id.value >> 29));
    }
};
struct EventTag;
struct BusTag;
struct RtpcTag;
struct SwitchGroupTag;
struct SwitchValueTag;
struct CueTag;
struct SoundTag;
struct SnapshotTag;
struct SegmentTag;
struct MaterialTag;
struct BankTag;
struct ConcurrencyTag;
using EventId = Id<EventTag>;
using BusId = Id<BusTag>;
using RtpcId = Id<RtpcTag>;
using SwitchGroupId = Id<SwitchGroupTag>;
using SwitchValueId = Id<SwitchValueTag>;
using CueId = Id<CueTag>;
using SoundId = Id<SoundTag>;
using SnapshotId = Id<SnapshotTag>;
using SegmentId = Id<SegmentTag>;
using MaterialId = Id<MaterialTag>;
using BankId = Id<BankTag>;
using ConcurrencyGroupId = Id<ConcurrencyTag>;
namespace literals {
[[nodiscard]] consteval std::uint64_t operator""_hash(const char* s, std::size_t n) noexcept {
    return fnv1a64(std::string_view(s, n));
}
} // namespace literals
} // namespace cyphonyr
