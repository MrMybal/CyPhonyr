// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
// CyPhonyr::Device target: hardware output through CyAudioCore::Devices (miniaudio).
// Never links CyAudioCore::Plugins, MIDI routing or the plugin worker.
#include "cyphonyr/engine/AudioEngine.h"
#include <memory>
#include <string>
#include <vector>
namespace cyphonyr {
struct OutputDeviceInfo {
    std::string id, name;
    bool isDefault = false;
};
struct DeviceHostConfig {
    std::string outputId;          // empty = system default output
    std::uint32_t periodFrames = 256;
    bool exclusive = false;
    // Uses the miniaudio null backend: a real callback thread with no sound card at all.
    bool nullBackend = false;
};
struct DeviceHostStats {
    std::uint32_t callbacks = 0, callbackErrors = 0, deadlineMisses = 0, xruns = 0;
    std::uint64_t maximumCallbackNanoseconds = 0;
};
// Opens an output stream whose real-time callback calls AudioEngine::renderAudioBlock().
class AudioDeviceHost {
  public:
    AudioDeviceHost();
    ~AudioDeviceHost();
    AudioDeviceHost(const AudioDeviceHost&) = delete;
    AudioDeviceHost& operator=(const AudioDeviceHost&) = delete;

    [[nodiscard]] static Status enumerateOutputs(std::vector<OutputDeviceInfo>&, bool nullBackend = false);
    // The engine must be initialized and outlive the host (or close() first).
    [[nodiscard]] Status open(AudioEngine&, const DeviceHostConfig& = {});
    [[nodiscard]] Status start() noexcept;
    [[nodiscard]] Status stop() noexcept;
    void close() noexcept;
    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] bool running() const noexcept;
    [[nodiscard]] std::uint32_t deviceSampleRate() const noexcept;
    [[nodiscard]] DeviceHostStats stats() const noexcept;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace cyphonyr
