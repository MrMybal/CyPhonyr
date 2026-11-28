// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CyPhonyr::CyFold skeleton. Built only with CYPHONYR_ENABLE_CYFOLD=ON (CyFold not finalised).
#include "cyphonyr/banks/BankSerialization.h"
namespace cyphonyr::bridges {
namespace {
class CyFoldCompressor final : public IPayloadCompressor {
  public:
    explicit CyFoldCompressor(CyFoldProfile p) : profile_(p) {}
    std::uint32_t id() const noexcept override {
        return cyFoldCompressorId;
    }
    Status compress(std::span<const std::byte>, std::vector<std::byte>&) override {
        (void)profile_;
        return Status::unsupported; // TODO(CyFold): Structured / Balanced profiles
    }
    Status decompress(std::span<const std::byte>, std::span<std::byte>) override {
        return Status::unsupported; // TODO(CyFold)
    }

  private:
    CyFoldProfile profile_;
};
} // namespace
std::unique_ptr<IPayloadCompressor> makeCyFoldCompressor(CyFoldProfile p) {
    return std::make_unique<CyFoldCompressor>(p);
}
} // namespace cyphonyr::bridges
