// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/core/Types.h"
#include <cstdint>
#include <vector>
namespace cyphonyr {
enum class DistanceCurve : std::uint8_t { inverse, linear, exponential };
struct Attenuation {
    DistanceCurve curve = DistanceCurve::inverse;
    float minDistance = 100;   // cm: full level inside this radius
    float maxDistance = 20000; // cm: distance clamp (linear curve reaches silence here)
    float rolloff = 1;
};
// Diagnostic / synthetic generators usable without any audio file.
// `contact` voices are created by the PhysicsAudioDriver (cydsp::ContactExciter + ModalResonator).
enum class ProceduralKind : std::uint8_t { none, sine, noise, dc, contact };
struct ProceduralDesc {
    ProceduralKind kind = ProceduralKind::none;
    float frequencyHz = 440;
    float amplitude = 1;
};
// Everything needed to start one voice (the leaf of a cue). Events/cues produce these.
struct VoiceDesc {
    SoundId sound;              // RAM or streamed sound (ignored if procedural.kind != none)
    ProceduralDesc procedural;  // synthetic source
    BusId bus{"SFX"};
    EmitterHandle emitter;      // invalid = 2D (non spatialised) voice
    float gainDb = 0;
    float pitchSemitones = 0;
    std::uint8_t priority = 128;
    ConcurrencyGroupId group;   // optional concurrency group
    float startOffsetSeconds = 0;
    float fadeInMs = 0;
    float reverbSendDb = -144;  // aux send towards the reverb bus (voice level)
    Attenuation attenuation;
    bool dopplerEnabled = true;
};
struct SoundDesc {
    SoundId id;
    double sampleRate = 48000;
    bool loop = false;
    std::uint64_t loopStart = 0, loopEnd = 0; // [start, end); 0/0 = whole sound when loop
};

// Fixed-capacity generational slot allocator (game thread). Indices are stable for the
// lifetime of an allocation; freed indices are reused with an incremented generation.
template <class Tag> class GenerationalPool {
  public:
    [[nodiscard]] Status prepare(std::uint32_t capacity) {
        generations_.assign(capacity, 1);
        alive_.assign(capacity, 0);
        free_.resize(capacity);
        for (std::uint32_t i = 0; i < capacity; ++i)
            free_[i] = capacity - 1 - i;
        count_ = 0;
        return Status::ok;
    }
    [[nodiscard]] Handle<Tag> allocate() noexcept {
        if (free_.empty())
            return {};
        const auto index = free_.back();
        free_.pop_back(); // capacity reserved by prepare(): never reallocates
        alive_[index] = 1;
        ++count_;
        return {index, generations_[index]};
    }
    bool release(Handle<Tag> h) noexcept {
        if (!contains(h))
            return false;
        alive_[h.index] = 0;
        if (++generations_[h.index] == 0)
            generations_[h.index] = 1;
        free_.push_back(h.index);
        --count_;
        return true;
    }
    [[nodiscard]] bool contains(Handle<Tag> h) const noexcept {
        return h.index < alive_.size() && alive_[h.index] && generations_[h.index] == h.generation;
    }
    [[nodiscard]] std::uint32_t size() const noexcept {
        return count_;
    }
    [[nodiscard]] std::uint32_t capacity() const noexcept {
        return static_cast<std::uint32_t>(alive_.size());
    }

  private:
    std::vector<std::uint32_t> generations_;
    std::vector<std::uint8_t> alive_;
    std::vector<std::uint32_t> free_;
    std::uint32_t count_ = 0;
};
} // namespace cyphonyr
