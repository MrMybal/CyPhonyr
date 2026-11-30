// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/events/ParameterSystem.h"
#include <algorithm>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
namespace cyphonyr {
namespace {
constexpr float curveK = 3.f; // exponential/log curvature
float hermite(float y0, float y1, float m0, float m1, float h, float t) noexcept {
    const float t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * h * m0 + (-2 * t3 + 3 * t2) * y1 +
           (t3 - t2) * h * m1;
}
} // namespace

Status RtpcCurve::validate() const noexcept {
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (!cyskalyr::isFinite(points[i].x) || !cyskalyr::isFinite(points[i].y))
            return Status::invalid_argument;
        if (i && !(points[i].x > points[i - 1].x))
            return Status::invalid_argument;
    }
    return Status::ok;
}

float RtpcCurve::evaluate(float x) const noexcept {
    const auto n = points.size();
    if (n == 0)
        return x;
    if (n == 1 || x <= points.front().x)
        return points.front().y;
    if (x >= points.back().x)
        return points.back().y;
    std::size_t i = 0;
    while (i + 2 < n && x >= points[i + 1].x)
        ++i;
    const auto& a = points[i];
    const auto& b = points[i + 1];
    const float h = b.x - a.x, t = (x - a.x) / h;
    switch (shape) {
    case CurveShape::linear:
        return a.y + t * (b.y - a.y);
    case CurveShape::exponential:
        return a.y + (b.y - a.y) * (cyskalyr::exp(curveK * t) - 1.f) / (cyskalyr::exp(curveK) - 1.f);
    case CurveShape::logarithmic:
        return a.y + (b.y - a.y) * cyskalyr::log1p((cyskalyr::exp(curveK) - 1.f) * t) / curveK;
    case CurveShape::piecewiseSpline: {
        // Monotone cubic Hermite (Fritsch-Butland weighted harmonic tangents).
        auto secant = [this](std::size_t k) {
            return (points[k + 1].y - points[k].y) / (points[k + 1].x - points[k].x);
        };
        auto tangent = [&](std::size_t k) -> float {
            if (k == 0)
                return secant(0);
            if (k == n - 1)
                return secant(n - 2);
            const float d0 = secant(k - 1), d1 = secant(k);
            if (d0 * d1 <= 0)
                return 0.f;
            const float h0 = points[k].x - points[k - 1].x, h1 = points[k + 1].x - points[k].x;
            const float w1 = 2 * h1 + h0, w2 = h1 + 2 * h0;
            return (w1 + w2) / (w1 / d0 + w2 / d1);
        };
        float m0 = tangent(i), m1 = tangent(i + 1);
        const float d = secant(i);
        if (d == 0) {
            m0 = m1 = 0;
        } else {
            // Endpoint tangents are clamped to keep the segment monotone.
            m0 = cyskalyr::clamp(m0 / d, 0.f, 3.f) * d;
            m1 = cyskalyr::clamp(m1 / d, 0.f, 3.f) * d;
        }
        return hermite(a.y, b.y, m0, m1, h, t);
    }
    }
    return a.y;
}

Status ParameterSystem::defineRtpc(const RtpcDesc& d) {
    if (!d.id.valid() || !(d.maximum >= d.minimum) || !(d.smoothingMs >= 0))
        return Status::invalid_argument;
    Rtpc r;
    r.desc = d;
    r.target = r.current = cyskalyr::clamp(d.defaultValue, d.minimum, d.maximum);
    rtpcs_[d.id.value] = r;
    return Status::ok;
}
bool ParameterSystem::hasRtpc(RtpcId id) const noexcept {
    return rtpcs_.count(id.value) != 0;
}
Status ParameterSystem::setGlobal(RtpcId id, float v, bool immediate) {
    const auto it = rtpcs_.find(id.value);
    if (it == rtpcs_.end())
        return Status::not_found;
    if (!cyskalyr::isFinite(v))
        return Status::invalid_argument;
    auto& r = it->second;
    r.target = cyskalyr::clamp(v, r.desc.minimum, r.desc.maximum);
    if (immediate || r.desc.smoothingMs <= 0)
        r.current = r.target;
    return Status::ok;
}
Status ParameterSystem::setForEmitter(EmitterHandle e, RtpcId id, float v) {
    const auto it = rtpcs_.find(id.value);
    if (it == rtpcs_.end())
        return Status::not_found;
    if (!e.valid() || !cyskalyr::isFinite(v))
        return Status::invalid_argument;
    v = cyskalyr::clamp(v, it->second.desc.minimum, it->second.desc.maximum);
    for (auto& o : emitterRtpcs_)
        if (o.emitter == e.packed() && o.rtpc == id.value) {
            o.value = v;
            return Status::ok;
        }
    emitterRtpcs_.push_back({e.packed(), id.value, v});
    return Status::ok;
}
void ParameterSystem::clearEmitter(EmitterHandle e) {
    const auto key = e.packed();
    std::erase_if(emitterRtpcs_, [key](const EmitterOverride& o) { return o.emitter == key; });
    std::erase_if(emitterSwitches_, [key](const EmitterSwitch& o) { return o.emitter == key; });
}
float ParameterSystem::value(RtpcId id, EmitterHandle e) const noexcept {
    if (e.valid())
        for (const auto& o : emitterRtpcs_)
            if (o.emitter == e.packed() && o.rtpc == id.value)
                return o.value;
    const auto it = rtpcs_.find(id.value);
    return it == rtpcs_.end() ? 0.f : it->second.current;
}
float ParameterSystem::globalTarget(RtpcId id) const noexcept {
    const auto it = rtpcs_.find(id.value);
    return it == rtpcs_.end() ? 0.f : it->second.target;
}
void ParameterSystem::advance(double dt) noexcept {
    for (auto& [key, r] : rtpcs_) {
        (void)key;
        if (r.current == r.target)
            continue;
        if (r.desc.smoothingMs <= 0) {
            r.current = r.target;
            continue;
        }
        const float k = 1.f - float(cyskalyr::exp(-dt * 1000.0 / r.desc.smoothingMs));
        r.current += (r.target - r.current) * k;
        if (cyskalyr::abs(r.target - r.current) <= 1e-6f * cyskalyr::max(1.f, cyskalyr::abs(r.target)))
            r.current = r.target;
    }
}

Status ParameterSystem::defineSwitchGroup(const SwitchGroupDesc& d) {
    if (!d.id.valid())
        return Status::invalid_argument;
    switchDefaults_[d.id.value] = d.defaultValue;
    return Status::ok;
}
Status ParameterSystem::setSwitch(SwitchGroupId g, SwitchValueId v, EmitterHandle scope) {
    if (!g.valid())
        return Status::invalid_argument;
    if (!scope.valid()) {
        switchGlobal_[g.value] = v;
        return Status::ok;
    }
    for (auto& s : emitterSwitches_)
        if (s.emitter == scope.packed() && s.group == g.value) {
            s.value = v;
            return Status::ok;
        }
    emitterSwitches_.push_back({scope.packed(), g.value, v});
    return Status::ok;
}
SwitchValueId ParameterSystem::switchValue(SwitchGroupId g, EmitterHandle e) const noexcept {
    if (e.valid())
        for (const auto& s : emitterSwitches_)
            if (s.emitter == e.packed() && s.group == g.value)
                return s.value;
    if (const auto it = switchGlobal_.find(g.value); it != switchGlobal_.end())
        return it->second;
    if (const auto it = switchDefaults_.find(g.value); it != switchDefaults_.end())
        return it->second;
    return {};
}
} // namespace cyphonyr
