#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "itch/counters.hpp"
#include "itch/decode.hpp"
#include "itch/encode.hpp"
#include "itch/framing.hpp"

// A seeded day of book churn: S, R, A, F, E, C, X, D, U and nothing else. P, Q, B and H never
// touch a book, and a coherent set of them would repeat the volume logic they are there to test.
namespace synthetic {

// SplitMix64. Not <random>: its distributions aren't specified, so another standard library could
// give other bytes for the same seed and the golden hash would stop meaning anything.
class Rng {
public:
    explicit Rng(std::uint64_t seed) noexcept : state_(seed) {}

    std::uint64_t next() noexcept {
        state_ += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // 0 to n - 1, for n from 1 to 2^32 - 1. The bias is far below anything that matters here.
    std::uint32_t below(std::uint32_t n) noexcept {
        return static_cast<std::uint32_t>(((next() >> 32) * n) >> 32);
    }

private:
    std::uint64_t state_;
};

struct Order {
    std::uint64_t reference;
    std::uint32_t shares;
    std::uint32_t price;
    std::uint16_t locate;
    char side;
};

// What the stream builder counted while it built. An independent count to hold the census against.
struct Facts {
    std::uint64_t peak_live = 0;
    std::uint64_t final_live = 0;
    std::vector<std::uint32_t> peak_live_by_locate;  // index is the locate
    std::vector<Order> open_orders;                  // still live at the end, in no useful order
};

struct Options {
    std::uint64_t seed = 1;
    std::uint64_t churn = 1'000'000;  // book messages between the open and the close
    std::uint16_t symbols = 64;       // at least 1
};

inline std::uint64_t fnv1a(std::span<const std::byte> bytes) noexcept {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (const std::byte b : bytes) {
        h ^= std::to_integer<std::uint64_t>(b);
        h *= 0x100000001B3ull;
    }
    return h;
}

namespace detail {

constexpr std::uint64_t ns_per_hour = 3'600'000'000'000ull;
constexpr std::uint64_t market_open = 9 * ns_per_hour + ns_per_hour / 2;
constexpr std::uint32_t tick = 100;  // 0.01 in Price(4)
constexpr std::size_t live_cap = 4096;
constexpr std::size_t live_floor = 50;

inline std::array<char, 8> stock_name(std::uint16_t locate) {
    std::array<char, 8> name;
    name.fill(' ');
    unsigned n = locate;
    for (std::size_t i = 4; i-- > 0;) {
        name[i] = static_cast<char>('A' + n % 26);
        n /= 26;
    }
    return name;
}

class Day {
public:
    explicit Day(const Options& options)
        : options_(options),
          rng_(options.seed),
          base_price_(options.symbols + 1u),
          live_by_locate_(options.symbols + 1u),
          peak_by_locate_(options.symbols + 1u) {}

    Facts facts() const {
        return {peak_live_, live_.size(), peak_by_locate_, live_};
    }

    std::vector<std::byte> build() {
        out_.reserve(static_cast<std::size_t>(options_.churn) * 36 + 4096);

        event('O', 4 * ns_per_hour);
        for (std::uint16_t locate = 1; locate <= options_.symbols; ++locate) directory(locate);
        event('S', 4 * ns_per_hour);
        event('Q', market_open);
        for (std::uint64_t i = 0; i < options_.churn; ++i) churn();
        event('M', 16 * ns_per_hour);
        event('E', 20 * ns_per_hour);
        event('C', 0);

        out_.push_back(std::byte{0});  // length 0 ends the session
        out_.push_back(std::byte{0});
        return std::move(out_);
    }

private:
    template <class Message>
    void put(const Message& m) {
        const auto wire = itch::encode(m);
        const std::size_t before = out_.size();
        out_.resize(before + 2);
        itch::store_be16(out_.data() + before, static_cast<std::uint16_t>(wire.size()));
        out_.insert(out_.end(), wire.begin(), wire.end());
    }

    // time only moves forward; a floor of 0 means just a little later than the last message
    itch::Header header(std::uint16_t locate, std::uint64_t floor) {
        timestamp_ = std::max(timestamp_ + 1 + rng_.below(1000), floor);
        return {locate, 0, timestamp_};
    }

    void event(char code, std::uint64_t floor) {
        put(itch::SystemEvent{header(0, floor), code});
    }

    void directory(std::uint16_t locate) {
        base_price_[locate] = (1000 + rng_.below(90'000)) * tick;
        put(itch::StockDirectory{header(locate, 0), stock_name(locate), 'Q', 'N', 100, 'N', 'C',
                                 {'Z', ' '}, 'P', 'N', ' ', '1', 'N', 0, 'N'});
    }

    // buys sit below the base price and sells above it, so the book never crosses
    std::uint32_t price_for(std::uint16_t locate, char side) {
        const std::uint32_t away = (1 + rng_.below(20)) * tick;
        return side == 'B' ? base_price_[locate] - away : base_price_[locate] + away;
    }

    std::uint32_t new_shares() {
        return rng_.below(8) == 0 ? 1 + rng_.below(99) : 100 * (1 + rng_.below(20));
    }

    // 1 to remaining, and the whole order for a fraction of the calls
    std::uint32_t take(const Order& order, std::uint32_t whole_in) {
        if (order.shares == 1 || rng_.below(whole_in) == 0) return order.shares;
        return 1 + rng_.below(order.shares - 1);
    }

    void kill_if_empty(std::size_t index) {
        if (live_[index].shares == 0) {
            --live_by_locate_[live_[index].locate];
            live_[index] = live_.back();
            live_.pop_back();
        }
    }

    void add() {
        Order order{next_reference(),
                   new_shares(),
                   0,
                   static_cast<std::uint16_t>(1 + rng_.below(options_.symbols)),
                   rng_.below(2) == 0 ? 'B' : 'S'};
        order.price = price_for(order.locate, order.side);
        const itch::AddOrder a{header(order.locate, 0), order.reference, order.side, order.shares,
                               stock_name(order.locate), order.price};
        if (rng_.below(9) == 0) {
            std::array<char, 4> mpid;
            for (char& c : mpid) c = static_cast<char>('A' + rng_.below(26));
            put(itch::AddOrderMpid{a, mpid});
        } else {
            put(a);
        }
        live_.push_back(order);
        peak_live_ = std::max<std::uint64_t>(peak_live_, live_.size());
        std::uint32_t& here = live_by_locate_[order.locate];
        peak_by_locate_[order.locate] = std::max(peak_by_locate_[order.locate], ++here);
    }

    void execute(std::size_t index) {
        Order& order = live_[index];
        const std::uint32_t shares = take(order, 2);
        const itch::Header h = header(order.locate, 0);
        if (rng_.below(100) < 40) {
            const std::uint32_t price = order.price - 2 * tick + rng_.below(5) * tick;
            const char printable = rng_.below(5) == 0 ? 'N' : 'Y';
            put(itch::OrderExecutedWithPrice{h, order.reference, shares, ++match_, printable,
                                             price});
        } else {
            put(itch::OrderExecuted{h, order.reference, shares, ++match_});
        }
        order.shares -= shares;
        kill_if_empty(index);
    }

    void cancel(std::size_t index) {
        Order& order = live_[index];
        const std::uint32_t shares = take(order, 3);
        put(itch::OrderCancel{header(order.locate, 0), order.reference, shares});
        order.shares -= shares;
        kill_if_empty(index);
    }

    void erase(std::size_t index) {
        put(itch::OrderDelete{header(live_[index].locate, 0), live_[index].reference});
        live_[index].shares = 0;
        kill_if_empty(index);
    }

    void replace(std::size_t index) {
        Order& order = live_[index];
        const Order next{next_reference(), new_shares(), price_for(order.locate, order.side),
                        order.locate, order.side};
        put(itch::OrderReplace{header(order.locate, 0), order.reference, next.reference,
                               next.shares, next.price});
        order = next;
    }

    void churn() {
        if (live_.size() < live_floor) return add();
        const auto pick = static_cast<unsigned>(rng_.below(1000));
        const std::size_t index = rng_.below(static_cast<std::uint32_t>(live_.size()));
        // the weights alone grow the population slowly, so a full book turns an add into a delete
        if (live_.size() >= live_cap && pick < 340) return erase(index);
        if (pick < 340) return add();
        if (pick < 470) return execute(index);
        if (pick < 560) return cancel(index);
        if (pick < 800) return erase(index);
        return replace(index);
    }

    std::uint64_t next_reference() { return reference_ += 1 + rng_.below(3); }

    Options options_;
    Rng rng_;
    std::vector<std::uint32_t> base_price_;
    std::vector<Order> live_;
    std::vector<std::uint32_t> live_by_locate_;
    std::vector<std::uint32_t> peak_by_locate_;
    std::uint64_t peak_live_ = 0;
    std::vector<std::byte> out_;
    std::uint64_t timestamp_ = 0;
    std::uint64_t reference_ = 0;
    std::uint64_t match_ = 0;
};

}  // namespace detail

// The whole file in memory: BinaryFILE frames and the zero length marker at the end.
inline std::vector<std::byte> make_stream(const Options& options, Facts* facts = nullptr) {
    detail::Day day(options);
    std::vector<std::byte> stream = day.build();
    if (facts != nullptr) *facts = day.facts();
    return stream;
}

struct Violations {
    std::uint64_t framing = 0;
    std::uint64_t sequence = 0;
    std::uint64_t timestamp = 0;
    std::uint64_t unknown_locate = 0;
    std::uint64_t locate_mismatch = 0;
    std::uint64_t unknown_reference = 0;
    std::uint64_t reused_reference = 0;
    std::uint64_t bad_shares = 0;
    std::uint64_t bad_printable = 0;
    std::uint64_t reused_match = 0;
    std::uint64_t other_type = 0;

    std::uint64_t total() const noexcept {
        return framing + sequence + timestamp + unknown_locate + locate_mismatch +
               unknown_reference + reused_reference + bad_shares + bad_printable + reused_match +
               other_type;
    }
};

namespace detail {

// A plain replay of what the stream promises. It reads the bytes through the decoders, so it
// shares their misreadings and only checks that the stream is coherent.
class Replay {
public:
    Violations violations;
    bool ended = false;

    void on(const itch::SystemEvent& m) {
        stamp(m.header);
        constexpr std::string_view order = "OSQMEC";
        if (next_event_ >= order.size() || m.event_code != order[next_event_]) {
            ++violations.sequence;
            return;
        }
        phase_ = m.event_code;
        ++next_event_;
        ended = m.event_code == 'C';
    }

    void on(const itch::StockDirectory& m) {
        stamp(m.header);
        if (phase_ != 'O' || m.header.stock_locate == 0) ++violations.sequence;
        known_[m.header.stock_locate] = true;
    }

    void on(const itch::AddOrder& m) { add(m.header, m.reference, m.shares); }
    void on(const itch::AddOrderMpid& m) { add(m.order.header, m.order.reference, m.order.shares); }

    void on(const itch::OrderExecuted& m) {
        reduce(m.header, m.reference, m.shares);
        match(m.match_number);
    }

    void on(const itch::OrderExecutedWithPrice& m) {
        reduce(m.header, m.reference, m.shares);
        match(m.match_number);
        if (m.printable != 'Y' && m.printable != 'N') ++violations.bad_printable;
    }

    void on(const itch::OrderCancel& m) { reduce(m.header, m.reference, m.shares); }

    void on(const itch::OrderDelete& m) {
        const auto it = find(m.header, m.reference);
        if (it != live_.end()) live_.erase(it);
    }

    void on(const itch::OrderReplace& m) {
        const auto it = find(m.header, m.original_reference);
        if (it == live_.end()) return;
        const std::uint16_t locate = it->second.locate;
        live_.erase(it);
        add({locate, 0, m.header.timestamp}, m.new_reference, m.shares, false);
    }

    template <class Other>
    void on(const Other&) {
        ++violations.other_type;
    }

private:
    struct Order {
        std::uint32_t shares;
        std::uint16_t locate;
    };
    using Orders = std::unordered_map<std::uint64_t, Order>;

    void stamp(const itch::Header& h) {
        if (h.timestamp < last_timestamp_) ++violations.timestamp;
        last_timestamp_ = h.timestamp;
    }

    void book_message(const itch::Header& h) {
        if (phase_ != 'Q') ++violations.sequence;
        if (!known_[h.stock_locate]) ++violations.unknown_locate;
    }

    void add(const itch::Header& h, std::uint64_t reference, std::uint32_t shares,
             bool timestamped = true) {
        if (timestamped) stamp(h);
        book_message(h);
        if (shares == 0) ++violations.bad_shares;
        if (!seen_.insert(reference).second) ++violations.reused_reference;
        live_[reference] = {shares, h.stock_locate};
    }

    Orders::iterator find(const itch::Header& h, std::uint64_t reference) {
        stamp(h);
        book_message(h);
        const auto it = live_.find(reference);
        if (it == live_.end()) {
            ++violations.unknown_reference;
        } else if (it->second.locate != h.stock_locate) {
            ++violations.locate_mismatch;
        }
        return it;
    }

    void reduce(const itch::Header& h, std::uint64_t reference, std::uint32_t shares) {
        const auto it = find(h, reference);
        if (it == live_.end()) return;
        if (shares == 0 || shares > it->second.shares) {
            ++violations.bad_shares;
            return;
        }
        it->second.shares -= shares;
        if (it->second.shares == 0) live_.erase(it);
    }

    void match(std::uint64_t number) {
        if (!matches_.insert(number).second) ++violations.reused_match;
    }

    Orders live_;
    std::unordered_set<std::uint64_t> seen_;
    std::unordered_set<std::uint64_t> matches_;
    std::array<bool, 65536> known_{};
    std::uint64_t last_timestamp_ = 0;
    std::size_t next_event_ = 0;
    char phase_ = 0;
};

}  // namespace detail

inline Violations check(std::span<const std::byte> file) {
    itch::FrameReader reader(file);
    itch::Session session;
    itch::Counters counters;
    auto replay = std::make_unique<detail::Replay>();
    itch::FrameStatus last = itch::FrameStatus::message;

    for (;;) {
        const auto frame = reader.next();
        session.observe(frame, counters);
        last = frame.status;
        if (frame.status != itch::FrameStatus::message) break;
        itch::dispatch(frame.message, *replay, counters);
    }
    session.finish(counters);

    Violations v = replay->violations;
    v.framing += counters.wrong_length + counters.unknown_type + counters.truncated_frames +
                 counters.msg_after_end_of_messages + counters.price_above_max +
                 counters.unknown_event_code;
    if (last != itch::FrameStatus::end_marker || reader.consumed() != file.size()) ++v.framing;
    if (!replay->ended) ++v.sequence;
    return v;
}

}  // namespace synthetic
