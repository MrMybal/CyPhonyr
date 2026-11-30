// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/core/Types.h"
namespace cyphonyr {
class AudioEngine;
struct InstanceTag;
using InstanceId = Handle<InstanceTag>;
inline constexpr std::size_t maxInstanceRtpcs = 8;
// Lightweight handle to the voices started by one postEvent() (game thread only).
class PlayingInstance {
  public:
    PlayingInstance() = default;
    PlayingInstance(AudioEngine* engine, InstanceId id) noexcept : engine_(engine), id_(id) {}
    [[nodiscard]] bool valid() const noexcept {
        return engine_ && id_.valid();
    }
    [[nodiscard]] InstanceId id() const noexcept {
        return id_;
    }
    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] std::uint32_t voiceCount() const noexcept;
    Status stop(float fadeMs = 10) noexcept;
    Status fadeOut(float fadeMs) noexcept {
        return stop(fadeMs);
    }
    // Instance-scoped RTPC: overrides emitter and global values for this instance only.
    Status setRtpc(RtpcId, float value) noexcept;
    // Moves the instance's emitter (no-op for 2D instances).
    Status setWorldPos(const cyskalyr::DVec3& position) noexcept; // cm

  private:
    AudioEngine* engine_ = nullptr;
    InstanceId id_{};
};
} // namespace cyphonyr
