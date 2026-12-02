// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/device/AudioFiles.h"
#include "core/Trace.h"
#include <cyaudio/io/AudioFile.h>
#include <algorithm>
#include <new>
#include <vector>
namespace cyphonyr {
struct AudioFileStreamSource::State {
    cyaudio::AudioFileReader reader;
    std::size_t channels = 0, block = 4096;
    double rate = 0;
    std::uint64_t frames = 0;
    std::vector<float*> pointers;
};
AudioFileStreamSource::AudioFileStreamSource() : state_(std::make_unique<State>()) {}
AudioFileStreamSource::~AudioFileStreamSource() = default;

Status AudioFileStreamSource::open(const std::filesystem::path& path, std::unique_ptr<AudioFileStreamSource>& out,
                                   std::size_t blockFrames) {
    try {
        std::unique_ptr<AudioFileStreamSource> src(new AudioFileStreamSource());
        auto& s = *src->state_;
        s.block = std::max<std::size_t>(64, blockFrames);
        if (auto r = s.reader.open(path, s.block); r != cyaudio::Status::ok)
            return fromDsp(r);
        const auto* info = s.reader.info();
        if (!info || info->channels == 0 || info->channels > 2 || info->frames == 0 || !(info->sampleRate > 0))
            return Status::unsupported;
        s.channels = info->channels;
        s.rate = info->sampleRate;
        s.frames = info->frames;
        s.pointers.resize(s.channels);
        out = std::move(src);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}
std::size_t AudioFileStreamSource::channels() const noexcept {
    return state_->channels;
}
double AudioFileStreamSource::sampleRate() const noexcept {
    return state_->rate;
}
std::uint64_t AudioFileStreamSource::frames() const noexcept {
    return state_->frames;
}
Status AudioFileStreamSource::read(std::uint64_t first, float* const* out, std::size_t count, std::size_t& got) {
    auto& s = *state_;
    got = 0;
    while (got < count) {
        const std::size_t n = std::min(s.block, count - got);
        for (std::size_t ch = 0; ch < s.channels; ++ch)
            s.pointers[ch] = out[ch] + got;
        std::size_t read = 0;
        const auto st = s.reader.read(first + got, cydsp::AudioBlock<float>(s.pointers.data(), s.channels, n), read);
        got += read;
        if (st == cyaudio::Status::end_of_stream || read < n)
            return got ? Status::ok : Status::end_of_stream;
        if (st != cyaudio::Status::ok)
            return fromDsp(st);
    }
    return Status::ok;
}

Status importSoundFile(const std::filesystem::path& path, SoundId id, BankSound& out, SampleFormat format,
                       SoundStorage storage, bool loop) {
    CYPHONYR_TRACE_SCOPE("Files.import");
    std::unique_ptr<AudioFileStreamSource> src;
    if (auto s = AudioFileStreamSource::open(path, src); s != Status::ok)
        return s;
    try {
        const auto channels = src->channels();
        const auto frames = src->frames();
        std::vector<float> planar(std::size_t(frames) * channels);
        std::vector<float*> ptrs(channels);
        for (std::size_t ch = 0; ch < channels; ++ch)
            ptrs[ch] = planar.data() + ch * frames;
        std::size_t got = 0;
        if (auto s = src->read(0, ptrs.data(), std::size_t(frames), got); s != Status::ok)
            return s;
        std::vector<const float*> cptrs(ptrs.begin(), ptrs.end());
        SoundDesc desc{id, src->sampleRate(), loop, 0, 0};
        out = BankSound::fromPlanar(desc, cptrs, got, format, storage);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

Status loadSoundFile(AudioEngine& engine, SoundId id, const std::filesystem::path& path, bool loop) {
    BankSound sound;
    if (auto s = importSoundFile(path, id, sound, SampleFormat::float32, SoundStorage::ram, loop); s != Status::ok)
        return s;
    std::vector<float> planar;
    if (auto s = sound.decode(planar); s != Status::ok)
        return s;
    std::vector<const float*> ptrs(sound.channels);
    for (std::uint32_t ch = 0; ch < sound.channels; ++ch)
        ptrs[ch] = planar.data() + std::size_t(ch) * sound.frames;
    return engine.registerSound(sound.desc,
                                cydsp::AudioBlock<const float>(ptrs.data(), sound.channels, std::size_t(sound.frames)));
}

Status registerStreamFile(AudioEngine& engine, SoundId id, const std::filesystem::path& path, bool loop) {
    CYPHONYR_TRACE_SCOPE("Files.registerStream");
    std::unique_ptr<AudioFileStreamSource> probe;
    if (auto s = AudioFileStreamSource::open(path, probe); s != Status::ok)
        return s;
    const SoundDesc desc{id, probe->sampleRate(), loop, 0, 0};
    const auto channels = probe->channels();
    const auto frames = probe->frames();
    auto factory = [path]() -> std::unique_ptr<IStreamSource> {
        std::unique_ptr<AudioFileStreamSource> s;
        if (AudioFileStreamSource::open(path, s) != Status::ok)
            return nullptr;
        return s;
    };
    return engine.registerStreamSound(desc, channels, frames, std::move(factory));
}
} // namespace cyphonyr
