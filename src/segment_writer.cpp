#include "trishula/segment_writer.hpp"

#include <fstream>
#include <vector>

namespace trishula {

SegmentReceipt SegmentWriter::write_segment(
    const std::filesystem::path& path,
    std::span<const TelemetryFrame> frames) {
    SegmentReceipt receipt{};
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return receipt;
    }

    Sha256 hasher;
    const auto byte_size = static_cast<std::streamsize>(
        frames.size() * sizeof(TelemetryFrame));
    if (byte_size > 0) {
        const auto* ptr = reinterpret_cast<const char*>(frames.data());
        out.write(ptr, byte_size);
        hasher.update(frames.data(), static_cast<std::size_t>(byte_size));
    }

    out.flush();
    if (!out.good()) {
        return receipt;
    }

    receipt.frame_count = static_cast<std::uint64_t>(frames.size());
    receipt.sha256 = hasher.finalize();
    receipt.ok = true;
    return receipt;
}

bool SegmentWriter::verify_segment(const std::filesystem::path& path,
                                   const Sha256Digest& expected_digest) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    Sha256 hasher;
    std::vector<char> chunk(4096);
    while (in.good()) {
        in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto n = in.gcount();
        if (n > 0) {
            hasher.update(chunk.data(), static_cast<std::size_t>(n));
        }
    }

    return hasher.finalize() == expected_digest;
}

}  // namespace trishula
