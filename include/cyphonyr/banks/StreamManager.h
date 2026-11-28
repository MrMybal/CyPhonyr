// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Status.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
namespace cyphonyr {
// Source of streamed PCM. read() is only ever called from the streaming I/O thread (or from
// update() in synchronous mode), never from the audio thread.
class IStreamSource {
  public:
    virtual ~IStreamSource() = default;
    [[nodiscard]] virtual std::size_t channels() const noexcept = 0;
    [[nodiscard]] virtual double sampleRate() const noexcept = 0;
    [[nodiscard]] virtual std::uint64_t frames() const noexcept = 0;
    // Reads up to `count` planar frames starting at `firstFrame` into channels[c][0..count).
    [[nodiscard]] virtual Status read(std::uint64_t firstFrame, float* const* channels, std::size_t count,
                                      std::size_t& framesRead) = 0;
};
// In-memory source (banks with SoundStorage::stream, tests). Optional artificial latency
// emulates a slow disk.
class MemoryStreamSource final : public IStreamSource {
  public:
    MemoryStreamSource(std::shared_ptr<const std::vector<float>> planar, std::size_t channels, std::uint64_t frames,
                       double sampleRate, double readLatencyMs = 0);
    [[nodiscard]] std::size_t channels() const noexcept override {
        return channels_;
    }
    [[nodiscard]] double sampleRate() const noexcept override {
        return rate_;
    }
    [[nodiscard]] std::uint64_t frames() const noexcept override {
        return frames_;
    }
    [[nodiscard]] Status read(std::uint64_t first, float* const* out, std::size_t count, std::size_t& got) override;

  private:
    std::shared_ptr<const std::vector<float>> data_;
    std::size_t channels_;
    std::uint64_t frames_;
    double rate_, latencyMs_;
};
using StreamSourceFactory = std::function<std::unique_ptr<IStreamSource>()>;

struct StreamConfig {
    std::uint32_t maxStreams = 32;
    std::uint32_t ringFrames = 96000;   // read-ahead per stream (2 s at 48 kHz)
    std::uint32_t chunkFrames = 4096;   // I/O granularity
    // true: no I/O thread, AudioEngine::update() refills the rings (fully deterministic
    // offline rendering); false: a dedicated read-ahead thread refills them.
    bool synchronous = false;
    std::uint32_t ioPeriodMs = 2;
};
struct StreamStats {
    std::uint32_t activeStreams = 0;
    std::uint64_t underrunFrames = 0, underrunEvents = 0, framesRead = 0;
};

// Lock-free single-producer (I/O) / single-consumer (audio) planar rings, fixed slots.
// Game thread: open/close. I/O thread: fill. Audio thread: consume. The only lock is the
// I/O thread's own wake-up condition, never touched by the audio thread.
class StreamManager {
  public:
    StreamManager();
    ~StreamManager();
    StreamManager(const StreamManager&) = delete;
    StreamManager& operator=(const StreamManager&) = delete;
    // maxBlockFrames: largest audio-thread read (sizes the per-stream resamplers).
    [[nodiscard]] Status start(const StreamConfig&, std::size_t maxChannels = 2, std::size_t maxBlockFrames = 4096);
    void stop() noexcept;
    // ---- game thread ----
    // Opens a stream on a free slot; the ring is prefilled synchronously (no initial
    // underrun). Returns the slot index through `slot`.
    [[nodiscard]] Status open(std::unique_ptr<IStreamSource>, bool loop, std::uint64_t startFrame, std::uint32_t& slot);
    void close(std::uint32_t slot) noexcept;
    void pump() noexcept; // synchronous mode refill (also usable to force a refill)
    [[nodiscard]] StreamStats stats() const noexcept;
    [[nodiscard]] const StreamConfig& config() const noexcept {
        return config_;
    }
    // ---- audio thread ----
    // Copies up to `frames` frames into out[ch] (nullptr out = discard). Missing frames are
    // zero-filled and counted as underrun unless the stream reached its end. Returns false
    // once a non-looping stream is fully consumed.
    bool read(std::uint32_t slot, float* const* out, std::size_t channels, std::size_t frames) noexcept;
    // Variable-rate read through the stream's cydsp::Resampler: `ratio` = source frames per
    // output frame (source/engine rate x pitch x Doppler), clamped to [1/4, 4] and ramped
    // over the block. The resampler is reset after a skip() (the caller fades in).
    bool readResampled(std::uint32_t slot, float* const* out, std::size_t channels, std::size_t frames,
                       double ratio) noexcept;
    // Virtual voices: consumes frames * ratio source frames (fractional accumulator).
    bool skip(std::uint32_t slot, std::size_t frames, double ratio) noexcept;
    static constexpr double minimumRatio = .25, maximumRatio = 4;

  private:
    struct Slot;
    void fill(Slot&) noexcept;
    void run();
    StreamConfig config_;
    std::size_t maxChannels_ = 2, maxBlock_ = 4096;
    std::vector<std::unique_ptr<Slot>> slots_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::mutex wakeMutex_;
    std::condition_variable wake_;
    std::atomic<std::uint64_t> underrunFrames_{0}, underrunEvents_{0}, framesRead_{0};
};
} // namespace cyphonyr
