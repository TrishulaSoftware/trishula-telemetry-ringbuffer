#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <utility>

namespace trishula {

/// Cache-line size assumption for false-sharing isolation on x86_64 / ARM64.
inline constexpr std::size_t kCacheLineBytes = 64;

/// Lock-free Single-Producer / Single-Consumer (SPSC) bounded ring buffer.
///
/// Capacity must be a power of two >= 2. Because one slot distinguishes full
/// from empty, usable capacity is `Capacity - 1`.
///
/// Wait-free progress guarantee for both producer (`try_push`) and consumer
/// (`try_pop`) with zero dynamic memory allocation after construction.
template <typename T, std::size_t Capacity>
class SpscRingBuffer {
    static_assert(Capacity >= 2, "SpscRingBuffer capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "SpscRingBuffer capacity must be a power of two");
    static_assert(std::is_nothrow_move_assignable_v<T> ||
                      std::is_nothrow_copy_assignable_v<T>,
                  "T must be nothrow move- or copy-assignable");

public:
    static constexpr std::size_t kBufferCapacity = Capacity;
    static constexpr std::size_t kUsableCapacity = Capacity - 1;
    static constexpr std::size_t kMask = Capacity - 1;

    constexpr SpscRingBuffer() noexcept = default;
    SpscRingBuffer(const SpscRingBuffer&) = delete;
    SpscRingBuffer& operator=(const SpscRingBuffer&) = delete;
    SpscRingBuffer(SpscRingBuffer&&) = delete;
    SpscRingBuffer& operator=(SpscRingBuffer&&) = delete;

    /// Producer-only: attempts to enqueue an element without blocking.
    /// Returns false (and increments dropped counter) if the buffer is full.
    bool try_push(const T& value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next = (head + 1) & kMask;

        if (next == cached_tail_) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (next == cached_tail_) {
                dropped_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
        }

        storage_[head] = value;
        head_.store(next, std::memory_order_release);
        return true;
    }

    /// Producer-only: move-enqueue overload.
    bool try_push(T&& value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next = (head + 1) & kMask;

        if (next == cached_tail_) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (next == cached_tail_) {
                dropped_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
        }

        storage_[head] = std::move(value);
        head_.store(next, std::memory_order_release);
        return true;
    }

    /// Consumer-only: attempts to dequeue an element without blocking.
    /// Returns false if the buffer is empty.
    bool try_pop(T& out) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);

        if (tail == cached_head_) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (tail == cached_head_) {
                return false;
            }
        }

        out = std::move(storage_[tail]);
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    /// Producer-only: enqueues up to `items.size()` elements with a single
    /// release store. Returns the number of elements actually enqueued.
    std::size_t try_push_bulk(std::span<const T> items) noexcept {
        if (items.empty()) {
            return 0;
        }

        const std::size_t head = head_.load(std::memory_order_relaxed);
        std::size_t free_slots = (cached_tail_ - head - 1) & kMask;

        if (free_slots < items.size()) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            free_slots = (cached_tail_ - head - 1) & kMask;
        }

        const std::size_t to_write = std::min(items.size(), free_slots);
        if (to_write < items.size()) {
            dropped_.fetch_add(items.size() - to_write,
                               std::memory_order_relaxed);
        }
        if (to_write == 0) {
            return 0;
        }

        std::size_t idx = head;
        for (std::size_t i = 0; i < to_write; ++i) {
            storage_[idx] = items[i];
            idx = (idx + 1) & kMask;
        }

        head_.store(idx, std::memory_order_release);
        return to_write;
    }

    /// Consumer-only: dequeues up to `out.size()` elements with a single
    /// release store. Returns the number of elements actually dequeued.
    std::size_t try_pop_bulk(std::span<T> out) noexcept {
        if (out.empty()) {
            return 0;
        }

        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        std::size_t available = (cached_head_ - tail) & kMask;

        if (available < out.size()) {
            cached_head_ = head_.load(std::memory_order_acquire);
            available = (cached_head_ - tail) & kMask;
        }

        const std::size_t to_read = std::min(out.size(), available);
        if (to_read == 0) {
            return 0;
        }

        std::size_t idx = tail;
        for (std::size_t i = 0; i < to_read; ++i) {
            out[i] = std::move(storage_[idx]);
            idx = (idx + 1) & kMask;
        }

        tail_.store(idx, std::memory_order_release);
        return to_read;
    }

    [[nodiscard]] bool empty() const noexcept {
        return head_.load(std::memory_order_acquire) ==
               tail_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::size_t size_approx() const noexcept {
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return (head - tail) & kMask;
    }

    [[nodiscard]] static constexpr std::size_t capacity() noexcept {
        return kUsableCapacity;
    }

    [[nodiscard]] std::uint64_t dropped_count() const noexcept {
        return dropped_.load(std::memory_order_relaxed);
    }

private:
    alignas(kCacheLineBytes) std::atomic<std::size_t> head_{0};
    std::size_t cached_tail_{0};

    alignas(kCacheLineBytes) std::atomic<std::size_t> tail_{0};
    std::size_t cached_head_{0};

    alignas(kCacheLineBytes) std::atomic<std::uint64_t> dropped_{0};

    alignas(kCacheLineBytes) std::array<T, Capacity> storage_{};
};

}  // namespace trishula
