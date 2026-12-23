#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "itch/counters.hpp"
#include "itch/messages.hpp"
#include "itch/reference_book.hpp"

// The reference book over a day, with the checks that need a book: where executions land, one
// example of every anomaly, and the top ten levels of chosen symbols at fixed times.
namespace validate {

constexpr std::uint64_t ns_per_second = 1'000'000'000;
constexpr std::uint64_t ns_per_minute = 60 * ns_per_second;
constexpr std::uint64_t ns_per_hour = 60 * ns_per_minute;
constexpr std::size_t depth = 10;
constexpr std::size_t sample_limit = 20;

struct Options {
    std::vector<std::string> symbols;  // tickers to snapshot, none by default
    std::uint64_t first = 9 * ns_per_hour + 30 * ns_per_minute;
    std::uint64_t last = 16 * ns_per_hour;
    std::uint64_t step = ns_per_minute;
};

// of the E or C messages for a live order, how many found it at the best price of its side
struct Touch {
    std::uint64_t at_best = 0;
    std::uint64_t behind = 0;
};

class Validator {
public:
    explicit Validator(Options options = {}) : options_(std::move(options)) {
        next_snapshot_ = options_.first;
        found_.assign(options_.symbols.size(), 0);
    }

    template <class Message>
    void on(const Message& m) {
        const itch::Header& h = header(m);
        ++messages_;
        // a snapshot at t is the book after every message stamped t or earlier
        while (next_snapshot_ <= options_.last && h.timestamp > next_snapshot_) snapshot();
        if (h.timestamp < last_timestamp_) ++non_monotonic_;
        last_timestamp_ = h.timestamp;

        if constexpr (requires { m.printable; }) {
            check_touch(m, 'C');
        } else if constexpr (requires { m.match_number; m.reference; m.shares; }) {
            if constexpr (Message::type == 'E') check_touch(m, 'E');
        }

        const itch::BookAnomalies book_before = book_.anomalies();
        const itch::VolumeAnomalies volume_before = book_.volume_anomalies();
        // read now, because an E that fills the order takes it off the book
        std::string head_context;
        if constexpr (Message::type == 'E') {
            // context() walks the whole side, so only for an order that is going to be a sample
            if (head_samples_.size() < sample_limit && !book_.first_in_line(m.reference)) {
                head_context = context(m.reference);
            }
        }

        book_.on(m);

        if (book_.anomalies().head_of_queue_miss != book_before.head_of_queue_miss &&
            head_samples_.size() < sample_limit) {
            head_samples_.push_back(describe(m) + head_context);
        }
        if (book_.anomalies() != book_before) first_examples(book_before, book_.anomalies(), m);
        if (book_.volume_anomalies() != volume_before) {
            first_examples(volume_before, book_.volume_anomalies(), m);
        }
        if constexpr (requires { m.stock; m.market_category; }) learn(m);
    }

    // Call once after the last message. Takes the snapshots the day got past.
    void finish() {
        while (next_snapshot_ <= options_.last && last_timestamp_ >= next_snapshot_) snapshot();
    }

    // symbols asked for that had no R message
    std::vector<std::string> missing() const {
        std::vector<std::string> out;
        for (std::size_t i = 0; i < found_.size(); ++i) {
            if (found_[i] == 0) out.push_back(options_.symbols[i]);
        }
        return out;
    }

    const Touch& touch_e() const noexcept { return touch_e_; }
    const Touch& touch_c() const noexcept { return touch_c_; }
    const itch::ReferenceBook<>& book() const noexcept { return book_; }
    const std::string& snapshots() const noexcept { return snapshots_; }

    // Totals only, nothing about any one symbol.
    std::string summary(const itch::Counters& counters) const {
        std::string out;
        const auto line = [&out](std::string_view name, std::uint64_t value) {
            out += name;
            out += ": " + std::to_string(value) + '\n';
        };
        line("messages", messages_);
        out += "\ndecoder counters\n";
        line("unknown_type", counters.unknown_type);
        line("wrong_length", counters.wrong_length);
        line("price_above_max", counters.price_above_max);
        line("unknown_event_code", counters.unknown_event_code);
        line("msg_after_end_of_messages", counters.msg_after_end_of_messages);
        line("truncated_frames", counters.truncated_frames);
        out += "\nanomalies\n";
        book_.anomalies().visit(line);
        book_.volume_anomalies().visit(line);
        line("non_monotonic_timestamp", non_monotonic_);
        line("live_orders_at_end", book_.live_orders());

        std::uint64_t head_hits = 0;
        std::uint64_t shares = 0;
        for (std::uint32_t locate = 0; locate <= 0xFFFF; ++locate) {
            const itch::SymbolStats& s = book_.stats(static_cast<std::uint16_t>(locate));
            head_hits += s.head_of_queue_hits;
            shares += s.shares;
        }
        out += "\nexecutions\n";
        line("e_at_best_price", touch_e_.at_best);
        line("e_behind_best_price", touch_e_.behind);
        line("c_at_best_price", touch_c_.at_best);
        line("c_behind_best_price", touch_c_.behind);
        line("e_at_head_of_queue", head_hits);
        line("e_behind_head_of_queue", book_.anomalies().head_of_queue_miss);
        line("executed_shares", shares);
        return out;
    }

    // Single messages from the feed. These stay out of the repository.
    std::string samples() const {
        std::string out = "first example of each anomaly\n";
        for (const auto& [name, text] : examples_) out += name + ": " + text + '\n';
        const auto list = [&out](std::string_view title, const std::vector<std::string>& lines) {
            out += '\n';
            out += title;
            out += '\n';
            for (const std::string& l : lines) out += l + '\n';
        };
        list("E behind the best price", e_samples_);
        list("C behind the best price", c_samples_);
        list("E behind the head of its queue", head_samples_);
        return out;
    }

private:
    template <class Message>
    static const itch::Header& header(const Message& m) noexcept {
        if constexpr (requires { m.order; }) {
            return m.order.header;
        } else {
            return m.header;
        }
    }

    template <class Message>
    std::string describe(const Message& m) const {
        const itch::Header& h = header(m);
        std::string out = "message " + std::to_string(messages_) + " type " + Message::type +
                          " time " + std::to_string(h.timestamp) + " locate " +
                          std::to_string(h.stock_locate);
        if constexpr (requires { m.order.reference; }) {
            out += " reference " + std::to_string(m.order.reference);
        } else if constexpr (requires { m.original_reference; }) {
            out += " reference " + std::to_string(m.original_reference) + " to " +
                   std::to_string(m.new_reference);
        } else if constexpr (requires { m.reference; }) {
            out += " reference " + std::to_string(m.reference);
        }
        if constexpr (requires { m.match_number; }) {
            out += " match " + std::to_string(m.match_number);
        }
        return out;
    }

    // where the order stands before the message applies
    std::string context(std::uint64_t reference) const {
        const auto order = book_.resting(reference);
        if (!order) return {};
        const itch::Bbo best = book_.bbo(order->locate);
        const bool bid = order->side == itch::Side::bid;
        std::uint64_t ahead = 0;
        bool reached = false;
        book_.for_each_order(order->locate, order->side,
                             [&](std::uint32_t price, std::uint64_t other, std::uint32_t) {
                                 if (price != order->price) return;
                                 if (other == reference) reached = true;
                                 if (!reached) ++ahead;
                             });
        return std::string(bid ? " bid" : " ask") + " price " + std::to_string(order->price) +
               " best " + std::to_string(bid ? best.bid_price : best.ask_price) + " ahead " +
               std::to_string(ahead);
    }

    template <class Message>
    void check_touch(const Message& m, char type) {
        const auto order = book_.resting(m.reference);
        if (!order) return;
        const itch::Bbo best = book_.bbo(order->locate);
        const std::uint32_t price =
            order->side == itch::Side::bid ? best.bid_price : best.ask_price;
        Touch& touch = type == 'E' ? touch_e_ : touch_c_;
        if (order->price == price) {
            ++touch.at_best;
            return;
        }
        ++touch.behind;
        std::vector<std::string>& samples = type == 'E' ? e_samples_ : c_samples_;
        if (samples.size() < sample_limit) samples.push_back(describe(m) + context(m.reference));
    }

    template <class Anomalies, class Message>
    void first_examples(const Anomalies& before, const Anomalies& after, const Message& m) {
        std::array<std::uint64_t, 32> old{};
        std::size_t i = 0;
        before.visit([&](const char*, std::uint64_t value) { old[i++] = value; });
        i = 0;
        after.visit([&](const char* name, std::uint64_t value) {
            if (old[i++] == 0 && value != 0) examples_.emplace_back(name, describe(m));
        });
    }

    void learn(const itch::StockDirectory& m) {
        std::string_view name(m.stock.data(), m.stock.size());
        name = name.substr(0, name.find_last_not_of(' ') + 1);
        for (std::size_t i = 0; i < options_.symbols.size(); ++i) {
            if (options_.symbols[i] == name) found_[i] = m.header.stock_locate;
        }
    }

    // one row per level of each chosen symbol; a side with fewer levels leaves zeros
    void snapshot() {
        for (std::size_t i = 0; i < found_.size(); ++i) {
            const std::uint16_t locate = found_[i];
            if (locate == 0) continue;
            struct Row {
                std::uint32_t price = 0;
                std::uint64_t shares = 0;
            };
            std::array<std::array<Row, depth>, 2> sides{};
            for (const itch::Side side : {itch::Side::bid, itch::Side::ask}) {
                std::size_t level = 0;
                book_.levels(locate, side, depth,
                             [&](std::uint32_t price, std::uint64_t shares, std::uint64_t) {
                                 sides[static_cast<std::size_t>(side)][level++] = {price, shares};
                             });
            }
            for (std::size_t level = 0; level < depth; ++level) {
                snapshots_ += std::to_string(next_snapshot_) + ',' + options_.symbols[i] + ',' +
                              std::to_string(level + 1) + ',' +
                              std::to_string(sides[0][level].price) + ',' +
                              std::to_string(sides[0][level].shares) + ',' +
                              std::to_string(sides[1][level].price) + ',' +
                              std::to_string(sides[1][level].shares) + '\n';
            }
        }
        next_snapshot_ += options_.step;
    }

    Options options_;
    itch::ReferenceBook<> book_;
    std::vector<std::uint16_t> found_;  // locate of each chosen symbol, 0 until its R
    std::uint64_t next_snapshot_ = 0;
    std::uint64_t last_timestamp_ = 0;
    std::uint64_t messages_ = 0;
    std::uint64_t non_monotonic_ = 0;
    Touch touch_e_;
    Touch touch_c_;
    std::vector<std::pair<std::string, std::string>> examples_;
    std::vector<std::string> e_samples_;
    std::vector<std::string> c_samples_;
    std::vector<std::string> head_samples_;
    std::string snapshots_ = "time_ns,symbol,level,bid_price,bid_shares,ask_price,ask_shares\n";
};

}  // namespace validate
