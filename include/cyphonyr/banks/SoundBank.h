// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/events/EventRegistry.h"
#include "cyphonyr/mixer/Snapshot.h"
#include "cyphonyr/music/InteractiveMusic.h"
#include "cyphonyr/voices/Concurrency.h"
#include "cyphonyr/voices/VoicePool.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>
namespace cyphonyr {
enum class SampleFormat : std::uint8_t { float32, int16 };
enum class SoundStorage : std::uint8_t {
    ram,    // decoded into a cydsp::SampleData at load time (short SFX)
    stream, // played through the StreamManager read-ahead ring (music, ambiences)
};
struct BankSound {
    SoundDesc desc;
    std::uint32_t channels = 1;
    std::uint64_t frames = 0;
    SampleFormat format = SampleFormat::float32;
    SoundStorage storage = SoundStorage::ram;
    // Planar samples: channel 0 frames, then channel 1 frames... (float32 or int16 LE).
    std::vector<std::byte> payload;
    [[nodiscard]] static BankSound fromPlanar(const SoundDesc&, std::span<const float* const> channels,
                                              std::uint64_t frames, SampleFormat = SampleFormat::float32,
                                              SoundStorage = SoundStorage::ram);
    // Decodes the payload into planar float samples (resizes `out` to channels*frames).
    [[nodiscard]] Status decode(std::vector<float>& out) const;
};
// Everything a bank carries. Self-contained: no external tool or library is required to
// produce or consume it.
struct SoundBankData {
    BankId id;
    std::string name;
    std::uint32_t contentVersion = 1;
    std::vector<BankSound> sounds;
    std::vector<CueDesc> cues;
    std::vector<EventDesc> events;
    std::vector<RtpcDesc> rtpcs;
    std::vector<SwitchGroupDesc> switchGroups;
    std::vector<SnapshotDesc> snapshots;
    std::vector<MusicSegmentDesc> segments;
    std::vector<ConcurrencyGroupDesc> concurrency;
};

// ------------------------------------------------------------------ extension points
// Payload compression (future CyPhonyr::CyFold bridge). Identified by a stable 32-bit id
// recorded per section so a bank can only be decoded with the matching compressor.
class IPayloadCompressor {
  public:
    virtual ~IPayloadCompressor() = default;
    [[nodiscard]] virtual std::uint32_t id() const noexcept = 0;
    [[nodiscard]] virtual Status compress(std::span<const std::byte> in, std::vector<std::byte>& out) = 0;
    [[nodiscard]] virtual Status decompress(std::span<const std::byte> in, std::span<std::byte> out) = 0;
};
inline constexpr std::uint32_t fourcc(char a, char b, char c, char d) noexcept {
    return std::uint32_t(std::uint8_t(a)) | std::uint32_t(std::uint8_t(b)) << 8 | std::uint32_t(std::uint8_t(c)) << 16 |
           std::uint32_t(std::uint8_t(d)) << 24;
}
// Identity compressor (id 0), always available.
class NullCompressor final : public IPayloadCompressor {
  public:
    [[nodiscard]] std::uint32_t id() const noexcept override {
        return 0;
    }
    [[nodiscard]] Status compress(std::span<const std::byte> in, std::vector<std::byte>& out) override;
    [[nodiscard]] Status decompress(std::span<const std::byte> in, std::span<std::byte> out) override;
};
// Compressors available to a decoder (NullCompressor is implicit).
class CompressorRegistry {
  public:
    void add(IPayloadCompressor* c) {
        if (c)
            compressors_.push_back(c);
    }
    [[nodiscard]] IPayloadCompressor* find(std::uint32_t id) const noexcept;

  private:
    std::vector<IPayloadCompressor*> compressors_;
};
// Bank (de)serialisation (future CyPhonyr::CyKive bridge: versioned .cykive / JSON).
class ISoundBankCodec {
  public:
    virtual ~ISoundBankCodec() = default;
    [[nodiscard]] virtual std::uint32_t id() const noexcept = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    // `compressor` (may be null) is applied to bulk PCM payload sections.
    [[nodiscard]] virtual Status encode(const SoundBankData&, std::vector<std::byte>& out,
                                        IPayloadCompressor* compressor) = 0;
    [[nodiscard]] virtual Status decode(std::span<const std::byte> in, SoundBankData& out,
                                        const CompressorRegistry& compressors) = 0;
};
// Result of reading a ".cybank" header without decoding the bank: why it can or cannot be read.
struct BankFormatCheck {
    Status status = Status::ok;   // ok, format_error or version_mismatch
    std::uint32_t fileVersion = 0; // 0 when the header is unreadable
    const char* message = "";     // one line for logs and tools; "" when status is ok
};
// Built-in self-contained binary codec: ".cybank" format 2 (little-endian, sectioned, CRC-32 per
// section, per-section compressor id, forward-compatible unknown sections are skipped).
// Format 2 stores every distance in centimetres (Cyngine units). Format 1 (CyPhonyr 0.1,
// metres) is refused: decode() returns version_mismatch and checkHeader() says why.
class NativeBankCodec final : public ISoundBankCodec {
  public:
    static constexpr std::uint32_t formatVersion = 2;
    [[nodiscard]] static BankFormatCheck checkHeader(std::span<const std::byte> in) noexcept;
    [[nodiscard]] std::uint32_t id() const noexcept override {
        return fourcc('C', 'Y', 'B', 'K');
    }
    [[nodiscard]] const char* name() const noexcept override {
        return "cybank";
    }
    [[nodiscard]] Status encode(const SoundBankData&, std::vector<std::byte>& out, IPayloadCompressor*) override;
    [[nodiscard]] Status decode(std::span<const std::byte> in, SoundBankData& out, const CompressorRegistry&) override;
};
[[nodiscard]] std::uint32_t crc32(std::span<const std::byte>) noexcept;

// File helpers (game / loading thread; never the audio thread). Codec defaults to native.
[[nodiscard]] Status saveBankFile(const SoundBankData&, const std::filesystem::path&,
                                  ISoundBankCodec* codec = nullptr, IPayloadCompressor* compressor = nullptr);
[[nodiscard]] Status loadBankFile(const std::filesystem::path&, SoundBankData&, ISoundBankCodec* codec = nullptr,
                                  const CompressorRegistry& compressors = {});
} // namespace cyphonyr
