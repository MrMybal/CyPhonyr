// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/engine/AudioEngine.h"
#include "core/Trace.h"
#include "core/DspFrame.h"
#include "engine/EngineImpl.h"
#include <algorithm>
#include <new>
namespace cyphonyr {
using namespace detail;

Status EngineImpl::initialize(const EngineConfig& c) {
    if (!(c.sampleRate >= 8000 && c.sampleRate <= 384000) || c.blockFrames == 0 ||
        c.blockFrames > 8192 || c.maxPhysicalVoices == 0 || c.maxPhysicalVoices > 1024 ||
        c.maxVirtualVoices < c.maxPhysicalVoices || c.maxVirtualVoices > (1u << 20) ||
        c.commandQueueCapacity < 64 || c.maxSounds == 0 || c.maxEmitters == 0 ||
        c.maxSnapshots == 0 || !(c.parameterRampMs >= 0))
        return Status::invalid_argument;
    config = c;
    channels = outputChannelCount(c.outputMode);
    parameterRampFrames = framesFromMs(c.parameterRampMs);
    if (auto s = toAudio.prepare(c.commandQueueCapacity); s != Status::ok)
        return s;
    if (auto s = toGame.prepare(c.commandQueueCapacity); s != Status::ok)
        return s;
    if (auto s = telemetryQueue.prepare(64); s != Status::ok)
        return s;
    if (auto s = mixer.prepare(c.mixer, c.sampleRate, c.blockFrames, channels, c.maxSnapshots);
        s != Status::ok)
        return s;

    // ---- game side ----
    sounds.resize(c.maxSounds);
    freeSoundSlots.resize(c.maxSounds);
    for (std::uint32_t i = 0; i < c.maxSounds; ++i)
        freeSoundSlots[i] = c.maxSounds - 1 - i;
    emitters.resize(c.maxEmitters);
    freeEmitters.resize(c.maxEmitters);
    for (std::uint32_t i = 0; i < c.maxEmitters; ++i)
        freeEmitters[i] = c.maxEmitters - 1 - i;
    for (std::size_t i = 1; i < listeners.size(); ++i)
        listeners[i].active = false;
    (void)voicePool.prepare(c.maxVirtualVoices);
    voices.resize(c.maxVirtualVoices);
    busGains.resize(c.mixer.buses.size());
    for (std::size_t i = 0; i < busGains.size(); ++i)
        busGains[i] = dbToGain(c.mixer.buses[i].volumeDb);
    denseVoices.reserve(c.maxVirtualVoices);
    freeSlots.resize(c.maxPhysicalVoices);
    for (std::uint32_t i = 0; i < c.maxPhysicalVoices; ++i)
        freeSlots[i] = c.maxPhysicalVoices - 1 - i;
    snapshotTable.resize(c.maxSnapshots);
    if (auto s = selector.prepare(c.maxVirtualVoices); s != Status::ok)
        return s;
    scratchScores.resize(c.maxVirtualVoices);
    scratchAudible.resize(c.maxVirtualVoices);
    scratchPhysical.resize(c.maxVirtualVoices);
    scratchSelected.resize(c.maxVirtualVoices);
    scratchCandidates.reserve(c.maxVirtualVoices);
    groups.reserve(256);
    (void)instancePool.prepare(c.maxVirtualVoices);
    instances.resize(c.maxVirtualVoices);
    denseInstances.reserve(c.maxVirtualVoices);
    scratchLeaves.reserve(256);
    {
        const int musicBus = c.mixer.indexOf(buses::music);
        if (auto s = music.prepare(c.sampleRate, c.blockFrames, std::uint16_t(musicBus >= 0 ? musicBus : mixer.root()));
            s != Status::ok)
            return s;
    }

    // ---- audio side ----
    audioVoices.resize(c.maxVirtualVoices);
    audioDense.reserve(c.maxVirtualVoices);
    audioSounds.assign(c.maxSounds, nullptr);
    slots.resize(c.maxPhysicalVoices);
    const cydsp::ProcessSpec mono{c.sampleRate, c.blockFrames, 1};
    const cydsp::ProcessSpec stereo{c.sampleRate, c.blockFrames, 2};
    const cydsp::ProcessSpec out{c.sampleRate, c.blockFrames, channels};
    for (auto& slot : slots) {
        if (auto s = fromDsp(slot.source.resize(2, c.blockFrames)); s != Status::ok)
            return s;
        if (auto s = fromDsp(slot.mono.resize(1, c.blockFrames)); s != Status::ok)
            return s;
        if (auto s = fromDsp(slot.lowpassMono.prepare(mono)); s != Status::ok)
            return s;
        if (auto s = fromDsp(slot.lowpassStereo.prepare(stereo)); s != Status::ok)
            return s;
    }
    if (auto s = spatial.prepare(c.spatial, c.outputMode, c.sampleRate, c.blockFrames, c.maxPhysicalVoices, c.mixer,
                                 c.acoustics);
        s != Status::ok)
        return s;
    if (auto s = exciters.prepare(c.sampleRate, c.blockFrames, c.maxExciters); s != Status::ok)
        return s;
    exciterSetups.assign(c.maxExciters, {});
    freeExciters.resize(c.maxExciters);
    for (std::uint32_t i = 0; i < c.maxExciters; ++i)
        freeExciters[i] = c.maxExciters - 1 - i;
    if (!doppler.prepare(c.spatial.speedOfSound, c.spatial.dopplerIntensity, c.spatial.dopplerMaxSemitones))
        return Status::invalid_argument;
    if (auto s = fromDsp(cydsp::airMedium(c.spatial.temperatureCelsius, c.spatial.humidityPercent, air)); s != Status::ok)
        return s;
    air.speedMetresPerSecond = metresForDsp(c.spatial.speedOfSound);
    scratchNearest.reserve(c.maxVirtualVoices);
    scratchQueries.reserve(c.acoustics.raysPerUpdate + 1);
    scratchResults.reserve(c.acoustics.raysPerUpdate + 1);
    scratchQueryVoice.reserve(c.acoustics.raysPerUpdate + 1);
    if (auto s = streams.start(c.streaming, 2, c.blockFrames); s != Status::ok)
        return s;
    if (auto s = fromDsp(tone.prepare(mono)); s != Status::ok)
        return s;
    if (auto s = fromDsp(toneScratch.resize(1, c.blockFrames)); s != Status::ok)
        return s;
    tone.setWaveform(cydsp::Waveform::sine);
    (void)tone.setFrequency(1000);
    tone.reset();
    if (auto s = fromDsp(truePeak.prepare(out, 4)); s != Status::ok)
        return s;
    telemetryPeriodFrames = std::max<std::uint64_t>(c.blockFrames, framesFromMs(c.telemetryPeriodMs));
    if (auto s = fromDsp(level.prepare(out, std::size_t(telemetryPeriodFrames))); s != Status::ok)
        return s;
    return Status::ok;
}

AudioEngine::AudioEngine() = default;
AudioEngine::~AudioEngine() {
    shutdown();
}

Status AudioEngine::initialize(const EngineConfig& config) {
    CYPHONYR_TRACE_SCOPE("Engine.initialize");
    if (impl_)
        return Status::already_initialized;
    try {
        auto impl = std::make_unique<EngineImpl>();
        impl->owner = this;
        if (auto s = impl->initialize(config); s != Status::ok)
            return s;
        impl_ = std::move(impl);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    } catch (...) {
        return Status::dsp_error;
    }
}

void AudioEngine::shutdown() noexcept {
    CYPHONYR_TRACE_SCOPE("Engine.shutdown");
    impl_.reset();
}
bool AudioEngine::initialized() const noexcept {
    return impl_ != nullptr;
}
const EngineConfig& AudioEngine::config() const noexcept {
    static const EngineConfig defaults{};
    return impl_ ? impl_->config : defaults;
}
std::size_t AudioEngine::outputChannels() const noexcept {
    return impl_ ? impl_->channels : 0;
}
double AudioEngine::gameTime() const noexcept {
    return impl_ ? impl_->now : 0;
}

Status AudioEngine::setDebugTone(double frequencyHz, float gainDb) noexcept {
    if (!impl_)
        return Status::not_initialized;
    if (!(frequencyHz > 0 && frequencyHz < impl_->config.sampleRate * .5))
        return Status::invalid_argument;
    Command c;
    c.type = CommandType::debugTone;
    c.debugTone = {frequencyHz, dbToGain(gainDb)};
    return impl_->post(c) ? Status::ok : Status::queue_full;
}

Status AudioEngine::renderAudioBlock(cydsp::AudioBlock<float> out) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.render");
    if (!impl_)
        return Status::not_initialized;
    if (!out.isValid() || out.channels() != impl_->channels)
        return Status::invalid_argument;
    const std::size_t total = out.frames(), quantum = impl_->config.blockFrames;
    Status result = Status::ok;
    for (std::size_t offset = 0; offset < total;) {
        const auto n = std::min(quantum, total - offset);
        if (auto s = impl_->renderBlock(out, offset, n); s != Status::ok)
            result = s;
        offset += n;
    }
    return result;
}

Status AudioEngine::renderOffline(cydsp::AudioBuffer<float>& out, std::size_t numFrames) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.renderOffline");
    if (!impl_)
        return Status::not_initialized;
    if (numFrames == 0)
        return Status::ok;
    auto block = out.block(numFrames);
    if (block.frames() != numFrames)
        return Status::invalid_argument;
    return renderAudioBlock(block);
}

std::uint64_t AudioEngine::renderedFrames() const noexcept {
    return impl_ ? impl_->counters.frames.load(std::memory_order_relaxed) : 0;
}
} // namespace cyphonyr
