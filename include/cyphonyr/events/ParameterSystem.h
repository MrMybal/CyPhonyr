// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/core/Types.h"
#include <span>
#include <unordered_map>
#include <vector>
namespace cyphonyr {
// ------------------------------------------------------------------ curves
enum class CurveShape : std::uint8_t {
    linear,
    exponential,    // slow start, fast end (convex)
    logarithmic,    // fast start, slow end (concave)
    piecewiseSpline // monotone cubic (Fritsch-Carlson) through every point: no overshoot
};
struct CurvePoint {
    float x = 0, y = 0;
};
// Maps an RTPC value onto a target value. Points are sorted by x; outside the range the
// curve is clamped to its first/last point. An empty curve is the identity.
struct RtpcCurve {
    CurveShape shape = CurveShape::linear;
    std::vector<CurvePoint> points;
    [[nodiscard]] float evaluate(float x) const noexcept;
    [[nodiscard]] Status validate() const noexcept;
};

// ------------------------------------------------------------------ parameters
struct RtpcDesc {
    RtpcId id;
    float minimum = 0, maximum = 1, defaultValue = 0;
    // Game-side slew (one-pole time constant). The audio thread additionally ramps every
    // resulting gain/pitch target (EngineConfig::parameterRampMs): no zipper noise.
    float smoothingMs = 0;
};
struct SwitchGroupDesc {
    SwitchGroupId id;
    SwitchValueId defaultValue;
};
// RTPCs (global, per emitter, per playing instance) plus Switch groups (per emitter, with a
// global fallback) and States (global switch groups). Game thread only.
class ParameterSystem {
  public:
    [[nodiscard]] Status defineRtpc(const RtpcDesc&);
    [[nodiscard]] bool hasRtpc(RtpcId) const noexcept;
    // Global target value (clamped). The effective value slews toward it in advance().
    [[nodiscard]] Status setGlobal(RtpcId, float value, bool immediate = false);
    [[nodiscard]] Status setForEmitter(EmitterHandle, RtpcId, float value);
    void clearEmitter(EmitterHandle);
    // Effective value: emitter override > global > default.
    [[nodiscard]] float value(RtpcId, EmitterHandle = {}) const noexcept;
    [[nodiscard]] float globalTarget(RtpcId) const noexcept;
    void advance(double deltaSeconds) noexcept;

    [[nodiscard]] Status defineSwitchGroup(const SwitchGroupDesc&);
    [[nodiscard]] Status setSwitch(SwitchGroupId, SwitchValueId, EmitterHandle scope = {});
    [[nodiscard]] SwitchValueId switchValue(SwitchGroupId, EmitterHandle = {}) const noexcept;
    // States are global switch groups.
    [[nodiscard]] Status setState(SwitchGroupId group, SwitchValueId v) {
        return setSwitch(group, v, {});
    }

  private:
    struct Rtpc {
        RtpcDesc desc;
        float target = 0, current = 0;
    };
    struct EmitterOverride {
        std::uint64_t emitter = 0;
        std::uint64_t rtpc = 0;
        float value = 0;
    };
    std::unordered_map<std::uint64_t, Rtpc> rtpcs_;
    std::vector<EmitterOverride> emitterRtpcs_;
    std::unordered_map<std::uint64_t, SwitchValueId> switchGlobal_;
    std::unordered_map<std::uint64_t, SwitchValueId> switchDefaults_;
    struct EmitterSwitch {
        std::uint64_t emitter = 0, group = 0;
        SwitchValueId value;
    };
    std::vector<EmitterSwitch> emitterSwitches_;
};
} // namespace cyphonyr
