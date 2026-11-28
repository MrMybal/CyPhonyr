// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Status.h"
#include <cydsp/core/SpscQueue.h>
#include <atomic>
#include <cstdint>
namespace cyphonyr {
// Single-producer / single-consumer lock-free channel built on cydsp::SpscQueue.
// prepare() allocates (control thread, both sides idle); push/pop never allocate, lock or
// block. A failed push (full queue) is counted, never retried by spinning.
template <class T>
    requires(std::is_trivially_copyable_v<T> && std::is_default_constructible_v<T>)
class CommandQueue {
  public:
    [[nodiscard]] Status prepare(std::size_t capacity) noexcept {
        dropped_.store(0, std::memory_order_relaxed);
        return fromDsp(queue_.prepare(capacity));
    }
    [[nodiscard]] bool push(const T& value) noexcept {
        if (queue_.push(value))
            return true;
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    [[nodiscard]] bool pop(T& value) noexcept {
        return queue_.pop(value);
    }
    [[nodiscard]] const T* peek() const noexcept {
        return queue_.peek();
    }
    bool discard() noexcept {
        return queue_.discard();
    }
    [[nodiscard]] std::size_t capacity() const noexcept {
        return queue_.capacity();
    }
    // Pushes rejected because the queue was full (producer side counter).
    [[nodiscard]] std::uint64_t dropped() const noexcept {
        return dropped_.load(std::memory_order_relaxed);
    }

  private:
    cydsp::SpscQueue<T> queue_;
    std::atomic<std::uint64_t> dropped_{0};
};
} // namespace cyphonyr
