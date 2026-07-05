#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <new>

namespace ob {

template <class T, std::size_t N>
class SpscRing {
    static_assert(N >= 2, "capacity must be >= 2");
    static_assert((N & (N - 1)) == 0, "capacity must be a power of two");

public:
    SpscRing()
        : buf_(std::make_unique<Slot[]>(N)) {}

    SpscRing(const SpscRing&)            = delete;
    SpscRing& operator=(const SpscRing&) = delete;

    static constexpr std::size_t capacity() noexcept { return N; }

    bool try_push(const T& value) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto tail = tail_.load(std::memory_order_acquire);
        if (head - tail == N) return false;
        buf_[head & kMask].value = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool try_pop(T& out) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);
        const auto head = head_.load(std::memory_order_acquire);
        if (head == tail) return false;
        out = buf_[tail & kMask].value;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t kMask = N - 1;
    static constexpr std::size_t kCacheLine = 64;

    struct alignas(kCacheLine) Slot { T value; };

    alignas(kCacheLine) std::atomic<std::size_t> head_{0};
    alignas(kCacheLine) std::atomic<std::size_t> tail_{0};
    std::unique_ptr<Slot[]> buf_;
};

}  // namespace ob
