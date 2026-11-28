// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/CommandQueue.h"
#include "cyphonyr/music/InteractiveMusic.h"
#include "engine/Commands.h"
#include "mixer/MixerGraph.h"
#include <array>
namespace cyphonyr::detail {
struct SoundAsset;
struct LinearRampM {
    float value = 0, target = 0, step = 0;
    std::uint32_t remaining = 0;
    void jump(float v) noexcept {
        value = target = v;
        remaining = 0;
    }
    void set(float t, std::uint32_t frames) noexcept {
        target = t;
        if (!frames) {
            value = t;
            remaining = 0;
            return;
        }
        step = (t - value) / float(frames);
        remaining = frames;
    }
    float next() noexcept {
        if (remaining) {
            value += step;
            if (--remaining == 0)
                value = target;
        }
        return value;
    }
};
// Immutable compiled segment (built on the game thread, read by the audio thread).
struct CompiledSegment {
    SegmentId id;
    std::uint32_t slot = 0;
    std::array<const SoundAsset*, maxMusicStems> stems{};
    std::array<float, maxMusicStems> stemGain{};
    std::uint32_t stemCount = 0;
    TempoMap tempo;
    std::uint64_t lengthFrames = 0, exitFrame = 0;
    bool loop = true;
    std::uint16_t bus = 0;
};
enum MusicNotify : std::uint16_t {
    musicBeat = 1,
    musicBar = 2,
    musicStarted = 3,
    musicStinger = 4,
    musicStopped = 5,
    musicReleased = 6, // c = segment slot, no deck references it any more
};

class MusicPlayer {
  public:
    Status prepare(double sampleRate, std::size_t blockFrames, std::uint16_t defaultBus);
    // ---- audio thread (commands) ----
    void transition(std::uint64_t clock, const CompiledSegment*, MusicSync, std::uint32_t fadeOut,
                    std::uint32_t fadeIn) noexcept;
    void setStem(std::uint32_t stem, float gain, std::uint32_t fadeFrames) noexcept;
    void stinger(std::uint64_t clock, const SoundAsset*, MusicSync, float gain) noexcept;
    void stop(std::uint32_t fadeFrames) noexcept;
    void forget(const SoundAsset*) noexcept; // a sound is being unregistered
    // Fades out every deck playing `seg`, cancels a pending transition to it, then reports
    // musicReleased once nothing references it.
    void forgetSegment(const CompiledSegment*, std::uint32_t fadeFrames) noexcept;
    // ---- audio thread (render) ----
    void render(std::uint64_t clock, std::size_t n, MixerGraph&, CommandQueue<Notification>&) noexcept;
    [[nodiscard]] bool playing() const noexcept;

  private:
    struct Deck {
        const CompiledSegment* seg = nullptr;
        std::uint64_t start = 0; // absolute engine frame of the segment's frame 0
        LinearRampM gain;
        std::array<LinearRampM, maxMusicStems> stems{};
        bool active = false, current = false, stopping = false;
    };
    struct Stinger {
        const SoundAsset* asset = nullptr;
        std::uint64_t start = 0;
        double position = 0;
        float gain = 1;
        bool active = false;
    };
    std::uint64_t boundary(std::uint64_t clock, MusicSync) const noexcept;
    Deck* currentDeck() noexcept;
    const Deck* currentDeck() const noexcept;
    void startPending(std::uint64_t at, CommandQueue<Notification>&) noexcept;
    void renderDeck(Deck&, std::uint64_t clock, std::size_t offset, std::size_t count, MixerGraph&,
                    CommandQueue<Notification>&) noexcept;
    void renderStingers(std::uint64_t clock, std::size_t n, MixerGraph&) noexcept;
    void mixAsset(const SoundAsset&, double position, std::size_t offset, std::size_t count,
                  const float* gains, MixerGraph&, std::uint16_t bus) noexcept;
    std::array<Deck, 3> decks_{};
    std::array<Stinger, 8> stingers_{};
    std::array<float, maxMusicStems> stemTargets_{};
    std::uint32_t stemFade_ = 0;
    struct Pending {
        const CompiledSegment* seg = nullptr;
        std::uint64_t at = 0;
        std::uint32_t fadeOut = 0, fadeIn = 0;
        bool active = false;
    } pending_;
    std::array<const CompiledSegment*, 16> retiring_{};
    void reportReleased(CommandQueue<Notification>&) noexcept;
    cydsp::AudioBuffer<float> scratch_; // 2 x block
    std::vector<float> deckGain_, stemGain_;
    double rate_ = 48000;
    std::uint16_t defaultBus_ = 0;
};
} // namespace cyphonyr::detail
