#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

#include "trishula/clock_floor_logger.hpp"
#include "trishula/sha256.hpp"

namespace trishula {

struct SegmentReceipt {
    std::uint64_t frame_count{0};
    Sha256Digest sha256{};
    bool ok{false};
};

/// Binary segment writer that persists drained `TelemetryFrame` batches with a
/// deterministic SHA-256 integrity digest.
class SegmentWriter {
public:
    static SegmentReceipt write_segment(
        const std::filesystem::path& path,
        std::span<const TelemetryFrame> frames);

    static bool verify_segment(const std::filesystem::path& path,
                               const Sha256Digest& expected_digest);
};

}  // namespace trishula
