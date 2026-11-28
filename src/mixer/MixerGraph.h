// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/mixer/BusTree.h"
#include "cyphonyr/mixer/Snapshot.h"
#include <cydsp/core/AudioBuffer.h>
#include <cydsp/processors/Dynamics.h>
#include <cydsp/processors/MultiBusGraph.h>
#include <cydsp/processors/TptFilter.h>
#include <cydsp/spatial/FdnReverb.h>
#include <array>
#include <memory>
#include <vector>
namespace cyphonyr::detail {
// Immutable compiled snapshot (game thread builds it, audio thread only reads it).
struct CompiledSnapshot {
    SnapshotId id;
    std::vector<float> volumeDb;  // per bus index
    std::vector<float> lowpassHz; // per bus index, 0 = none
    float fadeInMs = 250, fadeOutMs = 250;
};

class MixerGraph;
struct BusRuntime {
    MixerGraph* owner = nullptr;
    int index = 0;
    BusDesc desc;
    cydsp::AudioBuffer<float> input; // external graph input: voices accumulate here
    // volume (dB) ramp
    float volumeDb = 0, volumeTargetDb = 0, volumeStepDb = 0;
    std::uint32_t volumeRemaining = 0;
    float appliedGain = 1; // last applied linear gain (continuity between blocks)
    // snapshot contribution for the current block
    float snapshotDb = 0, lowpassHz = 0;
    bool lowpassEnabled = false;
    float lowpassApplied = 0;
    cydsp::TptFilter<float> lowpass;
    // ducking (this bus as target)
    int duckRule = -1;
    cydsp::BallisticsFilter<float> detector;
    cydsp::AudioBuffer<float> envelope;
    float duckDb = 0;
    // effects
    cydsp::FdnReverb<float> reverb;
    cydsp::Dynamics<float> limiter;
    static cydsp::Status process(void* context, std::span<const cydsp::AudioBlock<const float>> in,
                                 std::span<cydsp::AudioBlock<float>> out) noexcept;
};

class MixerGraph {
  public:
    Status prepare(const MixerDesc&, double sampleRate, std::size_t blockFrames,
                   std::size_t channels, std::size_t maxSnapshots);
    // ---- audio thread ----
    void beginBlock(std::size_t frames) noexcept;
    [[nodiscard]] cydsp::AudioBlock<float> input(int bus) noexcept {
        return buses_[std::size_t(bus)]->input.block(frames_);
    }
    void setVolume(int bus, float db, std::uint32_t rampFrames) noexcept;
    void registerSnapshot(std::uint32_t slot, const CompiledSnapshot*) noexcept;
    void pushSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept;
    void popSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept;
    // Fades the snapshot out, then forgets it; released slots are reported by takeReleased().
    void retireSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept;
    [[nodiscard]] bool takeReleased(std::uint32_t& slot) noexcept;
    [[nodiscard]] Status process(cydsp::AudioBlock<float> out) noexcept;
    void setReverb(const cydsp::FdnParameters&, std::uint32_t rampFrames) noexcept;

    [[nodiscard]] std::size_t busCount() const noexcept {
        return buses_.size();
    }
    [[nodiscard]] int root() const noexcept {
        return root_;
    }
    [[nodiscard]] int reverbBus() const noexcept {
        return reverb_;
    }
    [[nodiscard]] std::size_t channels() const noexcept {
        return channels_;
    }
    [[nodiscard]] double sampleRate() const noexcept {
        return sampleRate_;
    }
    [[nodiscard]] float duckDb(std::size_t rule) const noexcept;
    [[nodiscard]] float limiterReductionDb() const noexcept;
    [[nodiscard]] float snapshotWeight(std::uint32_t slot) const noexcept;
    [[nodiscard]] const MixerDesc& desc() const noexcept {
        return desc_;
    }

  private:
    struct ActiveSnapshot {
        std::uint32_t slot = 0;
        float weight = 0, target = 0, step = 0;
    };
    void advanceSnapshots(std::size_t frames) noexcept;
    MixerDesc desc_;
    std::vector<std::unique_ptr<BusRuntime>> buses_;
    std::vector<cydsp::DspBus> extInputs_;
    std::vector<std::array<cydsp::DspBus, 2>> nodeInputs_;
    std::vector<cydsp::DspBus> nodeOutputs_;
    cydsp::DspBus extOutput_{};
    cydsp::MultiBusGraph<float> graph_;
    std::vector<cydsp::AudioBlock<const float>> inViews_;
    std::vector<const CompiledSnapshot*> snapshots_;
    std::vector<ActiveSnapshot> active_;
    std::size_t activeCount_ = 0;
    std::vector<std::uint8_t> retiring_;
    std::vector<std::uint32_t> released_;
    std::size_t releasedCount_ = 0;
    std::vector<int> duckTargets_; // rule -> bus index
    std::size_t frames_ = 0, channels_ = 2, blockFrames_ = 256;
    double sampleRate_ = 48000;
    int root_ = 0, reverb_ = -1;
};
} // namespace cyphonyr::detail
