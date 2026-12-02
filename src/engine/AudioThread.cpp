// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Audio-thread side of the engine. Real-time contract: no allocation, no lock, no I/O,
// no exception. Every container used here was sized by initialize().
#include "engine/EngineImpl.h"
#include "core/Trace.h"
#include <cyskalyr/core/FastMath.h>
#include <cyskalyr/random/Distributions.h>
#include <algorithm>
#include <chrono>
#include <cyskalyr/core/Constants.h>
namespace cyphonyr {
using namespace detail;

namespace {
inline bool sameKey(const AudioVoice& v, VoiceKey k) noexcept {
    return v.active && v.generation == k.generation;
}
} // namespace

void EngineImpl::activateAudioVoice(std::uint32_t index) noexcept {
    auto& v = audioVoices[index];
    v.active = true;
    v.ended = false;
    v.denseIndex = std::uint32_t(audioDense.size());
    audioDense.push_back(index); // capacity reserved: never reallocates
}

void EngineImpl::attachSlot(AudioVoice& v, std::uint32_t index, std::uint32_t slot,
                            std::uint32_t fadeFrames) noexcept {
    auto& s = slots[slot];
    s.owner = index;
    s.fresh = true;
    s.lowpassApplied = -1;
    s.lowpassMono.reset();
    s.lowpassStereo.reset();
    spatial.resetSlot(slot);
    v.slot = slot;
    v.phase = fadeFrames ? SlotPhase::promoting : SlotPhase::steady;
    v.slotGain.jump(fadeFrames ? 0.f : 1.f);
    if (fadeFrames) {
        v.slotGain.set(1.f, fadeFrames);
        ++audioPromotions;
    }
}

void EngineImpl::releaseSlot(AudioVoice& v, std::uint32_t index) noexcept {
    if (v.slot == noSlot)
        return;
    slots[v.slot].owner = noSlot;
    Notification n;
    n.type = NotificationType::slotReleased;
    n.a = v.slot;
    n.b = index;
    n.c = v.generation;
    notify(n);
    v.slot = noSlot;
    v.phase = SlotPhase::none;
    ++audioDemotions;
}

void EngineImpl::endAudioVoice(std::uint32_t index) noexcept {
    auto& v = audioVoices[index];
    if (!v.active)
        return;
    const auto at = v.denseIndex;
    const auto last = audioDense.back();
    audioDense[at] = last;
    audioVoices[last].denseIndex = at;
    audioDense.pop_back();
    Notification n;
    n.type = NotificationType::voiceEnded;
    n.a = index;
    n.b = v.generation;
    n.c = v.slot;
    if (v.slot != noSlot)
        slots[v.slot].owner = noSlot;
    v.slot = noSlot;
    v.active = false;
    notify(n);
}

void EngineImpl::handle(const Command& c) noexcept {
    switch (c.type) {
    case CommandType::debugTone:
        if (c.debugTone.gain > 0 && toneTarget == 0 && toneGain == 0)
            tone.reset();
        (void)tone.setFrequency(c.debugTone.frequencyHz);
        toneTarget = c.debugTone.gain;
        break;
    case CommandType::registerSound:
        if (c.sound.slot < audioSounds.size())
            audioSounds[c.sound.slot] = c.sound.asset;
        break;
    case CommandType::unregisterSound: {
        if (c.sound.slot >= audioSounds.size())
            break;
        for (std::size_t k = 0; k < audioDense.size();) {
            const auto idx = audioDense[k];
            if (audioVoices[idx].soundSlot == c.sound.slot)
                endAudioVoice(idx); // swap-removal: re-examine slot k
            else
                ++k;
        }
        music.forget(audioSounds[c.sound.slot]);
        audioSounds[c.sound.slot] = nullptr;
        Notification n;
        n.type = NotificationType::soundReleased;
        n.a = c.sound.slot;
        notify(n);
        break;
    }
    case CommandType::startVoice: {
        const auto& s = c.start;
        if (s.key.index >= audioVoices.size())
            break;
        auto& v = audioVoices[s.key.index];
        if (v.active)
            endAudioVoice(s.key.index);
        v = AudioVoice{};
        v.generation = s.key.generation;
        v.asset = s.asset;
        v.soundSlot = s.soundSlot;
        v.procedural = s.procedural;
        v.position = s.startPosition;
        v.noise.reseed(0x9E3779B97F4A7C15ull ^ (std::uint64_t(s.key.index) << 17) ^ s.key.generation);
        v.bus = s.bus;
        v.flags = s.flags;
        v.gain.jump(s.fadeInFrames ? 0.f : s.gain);
        if (s.fadeInFrames)
            v.gain.set(s.gain, s.fadeInFrames);
        v.pitch.jump(s.pitchRatio);
        v.send.jump(s.reverbSend);
        v.lowpassHz = s.lowpassHz;
        v.local = s.local;
        v.exciter = s.exciter;
        v.stream = s.stream;
        v.spatial = SpatialTarget{};
        v.spatial.mode = SpatialMode(s.mode);
        v.spatial.local = s.local;
        if (s.asset && s.asset->looping && v.position >= s.asset->loopEnd)
            v.position = s.asset->loopStart;
        activateAudioVoice(s.key.index);
        if (s.physicalSlot != noSlot && s.physicalSlot < slots.size())
            attachSlot(v, s.key.index, s.physicalSlot, 0);
        break;
    }
    case CommandType::voiceParams: {
        const auto& p = c.params;
        if (p.key.index >= audioVoices.size())
            break;
        auto& v = audioVoices[p.key.index];
        if (!sameKey(v, p.key))
            break;
        v.gain.set(p.gain, parameterRampFrames);
        v.pitch.set(p.pitchRatio, parameterRampFrames);
        v.send.set(p.reverbSend, parameterRampFrames);
        v.lowpassHz = p.lowpassHz;
        v.local = p.local;
        v.localVelocity = p.localVelocity;
        v.spatial.mode = SpatialMode(p.mode);
        v.spatial.local = p.local;
        v.spatial.diffraction = p.diffraction != 0;
        v.spatial.edge = {p.edge[0], p.edge[1], p.edge[2], p.edge[3]};
        break;
    }
    case CommandType::voiceReflection: {
        const auto& r = c.reflection;
        if (r.key.index >= audioVoices.size())
            break;
        auto& v = audioVoices[r.key.index];
        if (!sameKey(v, r.key))
            break;
        v.spatial.reflections = std::min<std::uint32_t>(r.count, std::uint32_t(maxReflectionsPerVoice));
        if (r.index < v.spatial.reflections) {
            v.spatial.reflectionDir[r.index] = r.direction;
            v.spatial.reflectionDelay[r.index] = r.delaySeconds;
            v.spatial.reflectionGains[r.index] = {r.gains[0], r.gains[1], r.gains[2]};
        }
        v.spatial.reflectionsDirty = true;
        break;
    }
    case CommandType::exciterSetup:
        if (c.ext.a < exciterSetups.size())
            exciters.setup(c.ext.a, exciterSetups[c.ext.a]);
        break;
    case CommandType::exciterContact:
        exciters.contact(c.ext.a, c.ext.values[0], c.ext.values[1], c.ext.small != 0);
        break;
    case CommandType::exciterRelease:
        exciters.release(c.ext.a);
        break;
    case CommandType::reverbParams: {
        cydsp::FdnParameters p;
        p.decaySeconds = {c.ext.values[0], c.ext.values[1], c.ext.values[2]};
        p.preDelayMs = c.ext.values[3];
        p.diffusion = c.ext.values[4];
        p.wet = c.ext.values[5];
        p.dry = 0;
        mixer.setReverb(p, c.ext.a);
        break;
    }
    case CommandType::stopVoice: {
        const auto& s = c.stop;
        if (s.key.index >= audioVoices.size())
            break;
        auto& v = audioVoices[s.key.index];
        if (!sameKey(v, s.key))
            break;
        if (s.fadeFrames == 0 || v.slot == noSlot) {
            v.ended = true;
            endAudioVoice(s.key.index);
        } else {
            v.stopping = true;
            v.stopStep = v.stopGain / float(s.fadeFrames);
        }
        break;
    }
    case CommandType::promoteVoice: {
        const auto& s = c.slot;
        if (s.slot >= slots.size())
            break;
        bool attached = false;
        if (s.key.index < audioVoices.size()) {
            auto& v = audioVoices[s.key.index];
            if (sameKey(v, s.key) && v.slot == noSlot && slots[s.slot].owner == noSlot) {
                attachSlot(v, s.key.index, s.slot, s.fadeFrames);
                attached = true;
            }
        }
        if (!attached) {
            // Voice ended meanwhile: hand the slot back to the game thread.
            Notification n;
            n.type = NotificationType::slotReleased;
            n.a = s.slot;
            n.b = s.key.index;
            n.c = s.key.generation;
            notify(n);
        }
        break;
    }
    case CommandType::demoteVoice: {
        const auto& s = c.slot;
        if (s.key.index >= audioVoices.size())
            break;
        auto& v = audioVoices[s.key.index];
        if (!sameKey(v, s.key) || v.slot == noSlot)
            break;
        if (s.fadeFrames == 0) {
            releaseSlot(v, s.key.index);
        } else {
            v.phase = SlotPhase::demoting;
            v.slotGain.set(0.f, s.fadeFrames);
        }
        break;
    }
    case CommandType::busVolume:
        mixer.setVolume(c.bus.bus, c.bus.db, c.bus.rampFrames);
        break;
    case CommandType::registerSnapshot:
        mixer.registerSnapshot(c.snapshot.slot, c.snapshot.snapshot);
        break;
    case CommandType::pushSnapshot:
        mixer.pushSnapshot(c.snapshot.slot, c.snapshot.fadeFrames);
        break;
    case CommandType::popSnapshot:
        mixer.popSnapshot(c.snapshot.slot, c.snapshot.fadeFrames);
        break;
    case CommandType::musicTransition:
        music.transition(clock, static_cast<const CompiledSegment*>(c.ext.pointer), MusicSync(c.ext.small), c.ext.a,
                         c.ext.b);
        break;
    case CommandType::musicStem:
        music.setStem(c.ext.a, float(c.ext.values[0]), c.ext.b);
        break;
    case CommandType::musicStinger:
        music.stinger(clock, static_cast<const SoundAsset*>(c.ext.pointer), MusicSync(c.ext.small),
                      float(c.ext.values[0]));
        break;
    case CommandType::musicStop:
        music.stop(c.ext.a);
        break;
    case CommandType::musicForget:
        music.forgetSegment(static_cast<const CompiledSegment*>(c.ext.pointer), c.ext.a);
        break;
    case CommandType::retireSnapshot:
        mixer.retireSnapshot(c.snapshot.slot, c.snapshot.fadeFrames);
        break;
    default:
        break;
    }
}

void EngineImpl::advanceVirtual(AudioVoice& v, std::size_t n) noexcept {
    if (v.stopping || v.exciter != noSlot) { // physical contacts are not worth a virtual clock
        v.ended = true;
        return;
    }
    v.gain.advance(std::uint32_t(n));
    v.send.advance(std::uint32_t(n));
    const double ratio = v.pitch.value;
    v.pitch.advance(std::uint32_t(n));
    if (v.stream != noSlot) { // keep the stream clock running: consume and discard
        if (!streams.skip(v.stream, n, ratio))
            v.ended = true;
        v.streamResampled = v.streamResampled || ratio != 1.0;
        return;
    }
    if (v.asset) {
        v.position += double(n) * ratio;
        if (v.asset->looping) {
            const double length = v.asset->loopEnd - v.asset->loopStart;
            if (v.position >= v.asset->loopEnd)
                v.position = v.asset->loopStart + cyskalyr::fmod(v.position - v.asset->loopStart, length);
        } else if (v.position >= double(v.asset->frames)) {
            v.ended = true;
        }
    } else if (v.procedural.kind == ProceduralKind::sine) {
        v.position = cyskalyr::fmod(v.position + double(n) * v.procedural.frequencyHz * ratio / config.sampleRate, 1.0);
    }
}

void EngineImpl::renderPhysical(AudioVoice& v, std::uint32_t, std::size_t n) noexcept {
    auto& slot = slots[v.slot];
    const bool isSpatial = (v.flags & voiceSpatial) != 0;
    auto sourceBlock = slot.source.block(n);
    std::size_t sc = 1;
    // ---- 1. source ----
    if (v.stream != noSlot) {
        sc = v.asset ? v.asset->channels : 1;
        float* ptrs[2] = {sourceBlock.channel(0).data(), sourceBlock.channel(1).data()};
        const double ratio = v.pitch.value;
        v.streamResampled = v.streamResampled || ratio != 1.0;
        const bool more = v.streamResampled ? streams.readResampled(v.stream, ptrs, sc, n, ratio)
                                            : streams.read(v.stream, ptrs, sc, n);
        if (!more)
            v.ended = true;
    } else if (v.asset) {
        sc = v.asset->channels;
        const double ratio = v.pitch.value;
        cydsp::AudioBlock<float> dst(sourceBlock.channelData(), sc, n);
        std::size_t inside = 0;
        const auto interp = ratio == 1.0 ? cydsp::SampleInterpolation::linear
                                         : cydsp::SampleInterpolation::bandLimited;
        if (v.asset->data.render(v.position, ratio, interp, dst, inside) != cydsp::Status::ok) {
            v.ended = true;
            return;
        }
        if (!v.asset->looping && inside < n)
            v.ended = true;
    } else {
        auto z = sourceBlock.channel(0);
        const float amp = v.procedural.amplitude;
        switch (v.procedural.kind) {
        case ProceduralKind::sine: {
            const double inc = v.procedural.frequencyHz * v.pitch.value / config.sampleRate;
            double ph = v.position;
            // fast::sin: audio samples are mixed into this block and forgotten; the phase itself
            // (v.position, the voice clock) stays exact. The exact sine would cost ~240 us per
            // 64 voices x 256 frames, 4.5 % of the audio budget.
            for (std::size_t i = 0; i < n; ++i) {
                z[i] = amp * float(cyskalyr::fast::sin(cyskalyr::Constants<double>::twoPi * ph));
                ph += inc;
                if (ph >= 1)
                    ph -= 1;
            }
            v.position = ph;
            break;
        }
        case ProceduralKind::noise:
            for (std::size_t i = 0; i < n; ++i)
                z[i] = amp * cyskalyr::uniformSigned<float>(v.noise);
            break;
        case ProceduralKind::dc:
            std::fill(z.begin(), z.begin() + std::ptrdiff_t(n), amp);
            break;
        case ProceduralKind::contact:
            if (exciters.render(v.exciter, z.data(), n))
                v.ended = true;
            if (amp != 1.f)
                for (std::size_t i = 0; i < n; ++i)
                    z[i] *= amp;
            break;
        case ProceduralKind::none:
            std::fill(z.begin(), z.begin() + std::ptrdiff_t(n), 0.f);
            break;
        }
    }
    v.pitch.advance(std::uint32_t(n));
    // Spatial voices are rendered from a mono source (stereo assets are downmixed).
    if (isSpatial && sc == 2) {
        auto l = sourceBlock.channel(0), r = sourceBlock.channel(1);
        for (std::size_t i = 0; i < n; ++i)
            l[i] = .5f * (l[i] + r[i]);
        sc = 1;
    }
    // ---- 2. per-sample gain: instance * stop fade * promotion/demotion fade ----
    float* ch0 = sourceBlock.channel(0).data();
    float* ch1 = sc == 2 ? sourceBlock.channel(1).data() : nullptr;
    for (std::size_t i = 0; i < n; ++i) {
        float g = v.gain.next() * v.slotGain.next();
        if (v.stopping) {
            v.stopGain = cyskalyr::max(0.f, v.stopGain - v.stopStep);
            g *= v.stopGain;
        }
        ch0[i] *= g;
        if (ch1)
            ch1[i] *= g;
    }
    if (v.stopping && v.stopGain <= 0)
        v.ended = true;
    // ---- 3. optional lowpass (occlusion / RTPC) ----
    if (v.lowpassHz > 0 && v.lowpassHz < config.sampleRate * .45) {
        auto& f = sc == 2 ? slot.lowpassStereo : slot.lowpassMono;
        if (cyskalyr::abs(v.lowpassHz - slot.lowpassApplied) > slot.lowpassApplied * .005f) {
            (void)f.setParameters(v.lowpassHz, .70710678, cydsp::TptFilterMode::lowPass);
            slot.lowpassApplied = v.lowpassHz;
        }
        cydsp::AudioBlock<float> blk(sourceBlock.channelData(), sc, n);
        (void)f.process(blk, blk);
    }
    // ---- 4. spatialisation (HRTF / NeuralHRTF / HOA / VBAP + acoustics) into the bus ----
    auto bus = mixer.input(v.bus);
    if (isSpatial) {
        spatial.render(v.slot, v.spatial, ch0, n, v.bus, mixer);
        v.spatial.reflectionsDirty = false;
    } else if (sc == 2) {
        auto L = bus.channel(0), R = bus.channel(1);
        for (std::size_t i = 0; i < n; ++i) {
            L[i] += ch0[i];
            R[i] += ch1[i];
        }
    } else {
        auto L = bus.channel(0), R = bus.channel(1);
        for (std::size_t i = 0; i < n; ++i) {
            const float x = ch0[i] * .70710678f;
            L[i] += x;
            R[i] += x;
        }
    }
    slot.fresh = false;
    // ---- 5. voice-level reverb send ----
    const int reverb = mixer.reverbBus();
    const float sendStart = v.send.value;
    v.send.advance(std::uint32_t(n));
    if (reverb >= 0 && (sendStart > 0 || v.send.value > 0)) {
        auto rb = mixer.input(reverb);
        const float ds = (v.send.value - sendStart) / float(n);
        for (std::size_t i = 0; i < n; ++i) {
            const float x = (ch1 ? .5f * (ch0[i] + ch1[i]) : ch0[i]) * (sendStart + ds * float(i + 1));
            for (std::size_t ch = 0; ch < channels; ++ch)
                rb.channel(ch)[i] += x;
        }
    }
    if (v.phase == SlotPhase::promoting && v.slotGain.remaining == 0)
        v.phase = SlotPhase::steady;
}

void EngineImpl::renderVoices(std::size_t n) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.voices");
    for (std::size_t k = 0; k < audioDense.size();) {
        const auto idx = audioDense[k];
        auto& v = audioVoices[idx];
        if (v.slot != noSlot)
            renderPhysical(v, idx, n);
        else
            advanceVirtual(v, n);
        if (v.ended) {
            endAudioVoice(idx);
            continue;
        }
        if (v.phase == SlotPhase::demoting && v.slotGain.remaining == 0)
            releaseSlot(v, idx);
        ++k;
    }
}

void EngineImpl::publishTelemetry(cydsp::AudioBlock<float> master, std::size_t n) noexcept {
    (void)truePeak.process(master);
    (void)level.process(master);
    telemetryFrames += n;
    if (telemetryFrames < telemetryPeriodFrames)
        return;
    telemetryFrames = 0;
    Telemetry t;
    std::uint32_t physical = 0;
    for (const auto& s : slots)
        physical += s.owner != noSlot;
    t.physicalVoices = physical;
    t.totalVoices = std::uint32_t(audioDense.size());
    t.virtualVoices = t.totalVoices - std::min(t.totalVoices, physical);
    for (std::size_t ch = 0; ch < 2 && ch < channels; ++ch) {
        t.masterTruePeakDbtp[ch] = float(cyskalyr::max(-160.0, truePeak.truePeakDbtp(ch)));
        const double rms = level.levels(ch).rms;
        t.masterRmsDb[ch] = gainToDb(float(rms));
    }
    t.limiterReductionDb = mixer.limiterReductionDb();
    for (std::size_t r = 0; r < maxTelemetryDuckers; ++r)
        t.duckingDb[r] = mixer.duckDb(r);
    t.framesRendered = counters.frames.load(std::memory_order_relaxed) + n;
    t.blocksRendered = counters.blocks.load(std::memory_order_relaxed) + 1;
    t.lastBlockNanoseconds = lastBlockNs;
    t.maxBlockNanoseconds = maxBlockNs;
    t.promotions = audioPromotions;
    t.demotions = audioDemotions;
    for (const auto& s : slots) {
        if (s.owner == noSlot)
            continue;
        const auto& v = audioVoices[s.owner];
        if (v.exciter != noSlot)
            ++t.contactVoices;
        if (!(v.flags & voiceSpatial))
            continue;
        switch (v.spatial.mode) {
        case SpatialMode::hrtf:
            ++t.hrtfVoices;
            break;
        case SpatialMode::neuralHrtf:
            ++t.neuralVoices;
            break;
        case SpatialMode::hoa:
            ++t.hoaVoices;
            break;
        case SpatialMode::vbap:
            ++t.vbapVoices;
            break;
        case SpatialMode::none:
            break;
        }
    }
    CYPHONYR_TRACE_VALUE(trace::physicalVoices, t.physicalVoices);
    CYPHONYR_TRACE_VALUE(trace::virtualVoices, t.virtualVoices);
    CYPHONYR_TRACE_VALUE(trace::blockTime, t.lastBlockNanoseconds);
    CYPHONYR_TRACE_VALUE(trace::masterPeak, std::max(t.masterTruePeakDbtp[0], t.masterTruePeakDbtp[1]));
    CYPHONYR_TRACE_VALUE(trace::masterRms, std::max(t.masterRmsDb[0], t.masterRmsDb[1]));
    CYPHONYR_TRACE_VALUE(trace::limiterReduction, t.limiterReductionDb);
    CYPHONYR_TRACE_VALUE(trace::promotions, t.promotions);
    CYPHONYR_TRACE_VALUE(trace::demotions, t.demotions);
    (void)telemetryQueue.push(t);
    truePeak.reset();
}

Status EngineImpl::renderBlock(cydsp::AudioBlock<float> out, std::size_t offset, std::size_t n) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.block");
    const auto t0 = std::chrono::steady_clock::now();
    Command c;
    while (toAudio.pop(c))
        handle(c);
    mixer.beginBlock(n);
    spatial.beginBlock(n);
    renderVoices(n);
    music.render(clock, n, mixer, toGame);
    spatial.finishBlock(mixer);
    if (toneGain != 0 || toneTarget != 0) {
        auto scratch = toneScratch.block(n);
        (void)tone.process(scratch);
        const float step = 1.f / float(cyskalyr::max(1.0, config.sampleRate * .005));
        auto src = scratch.channel(0);
        auto master = mixer.input(mixer.root());
        for (std::size_t i = 0; i < n; ++i) {
            if (toneGain < toneTarget)
                toneGain = cyskalyr::min(toneTarget, toneGain + step);
            else if (toneGain > toneTarget)
                toneGain = cyskalyr::max(toneTarget, toneGain - step);
            const float x = src[i] * toneGain;
            for (std::size_t ch = 0; ch < channels; ++ch)
                master.channel(ch)[i] += x;
        }
    }
    auto block = out.subBlock(offset, n);
    const Status status = mixer.process(block);
    for (std::uint32_t released; mixer.takeReleased(released);) {
        Notification rn;
        rn.type = NotificationType::snapshotReleased;
        rn.a = released;
        notify(rn);
    }
    if (status != Status::ok)
        for (std::size_t ch = 0; ch < channels; ++ch)
            std::fill(block.channel(ch).begin(), block.channel(ch).end(), 0.f);
    const auto ns = std::uint64_t(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
    lastBlockNs = ns;
    maxBlockNs = std::max(maxBlockNs, ns);
    publishTelemetry(block, n);
    counters.frames.fetch_add(n, std::memory_order_relaxed);
    counters.blocks.fetch_add(1, std::memory_order_relaxed);
    clock += n;
    return status;
}
} // namespace cyphonyr
