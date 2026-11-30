// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/banks/SoundBank.h"
#include "cyphonyr/banks/StreamManager.h"
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/core/Types.h"
#include "cyphonyr/events/EventRegistry.h"
#include "cyphonyr/events/ParameterSystem.h"
#include "cyphonyr/events/PlayingInstance.h"
#include "cyphonyr/mixer/BusTree.h"
#include "cyphonyr/music/InteractiveMusic.h"
#include "cyphonyr/mixer/Snapshot.h"
#include "cyphonyr/mixer/Telemetry.h"
#include "cyphonyr/spatial/AcousticEngine.h"
#include "cyphonyr/spatial/Listener.h"
#include "cyphonyr/spatial/PhysicsAudioDriver.h"
#include "cyphonyr/spatial/Spatializer.h"
#include "cyphonyr/voices/Concurrency.h"
#include "cyphonyr/voices/Virtualizer.h"
#include "cyphonyr/voices/VoicePool.h"
#include <cydsp/core/AudioBuffer.h>
#include <cstdint>
#include <memory>
namespace cyphonyr {
struct EngineConfig {
    double sampleRate = 48000;
    // Internal processing quantum. Host callbacks of any size are split into blocks of at
    // most blockFrames frames.
    std::uint32_t blockFrames = 256;
    OutputMode outputMode = OutputMode::stereo;
    std::uint32_t maxPhysicalVoices = 64;
    std::uint32_t maxVirtualVoices = 4096;
    std::uint32_t maxEmitters = 8192;
    std::uint32_t maxSounds = 4096;
    std::uint32_t maxSnapshots = 64;
    std::uint32_t commandQueueCapacity = 16384;
    std::uint64_t randomSeed = 0x43795068'6f6e7972ull;
    // Parameter smoothing applied on the audio thread to every gain/pitch target (anti zipper).
    float parameterRampMs = 20.f;
    // Telemetry publication period.
    float telemetryPeriodMs = 50.f;
    VirtualizerConfig virtualizer;
    MixerDesc mixer = MixerDesc::defaults();
    SpatializerConfig spatial;
    AcousticConfig acoustics;
    std::uint32_t maxExciters = 16; // concurrent ContactExciter physical voices
    StreamConfig streaming;
};
struct EngineImpl;

// Facade of the whole engine.
//  * Game thread : initialize/shutdown, update(dt), every post/set/register call.
//  * Audio thread: renderAudioBlock() (device callback) or renderOffline() (headless).
// The two threads communicate only through lock-free SPSC queues; the render path never
// allocates, locks, performs I/O or throws.
class AudioEngine {
  public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // ---- lifecycle (game/control thread, audio thread idle) ----
    [[nodiscard]] Status initialize(const EngineConfig& = {});
    void shutdown() noexcept;
    [[nodiscard]] bool initialized() const noexcept;
    [[nodiscard]] const EngineConfig& config() const noexcept;
    [[nodiscard]] std::size_t outputChannels() const noexcept;

    // ---- game thread: frame update ----
    // Advances game time, scores/virtualizes voices, publishes parameter targets, dispatches
    // audio-thread notifications (voice ends, music callbacks) and reads telemetry.
    void update(double deltaSeconds);
    [[nodiscard]] double gameTime() const noexcept;

    // ---- game thread: sounds (RAM) ----
    // Copies the planar PCM into a cydsp::SampleData (allocation happens here, never later).
    [[nodiscard]] Status registerSound(const SoundDesc&, cydsp::AudioBlock<const float> pcm);
    // Voices still using the sound are stopped; memory is released once the audio thread
    // acknowledged (deferred reclamation, processed by update()).
    [[nodiscard]] Status unregisterSound(SoundId);
    [[nodiscard]] bool hasSound(SoundId) const noexcept;
    // Streamed sound: every voice opens its own read-ahead stream from `factory` (called on
    // the game thread). Streams are resampled to the engine rate; pitch and Doppler apply.
    [[nodiscard]] Status registerStreamSound(const SoundDesc&, std::size_t channels, std::uint64_t frames,
                                             StreamSourceFactory factory);
    [[nodiscard]] StreamStats streamStats() const noexcept;

    // ---- game thread: sound banks ----
    // Registers the bank's sounds (RAM -> SampleData, stream -> StreamManager), parameters,
    // snapshots, concurrency groups and music segments, and merges its cues/events into the
    // engine catalogue (rebuilt and hot-swapped).
    [[nodiscard]] Status loadBank(const SoundBankData&);
    [[nodiscard]] Status unloadBank(BankId);
    [[nodiscard]] bool isBankLoaded(BankId) const noexcept;

    // ---- game thread: listeners & emitters (LWC) ----
    [[nodiscard]] Status setListener(std::uint32_t index, const ListenerState&) noexcept;
    [[nodiscard]] ListenerState listener(std::uint32_t index) const noexcept;
    [[nodiscard]] EmitterHandle createEmitter(const EmitterState& = {}) noexcept;
    [[nodiscard]] Status destroyEmitter(EmitterHandle) noexcept;
    [[nodiscard]] Status setEmitter(EmitterHandle, const EmitterState&) noexcept;
    [[nodiscard]] Status setEmitterPosition(EmitterHandle, const cyskalyr::DVec3& position) noexcept;

    // ---- game thread: low-level voices ----
    [[nodiscard]] PlayingId playVoice(const VoiceDesc&, Status* status = nullptr) noexcept;
    [[nodiscard]] Status stopVoice(PlayingId, float fadeMs = 10) noexcept;
    [[nodiscard]] Status setVoiceGain(PlayingId, float gainDb) noexcept;
    [[nodiscard]] Status setVoicePitch(PlayingId, float semitones) noexcept;
    [[nodiscard]] bool isPlaying(PlayingId) const noexcept;
    [[nodiscard]] bool isPhysical(PlayingId) const noexcept; // game-side view
    void stopAll(float fadeMs = 10) noexcept;
    [[nodiscard]] Status registerConcurrencyGroup(const ConcurrencyGroupDesc&);

    // ---- game thread: mixer ----
    [[nodiscard]] Status setBusVolume(BusId, float volumeDb, float rampMs = 50) noexcept;
    [[nodiscard]] Status registerSnapshot(const SnapshotDesc&);
    // fadeMs < 0 uses the snapshot's own fade time.
    [[nodiscard]] Status pushSnapshot(SnapshotId, float fadeMs = -1) noexcept;
    [[nodiscard]] Status popSnapshot(SnapshotId, float fadeMs = -1) noexcept;
    // Fades the snapshot out (its own fade-out time when fadeMs < 0) and frees it once the
    // audio thread acknowledged; the id can then be registered again.
    [[nodiscard]] Status unregisterSnapshot(SnapshotId, float fadeMs = -1) noexcept;
    [[nodiscard]] Telemetry telemetry() const noexcept;

    // ---- game thread: parameters (RTPC, Switches, States) ----
    [[nodiscard]] ParameterSystem& parameters() noexcept;
    [[nodiscard]] Status defineRtpc(const RtpcDesc&);
    [[nodiscard]] Status setRtpc(RtpcId, float value, EmitterHandle scope = {});
    [[nodiscard]] Status defineSwitchGroup(const SwitchGroupDesc&);
    [[nodiscard]] Status setSwitch(SwitchGroupId, SwitchValueId, EmitterHandle scope = {});
    [[nodiscard]] Status setState(SwitchGroupId, SwitchValueId);

    // ---- game thread: events & cues ----
    // Swaps the immutable catalogue (hot reload); playing instances keep their own.
    [[nodiscard]] Status setCatalog(std::shared_ptr<const EventCatalog>);
    [[nodiscard]] std::shared_ptr<const EventCatalog> catalog() const noexcept;
    PlayingInstance postEvent(EventId, EmitterHandle emitter = {}, Status* status = nullptr) noexcept;
    PlayingInstance playCue(CueId, EmitterHandle emitter = {}, Status* status = nullptr) noexcept;
    [[nodiscard]] bool instancePlaying(InstanceId) const noexcept;
    [[nodiscard]] std::uint32_t instanceVoiceCount(InstanceId) const noexcept;
    [[nodiscard]] Status stopInstance(InstanceId, float fadeMs = 10) noexcept;
    [[nodiscard]] Status setInstanceRtpc(InstanceId, RtpcId, float value) noexcept;
    [[nodiscard]] Status setInstancePosition(InstanceId, const cyskalyr::DVec3& position) noexcept;
    // Voices currently owned by an instance (diagnostics / tests).
    [[nodiscard]] std::uint32_t instanceVoices(InstanceId, PlayingId* out, std::uint32_t capacity) const noexcept;
    [[nodiscard]] SoundId voiceSound(PlayingId) const noexcept;
    [[nodiscard]] float voiceGain(PlayingId) const noexcept; // current linear target

    // ---- game thread: interactive music ----
    [[nodiscard]] Status registerMusicSegment(const MusicSegmentDesc&);
    [[nodiscard]] Status playMusic(SegmentId, MusicSync = MusicSync::immediate, float fadeMs = 0) noexcept;
    [[nodiscard]] Status transitionMusic(const MusicTransition&) noexcept;
    [[nodiscard]] Status setMusicStemVolume(std::uint32_t stem, float volumeDb, float fadeMs = 500) noexcept;
    [[nodiscard]] Status triggerStinger(const StingerDesc&) noexcept;
    [[nodiscard]] Status stopMusic(float fadeMs = 500) noexcept;
    // Fades out decks playing the segment, then frees it and unpins its stem sounds.
    [[nodiscard]] Status unregisterMusicSegment(SegmentId, float fadeMs = 100) noexcept;
    void setMusicCallback(MusicCallback);

    // ---- game thread: geometric acoustics ----
    // The provider must outlive the engine (or be reset to nullptr first).
    void setAcousticProvider(IAcousticGeometryProvider*) noexcept;
    [[nodiscard]] Status setAcousticPortals(std::span<const AcousticRoomInfo> rooms,
                                            std::span<const AcousticPortalDesc> portals);
    [[nodiscard]] AcousticStats acousticStats() const noexcept;
    [[nodiscard]] SpatialMode voiceSpatialMode(PlayingId) const noexcept;

    // ---- game thread: physics audio ----
    [[nodiscard]] Status registerPhysicsMaterial(const PhysicsMaterialDesc&);
    [[nodiscard]] Status addImpactRule(const ImpactSoundRule&);
    // Call from the game thread (a physics bridge queues contacts and forwards them here).
    [[nodiscard]] Status onContact(const ContactImpactEvent&) noexcept;
    [[nodiscard]] PhysicsAudioStats physicsAudioStats() const noexcept;

    // Diagnostic sine generator routed straight to the master input (gainDb <= -144 stops it).
    [[nodiscard]] Status setDebugTone(double frequencyHz, float gainDb) noexcept;

    // ---- audio thread ----
    // Device callback entry point: renders out.frames() frames into out (overwrites).
    // out.channels() must equal outputChannels().
    [[nodiscard]] Status renderAudioBlock(cydsp::AudioBlock<float> out) noexcept;
    // Headless deterministic rendering into a preallocated buffer (no sound card).
    [[nodiscard]] Status renderOffline(cydsp::AudioBuffer<float>& out, std::size_t numFrames) noexcept;
    [[nodiscard]] std::uint64_t renderedFrames() const noexcept;

    // Internal access for extension modules (bridges, device host); not a stable API.
    [[nodiscard]] EngineImpl* impl() noexcept {
        return impl_.get();
    }

  private:
    std::unique_ptr<EngineImpl> impl_;
};
} // namespace cyphonyr
