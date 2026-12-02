// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/banks/SoundBank.h"
#include "core/Trace.h"
#include <algorithm>
#include <array>
#include <cyskalyr/core/Scalar.h>
#include <cstring>
#include <fstream>
#include <new>
namespace cyphonyr {
std::uint32_t crc32(std::span<const std::byte> data) noexcept {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFu;
    for (auto b : data)
        c = table[(c ^ std::uint8_t(b)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

BankSound BankSound::fromPlanar(const SoundDesc& desc, std::span<const float* const> channels, std::uint64_t frames,
                                SampleFormat format, SoundStorage storage) {
    BankSound s;
    s.desc = desc;
    s.channels = std::uint32_t(channels.size());
    s.frames = frames;
    s.format = format;
    s.storage = storage;
    const std::size_t sampleBytes = format == SampleFormat::int16 ? 2 : 4;
    s.payload.resize(std::size_t(frames) * channels.size() * sampleBytes);
    std::size_t at = 0;
    for (const float* ch : channels)
        for (std::uint64_t i = 0; i < frames; ++i) {
            if (format == SampleFormat::int16) {
                const float v = cyskalyr::clamp(ch[i], -1.f, 1.f);
                const auto q = std::int16_t(cyskalyr::roundEven(v * 32767.f));
                const auto u = std::uint16_t(q);
                s.payload[at++] = std::byte(u & 0xFF);
                s.payload[at++] = std::byte(u >> 8);
            } else {
                std::uint32_t u;
                std::memcpy(&u, &ch[i], 4);
                for (int k = 0; k < 4; ++k)
                    s.payload[at++] = std::byte((u >> (8 * k)) & 0xFF);
            }
        }
    return s;
}

Status BankSound::decode(std::vector<float>& out) const {
    const std::size_t sampleBytes = format == SampleFormat::int16 ? 2 : 4;
    const std::size_t count = std::size_t(frames) * channels;
    if (channels == 0 || payload.size() != count * sampleBytes)
        return Status::format_error;
    try {
        out.resize(count);
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    const auto* p = reinterpret_cast<const std::uint8_t*>(payload.data());
    for (std::size_t i = 0; i < count; ++i) {
        if (format == SampleFormat::int16) {
            const auto u = std::uint16_t(p[2 * i] | (p[2 * i + 1] << 8));
            out[i] = float(std::int16_t(u)) / 32767.f;
        } else {
            const std::uint32_t u = std::uint32_t(p[4 * i]) | std::uint32_t(p[4 * i + 1]) << 8 |
                                    std::uint32_t(p[4 * i + 2]) << 16 | std::uint32_t(p[4 * i + 3]) << 24;
            std::memcpy(&out[i], &u, 4);
        }
    }
    return Status::ok;
}

Status NullCompressor::compress(std::span<const std::byte> in, std::vector<std::byte>& out) {
    try {
        out.assign(in.begin(), in.end());
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    return Status::ok;
}
Status NullCompressor::decompress(std::span<const std::byte> in, std::span<std::byte> out) {
    if (in.size() != out.size())
        return Status::format_error;
    std::copy(in.begin(), in.end(), out.begin());
    return Status::ok;
}
IPayloadCompressor* CompressorRegistry::find(std::uint32_t id) const noexcept {
    for (auto* c : compressors_)
        if (c->id() == id)
            return c;
    return nullptr;
}

Status saveBankFile(const SoundBankData& bank, const std::filesystem::path& path, ISoundBankCodec* codec,
                    IPayloadCompressor* compressor) {
    CYPHONYR_TRACE_SCOPE("Banks.writeFile");
    NativeBankCodec native;
    if (!codec)
        codec = &native;
    std::vector<std::byte> bytes;
    if (auto s = codec->encode(bank, bytes, compressor); s != Status::ok)
        return s;
    const auto tmp = path.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f)
            return Status::io_error;
        f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        if (!f)
            return Status::io_error;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec); // atomic replace: readers never see a partial bank
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
        if (ec)
            return Status::io_error;
    }
    return Status::ok;
}

Status loadBankFile(const std::filesystem::path& path, SoundBankData& out, ISoundBankCodec* codec,
                    const CompressorRegistry& compressors) {
    CYPHONYR_TRACE_SCOPE("Banks.readFile");
    NativeBankCodec native;
    if (!codec)
        codec = &native;
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
        return Status::io_error;
    const auto size = f.tellg();
    if (size < 0)
        return Status::io_error;
    std::vector<std::byte> bytes;
    try {
        bytes.resize(std::size_t(size));
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    f.seekg(0);
    f.read(reinterpret_cast<char*>(bytes.data()), size);
    if (!f)
        return Status::io_error;
    return codec->decode(bytes, out, compressors);
}
} // namespace cyphonyr
