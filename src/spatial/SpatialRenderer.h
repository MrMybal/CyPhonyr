// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Audio-thread spatial rendering on top of CyDSP: HRTF (HrirBinaural on a shared HrtfSet),
// NeuralHRTF (NeuralBinaural), HOA far field (ambisonicCoefficients + HoaBinaural per bus),
// VBAP (VbapLayout), thin-screen diffraction (DiffractionFilter) and early reflections
// (AcousticPathRenderer). Everything is prepared up-front; render calls never allocate.
#pragma once
#include "cyphonyr/spatial/AcousticEngine.h"
#include "cyphonyr/spatial/Spatializer.h"
#include "mixer/MixerGraph.h"
#include <cydsp/spatial/AcousticPaths.h>
#include <cydsp/spatial/Diffraction.h>
#include <cydsp/spatial/NeuralHrtf.h>
#include <cydsp/spatial/SpatialRendering.h>
#include <array>
#include <memory>
#include <vector>
namespace cyphonyr::detail {
inline constexpr std::size_t maxHoaChannels = 64; // order 7
struct SpatialTarget {
    SpatialMode mode = SpatialMode::none;
    Vec3f local{1, 0, 0};
    bool diffraction = false;
    DiffractionEdge edge;
    std::uint32_t reflections = 0;
    std::array<Vec3f, maxReflectionsPerVoice> reflectionDir{};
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
    Vec3f lastDir{0, 0, 0};
    bool fresh = true;
    std::array<float, maxOutputChannels> gains{}; // last VBAP / pan gains applied
    std::array<double, maxHoaChannels> hoa{};     // last HOA coefficients applied
    float diffractionMix = 0;
    bool diffractionWanted = false;
    std::array<std::array<float, 2>, maxReflectionsPerVoice> reflectionPan{};
    std::uint32_t reflectionCount = 0;
};
class SpatialRenderer {
  public:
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

  private:
    void accumulate(SpatialSlot&, SpatialMode, const float* mono, std::size_t n, float g0, float g1, int bus,
                    MixerGraph&, const Vec3f& dir) noexcept;
    void panGains(const Vec3f& dir, std::array<float, maxOutputChannels>& out) const noexcept;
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
};
} // namespace cyphonyr::detail
