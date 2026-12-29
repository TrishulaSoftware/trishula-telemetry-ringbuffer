#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include "trishula/spsc_ring_buffer.hpp"

namespace trishula {

enum class TelemetryLevel : std::uint8_t {
    kTrace = 0,
    kInfo = 1,
    kWarn = 2,
    kFault = 3,
};

/// Fixed-width, trivially copyable telemetry frame designed for RF and
/// test-measurement hot paths. Fits cleanly in a single 64-byte cache line.
struct alignas(kCacheLineBytes) TelemetryFrame {
    std::uint64_t sequence_id{0};
    std::uint64_t raw_timestamp_ns{0};
    std::uint64_t floor_timestamp_ns{0};
    double sample_value{0.0};
    std::uint32_t channel_id{0};
    TelemetryLevel level{TelemetryLevel::kInfo};
    std::uint8_t clamped{0};  // 1 if raw_timestamp_ns was below the clock floor
    std::uint16_t flags{0};
    std::uint8_t reserved[24]{};
};

static_assert(sizeof(TelemetryFrame) == kCacheLineBytes,
              "TelemetryFrame must fit in exactly one 64-byte cache line");

struct LoggerStats {
    std::uint64_t published{0};
    std::uint64_t drained{0};
    std::uint64_t dropped{0};
    std::uint64_t clock_floor_clamps{0};
    std::uint64_t last_floor_ns{0};
};

/// Deterministic clock-floor telemetry logger backed by a lock-free SPSC ring
/// buffer. Guarantees monotonically non-decreasing `floor_timestamp_ns` values
/// even when the upstream clock source jitters or steps backward.
class ClockFloorLogger {
public:
    static constexpr std::size_t kDefaultCapacity = 4096;

    explicit ClockFloorLogger(std::uint64_t initial_floor_ns = 0) noexcept;

    /// Producer-only: logs a telemetry sample using an explicit raw timestamp
    /// (in nanoseconds). Useful for deterministic replay, hardware PTP stamps,
    /// and unit testing.
    bool log_at(std::uint32_t channel_id,
                TelemetryLevel level,
                double sample_value,
                std::uint64_t raw_timestamp_ns,
                std::uint16_t flags = 0) noexcept;

    /// Producer-only: logs a telemetry sample using `std::chrono::steady_clock`.
    bool log(std::uint32_t channel_id,
             TelemetryLevel level,
             double sample_value,
             std::uint16_t flags = 0) noexcept;

    /// Consumer-only: pops a single frame if available.
    bool try_pop(TelemetryFrame& out) noexcept;

    /// Consumer-only: drains all currently queued frames into `sink`.
    std::size_t drain(const std::function<void(const TelemetryFrame&)>& sink);

    [[nodiscard]] LoggerStats stats() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return buffer_.empty(); }
    [[nodiscard]] static constexpr std::size_t capacity() noexcept {
        return decltype(buffer_)::capacity();
    }

private:
    SpscRingBuffer<TelemetryFrame, kDefaultCapacity> buffer_{};
    std::uint64_t sequence_id_{0};
    std::uint64_t clock_floor_ns_{0};
    std::uint64_t published_{0};
    std::uint64_t drained_{0};
    std::uint64_t clock_floor_clamps_{0};
};

}  // namespace trishula
