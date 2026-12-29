#pragma once

#include <chrono>
#include <cstdint>

#if defined(_M_X64) || defined(__x86_64__)
#include <x86intrin.h>
#endif

namespace trishula {

/// Hardware timestamp helper supporting x86_64 RDTSC cycle counts with a
/// portable `std::chrono::steady_clock` nanosecond fallback.
[[nodiscard]] inline std::uint64_t read_tsc_or_monotonic() noexcept {
#if defined(_M_X64) || defined(__x86_64__)
    return static_cast<std::uint64_t>(__rdtsc());
#else
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
#endif
}

[[nodiscard]] inline std::uint64_t steady_now_ns() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

}  // namespace trishula
