// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Game-thread side of the engine: registries, voice lifetime, scoring/virtualization,
// concurrency. Everything here may allocate; nothing here runs on the audio thread.
#include "core/DspFrame.h"
#include "core/Trace.h"
#include "engine/EngineImpl.h"
#include <cydsp/spatial/SpatialMath.h>
#include <algorithm>
#include <new>
namespace cyphonyr {
using namespace detail;

// ------------------------------------------------------------------ helpers
GameVoice* EngineImpl::voiceFor(PlayingId id) noexcept {
    if (!voicePool.contains(id))
        return nullptr;
    auto& v = voices[id.index];
    return v.alive && v.generation == id.generation ? &v : nullptr;
}
const GameVoice* EngineImpl::voiceFor(PlayingId id) const noexcept {
    return const_cast<EngineImpl*>(this)->voiceFor(id);
}

Geometry EngineImpl::geometryFor(const EmitterState& e) const noexcept {
    // Nearest active listener (multi-listener / split-screen).
    Geometry best;
    bool found = false;
    double bestDistance = 0;
    for (std::uint32_t i = 0; i < maxListeners; ++i) {
        if (!listeners[i].active)
            continue;
        const double d = cyskalyr::distance(e.position, listeners[i].position);
        if (!found || d < bestDistance) {
            best = relativeGeometry(listeners[i], e, i);
            bestDistance = d;
            found = true;
        }
    }
    return best;
}

namespace {
// Second-order lowpass cutoff whose response at 8 kHz matches the 8 kHz / 250 Hz band ratio.
float bandsToLowpass(float low, float high) noexcept {
    if (!(low > 1e-6f))
        return 200.f;
    float r = high / low;
    if (r >= .98f)
        return 0.f;
    r = cyskalyr::max(r, 1e-4f);
    const float fc = 8000.f / cyskalyr::sqrt(cyskalyr::sqrt(1.f / (r * r) - 1.f)); // x^(1/4)
    return cyskalyr::clamp(fc, 80.f, 20000.f);
}
float combineLowpass(float a, float b) noexcept {
    if (a <= 0)
        return b;
    if (b <= 0)
        return a;
    return cyskalyr::min(a, b);
}
} // namespace

void EngineImpl::refreshVoice(GameVoice& v) noexcept {
    v.dopplerRatio = 1;
    v.airLowpass = 0;
    if (v.desc.emitter.valid()) {
        const auto& e = emitters[v.desc.emitter.index];
        if (e.alive && e.generation == v.desc.emitter.generation)
            v.lastEmitter = e.state;
        v.geometry = geometryFor(v.lastEmitter);
        v.distanceGain = distanceGain(v.desc.attenuation, v.geometry.distance);
        if (v.desc.dopplerEnabled)
            v.dopplerRatio = doppler.ratio(v.geometry.sourceRadial, v.geometry.listenerRadial);
        if (config.spatial.airAbsorption && v.geometry.distance > 100) { // beyond 1 m
            const cydsp::MediumSegment seg{metresForDsp(v.geometry.distance), air};
            cydsp::AcousticTravel travel;
            if (cydsp::acousticTravel(std::span<const cydsp::MediumSegment>(&seg, 1), travel) == cydsp::Status::ok)
                v.airLowpass = bandsToLowpass(float(travel.bandGains[0]), float(travel.bandGains[2]));
        }
    } else {
        v.geometry = {};
        v.geometry.local = {1, 0, 0};
        v.distanceGain = 1;
    }
    v.occlusionGain = v.diffraction ? 1.f : v.occBands[0];
    v.occlusionLowpass = v.diffraction ? 0.f : bandsToLowpass(v.occBands[0], v.occBands[2]);
    v.mode = chooseMode(v);
    AudibilityInputs in;
    in.voiceGain = v.baseGain;
    in.busGain = busGains[std::size_t(v.bus)]; // one pow per bus change, not per voice and update
    in.distanceGain = v.distanceGain;
    in.occlusionGain = v.occlusionGain;
    in.priority = v.desc.priority;
    v.audibility = audibility(in);
    v.score = audibilityScore(in);
}

// ------------------------------------------------------------------ voices
PlayingId EngineImpl::startVoice(const VoiceDesc& desc, Status& status) noexcept {
    status = Status::ok;
    const SoundAsset* asset = nullptr;
    std::uint32_t soundSlot = noSlot;
    if (desc.procedural.kind == ProceduralKind::none) {
        const auto it = soundIndex.find(desc.sound.value);
        if (it == soundIndex.end()) {
            status = Status::not_found;
            return {};
        }
        soundSlot = it->second;
        asset = sounds[soundSlot].asset.get();
    }
    std::uint32_t stream = noSlot;
    auto openStream = [&]() -> bool {
        if (!asset || !asset->streamed)
            return true;
        auto src = sounds[soundSlot].factory ? sounds[soundSlot].factory() : nullptr;
        if (!src) {
            status = Status::io_error;
            return false;
        }
        const auto start = std::uint64_t(cyskalyr::max(0.f, desc.startOffsetSeconds) * asset->desc.sampleRate);
        if (auto s = streams.open(std::move(src), asset->desc.loop, start, stream); s != Status::ok) {
            status = s;
            return false;
        }
        return true;
    };
    const int bus = config.mixer.indexOf(desc.bus);
    if (bus < 0) {
        status = Status::not_found;
        return {};
    }
    if (desc.procedural.kind == ProceduralKind::contact && pendingExciter == noSlot) {
        status = Status::invalid_argument; // contact voices come from the PhysicsAudioDriver
        return {};
    }
    if (desc.emitter.valid()) {
        if (desc.emitter.index >= emitters.size() || !emitters[desc.emitter.index].alive ||
            emitters[desc.emitter.index].generation != desc.emitter.generation) {
            status = Status::invalid_argument;
            return {};
        }
    }
    GameVoice probe;
    probe.desc = desc;
    probe.bus = bus;
    probe.baseGain = dbToGain(desc.gainDb);
    refreshVoice(probe);

    int group = -1;
    if (desc.group.valid()) {
        const auto it = groupIndex.find(desc.group.value);
        if (it == groupIndex.end()) {
            status = Status::not_found;
            return {};
        }
        group = int(it->second);
        auto& g = groups[std::size_t(group)];
        scratchCandidates.clear();
        for (auto idx : denseVoices) {
            const auto& o = voices[idx];
            if (o.group == group && !o.stopping)
                scratchCandidates.push_back({idx, o.startOrder, o.audibility, o.geometry.distance});
        }
        std::uint32_t victim = 0;
        const auto decision = resolveConcurrency(g.desc, scratchCandidates, probe.audibility,
                                                 probe.geometry.distance, now, g.lastStart, victim);
        if (decision == ConcurrencyDecision::reject) {
            status = Status::rejected;
            return {};
        }
        if (decision == ConcurrencyDecision::acceptAndSteal)
            stopVoiceInternal(victim, framesFromMs(g.desc.stealFadeMs));
    }

    if (!openStream())
        return {};
    const auto handle = voicePool.allocate();
    if (!handle.valid() && stream != noSlot) {
        streams.close(stream);
        stream = noSlot;
    }
    if (!handle.valid()) {
        // Global virtual-voice budget exhausted: retire the weakest instance so the next
        // request succeeds; this one is reported as over capacity.
        std::uint32_t weakest = noSlot;
        for (auto idx : denseVoices)
            if (!voices[idx].stopping && (weakest == noSlot || voices[idx].score < voices[weakest].score))
                weakest = idx;
        if (weakest != noSlot && voices[weakest].score < probe.score)
            stopVoiceInternal(weakest, framesFromMs(config.virtualizer.demoteFadeMs));
        status = Status::capacity_exceeded;
        return {};
    }
    auto& v = voices[handle.index];
    v = probe;
    v.alive = true;
    v.stopping = false;
    v.generation = handle.generation;
    v.group = group;
    v.soundSlot = soundSlot;
    v.startOrder = ++startCounter;
    v.pitchRatio = cyskalyr::exp2(desc.pitchSemitones / 12.f);
    v.state = PhysState::virtualVoice;
    v.slot = noSlot;
    v.sendDb = desc.reverbSendDb;
    v.instance = noSlot;
    v.exciter = pendingExciter;
    pendingExciter = noSlot;
    v.stream = stream;
    v.occTarget = v.occBands = {1, 1, 1};
    v.blocked = v.diffraction = v.sentDiffraction = false;
    v.reflections = v.sentReflections = 0;
    v.reflectionsDirty = v.wantsReflections = false;
    v.mode = chooseMode(v);

    const float threshold = dbToGain(config.virtualizer.inaudibleThresholdDb);
    if (v.audibility >= threshold && !freeSlots.empty()) {
        v.slot = freeSlots.back();
        freeSlots.pop_back();
        v.state = PhysState::physical;
    }
    Command c;
    c.type = CommandType::startVoice;
    auto& s = c.start;
    s.key = {handle.index, handle.generation};
    s.physicalSlot = v.slot;
    s.soundSlot = soundSlot;
    s.asset = asset;
    s.procedural = desc.procedural;
    s.startPosition = asset ? desc.startOffsetSeconds * asset->desc.sampleRate
                            : double(desc.startOffsetSeconds) * desc.procedural.frequencyHz;
    s.gain = v.baseGain * v.distanceGain * v.occlusionGain;
    s.pitchRatio = v.pitchRatio * float(asset ? asset->rateRatio : 1.0) * v.dopplerRatio;
    s.reverbSend = dbToGain(desc.reverbSendDb);
    s.lowpassHz = 0;
    s.local = v.geometry.local;
    s.fadeInFrames = framesFromMs(desc.fadeInMs);
    s.exciter = v.exciter;
    s.stream = v.stream;
    s.mode = std::uint8_t(v.mode);
    s.lowpassHz = combineLowpass(v.airLowpass, v.occlusionLowpass);
    s.bus = std::uint16_t(bus);
    s.flags = std::uint8_t((desc.emitter.valid() ? voiceSpatial : 0) | (desc.dopplerEnabled ? voiceDoppler : 0) |
                           (v.stream != noSlot ? voiceStream : 0));
    if (!post(c)) {
        if (v.slot != noSlot)
            freeSlots.push_back(v.slot);
        if (v.exciter != noSlot)
            freeExciters.push_back(v.exciter);
        if (v.stream != noSlot)
            streams.close(v.stream);
        v.alive = false;
        (void)voicePool.release(handle);
        status = Status::queue_full;
        return {};
    }
    v.sentGain = s.gain;
    v.sentPitch = s.pitchRatio;
    v.sentLocal = s.local;
    v.sentMode = v.mode;
    v.sentLowpass = s.lowpassHz;
    v.denseIndex = std::uint32_t(denseVoices.size());
    denseVoices.push_back(handle.index);
    if (group >= 0)
        groups[std::size_t(group)].lastStart = now;
    return handle;
}

void EngineImpl::stopVoiceInternal(std::uint32_t index, std::uint32_t fadeFrames) noexcept {
    auto& v = voices[index];
    if (!v.alive || v.stopping)
        return;
    Command c;
    c.type = CommandType::stopVoice;
    c.stop = {{index, v.generation}, fadeFrames};
    if (post(c))
        v.stopping = true;
}

void EngineImpl::releaseVoice(std::uint32_t index) noexcept {
    auto& v = voices[index];
    if (!v.alive)
        return;
    const auto at = v.denseIndex;
    const auto last = denseVoices.back();
    denseVoices[at] = last;
    voices[last].denseIndex = at;
    denseVoices.pop_back();
    v.alive = false;
    (void)voicePool.release({index, v.generation});
}

void EngineImpl::sendParams(GameVoice& v, std::uint32_t index, bool force) noexcept {
    const auto* asset = v.soundSlot != noSlot ? sounds[v.soundSlot].asset.get() : nullptr;
    const float gain = v.baseGain * v.distanceGain * v.occlusionGain;
    const float pitch = v.pitchRatio * float(asset ? asset->rateRatio : 1.0) * v.dopplerRatio;
    const float lowpass = combineLowpass(v.lowpassHz, combineLowpass(v.airLowpass, v.occlusionLowpass));
    const bool physical = v.state == PhysState::physical;
    const Vec3 d = v.geometry.local - v.sentLocal;
    // Moved by more than 1e-4 of the distance (at least 0.1 mm): 1e4 cm^2 = 1 m^2.
    const bool moved = cyskalyr::dot(d, d) > 1e-8f * cyskalyr::max(1e4f, cyskalyr::dot(v.sentLocal, v.sentLocal));
    const bool gainChanged = cyskalyr::abs(gain - v.sentGain) > 1e-5f * cyskalyr::max(1.f, v.sentGain);
    const bool pitchChanged = pitch != v.sentPitch;
    const bool filterChanged = cyskalyr::abs(lowpass - v.sentLowpass) > .002f * cyskalyr::max(1.f, v.sentLowpass);
    const bool acousticChanged = v.mode != v.sentMode || v.diffraction != v.sentDiffraction || v.diffraction;
    if (physical && (v.reflectionsDirty || v.reflections != v.sentReflections)) {
        const auto& l = listeners[v.geometry.listener];
        const float c = cyskalyr::max(100.f, config.spatial.speedOfSound); // cm/s, at least 1 m/s
        const float direct = cyskalyr::max(.1f, v.geometry.distance); // cm, at least 1 mm
        const std::uint32_t count = std::min<std::uint32_t>(v.reflections, std::uint32_t(maxReflectionsPerVoice));
        bool ok = true;
        for (std::uint32_t k = 0; k < std::max<std::uint32_t>(count, 1) && ok; ++k) {
            Command rc;
            rc.type = CommandType::voiceReflection;
            auto& r = rc.reflection;
            r.key = {index, v.generation};
            r.index = k;
            r.count = count;
            if (k < count) {
                EmitterState image;
                image.position = v.paths[k].imageSource;
                const auto g = relativeGeometry(l, image);
                r.direction = g.local;
                r.delaySeconds = cyskalyr::max(0.f, (g.distance - direct) / c);
                const float spread = distanceGain(v.desc.attenuation, g.distance) /
                                     cyskalyr::max(1e-6f, distanceGain(v.desc.attenuation, direct));
                for (int b = 0; b < 3; ++b)
                    r.gains[b] = cyskalyr::clamp(v.paths[k].bandGains[std::size_t(b)] * spread, 0.f, 1.f);
            } else {
                r.direction = {1, 0, 0};
                r.delaySeconds = 0;
                r.gains[0] = r.gains[1] = r.gains[2] = 0;
            }
            ok = post(rc);
        }
        if (ok) {
            v.sentReflections = v.reflections;
            v.reflectionsDirty = false;
        }
    }
    if (!force && !pitchChanged && !(physical && (moved || gainChanged || filterChanged || acousticChanged)))
        return;
    Command c;
    c.type = CommandType::voiceParams;
    auto& p = c.params;
    p.key = {index, v.generation};
    p.gain = gain;
    p.pitchRatio = pitch;
    p.reverbSend = dbToGain(v.sendDb);
    p.lowpassHz = lowpass;
    p.mode = std::uint8_t(v.mode);
    p.diffraction = v.diffraction ? 1 : 0;
    p.edge[0] = v.edge.sourceToEdge;
    p.edge[1] = v.edge.edgeToListener;
    p.edge[2] = v.edge.edgeOffset;
    p.edge[3] = v.edge.openingWidth;
    p.local = v.geometry.local;
    p.localVelocity = v.geometry.localVelocity;
    p.diffractionDb = 0;
    if (post(c)) {
        v.sentGain = gain;
        v.sentPitch = pitch;
        v.sentLocal = v.geometry.local;
        v.sentLowpass = lowpass;
        v.sentMode = v.mode;
        v.sentDiffraction = v.diffraction;
    }
}

void EngineImpl::virtualize() noexcept {
    CYPHONYR_TRACE_SCOPE("Voices.virtualize");
    const std::size_t n = denseVoices.size();
    const float threshold = dbToGain(config.virtualizer.inaudibleThresholdDb);
    for (std::size_t k = 0; k < n; ++k) {
        auto& v = voices[denseVoices[k]];
        refreshVoice(v);
        scratchScores[k] = v.score;
        scratchAudible[k] = v.audibility >= threshold && !v.stopping && v.state != PhysState::demoting;
        scratchPhysical[k] = v.state == PhysState::physical;
    }
    const std::span<const float> scores(scratchScores.data(), n);
    const std::span<const std::uint8_t> audible(scratchAudible.data(), n), physical(scratchPhysical.data(), n);
    const std::span<std::uint8_t> selected(scratchSelected.data(), n);
    if (selector.select(scores, audible, physical, config.maxPhysicalVoices,
                        config.virtualizer.hysteresis, selected) != Status::ok)
        return;
    const auto demoteFrames = framesFromMs(config.virtualizer.demoteFadeMs);
    const auto promoteFrames = framesFromMs(config.virtualizer.promoteFadeMs);
    // Demotions first: they free slots for the promotions of the next updates.
    for (std::size_t k = 0; k < n; ++k) {
        const auto index = denseVoices[k];
        auto& v = voices[index];
        if (v.state == PhysState::physical && !selected[k] && !v.stopping) {
            Command c;
            c.type = CommandType::demoteVoice;
            c.slot = {{index, v.generation}, v.slot, demoteFrames};
            if (post(c)) {
                v.state = PhysState::demoting;
                ++demotions;
            }
        }
    }
    for (std::size_t k = 0; k < n && !freeSlots.empty(); ++k) {
        const auto index = denseVoices[k];
        auto& v = voices[index];
        if (v.state == PhysState::virtualVoice && selected[k]) {
            Command c;
            c.type = CommandType::promoteVoice;
            c.slot = {{index, v.generation}, freeSlots.back(), promoteFrames};
            if (post(c)) {
                v.slot = freeSlots.back();
                freeSlots.pop_back();
                v.state = PhysState::physical;
                ++promotions;
                sendParams(v, index, true);
            }
        }
    }
    for (std::size_t k = 0; k < n; ++k)
        sendParams(voices[denseVoices[k]], denseVoices[k], false);
}

void EngineImpl::processNotifications() {
    Notification n;
    while (toGame.pop(n)) {
        switch (n.type) {
        case NotificationType::voiceEnded: {
            if (n.c != noSlot)
                freeSlots.push_back(n.c);
            if (n.a < voices.size() && voices[n.a].alive && voices[n.a].generation == n.b) {
                voices[n.a].slot = noSlot;
                if (voices[n.a].exciter != noSlot) {
                    freeExciters.push_back(voices[n.a].exciter);
                    voices[n.a].exciter = noSlot;
                }
                if (voices[n.a].stream != noSlot) {
                    streams.close(voices[n.a].stream);
                    voices[n.a].stream = noSlot;
                }
                releaseVoice(n.a);
            }
            break;
        }
        case NotificationType::slotReleased: {
            freeSlots.push_back(n.a);
            if (n.b < voices.size()) {
                auto& v = voices[n.b];
                if (v.alive && v.generation == n.c && v.slot == n.a) {
                    v.slot = noSlot;
                    v.state = PhysState::virtualVoice;
                }
            }
            break;
        }
        case NotificationType::extension:
            if (n.kind == musicReleased) {
                if (n.c < segments.size() && segments[n.c]) {
                    const auto& seg = *segments[n.c];
                    for (std::uint32_t k = 0; k < seg.stemCount; ++k) {
                        const auto slot = seg.stems[k] ? seg.stems[k]->slot : noSlot;
                        if (slot >= sounds.size() || !sounds[slot].pins)
                            continue;
                        if (--sounds[slot].pins == 0 && sounds[slot].unregisterWhenUnpinned && sounds[slot].asset) {
                            sounds[slot].unregisterWhenUnpinned = false;
                            (void)owner->unregisterSound(sounds[slot].asset->desc.id);
                        }
                    }
                    segments[n.c].reset();
                }
                break;
            }
            if (n.kind >= musicBeat && n.kind <= musicStopped && musicCallback) {
                MusicEvent ev;
                ev.kind = n.kind == musicBeat      ? MusicEvent::Kind::beat
                          : n.kind == musicBar     ? MusicEvent::Kind::bar
                          : n.kind == musicStarted ? MusicEvent::Kind::segmentStarted
                          : n.kind == musicStinger ? MusicEvent::Kind::stinger
                                                   : MusicEvent::Kind::stopped;
                ev.segment = n.c < segments.size() && segments[n.c] ? segments[n.c]->id : SegmentId{};
                ev.bar = std::uint64_t(n.value);
                ev.beat = n.a;
                ev.frame = n.frame;
                musicCallback(ev);
            }
            break;
        case NotificationType::snapshotReleased:
            if (n.a < snapshotTable.size())
                snapshotTable[n.a].reset();
            break;
        case NotificationType::soundReleased:
            if (n.a < sounds.size()) {
                sounds[n.a].asset.reset();
                sounds[n.a].pendingRelease = false;
                freeSoundSlots.push_back(n.a);
            }
            break;
        default:
            break;
        }
    }
}

// ------------------------------------------------------------------ public game API
void AudioEngine::update(double dt) {
    CYPHONYR_TRACE_SCOPE("Game.update");
    if (!impl_)
        return;
    auto& e = *impl_;
    e.now += cyskalyr::max(0.0, dt);
    e.params.advance(cyskalyr::max(0.0, dt));
    e.lastDt = cyskalyr::max(0.0, dt);
    if (e.config.streaming.synchronous)
        e.streams.pump();
    e.processNotifications();
    e.updateInstances();
    e.updatePhysics();
    e.updateAcoustics();
    e.virtualize();
    Telemetry t;
    while (e.telemetryQueue.pop(t)) {
        e.lastTelemetry = t;
        CYPHONYR_TRACE_VALUE(trace::commandDrops, e.toAudio.dropped());
        CYPHONYR_TRACE_VALUE(trace::notificationDrops, e.toGame.dropped());
        CYPHONYR_TRACE_VALUE(trace::streamUnderruns, e.streams.stats().underrunEvents);
        CYPHONYR_TRACE_VALUE(trace::streams, e.streams.stats().activeStreams);
    }
}

Status AudioEngine::registerSound(const SoundDesc& desc, cydsp::AudioBlock<const float> pcm) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (!desc.id.valid() || !(desc.sampleRate > 0) || !pcm.isValid() || pcm.channels() == 0 ||
        pcm.channels() > 2 || pcm.frames() == 0)
        return Status::invalid_argument;
    if (e.soundIndex.count(desc.id.value))
        return Status::rejected;
    if (e.freeSoundSlots.empty())
        return Status::capacity_exceeded;
    try {
        auto asset = std::make_unique<SoundAsset>();
        asset->desc = desc;
        asset->channels = pcm.channels();
        asset->frames = pcm.frames();
        asset->rateRatio = desc.sampleRate / e.config.sampleRate;
        if (auto s = fromDsp(asset->data.prepare(pcm, desc.sampleRate)); s != Status::ok)
            return s;
        if (desc.loop) {
            const auto end = desc.loopEnd ? std::min<std::uint64_t>(desc.loopEnd, pcm.frames()) : pcm.frames();
            if (desc.loopStart >= end)
                return Status::invalid_argument;
            if (auto s = fromDsp(asset->data.setLoop(std::size_t(desc.loopStart), std::size_t(end), 0));
                s != Status::ok)
                return s;
            asset->looping = true;
            asset->loopStart = double(desc.loopStart);
            asset->loopEnd = double(end);
        }
        const auto slot = e.freeSoundSlots.back();
        asset->slot = slot;
        Command c;
        c.type = CommandType::registerSound;
        c.sound = {slot, asset.get()};
        if (!e.post(c))
            return Status::queue_full;
        e.freeSoundSlots.pop_back();
        e.sounds[slot].asset = std::move(asset);
        e.soundIndex.emplace(desc.id.value, slot);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

Status AudioEngine::unregisterSound(SoundId id) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.soundIndex.find(id.value);
    if (it == e.soundIndex.end())
        return Status::not_found;
    if (e.sounds[it->second].pins)
        return Status::busy; // referenced by a music segment
    Command c;
    c.type = CommandType::unregisterSound;
    c.sound = {it->second, nullptr};
    if (!e.post(c))
        return Status::queue_full;
    e.sounds[it->second].pendingRelease = true;
    e.soundIndex.erase(it);
    return Status::ok;
}

bool AudioEngine::hasSound(SoundId id) const noexcept {
    return impl_ && impl_->soundIndex.count(id.value) != 0;
}

Status AudioEngine::setListener(std::uint32_t index, const ListenerState& l) noexcept {
    if (!impl_)
        return Status::not_initialized;
    if (index >= maxListeners)
        return Status::invalid_argument;
    impl_->listeners[index] = l;
    impl_->listeners[index].orientation = cyskalyr::normalizeOr(l.orientation);
    return Status::ok;
}
ListenerState AudioEngine::listener(std::uint32_t index) const noexcept {
    if (!impl_ || index >= maxListeners)
        return {};
    return impl_->listeners[index];
}

EmitterHandle AudioEngine::createEmitter(const EmitterState& s) noexcept {
    if (!impl_ || impl_->freeEmitters.empty())
        return {};
    auto& e = *impl_;
    const auto index = e.freeEmitters.back();
    e.freeEmitters.pop_back();
    auto& em = e.emitters[index];
    em.alive = true;
    if (++em.generation == 0)
        em.generation = 1;
    em.state = s;
    return {index, em.generation};
}
Status AudioEngine::destroyEmitter(EmitterHandle h) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (h.index >= e.emitters.size() || !e.emitters[h.index].alive || e.emitters[h.index].generation != h.generation)
        return Status::not_found;
    // Voices attached to the emitter keep playing at its last known transform.
    e.emitters[h.index].alive = false;
    e.freeEmitters.push_back(h.index);
    return Status::ok;
}
Status AudioEngine::setEmitter(EmitterHandle h, const EmitterState& s) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (h.index >= e.emitters.size() || !e.emitters[h.index].alive || e.emitters[h.index].generation != h.generation)
        return Status::not_found;
    e.emitters[h.index].state = s;
    return Status::ok;
}
Status AudioEngine::setEmitterPosition(EmitterHandle h, const cyskalyr::DVec3& p) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (h.index >= e.emitters.size() || !e.emitters[h.index].alive || e.emitters[h.index].generation != h.generation)
        return Status::not_found;
    e.emitters[h.index].state.position = p;
    return Status::ok;
}

PlayingId AudioEngine::playVoice(const VoiceDesc& desc, Status* status) noexcept {
    Status s = Status::not_initialized;
    PlayingId id{};
    if (impl_)
        id = impl_->startVoice(desc, s);
    if (status)
        *status = s;
    return id;
}
Status AudioEngine::stopVoice(PlayingId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* v = impl_->voiceFor(id);
    if (!v)
        return Status::not_found;
    impl_->stopVoiceInternal(id.index, impl_->framesFromMs(fadeMs));
    return Status::ok;
}
Status AudioEngine::setVoiceGain(PlayingId id, float gainDb) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* v = impl_->voiceFor(id);
    if (!v)
        return Status::not_found;
    v->desc.gainDb = gainDb;
    v->baseGain = dbToGain(gainDb);
    return Status::ok;
}
Status AudioEngine::setVoicePitch(PlayingId id, float semitones) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto* v = impl_->voiceFor(id);
    if (!v)
        return Status::not_found;
    v->desc.pitchSemitones = semitones;
    v->pitchRatio = cyskalyr::exp2(semitones / 12.f);
    return Status::ok;
}
bool AudioEngine::isPlaying(PlayingId id) const noexcept {
    return impl_ && impl_->voiceFor(id) != nullptr;
}
bool AudioEngine::isPhysical(PlayingId id) const noexcept {
    if (!impl_)
        return false;
    const auto* v = impl_->voiceFor(id);
    return v && v->state == PhysState::physical;
}
void AudioEngine::stopAll(float fadeMs) noexcept {
    if (!impl_)
        return;
    const auto frames = impl_->framesFromMs(fadeMs);
    for (auto idx : impl_->denseVoices)
        impl_->stopVoiceInternal(idx, frames);
}
Status AudioEngine::registerConcurrencyGroup(const ConcurrencyGroupDesc& d) {
    if (!impl_)
        return Status::not_initialized;
    if (!d.id.valid() || d.maxInstances == 0)
        return Status::invalid_argument;
    auto& e = *impl_;
    const auto it = e.groupIndex.find(d.id.value);
    if (it != e.groupIndex.end()) {
        e.groups[it->second].desc = d;
        return Status::ok;
    }
    e.groupIndex.emplace(d.id.value, std::uint32_t(e.groups.size()));
    e.groups.push_back({d, -1e301});
    return Status::ok;
}

Status AudioEngine::setBusVolume(BusId id, float db, float rampMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const int bus = e.config.mixer.indexOf(id);
    if (bus < 0)
        return Status::not_found;
    e.config.mixer.buses[std::size_t(bus)].volumeDb = db; // scoring estimate
    e.busGains[std::size_t(bus)] = dbToGain(db);
    Command c;
    c.type = CommandType::busVolume;
    c.bus = {std::uint16_t(bus), db, e.framesFromMs(rampMs)};
    return e.post(c) ? Status::ok : Status::queue_full;
}

Status AudioEngine::registerSnapshot(const SnapshotDesc& d) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (!d.id.valid())
        return Status::invalid_argument;
    if (e.snapshotIndex.count(d.id.value))
        return Status::rejected; // immutable once registered (audio thread may read it)
    std::uint32_t slot = 0;
    while (slot < e.snapshotTable.size() && e.snapshotTable[slot])
        ++slot;
    if (slot == e.snapshotTable.size())
        return Status::capacity_exceeded;
    try {
        auto c = std::make_unique<CompiledSnapshot>();
        const auto count = e.config.mixer.buses.size();
        c->id = d.id;
        c->volumeDb.assign(count, 0);
        c->lowpassHz.assign(count, 0);
        c->fadeInMs = d.fadeInMs;
        c->fadeOutMs = d.fadeOutMs;
        for (const auto& b : d.buses) {
            const int i = e.config.mixer.indexOf(b.bus);
            if (i < 0)
                return Status::not_found;
            c->volumeDb[std::size_t(i)] = b.volumeDb;
            c->lowpassHz[std::size_t(i)] = b.lowpassHz > 0 ? cyskalyr::max(20.f, b.lowpassHz) : 0.f;
        }
        Command cmd;
        cmd.type = CommandType::registerSnapshot;
        cmd.snapshot = {slot, c.get(), 0};
        if (!e.post(cmd))
            return Status::queue_full;
        e.snapshotTable[slot] = std::move(c);
        e.snapshotIndex.emplace(d.id.value, slot);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

Status AudioEngine::pushSnapshot(SnapshotId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.snapshotIndex.find(id.value);
    if (it == e.snapshotIndex.end())
        return Status::not_found;
    const float ms = fadeMs >= 0 ? fadeMs : e.snapshotTable[it->second]->fadeInMs;
    Command c;
    c.type = CommandType::pushSnapshot;
    c.snapshot = {it->second, nullptr, e.framesFromMs(ms)};
    return e.post(c) ? Status::ok : Status::queue_full;
}
Status AudioEngine::popSnapshot(SnapshotId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.snapshotIndex.find(id.value);
    if (it == e.snapshotIndex.end())
        return Status::not_found;
    const float ms = fadeMs >= 0 ? fadeMs : e.snapshotTable[it->second]->fadeOutMs;
    Command c;
    c.type = CommandType::popSnapshot;
    c.snapshot = {it->second, nullptr, e.framesFromMs(ms)};
    return e.post(c) ? Status::ok : Status::queue_full;
}

Status AudioEngine::unregisterSnapshot(SnapshotId id, float fadeMs) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = e.snapshotIndex.find(id.value);
    if (it == e.snapshotIndex.end())
        return Status::not_found;
    const float ms = fadeMs >= 0 ? fadeMs : e.snapshotTable[it->second]->fadeOutMs;
    Command c;
    c.type = CommandType::retireSnapshot;
    c.snapshot = {it->second, nullptr, e.framesFromMs(ms)};
    if (!e.post(c))
        return Status::queue_full;
    e.snapshotIndex.erase(it); // the table entry is freed on snapshotReleased
    return Status::ok;
}

Telemetry AudioEngine::telemetry() const noexcept {
    if (!impl_)
        return {};
    auto t = impl_->lastTelemetry;
    const auto st = impl_->streams.stats();
    t.streamUnderruns = std::uint32_t(st.underrunEvents);
    t.streamingVoices = st.activeStreams;
    t.commandsDropped = impl_->toAudio.dropped();
    t.notificationsDropped = impl_->toGame.dropped();
    return t;
}
} // namespace cyphonyr
