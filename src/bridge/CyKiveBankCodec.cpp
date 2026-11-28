// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CyPhonyr::CyKive skeleton. Built only with CYPHONYR_ENABLE_CYKIVE=ON. The CyKive calls are
// intentionally not written yet (CyKive is not finalised); the codec reports `unsupported`
// so that a host enabling the option early fails loudly instead of corrupting banks.
#include "cyphonyr/banks/BankSerialization.h"
namespace cyphonyr::bridges {
namespace {
class CyKiveBankCodec final : public ISoundBankCodec {
  public:
    explicit CyKiveBankCodec(CyKiveFormat f) : format_(f) {}
    std::uint32_t id() const noexcept override {
        return cyKiveCodecId;
    }
    const char* name() const noexcept override {
        return format_ == CyKiveFormat::json ? "cykive-json" : "cykive";
    }
    Status encode(const SoundBankData&, std::vector<std::byte>&, IPayloadCompressor*) override {
        return Status::unsupported; // TODO(CyKive): map SoundBankData onto CyKive archives
    }
    Status decode(std::span<const std::byte>, SoundBankData&, const CompressorRegistry&) override {
        return Status::unsupported; // TODO(CyKive): versioned migration + decode
    }

  private:
    CyKiveFormat format_;
};
} // namespace
std::unique_ptr<ISoundBankCodec> makeCyKiveBankCodec(CyKiveFormat f) {
    return std::make_unique<CyKiveBankCodec>(f);
}
} // namespace cyphonyr::bridges
