#pragma once

#include <atomic>
#include <cstdint>

namespace bench {

// stays at zero unless the program also includes allocation_hooks.hpp
inline std::atomic<std::uint64_t> allocations{0};

inline std::uint64_t allocation_count() noexcept {
    return allocations.load(std::memory_order_relaxed);
}

}  // namespace bench
