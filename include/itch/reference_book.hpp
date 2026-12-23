#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "itch/messages.hpp"
#include "itch/view.hpp"
#include "itch/volume.hpp"

// The plain book. It only has to be obviously right, so the fast one has something to be held
// against. Standard containers, no care for speed.

namespace itch {

// OnChange is called with the locate and its new Bbo, at most once per message.
template <class OnChange = IgnoreChanges>
class ReferenceBook {
public:
    // touched() after a message that changed no order
    static constexpr std::uint32_t nothing = 0x10000;

    explicit ReferenceBook(OnChange on_change = {}) : on_change_(std::move(on_change)) {}

    void on(const AddOrder& m) { add(m); }
    void on(const AddOrderMpid& m) { add(m.order); }

    void on(const OrderExecuted& m) {
        const Ref it = book_message(m.header, m.reference);
        std::uint32_t price = 0;
        if (it != orders_.end()) {
            const Where& w = it->second;
            price = w.price;
            if (level_of(w).orders.begin() == w.order) {
                volume_.head_of_queue(w.locate);
            } else {
                ++anomalies_.head_of_queue_miss;
            }
        }
        volume_.executed(m.header.stock_locate, m.match_number, m.shares, price, Execution::order);
        if (it != orders_.end()) reduce(it, m.shares);
    }

    // The shares leave the order's own level. The price in the message is only what was printed.
    void on(const OrderExecutedWithPrice& m) {
        const Ref it = book_message(m.header, m.reference);
        if (m.printable != 'Y' && m.printable != 'N') ++anomalies_.bad_printable;
        volume_.executed(m.header.stock_locate, m.match_number, m.shares, m.price,
                         m.printable == 'Y' ? Execution::printable_with_price
                                            : Execution::non_printable_with_price);
        if (it != orders_.end()) reduce(it, m.shares);
    }

    void on(const OrderCancel& m) {
        const Ref it = book_message(m.header, m.reference);
        if (it != orders_.end()) reduce(it, m.shares);
    }

    void on(const OrderDelete& m) {
        const Ref it = book_message(m.header, m.reference);
        if (it == orders_.end()) return;
        const std::uint16_t locate = it->second.locate;
        change(locate, [&] { remove(it); });
    }

    // Everything is checked before anything moves, and the callback sees only the end result.
    void on(const OrderReplace& m) {
        count_book_message(m.header);
        if (m.new_reference == m.original_reference) {
            ++anomalies_.replace_same_ref;
            return;
        }
        if (m.shares == 0) {
            ++anomalies_.replace_zero_shares;
            return;
        }
        const Ref it = find(m.header, m.original_reference);
        if (it == orders_.end()) return;
        if (m.new_reference == 0) {
            ++anomalies_.zero_reference;
            return;
        }
        if (orders_.contains(m.new_reference)) {
            ++anomalies_.duplicate_live_reference;
            return;
        }
        const std::uint16_t locate = it->second.locate;
        const Side side = it->second.side;
        change(locate, [&] {
            remove(it);
            insert(locate, side, m.new_reference, m.shares, m.price);
        });
    }

    void on(const Trade& m) {
        touched_ = nothing;
        volume_.executed(m.header.stock_locate, m.match_number, m.shares, m.price,
                         Execution::trade);
    }

    void on(const CrossTrade& m) {
        touched_ = nothing;
        volume_.executed(m.header.stock_locate, m.match_number, m.shares,
                         m.shares == 0 ? 0 : m.price, Execution::cross);
    }

    void on(const BrokenTrade& m) {
        touched_ = nothing;
        volume_.broken(m.match_number);
    }

    void on(const StockDirectory& m) {
        touched_ = nothing;
        Symbol& s = symbol(m.header.stock_locate);
        if (s.book_messages) ++anomalies_.r_after_book_msg;
        s.has_directory = true;
        s.stock = m.stock;
    }

    void on(const TradingAction& m) {
        touched_ = nothing;
        symbol(m.header.stock_locate).trading = m.trading_state == 'T';
    }

    void on(const SystemEvent& m) {
        touched_ = nothing;
        if (m.event_code == 'Q') market_hours_ = true;
        if (m.event_code == 'M') market_hours_ = false;
    }

    template <class Other>
    void on(const Other&) noexcept {
        touched_ = nothing;
    }

    Bbo bbo(std::uint16_t locate) const {
        Bbo out;
        const Symbol* s = find_symbol(locate);
        if (s == nullptr) return out;
        const Levels& bids = s->sides[index(Side::bid)];
        const Levels& asks = s->sides[index(Side::ask)];
        if (!bids.empty()) {
            out.bid_price = bids.rbegin()->first;
            out.bid_quantity = bids.rbegin()->second.shares;
        }
        if (!asks.empty()) {
            out.ask_price = asks.begin()->first;
            out.ask_quantity = asks.begin()->second.shares;
        }
        return out;
    }

    // false for a reference that isn't live
    bool first_in_line(std::uint64_t reference) const {
        const auto it = orders_.find(reference);
        if (it == orders_.end()) return false;
        const Where& w = it->second;
        const Level& level = find_symbol(w.locate)->sides[index(w.side)].find(w.price)->second;
        return level.orders.begin() == w.order;
    }

    // Best level first: f(price, shares, orders) for at most `depth` levels.
    template <class Visitor>
    void levels(std::uint16_t locate, Side side, std::size_t depth, Visitor&& f) const {
        walk(locate, side, [&](std::uint32_t price, const Level& level) {
            if (depth == 0) return false;
            --depth;
            f(price, level.shares, static_cast<std::uint64_t>(level.orders.size()));
            return true;
        });
    }

    // Every order of a side in priority order: f(price, reference, shares).
    template <class Visitor>
    void for_each_order(std::uint16_t locate, Side side, Visitor&& f) const {
        walk(locate, side, [&](std::uint32_t price, const Level& level) {
            for (const Order& o : level.orders) f(price, o.reference, o.shares);
            return true;
        });
    }

    std::uint64_t order_count(std::uint16_t locate) const noexcept {
        const Symbol* s = find_symbol(locate);
        return s == nullptr ? 0 : s->orders;
    }

    std::uint64_t total_shares(std::uint16_t locate) const noexcept {
        const Symbol* s = find_symbol(locate);
        return s == nullptr ? 0 : s->shares;
    }

    std::size_t live_orders() const noexcept { return orders_.size(); }

    struct Resting {
        std::uint16_t locate;
        Side side;
        std::uint32_t price;
    };

    std::optional<Resting> resting(std::uint64_t reference) const {
        const auto it = orders_.find(reference);
        if (it == orders_.end()) return std::nullopt;
        return Resting{it->second.locate, it->second.side, it->second.price};
    }

    // the locate whose orders the last message changed, or `nothing`
    std::uint32_t touched() const noexcept { return touched_; }

    const SymbolStats& stats(std::uint16_t locate) const noexcept { return volume_.stats(locate); }
    const BookAnomalies& anomalies() const noexcept { return anomalies_; }
    const VolumeAnomalies& volume_anomalies() const noexcept { return volume_.anomalies(); }

private:
    struct Order {
        std::uint64_t reference;
        std::uint32_t shares;
    };
    struct Level {
        std::list<Order> orders;  // by reference number, lowest first (ADR-017)
        std::uint64_t shares = 0;
    };
    using Levels = std::map<std::uint32_t, Level>;  // by price, so the best bid is at the back

    struct Symbol {
        Levels sides[2];
        std::uint64_t orders = 0;
        std::uint64_t shares = 0;
        std::array<char, 8> stock{};
        bool has_directory = false;
        bool book_messages = false;
        bool trading = false;
    };

    struct Where {
        std::uint16_t locate;
        Side side;
        std::uint32_t price;
        std::list<Order>::iterator order;
    };
    using Orders = std::unordered_map<std::uint64_t, Where>;
    using Ref = typename Orders::iterator;

    static constexpr std::uint32_t no_symbol = 0xFFFFFFFF;

    static std::size_t index(Side side) noexcept { return static_cast<std::size_t>(side); }

    Symbol& symbol(std::uint16_t locate) {
        std::uint32_t& slot = slots_[locate];
        if (slot == no_symbol) {
            slot = static_cast<std::uint32_t>(symbols_.size());
            symbols_.emplace_back();
        }
        return symbols_[slot];
    }

    const Symbol* find_symbol(std::uint16_t locate) const noexcept {
        return slots_[locate] == no_symbol ? nullptr : &symbols_[slots_[locate]];
    }

    Level& level_of(const Where& w) {
        return symbol(w.locate).sides[index(w.side)].find(w.price)->second;
    }

    template <class Visitor>
    void walk(std::uint16_t locate, Side side, Visitor&& f) const {
        const Symbol* s = find_symbol(locate);
        if (s == nullptr) return;
        const Levels& levels = s->sides[index(side)];
        if (side == Side::bid) {
            for (auto it = levels.rbegin(); it != levels.rend(); ++it) {
                if (!f(it->first, it->second)) return;
            }
        } else {
            for (auto it = levels.begin(); it != levels.end(); ++it) {
                if (!f(it->first, it->second)) return;
            }
        }
    }

    void count_book_message(const Header& h) {
        touched_ = nothing;
        symbol(h.stock_locate).book_messages = true;
        if (h.stock_locate == 0) {
            ++anomalies_.locate_zero_book_msg;
        } else if (!symbol(h.stock_locate).has_directory) {
            ++anomalies_.book_msg_unknown_locate;
        }
    }

    // A locate that disagrees is counted and the order's own locate is used.
    Ref find(const Header& h, std::uint64_t reference) {
        const Ref it = orders_.find(reference);
        if (it == orders_.end()) {
            ++anomalies_.unknown_reference;
        } else if (it->second.locate != h.stock_locate) {
            ++anomalies_.locate_mismatch;
        }
        return it;
    }

    Ref book_message(const Header& h, std::uint64_t reference) {
        count_book_message(h);
        return find(h, reference);
    }

    template <class Mutation>
    void change(std::uint16_t locate, Mutation&& mutate) {
        const Bbo before = bbo(locate);
        mutate();
        touched_ = locate;
        const Bbo after = bbo(locate);
        if (market_hours_ && symbol(locate).trading && after.bid_quantity != 0 &&
            after.ask_quantity != 0 && after.bid_price >= after.ask_price) {
            ++anomalies_.crossed_in_market_hours;
        }
        if (after != before) on_change_(locate, after);
    }

    void add(const AddOrder& m) {
        count_book_message(m.header);
        if (m.reference == 0) {
            ++anomalies_.zero_reference;
        } else if (m.side != 'B' && m.side != 'S') {
            ++anomalies_.bad_side;
        } else if (m.shares == 0) {
            ++anomalies_.add_zero_shares;
        } else if (orders_.contains(m.reference)) {
            ++anomalies_.duplicate_live_reference;  // the first one stays
        } else {
            const Side side = m.side == 'B' ? Side::bid : Side::ask;
            change(m.header.stock_locate, [&] {
                insert(m.header.stock_locate, side, m.reference, m.shares, m.price);
            });
        }
    }

    void insert(std::uint16_t locate, Side side, std::uint64_t reference, std::uint32_t shares,
                std::uint32_t price) {
        Symbol& s = symbol(locate);
        Level& level = s.sides[index(side)][price];
        // from the back, because a new order nearly always belongs there
        auto behind = level.orders.end();
        while (behind != level.orders.begin() && std::prev(behind)->reference > reference) --behind;
        const auto order = level.orders.insert(behind, {reference, shares});
        level.shares += shares;
        ++s.orders;
        s.shares += shares;
        orders_.emplace(reference, Where{locate, side, price, order});
    }

    // E, C and X. More than is left removes the order and counts the underflow.
    void reduce(Ref it, std::uint32_t shares) {
        const std::uint16_t locate = it->second.locate;
        change(locate, [&] {
            const Where& w = it->second;
            if (shares >= w.order->shares) {
                if (shares > w.order->shares) ++anomalies_.share_underflow;
                remove(it);
                return;
            }
            w.order->shares -= shares;
            level_of(w).shares -= shares;
            symbol(locate).shares -= shares;
        });
    }

    void remove(Ref it) {
        const Where w = it->second;
        Symbol& s = symbol(w.locate);
        Levels& side = s.sides[index(w.side)];
        const auto level = side.find(w.price);
        level->second.shares -= w.order->shares;
        s.shares -= w.order->shares;
        --s.orders;
        level->second.orders.erase(w.order);
        if (level->second.orders.empty()) side.erase(level);
        orders_.erase(it);
    }

    std::vector<std::uint32_t> slots_ = std::vector<std::uint32_t>(65536, no_symbol);
    std::deque<Symbol> symbols_;  // a reference to one stays good while others are added
    Orders orders_;
    Volume volume_;
    BookAnomalies anomalies_;
    std::uint32_t touched_ = nothing;
    bool market_hours_ = false;
    OnChange on_change_;
};

}  // namespace itch
