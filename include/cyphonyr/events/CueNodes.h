// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/events/ParameterSystem.h"
#include "cyphonyr/voices/VoicePool.h"
#include <cysokl/types/Random.h>
#include <cstdint>
#include <vector>
namespace cyphonyr {
enum class CueNodeType : std::uint8_t {
    wave,       // RAM or streamed sound
    random,     // weighted pick with anti-repetition history
    sequence,   // next child on every trigger
    switchNode, // child chosen by a Switch group value (per emitter, global fallback)
    blend,      // every child plays; gains crossfade with an RTPC (e.g. engine_rpm)
    layer,      // every child plays
    procedural, // synthetic generator (no asset)
};
enum class CueTarget : std::uint8_t { volumeDb, pitchSemitones, lowpassHz, reverbSendDb };
// Continuous modulation: RTPC -> curve -> target. Re-evaluated every update() for every
// voice below the node that owns it.
struct ParameterBinding {
    RtpcId rtpc;
    CueTarget target = CueTarget::volumeDb;
    RtpcCurve curve; // x = RTPC value, y = dB / semitones / Hz
};
// Blend child activation over the RTPC axis: fade in [start, fullStart], full
// [fullStart, fullEnd], fade out [fullEnd, end]; equal-power crossfade shapes.
struct BlendRange {
    float start = 0, fullStart = 0, fullEnd = 1, end = 1;
};
inline constexpr std::uint32_t noCueNode = 0xffffffffu;
struct CueNode {
    CueNodeType type = CueNodeType::wave;
    float volumeDb = 0, pitchSemitones = 0;
    float volumeRandomDb = 0, pitchRandomSemitones = 0; // +/- uniform variation per trigger
    std::vector<std::uint32_t> children;                // indices into CueDesc::nodes
    // wave / procedural
    SoundId sound;
    ProceduralDesc procedural;
    // random
    std::vector<float> weights;   // parallel to children (empty = uniform)
    std::uint32_t avoidRepeat = 1; // never pick one of the last N picks (clamped to count-1)
    // sequence
    bool sequenceLoop = true;
    // switch
    SwitchGroupId switchGroup;
    std::vector<SwitchValueId> switchValues; // parallel to children
    std::uint32_t defaultChild = noCueNode;  // child position used when no value matches
    // blend
    RtpcId blendRtpc;
    std::vector<BlendRange> blendRanges; // parallel to children
    // modulation
    std::vector<ParameterBinding> bindings;
};
// A cue graph: flat, cache-friendly node array (children by index, root first by default).
struct CueDesc {
    CueId id;
    std::vector<CueNode> nodes;
    std::uint32_t root = 0;
    BusId bus{"SFX"};
    std::uint8_t priority = 128;
    ConcurrencyGroupId group;
    Attenuation attenuation;
    float reverbSendDb = -144;
    float fadeInMs = 0;
    bool spatial = true; // uses the event emitter when one is given
    [[nodiscard]] Status validate() const;
};

// Convenience builder producing CueDesc node arrays.
class CueBuilder {
  public:
    explicit CueBuilder(CueId id) {
        desc_.id = id;
    }
    std::uint32_t wave(SoundId s, float volumeDb = 0, float pitch = 0);
    std::uint32_t procedural(ProceduralDesc p, float volumeDb = 0);
    std::uint32_t random(std::vector<std::uint32_t> children, std::uint32_t avoidRepeat = 1,
                         std::vector<float> weights = {});
    std::uint32_t sequence(std::vector<std::uint32_t> children, bool loop = true);
    std::uint32_t switchOn(SwitchGroupId, std::vector<SwitchValueId>, std::vector<std::uint32_t> children,
                           std::uint32_t defaultChild = noCueNode);
    std::uint32_t blend(RtpcId, std::vector<BlendRange>, std::vector<std::uint32_t> children);
    std::uint32_t layer(std::vector<std::uint32_t> children);
    CueNode& node(std::uint32_t i) {
        return desc_.nodes[i];
    }
    CueBuilder& root(std::uint32_t r) {
        desc_.root = r;
        return *this;
    }
    CueDesc& desc() {
        return desc_;
    }
    [[nodiscard]] CueDesc build() const {
        return desc_;
    }

  private:
    std::uint32_t add(CueNode n);
    CueDesc desc_;
};

// ------------------------------------------------------------------ evaluation
struct RtpcOverride {
    RtpcId rtpc;
    float value = 0;
};
struct CueContext {
    const ParameterSystem* parameters = nullptr;
    EmitterHandle emitter;
    std::span<const RtpcOverride> instanceRtpcs; // highest precedence
    [[nodiscard]] float rtpc(RtpcId) const noexcept;
};
// One voice produced by a cue trigger: the leaf and the path from the root (for the
// continuous blend/binding re-evaluation).
inline constexpr std::size_t maxCueDepth = 16;
struct ResolvedLeaf {
    std::uint32_t node = noCueNode;
    std::uint32_t depth = 0;
    std::uint32_t path[maxCueDepth]{}; // node indices root..leaf
    float staticVolumeDb = 0;          // node volumes + random variations (fixed per trigger)
    float staticPitch = 0;
};
struct LeafModulation {
    float gain = 1;          // linear, blend crossfade and dB bindings included
    float pitchSemitones = 0;
    float lowpassHz = 0;     // 0 = none
    float reverbSendDb = 0;  // additive offset
};
// Per-cue runtime state (random histories, sequence positions, deterministic RNG).
class CueState {
  public:
    [[nodiscard]] Status prepare(const CueDesc&, std::uint64_t seed);
    // Trigger: walks the graph and appends the leaves to play.
    [[nodiscard]] Status resolve(const CueDesc&, const CueContext&, std::vector<ResolvedLeaf>& out);
    // Continuous modulation of a leaf (blend weights, RTPC bindings) for the current context.
    [[nodiscard]] static LeafModulation evaluate(const CueDesc&, const ResolvedLeaf&, const CueContext&) noexcept;
    [[nodiscard]] static float blendWeight(const BlendRange&, float x) noexcept;

  private:
    Status walk(const CueDesc&, const CueContext&, std::uint32_t node, ResolvedLeaf path,
                std::vector<ResolvedLeaf>& out, std::uint32_t guard);
    float uniform() noexcept;
    struct NodeState {
        std::vector<std::uint32_t> history; // last picks (child positions)
        std::uint32_t sequence = 0;
    };
    std::vector<NodeState> nodes_;
    cysokl::Pcg32 rng_; // reproducible picks (same sequence on every platform)
};
} // namespace cyphonyr
