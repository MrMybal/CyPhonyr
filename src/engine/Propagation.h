// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Distance attenuation and Doppler ratio, in centimetres, with CySkalyr's exact functions.
// They drive voice virtualisation and pitch, so they must give the same bits everywhere (the
// CyDSP versions call the C library and only accept speeds up to 10 000, i.e. m/s).
// Same formulas and the same validity limits as cydsp::distanceGain and cydsp::DopplerPlan.
#pragma once
#include "cyphonyr/voices/VoicePool.h"
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
namespace cyphonyr::detail {
// Gain at `distance` cm; 1 when the parameters are out of range.
[[nodiscard]] inline float distanceGain(const Attenuation& a, float distance) noexcept {
    const double reference = cyskalyr::max(double(a.minDistance), 0.1);              // >= 1 mm
    const double maximum = cyskalyr::max(double(a.maxDistance), reference + 0.1);
    const double rolloff = a.rolloff;
    const double d0 = cyskalyr::max(0.0, double(distance));
    if (!cyskalyr::isFinite(d0) || d0 > 1e14 || !cyskalyr::isFinite(reference) || !cyskalyr::isFinite(maximum) ||
        !cyskalyr::isFinite(rolloff) || rolloff < 0 || rolloff > 8)
        return 1;
    const double d = cyskalyr::min(cyskalyr::max(d0, reference), maximum);
    switch (a.curve) {
    case DistanceCurve::inverse:
        return float(reference / (reference + rolloff * (d - reference)));
    case DistanceCurve::exponential:
        return float(cyskalyr::pow(d / reference, -rolloff));
    case DistanceCurve::linear:
        return float(cyskalyr::max(0.0, 1 - rolloff * (d - reference) / (maximum - reference)));
    }
    return 1;
}

// Doppler pitch ratio from radial velocities (cm/s, positive = moving away from the other).
class DopplerModel {
  public:
    // speed of sound in cm/s (1 m/s .. 10 km/s), intensity 0..4, limit 0..96 semitones.
    [[nodiscard]] bool prepare(double speed, double intensity, double limitSemitones) noexcept {
        if (!cyskalyr::isFinite(speed) || speed < 100 || speed > 1e6 || !cyskalyr::isFinite(intensity) ||
            intensity < 0 || intensity > 4 || !cyskalyr::isFinite(limitSemitones) || limitSemitones < 0 ||
            limitSemitones > 96)
            return false;
        speed_ = speed;
        intensity_ = intensity;
        maximum_ = cyskalyr::exp2(limitSemitones / 12);
        prepared_ = true;
        return true;
    }
    [[nodiscard]] float ratio(double sourceVelocity, double listenerVelocity) const noexcept {
        if (!prepared_ || !cyskalyr::isFinite(sourceVelocity) || !cyskalyr::isFinite(listenerVelocity) ||
            cyskalyr::abs(sourceVelocity) > 1e9 || cyskalyr::abs(listenerVelocity) > 1e9)
            return 1;
        const double vs = cyskalyr::clamp(sourceVelocity * intensity_, -.95 * speed_, .95 * speed_);
        const double vl = cyskalyr::clamp(listenerVelocity * intensity_, -.95 * speed_, .95 * speed_);
        return float(cyskalyr::clamp((speed_ + vl) / (speed_ + vs), 1 / maximum_, maximum_));
    }

  private:
    double speed_ = 34300, intensity_ = 1, maximum_ = 4;
    bool prepared_ = false;
};
} // namespace cyphonyr::detail
