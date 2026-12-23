#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "itch/counters.hpp"
#include "itch/messages.hpp"

// One pass over a day, counting what the feed does. There is no book, only the state needed to
// count live orders and price levels, so std containers are fine. Nothing is kept per message.
namespace census {

// Open addressing, 8 bytes a slot, grows at 3/4 full. A day has more references than I want in an
// unordered_set. Key 0 is the empty slot, so it is never stored.
class ReferenceSet {
public:
    // false if the key was already there
    bool insert(std::uint64_t key) {
        if ((size_ + 1) * 4 > slots_.size() * 3) grow();
        if (!place(slots_, key)) return false;
        ++size_;
        return true;
    }

    std::size_t size() const noexcept { return size_; }

private:
    static std::uint64_t mix(std::uint64_t x) noexcept {
        x ^= x >> 33;
        x *= 0xFF51AFD7ED558CCDull;
        x ^= x >> 33;
        x *= 0xC4CEB9FE1A85EC53ull;
        return x ^ (x >> 33);
    }

    static bool place(std::vector<std::uint64_t>& slots, std::uint64_t key) noexcept {
        const std::size_t mask = slots.size() - 1;
        for (std::size_t i = mix(key) & mask;; i = (i + 1) & mask) {
            if (slots[i] == key) return false;
            if (slots[i] == 0) {
                slots[i] = key;
                return true;
            }
        }
    }

    void grow() {
        std::vector<std::uint64_t> bigger(slots_.size() * 2);
        for (const std::uint64_t key : slots_) {
            if (key != 0) place(bigger, key);
        }
        slots_.swap(bigger);
    }

    std::vector<std::uint64_t> slots_ = std::vector<std::uint64_t>(std::size_t{1} << 16);
    std::size_t size_ = 0;
};

// The anomaly counters, minus crossed_in_market_hours and head_of_queue_miss, which need a book. The decoder's own counters (itch::Counters) cover unknown_type, wrong_length,
// price_above_max, msg_after_end_of_messages and unknown_event_code.
struct Anomalies {
    std::uint64_t book_msg_unknown_locate = 0;
    std::uint64_t r_after_book_msg = 0;
    std::uint64_t locate_zero_book_msg = 0;
    std::uint64_t duplicate_live_reference = 0;
    std::uint64_t reference_reused_after_delete = 0;
    std::uint64_t unknown_reference = 0;
    std::uint64_t share_underflow = 0;
    std::uint64_t non_monotonic_timestamp = 0;
    std::uint64_t break_unknown_match = 0;
    std::uint64_t live_orders_at_end = 0;
    std::uint64_t replace_same_ref = 0;
    std::uint64_t replace_zero_shares = 0;
    std::uint64_t locate_mismatch = 0;
    std::uint64_t zero_reference = 0;
    std::uint64_t break_matched_q = 0;
    std::uint64_t break_matched_nonprintable_c = 0;
    std::uint64_t break_repeat = 0;
    std::uint64_t duplicate_match = 0;
    std::uint64_t add_zero_shares = 0;
    std::uint64_t bad_side = 0;
    std::uint64_t bad_printable = 0;

    template <class Visitor>
    void visit(Visitor&& f) const {
        f("book_msg_unknown_locate", book_msg_unknown_locate);
        f("r_after_book_msg", r_after_book_msg);
        f("locate_zero_book_msg", locate_zero_book_msg);
        f("duplicate_live_reference", duplicate_live_reference);
        f("reference_reused_after_delete", reference_reused_after_delete);
        f("unknown_reference", unknown_reference);
        f("share_underflow", share_underflow);
        f("non_monotonic_timestamp", non_monotonic_timestamp);
        f("break_unknown_match", break_unknown_match);
        f("live_orders_at_end", live_orders_at_end);
        f("replace_same_ref", replace_same_ref);
        f("replace_zero_shares", replace_zero_shares);
        f("locate_mismatch", locate_mismatch);
        f("zero_reference", zero_reference);
        f("break_matched_q", break_matched_q);
        f("break_matched_nonprintable_c", break_matched_nonprintable_c);
        f("break_repeat", break_repeat);
        f("duplicate_match", duplicate_match);
        f("add_zero_shares", add_zero_shares);
        f("bad_side", bad_side);
        f("bad_printable", bad_printable);
    }
};

struct Locate {
    std::uint64_t book_messages = 0;
    std::uint32_t live = 0;
    std::uint32_t peak_live = 0;
    std::array<std::uint32_t, 2> levels{};  // live price levels, bids then asks
    std::array<std::uint32_t, 2> peak_levels{};
    std::uint32_t total_levels = 0;
    std::uint32_t peak_total_levels = 0;
    std::uint32_t price_min = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t price_max = 0;
    bool seen = false;           // any message with this locate
    bool has_directory = false;  // an R for it
};

class Census {
public:
    std::array<std::uint64_t, 256> by_type{};
    Anomalies anomalies;
    std::vector<Locate> locates = std::vector<Locate>(65536);
    std::uint64_t messages = 0;
    std::uint64_t first_timestamp = 0;
    std::uint64_t last_timestamp = 0;
    std::uint64_t peak_live = 0;
    std::uint64_t min_reference = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t max_reference = 0;

    // Call once after the last message.
    void finish() { anomalies.live_orders_at_end = live_.size(); }

    std::uint64_t distinct_references() const noexcept { return seen_.size(); }

    void on(const itch::StockDirectory& m) {
        touch(m.type, m.header);
        Locate& l = locates[m.header.stock_locate];
        if (l.book_messages > 0) ++anomalies.r_after_book_msg;
        l.has_directory = true;
    }

    void on(const itch::AddOrder& m) { add(m.type, m.header, m); }
    void on(const itch::AddOrderMpid& m) { add(m.type, m.order.header, m.order); }

    void on(const itch::OrderExecuted& m) {
        touch(m.type, m.header);
        reduce(m.header, m.reference, m.shares);
        record_match(m.match_number, 'E');
    }

    void on(const itch::OrderExecutedWithPrice& m) {
        touch(m.type, m.header);
        reduce(m.header, m.reference, m.shares);
        if (m.printable != 'Y' && m.printable != 'N') ++anomalies.bad_printable;
        // N is the one that is left out of volume; anything unknown is treated the same way
        record_match(m.match_number, m.printable == 'Y' ? 'C' : 'N');
    }

    void on(const itch::OrderCancel& m) {
        touch(m.type, m.header);
        reduce(m.header, m.reference, m.shares);
    }

    void on(const itch::OrderDelete& m) {
        touch(m.type, m.header);
        book_touch(m.header);
        const auto it = find_live(m.header, m.reference);
        if (it != live_.end()) remove_live(it);
    }

    // Same rules as the book will have (ADR-011): check everything, then change everything.
    void on(const itch::OrderReplace& m) {
        touch(m.type, m.header);
        book_touch(m.header);
        if (m.new_reference == m.original_reference) {
            ++anomalies.replace_same_ref;
            return;
        }
        if (m.shares == 0) {
            ++anomalies.replace_zero_shares;
            return;
        }
        const auto it = find_live(m.header, m.original_reference);
        if (it == live_.end()) return;
        if (m.new_reference == 0) {
            ++anomalies.zero_reference;
            return;
        }
        if (live_.contains(m.new_reference)) {
            ++anomalies.duplicate_live_reference;
            return;
        }
        const Order old = it->second;
        remove_live(it);
        insert_live(m.new_reference, {m.price, m.shares, old.locate, old.side});
    }

    void on(const itch::Trade& m) {
        touch(m.type, m.header);
        record_match(m.match_number, 'P');
    }

    void on(const itch::CrossTrade& m) {
        touch(m.type, m.header);
        record_match(m.match_number, 'Q');
    }

    void on(const itch::BrokenTrade& m) {
        touch(m.type, m.header);
        if (!broken_.insert(m.match_number).second) {
            ++anomalies.break_repeat;
            return;
        }
        const auto it = matches_.find(m.match_number);
        if (it == matches_.end()) {
            ++anomalies.break_unknown_match;
        } else if (it->second == 'Q') {
            ++anomalies.break_matched_q;
        } else if (it->second == 'N') {
            ++anomalies.break_matched_nonprintable_c;
        }
    }

    template <class Other>
    void on(const Other& m) {
        touch(Other::type, m.header);
    }

private:
    struct Order {
        std::uint32_t price;
        std::uint32_t shares;
        std::uint16_t locate;
        std::uint8_t side;  // 0 bid, 1 ask
    };
    using Live = std::unordered_map<std::uint64_t, Order>;

    void touch(char type, const itch::Header& h) {
        ++by_type[static_cast<unsigned char>(type)];
        if (messages++ == 0) {
            first_timestamp = h.timestamp;
        } else if (h.timestamp < last_timestamp) {
            ++anomalies.non_monotonic_timestamp;
        }
        last_timestamp = h.timestamp;
        if (h.stock_locate != 0) locates[h.stock_locate].seen = true;
    }

    void book_touch(const itch::Header& h) {
        Locate& l = locates[h.stock_locate];
        ++l.book_messages;
        if (h.stock_locate == 0) {
            ++anomalies.locate_zero_book_msg;
        } else if (!l.has_directory) {
            ++anomalies.book_msg_unknown_locate;
        }
    }

    void add(char type, const itch::Header& h, const itch::AddOrder& m) {
        touch(type, h);
        book_touch(h);
        if (m.reference == 0) {
            ++anomalies.zero_reference;
        } else if (m.side != 'B' && m.side != 'S') {
            ++anomalies.bad_side;
        } else if (m.shares == 0) {
            ++anomalies.add_zero_shares;
        } else if (live_.contains(m.reference)) {
            // the first one stays; which one a book should keep is ADR-005's question
            ++anomalies.duplicate_live_reference;
        } else {
            insert_live(m.reference, {m.price, m.shares, h.stock_locate,
                                      static_cast<std::uint8_t>(m.side == 'B' ? 0 : 1)});
        }
    }

    Live::iterator find_live(const itch::Header& h, std::uint64_t reference) {
        const auto it = live_.find(reference);
        if (it == live_.end()) {
            ++anomalies.unknown_reference;
        } else if (it->second.locate != h.stock_locate) {
            ++anomalies.locate_mismatch;
        }
        return it;
    }

    // E, C and X. More shares than are left removes the order and counts the underflow.
    void reduce(const itch::Header& h, std::uint64_t reference, std::uint32_t shares) {
        book_touch(h);
        const auto it = find_live(h, reference);
        if (it == live_.end()) return;
        if (shares < it->second.shares) {
            it->second.shares -= shares;
            return;
        }
        if (shares > it->second.shares) ++anomalies.share_underflow;
        remove_live(it);
    }

    void record_match(std::uint64_t number, char kind) {
        const auto [it, fresh] = matches_.try_emplace(number, kind);
        if (fresh) return;
        ++anomalies.duplicate_match;
        // a later break has to find the execution that was counted (ADR-016)
        if (it->second == 'N') it->second = kind;
    }

    void insert_live(std::uint64_t reference, const Order& order) {
        if (!seen_.insert(reference)) ++anomalies.reference_reused_after_delete;
        min_reference = std::min(min_reference, reference);
        max_reference = std::max(max_reference, reference);

        live_.emplace(reference, order);
        peak_live = std::max<std::uint64_t>(peak_live, live_.size());

        Locate& l = locates[order.locate];
        l.peak_live = std::max(l.peak_live, ++l.live);
        l.price_min = std::min(l.price_min, order.price);
        l.price_max = std::max(l.price_max, order.price);

        std::uint32_t& orders_at_price = levels_[level_key(order)];
        if (++orders_at_price == 1) {
            const std::size_t side = order.side;
            l.peak_levels[side] = std::max(l.peak_levels[side], ++l.levels[side]);
            l.peak_total_levels = std::max(l.peak_total_levels, ++l.total_levels);
        }
    }

    void remove_live(Live::iterator it) {
        const Order order = it->second;
        live_.erase(it);
        Locate& l = locates[order.locate];
        --l.live;
        const auto level = levels_.find(level_key(order));
        if (--level->second == 0) {
            levels_.erase(level);
            --l.levels[order.side];
            --l.total_levels;
        }
    }

    static std::uint64_t level_key(const Order& o) noexcept {
        return (std::uint64_t{o.locate} << 33) | (std::uint64_t{o.side} << 32) | o.price;
    }

    Live live_;
    std::unordered_map<std::uint64_t, std::uint32_t> levels_;  // orders at each live level
    std::unordered_map<std::uint64_t, char> matches_;          // E, C (printable), N, P, Q
    std::unordered_set<std::uint64_t> broken_;
    ReferenceSet seen_;
};

namespace detail {

inline void line(std::string& out, const std::string& name, std::uint64_t value) {
    out += name;
    out += ": ";
    out += std::to_string(value);
    out += '\n';
}

inline std::uint64_t spread(std::uint64_t low, std::uint64_t high) noexcept {
    return high >= low ? high - low : 0;
}

}  // namespace detail

// What the run found, as text. The same input always gives the same text, whatever the chunking.
inline std::string summary(const Census& c, const itch::Counters& counters) {
    using detail::line;
    std::string out;

    line(out, "messages", c.messages);
    line(out, "first_timestamp", c.first_timestamp);
    line(out, "last_timestamp", c.last_timestamp);

    out += "\nmessages per type\n";
    for (std::size_t type = 0; type < c.by_type.size(); ++type) {
        if (itch::message_lengths[type] == 0) continue;
        line(out, std::string(1, static_cast<char>(type)), c.by_type[type]);
    }

    out += "\ndecoder counters\n";
    line(out, "unknown_type", counters.unknown_type);
    line(out, "wrong_length", counters.wrong_length);
    line(out, "price_above_max", counters.price_above_max);
    line(out, "unknown_event_code", counters.unknown_event_code);
    line(out, "msg_after_end_of_messages", counters.msg_after_end_of_messages);
    line(out, "truncated_frames", counters.truncated_frames);

    out += "\nanomalies\n";
    c.anomalies.visit([&](const char* name, std::uint64_t value) { line(out, name, value); });

    out += "\norders and references\n";
    line(out, "peak_live_orders", c.peak_live);
    line(out, "distinct_references", c.distinct_references());
    if (c.distinct_references() != 0) {
        line(out, "min_reference", c.min_reference);
        line(out, "max_reference", c.max_reference);
        line(out, "reference_spread", detail::spread(c.min_reference, c.max_reference));
    }

    std::uint64_t seen = 0;
    std::uint64_t with_directory = 0;
    std::uint64_t seen_without_directory = 0;
    // symbols by peak levels, both sides together: 0, 1, 2 to 3, 4 to 7 and so on
    std::array<std::uint64_t, 33> by_levels{};
    for (const Locate& l : c.locates) {
        if (l.seen) {
            ++seen;
            if (l.has_directory) {
                ++with_directory;
            } else {
                ++seen_without_directory;
            }
        }
        if (l.book_messages == 0) continue;
        std::size_t bucket = 0;
        for (std::uint32_t v = l.peak_total_levels; v != 0; v >>= 1) ++bucket;
        ++by_levels[bucket];
    }
    out += "\nlocates\n";
    line(out, "locates_seen", seen);
    line(out, "locates_with_directory", with_directory);
    line(out, "locates_seen_without_directory", seen_without_directory);

    out += "\nsymbols by peak live price levels (bids and asks together)\n";
    for (std::size_t bucket = 0; bucket < by_levels.size(); ++bucket) {
        if (by_levels[bucket] == 0) continue;
        const std::uint64_t low = bucket == 0 ? 0 : std::uint64_t{1} << (bucket - 1);
        const std::uint64_t high = bucket == 0 ? 0 : (std::uint64_t{1} << bucket) - 1;
        line(out, std::to_string(low) + (high == low ? "" : " to " + std::to_string(high)),
             by_levels[bucket]);
    }

    // the ten symbols with the most live orders at once, ties by locate
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < c.locates.size(); ++i) {
        if (c.locates[i].peak_live != 0) order.push_back(i);
    }
    const std::size_t top = std::min<std::size_t>(10, order.size());
    std::partial_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(top), order.end(),
                      [&](std::size_t a, std::size_t b) {
                          return c.locates[a].peak_live != c.locates[b].peak_live
                                     ? c.locates[a].peak_live > c.locates[b].peak_live
                                     : a < b;
                      });
    out += "\nmost live orders at once, by locate\n";
    for (std::size_t i = 0; i < top; ++i) {
        line(out, std::to_string(order[i]), c.locates[order[i]].peak_live);
    }
    return out;
}

// One row per locate that appeared. Price columns are empty for a locate with no orders.
inline std::string csv(const Census& c) {
    std::string out =
        "locate,has_directory,book_messages,peak_live_orders,peak_levels_bid,peak_levels_ask,"
        "peak_levels_total,price_min,price_max,price_spread\n";
    for (std::size_t i = 0; i < c.locates.size(); ++i) {
        const Locate& l = c.locates[i];
        if (!l.seen && l.book_messages == 0) continue;
        out += std::to_string(i) + ',' + (l.has_directory ? '1' : '0') + ',' +
               std::to_string(l.book_messages) + ',' + std::to_string(l.peak_live) + ',' +
               std::to_string(l.peak_levels[0]) + ',' + std::to_string(l.peak_levels[1]) + ',' +
               std::to_string(l.peak_total_levels) + ',';
        if (l.price_min <= l.price_max) {
            out += std::to_string(l.price_min) + ',' + std::to_string(l.price_max) + ',' +
                   std::to_string(l.price_max - l.price_min);
        } else {
            out += ",,";
        }
        out += '\n';
    }
    return out;
}

}  // namespace census
