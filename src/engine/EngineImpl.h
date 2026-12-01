// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/CommandQueue.h"
#include "cyphonyr/engine/AudioEngine.h"
#include "core/Geometry.h"
#include "engine/Commands.h"
#include "engine/Propagation.h"
#include "engine/SoundAsset.h"
#include "mixer/MixerGraph.h"
#include "music/MusicPlayer.h"
#include "spatial/Exciters.h"
#include "spatial/SpatialRenderer.h"
#include <cydsp/spatial/AcousticRooms.h>
#include "cyphonyr/events/EventRegistry.h"
#include "cyphonyr/events/PlayingInstance.h"
#include <cydsp/analysis/LevelMeter.h>
#include <cydsp/analysis/TruePeakMeter.h>
#include <cydsp/core/AudioBuffer.h>
#include <cydsp/processors/Generators.h>
#include <cydsp/processors/TptFilter.h>
#include <cydsp/synthesis/SampleData.h>
#include <cysokl/types/Random.h>
#include <array>
#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>
namespace cyphonyr::detail {
// Linear per-sample ramp (anti-zipper / anti-click).
struct LinearRamp {
    float value = 0, target = 0, step = 0;
    std::uint32_t remaining = 0;
    void jump(float v) noexcept {
        value = target = v;
        remaining = 0;
    }
    void set(float t, std::uint32_t frames) noexcept {
        target = t;
        if (frames == 0) {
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
    void advance(std::uint32_t frames) noexcept {
        if (frames >= remaining) {
            value = target;
            remaining = 0;
        } else {
            value += step * float(frames);
            remaining -= frames;
        }
    }
};

// ---------------------------------------------------------------- game thread state
struct GameSound {
    std::unique_ptr<SoundAsset> asset;
    bool pendingRelease = false;
    std::uint32_t pins = 0; // music segments referencing the sound
    bool unregisterWhenUnpinned = false;
    StreamSourceFactory factory; // streamed sounds
    std::shared_ptr<const std::vector<float>> streamData;
};
struct LoadedBank {
    BankId id;
    std::vector<SoundId> sounds;
    std::vector<SnapshotId> snapshots; // registered by this bank
    std::vector<SegmentId> segments;
    std::vector<CueDesc> cues;
    std::vector<EventDesc> events;
};
struct GameEmitter {
    EmitterState state;
    std::uint32_t generation = 0;
    bool alive = false;
};
enum class PhysState : std::uint8_t { virtualVoice, physical, demoting };
struct GameVoice {
    EmitterState lastEmitter; // first: the most aligned member (no padding)
    bool alive = false, stopping = false;
    std::uint32_t generation = 0;
    VoiceDesc desc;
    int bus = 0;
    int group = -1;
    std::uint32_t soundSlot = noSlot;
    std::uint64_t startOrder = 0;
    float baseGain = 1, pitchRatio = 1;
    PhysState state = PhysState::virtualVoice;
    std::uint32_t slot = noSlot;
    Geometry geometry;
    float distanceGain = 1, occlusionGain = 1, audibility = 0, score = 0;
    float sentGain = -1, sentPitch = -1;
    Vec3 sentLocal{1e30f, 0, 0};
    float lowpassHz = 0, sentLowpass = 0, sendDb = -144;
    std::uint32_t denseIndex = 0;
    std::uint32_t instance = noSlot; // owning playing instance (events), noSlot if none
    // ---- spatial / acoustics ----
    SpatialMode mode = SpatialMode::none, sentMode = SpatialMode::none;
    float dopplerRatio = 1, airLowpass = 0, occlusionLowpass = 0;
    std::array<float, 3> occTarget{1, 1, 1}, occBands{1, 1, 1};
    bool blocked = false, diffraction = false, sentDiffraction = false;
    DiffractionEdge edge;
    std::uint32_t reflections = 0, sentReflections = 0;
    std::array<ReflectionPath, maxReflectionsPerVoice> paths{};
    bool reflectionsDirty = false, wantsReflections = false;
    std::uint32_t exciter = noSlot;
    std::uint32_t stream = noSlot;
};
struct InstanceVoice {
    PlayingId voice;
    const CueDesc* cue = nullptr;
    ResolvedLeaf leaf;
};
struct GameInstance {
    bool alive = false, stopping = false;
    std::uint32_t generation = 0;
    std::shared_ptr<const EventCatalog> catalog; // keeps the cue graphs alive (hot swap)
    EmitterHandle emitter;
    std::vector<InstanceVoice> voices;
    std::array<RtpcOverride, maxInstanceRtpcs> rtpcs{};
    std::uint32_t rtpcCount = 0;
    std::uint32_t denseIndex = 0;
};
struct GameGroup {
    ConcurrencyGroupDesc desc;
    double lastStart = -1e301;
};

// ---------------------------------------------------------------- audio thread state
enum class SlotPhase : std::uint8_t { none, promoting, steady, demoting };
struct AudioVoice {
    bool active = false, stopping = false;
    std::uint32_t generation = 0;
    const SoundAsset* asset = nullptr;
    std::uint32_t soundSlot = noSlot;
    ProceduralDesc procedural;
    double position = 0; // source frames (sample voices) or cycles (procedural sine)
    cysokl::Pcg32 noise{1}; // reseeded per voice at start
    std::uint16_t bus = 0;
    std::uint8_t flags = 0;
    LinearRamp gain, pitch, send;
    float lowpassHz = 0;
    float stopGain = 1, stopStep = 0;
    Vec3 local{1, 0, 0}, localVelocity{};
    std::uint32_t slot = noSlot;
    SlotPhase phase = SlotPhase::none;
    LinearRamp slotGain;
    std::uint32_t denseIndex = 0;
    bool ended = false;
    SpatialTarget spatial;
    std::uint32_t exciter = noSlot;
    std::uint32_t stream = noSlot;
    bool streamResampled = false; // sticky once a non-unity ratio was used (resampler latency)
};
struct VoiceSlot {
    std::uint32_t owner = noSlot;
    cydsp::AudioBuffer<float> source; // 2 x block
    cydsp::AudioBuffer<float> mono;   // 1 x block
    cydsp::TptFilter<float> lowpassMono, lowpassStereo;
    float lowpassApplied = -1;
    float panLeft = .70710678f, panRight = .70710678f;
    bool fresh = true;
};

struct TelemetryCounters {
    std::atomic<std::uint64_t> frames{0};
    std::atomic<std::uint64_t> blocks{0};
};
} // namespace cyphonyr::detail

namespace cyphonyr {
struct EngineImpl {
    // Game thread, first: the most aligned member (Quat inside, no padding).
    std::array<ListenerState, maxListeners> listeners{};
    AudioEngine* owner = nullptr;
    EngineConfig config;
    std::size_t channels = 2;
    CommandQueue<detail::Command> toAudio;
    CommandQueue<detail::Notification> toGame;
    CommandQueue<Telemetry> telemetryQueue;

    // ================= game thread =================
    double now = 0;
    std::uint64_t startCounter = 0;
    std::uint32_t parameterRampFrames = 960;
    std::vector<detail::GameSound> sounds;
    std::unordered_map<std::uint64_t, std::uint32_t> soundIndex;
    std::vector<std::uint32_t> freeSoundSlots;
    std::vector<detail::GameEmitter> emitters;
    std::vector<std::uint32_t> freeEmitters;
    GenerationalPool<PlayingTag> voicePool;
    std::vector<detail::GameVoice> voices;
    std::vector<std::uint32_t> denseVoices; // indices of alive voices
    std::vector<std::uint32_t> freeSlots;   // physical slots usable by the game side
    std::vector<detail::GameGroup> groups;
    std::unordered_map<std::uint64_t, std::uint32_t> groupIndex;
    std::vector<std::unique_ptr<detail::CompiledSnapshot>> snapshotTable;
    std::unordered_map<std::uint64_t, std::uint32_t> snapshotIndex;
    VoiceSelector selector;
    std::vector<float> scratchScores;
    std::vector<std::uint8_t> scratchAudible, scratchPhysical, scratchSelected;
    std::vector<ConcurrencyCandidate> scratchCandidates;
    std::vector<float> busGains; // dbToGain(config.mixer.buses[i].volumeDb), kept in step by setBusVolume
    Telemetry lastTelemetry;
    std::uint64_t promotions = 0, demotions = 0;
    // events
    ParameterSystem params;
    std::shared_ptr<const EventCatalog> catalog;
    std::unordered_map<std::uint64_t, CueState> cueStates;
    GenerationalPool<InstanceTag> instancePool;
    std::vector<detail::GameInstance> instances;
    std::vector<std::uint32_t> denseInstances;
    std::vector<ResolvedLeaf> scratchLeaves;
    // spatial / acoustics (game side)
    detail::DopplerModel doppler;
    cydsp::AcousticMedium air;
    IAcousticGeometryProvider* provider = nullptr;
    cydsp::AcousticPortalGraph portals;
    bool hasPortals = false;
    std::uint32_t acousticCursor = 0;
    double lastRoomQuery = -1e9;
    AcousticStats acousticStatsValue;
    std::vector<std::pair<float, std::uint32_t>> scratchNearest;
    std::vector<OcclusionQuery> scratchQueries;
    std::vector<OcclusionResult> scratchResults;
    std::vector<std::uint32_t> scratchQueryVoice;
    // physics audio (game side)
    std::unordered_map<std::uint64_t, PhysicsMaterialDesc> materials;
    std::vector<ImpactSoundRule> impactRules;
    std::vector<std::uint32_t> freeExciters;
    std::vector<detail::ExciterSetup> exciterSetups; // written by the game before exciterSetup
    double lastDt = 0;
    struct Slide {
        PlayingId voice;
        std::uint32_t exciter = detail::noSlot;
        float normalForce = 0, speed = 0; // kg.cm/s^2, cm/s
        bool rolling = false, dirty = false;
        double lastSeen = 0;
    };
    std::unordered_map<std::uint64_t, Slide> slides;
    std::unordered_map<std::uint64_t, double> lastImpact;
    PhysicsAudioStats physicsStats;
    // banks & streaming
    StreamManager streams; // game opens/closes, I/O thread fills, audio thread reads
    std::vector<detail::LoadedBank> banks;
    Status rebuildCatalog();
    // music
    std::vector<std::unique_ptr<detail::CompiledSegment>> segments;
    std::unordered_map<std::uint64_t, std::uint32_t> segmentIndex;
    MusicCallback musicCallback;

    // ================= audio thread =================
    detail::MixerGraph mixer;
    std::vector<detail::AudioVoice> audioVoices;
    std::vector<std::uint32_t> audioDense;
    std::vector<detail::VoiceSlot> slots;
    std::vector<const detail::SoundAsset*> audioSounds;
    cydsp::Oscillator<float> tone;
    cydsp::AudioBuffer<float> toneScratch;
    cydsp::TruePeakMeter<float> truePeak;
    cydsp::LevelMeter<float> level;
    float toneGain = 0, toneTarget = 0;
    std::uint64_t telemetryFrames = 0, telemetryPeriodFrames = 2400;
    std::uint64_t maxBlockNs = 0, lastBlockNs = 0;
    std::uint32_t audioPromotions = 0, audioDemotions = 0;
    detail::TelemetryCounters counters;
    detail::MusicPlayer music;
    detail::SpatialRenderer spatial;
    detail::ExciterPool exciters;
    std::array<std::uint32_t, 5> modeCounts{};
    std::uint32_t contactCount = 0;
    std::uint64_t clock = 0; // absolute frame of the current block start

    // ---- lifecycle ----
    Status initialize(const EngineConfig&);

    // ---- game thread helpers (GameThread.cpp) ----
    bool post(const detail::Command& c) noexcept {
        return toAudio.push(c);
    }
    void notify(const detail::Notification& n) noexcept {
        (void)toGame.push(n);
    }
    [[nodiscard]] detail::GameVoice* voiceFor(PlayingId) noexcept;
    [[nodiscard]] const detail::GameVoice* voiceFor(PlayingId) const noexcept;
    [[nodiscard]] detail::Geometry geometryFor(const EmitterState&) const noexcept;
    void refreshVoice(detail::GameVoice&) noexcept;
    PlayingId startVoice(const VoiceDesc&, Status&) noexcept;
    void stopVoiceInternal(std::uint32_t index, std::uint32_t fadeFrames) noexcept;
    void releaseVoice(std::uint32_t index) noexcept;
    void virtualize() noexcept;
    void sendParams(detail::GameVoice&, std::uint32_t index, bool force) noexcept;
    void processNotifications();
    // acoustics & physics (GameAcoustics.cpp)
    void updateAcoustics() noexcept;
    void updatePhysics() noexcept;
    [[nodiscard]] SpatialMode chooseMode(const detail::GameVoice&) const noexcept;
    PlayingId startContactVoice(const ImpactSoundRule&, const PhysicsMaterialDesc&, const ContactImpactEvent&,
                                bool sliding, std::uint32_t& exciter) noexcept;
    std::uint32_t pendingExciter = detail::noSlot; // consumed by the next startVoice
    // events (Events.cpp)
    [[nodiscard]] detail::GameInstance* instanceFor(InstanceId) noexcept;
    InstanceId createInstance(std::shared_ptr<const EventCatalog>, EmitterHandle) noexcept;
    Status playCueInto(detail::GameInstance&, std::uint32_t instanceIndex, const CueDesc&) noexcept;
    Status executeAction(const EventAction&, EmitterHandle, InstanceId&, const std::shared_ptr<const EventCatalog>&) noexcept;
    void updateInstances() noexcept;
    void releaseInstance(std::uint32_t index) noexcept;
    [[nodiscard]] CueContext contextFor(const detail::GameInstance&) const noexcept;
    [[nodiscard]] std::uint32_t framesFromMs(float ms) const noexcept {
        return ms <= 0 ? 0u : std::uint32_t(cyskalyr::min(cyskalyr::roundToI64(ms * 0.001 * config.sampleRate),
                                                          std::int64_t{0xffffffff}));
    }

    // ---- audio thread (AudioThread.cpp) ----
    void handle(const detail::Command&) noexcept;
    Status renderBlock(cydsp::AudioBlock<float> out, std::size_t offset, std::size_t n) noexcept;
    void renderVoices(std::size_t n) noexcept;
    void renderPhysical(detail::AudioVoice&, std::uint32_t index, std::size_t n) noexcept;
    void advanceVirtual(detail::AudioVoice&, std::size_t n) noexcept;
    void activateAudioVoice(std::uint32_t index) noexcept;
    void endAudioVoice(std::uint32_t index) noexcept;
    void releaseSlot(detail::AudioVoice&, std::uint32_t index) noexcept;
    void attachSlot(detail::AudioVoice&, std::uint32_t index, std::uint32_t slot,
                    std::uint32_t fadeFrames) noexcept;
    void publishTelemetry(cydsp::AudioBlock<float> master, std::size_t n) noexcept;
};
} // namespace cyphonyr
