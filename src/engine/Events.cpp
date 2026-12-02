// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Game thread: events, cue graph instances, parameters and interactive-music control.
#include "engine/EngineImpl.h"
#include "core/Trace.h"
#include <algorithm>
#include <new>
namespace cyphonyr {
using namespace detail;

// ------------------------------------------------------------------ instances
GameInstance* EngineImpl::instanceFor(InstanceId id) noexcept {
    if (!instancePool.contains(id))
        return nullptr;
    auto& i = instances[id.index];
    return i.alive && i.generation == id.generation ? &i : nullptr;
}

CueContext EngineImpl::contextFor(const GameInstance& i) const noexcept {
    CueContext c;
    c.parameters = &params;
    c.emitter = i.emitter;
    c.instanceRtpcs = std::span<const RtpcOverride>(i.rtpcs.data(), i.rtpcCount);
    return c;
}

InstanceId EngineImpl::createInstance(std::shared_ptr<const EventCatalog> cat, EmitterHandle emitter) noexcept {
    const auto h = instancePool.allocate();
    if (!h.valid())
        return {};
    auto& i = instances[h.index];
    i.alive = true;
    i.stopping = false;
    i.generation = h.generation;
    i.catalog = std::move(cat);
    i.emitter = emitter;
    i.voices.clear();
    i.rtpcCount = 0;
    i.denseIndex = std::uint32_t(denseInstances.size());
    denseInstances.push_back(h.index);
    return h;
}

void EngineImpl::releaseInstance(std::uint32_t index) noexcept {
    auto& i = instances[index];
    if (!i.alive)
        return;
    const auto at = i.denseIndex;
    const auto last = denseInstances.back();
    denseInstances[at] = last;
    instances[last].denseIndex = at;
    denseInstances.pop_back();
    i.alive = false;
    i.catalog.reset();
    i.voices.clear();
    (void)instancePool.release({index, i.generation});
}

Status EngineImpl::playCueInto(GameInstance& inst, std::uint32_t instanceIndex, const CueDesc& cue) noexcept {
    try {
        auto [it, inserted] = cueStates.try_emplace(cue.id.value);
        if (inserted)
            if (auto s = it->second.prepare(cue, config.randomSeed); s != Status::ok)
                return s;
        const auto ctx = contextFor(inst);
        scratchLeaves.clear();
        if (auto s = it->second.resolve(cue, ctx, scratchLeaves); s != Status::ok)
            return s;
        Status last = Status::ok;
        for (const auto& leaf : scratchLeaves) {
            const auto& node = cue.nodes[leaf.node];
            const auto mod = CueState::evaluate(cue, leaf, ctx);
            VoiceDesc d;
            if (node.type == CueNodeType::wave)
                d.sound = node.sound;
            else
                d.procedural = node.procedural;
            d.bus = cue.bus;
            d.emitter = cue.spatial ? inst.emitter : EmitterHandle{};
            d.gainDb = leaf.staticVolumeDb + gainToDb(mod.gain);
            d.pitchSemitones = leaf.staticPitch + mod.pitchSemitones;
            d.priority = cue.priority;
            d.group = cue.group;
            d.attenuation = cue.attenuation;
            d.reverbSendDb = cue.reverbSendDb + mod.reverbSendDb;
            d.fadeInMs = cue.fadeInMs;
            Status s;
            const auto id = startVoice(d, s);
            if (s != Status::ok) {
                last = s;
                continue;
            }
            auto& v = voices[id.index];
            v.instance = instanceIndex;
            v.baseGain = dbToGain(leaf.staticVolumeDb) * mod.gain;
            v.lowpassHz = mod.lowpassHz;
            inst.voices.push_back({id, &cue, leaf});
        }
        return last;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

void EngineImpl::updateInstances() noexcept {
    CYPHONYR_TRACE_SCOPE("Events.modulate");
    for (std::size_t k = 0; k < denseInstances.size();) {
        const auto index = denseInstances[k];
        auto& inst = instances[index];
        std::uint32_t alive = 0;
        const auto ctx = contextFor(inst);
        for (const auto& iv : inst.voices) {
            auto* v = voiceFor(iv.voice);
            if (!v)
                continue;
            ++alive;
            if (v->stopping)
                continue;
            const auto mod = CueState::evaluate(*iv.cue, iv.leaf, ctx);
            v->baseGain = dbToGain(iv.leaf.staticVolumeDb) * mod.gain;
            v->pitchRatio = cyskalyr::exp2((iv.leaf.staticPitch + mod.pitchSemitones) / 12.f);
            v->lowpassHz = mod.lowpassHz;
            v->sendDb = iv.cue->reverbSendDb + mod.reverbSendDb;
        }
        if (!alive) {
            releaseInstance(index);
            continue;
        }
        ++k;
    }
}

Status EngineImpl::executeAction(const EventAction& a, EmitterHandle emitter, InstanceId& inst,
                                 const std::shared_ptr<const EventCatalog>& cat) noexcept {
    switch (a.type) {
    case ActionType::playCue: {
        const auto* cue = cat->cue(a.cue);
        if (!cue)
            return Status::not_found;
        if (!inst.valid())
            inst = createInstance(cat, emitter);
        auto* i = instanceFor(inst);
        if (!i)
            return Status::capacity_exceeded;
        return playCueInto(*i, inst.index, *cue);
    }
    case ActionType::stopCue: {
        const auto frames = framesFromMs(a.fadeMs);
        for (auto idx : denseInstances) {
            auto& i = instances[idx];
            if (emitter.valid() && i.emitter != emitter)
                continue;
            for (const auto& iv : i.voices)
                if (iv.cue->id == a.cue && voiceFor(iv.voice))
                    stopVoiceInternal(iv.voice.index, frames);
        }
        return Status::ok;
    }
    case ActionType::setSwitch:
        return params.setSwitch(a.group, a.value, emitter);
    case ActionType::setState:
        return params.setState(a.group, a.value);
    case ActionType::setRtpc:
        return params.setGlobal(a.rtpc, a.number);
    case ActionType::pushSnapshot:
        return owner->pushSnapshot(a.snapshot, a.fadeMs);
    case ActionType::popSnapshot:
        return owner->popSnapshot(a.snapshot, a.fadeMs);
    case ActionType::setBusVolume:
        return owner->setBusVolume(a.bus, a.number, a.fadeMs);
    case ActionType::playMusic:
        return owner->playMusic(a.segment, a.sync, a.fadeMs);
    case ActionType::transitionMusic:
        return owner->transitionMusic({a.segment, a.sync, a.fadeMs, 0});
    case ActionType::triggerStinger:
        return owner->triggerStinger({a.sound, a.sync, a.number});
    case ActionType::setStemVolume:
        return owner->setMusicStemVolume(a.stem, a.number, a.fadeMs);
    case ActionType::stopMusic:
        return owner->stopMusic(a.fadeMs);
    }
    return Status::invalid_argument;
}

// ------------------------------------------------------------------ public API
ParameterSystem& AudioEngine::parameters() noexcept {
    static ParameterSystem detached;
    return impl_ ? impl_->params : detached;
}
Status AudioEngine::defineRtpc(const RtpcDesc& d) {
    return impl_ ? impl_->params.defineRtpc(d) : Status::not_initialized;
}
Status AudioEngine::setRtpc(RtpcId id, float v, EmitterHandle scope) {
    if (!impl_)
        return Status::not_initialized;
    return scope.valid() ? impl_->params.setForEmitter(scope, id, v) : impl_->params.setGlobal(id, v);
}
Status AudioEngine::defineSwitchGroup(const SwitchGroupDesc& d) {
    return impl_ ? impl_->params.defineSwitchGroup(d) : Status::not_initialized;
}
Status AudioEngine::setSwitch(SwitchGroupId g, SwitchValueId v, EmitterHandle scope) {
    return impl_ ? impl_->params.setSwitch(g, v, scope) : Status::not_initialized;
}
Status AudioEngine::setState(SwitchGroupId g, SwitchValueId v) {
    return impl_ ? impl_->params.setState(g, v) : Status::not_initialized;
}

Status AudioEngine::setCatalog(std::shared_ptr<const EventCatalog> c) {
    if (!impl_)
        return Status::not_initialized;
    if (!c)
        return Status::invalid_argument;
    // Cue states whose graph shape changed are re-prepared lazily.
    for (const auto& cue : c->cues()) {
        auto it = impl_->cueStates.find(cue.id.value);
        if (it != impl_->cueStates.end())
            (void)it->second.prepare(cue, impl_->config.randomSeed);
    }
    impl_->catalog = std::move(c);
    return Status::ok;
}
std::shared_ptr<const EventCatalog> AudioEngine::catalog() const noexcept {
    return impl_ ? impl_->catalog : nullptr;
}

PlayingInstance AudioEngine::postEvent(EventId id, EmitterHandle emitter, Status* status) noexcept {
    CYPHONYR_TRACE_SCOPE("Events.postEvent");
    Status s = Status::ok;
    InstanceId inst{};
    if (!impl_) {
        s = Status::not_initialized;
    } else if (!impl_->catalog) {
        s = Status::not_found;
    } else if (const auto* ev = impl_->catalog->event(id); !ev) {
        s = Status::not_found;
    } else {
        const auto cat = impl_->catalog;
        for (const auto& a : ev->actions)
            if (auto r = impl_->executeAction(a, emitter, inst, cat); r != Status::ok)
                s = r;
    }
    if (status)
        *status = s;
    return {this, inst};
}

PlayingInstance AudioEngine::playCue(CueId id, EmitterHandle emitter, Status* status) noexcept {
    CYPHONYR_TRACE_SCOPE("Events.playCue");
    Status s = Status::not_initialized;
    InstanceId inst{};
    if (impl_) {
        if (!impl_->catalog || !impl_->catalog->cue(id)) {
            s = Status::not_found;
        } else {
            EventAction a;
            a.type = ActionType::playCue;
            a.cue = id;
            s = impl_->executeAction(a, emitter, inst, impl_->catalog);
        }
    }
    if (status)
        *status = s;
    return {this, inst};
}

bool AudioEngine::instancePlaying(InstanceId id) const noexcept {
    if (!impl_)
        return false;
    auto* i = impl_->instanceFor(id);
    if (!i)
        return false;
    for (const auto& v : i->voices)
        if (impl_->voiceFor(v.voice))
            return true;
    return false;
}
std::uint32_t AudioEngine::instanceVoiceCount(InstanceId id) const noexcept {
    return instanceVoices(id, nullptr, 0);
}
std::uint32_t AudioEngine::instanceVoices(InstanceId id, PlayingId* out, std::uint32_t capacity) const noexcept {
    if (!impl_)
        return 0;
    auto* i = impl_->instanceFor(id);
    if (!i)
        return 0;
    std::uint32_t n = 0;
    for (const auto& v : i->voices)
        if (impl_->voiceFor(v.voice)) {
            if (out && n < capacity)
                out[n] = v.voice;
            ++n;
        }
    return n;
}
SoundId AudioEngine::voiceSound(PlayingId id) const noexcept {
    if (!impl_)
        return {};
    const auto* v = impl_->voiceFor(id);
    return v ? v->desc.sound : SoundId{};
}
float AudioEngine::voiceGain(PlayingId id) const noexcept {
    if (!impl_)
        return 0;
    const auto* v = impl_->voiceFor(id);
    return v ? v->baseGain : 0.f;
}
Status AudioEngine::stopInstance(InstanceId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* i = impl_->instanceFor(id);
    if (!i)
        return Status::not_found;
    const auto frames = impl_->framesFromMs(fadeMs);
    for (const auto& v : i->voices)
        if (impl_->voiceFor(v.voice))
            impl_->stopVoiceInternal(v.voice.index, frames);
    i->stopping = true;
    return Status::ok;
}
Status AudioEngine::setInstanceRtpc(InstanceId id, RtpcId rtpc, float value) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* i = impl_->instanceFor(id);
    if (!i)
        return Status::not_found;
    for (std::uint32_t k = 0; k < i->rtpcCount; ++k)
        if (i->rtpcs[k].rtpc == rtpc) {
            i->rtpcs[k].value = value;
            return Status::ok;
        }
    if (i->rtpcCount >= maxInstanceRtpcs)
        return Status::capacity_exceeded;
    i->rtpcs[i->rtpcCount++] = {rtpc, value};
    return Status::ok;
}
Status AudioEngine::setInstancePosition(InstanceId id, const cyskalyr::DVec3& p) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* i = impl_->instanceFor(id);
    if (!i)
        return Status::not_found;
    return i->emitter.valid() ? setEmitterPosition(i->emitter, p) : Status::ok;
}

// PlayingInstance (thin forwarding handle)
bool PlayingInstance::isPlaying() const noexcept {
    return valid() && engine_->instancePlaying(id_);
}
std::uint32_t PlayingInstance::voiceCount() const noexcept {
    return valid() ? engine_->instanceVoiceCount(id_) : 0;
}
Status PlayingInstance::stop(float fadeMs) noexcept {
    return valid() ? engine_->stopInstance(id_, fadeMs) : Status::not_found;
}
Status PlayingInstance::setRtpc(RtpcId r, float v) noexcept {
    return valid() ? engine_->setInstanceRtpc(id_, r, v) : Status::not_found;
}
Status PlayingInstance::setWorldPos(const cyskalyr::DVec3& p) noexcept {
    return valid() ? engine_->setInstancePosition(id_, p) : Status::not_found;
}

// ------------------------------------------------------------------ music
Status AudioEngine::registerMusicSegment(const MusicSegmentDesc& d) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (!d.id.valid() || d.stems.empty() || d.stems.size() > maxMusicStems)
        return Status::invalid_argument;
    if (e.segmentIndex.count(d.id.value))
        return Status::rejected;
    try {
        auto seg = std::make_unique<CompiledSegment>();
        seg->id = d.id;
        seg->slot = std::uint32_t(e.segments.size());
        seg->loop = d.loop;
        const int bus = e.config.mixer.indexOf(d.bus);
        if (bus < 0)
            return Status::not_found;
        seg->bus = std::uint16_t(bus);
        if (auto s = seg->tempo.prepare(e.config.sampleRate, d.tempo); s != Status::ok)
            return s;
        std::uint32_t slots[maxMusicStems]{};
        for (std::size_t i = 0; i < d.stems.size(); ++i) {
            const auto it = e.soundIndex.find(d.stems[i].sound.value);
            if (it == e.soundIndex.end())
                return Status::not_found;
            slots[i] = it->second;
            seg->stems[i] = e.sounds[it->second].asset.get();
            seg->stemGain[i] = dbToGain(d.stems[i].volumeDb);
        }
        seg->stemCount = std::uint32_t(d.stems.size());
        const auto* first = seg->stems[0];
        seg->lengthFrames = d.lengthBeats > 0 ? seg->tempo.frameAtBeat(d.lengthBeats)
                                              : std::uint64_t(cyskalyr::roundToI64(double(first->frames) / first->rateRatio));
        if (!seg->lengthFrames)
            return Status::invalid_argument;
        seg->exitFrame = d.exitCueBeat > 0 ? std::min(seg->lengthFrames, seg->tempo.frameAtBeat(d.exitCueBeat))
                                           : seg->lengthFrames;
        for (std::size_t i = 0; i < d.stems.size(); ++i)
            ++e.sounds[slots[i]].pins;
        e.segmentIndex.emplace(d.id.value, seg->slot);
        e.segments.push_back(std::move(seg));
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

Status AudioEngine::transitionMusic(const MusicTransition& t) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.segmentIndex.find(t.target.value);
    if (it == e.segmentIndex.end())
        return Status::not_found;
    Command c;
    c.type = CommandType::musicTransition;
    c.ext.pointer = e.segments[it->second].get();
    c.ext.small = std::uint16_t(t.sync);
    c.ext.a = e.framesFromMs(t.fadeOutMs);
    c.ext.b = e.framesFromMs(t.fadeInMs);
    return e.post(c) ? Status::ok : Status::queue_full;
}
Status AudioEngine::playMusic(SegmentId id, MusicSync sync, float fadeMs) noexcept {
    return transitionMusic({id, sync, fadeMs, fadeMs});
}
Status AudioEngine::setMusicStemVolume(std::uint32_t stem, float db, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    if (stem >= maxMusicStems)
        return Status::invalid_argument;
    Command c;
    c.type = CommandType::musicStem;
    c.ext.a = stem;
    c.ext.b = impl_->framesFromMs(fadeMs);
    c.ext.values[0] = dbToGain(db);
    return impl_->post(c) ? Status::ok : Status::queue_full;
}
Status AudioEngine::triggerStinger(const StingerDesc& d) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.soundIndex.find(d.sound.value);
    if (it == e.soundIndex.end())
        return Status::not_found;
    Command c;
    c.type = CommandType::musicStinger;
    c.ext.pointer = e.sounds[it->second].asset.get();
    c.ext.small = std::uint16_t(d.sync);
    c.ext.values[0] = dbToGain(d.volumeDb);
    return e.post(c) ? Status::ok : Status::queue_full;
}
Status AudioEngine::stopMusic(float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    Command c;
    c.type = CommandType::musicStop;
    c.ext.a = impl_->framesFromMs(fadeMs);
    return impl_->post(c) ? Status::ok : Status::queue_full;
}
Status AudioEngine::unregisterMusicSegment(SegmentId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.segmentIndex.find(id.value);
    if (it == e.segmentIndex.end())
        return Status::not_found;
    Command c;
    c.type = CommandType::musicForget;
    c.ext.pointer = e.segments[it->second].get();
    c.ext.a = e.framesFromMs(fadeMs);
    if (!e.post(c))
        return Status::queue_full;
    e.segmentIndex.erase(it); // freed (and stems unpinned) on musicReleased
    return Status::ok;
}

void AudioEngine::setMusicCallback(MusicCallback cb) {
    if (impl_)
        impl_->musicCallback = std::move(cb);
}
} // namespace cyphonyr
