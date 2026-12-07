#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace itch {

// No bounds checks in here. I check a message's length once, before reading any field (ADR-004).
// Shifts instead of a cast: see ADR-002.

inline std::uint16_t load_be16(const std::byte* p) noexcept {
    return static_cast<std::uint16_t>((std::to_integer<unsigned>(p[0]) << 8) |
                                      std::to_integer<unsigned>(p[1]));
}

inline std::uint32_t load_be32(const std::byte* p) noexcept {
    return (std::uint32_t{load_be16(p)} << 16) | load_be16(p + 2);
}

inline std::uint64_t load_be48(const std::byte* p) noexcept {
    return (std::uint64_t{load_be16(p)} << 32) | load_be32(p + 2);
}

inline std::uint64_t load_be64(const std::byte* p) noexcept {
    return (std::uint64_t{load_be32(p)} << 32) | load_be32(p + 4);
}

// Alpha fields stay as they are on the wire: space padded, no terminator.
template <std::size_t N>
std::array<char, N> load_alpha(const std::byte* p) noexcept {
    std::array<char, N> out;
    std::memcpy(out.data(), p, N);
    return out;
}

}  // namespace itch
