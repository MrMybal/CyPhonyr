// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/device/AudioDeviceHost.h"
#include "core/Trace.h"
#include <cyaudio/io/AudioDevice.h>
#include <algorithm>
namespace cyphonyr {
struct AudioDeviceHost::State {
    cyaudio::AudioDeviceContext context;
    cyaudio::AudioDevice device;
    AudioEngine* engine = nullptr;
    bool open = false;
    static cyaudio::Status callback(void* user, cydsp::AudioBlock<const float>,
                                    cydsp::AudioBlock<float> out, std::uint64_t) noexcept {
        CYPHONYR_TRACE_SCOPE("Device.callback");
        auto* self = static_cast<State*>(user);
        const auto s = self->engine->renderAudioBlock(out);
        if (s != Status::ok) {
            CYPHONYR_TRACE_LOG(Error, "Device", "Audio callback render failed");
            for (std::size_t ch = 0; ch < out.channels(); ++ch)
                for (auto& v : out.channel(ch))
                    v = 0;
            return cyaudio::Status::invalid_argument;
        }
        return cyaudio::Status::ok;
    }
};

AudioDeviceHost::AudioDeviceHost() : state_(std::make_unique<State>()) {}
AudioDeviceHost::~AudioDeviceHost() {
    close();
}

Status AudioDeviceHost::enumerateOutputs(std::vector<OutputDeviceInfo>& out, bool nullBackend) {
    out.clear();
    cyaudio::AudioDeviceContext context;
    cyaudio::AudioContextOptions options;
    if (nullBackend)
        options.backend = cyaudio::AudioBackend::nullDevice;
    if (auto s = context.prepare(options); s != cyaudio::Status::ok)
        return fromDsp(s);
    std::vector<cyaudio::AudioDeviceInfo> devices;
    if (auto s = context.enumerate(devices); s != cyaudio::Status::ok)
        return fromDsp(s);
    for (const auto& d : devices)
        if (!d.input)
            out.push_back({d.id, d.name, d.isDefault});
    return Status::ok;
}

Status AudioDeviceHost::open(AudioEngine& engine, const DeviceHostConfig& config) {
    CYPHONYR_TRACE_SCOPE("Device.open");
    if (!engine.initialized())
        return Status::not_initialized;
    if (state_->open)
        return Status::already_initialized;
    cyaudio::AudioContextOptions options;
    if (config.nullBackend)
        options.backend = cyaudio::AudioBackend::nullDevice;
    if (auto s = state_->context.prepare(options); s != cyaudio::Status::ok)
        return Status::device_error;
    cyaudio::AudioDeviceConfig dc;
    dc.outputId = config.outputId;
    dc.sampleRate = static_cast<std::uint32_t>(engine.config().sampleRate);
    dc.periodFrames = config.periodFrames;
    dc.inputChannels = 0;
    dc.outputChannels = engine.outputChannels();
    dc.maxCallbackFrames = std::max<std::size_t>(config.periodFrames * 4, 4096);
    dc.access = config.exclusive ? cyaudio::AudioAccess::exclusive : cyaudio::AudioAccess::shared;
    dc.diagnostics = true;
    state_->engine = &engine;
    if (auto s = state_->device.open(state_->context, dc, &State::callback, state_.get());
        s != cyaudio::Status::ok)
        return Status::device_error;
    if (state_->device.sampleRate() != dc.sampleRate) {
        state_->device.close();
        return Status::unsupported;
    }
    state_->open = true;
    return Status::ok;
}

Status AudioDeviceHost::start() noexcept {
    CYPHONYR_TRACE_SCOPE("Device.start");
    if (!state_->open)
        return Status::not_initialized;
    return state_->device.start() == cyaudio::Status::ok ? Status::ok : Status::device_error;
}
Status AudioDeviceHost::stop() noexcept {
    CYPHONYR_TRACE_SCOPE("Device.stop");
    if (!state_->open)
        return Status::not_initialized;
    return state_->device.stop() == cyaudio::Status::ok ? Status::ok : Status::device_error;
}
void AudioDeviceHost::close() noexcept {
    if (state_ && state_->open) {
        (void)state_->device.stop();
        state_->device.close();
        state_->open = false;
    }
}
bool AudioDeviceHost::isOpen() const noexcept {
    return state_->open;
}
bool AudioDeviceHost::running() const noexcept {
    return state_->open && state_->device.running();
}
std::uint32_t AudioDeviceHost::deviceSampleRate() const noexcept {
    return state_->open ? state_->device.sampleRate() : 0;
}
DeviceHostStats AudioDeviceHost::stats() const noexcept {
    DeviceHostStats r;
    if (!state_->open)
        return r;
    const auto d = state_->device.diagnostics();
    r.callbacks = d.callbacks;
    r.callbackErrors = d.callbackErrors;
    r.deadlineMisses = d.deadlineMisses;
    r.xruns = d.deviceXruns;
    r.maximumCallbackNanoseconds = d.maximumDurationNanoseconds;
    return r;
}
} // namespace cyphonyr
