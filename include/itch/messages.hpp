#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The seven messages that change a book. Offsets are in docs/spec.md, widths in ADR-010.

namespace itch {

struct Header {
    std::uint16_t stock_locate;
    std::uint16_t tracking_number;
    std::uint64_t timestamp;  // nanoseconds since midnight
};

struct AddOrder {
    static constexpr char type = 'A';
    static constexpr std::size_t wire_size = 36;
    Header header;
    std::uint64_t reference;
    char side;
    std::uint32_t shares;
    std::array<char, 8> stock;
    std::uint32_t price;
};

// F is A with four more bytes. Not a derived struct: a handler written for AddOrder would then
// take F too without anyone deciding that it should.
struct AddOrderMpid {
    static constexpr char type = 'F';
    static constexpr std::size_t wire_size = 40;
    AddOrder order;
    std::array<char, 4> attribution;
};

struct OrderExecuted {
    static constexpr char type = 'E';
    static constexpr std::size_t wire_size = 31;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;
    std::uint64_t match_number;
};

struct OrderExecutedWithPrice {
    static constexpr char type = 'C';
    static constexpr std::size_t wire_size = 36;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;
    std::uint64_t match_number;
    char printable;
    std::uint32_t price;
};

struct OrderCancel {
    static constexpr char type = 'X';
    static constexpr std::size_t wire_size = 23;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;  // the shares removed, not the shares left
};

struct OrderDelete {
    static constexpr char type = 'D';
    static constexpr std::size_t wire_size = 19;
    Header header;
    std::uint64_t reference;
};

struct OrderReplace {
    static constexpr char type = 'U';
    static constexpr std::size_t wire_size = 35;
    Header header;
    std::uint64_t original_reference;
    std::uint64_t new_reference;
    std::uint32_t shares;
    std::uint32_t price;
};

}  // namespace itch
