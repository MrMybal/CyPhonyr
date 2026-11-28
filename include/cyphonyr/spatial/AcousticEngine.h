// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Status.h"
#include "cyphonyr/core/Types.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>
namespace cyphonyr {
// ------------------------------------------------------------------ provider interface
// Implemented by the host (game physics, or CyPhonyr::CyphysBridge later). Called only from
// AudioEngine::update() on the game thread, within the configured ray budget.
struct OcclusionQuery {
    WorldPos source, listener;
    std::uint32_t tag = 0; // opaque, stable per voice
};
struct DiffractionEdge {
    // Thin-screen geometry (cydsp::DiffractionPath): distances via the edge and the signed
    // clearance (positive = listener in the geometrical shadow).
    float sourceToEdge = 1, edgeToListener = 1, edgeOffset = 0;
    float openingWidth = 0;
};
struct OcclusionResult {
    bool blocked = false;
    // Band transmission through the obstacles (250 Hz / 2 kHz / 8 kHz), e.g. from
    // cydsp::materialResponse of every hit material. Ignored when not blocked.
    std::array<float, 3> transmission{1, 1, 1};
    bool hasDiffraction = false;
    DiffractionEdge diffraction;
};
struct ReflectionPath {
    WorldPos imageSource;                    // virtual (image) source position
    std::array<float, 3> bandGains{1, 1, 1}; // wall reflection losses
};
struct AcousticRoomInfo {
    std::uint32_t roomId = 0;
    double volumeCubicMetres = 100, surfaceSquareMetres = 120;
    std::array<double, 3> meanAbsorption{.2, .3, .4};
};
class IAcousticGeometryProvider {
  public:
    virtual ~IAcousticGeometryProvider() = default;
    // Batched occlusion raycasts (one ray per query, counted against the budget).
    virtual void traceOcclusion(std::span<const OcclusionQuery> queries, std::span<OcclusionResult> results) = 0;
    // Room enclosing a position (drives cydsp::estimateRoomResponse -> reverb). false = outdoor.
    virtual bool queryRoom(const WorldPos&, AcousticRoomInfo&) {
        return false;
    }
    // Early reflections (image sources); each returned path costs one ray.
    virtual std::uint32_t traceReflections(const WorldPos& /*source*/, const WorldPos& /*listener*/,
                                           std::span<ReflectionPath> /*out*/) {
        return 0;
    }
};

// ------------------------------------------------------------------ engine-side settings
inline constexpr std::size_t maxReflectionsPerVoice = 4;
struct AcousticConfig {
    std::uint32_t raysPerUpdate = 64;       // strict budget, amortised round-robin
    std::uint32_t reflectionVoices = 8;     // nearest physical voices getting early reflections
    std::uint32_t reflectionsPerVoice = 2;  // <= maxReflectionsPerVoice
    float occlusionSmoothingMs = 60;        // game-side smoothing of occlusion results
    float maxReflectionDelaySeconds = .25f; // cydsp::AcousticPathRenderer history
    float roomUpdatePeriodMs = 100;
    float reverbSendForRooms = 1;           // scales voice reverb sends inside rooms
};
struct AcousticPortalDesc {
    std::uint32_t id = 1, roomA = 1, roomB = 2;
    double lengthMetres = 1, opening = 1;
    std::array<double, 3> bandGains{1, 1, 1};
};
struct AcousticStats {
    std::uint32_t raysLastUpdate = 0, voicesQueriedLastUpdate = 0;
    std::uint64_t raysTotal = 0;
    std::uint32_t occludedVoices = 0, diffractedVoices = 0, reflectingVoices = 0;
    std::uint32_t listenerRoom = 0;
    float reverbDecaySeconds = 0;
};
} // namespace cyphonyr
