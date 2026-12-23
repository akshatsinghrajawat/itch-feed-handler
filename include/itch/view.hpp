#pragma once

#include <cstdint>

// What both books show the outside (ADR-011), and what they count while doing it.

namespace itch {

enum class Side : std::uint8_t { bid = 0, ask = 1 };

// A side with no orders has price 0 and quantity 0. The quantity is what says it is empty.
struct Bbo {
    std::uint32_t bid_price = 0;
    std::uint64_t bid_quantity = 0;
    std::uint32_t ask_price = 0;
    std::uint64_t ask_quantity = 0;

    bool operator==(const Bbo&) const = default;
};

struct IgnoreChanges {
    void operator()(std::uint16_t, const Bbo&) const noexcept {}
};

// The names match the census, so the two can be held against each other. The match and break
// counters are in volume.hpp.
struct BookAnomalies {
    std::uint64_t book_msg_unknown_locate = 0;
    std::uint64_t r_after_book_msg = 0;
    std::uint64_t locate_zero_book_msg = 0;
    std::uint64_t duplicate_live_reference = 0;
    std::uint64_t unknown_reference = 0;
    std::uint64_t share_underflow = 0;
    std::uint64_t replace_same_ref = 0;
    std::uint64_t replace_zero_shares = 0;
    std::uint64_t locate_mismatch = 0;
    std::uint64_t zero_reference = 0;
    std::uint64_t add_zero_shares = 0;
    std::uint64_t bad_side = 0;
    std::uint64_t bad_printable = 0;
    // messages that left a trading symbol locked or crossed between Q and M
    std::uint64_t crossed_in_market_hours = 0;
    // E for an order that wasn't first in line at its price
    std::uint64_t head_of_queue_miss = 0;

    bool operator==(const BookAnomalies&) const = default;

    template <class Visitor>
    void visit(Visitor&& f) const {
        f("book_msg_unknown_locate", book_msg_unknown_locate);
        f("r_after_book_msg", r_after_book_msg);
        f("locate_zero_book_msg", locate_zero_book_msg);
        f("duplicate_live_reference", duplicate_live_reference);
        f("unknown_reference", unknown_reference);
        f("share_underflow", share_underflow);
        f("replace_same_ref", replace_same_ref);
        f("replace_zero_shares", replace_zero_shares);
        f("locate_mismatch", locate_mismatch);
        f("zero_reference", zero_reference);
        f("add_zero_shares", add_zero_shares);
        f("bad_side", bad_side);
        f("bad_printable", bad_printable);
        f("crossed_in_market_hours", crossed_in_market_hours);
        f("head_of_queue_miss", head_of_queue_miss);
    }
};

}  // namespace itch
