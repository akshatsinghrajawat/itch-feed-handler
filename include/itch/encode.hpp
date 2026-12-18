#pragma once

#include <array>
#include <cstddef>

#include "itch/bytes.hpp"
#include "itch/messages.hpp"

namespace itch {

template <class Message>
using Wire = std::array<std::byte, Message::wire_size>;

namespace detail {

inline void put_char(std::byte* p, char c) noexcept { *p = static_cast<std::byte>(c); }

inline void put_header(std::byte* p, char type, const Header& h) noexcept {
    put_char(p, type);
    store_be16(p + 1, h.stock_locate);
    store_be16(p + 3, h.tracking_number);
    store_be48(p + 5, h.timestamp);
}

// F reuses this with its own type byte
inline void put_add(std::byte* p, char type, const AddOrder& m) noexcept {
    put_header(p, type, m.header);
    store_be64(p + 11, m.reference);
    put_char(p + 19, m.side);
    store_be32(p + 20, m.shares);
    store_alpha(p + 24, m.stock);
    store_be32(p + 32, m.price);
}

}  // namespace detail

// Only the 13 types I need to build streams by hand. They are overloads, not a template, so a test
// can ask whether a type has one. Offsets mirror decode.hpp and are checked against docs/spec.md.

inline Wire<AddOrder> encode(const AddOrder& m) noexcept {
    Wire<AddOrder> out{};
    detail::put_add(out.data(), AddOrder::type, m);
    return out;
}

inline Wire<AddOrderMpid> encode(const AddOrderMpid& m) noexcept {
    Wire<AddOrderMpid> out{};
    detail::put_add(out.data(), AddOrderMpid::type, m.order);
    store_alpha(out.data() + 36, m.attribution);
    return out;
}

inline Wire<OrderExecuted> encode(const OrderExecuted& m) noexcept {
    Wire<OrderExecuted> out{};
    std::byte* p = out.data();
    detail::put_header(p, OrderExecuted::type, m.header);
    store_be64(p + 11, m.reference);
    store_be32(p + 19, m.shares);
    store_be64(p + 23, m.match_number);
    return out;
}

inline Wire<OrderExecutedWithPrice> encode(const OrderExecutedWithPrice& m) noexcept {
    Wire<OrderExecutedWithPrice> out{};
    std::byte* p = out.data();
    detail::put_header(p, OrderExecutedWithPrice::type, m.header);
    store_be64(p + 11, m.reference);
    store_be32(p + 19, m.shares);
    store_be64(p + 23, m.match_number);
    detail::put_char(p + 31, m.printable);
    store_be32(p + 32, m.price);
    return out;
}

inline Wire<OrderCancel> encode(const OrderCancel& m) noexcept {
    Wire<OrderCancel> out{};
    std::byte* p = out.data();
    detail::put_header(p, OrderCancel::type, m.header);
    store_be64(p + 11, m.reference);
    store_be32(p + 19, m.shares);
    return out;
}

inline Wire<OrderDelete> encode(const OrderDelete& m) noexcept {
    Wire<OrderDelete> out{};
    std::byte* p = out.data();
    detail::put_header(p, OrderDelete::type, m.header);
    store_be64(p + 11, m.reference);
    return out;
}

inline Wire<OrderReplace> encode(const OrderReplace& m) noexcept {
    Wire<OrderReplace> out{};
    std::byte* p = out.data();
    detail::put_header(p, OrderReplace::type, m.header);
    store_be64(p + 11, m.original_reference);
    store_be64(p + 19, m.new_reference);
    store_be32(p + 27, m.shares);
    store_be32(p + 31, m.price);
    return out;
}

inline Wire<SystemEvent> encode(const SystemEvent& m) noexcept {
    Wire<SystemEvent> out{};
    detail::put_header(out.data(), SystemEvent::type, m.header);
    detail::put_char(out.data() + 11, m.event_code);
    return out;
}

inline Wire<StockDirectory> encode(const StockDirectory& m) noexcept {
    Wire<StockDirectory> out{};
    std::byte* p = out.data();
    detail::put_header(p, StockDirectory::type, m.header);
    store_alpha(p + 11, m.stock);
    detail::put_char(p + 19, m.market_category);
    detail::put_char(p + 20, m.financial_status);
    store_be32(p + 21, m.round_lot_size);
    detail::put_char(p + 25, m.round_lots_only);
    detail::put_char(p + 26, m.issue_classification);
    store_alpha(p + 27, m.issue_sub_type);
    detail::put_char(p + 29, m.authenticity);
    detail::put_char(p + 30, m.short_sale_threshold);
    detail::put_char(p + 31, m.ipo_flag);
    detail::put_char(p + 32, m.luld_tier);
    detail::put_char(p + 33, m.etp_flag);
    store_be32(p + 34, m.etp_leverage_factor);
    detail::put_char(p + 38, m.inverse_indicator);
    return out;
}

inline Wire<TradingAction> encode(const TradingAction& m) noexcept {
    Wire<TradingAction> out{};
    std::byte* p = out.data();
    detail::put_header(p, TradingAction::type, m.header);
    store_alpha(p + 11, m.stock);
    detail::put_char(p + 19, m.trading_state);
    detail::put_char(p + 20, m.reserved);
    store_alpha(p + 21, m.reason);
    return out;
}

inline Wire<Trade> encode(const Trade& m) noexcept {
    Wire<Trade> out{};
    std::byte* p = out.data();
    detail::put_header(p, Trade::type, m.header);
    store_be64(p + 11, m.reference);
    detail::put_char(p + 19, m.side);
    store_be32(p + 20, m.shares);
    store_alpha(p + 24, m.stock);
    store_be32(p + 32, m.price);
    store_be64(p + 36, m.match_number);
    return out;
}

inline Wire<CrossTrade> encode(const CrossTrade& m) noexcept {
    Wire<CrossTrade> out{};
    std::byte* p = out.data();
    detail::put_header(p, CrossTrade::type, m.header);
    store_be64(p + 11, m.shares);
    store_alpha(p + 19, m.stock);
    store_be32(p + 27, m.price);
    store_be64(p + 31, m.match_number);
    detail::put_char(p + 39, m.cross_type);
    return out;
}

inline Wire<BrokenTrade> encode(const BrokenTrade& m) noexcept {
    Wire<BrokenTrade> out{};
    detail::put_header(out.data(), BrokenTrade::type, m.header);
    store_be64(out.data() + 11, m.match_number);
    return out;
}

}  // namespace itch
