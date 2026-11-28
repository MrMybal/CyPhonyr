// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Types.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
namespace cyphonyr {
// Per-voice spatial renderer actually used (chosen every update from the output mode and the
// listener-relative distance; changes are crossfaded over one block).
enum class SpatialMode : std::uint8_t {
    none,       // 2D voice (direct stereo)
    hrtf,       // cydsp::HrirBinaural on a shared cydsp::HrtfSet (analytic HRIRs by default)
    neuralHrtf, // cydsp::NeuralBinaural driven by a cydsp::NeuralHrtfModel (CYHRTF02 asset)
    hoa,        // far field: ACN/SN3D encode into a per-bus HOA field, one cydsp::HoaBinaural decode
    vbap,       // loudspeakers: cydsp::VbapLayout gains
};
struct SpatializerConfig {
    // --- binaural (OutputMode::binaural) ---
    std::size_t hrirTaps = 128;          // analytic HRIR length
    std::size_t hrtfDirections = 256;    // spherical Fibonacci measurement grid
    std::size_t hrtfInterpolationPoints = 8;
    // Optional NeuralHRTF model bytes (copied at initialize; no file I/O inside the engine).
    std::vector<std::byte> neuralModel;
    bool preferNeural = true;            // near voices use NeuralHRTF when a model is supplied
    // NeuralHRTF redesigns its filters on direction changes (predict + design on the audio
    // thread): it is reserved to near voices and updated past an angular threshold.
    float neuralDistance = 12;           // metres
    float neuralUpdateDegrees = 2;
    unsigned hoaOrder = 3;               // 0 disables the HOA far field; up to 7
    float hoaDistance = 60;              // metres beyond which binaural voices move to HOA
    // --- shared ---
    float directionTransitionMs = 6;     // HRTF / NeuralHRTF direction crossfade
    float speedOfSound = 343;
    float dopplerIntensity = 1;
    float dopplerMaxSemitones = 12;
    bool airAbsorption = true;           // cydsp::airMedium + acousticTravel -> lowpass
    float temperatureCelsius = 20, humidityPercent = 50;
};
// Loudspeaker directions (listener frame, +X front, +Y left) used for VBAP. LFE channels get
// a zero direction (excluded from panning).
[[nodiscard]] std::span<const Vec3f> speakerLayout(OutputMode) noexcept;
} // namespace cyphonyr
