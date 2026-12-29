#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <thread>
#include <vector>

#include "trishula/clock_floor_logger.hpp"
#include "trishula/segment_writer.hpp"
#include "trishula/sha256.hpp"
#include "trishula/spsc_ring_buffer.hpp"

namespace {

void test_fifo_and_bounds() {
    trishula::SpscRingBuffer<int, 8> rb;
    assert(rb.empty());
    assert(rb.capacity() == 7);

    int out = -1;
    assert(!rb.try_pop(out));

    for (int i = 1; i <= 7; ++i) {
        assert(rb.try_push(i));
    }
    assert(rb.size_approx() == 7);
    assert(!rb.try_push(8));
    assert(rb.dropped_count() == 1);

    for (int i = 1; i <= 7; ++i) {
        assert(rb.try_pop(out));
        assert(out == i);
    }
    assert(rb.empty());
    assert(!rb.try_pop(out));
}

void test_bulk_push_and_pop() {
    trishula::SpscRingBuffer<int, 8> rb;
    const std::array<int, 5> batch_a{10, 20, 30, 40, 50};
    assert(rb.try_push_bulk(batch_a) == 5);
    assert(rb.size_approx() == 5);

    // Only 2 free slots remain (usable capacity is 7).
    const std::array<int, 4> batch_b{60, 70, 80, 90};
    assert(rb.try_push_bulk(batch_b) == 2);
    assert(rb.dropped_count() == 2);

    std::array<int, 4> out_a{};
    assert(rb.try_pop_bulk(out_a) == 4);
    assert(out_a[0] == 10 && out_a[3] == 40);

    std::array<int, 4> out_b{};
    assert(rb.try_pop_bulk(out_b) == 3);
    assert(out_b[0] == 50 && out_b[1] == 60 && out_b[2] == 70);
    assert(rb.empty());
}

void test_wrap_around() {
    trishula::SpscRingBuffer<std::uint64_t, 4> rb;
    std::uint64_t out = 0;

    for (std::uint64_t round = 0; round < 50; ++round) {
        assert(rb.try_push(round * 2));
        assert(rb.try_push(round * 2 + 1));
        assert(rb.try_pop(out) && out == round * 2);
        assert(rb.try_pop(out) && out == round * 2 + 1);
    }
    assert(rb.empty());
    assert(rb.dropped_count() == 0);
}

void test_clock_floor_monotonicity() {
    trishula::ClockFloorLogger logger{1000};
    assert(logger.log_at(0, trishula::TelemetryLevel::kInfo, -30.0, 900));
    assert(logger.log_at(1, trishula::TelemetryLevel::kInfo, -29.5, 1200));
    assert(logger.log_at(2, trishula::TelemetryLevel::kWarn, -28.0, 1100));
    assert(logger.log_at(3, trishula::TelemetryLevel::kFault, -10.0, 1500));

    trishula::TelemetryFrame frame{};
    assert(logger.try_pop(frame));
    assert(frame.sequence_id == 1);
    assert(frame.raw_timestamp_ns == 900);
    assert(frame.floor_timestamp_ns == 1000);
    assert(frame.clamped == 1);

    assert(logger.try_pop(frame));
    assert(frame.sequence_id == 2);
    assert(frame.floor_timestamp_ns == 1200);
    assert(frame.clamped == 0);

    assert(logger.try_pop(frame));
    assert(frame.sequence_id == 3);
    assert(frame.raw_timestamp_ns == 1100);
    assert(frame.floor_timestamp_ns == 1200);
    assert(frame.clamped == 1);

    assert(logger.try_pop(frame));
    assert(frame.sequence_id == 4);
    assert(frame.floor_timestamp_ns == 1500);
    assert(frame.clamped == 0);

    const auto stats = logger.stats();
    assert(stats.published == 4);
    assert(stats.drained == 4);
    assert(stats.dropped == 0);
    assert(stats.clock_floor_clamps == 2);
    assert(stats.last_floor_ns == 1500);
}

void test_extreme_timestamps() {
    const std::uint64_t near_max = std::numeric_limits<std::uint64_t>::max() - 5;
    trishula::ClockFloorLogger logger{near_max};
    assert(logger.log_at(0, trishula::TelemetryLevel::kInfo, 1.0, near_max - 10));
    assert(logger.log_at(0, trishula::TelemetryLevel::kInfo, 2.0, near_max + 2));

    trishula::TelemetryFrame frame{};
    assert(logger.try_pop(frame));
    assert(frame.floor_timestamp_ns == near_max && frame.clamped == 1);
    assert(logger.try_pop(frame));
    assert(frame.floor_timestamp_ns == near_max + 2 && frame.clamped == 0);
}

void test_sha256_and_segment_writer() {
    const std::string abc = "abc";
    const auto abc_digest = trishula::Sha256::hash(
        {reinterpret_cast<const std::uint8_t*>(abc.data()), abc.size()});
    assert(trishula::Sha256::to_hex(abc_digest) ==
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const std::filesystem::path tmp_path =
        std::filesystem::temp_directory_path() / "trishula_segment_test.bin";
    std::vector<trishula::TelemetryFrame> frames(4);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        frames[i].sequence_id = static_cast<std::uint64_t>(i + 1);
        frames[i].sample_value = -20.0 + static_cast<double>(i);
    }

    const auto receipt = trishula::SegmentWriter::write_segment(tmp_path, frames);
    assert(receipt.ok && receipt.frame_count == 4);
    assert(trishula::SegmentWriter::verify_segment(tmp_path, receipt.sha256));

    // Tamper probe: flip one byte and verify digest check rejects it.
    {
        std::fstream file(tmp_path, std::ios::in | std::ios::out | std::ios::binary);
        assert(file.is_open());
        char b = 0;
        file.read(&b, 1);
        file.seekp(0);
        b ^= 0x01;
        file.write(&b, 1);
    }
    assert(!trishula::SegmentWriter::verify_segment(tmp_path, receipt.sha256));
    std::filesystem::remove(tmp_path);
}

void test_multithreaded_spsc_stress() {
    constexpr std::uint64_t kCount = 50'000;
    trishula::ClockFloorLogger logger{0};
    std::atomic<bool> done{false};
    std::uint64_t seen = 0;
    std::uint64_t prev_seq = 0;
    std::uint64_t prev_floor = 0;

    std::thread consumer([&]() {
        trishula::TelemetryFrame frame{};
        while (!done.load(std::memory_order_acquire) || !logger.empty()) {
            if (logger.try_pop(frame)) {
                assert(frame.sequence_id == prev_seq + 1);
                assert(frame.floor_timestamp_ns >= prev_floor);
                prev_seq = frame.sequence_id;
                prev_floor = frame.floor_timestamp_ns;
                ++seen;
            }
        }
    });

    for (std::uint64_t i = 0; i < kCount; ++i) {
        // Inject occasional backward jitter to exercise the clock floor.
        const std::uint64_t raw_ts = (i % 17 == 0 && i > 0) ? (i - 1) : (i + 10);
        while (!logger.log_at(static_cast<std::uint32_t>(i & 3U),
                              trishula::TelemetryLevel::kInfo,
                              static_cast<double>(i), raw_ts)) {
            std::this_thread::yield();
        }
    }

    done.store(true, std::memory_order_release);
    consumer.join();

    assert(seen == kCount);
}

}  // namespace

int main() {
    test_fifo_and_bounds();
    test_bulk_push_and_pop();
    test_wrap_around();
    test_clock_floor_monotonicity();
    test_extreme_timestamps();
    test_sha256_and_segment_writer();
    test_multithreaded_spsc_stress();
    std::cout << "All trishula-telemetry-ringbuffer tests passed.\n";
    return 0;
}
