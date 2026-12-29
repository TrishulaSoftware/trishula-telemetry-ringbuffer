#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace trishula {

using Sha256Digest = std::array<std::uint8_t, 32>;

/// Pure C++20 SHA-256 implementation (FIPS 180-4) with zero external
/// dependencies for deterministic telemetry segment integrity digests.
class Sha256 {
public:
    Sha256() noexcept;

    void update(std::span<const std::uint8_t> data) noexcept;
    void update(const void* data, std::size_t length) noexcept;
    [[nodiscard]] Sha256Digest finalize() noexcept;

    [[nodiscard]] static Sha256Digest hash(
        std::span<const std::uint8_t> data) noexcept;
    [[nodiscard]] static std::string to_hex(const Sha256Digest& digest);

private:
    void transform(const std::uint8_t block[64]) noexcept;

    std::array<std::uint32_t, 8> state_{};
    std::array<std::uint8_t, 64> buffer_{};
    std::size_t buffer_len_{0};
    std::uint64_t total_bits_{0};
};

}  // namespace trishula
