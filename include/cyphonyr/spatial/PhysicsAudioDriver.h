// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Types.h"
#include "cyphonyr/events/ParameterSystem.h"
#include <cstdint>
namespace cyphonyr {
// Physics contact as reported by a rigid-body engine (Cyphys::IContactListener later), in
// units derived from the centimetre: 1 N = 100 kg.cm/s^2, 1 N.s = 100 kg.cm/s.
struct ContactImpactEvent {
    enum class Phase : std::uint8_t { begin, persist, end };
    Phase phase = Phase::begin;
    std::uint64_t contactId = 0;    // stable for the lifetime of a continuous contact
    cyskalyr::DVec3 worldPos{};     // cm
    float impulse = 0;              // normal impulse, kg.cm/s
    float relativeNormalSpeed = 0;  // cm/s
    float tangentialSlideSpeed = 0; // cm/s (sliding / rolling contacts)
    float normalForce = 0;          // kg.cm/s^2 (continuous contacts)
    MaterialId materialA, materialB;
    bool rolling = false;
};
enum class ModalSurfaceKind : std::uint8_t { membrane, plate };
// Physical description of a surface material for cydsp::ContactExciter + cydsp::ModalResonator.
struct PhysicsMaterialDesc {
    MaterialId id;
    float fundamentalHz = 420, decaySeconds = .6f, aspect = 1.3f;
    ModalSurfaceKind surface = ModalSurfaceKind::plate;
    float massKg = .05f;
    float stiffness = 2e4f;        // kg/s^2: (kg.cm/s^2) per cm, the same number as N/m
    float friction = .4f, roughness = .3f;
    float roughnessSpacing = .2f;  // cm
    float gain = 1;
};
struct ImpactSoundRule {
    MaterialId a, b;                 // b invalid = any material
    CueId cue;                       // optional cue triggered on impacts (instance RTPC "physics_impulse")
    bool contactExciter = true;      // synthesise with cydsp::ContactExciter
    float minImpulse = 1;            // kg.cm/s (0.01 N.s)
    float slideThreshold = 5;        // cm/s for continuous sliding/rolling synthesis
    float cooldownMs = 30;           // per contact id
    float volumeDb = 0;
    std::uint8_t priority = 140;
    BusId bus{"SFX"};
};
struct PhysicsAudioStats {
    std::uint64_t contactsReceived = 0, impactsPlayed = 0, cuesPlayed = 0;
    std::uint64_t rejectedCooldown = 0, rejectedThreshold = 0;
    std::uint32_t activeSlides = 0, activeExciters = 0;
};
// Standard RTPC set on impact instances (value = impulse in kg.cm/s).
inline constexpr RtpcId physicsImpulseRtpc{"physics_impulse"};
} // namespace cyphonyr
