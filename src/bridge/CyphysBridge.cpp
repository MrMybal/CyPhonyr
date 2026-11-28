// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CyPhonyr::CyphysBridge skeleton. Built only with CYPHONYR_ENABLE_CYPHYS=ON. The contact
// forwarder is fully functional (generic SPSC); the raycast provider awaits the Cyphys API.
#include "cyphonyr/bridge/CyphysBridge.h"
#include "cyphonyr/core/CommandQueue.h"
namespace cyphonyr::bridges {
namespace {
class CyphysAcousticProvider final : public IAcousticGeometryProvider {
  public:
    CyphysAcousticProvider(void* world, const CyphysBridgeConfig& c) : world_(world), config_(c) {}
    void traceOcclusion(std::span<const OcclusionQuery>, std::span<OcclusionResult> results) override {
        // TODO(Cyphys): QueryComplexity::Visibility segment casts source->listener, hit
        // materials -> cydsp::materialResponse(thickness) -> transmission bands.
        (void)world_;
        (void)config_;
        for (auto& r : results)
            r = {};
    }

  private:
    void* world_;
    CyphysBridgeConfig config_;
};
class Forwarder final : public CyphysContactForwarder {
  public:
    explicit Forwarder(std::size_t capacity) {
        (void)queue_.prepare(capacity);
    }
    bool push(const ContactImpactEvent& e) noexcept override {
        return queue_.push(e);
    }
    std::size_t flush(AudioEngine& engine) noexcept override {
        std::size_t n = 0;
        ContactImpactEvent e;
        while (queue_.pop(e)) {
            (void)engine.onContact(e);
            ++n;
        }
        return n;
    }

  private:
    CommandQueue<ContactImpactEvent> queue_;
};
} // namespace
std::unique_ptr<IAcousticGeometryProvider> makeCyphysAcousticProvider(void* world, const CyphysBridgeConfig& c) {
    return std::make_unique<CyphysAcousticProvider>(world, c);
}
std::unique_ptr<CyphysContactForwarder> makeCyphysContactForwarder(std::size_t capacity) {
    return std::make_unique<Forwarder>(capacity);
}
} // namespace cyphonyr::bridges
