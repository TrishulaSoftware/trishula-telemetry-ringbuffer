#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

#include "trishula/spsc_ring_buffer.hpp"
#include "trishula/timestamp_source.hpp"

int main() {
    constexpr std::size_t kSamples = 50'000;
    trishula::SpscRingBuffer<std::uint64_t, 4096> rb;
    std::vector<std::uint64_t> latencies_ns;
    latencies_ns.reserve(kSamples);

    std::atomic<bool> done{false};

    std::thread consumer([&]() {
        std::uint64_t send_ns = 0;
        while (!done.load(std::memory_order_acquire) || !rb.empty()) {
            if (rb.try_pop(send_ns)) {
                const std::uint64_t recv_ns = trishula::steady_now_ns();
                latencies_ns.push_back(recv_ns >= send_ns ? (recv_ns - send_ns)
                                                          : 0);
            }
        }
    });

    for (std::size_t i = 0; i < kSamples; ++i) {
        const std::uint64_t ts = trishula::steady_now_ns();
        while (!rb.try_push(ts)) {
            std::this_thread::yield();
        }
    }

    done.store(true, std::memory_order_release);
    consumer.join();

    if (latencies_ns.empty()) {
        std::cerr << "No samples recorded.\n";
        return 1;
    }

    std::sort(latencies_ns.begin(), latencies_ns.end());
    auto pct = [&](double p) -> std::uint64_t {
        const auto idx = static_cast<std::size_t>(
            p * static_cast<double>(latencies_ns.size() - 1));
        return latencies_ns[idx];
    };

    std::cout << "trishula-telemetry-ringbuffer latency benchmark ("
              << latencies_ns.size() << " samples)\n"
              << "  p50   : " << pct(0.50) << " ns\n"
              << "  p95   : " << pct(0.95) << " ns\n"
              << "  p99   : " << pct(0.99) << " ns\n"
              << "  p99.9 : " << pct(0.999) << " ns\n"
              << "  max   : " << latencies_ns.back() << " ns\n";
    return 0;
}
