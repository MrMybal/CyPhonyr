// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
// CyPhonyr::Device: audio files through CyAudioCore::Files (WAV/FLAC/OGG/AIFF/MP3/... via
// cyaudio::AudioFileReader). All functions here perform file I/O: call them from the game or a
// loading thread, never from the audio thread.
#include "cyphonyr/banks/SoundBank.h"
#include "cyphonyr/banks/StreamManager.h"
#include "cyphonyr/engine/AudioEngine.h"
#include <filesystem>
#include <memory>
namespace cyphonyr {
// Streaming source reading a file block by block on the streaming I/O thread.
class AudioFileStreamSource final : public IStreamSource {
  public:
    ~AudioFileStreamSource() override;
    [[nodiscard]] static Status open(const std::filesystem::path&, std::unique_ptr<AudioFileStreamSource>& out,
                                     std::size_t blockFrames = 4096);
    [[nodiscard]] std::size_t channels() const noexcept override;
    [[nodiscard]] double sampleRate() const noexcept override;
    [[nodiscard]] std::uint64_t frames() const noexcept override;
    [[nodiscard]] Status read(std::uint64_t first, float* const* out, std::size_t count, std::size_t& got) override;

  private:
    AudioFileStreamSource();
    struct State;
    std::unique_ptr<State> state_;
};
// Decodes a whole file (up to 2 channels) into a BankSound (bank authoring / tooling).
[[nodiscard]] Status importSoundFile(const std::filesystem::path&, SoundId id, BankSound& out,
                                     SampleFormat = SampleFormat::float32, SoundStorage = SoundStorage::ram,
                                     bool loop = false);
// Decodes a whole file into RAM and registers it (short sounds).
[[nodiscard]] Status loadSoundFile(AudioEngine&, SoundId id, const std::filesystem::path&, bool loop = false);
// Registers a streamed sound: each voice opens the file and streams it with read-ahead.
[[nodiscard]] Status registerStreamFile(AudioEngine&, SoundId id, const std::filesystem::path&, bool loop = false);
} // namespace cyphonyr
