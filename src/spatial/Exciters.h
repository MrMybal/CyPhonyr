// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Audio-thread pool of physical contact synthesisers: cydsp::ContactExciter (impacts,
// sliding, rolling) feeding a cydsp::ModalResonator tuned per material.
#pragma once
#include "cyphonyr/core/Status.h"
#include <cydsp/core/AudioBuffer.h>
#include <cydsp/synthesis/ContactExciter.h>
#include <cydsp/synthesis/PhysicalModels.h>
#include <memory>
#include <vector>
namespace cyphonyr::detail {
struct ExciterSetup {
    cydsp::ContactParameters contact;
    double fundamentalHz = 420, decaySeconds = .6, aspect = 1.3;
    bool plate = true;
    double impulse = 0;
};
class ExciterPool {
  public:
    Status prepare(double sampleRate, std::size_t blockFrames, std::size_t count);
    // ---- audio thread ----
    void setup(std::uint32_t index, const ExciterSetup&) noexcept;
    // normalForce in kg.cm/s^2, velocity in cm/s (converted to SI for CyDSP).
    void contact(std::uint32_t index, double normalForce, double velocity, bool rolling) noexcept;
    void release(std::uint32_t index) noexcept;
    // Renders `n` mono frames; returns true once the exciter is silent and released.
    bool render(std::uint32_t index, float* out, std::size_t n) noexcept;
    [[nodiscard]] std::size_t size() const noexcept {
        return slots_.size();
    }

  private:
    struct Slot {
        cydsp::ContactExciter<float> exciter;
        cydsp::ModalResonator<float> resonator;
        cydsp::AudioBuffer<float> force, out;
        cydsp::ContactParameters params;
        double pendingImpulse = 0;
        bool sliding = false;
        std::size_t quietFrames = 0;
    };
    std::vector<std::unique_ptr<Slot>> slots_;
    double rate_ = 48000;
};
} // namespace cyphonyr::detail
