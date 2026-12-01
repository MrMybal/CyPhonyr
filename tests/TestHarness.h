// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Minimal dependency-free test harness for the CyPhonyr offline regression executables.
#pragma once
#include <cydsp/core/AudioBuffer.h>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <vector>
#include <cyskalyr/core/Constants.h>
namespace cyphonyr::test {
struct Case {
    const char* name;
    void (*fn)();
};
inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}
inline int& failures() {
    static int count = 0;
    return count;
}
struct Registrar {
    Registrar(const char* name, void (*fn)()) {
        registry().push_back({name, fn});
    }
};
inline void fail(const char* file, int line, const char* expr) {
    ++failures();
    std::printf("    FAILED %s:%d: %s\n", file, line, expr);
    std::fflush(stdout);
}
inline int runAll(const char* suite) {
    std::printf("[%s] %zu test cases\n", suite, registry().size());
    int failedCases = 0;
    for (const auto& c : registry()) {
        const int before = failures();
        std::printf("  - %s\n", c.name);
        std::fflush(stdout);
        c.fn();
        if (failures() != before)
            ++failedCases;
    }
    std::printf("[%s] %s: %d failed case(s), %d failed check(s)\n", suite,
                failedCases ? "FAIL" : "PASS", failedCases, failures());
    return failedCases ? 1 : 0;
}

// ---- signal helpers ----
inline double rms(std::span<const float> s) {
    if (s.empty())
        return 0;
    double acc = 0;
    for (float v : s)
        acc += double(v) * v;
    return cyskalyr::sqrt(acc / double(s.size()));
}
inline double peak(std::span<const float> s) {
    double p = 0;
    for (float v : s)
        p = cyskalyr::max(p, cyskalyr::abs(double(v)));
    return p;
}
inline double energy(std::span<const float> s) {
    double acc = 0;
    for (float v : s)
        acc += double(v) * v;
    return acc;
}
inline double maxStep(std::span<const float> s) {
    double m = 0;
    for (std::size_t i = 1; i < s.size(); ++i)
        m = cyskalyr::max(m, cyskalyr::abs(double(s[i]) - s[i - 1]));
    return m;
}
inline double toDb(double v) {
    return v <= 1e-12 ? -240.0 : 20.0 * cyskalyr::log10(v);
}
// Goertzel magnitude (amplitude of a sinusoid at `hz`) over the span.
inline double toneAmplitude(std::span<const float> s, double hz, double rate) {
    const double w = cyskalyr::Constants<double>::twoPi * hz / rate, k = 2.0 * cyskalyr::cos(w);
    double s1 = 0, s2 = 0;
    for (float x : s) {
        const double s0 = x + k * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double re = s1 - s2 * cyskalyr::cos(w), im = s2 * cyskalyr::sin(w);
    return 2.0 * cyskalyr::sqrt(re * re + im * im) / double(s.size());
}
inline std::span<const float> span(const cydsp::AudioBuffer<float>& b, std::size_t ch,
                                   std::size_t first, std::size_t count) {
    return b.block().channel(ch).subspan(first, count);
}
} // namespace cyphonyr::test

#define CY_TEST(name)                                                                              \
    static void name();                                                                            \
    static ::cyphonyr::test::Registrar name##_registrar(#name, &name);                             \
    static void name()
#define CY_CHECK(expr)                                                                             \
    do {                                                                                           \
        if (!(expr))                                                                               \
            ::cyphonyr::test::fail(__FILE__, __LINE__, #expr);                                     \
    } while (0)
#define CY_CHECK_NEAR(a, b, eps)                                                                   \
    do {                                                                                           \
        const double cy_a_ = double(a), cy_b_ = double(b);                                         \
        if (!(cyskalyr::abs(cy_a_ - cy_b_) <= double(eps))) {                                          \
            std::printf("    values: %.9g vs %.9g (eps %.3g)\n", cy_a_, cy_b_, double(eps));      \
            ::cyphonyr::test::fail(__FILE__, __LINE__, #a " ~= " #b);                              \
        }                                                                                          \
    } while (0)
#define CY_CHECK_OK(expr)                                                                          \
    do {                                                                                           \
        const auto cy_s_ = (expr);                                                                 \
        if (cy_s_ != ::cyphonyr::Status::ok) {                                                     \
            std::printf("    status: %s\n", ::cyphonyr::toString(cy_s_));                          \
            ::cyphonyr::test::fail(__FILE__, __LINE__, #expr " == ok");                            \
        }                                                                                          \
    } while (0)
#define CY_TEST_MAIN(suite)                                                                        \
    int main() {                                                                                   \
        return ::cyphonyr::test::runAll(suite);                                                    \
    }
