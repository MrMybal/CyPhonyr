// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "mixer/MixerGraph.h"
#include "core/Trace.h"
#include "cyphonyr/core/Types.h"
#include <algorithm>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <new>
namespace cyphonyr {
MixerDesc MixerDesc::defaults() {
    MixerDesc m;
    m.buses.push_back({buses::master, {}, 0, BusEffect::limiter, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::sfx, buses::master, 0, BusEffect::none, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::music, buses::master, 0, BusEffect::none, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::dialogue, buses::master, 0, BusEffect::none, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::ambience, buses::master, 0, BusEffect::none, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::ui, buses::master, 0, BusEffect::none, 1.6f, 12, -1, {}});
    m.buses.push_back({buses::reverb, buses::master, 0, BusEffect::reverb, 1.6f, 12, -1, {}});
    m.buses[1].spatialHoa = true; // SFX
    m.buses[4].spatialHoa = true; // Ambience
    m.ducking.push_back(DuckingRule{});
    return m;
}

int MixerDesc::indexOf(BusId id) const noexcept {
    for (std::size_t i = 0; i < buses.size(); ++i)
        if (buses[i].id == id)
            return int(i);
    return -1;
}

Status MixerDesc::validate() const {
    if (buses.empty() || buses.size() > 256)
        return Status::invalid_argument;
    int roots = 0;
    for (std::size_t i = 0; i < buses.size(); ++i) {
        const auto& b = buses[i];
        if (!b.id.valid() || indexOf(b.id) != int(i))
            return Status::invalid_argument; // missing or duplicated id
        if (!b.parent.valid())
            ++roots;
        else if (indexOf(b.parent) < 0 || b.parent == b.id)
            return Status::invalid_argument;
        for (const auto& s : b.sends)
            if (indexOf(s.target) < 0 || s.target == b.id)
                return Status::invalid_argument;
    }
    if (roots != 1)
        return Status::invalid_argument;
    // Parent chains must terminate at the root (no cycle through parents).
    for (std::size_t i = 0; i < buses.size(); ++i) {
        int at = int(i);
        for (std::size_t steps = 0; at >= 0 && buses[std::size_t(at)].parent.valid(); ++steps) {
            if (steps > buses.size())
                return Status::invalid_argument;
            at = indexOf(buses[std::size_t(at)].parent);
        }
    }
    if (ducking.size() > maxDuckingRules)
        return Status::invalid_argument;
    for (const auto& d : ducking) {
        if (indexOf(d.sidechain) < 0 || indexOf(d.target) < 0 || d.sidechain == d.target ||
            !(d.depthDb >= 0) || !(d.rangeDb > 0) || !(d.attackMs > 0) || !(d.releaseMs > 0))
            return Status::invalid_argument;
        int count = 0;
        for (const auto& e : ducking)
            count += e.target == d.target;
        if (count != 1)
            return Status::unsupported; // one sidechain per target bus
    }
    return Status::ok;
}

float duckingGainDb(const DuckingRule& r, float envelopeDb) noexcept {
    const float t = cyskalyr::clamp((envelopeDb - r.thresholdDb) / r.rangeDb, 0.f, 1.f);
    return -r.depthDb * t;
}

namespace detail {
cydsp::Status BusRuntime::process(void* context, std::span<const cydsp::AudioBlock<const float>> in,
                                  std::span<cydsp::AudioBlock<float>> out) noexcept {
    auto& b = *static_cast<BusRuntime*>(context);
    const auto src = in[0];
    const auto dst = out[0];
    const std::size_t n = dst.frames(), channels = dst.channels();
    if (b.desc.effect == BusEffect::reverb) {
        if (auto s = b.reverb.process(src, dst); s != cydsp::Status::ok)
            return s;
    } else {
        for (std::size_t ch = 0; ch < channels; ++ch) {
            const auto a = src.channel(ch);
            auto z = dst.channel(ch);
            std::copy(a.begin(), a.end(), z.begin());
        }
    }
    if (b.lowpassEnabled) {
        const double nyquistSafe = b.owner->sampleRate() * .45;
        const double cutoff = b.lowpassHz > 0 ? cyskalyr::min(double(b.lowpassHz), nyquistSafe) : nyquistSafe;
        if (cutoff != b.lowpassApplied) {
            (void)b.lowpass.setParameters(cutoff, 0.70710678, cydsp::TptFilterMode::lowPass);
            b.lowpassApplied = float(cutoff);
        }
        if (auto s = b.lowpass.process(dst, dst); s != cydsp::Status::ok)
            return s;
    }
    if (b.duckRule >= 0 && in.size() > 1) {
        const auto& rule = b.owner->desc().ducking[std::size_t(b.duckRule)];
        auto env = b.envelope.block(n);
        if (auto s = b.detector.process(in[1], env); s != cydsp::Status::ok)
            return s;
        float level = 0;
        for (std::size_t ch = 0; ch < env.channels(); ++ch)
            level = cyskalyr::max(level, env.channel(ch)[n - 1]);
        // Fast peak detection decides the target; the gain itself is smoothed in dB with the
        // rule's attack (deeper) / release (shallower) time constants.
        const float target = duckingGainDb(rule, gainToDb(level));
        const float ms = target < b.duckDb ? rule.attackMs : rule.releaseMs;
        const float k = 1.f - cyskalyr::exp(-float(n) * 1000.f / (ms * float(b.owner->sampleRate())));
        b.duckDb += (target - b.duckDb) * k;
    }
    const float targetGain = dbToGain(b.volumeDb + b.snapshotDb + b.duckDb);
    const float start = b.appliedGain, delta = (targetGain - start) / float(n);
    for (std::size_t ch = 0; ch < channels; ++ch) {
        auto z = dst.channel(ch);
        for (std::size_t i = 0; i < n; ++i)
            z[i] *= start + delta * float(i + 1);
    }
    b.appliedGain = targetGain;
    if (b.desc.effect == BusEffect::limiter)
        if (auto s = b.limiter.process(dst, dst); s != cydsp::Status::ok)
            return s;
    return cydsp::Status::ok;
}

Status MixerGraph::prepare(const MixerDesc& desc, double sampleRate, std::size_t blockFrames,
                           std::size_t channels, std::size_t maxSnapshots) {
    if (auto s = desc.validate(); s != Status::ok)
        return s;
    desc_ = desc;
    sampleRate_ = sampleRate;
    blockFrames_ = blockFrames;
    channels_ = channels;
    const std::size_t count = desc.buses.size();
    const cydsp::ProcessSpec spec{sampleRate, blockFrames, channels};
    buses_.clear();
    buses_.reserve(count);
    reverb_ = -1;
    for (std::size_t i = 0; i < count; ++i) {
        auto b = std::make_unique<BusRuntime>();
        b->owner = this;
        b->index = int(i);
        b->desc = desc.buses[i];
        b->volumeDb = b->volumeTargetDb = b->desc.volumeDb;
        b->appliedGain = dbToGain(b->volumeDb);
        if (auto s = fromDsp(b->input.resize(channels, blockFrames)); s != Status::ok)
            return s;
        if (auto s = fromDsp(b->lowpass.prepare(spec)); s != Status::ok)
            return s;
        if (b->desc.effect == BusEffect::reverb) {
            if (channels > 8)
                return Status::unsupported;
            if (auto s = fromDsp(b->reverb.prepare(spec, cydsp::FdnConfig{16, 1, 250})); s != Status::ok)
                return s;
            cydsp::FdnParameters p;
            const double d = b->desc.reverbDecaySeconds;
            p.decaySeconds = {d * 1.25, d, d * .6};
            p.preDelayMs = b->desc.reverbPreDelayMs;
            p.wet = 1;
            p.dry = 0;
            (void)b->reverb.setParameters(p, 0);
            if (reverb_ < 0)
                reverb_ = int(i);
        }
        if (b->desc.effect == BusEffect::limiter) {
            if (auto s = fromDsp(b->limiter.prepare(spec, cydsp::DynamicsMode::limiter, 0)); s != Status::ok)
                return s;
            cydsp::DynamicsParameters p;
            p.thresholdDb = b->desc.limiterCeilingDb;
            p.ratio = 100;
            p.kneeDb = 0;
            p.attackMs = .5;
            p.releaseMs = 80;
            p.lookAheadMs = 0;
            if (auto s = fromDsp(b->limiter.setParameters(p)); s != Status::ok)
                return s;
        }
        if (!b->desc.parent.valid())
            root_ = int(i);
        buses_.push_back(std::move(b));
    }
    duckTargets_.assign(desc.ducking.size(), -1);
    for (std::size_t r = 0; r < desc.ducking.size(); ++r) {
        const auto& rule = desc.ducking[r];
        const int t = desc.indexOf(rule.target);
        duckTargets_[r] = t;
        auto& b = *buses_[std::size_t(t)];
        b.duckRule = int(r);
        if (auto s = fromDsp(b.detector.prepare(spec, cydsp::DetectorMode::peak)); s != Status::ok)
            return s;
        (void)b.detector.setTimes(1.0, 40.0); // detector only; gain ballistics use the rule
        if (auto s = fromDsp(b.envelope.resize(channels, blockFrames)); s != Status::ok)
            return s;
    }
    // ---- compile into a cydsp::MultiBusGraph ----
    extInputs_.assign(count, {});
    nodeInputs_.assign(count, {});
    nodeOutputs_.assign(count, {});
    std::vector<cydsp::DspNode<float>> nodes(count);
    std::vector<cydsp::DspConnection> connections;
    for (std::size_t i = 0; i < count; ++i) {
        const auto id = std::uint32_t(i + 1);
        extInputs_[i] = {std::uint32_t(i), channels};
        nodeInputs_[i] = {cydsp::DspBus{0, channels}, cydsp::DspBus{1, channels}};
        nodeOutputs_[i] = {0, channels};
        auto& n = nodes[i];
        n.id = id;
        n.context = buses_[i].get();
        n.process = &BusRuntime::process;
        n.inputs = std::span<const cydsp::DspBus>(nodeInputs_[i].data(), buses_[i]->duckRule >= 0 ? 2 : 1);
        n.outputs = std::span<const cydsp::DspBus>(&nodeOutputs_[i], 1);
        connections.push_back({cydsp::graphInputNode, std::uint32_t(i), id, 0, 1});
        const auto& b = desc.buses[i];
        if (b.parent.valid())
            connections.push_back({id, 0, std::uint32_t(desc.indexOf(b.parent) + 1), 0, 1});
        else
            connections.push_back({id, 0, cydsp::graphOutputNode, 0, 1});
        for (const auto& s : b.sends)
            connections.push_back({id, 0, std::uint32_t(desc.indexOf(s.target) + 1), 0, dbToGain(s.gainDb)});
    }
    for (const auto& rule : desc.ducking)
        connections.push_back({std::uint32_t(desc.indexOf(rule.sidechain) + 1), 0,
                               std::uint32_t(desc.indexOf(rule.target) + 1), 1, 1});
    extOutput_ = {0, channels};
    if (auto s = graph_.prepare(spec, extInputs_, std::span<const cydsp::DspBus>(&extOutput_, 1), nodes,
                                connections);
        s != cydsp::Status::ok)
        return s == cydsp::Status::invalid_argument ? Status::invalid_argument : fromDsp(s);
    if (graph_.timing().latencyFrames != 0)
        return Status::unsupported;
    inViews_.assign(count, {});
    snapshots_.assign(maxSnapshots, nullptr);
    active_.assign(maxSnapshots, {});
    activeCount_ = 0;
    retiring_.assign(maxSnapshots, 0);
    released_.assign(maxSnapshots, 0);
    releasedCount_ = 0;
    frames_ = 0;
    return Status::ok;
}

void MixerGraph::beginBlock(std::size_t frames) noexcept {
    frames_ = frames;
    for (auto& b : buses_) {
        auto blk = b->input.block(frames);
        for (std::size_t ch = 0; ch < channels_; ++ch) {
            auto z = blk.channel(ch);
            std::fill(z.begin(), z.end(), 0.f);
        }
    }
}

void MixerGraph::setVolume(int bus, float db, std::uint32_t rampFrames) noexcept {
    if (bus < 0 || std::size_t(bus) >= buses_.size())
        return;
    auto& b = *buses_[std::size_t(bus)];
    b.volumeTargetDb = cyskalyr::max(db, -144.f);
    if (rampFrames == 0) {
        b.volumeDb = b.volumeTargetDb;
        b.volumeRemaining = 0;
    } else {
        b.volumeStepDb = (b.volumeTargetDb - b.volumeDb) / float(rampFrames);
        b.volumeRemaining = rampFrames;
    }
}

void MixerGraph::registerSnapshot(std::uint32_t slot, const CompiledSnapshot* s) noexcept {
    if (slot >= snapshots_.size())
        return;
    snapshots_[slot] = s;
    if (s)
        for (std::size_t i = 0; i < buses_.size() && i < s->lowpassHz.size(); ++i)
            if (s->lowpassHz[i] > 0)
                buses_[i]->lowpassEnabled = true;
}

void MixerGraph::pushSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept {
    if (slot >= snapshots_.size() || !snapshots_[slot] || retiring_[slot])
        return;
    ActiveSnapshot* a = nullptr;
    for (std::size_t i = 0; i < activeCount_; ++i)
        if (active_[i].slot == slot)
            a = &active_[i];
    if (!a) {
        if (activeCount_ >= active_.size())
            return;
        a = &active_[activeCount_++];
        *a = {slot, 0, 0, 0};
    }
    a->target = 1;
    a->step = fadeFrames ? (1.f - a->weight) / float(fadeFrames) : 1.f;
    if (!fadeFrames)
        a->weight = 1;
}

void MixerGraph::popSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept {
    for (std::size_t i = 0; i < activeCount_; ++i)
        if (active_[i].slot == slot) {
            auto& a = active_[i];
            a.target = 0;
            a.step = fadeFrames ? a.weight / float(fadeFrames) : 1.f;
            if (!fadeFrames)
                a.weight = 0;
        }
}

void MixerGraph::retireSnapshot(std::uint32_t slot, std::uint32_t fadeFrames) noexcept {
    if (slot >= snapshots_.size())
        return;
    for (std::size_t i = 0; i < activeCount_; ++i)
        if (active_[i].slot == slot) {
            retiring_[slot] = 1;
            popSnapshot(slot, fadeFrames);
            return;
        }
    snapshots_[slot] = nullptr; // not active: released at once
    if (releasedCount_ < released_.size())
        released_[releasedCount_++] = slot;
}

bool MixerGraph::takeReleased(std::uint32_t& slot) noexcept {
    if (!releasedCount_)
        return false;
    slot = released_[--releasedCount_];
    return true;
}

float MixerGraph::snapshotWeight(std::uint32_t slot) const noexcept {
    for (std::size_t i = 0; i < activeCount_; ++i)
        if (active_[i].slot == slot)
            return active_[i].weight;
    return 0;
}

void MixerGraph::advanceSnapshots(std::size_t frames) noexcept {
    for (std::size_t i = 0; i < activeCount_;) {
        auto& a = active_[i];
        const float move = a.step * float(frames);
        if (a.weight < a.target)
            a.weight = cyskalyr::min(a.target, a.weight + move);
        else if (a.weight > a.target)
            a.weight = cyskalyr::max(a.target, a.weight - move);
        if (a.target == 0 && a.weight <= 0) {
            if (retiring_[a.slot]) {
                retiring_[a.slot] = 0;
                snapshots_[a.slot] = nullptr;
                if (releasedCount_ < released_.size())
                    released_[releasedCount_++] = a.slot;
            }
            active_[i] = active_[--activeCount_];
            continue;
        }
        ++i;
    }
    const float logOpen = cyskalyr::log(float(sampleRate_ * .45));
    for (std::size_t bi = 0; bi < buses_.size(); ++bi) {
        auto& b = *buses_[bi];
        float db = 0, logCut = logOpen;
        for (std::size_t i = 0; i < activeCount_; ++i) {
            const auto* s = snapshots_[active_[i].slot];
            const float w = active_[i].weight;
            db += w * s->volumeDb[bi];
            if (s->lowpassHz[bi] > 0) {
                const float lc = logOpen + w * (cyskalyr::log(s->lowpassHz[bi]) - logOpen);
                logCut = cyskalyr::min(logCut, lc);
            }
        }
        b.snapshotDb = db;
        b.lowpassHz = cyskalyr::exp(logCut);
        if (b.volumeRemaining) {
            const auto steps = std::min<std::uint32_t>(b.volumeRemaining, std::uint32_t(frames));
            b.volumeDb += b.volumeStepDb * float(steps);
            b.volumeRemaining -= steps;
            if (!b.volumeRemaining)
                b.volumeDb = b.volumeTargetDb;
        }
    }
}

Status MixerGraph::process(cydsp::AudioBlock<float> out) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.mix");
    const std::size_t n = frames_;
    if (out.frames() != n || out.channels() != channels_)
        return Status::invalid_argument;
    advanceSnapshots(n);
    for (std::size_t i = 0; i < buses_.size(); ++i)
        inViews_[i] = buses_[i]->input.block(n);
    cydsp::AudioBlock<float> outs[1] = {out};
    return fromDsp(graph_.process(inViews_, outs));
}

void MixerGraph::setReverb(const cydsp::FdnParameters& p, std::uint32_t rampFrames) noexcept {
    if (reverb_ >= 0)
        (void)buses_[std::size_t(reverb_)]->reverb.setParameters(p, rampFrames);
}

float MixerGraph::duckDb(std::size_t rule) const noexcept {
    if (rule >= duckTargets_.size())
        return 0;
    return buses_[std::size_t(duckTargets_[rule])]->duckDb;
}
float MixerGraph::limiterReductionDb() const noexcept {
    const auto& b = *buses_[std::size_t(root_)];
    return b.desc.effect == BusEffect::limiter ? float(b.limiter.gainReductionDb()) : 0.f;
}
} // namespace detail
} // namespace cyphonyr
