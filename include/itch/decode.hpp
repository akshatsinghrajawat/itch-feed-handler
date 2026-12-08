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
inline constexpr std::uint32_t max_price = 2'000'000'000;

// Fixed extent, so a plain span doesn't convert on its own. The length check is in deliver().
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

namespace detail {

// zero for a message with no Price(4) field
template <class Message>
std::uint32_t price_of(const Message&) noexcept {
    return 0;
}
inline std::uint32_t price_of(const AddOrder& m) noexcept { return m.price; }
inline std::uint32_t price_of(const AddOrderMpid& m) noexcept { return m.order.price; }
inline std::uint32_t price_of(const OrderExecutedWithPrice& m) noexcept { return m.price; }
inline std::uint32_t price_of(const OrderReplace& m) noexcept { return m.price; }
inline std::uint32_t price_of(const IpoQuotingPeriod& m) noexcept { return m.price; }

// section 1.1 lists these six
inline bool known_event_code(char code) noexcept {
    return std::string_view("OSQMEC").find(code) != std::string_view::npos;
}

template <class Message, class Handler>
void deliver(std::span<const std::byte> m, Handler& handler, Counters& counters) {
    if (m.size() != Message::wire_size) {
        ++counters.wrong_length;
        return;
    }
    const Message message = decode<Message>(m.template first<Message::wire_size>());
    // counted, never rejected (ADR-010)
    if (price_of(message) > max_price) ++counters.price_above_max;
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
        // the other types have no decoder yet, so I don't count them as unknown either
        default: return;
    }
}

}  // namespace itch
