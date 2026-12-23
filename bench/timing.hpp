#pragma once

#ifndef __x86_64__
#error "the timer reads the x86 time stamp counter"
#endif

#include <x86intrin.h>

#include <chrono>
#include <cstdint>

namespace bench {

// The lfences keep the timed work from drifting across the reading on either side.
inline std::uint64_t start_ticks() noexcept {
    _mm_lfence();
    const std::uint64_t t = __rdtsc();
    _mm_lfence();
    return t;
}

inline std::uint64_t stop_ticks() noexcept {
    unsigned core = 0;
    const std::uint64_t t = __rdtscp(&core);
    _mm_lfence();
    return t;
}

// The counter runs at a fixed rate that isn't the core clock, so I measure it.
inline double ticks_per_ns() {
    using clock = std::chrono::steady_clock;
    const auto from = clock::now();
    const std::uint64_t first = start_ticks();
    while (clock::now() - from < std::chrono::milliseconds(200)) {
    }
    const std::uint64_t last = stop_ticks();
    const std::chrono::duration<double, std::nano> elapsed = clock::now() - from;
    return static_cast<double>(last - first) / elapsed.count();
}

}  // namespace bench
