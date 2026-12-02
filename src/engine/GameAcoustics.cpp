// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Game thread: geometric acoustics (ray budget, occlusion, diffraction, portals, rooms ->
// reverb) and physics audio (impacts / sliding contacts -> ContactExciter voices or cues).
#include "core/DspFrame.h"
#include "core/Trace.h"
#include "engine/EngineImpl.h"
#include <algorithm>
#include <new>
namespace cyphonyr {
using namespace detail;

SpatialMode EngineImpl::chooseMode(const GameVoice& v) const noexcept {
    if (!v.desc.emitter.valid())
        return SpatialMode::none;
    if (config.outputMode != OutputMode::binaural)
        return SpatialMode::vbap;
    const float far = config.spatial.hoaDistance * (v.mode == SpatialMode::hoa ? .9f : 1.f); // hysteresis
    if (spatial.hoaOnBus(v.bus) && v.geometry.distance > far)
        return SpatialMode::hoa;
    const float nearNeural = config.spatial.neuralDistance * (v.mode == SpatialMode::neuralHrtf ? 1.1f : 1.f);
    if (spatial.hasNeural() && config.spatial.preferNeural && v.geometry.distance < nearNeural)
        return SpatialMode::neuralHrtf;
    return SpatialMode::hrtf;
}

void EngineImpl::updateAcoustics() noexcept {
    CYPHONYR_TRACE_SCOPE("Acoustics.update");
    const auto& ac = config.acoustics;
    const float k = ac.occlusionSmoothingMs > 0 ? 1.f - float(cyskalyr::exp(-lastDt * 1000.0 / ac.occlusionSmoothingMs)) : 1.f;
    std::uint32_t occluded = 0, diffracted = 0, reflecting = 0;
    for (auto idx : denseVoices) {
        auto& v = voices[idx];
        for (std::size_t b = 0; b < 3; ++b)
            v.occBands[b] += (v.occTarget[b] - v.occBands[b]) * k;
        occluded += v.blocked;
        diffracted += v.diffraction;
        reflecting += v.reflections > 0;
    }
    acousticStatsValue.occludedVoices = occluded;
    acousticStatsValue.diffractedVoices = diffracted;
    acousticStatsValue.reflectingVoices = reflecting;
    acousticStatsValue.raysLastUpdate = 0;
    acousticStatsValue.voicesQueriedLastUpdate = 0;
    if (!provider)
        return;
    // ---- candidates: nearest audible spatial voices ----
    const float threshold = dbToGain(config.virtualizer.inaudibleThresholdDb);
    scratchNearest.clear();
    for (auto idx : denseVoices) {
        const auto& v = voices[idx];
        if (v.desc.emitter.valid() && !v.stopping && v.baseGain * v.distanceGain >= threshold)
            scratchNearest.push_back({v.geometry.distance, idx});
    }
    const std::size_t m = std::min<std::size_t>(scratchNearest.size(), std::max<std::uint32_t>(32, config.maxPhysicalVoices));
    if (m < scratchNearest.size())
        std::nth_element(scratchNearest.begin(), scratchNearest.begin() + std::ptrdiff_t(m), scratchNearest.end());
    std::sort(scratchNearest.begin(), scratchNearest.begin() + std::ptrdiff_t(m));
    // Early reflections: the nearest physical voices only.
    std::uint32_t reflectionSeats = ac.reflectionVoices;
    for (std::size_t i = 0; i < m; ++i) {
        auto& v = voices[scratchNearest[i].second];
        const bool want = reflectionSeats > 0 && v.state == PhysState::physical && ac.reflectionsPerVoice > 0;
        if (want)
            --reflectionSeats;
        if (!want && v.reflections) {
            v.reflections = 0;
            v.reflectionsDirty = true;
        }
        v.wantsReflections = want;
    }
    // ---- round-robin within the ray budget ----
    std::uint32_t budget = ac.raysPerUpdate;
    scratchQueries.clear();
    scratchQueryVoice.clear();
    const auto perVoice = std::min<std::uint32_t>(ac.reflectionsPerVoice, std::uint32_t(maxReflectionsPerVoice));
    std::size_t processed = 0;
    for (; processed < m; ++processed) {
        const auto idx = scratchNearest[(acousticCursor + processed) % m].second;
        auto& v = voices[idx];
        const std::uint32_t cost = 1 + (v.wantsReflections ? perVoice : 0) + (hasPortals ? 1 : 0);
        if (cost > budget || scratchQueries.size() >= scratchQueries.capacity())
            break;
        budget -= cost;
        const auto& l = listeners[v.geometry.listener];
        scratchQueries.push_back({v.lastEmitter.position, l.position, idx});
        scratchQueryVoice.push_back(idx);
        if (v.wantsReflections) {
            ReflectionPath tmp[maxReflectionsPerVoice];
            const auto n = std::min<std::uint32_t>(
                perVoice, provider->traceReflections(v.lastEmitter.position, l.position, std::span<ReflectionPath>(tmp, perVoice)));
            for (std::uint32_t r = 0; r < n; ++r)
                v.paths[r] = tmp[r];
            v.reflections = n;
            v.reflectionsDirty = true;
        }
    }
    if (m)
        acousticCursor = std::uint32_t((acousticCursor + processed) % m);
    scratchResults.assign(scratchQueries.size(), OcclusionResult{});
    if (!scratchQueries.empty())
        provider->traceOcclusion(scratchQueries, scratchResults);
    AcousticRoomInfo listenerRoom;
    const auto& listenerPosition = listeners[0].position;
    const bool listenerIndoor = hasPortals && provider->queryRoom(listenerPosition, listenerRoom);
    for (std::size_t q = 0; q < scratchQueries.size(); ++q) {
        auto& v = voices[scratchQueryVoice[q]];
        const auto& r = scratchResults[q];
        v.blocked = r.blocked;
        v.diffraction = r.blocked && r.hasDiffraction;
        v.edge = r.diffraction;
        v.occTarget = r.blocked ? r.transmission : std::array<float, 3>{1, 1, 1};
        for (auto& t : v.occTarget)
            t = cyskalyr::clamp(t, 0.f, 1.f);
        if (listenerIndoor) {
            AcousticRoomInfo sourceRoom;
            if (provider->queryRoom(scratchQueries[q].source, sourceRoom) && sourceRoom.roomId != listenerRoom.roomId) {
                std::uint32_t ids[16];
                std::size_t count = 0;
                cydsp::AcousticTravel travel;
                if (portals.route(sourceRoom.roomId, listenerRoom.roomId, ids, count, travel) == cydsp::Status::ok)
                    for (std::size_t b = 0; b < 3; ++b)
                        v.occTarget[b] *= float(travel.bandGains[b]);
                else
                    v.occTarget = {0, 0, 0}; // no acoustic route between the rooms
            }
        }
    }
    const auto rays = ac.raysPerUpdate - budget;
    acousticStatsValue.raysLastUpdate = rays;
    acousticStatsValue.voicesQueriedLastUpdate = std::uint32_t(scratchQueries.size());
    acousticStatsValue.raysTotal += rays;
    // ---- listener room -> reverb (cydsp::estimateRoomResponse drives the FdnReverb) ----
    if ((now - lastRoomQuery) * 1000.0 >= ac.roomUpdatePeriodMs) {
        lastRoomQuery = now;
        AcousticRoomInfo info;
        if (provider->queryRoom(listenerPosition, info)) {
            cydsp::AcousticRoom room;
            room.id = info.roomId;
            room.volumeCubicMetres = cubicMetresForDsp(info.volume);
            room.surfaceSquareMetres = squareMetresForDsp(info.surfaceArea);
            room.meanAbsorption = info.meanAbsorption;
            cydsp::RoomResponse resp;
            if (cydsp::estimateRoomResponse(room, air, resp) == cydsp::Status::ok) {
                Command c;
                c.type = CommandType::reverbParams;
                for (int b = 0; b < 3; ++b)
                    c.ext.values[b] = cyskalyr::clamp(resp.decaySeconds[std::size_t(b)], .05, 30.0);
                c.ext.values[3] = cyskalyr::clamp(resp.preDelaySeconds * 1000.0, 0.0, 240.0);
                c.ext.values[4] = cyskalyr::clamp(resp.diffusion, 0.0, 1.0);
                c.ext.values[5] = cyskalyr::clamp(resp.wet, 0.0, 1.0);
                c.ext.a = framesFromMs(200);
                if (post(c)) {
                    acousticStatsValue.listenerRoom = info.roomId;
                    acousticStatsValue.reverbDecaySeconds = float(c.ext.values[1]);
                }
            }
        }
    }
}

// ------------------------------------------------------------------ physics audio
PlayingId EngineImpl::startContactVoice(const ImpactSoundRule& rule, const PhysicsMaterialDesc& mat,
                                        const ContactImpactEvent& ev, bool sliding, std::uint32_t& exciter) noexcept {
    exciter = noSlot;
    if (freeExciters.empty())
        return {};
    const auto idx = freeExciters.back();
    freeExciters.pop_back();
    auto& s = exciterSetups[idx];
    s = {};
    s.contact.kind = sliding ? (ev.rolling ? cydsp::ContactKind::rolling : cydsp::ContactKind::sliding)
                             : cydsp::ContactKind::impact;
    // CyDSP works in SI units: kg.cm/s^2 -> N, cm/s -> m/s, cm -> m, kg.cm/s -> N.s.
    s.contact.normalForceNewtons = cyskalyr::clamp(metresForDsp(sliding ? ev.normalForce : 100.f), 0.0, 10000.0);
    s.contact.velocityMetresPerSecond = cyskalyr::clamp(metresForDsp(ev.tangentialSlideSpeed), -100.0, 100.0);
    s.contact.friction = cyskalyr::clamp(double(mat.friction), 0.0, 2.0);
    s.contact.roughness = cyskalyr::clamp(double(mat.roughness), 0.0, 1.0);
    s.contact.roughnessSpacingMetres = cyskalyr::clamp(metresForDsp(mat.roughnessSpacing), 1e-5, 1.0);
    s.contact.massKg = cyskalyr::clamp(double(mat.massKg), 1e-6, 100.0);
    s.contact.stiffnessNewtonsPerMetre = cyskalyr::clamp(double(mat.stiffness), 1.0, 1e9);
    // Force (N) -> output scaling: ~0.25 FS for a 1 N.s impact on a default material.
    s.contact.gain = cyskalyr::clamp(double(mat.gain) * 6e-5, -100.0, 100.0);
    s.fundamentalHz = cyskalyr::clamp(double(mat.fundamentalHz), 20.0, config.sampleRate * .4);
    s.decaySeconds = cyskalyr::clamp(double(mat.decaySeconds), .01, 20.0);
    s.aspect = cyskalyr::clamp(double(mat.aspect), .1, 10.0);
    s.plate = mat.surface == ModalSurfaceKind::plate;
    s.impulse = sliding ? 0.0 : cyskalyr::clamp(metresForDsp(ev.impulse), 0.0, 100.0);
    Command setup;
    setup.type = CommandType::exciterSetup;
    setup.ext.a = idx;
    if (!post(setup)) {
        freeExciters.push_back(idx);
        return {};
    }
    const auto emitter = owner->createEmitter({.position = ev.worldPos});
    VoiceDesc d;
    d.procedural = {ProceduralKind::contact, 0, 1};
    d.bus = rule.bus;
    d.emitter = emitter;
    d.gainDb = rule.volumeDb;
    d.priority = rule.priority;
    d.dopplerEnabled = false;
    pendingExciter = idx;
    Status st;
    const auto id = startVoice(d, st);
    pendingExciter = noSlot;
    if (emitter.valid())
        (void)owner->destroyEmitter(emitter); // the voice keeps the last transform
    if (st != Status::ok) {
        freeExciters.push_back(idx);
        return {};
    }
    exciter = idx;
    return id;
}

void EngineImpl::updatePhysics() noexcept {
    CYPHONYR_TRACE_SCOPE("Physics.update");
    for (auto it = slides.begin(); it != slides.end();) {
        auto& sl = it->second;
        if (!voiceFor(sl.voice)) {
            it = slides.erase(it);
            continue;
        }
        if (now - sl.lastSeen > .25) { // contact silently ended
            Command c;
            c.type = CommandType::exciterRelease;
            c.ext.a = sl.exciter;
            (void)post(c);
            it = slides.erase(it);
            continue;
        }
        if (sl.dirty) {
            Command c;
            c.type = CommandType::exciterContact;
            c.ext.a = sl.exciter;
            c.ext.values[0] = sl.normalForce;
            c.ext.values[1] = sl.speed;
            c.ext.small = sl.rolling ? 1 : 0;
            if (post(c))
                sl.dirty = false;
        }
        ++it;
    }
    physicsStats.activeSlides = std::uint32_t(slides.size());
    physicsStats.activeExciters = config.maxExciters - std::uint32_t(freeExciters.size());
}

void AudioEngine::setAcousticProvider(IAcousticGeometryProvider* p) noexcept {
    if (!impl_)
        return;
    impl_->provider = p;
    if (!p)
        for (auto idx : impl_->denseVoices) {
            auto& v = impl_->voices[idx];
            v.occTarget = {1, 1, 1};
            v.blocked = v.diffraction = false;
            if (v.reflections) {
                v.reflections = 0;
                v.reflectionsDirty = true;
            }
        }
}

Status AudioEngine::setAcousticPortals(std::span<const AcousticRoomInfo> rooms, std::span<const AcousticPortalDesc> portals) {
    if (!impl_)
        return Status::not_initialized;
    try {
        std::vector<cydsp::AcousticRoom> r;
        std::vector<cydsp::AcousticPortal> p;
        for (const auto& i : rooms) {
            cydsp::AcousticRoom room;
            room.id = i.roomId;
            room.volumeCubicMetres = cubicMetresForDsp(i.volume);
            room.surfaceSquareMetres = squareMetresForDsp(i.surfaceArea);
            room.meanAbsorption = i.meanAbsorption;
            r.push_back(room);
        }
        for (const auto& i : portals) {
            cydsp::AcousticPortal portal;
            portal.id = i.id;
            portal.roomA = i.roomA;
            portal.roomB = i.roomB;
            portal.lengthMetres = metresForDsp(i.length);
            portal.opening = i.opening;
            portal.bandGains = i.bandGains;
            portal.medium = impl_->air;
            p.push_back(portal);
        }
        if (auto s = fromDsp(impl_->portals.prepare(r, p)); s != Status::ok)
            return s;
        impl_->hasPortals = !r.empty();
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

AcousticStats AudioEngine::acousticStats() const noexcept {
    return impl_ ? impl_->acousticStatsValue : AcousticStats{};
}
SpatialMode AudioEngine::voiceSpatialMode(PlayingId id) const noexcept {
    if (!impl_)
        return SpatialMode::none;
    const auto* v = impl_->voiceFor(id);
    return v ? v->mode : SpatialMode::none;
}

Status AudioEngine::registerPhysicsMaterial(const PhysicsMaterialDesc& m) {
    if (!impl_)
        return Status::not_initialized;
    if (!m.id.valid() || !(m.fundamentalHz > 0) || !(m.decaySeconds > 0) || !(m.massKg > 0) || !(m.stiffness > 0))
        return Status::invalid_argument;
    impl_->materials[m.id.value] = m;
    return Status::ok;
}
Status AudioEngine::addImpactRule(const ImpactSoundRule& r) {
    if (!impl_)
        return Status::not_initialized;
    if (!r.a.valid() || (!r.contactExciter && !r.cue.valid()))
        return Status::invalid_argument;
    if (impl_->config.mixer.indexOf(r.bus) < 0)
        return Status::not_found;
    impl_->impactRules.push_back(r);
    return Status::ok;
}
PhysicsAudioStats AudioEngine::physicsAudioStats() const noexcept {
    return impl_ ? impl_->physicsStats : PhysicsAudioStats{};
}

Status AudioEngine::onContact(const ContactImpactEvent& ev) noexcept {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    ++e.physicsStats.contactsReceived;
    const ImpactSoundRule* rule = nullptr;
    for (const auto& r : e.impactRules)
        if ((r.a == ev.materialA && (!r.b.valid() || r.b == ev.materialB)) ||
            (r.a == ev.materialB && (!r.b.valid() || r.b == ev.materialA))) {
            rule = &r;
            break;
        }
    if (!rule)
        return Status::not_found;
    const auto matIt = e.materials.find(rule->a.value);
    PhysicsMaterialDesc mat;
    if (matIt != e.materials.end())
        mat = matIt->second;
    auto slide = e.slides.find(ev.contactId);
    if (ev.phase == ContactImpactEvent::Phase::end) {
        if (slide != e.slides.end()) {
            Command c;
            c.type = CommandType::exciterRelease;
            c.ext.a = slide->second.exciter;
            (void)e.post(c);
            e.slides.erase(slide);
        }
        return Status::ok;
    }
    const bool sliding = ev.phase == ContactImpactEvent::Phase::persist && ev.tangentialSlideSpeed >= rule->slideThreshold;
    if (sliding && rule->contactExciter) {
        if (slide != e.slides.end()) {
            auto& s = slide->second;
            s.normalForce = ev.normalForce;
            s.speed = ev.tangentialSlideSpeed;
            s.rolling = ev.rolling;
            s.dirty = true;
            s.lastSeen = e.now;
            return Status::ok;
        }
        std::uint32_t idx = detail::noSlot;
        const auto id = e.startContactVoice(*rule, mat, ev, true, idx);
        if (!id.valid())
            return Status::capacity_exceeded;
        try {
            e.slides[ev.contactId] = {id, idx, ev.normalForce, ev.tangentialSlideSpeed, ev.rolling, false, e.now};
        } catch (const std::bad_alloc&) {
            return Status::out_of_memory;
        }
        return Status::ok;
    }
    if (ev.impulse < rule->minImpulse) {
        ++e.physicsStats.rejectedThreshold;
        return Status::rejected;
    }
    try {
        auto [it, inserted] = e.lastImpact.try_emplace(ev.contactId, -1e300);
        if (!inserted && (e.now - it->second) * 1000.0 < rule->cooldownMs) {
            ++e.physicsStats.rejectedCooldown;
            return Status::rejected;
        }
        it->second = e.now;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    Status result = Status::ok;
    if (rule->contactExciter) {
        std::uint32_t idx = detail::noSlot;
        if (e.startContactVoice(*rule, mat, ev, false, idx).valid())
            ++e.physicsStats.impactsPlayed;
        else
            result = Status::capacity_exceeded;
    }
    if (rule->cue.valid() && e.catalog && e.catalog->cue(rule->cue)) {
        const auto emitter = createEmitter({.position = ev.worldPos});
        const auto inst = e.createInstance(e.catalog, emitter);
        if (auto* i = e.instanceFor(inst)) {
            i->rtpcs[0] = {physicsImpulseRtpc, ev.impulse};
            i->rtpcCount = 1;
            if (e.playCueInto(*i, inst.index, *e.catalog->cue(rule->cue)) == Status::ok)
                ++e.physicsStats.cuesPlayed;
        }
        if (emitter.valid())
            (void)destroyEmitter(emitter);
    }
    return result;
}
} // namespace cyphonyr
