// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "core/Geometry.h"
#include "cyphonyr/core/Types.h"
#include "cyphonyr/voices/VoicePool.h"
#include <cstdint>
#include <type_traits>
namespace cyphonyr::detail {
struct SoundAsset;
struct CompiledSnapshot;
inline constexpr std::uint32_t noSlot = 0xffffffffu;

// Game -> audio commands. Plain trivially-copyable records carried by cydsp::SpscQueue.
enum class CommandType : std::uint16_t {
    none = 0,
    debugTone,
    registerSound,
    unregisterSound,
    startVoice,
    voiceParams,
    stopVoice,
    promoteVoice,
    demoteVoice,
    busVolume,
    registerSnapshot,
    pushSnapshot,
    popSnapshot,
    musicTransition, // ext: pointer = segment, small = sync, a = fadeOut, b = fadeIn
    musicStem,       // ext: a = stem, b = fade frames, values[0] = gain
    musicStinger,    // ext: pointer = asset, small = sync, values[0] = gain
    musicStop,       // ext: a = fade frames
    voiceReflection, // reflection path k of a voice
    exciterSetup,    // ext: a = exciter, small = kind | surface << 8, values = contact/modal params
    exciterContact,  // ext: a = exciter, values[0] = normal force, values[1] = velocity, small = rolling
    exciterRelease,  // ext: a = exciter
    reverbParams,    // ext: values[0..2] decay, [3] pre-delay ms, [4] diffusion, [5] wet, a = ramp
    retireSnapshot,  // snapshot: slot, fadeFrames (fade out, then snapshotReleased)
    musicForget,     // ext: pointer = segment, a = fade frames (then musicReleased)
    extension, // payload interpreted by later milestone modules (see ExtCommand)
};
struct DebugToneCommand {
    double frequencyHz;
    float gain;
};
struct SoundCommand {
    std::uint32_t slot;
    const SoundAsset* asset;
};
enum VoiceFlags : std::uint8_t {
    voiceSpatial = 1,
    voiceDoppler = 2,
    voiceStream = 4,
};
struct VoiceKey {
    std::uint32_t index, generation;
};
struct StartVoiceCommand {
    VoiceKey key;
    std::uint32_t physicalSlot; // noSlot = starts virtual
    std::uint32_t soundSlot;
    const SoundAsset* asset;
    ProceduralDesc procedural;
    double startPosition; // source frames
    float gain, pitchRatio, reverbSend, lowpassHz;
    Vec3 local; // cm, listener frame
    std::uint32_t fadeInFrames;
    std::uint32_t exciter;
    std::uint32_t stream;
    std::uint16_t bus;
    std::uint8_t flags;
    std::uint8_t mode;
};
struct VoiceParamsCommand {
    VoiceKey key;
    float gain, pitchRatio, reverbSend, lowpassHz;
    Vec3 local, localVelocity; // cm, cm/s, listener frame
    float diffractionDb; // reserved
    std::uint8_t mode;
    std::uint8_t diffraction;
    float edge[4]; // cm: sourceToEdge, edgeToListener, edgeOffset, openingWidth
};
struct ReflectionCommand {
    VoiceKey key;
    std::uint32_t index, count;
    Vec3 direction; // listener frame
    float delaySeconds;
    float gains[3];
};
struct StopVoiceCommand {
    VoiceKey key;
    std::uint32_t fadeFrames;
};
struct SlotCommand {
    VoiceKey key;
    std::uint32_t slot, fadeFrames;
};
struct BusVolumeCommand {
    std::uint16_t bus;
    float db;
    std::uint32_t rampFrames;
};
struct SnapshotCommand {
    std::uint32_t slot;
    const CompiledSnapshot* snapshot;
    std::uint32_t fadeFrames;
};
struct ExtCommand {
    std::uint16_t kind;
    std::uint16_t small;
    std::uint32_t a, b;
    const void* pointer;
    double values[10];
};
struct Command {
    CommandType type = CommandType::none;
    union {
        DebugToneCommand debugTone;
        SoundCommand sound;
        StartVoiceCommand start;
        VoiceParamsCommand params;
        StopVoiceCommand stop;
        SlotCommand slot;
        BusVolumeCommand bus;
        SnapshotCommand snapshot;
        ReflectionCommand reflection;
        ExtCommand ext;
        unsigned char raw[120];
    };
    Command() noexcept : raw{} {}
};
static_assert(std::is_trivially_copyable_v<Command>);
static_assert(sizeof(Command) <= 128);

// Audio -> game notifications.
enum class NotificationType : std::uint16_t {
    none = 0,
    voiceEnded,    // a = voice index, b = generation, c = physical slot (noSlot if none)
    slotReleased,  // a = slot, b = voice index, c = generation
    soundReleased, // a = sound slot
    snapshotReleased, // a = snapshot slot
    extension,     // later milestones (music callbacks, stream events...)
};
struct Notification {
    NotificationType type = NotificationType::none;
    std::uint16_t kind = 0;
    std::uint32_t a = 0, b = 0, c = 0;
    std::uint64_t frame = 0;
    double value = 0;
};
static_assert(std::is_trivially_copyable_v<Notification>);
} // namespace cyphonyr::detail
