#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "itch/messages.hpp"
#include "itch/view.hpp"

// Two books fed the same messages and compared as they go. Used as the handler of dispatch().
namespace differential {

struct Change {
    std::uint32_t count = 0;  // callbacks for the current message
    std::uint16_t locate = 0;
    itch::Bbo bbo;

    bool operator==(const Change&) const = default;
};

struct Record {
    Change* out;

    void operator()(std::uint16_t locate, const itch::Bbo& bbo) const noexcept {
        ++out->count;
        out->locate = locate;
        out->bbo = bbo;
    }
};

// Every order of every level, so two books with the same totals and a different queue differ.
template <class Book>
std::uint64_t state_hash(const Book& book) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    const auto mix = [&h](std::uint64_t value) { h = (h ^ value) * 0x100000001B3ull; };
    for (std::uint32_t l = 0; l <= 0xFFFF; ++l) {
        const auto locate = static_cast<std::uint16_t>(l);
        if (book.order_count(locate) == 0) continue;
        mix(locate);
        for (const itch::Side side : {itch::Side::bid, itch::Side::ask}) {
            mix(static_cast<std::uint64_t>(side));
            book.for_each_order(locate, side, [&](std::uint32_t price, std::uint64_t reference,
                                                  std::uint32_t shares) {
                mix(price);
                mix(reference);
                mix(shares);
            });
        }
    }
    return h;
}

// Stops at the first difference and keeps a description of it.
template <template <class> class First, template <class> class Second>
class Harness {
public:
    explicit Harness(std::uint64_t hash_every = 1'000'000) noexcept : hash_every_(hash_every) {}

    // the books hold pointers into this object
    Harness(const Harness&) = delete;
    Harness& operator=(const Harness&) = delete;

    template <class Message>
    void on(const Message& m) {
        if (!failure_.empty()) return;
        remember(m);
        first_change_ = {};
        second_change_ = {};
        first_.on(m);
        second_.on(m);
        ++messages_;

        if (first_change_ != second_change_) return fail("change callbacks differ");
        if (first_.touched() != second_.touched()) return fail("touched symbols differ");
        if (first_.touched() != First<Record>::nothing) {
            const auto locate = static_cast<std::uint16_t>(first_.touched());
            if (first_.bbo(locate) != second_.bbo(locate)) return fail("best bid or ask differs");
            if (first_.order_count(locate) != second_.order_count(locate)) {
                return fail("order counts differ");
            }
            if (first_.total_shares(locate) != second_.total_shares(locate)) {
                return fail("total shares differ");
            }
        }
        if (messages_ % hash_every_ == 0) compare_state();
    }

    // Call once after the last message.
    void finish() {
        if (failure_.empty()) compare_state();
        if (!failure_.empty()) return;
        if (first_.anomalies() != second_.anomalies() ||
            first_.volume_anomalies() != second_.volume_anomalies()) {
            fail("anomaly counters differ");
        }
    }

    bool agreed() const noexcept { return failure_.empty(); }
    const std::string& failure() const noexcept { return failure_; }
    std::uint64_t messages() const noexcept { return messages_; }
    const First<Record>& first() const noexcept { return first_; }
    const Second<Record>& second() const noexcept { return second_; }

private:
    struct Seen {
        char type = 0;
        std::uint16_t locate = 0;
        std::uint64_t reference = 0;  // 0 for a message without one
    };

    template <class Message>
    void remember(const Message& m) {
        Seen& seen = recent_[messages_ % recent_.size()];
        if constexpr (requires { m.order; }) {
            seen = {Message::type, m.order.header.stock_locate, m.order.reference};
        } else if constexpr (requires { m.original_reference; }) {
            seen = {Message::type, m.header.stock_locate, m.original_reference};
        } else if constexpr (requires { m.reference; }) {
            seen = {Message::type, m.header.stock_locate, m.reference};
        } else {
            seen = {Message::type, m.header.stock_locate, 0};
        }
    }

    void compare_state() {
        if (state_hash(first_) != state_hash(second_)) fail("full book state differs");
    }

    // messages are numbered from 1
    void fail(const char* what) {
        failure_ = std::string(what) + " after message " + std::to_string(messages_) +
                   "\nlast messages: number type locate reference\n";
        const std::uint64_t shown = messages_ < recent_.size() ? messages_ : recent_.size();
        for (std::uint64_t i = messages_ - shown; i < messages_; ++i) {
            const Seen& seen = recent_[i % recent_.size()];
            failure_ += std::to_string(i + 1) + ' ' + seen.type + ' ' +
                        std::to_string(seen.locate) + ' ' + std::to_string(seen.reference) + '\n';
        }
    }

    std::uint64_t hash_every_;
    std::uint64_t messages_ = 0;
    Change first_change_;
    Change second_change_;
    First<Record> first_{Record{&first_change_}};
    Second<Record> second_{Record{&second_change_}};
    std::array<Seen, 20> recent_{};
    std::string failure_;
};

}  // namespace differential
