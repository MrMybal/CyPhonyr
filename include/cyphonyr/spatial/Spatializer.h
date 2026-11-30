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
    // NeuralHRTF redesigns its filters on direction changes. With neuralDesignThread the
    // model prediction + filter design run on a dedicated worker thread and are published
    // to the audio thread lock-free (the voice renders with the analytic HRTF until its
    // first design arrives). false = synchronous design in the callback (bit-exact offline
    // reproducibility, much higher audio-thread cost).
    bool neuralDesignThread = true;
    float neuralDistance = 4000;         // cm (near-field voices only)
    float neuralUpdateDegrees = 2;
    // Raw-input replay used by cydsp::NeuralBinaural when a new design fades in (CPU cost
    // paid on the audio thread at each design update).
    std::size_t neuralTransitionHistoryFrames = 128;
    unsigned hoaOrder = 3;               // 0 disables the HOA far field; up to 7
    float hoaDistance = 6000;            // cm beyond which binaural voices move to HOA
    // --- shared ---
    float directionTransitionMs = 6;     // HRTF / NeuralHRTF direction crossfade
    float speedOfSound = 34300;          // cm/s
    float dopplerIntensity = 1;
    float dopplerMaxSemitones = 12;
    bool airAbsorption = true;           // cydsp::airMedium + acousticTravel -> lowpass
    float temperatureCelsius = 20, humidityPercent = 50;
};
// Loudspeaker directions (unit vectors in the listener frame: +X front, +Y right; the left
// speakers have y < 0) used for VBAP. LFE channels get a zero direction (excluded from panning).
[[nodiscard]] std::span<const cyskalyr::Vec3> speakerLayout(OutputMode) noexcept;
} // namespace cyphonyr
