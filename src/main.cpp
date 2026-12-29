#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

#include "trishula/clock_floor_logger.hpp"

int main() {
    constexpr std::uint64_t kTotalFrames = 100'000;
    trishula::ClockFloorLogger logger{1000};
    std::atomic<bool> producer_done{false};
    std::uint64_t consumed = 0;
    std::uint64_t last_floor_ns = 0;

    const auto start = std::chrono::steady_clock::now();

    std::thread consumer([&]() {
        trishula::TelemetryFrame frame{};
        while (!producer_done.load(std::memory_order_acquire) ||
               !logger.empty()) {
            if (logger.try_pop(frame)) {
                last_floor_ns = frame.floor_timestamp_ns;
                ++consumed;
            }
        }
    });

    for (std::uint64_t i = 0; i < kTotalFrames; ++i) {
        const double rf_dbm = -45.0 + static_cast<double>(i % 100) * 0.1;
        while (!logger.log(static_cast<std::uint32_t>(i % 4),
                           trishula::TelemetryLevel::kInfo, rf_dbm)) {
            std::this_thread::yield();
        }
    }

    producer_done.store(true, std::memory_order_release);
    consumer.join();

    const auto elapsed =
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start);
    const auto stats = logger.stats();

    std::cout << "trishula-telemetry-ringbuffer demo\n"
              << "  Published : " << stats.published << "\n"
              << "  Drained   : " << consumed << "\n"
              << "  Dropped   : " << stats.dropped << "\n"
              << "  Clamped   : " << stats.clock_floor_clamps << "\n"
              << "  LastFloor : " << last_floor_ns << " ns\n"
              << "  Elapsed   : " << elapsed.count() << " us\n";

    return 0;
}
