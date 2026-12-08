#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "itch/bytes.hpp"
#include "itch/counters.hpp"
#include "itch/messages.hpp"

namespace itch {

// 200,000.0000 in Price(4)
inline constexpr std::uint32_t price_limit = 2'000'000'000;

// Fixed extent, so a plain span doesn't convert on its own. dispatch() checks the length.
template <class Message>
using WireView = std::span<const std::byte, Message::wire_size>;

inline Header decode_header(const std::byte* p) noexcept {
    return {load_be16(p + 1), load_be16(p + 3), load_be48(p + 5)};
}

template <class Message>
Message decode(WireView<Message> m) noexcept;

template <>
inline AddOrder decode<AddOrder>(WireView<AddOrder> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_be64(p + 11),
            static_cast<char>(p[19]),
            load_be32(p + 20),
            load_alpha<8>(p + 24),
            load_be32(p + 32)};
}

template <>
inline AddOrderMpid decode<AddOrderMpid>(WireView<AddOrderMpid> m) noexcept {
    return {decode<AddOrder>(m.first<AddOrder::wire_size>()), load_alpha<4>(m.data() + 36)};
}

template <>
inline OrderExecuted decode<OrderExecuted>(WireView<OrderExecuted> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11), load_be32(p + 19), load_be64(p + 23)};
}

template <>
inline OrderExecutedWithPrice decode<OrderExecutedWithPrice>(
    WireView<OrderExecutedWithPrice> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_be64(p + 11),
            load_be32(p + 19),
            load_be64(p + 23),
            static_cast<char>(p[31]),
            load_be32(p + 32)};
}

template <>
inline OrderCancel decode<OrderCancel>(WireView<OrderCancel> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11), load_be32(p + 19)};
}

template <>
inline OrderDelete decode<OrderDelete>(WireView<OrderDelete> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11)};
}

template <>
inline OrderReplace decode<OrderReplace>(WireView<OrderReplace> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11), load_be64(p + 19), load_be32(p + 27),
            load_be32(p + 31)};
}

template <>
inline SystemEvent decode<SystemEvent>(WireView<SystemEvent> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), static_cast<char>(p[11])};
}

template <>
inline StockDirectory decode<StockDirectory>(WireView<StockDirectory> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_alpha<8>(p + 11),
            static_cast<char>(p[19]),
            static_cast<char>(p[20]),
            load_be32(p + 21),
            static_cast<char>(p[25]),
            static_cast<char>(p[26]),
            load_alpha<2>(p + 27),
            static_cast<char>(p[29]),
            static_cast<char>(p[30]),
            static_cast<char>(p[31]),
            static_cast<char>(p[32]),
            static_cast<char>(p[33]),
            load_be32(p + 34),
            static_cast<char>(p[38])};
}

template <>
inline TradingAction decode<TradingAction>(WireView<TradingAction> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), static_cast<char>(p[19]),
            static_cast<char>(p[20]), load_alpha<4>(p + 21)};
}

template <>
inline RegShoRestriction decode<RegShoRestriction>(WireView<RegShoRestriction> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), static_cast<char>(p[19])};
}

template <>
inline ParticipantPosition decode<ParticipantPosition>(WireView<ParticipantPosition> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_alpha<4>(p + 11),
            load_alpha<8>(p + 15),
            static_cast<char>(p[23]),
            static_cast<char>(p[24]),
            static_cast<char>(p[25])};
}

template <>
inline MwcbDeclineLevel decode<MwcbDeclineLevel>(WireView<MwcbDeclineLevel> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11), load_be64(p + 19), load_be64(p + 27)};
}

template <>
inline MwcbStatus decode<MwcbStatus>(WireView<MwcbStatus> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), static_cast<char>(p[11])};
}

template <>
inline IpoQuotingPeriod decode<IpoQuotingPeriod>(WireView<IpoQuotingPeriod> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), load_be32(p + 19),
            static_cast<char>(p[23]), load_be32(p + 24)};
}

template <>
inline Trade decode<Trade>(WireView<Trade> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_be64(p + 11),
            static_cast<char>(p[19]),
            load_be32(p + 20),
            load_alpha<8>(p + 24),
            load_be32(p + 32),
            load_be64(p + 36)};
}

template <>
inline CrossTrade decode<CrossTrade>(WireView<CrossTrade> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_be64(p + 11),
            load_alpha<8>(p + 19),
            load_be32(p + 27),
            load_be64(p + 31),
            static_cast<char>(p[39])};
}

template <>
inline BrokenTrade decode<BrokenTrade>(WireView<BrokenTrade> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_be64(p + 11)};
}

template <>
inline Imbalance decode<Imbalance>(WireView<Imbalance> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_be64(p + 11),
            load_be64(p + 19),
            static_cast<char>(p[27]),
            load_alpha<8>(p + 28),
            load_be32(p + 36),
            load_be32(p + 40),
            load_be32(p + 44),
            static_cast<char>(p[48]),
            static_cast<char>(p[49])};
}

template <>
inline LuldCollar decode<LuldCollar>(WireView<LuldCollar> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), load_be32(p + 19), load_be32(p + 23),
            load_be32(p + 27), load_be32(p + 31)};
}

template <>
inline OperationalHalt decode<OperationalHalt>(WireView<OperationalHalt> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), static_cast<char>(p[19]),
            static_cast<char>(p[20])};
}

template <>
inline RetailInterest decode<RetailInterest>(WireView<RetailInterest> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p), load_alpha<8>(p + 11), static_cast<char>(p[19])};
}

template <>
inline DirectListing decode<DirectListing>(WireView<DirectListing> m) noexcept {
    const std::byte* p = m.data();
    return {decode_header(p),
            load_alpha<8>(p + 11),
            static_cast<char>(p[19]),
            load_be32(p + 20),
            load_be32(p + 24),
            load_be32(p + 28),
            load_be64(p + 32),
            load_be32(p + 40),
            load_be32(p + 44)};
}

namespace detail {

template <class... Prices>
std::uint64_t above_limit(Prices... prices) noexcept {
    return (std::uint64_t{prices > price_limit} + ...);
}

// How many of a message's Price(4) fields are over the limit. Zero if it has none.
template <class Message>
std::uint64_t high_prices(const Message&) noexcept {
    return 0;
}
inline std::uint64_t high_prices(const AddOrder& m) noexcept { return above_limit(m.price); }
inline std::uint64_t high_prices(const AddOrderMpid& m) noexcept {
    return above_limit(m.order.price);
}
inline std::uint64_t high_prices(const OrderExecutedWithPrice& m) noexcept {
    return above_limit(m.price);
}
inline std::uint64_t high_prices(const OrderReplace& m) noexcept { return above_limit(m.price); }
inline std::uint64_t high_prices(const IpoQuotingPeriod& m) noexcept {
    return above_limit(m.price);
}
inline std::uint64_t high_prices(const Trade& m) noexcept { return above_limit(m.price); }
inline std::uint64_t high_prices(const CrossTrade& m) noexcept { return above_limit(m.price); }
inline std::uint64_t high_prices(const Imbalance& m) noexcept {
    return above_limit(m.far_price, m.near_price, m.reference_price);
}
inline std::uint64_t high_prices(const LuldCollar& m) noexcept {
    return above_limit(m.reference_price, m.upper_price, m.lower_price);
}
inline std::uint64_t high_prices(const DirectListing& m) noexcept {
    return above_limit(m.min_price, m.max_price, m.near_price, m.lower_collar, m.upper_collar);
}

// section 1.1 lists these six
inline bool known_event_code(char code) noexcept {
    return std::string_view("OSQMEC").find(code) != std::string_view::npos;
}

// the caller has checked that m is exactly this message's length
template <class Message, class Handler>
void deliver(std::span<const std::byte> m, Handler& handler, Counters& counters) {
    const Message message = decode<Message>(m.template first<Message::wire_size>());
    // counted, never rejected (ADR-010)
    counters.price_above_max += high_prices(message);
    if constexpr (std::is_same_v<Message, SystemEvent>) {
        if (!known_event_code(message.event_code)) ++counters.unknown_event_code;
    }
    handler.on(message);
}

}  // namespace detail

template <class Handler>
void dispatch(std::span<const std::byte> m, Handler& handler, Counters& counters) {
    // FrameReader never hands out an empty message, but there is no type byte to read if one comes
    if (m.empty()) {
        ++counters.wrong_length;
        return;
    }
    const std::size_t expected = message_lengths[std::to_integer<std::size_t>(m.front())];
    if (expected == 0) {
        ++counters.unknown_type;
        return;
    }
    if (m.size() != expected) {
        ++counters.wrong_length;
        return;
    }
    switch (static_cast<char>(m.front())) {
        case AddOrder::type: return detail::deliver<AddOrder>(m, handler, counters);
        case AddOrderMpid::type: return detail::deliver<AddOrderMpid>(m, handler, counters);
        case OrderExecuted::type: return detail::deliver<OrderExecuted>(m, handler, counters);
        case OrderExecutedWithPrice::type:
            return detail::deliver<OrderExecutedWithPrice>(m, handler, counters);
        case OrderCancel::type: return detail::deliver<OrderCancel>(m, handler, counters);
        case OrderDelete::type: return detail::deliver<OrderDelete>(m, handler, counters);
        case OrderReplace::type: return detail::deliver<OrderReplace>(m, handler, counters);
        case SystemEvent::type: return detail::deliver<SystemEvent>(m, handler, counters);
        case StockDirectory::type: return detail::deliver<StockDirectory>(m, handler, counters);
        case TradingAction::type: return detail::deliver<TradingAction>(m, handler, counters);
        case RegShoRestriction::type:
            return detail::deliver<RegShoRestriction>(m, handler, counters);
        case ParticipantPosition::type:
            return detail::deliver<ParticipantPosition>(m, handler, counters);
        case MwcbDeclineLevel::type:
            return detail::deliver<MwcbDeclineLevel>(m, handler, counters);
        case MwcbStatus::type: return detail::deliver<MwcbStatus>(m, handler, counters);
        case IpoQuotingPeriod::type:
            return detail::deliver<IpoQuotingPeriod>(m, handler, counters);
        case Trade::type: return detail::deliver<Trade>(m, handler, counters);
        case CrossTrade::type: return detail::deliver<CrossTrade>(m, handler, counters);
        case BrokenTrade::type: return detail::deliver<BrokenTrade>(m, handler, counters);
        case Imbalance::type: return detail::deliver<Imbalance>(m, handler, counters);
        case LuldCollar::type: return detail::deliver<LuldCollar>(m, handler, counters);
        case OperationalHalt::type: return detail::deliver<OperationalHalt>(m, handler, counters);
        case RetailInterest::type: return detail::deliver<RetailInterest>(m, handler, counters);
        case DirectListing::type: return detail::deliver<DirectListing>(m, handler, counters);
        default: return;  // the table check above has already turned these away
    }
}

}  // namespace itch
