// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
// Optional serialisation / compression bridges. CyPhonyr::Core is complete without them: the
// built-in NativeBankCodec (".cybank") and NullCompressor cover every milestone. These
// factories are DEFINED only by the opt-in targets:
//   CyPhonyr::CyKive  (CYPHONYR_ENABLE_CYKIVE=ON) -> versioned .cykive / Git-friendly JSON
//   CyPhonyr::CyFold  (CYPHONYR_ENABLE_CYFOLD=ON) -> fast PCM payload compression
// and can be wired to CyKive / CyFold once those libraries are finalised.
#include "cyphonyr/banks/SoundBank.h"
#include <memory>
namespace cyphonyr::bridges {
enum class CyKiveFormat : std::uint8_t { binary, json };
enum class CyFoldProfile : std::uint8_t { structured, balanced };
// Stable ids recorded in banks (codec id / per-section compressor id).
inline constexpr std::uint32_t cyKiveCodecId = fourcc('C', 'Y', 'K', 'V');
inline constexpr std::uint32_t cyFoldCompressorId = fourcc('C', 'Y', 'F', 'D');
[[nodiscard]] std::unique_ptr<ISoundBankCodec> makeCyKiveBankCodec(CyKiveFormat = CyKiveFormat::binary);
[[nodiscard]] std::unique_ptr<IPayloadCompressor> makeCyFoldCompressor(CyFoldProfile = CyFoldProfile::balanced);
} // namespace cyphonyr::bridges
