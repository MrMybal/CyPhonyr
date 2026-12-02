// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/banks/StreamManager.h"
#include "core/Trace.h"
#include <cydsp/processors/Resampler.h>
#include <cyskalyr/core/Scalar.h>
#include <algorithm>
#include <chrono>
#include <new>
namespace cyphonyr {
MemoryStreamSource::MemoryStreamSource(std::shared_ptr<const std::vector<float>> planar, std::size_t channels,
                                       std::uint64_t frames, double rate, double latencyMs)
    : data_(std::move(planar)), channels_(channels), frames_(frames), rate_(rate), latencyMs_(latencyMs) {}

Status MemoryStreamSource::read(std::uint64_t first, float* const* out, std::size_t count, std::size_t& got) {
    got = 0;
    if (latencyMs_ > 0)
        std::this_thread::sleep_for(std::chrono::microseconds(std::int64_t(latencyMs_ * 1000)));
    if (!data_ || first >= frames_)
        return Status::end_of_stream;
    got = std::size_t(std::min<std::uint64_t>(count, frames_ - first));
    for (std::size_t ch = 0; ch < channels_; ++ch) {
        const float* src = data_->data() + ch * frames_ + first;
        std::copy(src, src + got, out[ch]);
    }
    return Status::ok;
}

enum SlotState : int { slotFree = 0, slotActive = 1, slotClosing = 2 };
struct StreamManager::Slot {
    std::atomic<int> state{slotFree};
    std::mutex io; // game <-> I/O thread only; the audio thread never takes it
    std::unique_ptr<IStreamSource> source;
    std::vector<float> ring; // planar: channel c at [c * capacity]
    std::size_t channels = 0, capacity = 0;
    std::atomic<std::uint64_t> written{0}, consumed{0};
    std::atomic<bool> eof{false};
    std::uint64_t position = 0; // next source frame (I/O side)
    bool loop = false;
    std::vector<float> chunk;
    std::vector<float*> chunkPtr;
    // audio-thread variable-rate reader
    cydsp::Resampler<float> resampler;
    std::vector<float> in, out; // 2 x maxIn / 2 x maxBlock planar scratch
    std::size_t maxIn = 0;
    bool resampling = false;
    double skipAccumulator = 0;
};

StreamManager::StreamManager() = default;
StreamManager::~StreamManager() {
    stop();
}

Status StreamManager::start(const StreamConfig& cfg, std::size_t maxChannels, std::size_t maxBlockFrames) {
    stop();
    if (cfg.maxStreams == 0 || cfg.ringFrames < 64 || cfg.chunkFrames == 0 || cfg.chunkFrames > cfg.ringFrames ||
        maxChannels == 0 || maxChannels > 8)
        return Status::invalid_argument;
    config_ = cfg;
    maxChannels_ = maxChannels;
    maxBlock_ = std::max<std::size_t>(16, maxBlockFrames);
    try {
        slots_.clear();
        for (std::uint32_t i = 0; i < cfg.maxStreams; ++i) {
            auto s = std::make_unique<Slot>();
            s->ring.assign(std::size_t(cfg.ringFrames) * maxChannels, 0.f);
            s->chunk.assign(std::size_t(cfg.chunkFrames) * maxChannels, 0.f);
            s->chunkPtr.resize(maxChannels);
            s->maxIn = std::size_t(double(maxBlock_) * maximumRatio) + 64;
            s->in.assign(2 * s->maxIn, 0.f);
            s->out.assign(2 * maxBlock_, 0.f);
            cydsp::ResampleSpec spec;
            spec.inputRate = spec.outputRate = 48000; // pure variable-ratio mode
            spec.channels = 2;
            spec.maxInputFrames = s->maxIn;
            spec.maxOutputFrames = maxBlock_;
            spec.minimumRatio = minimumRatio;
            spec.maximumRatio = maximumRatio;
            spec = cydsp::resampleSpecForQuality(spec, cydsp::ResampleQuality::economy);
            if (auto r = fromDsp(s->resampler.prepare(spec)); r != Status::ok)
                return r;
            slots_.push_back(std::move(s));
        }
        if (!cfg.synchronous) {
            running_ = true;
            thread_ = std::thread([this] { run(); });
        }
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    } catch (const std::system_error&) {
        running_ = false;
        return Status::unsupported;
    }
    return Status::ok;
}

void StreamManager::stop() noexcept {
    if (running_.exchange(false)) {
        {
            std::lock_guard<std::mutex> lock(wakeMutex_);
        }
        wake_.notify_all();
        if (thread_.joinable())
            thread_.join();
    }
    for (auto& s : slots_) {
        std::lock_guard<std::mutex> lock(s->io);
        s->source.reset();
        s->state = slotFree;
    }
}

void StreamManager::fill(Slot& s) noexcept {
    const int state = s.state.load(std::memory_order_acquire);
    if (state == slotClosing) {
        s.source.reset(); // freed on the I/O side, never on the audio thread
        s.written.store(0, std::memory_order_relaxed);
        s.consumed.store(0, std::memory_order_relaxed);
        s.eof.store(false, std::memory_order_relaxed);
        s.state.store(slotFree, std::memory_order_release);
        return;
    }
    if (state != slotActive || !s.source || s.eof.load(std::memory_order_relaxed))
        return;
    const std::uint64_t total = s.source->frames();
    for (int guard = 0; guard < 1024; ++guard) {
        const std::uint64_t used = s.written.load(std::memory_order_relaxed) - s.consumed.load(std::memory_order_acquire);
        const std::size_t space = s.capacity - std::size_t(used);
        if (space < std::min<std::size_t>(config_.chunkFrames, s.capacity))
            return;
        if (s.position >= total) {
            if (!s.loop || total == 0) {
                s.eof.store(true, std::memory_order_release);
                return;
            }
            s.position = 0;
        }
        const std::size_t want = std::size_t(std::min<std::uint64_t>(std::min<std::size_t>(config_.chunkFrames, space), total - s.position));
        for (std::size_t ch = 0; ch < s.channels; ++ch)
            s.chunkPtr[ch] = s.chunk.data() + ch * config_.chunkFrames;
        std::size_t got = 0;
        const auto st = s.source->read(s.position, s.chunkPtr.data(), want, got);
        if (st != Status::ok || got == 0) {
            s.eof.store(true, std::memory_order_release);
            return;
        }
        const std::uint64_t w = s.written.load(std::memory_order_relaxed);
        for (std::size_t ch = 0; ch < s.channels; ++ch) {
            float* ring = s.ring.data() + ch * s.capacity;
            for (std::size_t i = 0; i < got; ++i)
                ring[(w + i) % s.capacity] = s.chunkPtr[ch][i];
        }
        s.position += got;
        s.written.store(w + got, std::memory_order_release);
        framesRead_.fetch_add(got, std::memory_order_relaxed);
    }
}

Status StreamManager::open(std::unique_ptr<IStreamSource> src, bool loop, std::uint64_t start, std::uint32_t& slotOut) {
    if (!src || src->channels() == 0 || src->channels() > maxChannels_)
        return Status::invalid_argument;
    for (std::uint32_t i = 0; i < slots_.size(); ++i) {
        auto& s = *slots_[i];
        if (s.state.load(std::memory_order_acquire) != slotFree)
            continue;
        std::lock_guard<std::mutex> lock(s.io);
        if (s.state.load(std::memory_order_acquire) != slotFree)
            continue;
        s.channels = src->channels();
        s.capacity = config_.ringFrames;
        s.loop = loop;
        s.position = start < src->frames() ? start : 0;
        s.source = std::move(src);
        s.written.store(0, std::memory_order_relaxed);
        s.consumed.store(0, std::memory_order_relaxed);
        s.eof.store(false, std::memory_order_relaxed);
        s.resampling = false;
        s.skipAccumulator = 0;
        s.state.store(slotActive, std::memory_order_release);
        fill(s); // prefill the whole ring: playback starts without underrun
        slotOut = i;
        wake_.notify_one();
        return Status::ok;
    }
    return Status::capacity_exceeded;
}

void StreamManager::close(std::uint32_t slot) noexcept {
    if (slot >= slots_.size())
        return;
    auto& s = *slots_[slot];
    int expected = slotActive;
    if (!s.state.compare_exchange_strong(expected, slotClosing))
        return;
    if (config_.synchronous) {
        std::lock_guard<std::mutex> lock(s.io);
        fill(s);
    }
}

void StreamManager::pump() noexcept {
    CYPHONYR_TRACE_SCOPE("Streaming.pump");
    for (auto& s : slots_) {
        if (s->state.load(std::memory_order_acquire) == slotFree)
            continue;
        std::lock_guard<std::mutex> lock(s->io);
        fill(*s);
    }
}

void StreamManager::run() {
    CYPHONYR_TRACE_THREAD("Streaming");
    while (running_.load()) {
        pump();
        std::unique_lock<std::mutex> lock(wakeMutex_);
        wake_.wait_for(lock, std::chrono::milliseconds(std::max<std::uint32_t>(1, config_.ioPeriodMs)),
                       [this] { return !running_.load(); });
    }
}

bool StreamManager::read(std::uint32_t slot, float* const* out, std::size_t channels, std::size_t frames) noexcept {
    if (slot >= slots_.size()) {
        if (out)
            for (std::size_t ch = 0; ch < channels; ++ch)
                std::fill(out[ch], out[ch] + frames, 0.f);
        return false;
    }
    auto& s = *slots_[slot];
    if (s.state.load(std::memory_order_acquire) != slotActive) {
        if (out)
            for (std::size_t ch = 0; ch < channels; ++ch)
                std::fill(out[ch], out[ch] + frames, 0.f);
        return false;
    }
    const std::uint64_t c = s.consumed.load(std::memory_order_relaxed);
    const std::uint64_t available = s.written.load(std::memory_order_acquire) - c;
    const std::size_t n = std::size_t(std::min<std::uint64_t>(available, frames));
    if (out)
        for (std::size_t ch = 0; ch < channels; ++ch) {
            const float* ring = s.ring.data() + std::min(ch, s.channels - 1) * s.capacity;
            for (std::size_t i = 0; i < n; ++i)
                out[ch][i] = ring[(c + i) % s.capacity];
            std::fill(out[ch] + n, out[ch] + frames, 0.f);
        }
    s.consumed.store(c + n, std::memory_order_release);
    if (n < frames) {
        if (s.eof.load(std::memory_order_acquire) && s.written.load(std::memory_order_acquire) == c + n)
            return false; // fully consumed non-looping stream
        underrunFrames_.fetch_add(frames - n, std::memory_order_relaxed);
        underrunEvents_.fetch_add(1, std::memory_order_relaxed);
    }
    return true;
}

bool StreamManager::readResampled(std::uint32_t slot, float* const* out, std::size_t channels, std::size_t frames,
                                  double ratio) noexcept {
    if (slot >= slots_.size() || frames > maxBlock_ || slots_[slot]->state.load(std::memory_order_acquire) != slotActive)
        return read(slot, out, channels, frames); // zero-fills and reports the end
    auto& s = *slots_[slot];
    ratio = cyskalyr::clamp(ratio, minimumRatio, maximumRatio);
    if (!s.resampling) {
        s.resampler.reset();
        (void)s.resampler.setRatio(ratio, 0);
        s.resampling = true;
    } else {
        (void)s.resampler.setRatio(ratio, frames);
    }
    float* outPtr[2] = {s.out.data(), s.out.data() + maxBlock_};
    std::size_t produced = 0;
    while (produced < frames) {
        const std::uint64_t c = s.consumed.load(std::memory_order_relaxed);
        const std::uint64_t available = s.written.load(std::memory_order_acquire) - c;
        const std::size_t m = std::size_t(std::min<std::uint64_t>(available, s.maxIn));
        if (m == 0)
            break;
        float* inPtr[2] = {s.in.data(), s.in.data() + s.maxIn};
        for (std::size_t ch = 0; ch < 2; ++ch) {
            const float* ring = s.ring.data() + std::min(ch, s.channels - 1) * s.capacity;
            for (std::size_t i = 0; i < m; ++i)
                inPtr[ch][i] = ring[(c + i) % s.capacity];
        }
        const float* inConst[2] = {inPtr[0], inPtr[1]};
        float* dst[2] = {outPtr[0] + produced, outPtr[1] + produced};
        const auto r = s.resampler.process(cydsp::AudioBlock<const float>(inConst, 2, m),
                                           cydsp::AudioBlock<float>(dst, 2, frames - produced));
        if (r.status != cydsp::Status::ok)
            break;
        s.consumed.store(c + r.inputConsumed, std::memory_order_release);
        produced += r.outputProduced;
        if (r.inputConsumed == 0 && r.outputProduced == 0)
            break;
    }
    for (std::size_t ch = 0; ch < channels; ++ch) {
        std::copy(outPtr[std::min<std::size_t>(ch, 1)], outPtr[std::min<std::size_t>(ch, 1)] + produced, out[ch]);
        std::fill(out[ch] + produced, out[ch] + frames, 0.f);
    }
    if (produced < frames) {
        if (s.eof.load(std::memory_order_acquire) &&
            s.written.load(std::memory_order_acquire) == s.consumed.load(std::memory_order_relaxed))
            return false;
        underrunFrames_.fetch_add(frames - produced, std::memory_order_relaxed);
        underrunEvents_.fetch_add(1, std::memory_order_relaxed);
    }
    return true;
}

bool StreamManager::skip(std::uint32_t slot, std::size_t frames, double ratio) noexcept {
    if (slot >= slots_.size())
        return false;
    auto& s = *slots_[slot];
    if (s.state.load(std::memory_order_acquire) != slotActive)
        return false;
    s.resampling = false;
    s.skipAccumulator += double(frames) * cyskalyr::clamp(ratio, minimumRatio, maximumRatio);
    const auto whole = std::size_t(s.skipAccumulator);
    s.skipAccumulator -= double(whole);
    const std::uint64_t c = s.consumed.load(std::memory_order_relaxed);
    const std::uint64_t available = s.written.load(std::memory_order_acquire) - c;
    const auto n = std::size_t(std::min<std::uint64_t>(available, whole));
    s.consumed.store(c + n, std::memory_order_release);
    if (n < whole) {
        if (s.eof.load(std::memory_order_acquire) && s.written.load(std::memory_order_acquire) == c + n)
            return false;
        underrunFrames_.fetch_add(whole - n, std::memory_order_relaxed);
        underrunEvents_.fetch_add(1, std::memory_order_relaxed);
    }
    return true;
}

StreamStats StreamManager::stats() const noexcept {
    StreamStats st;
    for (const auto& s : slots_)
        st.activeStreams += s->state.load(std::memory_order_relaxed) == slotActive;
    st.underrunFrames = underrunFrames_.load();
    st.underrunEvents = underrunEvents_.load();
    st.framesRead = framesRead_.load();
    return st;
}
} // namespace cyphonyr
