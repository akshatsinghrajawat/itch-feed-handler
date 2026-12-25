#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <new>
#include <span>
#include <utility>
#include <vector>

#include "itch/bytes.hpp"
#include "itch/capacity.hpp"
#include "itch/levels.hpp"
#include "itch/messages.hpp"
#include "itch/order_table.hpp"
#include "itch/pool.hpp"
#include "itch/view.hpp"
#include "itch/volume.hpp"

// Same behaviour as the reference book with everything allocated up front (ADR-009). The rules
// are written out again on purpose: shared code would let one mistake pass the comparison.

namespace itch {

struct Capacities {
    std::size_t orders = std::size_t{1} << 22;  // twice the census peak, rounded up
    std::size_t symbols = std::size_t{1} << 14;
    std::size_t matches = std::size_t{1} << 24;  // executions with a match number, not measured
};

template <class OnChange, class LevelIndex>
class BasicFastBook {
public:
    static constexpr std::uint32_t nothing = 0x10000;

    explicit BasicFastBook(OnChange on_change = {}, const Capacities& capacity = {})
        : on_change_(std::move(on_change)),
          match_bytes_(capacity.matches * bytes_per_match + slack),
          match_memory_(std::make_unique_for_overwrite<std::byte[]>(match_bytes_)),
          match_arena_(match_memory_.get(), match_bytes_, std::pmr::null_memory_resource()),
          prices_(capacity.orders, capacity.symbols),
          orders_(capacity.orders, "order pool"),
          // a level holds at least one order, so there can't be more levels than orders
          levels_(capacity.orders, "price levels"),
          table_(capacity.orders),
          references_(capacity.orders),
          max_symbols_(capacity.symbols),
          volume_(&match_arena_, capacity.matches) {
        symbols_.reserve(max_symbols_);
    }

    BasicFastBook(const BasicFastBook&) = delete;
    BasicFastBook& operator=(const BasicFastBook&) = delete;

    // Takes the raw bytes of a message that is still to come. Changes nothing. Every book message
    // has its order reference at offset 11, a replace has the new one at 19 as well.
    void prefetch(std::span<const std::byte> m) const noexcept {
        if (m.size() < 19) return;  // the shortest book message
        switch (static_cast<char>(m[0])) {
            case 'U':
                if (m.size() >= 27) table_.prefetch(load_be64(m.data() + 19));
                [[fallthrough]];
            case 'A':
            case 'F':
            case 'E':
            case 'C':
            case 'X':
            case 'D':
                table_.prefetch(load_be64(m.data() + 11));
                break;
            default:
                break;
        }
    }

    void on(const AddOrder& m) { add(m); }
    void on(const AddOrderMpid& m) { add(m.order); }

    void on(const OrderExecuted& m) {
        const std::uint32_t i = book_message(m.header, m.reference);
        std::uint32_t price = 0;
        if (i != nil) {
            const Order& o = orders_[i];
            price = o.price;
            if (o.prev == nil) {
                volume_.head_of_queue(o.locate);
            } else {
                ++anomalies_.head_of_queue_miss;
            }
        }
        record(m.header.stock_locate, m.match_number, m.shares, price, Execution::order);
        if (i != nil) reduce(m.reference, i, m.shares);
    }

    void on(const OrderExecutedWithPrice& m) {
        const std::uint32_t i = book_message(m.header, m.reference);
        if (m.printable != 'Y' && m.printable != 'N') ++anomalies_.bad_printable;
        record(m.header.stock_locate, m.match_number, m.shares, m.price,
               m.printable == 'Y' ? Execution::printable_with_price
                                  : Execution::non_printable_with_price);
        if (i != nil) reduce(m.reference, i, m.shares);
    }

    void on(const OrderCancel& m) {
        const std::uint32_t i = book_message(m.header, m.reference);
        if (i != nil) reduce(m.reference, i, m.shares);
    }

    void on(const OrderDelete& m) {
        const std::uint32_t i = book_message(m.header, m.reference);
        if (i == nil) return;
        change(orders_[i].locate, [&] { remove(m.reference, i); });
    }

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
        const std::uint32_t i = find(m.header, m.original_reference);
        if (i == nil) return;
        if (m.new_reference == 0) {
            ++anomalies_.zero_reference;
            return;
        }
        if (table_.find(m.new_reference) != nullptr) {
            ++anomalies_.duplicate_live_reference;
            return;
        }
        const std::uint16_t locate = orders_[i].locate;
        const Side side = orders_[i].side;
        change(locate, [&] {
            remove(m.original_reference, i);
            insert(locate, side, m.new_reference, m.shares, m.price);
        });
    }

    void on(const Trade& m) {
        touched_ = nothing;
        record(m.header.stock_locate, m.match_number, m.shares, m.price, Execution::trade);
    }

    void on(const CrossTrade& m) {
        touched_ = nothing;
        record(m.header.stock_locate, m.match_number, m.shares, m.shares == 0 ? 0 : m.price,
               Execution::cross);
    }

    void on(const BrokenTrade& m) {
        touched_ = nothing;
        try {
            volume_.broken(m.match_number);
        } catch (const std::bad_alloc&) {
            throw CapacityError("match records");
        }
    }

    void on(const StockDirectory& m) {
        touched_ = nothing;
        Symbol& s = symbol(m.header.stock_locate);
        if (s.book_messages) ++anomalies_.r_after_book_msg;
        s.has_directory = true;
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
        const Symbol* s = find_symbol(locate);
        return s == nullptr ? Bbo{} : best(*s);
    }

    template <class Visitor>
    void levels(std::uint16_t locate, Side side, std::size_t depth, Visitor&& f) const {
        walk(locate, side, [&](std::uint32_t price, const Level& level) {
            if (depth == 0) return false;
            --depth;
            f(price, level.shares, std::uint64_t{level.orders});
            return true;
        });
    }

    template <class Visitor>
    void for_each_order(std::uint16_t locate, Side side, Visitor&& f) const {
        walk(locate, side, [&](std::uint32_t price, const Level& level) {
            for (std::uint32_t i = level.head; i != nil; i = orders_[i].next) {
                f(price, references_[i], orders_[i].shares);
            }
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

    std::size_t live_orders() const noexcept { return table_.size(); }
    std::uint32_t touched() const noexcept { return touched_; }
    const SymbolStats& stats(std::uint16_t locate) const noexcept { return volume_.stats(locate); }
    const BookAnomalies& anomalies() const noexcept { return anomalies_; }
    const VolumeAnomalies& volume_anomalies() const noexcept { return volume_.anomalies(); }

private:
    // ADR-006
    struct Order {
        std::uint32_t price;
        std::uint32_t shares;
        std::uint32_t prev;
        std::uint32_t next;
        std::uint32_t level;
        std::uint16_t locate;
        Side side;
    };
    static_assert(sizeof(Order) == 24);

    struct Level {
        std::uint32_t head;
        std::uint32_t tail;
        std::uint32_t orders;
        std::uint64_t shares;
    };

    using Index = typename LevelIndex::Index;

    struct Symbol {
        explicit Symbol(LevelIndex& prices) : sides{prices.make(), prices.make()} {}

        std::array<Index, 2> sides;
        std::uint64_t orders = 0;
        std::uint64_t shares = 0;
        bool has_directory = false;
        bool book_messages = false;
        bool trading = false;
    };

    // a match record with its hash bucket
    static constexpr std::size_t bytes_per_match = 56;
    static constexpr std::size_t slack = std::size_t{1} << 20;
    static constexpr std::uint32_t no_symbol = 0xFFFFFFFF;

    static std::size_t index(Side side) noexcept { return static_cast<std::size_t>(side); }

    Symbol& symbol(std::uint16_t locate) {
        std::uint32_t& slot = slots_[locate];
        if (slot == no_symbol) {
            if (symbols_.size() == max_symbols_) throw CapacityError("symbols");
            slot = static_cast<std::uint32_t>(symbols_.size());
            symbols_.emplace_back(prices_);
        }
        return symbols_[slot];
    }

    const Symbol* find_symbol(std::uint16_t locate) const noexcept {
        return slots_[locate] == no_symbol ? nullptr : &symbols_[slots_[locate]];
    }

    Bbo best(const Symbol& s) const noexcept {
        Bbo out;
        if (const LevelRef* bid = prices_.best(s.sides[index(Side::bid)], Side::bid)) {
            out.bid_price = bid->price;
            out.bid_quantity = levels_[bid->level].shares;
        }
        if (const LevelRef* ask = prices_.best(s.sides[index(Side::ask)], Side::ask)) {
            out.ask_price = ask->price;
            out.ask_quantity = levels_[ask->level].shares;
        }
        return out;
    }

    template <class Visitor>
    void walk(std::uint16_t locate, Side side, Visitor&& f) const {
        const Symbol* s = find_symbol(locate);
        if (s == nullptr) return;
        prices_.walk(s->sides[index(side)], side,
                     [&](const LevelRef& e) { return f(e.price, levels_[e.level]); });
    }

    void count_book_message(const Header& h) {
        touched_ = nothing;
        Symbol& s = symbol(h.stock_locate);
        s.book_messages = true;
        if (h.stock_locate == 0) {
            ++anomalies_.locate_zero_book_msg;
        } else if (!s.has_directory) {
            ++anomalies_.book_msg_unknown_locate;
        }
    }

    // nil if the reference isn't live
    std::uint32_t find(const Header& h, std::uint64_t reference) {
        const std::uint32_t* i = table_.find(reference);
        if (i == nullptr) {
            ++anomalies_.unknown_reference;
            return nil;
        }
        if (orders_[*i].locate != h.stock_locate) ++anomalies_.locate_mismatch;
        return *i;
    }

    std::uint32_t book_message(const Header& h, std::uint64_t reference) {
        count_book_message(h);
        return find(h, reference);
    }

    void record(std::uint16_t locate, std::uint64_t match, std::uint64_t shares,
                std::uint32_t price, Execution kind) {
        try {
            volume_.executed(locate, match, shares, price, kind);
        } catch (const std::bad_alloc&) {
            throw CapacityError("match records");
        }
    }

    template <class Mutation>
    void change(std::uint16_t locate, Mutation&& mutate) {
        const Symbol& s = symbol(locate);
        const Bbo before = best(s);
        mutate();
        touched_ = locate;
        const Bbo after = best(s);
        if (market_hours_ && s.trading && after.bid_quantity != 0 && after.ask_quantity != 0 &&
            after.bid_price >= after.ask_price) {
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
        } else if (table_.find(m.reference) != nullptr) {
            ++anomalies_.duplicate_live_reference;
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
        const std::uint32_t i = orders_.allocate();
        table_.insert(reference, i);
        references_[i] = reference;

        std::uint32_t& slot = prices_.find_or_insert(s.sides[index(side)], side, price);
        if (slot == nil) {
            slot = levels_.allocate();
            levels_[slot] = {nil, nil, 0, 0};
        }
        Level& level = levels_[slot];
        // the queue is in reference order (ADR-017): walk back from the tail to the place
        std::uint32_t ahead = level.tail;
        while (ahead != nil && references_[ahead] > reference) ahead = orders_[ahead].prev;
        const std::uint32_t behind = ahead == nil ? level.head : orders_[ahead].next;
        orders_[i] = {price, shares, ahead, behind, slot, locate, side};
        if (ahead == nil) {
            level.head = i;
        } else {
            orders_[ahead].next = i;
        }
        if (behind == nil) {
            level.tail = i;
        } else {
            orders_[behind].prev = i;
        }
        ++level.orders;
        level.shares += shares;
        ++s.orders;
        s.shares += shares;
    }

    void reduce(std::uint64_t reference, std::uint32_t i, std::uint32_t shares) {
        Order& o = orders_[i];
        change(o.locate, [&] {
            if (shares >= o.shares) {
                if (shares > o.shares) ++anomalies_.share_underflow;
                remove(reference, i);
                return;
            }
            o.shares -= shares;
            levels_[o.level].shares -= shares;
            symbol(o.locate).shares -= shares;
        });
    }

    void remove(std::uint64_t reference, std::uint32_t i) {
        const Order o = orders_[i];
        Symbol& s = symbol(o.locate);
        Level& level = levels_[o.level];
        if (o.prev == nil) {
            level.head = o.next;
        } else {
            orders_[o.prev].next = o.next;
        }
        if (o.next == nil) {
            level.tail = o.prev;
        } else {
            orders_[o.next].prev = o.prev;
        }
        level.shares -= o.shares;
        s.shares -= o.shares;
        --s.orders;
        if (--level.orders == 0) {
            prices_.erase(s.sides[index(o.side)], o.side, o.price);
            levels_.release(o.level);
        }
        table_.erase(reference);
        orders_.release(i);
    }

    OnChange on_change_;

    // the memory comes before everything that lives in it
    std::size_t match_bytes_;
    std::unique_ptr<std::byte[]> match_memory_;
    std::pmr::monotonic_buffer_resource match_arena_;
    LevelIndex prices_;

    Pool<Order, &Order::next> orders_;
    Pool<Level, &Level::head> levels_;
    OrderTable<> table_;
    // Beside the pool and not in the node: only an insert and the comparison read it.
    std::vector<std::uint64_t> references_;
    std::size_t max_symbols_;
    std::vector<std::uint32_t> slots_ = std::vector<std::uint32_t>(65536, no_symbol);
    std::vector<Symbol> symbols_;
    Volume volume_;
    BookAnomalies anomalies_;
    std::uint32_t touched_ = nothing;
    bool market_hours_ = false;
};

template <class OnChange = IgnoreChanges>
using FastBook = BasicFastBook<OnChange, SortedLevels>;

template <class OnChange = IgnoreChanges>
using MapFastBook = BasicFastBook<OnChange, MapLevels>;

}  // namespace itch
