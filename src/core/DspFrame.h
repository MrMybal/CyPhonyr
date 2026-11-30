// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// The one boundary with CyDSP, which works in metres in a right-handed frame (+X forward,
// +Y left, +Z up). Directions, lengths and speeds are converted here and nowhere else.
#pragma once
#include "core/Geometry.h"
#include <cydsp/spatial/SpatialMath.h>
#include <cyskalyr/conventions/CoordinateSystems.h>
namespace cyphonyr::detail {
inline constexpr cyskalyr::FrameConvention kDspFrame{{0, 1, 2}, {1, -1, 1}, 100.0};

[[nodiscard]] constexpr cydsp::Vec3 directionToDsp(const Vec3& d) noexcept {
    const Vec3 v = cyskalyr::directionToFrame(kDspFrame, d);
    return {double(v.x), double(v.y), double(v.z)};
}
[[nodiscard]] constexpr Vec3 directionFromDsp(const cydsp::Vec3& d) noexcept {
    return cyskalyr::directionFromFrame(kDspFrame, Vec3{float(d.x), float(d.y), float(d.z)});
}
// cm -> m, cm/s -> m/s, kg.cm/s -> N.s, kg.cm/s^2 -> N (one division).
[[nodiscard]] constexpr double metresForDsp(double centimetres) noexcept {
    return centimetres / kDspFrame.centimetersPerUnit;
}
// cm^2 -> m^2 and cm^3 -> m^3.
[[nodiscard]] constexpr double squareMetresForDsp(double squareCentimetres) noexcept {
    return squareCentimetres / (kDspFrame.centimetersPerUnit * kDspFrame.centimetersPerUnit);
}
[[nodiscard]] constexpr double cubicMetresForDsp(double cubicCentimetres) noexcept {
    return cubicCentimetres / (kDspFrame.centimetersPerUnit * kDspFrame.centimetersPerUnit * kDspFrame.centimetersPerUnit);
}
} // namespace cyphonyr::detail
