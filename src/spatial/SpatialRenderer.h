// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Audio-thread spatial rendering on top of CyDSP: HRTF (HrirBinaural on a shared HrtfSet),
// NeuralHRTF (NeuralBinaural), HOA far field (ambisonicCoefficients + HoaBinaural per bus),
// VBAP (VbapLayout), thin-screen diffraction (DiffractionFilter) and early reflections
// (AcousticPathRenderer). Everything is prepared up-front; render calls never allocate.
#pragma once
#include "core/Geometry.h"
#include "cyphonyr/spatial/AcousticEngine.h"
#include "cyphonyr/core/CommandQueue.h"
#include "cyphonyr/spatial/Spatializer.h"
#include "mixer/MixerGraph.h"
#include <cydsp/spatial/AcousticPaths.h>
#include <cydsp/spatial/Diffraction.h>
#include <cydsp/spatial/NeuralHrtf.h>
#include <cydsp/spatial/SpatialRendering.h>
#include <array>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>
namespace cyphonyr::detail {
inline constexpr std::size_t maxHoaChannels = 64; // order 7
struct SpatialTarget {
    SpatialMode mode = SpatialMode::none;
    Vec3 local{1, 0, 0}; // listener frame, cm
    bool diffraction = false;
    DiffractionEdge edge; // cm
    std::uint32_t reflections = 0;
    std::array<Vec3, maxReflectionsPerVoice> reflectionDir{};
    std::array<float, maxReflectionsPerVoice> reflectionDelay{};
    std::array<std::array<float, 3>, maxReflectionsPerVoice> reflectionGains{};
    bool reflectionsDirty = false;
};
struct SpatialSlot {
    cydsp::HrirBinaural<float> hrir;
    cydsp::NeuralBinaural<float> neural;
    cydsp::DiffractionFilter<float> diffraction;
    cydsp::AcousticPathRenderer<float> paths;
    cydsp::AudioBuffer<float> stereo, work, pathOut;
    SpatialMode mode = SpatialMode::none;
    Vec3 lastDir{0, 0, 0};
    bool fresh = true;
    std::array<float, maxOutputChannels> gains{}; // last VBAP / pan gains applied
    std::array<double, maxHoaChannels> hoa{};     // last HOA coefficients applied
    float diffractionMix = 0;
    bool diffractionWanted = false;
    std::array<std::array<float, 2>, maxReflectionsPerVoice> reflectionPan{};
    std::uint32_t reflectionCount = 0;
    // asynchronous NeuralHRTF design
    std::uint32_t neuralToken = 0;
    bool neuralReady = false, neuralPending = false, hasPendingDesign = false;
    Vec3 neuralDir{0, 0, 0};       // direction of the applied design
    Vec3 neuralRequested{0, 0, 0}; // direction of the outstanding request
    cydsp::NeuralHrtfDesign pendingDesign{};
};
struct NeuralRequest {
    std::uint32_t slot = 0, token = 0;
    Vec3 direction{1, 0, 0};
};
struct NeuralResult {
    std::uint32_t slot = 0, token = 0;
    Vec3 direction{1, 0, 0};
    cydsp::NeuralHrtfDesign design{};
};
class SpatialRenderer {
  public:
    SpatialRenderer() = default;
    ~SpatialRenderer();
    SpatialRenderer(const SpatialRenderer&) = delete;
    SpatialRenderer& operator=(const SpatialRenderer&) = delete;
    Status prepare(const SpatializerConfig&, OutputMode, double sampleRate, std::size_t blockFrames,
                   std::size_t slots, const MixerDesc&, const AcousticConfig&);
    // ---- audio thread ----
    void resetSlot(std::uint32_t slot) noexcept;
    // Spatialises the mono block of `slot` (already gain/filter processed) into the bus.
    void render(std::uint32_t slot, const SpatialTarget&, const float* mono, std::size_t n, int bus,
                MixerGraph&) noexcept;
    void beginBlock(std::size_t n) noexcept;
    void finishBlock(MixerGraph&) noexcept; // decodes the HOA fields into their buses
    [[nodiscard]] bool hasHrtf() const noexcept {
        return hasHrtf_;
    }
    [[nodiscard]] bool hasNeural() const noexcept {
        return hasNeural_;
    }
    [[nodiscard]] bool hoaOnBus(int bus) const noexcept {
        return bus >= 0 && std::size_t(bus) < busToHoa_.size() && busToHoa_[std::size_t(bus)] >= 0;
    }
    [[nodiscard]] std::size_t hoaLatency() const noexcept;
    [[nodiscard]] std::uint64_t neuralDesigns() const noexcept {
        return neuralDesigns_.load(std::memory_order_relaxed);
    }

  private:
    void accumulate(SpatialSlot&, SpatialMode, const float* mono, std::size_t n, float g0, float g1, int bus,
                    MixerGraph&, const Vec3& dir) noexcept;
    void panGains(const Vec3& dir, std::array<float, maxOutputChannels>& out) const noexcept;
    void serviceNeural(std::uint32_t slot, SpatialSlot&, const Vec3& dir) noexcept;
    void neuralWorker();
    struct HoaField {
        int bus = -1;
        cydsp::AudioBuffer<float> field, out;
        cydsp::HoaBinaural<float> decoder;
    };
    OutputMode mode_ = OutputMode::stereo;
    std::size_t channels_ = 2, frames_ = 0, block_ = 256;
    double rate_ = 48000;
    std::uint32_t transitionFrames_ = 256;
    float neuralCos_ = .99939f; // cos(neuralUpdateDegrees)
    cydsp::HrtfSet<float> hrtf_;
    cydsp::NeuralHrtfModel neuralModel_;
    cydsp::VbapLayout vbap_;
    std::vector<int> speakerChannel_; // VBAP speaker index -> output channel
    bool hasHrtf_ = false, hasNeural_ = false, hasVbap_ = false;
    unsigned hoaOrder_ = 0;
    std::size_t hoaChannels_ = 0;
    std::vector<std::unique_ptr<HoaField>> hoa_;
    std::vector<int> busToHoa_;
    std::vector<std::unique_ptr<SpatialSlot>> slots_;
    std::size_t maxPaths_ = 0;
    bool neuralAsync_ = false;
    CommandQueue<NeuralRequest> neuralRequests_;
    CommandQueue<NeuralResult> neuralResults_;
    std::thread neuralThread_;
    std::atomic<bool> neuralRunning_{false};
    std::atomic<std::uint64_t> neuralDesigns_{0};
};
} // namespace cyphonyr::detail
