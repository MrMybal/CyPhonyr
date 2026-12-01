// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/events/CueNodes.h"
#include "cyphonyr/events/EventRegistry.h"
#include <cyskalyr/core/Math.h>
#include <cyskalyr/random/Distributions.h>
#include <algorithm>
#include <new>
#include <cyskalyr/core/Constants.h>
namespace cyphonyr {
namespace {
Status checkAcyclic(const CueDesc& d, std::uint32_t node, std::uint32_t depth) {
    if (depth >= maxCueDepth)
        return Status::invalid_argument;
    for (auto c : d.nodes[node].children)
        if (auto s = checkAcyclic(d, c, depth + 1); s != Status::ok)
            return s;
    return Status::ok;
}
} // namespace

Status CueDesc::validate() const {
    if (!id.valid() || nodes.empty() || root >= nodes.size())
        return Status::invalid_argument;
    for (const auto& n : nodes) {
        for (auto c : n.children)
            if (c >= nodes.size())
                return Status::invalid_argument;
        const auto count = n.children.size();
        switch (n.type) {
        case CueNodeType::wave:
            if (!n.sound.valid() || count)
                return Status::invalid_argument;
            break;
        case CueNodeType::procedural:
            if (n.procedural.kind == ProceduralKind::none || count)
                return Status::invalid_argument;
            break;
        case CueNodeType::random:
            if (!count || (!n.weights.empty() && n.weights.size() != count))
                return Status::invalid_argument;
            for (float w : n.weights)
                if (!(w >= 0))
                    return Status::invalid_argument;
            break;
        case CueNodeType::sequence:
        case CueNodeType::layer:
            if (!count)
                return Status::invalid_argument;
            break;
        case CueNodeType::switchNode:
            if (!count || n.switchValues.size() != count || !n.switchGroup.valid() ||
                (n.defaultChild != noCueNode && n.defaultChild >= count))
                return Status::invalid_argument;
            break;
        case CueNodeType::blend:
            if (!count || n.blendRanges.size() != count || !n.blendRtpc.valid())
                return Status::invalid_argument;
            for (const auto& r : n.blendRanges)
                if (!(r.start <= r.fullStart && r.fullStart <= r.fullEnd && r.fullEnd <= r.end))
                    return Status::invalid_argument;
            break;
        }
        for (const auto& b : n.bindings)
            if (!b.rtpc.valid() || b.curve.validate() != Status::ok)
                return Status::invalid_argument;
    }
    return checkAcyclic(*this, root, 0);
}

std::uint32_t CueBuilder::add(CueNode n) {
    desc_.nodes.push_back(std::move(n));
    return std::uint32_t(desc_.nodes.size() - 1);
}
std::uint32_t CueBuilder::wave(SoundId s, float volumeDb, float pitch) {
    CueNode n;
    n.type = CueNodeType::wave;
    n.sound = s;
    n.volumeDb = volumeDb;
    n.pitchSemitones = pitch;
    return add(std::move(n));
}
std::uint32_t CueBuilder::procedural(ProceduralDesc p, float volumeDb) {
    CueNode n;
    n.type = CueNodeType::procedural;
    n.procedural = p;
    n.volumeDb = volumeDb;
    return add(std::move(n));
}
std::uint32_t CueBuilder::random(std::vector<std::uint32_t> children, std::uint32_t avoidRepeat,
                                 std::vector<float> weights) {
    CueNode n;
    n.type = CueNodeType::random;
    n.children = std::move(children);
    n.avoidRepeat = avoidRepeat;
    n.weights = std::move(weights);
    return add(std::move(n));
}
std::uint32_t CueBuilder::sequence(std::vector<std::uint32_t> children, bool loop) {
    CueNode n;
    n.type = CueNodeType::sequence;
    n.children = std::move(children);
    n.sequenceLoop = loop;
    return add(std::move(n));
}
std::uint32_t CueBuilder::switchOn(SwitchGroupId g, std::vector<SwitchValueId> values,
                                   std::vector<std::uint32_t> children, std::uint32_t defaultChild) {
    CueNode n;
    n.type = CueNodeType::switchNode;
    n.switchGroup = g;
    n.switchValues = std::move(values);
    n.children = std::move(children);
    n.defaultChild = defaultChild;
    return add(std::move(n));
}
std::uint32_t CueBuilder::blend(RtpcId r, std::vector<BlendRange> ranges, std::vector<std::uint32_t> children) {
    CueNode n;
    n.type = CueNodeType::blend;
    n.blendRtpc = r;
    n.blendRanges = std::move(ranges);
    n.children = std::move(children);
    return add(std::move(n));
}
std::uint32_t CueBuilder::layer(std::vector<std::uint32_t> children) {
    CueNode n;
    n.type = CueNodeType::layer;
    n.children = std::move(children);
    return add(std::move(n));
}

float CueContext::rtpc(RtpcId id) const noexcept {
    for (const auto& o : instanceRtpcs)
        if (o.rtpc == id)
            return o.value;
    return parameters ? parameters->value(id, emitter) : 0.f;
}

Status CueState::prepare(const CueDesc& d, std::uint64_t seed) {
    try {
        nodes_.assign(d.nodes.size(), {});
        for (std::size_t i = 0; i < d.nodes.size(); ++i)
            nodes_[i].history.reserve(d.nodes[i].children.size());
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    rng_.reseed(seed ^ d.id.value);
    return Status::ok;
}

float CueState::uniform() noexcept {
    return cyskalyr::uniform01<float>(rng_);
}

Status CueState::resolve(const CueDesc& d, const CueContext& ctx, std::vector<ResolvedLeaf>& out) {
    if (nodes_.size() != d.nodes.size())
        if (auto s = prepare(d, rng_.nextU64()); s != Status::ok)
            return s;
    return walk(d, ctx, d.root, ResolvedLeaf{}, out, 0);
}

Status CueState::walk(const CueDesc& d, const CueContext& ctx, std::uint32_t index, ResolvedLeaf path,
                      std::vector<ResolvedLeaf>& out, std::uint32_t guard) {
    if (guard >= maxCueDepth || path.depth >= maxCueDepth)
        return Status::invalid_argument;
    const auto& n = d.nodes[index];
    auto& st = nodes_[index];
    path.path[path.depth++] = index;
    path.staticVolumeDb += n.volumeDb + (n.volumeRandomDb > 0 ? (uniform() * 2 - 1) * n.volumeRandomDb : 0.f);
    path.staticPitch += n.pitchSemitones +
                        (n.pitchRandomSemitones > 0 ? (uniform() * 2 - 1) * n.pitchRandomSemitones : 0.f);
    const auto count = std::uint32_t(n.children.size());
    switch (n.type) {
    case CueNodeType::wave:
    case CueNodeType::procedural:
        path.node = index;
        out.push_back(path);
        return Status::ok;
    case CueNodeType::random: {
        const std::uint32_t avoid = std::min<std::uint32_t>(n.avoidRepeat, count - 1);
        while (st.history.size() > avoid)
            st.history.erase(st.history.begin());
        auto excluded = [&](std::uint32_t j) {
            return std::find(st.history.begin(), st.history.end(), j) != st.history.end();
        };
        float total = 0;
        for (std::uint32_t j = 0; j < count; ++j)
            if (!excluded(j))
                total += n.weights.empty() ? 1.f : n.weights[j];
        std::uint32_t pick = count;
        if (total > 0) {
            float r = uniform() * total;
            for (std::uint32_t j = 0; j < count; ++j) {
                if (excluded(j))
                    continue;
                const float w = n.weights.empty() ? 1.f : n.weights[j];
                pick = j;
                if (r < w)
                    break;
                r -= w;
            }
        } else {
            pick = 0;
        }
        if (avoid) {
            st.history.push_back(pick);
            if (st.history.size() > avoid)
                st.history.erase(st.history.begin());
        }
        return walk(d, ctx, n.children[pick], path, out, guard + 1);
    }
    case CueNodeType::sequence: {
        std::uint32_t pos = st.sequence;
        if (pos >= count)
            pos = n.sequenceLoop ? pos % count : count - 1;
        st.sequence = n.sequenceLoop ? (pos + 1) % count : std::min(pos + 1, count);
        return walk(d, ctx, n.children[pos], path, out, guard + 1);
    }
    case CueNodeType::switchNode: {
        const auto value = ctx.parameters ? ctx.parameters->switchValue(n.switchGroup, ctx.emitter) : SwitchValueId{};
        for (std::uint32_t j = 0; j < count; ++j)
            if (n.switchValues[j] == value)
                return walk(d, ctx, n.children[j], path, out, guard + 1);
        if (n.defaultChild != noCueNode)
            return walk(d, ctx, n.children[n.defaultChild], path, out, guard + 1);
        return Status::ok;
    }
    case CueNodeType::blend:
    case CueNodeType::layer:
        for (auto c : n.children)
            if (auto s = walk(d, ctx, c, path, out, guard + 1); s != Status::ok)
                return s;
        return Status::ok;
    }
    return Status::ok;
}

float CueState::blendWeight(const BlendRange& r, float x) noexcept {
    constexpr float halfPi = cyskalyr::kHalfPi;
    if (x < r.start || x > r.end)
        return 0;
    if (x < r.fullStart)
        return cyskalyr::sin(halfPi * (x - r.start) / (r.fullStart - r.start));
    if (x > r.fullEnd)
        return cyskalyr::sin(halfPi * (r.end - x) / (r.end - r.fullEnd));
    return 1;
}

LeafModulation CueState::evaluate(const CueDesc& d, const ResolvedLeaf& leaf, const CueContext& ctx) noexcept {
    LeafModulation m;
    float db = 0;
    for (std::uint32_t k = 0; k < leaf.depth; ++k) {
        const auto& n = d.nodes[leaf.path[k]];
        for (const auto& b : n.bindings) {
            const float y = b.curve.evaluate(ctx.rtpc(b.rtpc));
            switch (b.target) {
            case CueTarget::volumeDb:
                db += y;
                break;
            case CueTarget::pitchSemitones:
                m.pitchSemitones += y;
                break;
            case CueTarget::lowpassHz:
                if (y > 0)
                    m.lowpassHz = m.lowpassHz > 0 ? cyskalyr::min(m.lowpassHz, y) : y;
                break;
            case CueTarget::reverbSendDb:
                m.reverbSendDb += y;
                break;
            }
        }
        if (n.type == CueNodeType::blend && k + 1 < leaf.depth) {
            const auto child = leaf.path[k + 1];
            const float x = ctx.rtpc(n.blendRtpc);
            for (std::size_t j = 0; j < n.children.size(); ++j)
                if (n.children[j] == child) {
                    m.gain *= blendWeight(n.blendRanges[j], x);
                    break;
                }
        }
    }
    m.gain *= dbToGain(db);
    return m;
}

// ------------------------------------------------------------------ registry
const CueDesc* EventCatalog::cue(CueId id) const noexcept {
    const auto it = cueIndex_.find(id.value);
    return it == cueIndex_.end() ? nullptr : &cues_[it->second];
}
const EventDesc* EventCatalog::event(EventId id) const noexcept {
    const auto it = eventIndex_.find(id.value);
    return it == eventIndex_.end() ? nullptr : &events_[it->second];
}
Status EventRegistry::addCue(CueDesc c) {
    if (auto s = c.validate(); s != Status::ok)
        return s;
    for (const auto& e : cues_)
        if (e.id == c.id)
            return Status::rejected;
    cues_.push_back(std::move(c));
    return Status::ok;
}
Status EventRegistry::addEvent(EventDesc e) {
    if (!e.id.valid())
        return Status::invalid_argument;
    for (const auto& o : events_)
        if (o.id == e.id)
            return Status::rejected;
    events_.push_back(std::move(e));
    return Status::ok;
}
Status EventRegistry::addPlayEvent(EventId id, CueId cue) {
    EventDesc e;
    e.id = id;
    EventAction a;
    a.type = ActionType::playCue;
    a.cue = cue;
    e.actions.push_back(a);
    return addEvent(std::move(e));
}
Status EventRegistry::build(std::shared_ptr<const EventCatalog>& out) const {
    try {
        auto c = std::make_shared<EventCatalog>();
        c->cues_ = cues_;
        c->events_ = events_;
        for (std::size_t i = 0; i < c->cues_.size(); ++i)
            c->cueIndex_.emplace(c->cues_[i].id.value, i);
        for (std::size_t i = 0; i < c->events_.size(); ++i) {
            c->eventIndex_.emplace(c->events_[i].id.value, i);
            for (const auto& a : c->events_[i].actions)
                if ((a.type == ActionType::playCue || a.type == ActionType::stopCue) && !c->cue(a.cue))
                    return Status::not_found;
        }
        out = std::move(c);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}
} // namespace cyphonyr
