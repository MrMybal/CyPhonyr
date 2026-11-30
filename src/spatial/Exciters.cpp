// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "spatial/Exciters.h"
#include "core/DspFrame.h"
#include <algorithm>
#include <new>
namespace cyphonyr::detail {
Status ExciterPool::prepare(double rate, std::size_t block, std::size_t count) {
    rate_ = rate;
    const cydsp::ProcessSpec mono{rate, block, 1};
    try {
        slots_.clear();
        for (std::size_t i = 0; i < count; ++i) {
            auto s = std::make_unique<Slot>();
            if (auto r = fromDsp(s->exciter.prepare(mono)); r != Status::ok)
                return r;
            if (auto r = fromDsp(s->resonator.prepare(mono, 1, 64)); r != Status::ok)
                return r;
            if (auto r = fromDsp(s->force.resize(1, block)); r != Status::ok)
                return r;
            if (auto r = fromDsp(s->out.resize(1, block)); r != Status::ok)
                return r;
            slots_.push_back(std::move(s));
        }
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    return Status::ok;
}

void ExciterPool::setup(std::uint32_t index, const ExciterSetup& s) noexcept {
    if (index >= slots_.size())
        return;
    auto& slot = *slots_[index];
    slot.exciter.reset(0x4359'5068'6f6e'7972ull + index);
    slot.resonator.reset();
    (void)slot.resonator.setSurface(s.plate ? cydsp::ModalSurface::rectangularPlate : cydsp::ModalSurface::rectangularMembrane,
                                    s.fundamentalHz, s.aspect, s.decaySeconds);
    slot.params = s.contact;
    (void)slot.exciter.setParameters(slot.params);
    slot.sliding = s.contact.kind == cydsp::ContactKind::sliding || s.contact.kind == cydsp::ContactKind::rolling;
    slot.pendingImpulse = cyskalyr::clamp(s.impulse, 0.0, 100.0);
    slot.quietFrames = 0;
}

void ExciterPool::contact(std::uint32_t index, double normalForce, double velocity, bool rolling) noexcept {
    if (index >= slots_.size())
        return;
    auto& slot = *slots_[index];
    slot.params.kind = rolling ? cydsp::ContactKind::rolling : cydsp::ContactKind::sliding;
    slot.params.normalForceNewtons = cyskalyr::clamp(metresForDsp(normalForce), 0.0, 10000.0);
    slot.params.velocityMetresPerSecond = cyskalyr::clamp(metresForDsp(velocity), -100.0, 100.0);
    (void)slot.exciter.setParameters(slot.params);
    slot.sliding = true;
    slot.quietFrames = 0;
}

void ExciterPool::release(std::uint32_t index) noexcept {
    if (index >= slots_.size())
        return;
    auto& slot = *slots_[index];
    slot.params.kind = cydsp::ContactKind::impact;
    slot.params.velocityMetresPerSecond = 0;
    (void)slot.exciter.setParameters(slot.params);
    slot.sliding = false;
}

bool ExciterPool::render(std::uint32_t index, float* out, std::size_t n) noexcept {
    if (index >= slots_.size()) {
        std::fill(out, out + n, 0.f);
        return true;
    }
    auto& slot = *slots_[index];
    if (slot.pendingImpulse > 0) {
        (void)slot.exciter.strike(slot.pendingImpulse);
        slot.pendingImpulse = 0;
        slot.quietFrames = 0;
    }
    auto force = slot.force.block(n);
    auto res = slot.out.block(n);
    if (slot.exciter.render(force) != cydsp::Status::ok || slot.resonator.process(force, res) != cydsp::Status::ok) {
        std::fill(out, out + n, 0.f);
        return true;
    }
    float peak = 0;
    const auto r = res.channel(0);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = r[i];
        peak = cyskalyr::max(peak, cyskalyr::abs(r[i]));
    }
    if (!slot.sliding && peak < 1e-5f)
        slot.quietFrames += n;
    else
        slot.quietFrames = 0;
    return !slot.sliding && slot.quietFrames > std::size_t(rate_ * .1);
}
} // namespace cyphonyr::detail
