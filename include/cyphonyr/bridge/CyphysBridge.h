// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
// CyPhonyr::CyphysBridge (CYPHONYR_ENABLE_CYPHYS=ON, off until Cyphys is finalised):
//  * an IAcousticGeometryProvider answering occlusion/reflection/room queries with Cyphys
//    QueryComplexity::Visibility raycasts;
//  * a contact forwarder turning Cyphys::IContactListener callbacks (physics thread) into
//    ContactImpactEvent records delivered to AudioEngine::onContact on the game thread.
// CyPhonyr::Core never depends on Cyphys: everything below is reachable through the generic
// interfaces declared in AcousticEngine.h and PhysicsAudioDriver.h.
#include "cyphonyr/engine/AudioEngine.h"
#include <memory>
namespace cyphonyr::bridges {
struct CyphysBridgeConfig {
    float maxRayDistance = 50000; // cm
    std::uint32_t collisionMask = ~0u;
    float defaultThickness = 20; // cm, for cydsp::materialResponse (converted at the CyDSP boundary)
};
// `world` is the host Cyphys world/runtime object (opaque here to keep Core independent).
[[nodiscard]] std::unique_ptr<IAcousticGeometryProvider> makeCyphysAcousticProvider(void* world,
                                                                                   const CyphysBridgeConfig& = {});
// Physics-thread -> game-thread contact handoff (bounded, lock-free SPSC).
class CyphysContactForwarder {
  public:
    virtual ~CyphysContactForwarder() = default;
    virtual bool push(const ContactImpactEvent&) noexcept = 0; // physics thread
    virtual std::size_t flush(AudioEngine&) noexcept = 0;      // game thread, before update()
};
[[nodiscard]] std::unique_ptr<CyphysContactForwarder> makeCyphysContactForwarder(std::size_t capacity = 4096);
} // namespace cyphonyr::bridges
