// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Replaces every global operator new/delete of the test executable. While a RealtimeScope is
// alive on the current thread, each allocation (and deallocation) is counted: the audio
// render path must keep both counters at zero.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#if defined(_MSC_VER)
#include <malloc.h>
#else
#include <stdlib.h> // posix_memalign (std::aligned_alloc needs Android API 28)
#endif
namespace cyphonyr::test {
inline thread_local bool tlRealtime = false;
inline std::atomic<std::uint64_t> realtimeAllocations{0};
inline std::atomic<std::uint64_t> realtimeDeallocations{0};
inline std::atomic<std::uint64_t> totalAllocations{0};
struct RealtimeScope {
    RealtimeScope() noexcept {
        tlRealtime = true;
    }
    ~RealtimeScope() {
        tlRealtime = false;
    }
};
inline void* hookAlloc(std::size_t size, std::size_t align, bool nothrow) {
    totalAllocations.fetch_add(1, std::memory_order_relaxed);
    if (tlRealtime)
        realtimeAllocations.fetch_add(1, std::memory_order_relaxed);
    if (size == 0)
        size = 1;
    void* p = nullptr;
    if (align <= alignof(std::max_align_t)) {
        p = std::malloc(size);
    } else {
#if defined(_MSC_VER)
        p = _aligned_malloc(size, align);
#else
        if (posix_memalign(&p, align, size) != 0)
            p = nullptr;
#endif
    }
    if (!p && !nothrow)
        throw std::bad_alloc();
    return p;
}
inline void hookFree(void* p, std::size_t align) noexcept {
    if (!p)
        return;
    if (tlRealtime)
        realtimeDeallocations.fetch_add(1, std::memory_order_relaxed);
    if (align <= alignof(std::max_align_t)) {
        std::free(p);
    } else {
#if defined(_MSC_VER)
        _aligned_free(p);
#else
        std::free(p);
#endif
    }
}
} // namespace cyphonyr::test

#define CYPHONYR_INSTALL_ALLOCATION_HOOK                                                           \
    void* operator new(std::size_t n) {                                                            \
        return ::cyphonyr::test::hookAlloc(n, 0, false);                                           \
    }                                                                                              \
    void* operator new[](std::size_t n) {                                                          \
        return ::cyphonyr::test::hookAlloc(n, 0, false);                                           \
    }                                                                                              \
    void* operator new(std::size_t n, const std::nothrow_t&) noexcept {                            \
        return ::cyphonyr::test::hookAlloc(n, 0, true);                                            \
    }                                                                                              \
    void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {                          \
        return ::cyphonyr::test::hookAlloc(n, 0, true);                                            \
    }                                                                                              \
    void* operator new(std::size_t n, std::align_val_t a) {                                        \
        return ::cyphonyr::test::hookAlloc(n, std::size_t(a), false);                              \
    }                                                                                              \
    void* operator new[](std::size_t n, std::align_val_t a) {                                      \
        return ::cyphonyr::test::hookAlloc(n, std::size_t(a), false);                              \
    }                                                                                              \
    void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {        \
        return ::cyphonyr::test::hookAlloc(n, std::size_t(a), true);                               \
    }                                                                                              \
    void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {      \
        return ::cyphonyr::test::hookAlloc(n, std::size_t(a), true);                               \
    }                                                                                              \
    void operator delete(void* p) noexcept {                                                       \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete[](void* p) noexcept {                                                     \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete(void* p, std::size_t) noexcept {                                          \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete[](void* p, std::size_t) noexcept {                                        \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete(void* p, const std::nothrow_t&) noexcept {                                \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete[](void* p, const std::nothrow_t&) noexcept {                              \
        ::cyphonyr::test::hookFree(p, 0);                                                          \
    }                                                                                              \
    void operator delete(void* p, std::align_val_t a) noexcept {                                   \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }                                                                                              \
    void operator delete[](void* p, std::align_val_t a) noexcept {                                 \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }                                                                                              \
    void operator delete(void* p, std::size_t, std::align_val_t a) noexcept {                      \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }                                                                                              \
    void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept {                    \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }                                                                                              \
    void operator delete(void* p, std::align_val_t a, const std::nothrow_t&) noexcept {            \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }                                                                                              \
    void operator delete[](void* p, std::align_val_t a, const std::nothrow_t&) noexcept {          \
        ::cyphonyr::test::hookFree(p, std::size_t(a));                                             \
    }
