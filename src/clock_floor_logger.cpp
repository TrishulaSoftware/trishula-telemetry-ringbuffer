#include "trishula/clock_floor_logger.hpp"

#include <chrono>

namespace trishula {

namespace {

[[nodiscard]] std::uint64_t now_monotonic_ns() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

}  // namespace

ClockFloorLogger::ClockFloorLogger(std::uint64_t initial_floor_ns) noexcept
    : clock_floor_ns_(initial_floor_ns) {}

bool ClockFloorLogger::log_at(std::uint32_t channel_id,
                              TelemetryLevel level,
                              double sample_value,
                              std::uint64_t raw_timestamp_ns,
                              std::uint16_t flags) noexcept {
    const std::uint64_t next_seq = sequence_id_ + 1;
    const bool clamped = raw_timestamp_ns < clock_floor_ns_;
    const std::uint64_t effective_floor = clamped ? clock_floor_ns_ : raw_timestamp_ns;

    TelemetryFrame frame{};
    frame.sequence_id = next_seq;
    frame.raw_timestamp_ns = raw_timestamp_ns;
    frame.floor_timestamp_ns = effective_floor;
    frame.clamped = clamped ? 1 : 0;
    frame.sample_value = sample_value;
    frame.channel_id = channel_id;
    frame.level = level;
    frame.flags = flags;

    if (!buffer_.try_push(frame)) {
        return false;
    }

    sequence_id_ = next_seq;
    if (clamped) {
        ++clock_floor_clamps_;
    } else {
        clock_floor_ns_ = raw_timestamp_ns;
    }
    ++published_;
    return true;
}

bool ClockFloorLogger::log(std::uint32_t channel_id,
                           TelemetryLevel level,
                           double sample_value,
                           std::uint16_t flags) noexcept {
    return log_at(channel_id, level, sample_value, now_monotonic_ns(), flags);
}

bool ClockFloorLogger::try_pop(TelemetryFrame& out) noexcept {
    if (!buffer_.try_pop(out)) {
        return false;
    }
    ++drained_;
    return true;
}

std::size_t ClockFloorLogger::drain(
    const std::function<void(const TelemetryFrame&)>& sink) {
    std::size_t count = 0;
    TelemetryFrame frame{};
    while (try_pop(frame)) {
        sink(frame);
        ++count;
    }
    return count;
}

LoggerStats ClockFloorLogger::stats() const noexcept {
    return LoggerStats{
        .published = published_,
        .drained = drained_,
        .dropped = buffer_.dropped_count(),
        .clock_floor_clamps = clock_floor_clamps_,
        .last_floor_ns = clock_floor_ns_,
    };
}

}  // namespace trishula
