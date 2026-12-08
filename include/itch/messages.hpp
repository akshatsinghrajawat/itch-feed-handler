#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Offsets are in docs/spec.md, widths in ADR-010. One letter flags are kept as the raw byte.

namespace itch {

struct Header {
    std::uint16_t stock_locate;
    std::uint16_t tracking_number;
    std::uint64_t timestamp;  // nanoseconds since midnight
};

struct AddOrder {
    static constexpr char type = 'A';
    static constexpr std::size_t wire_size = 36;
    Header header;
    std::uint64_t reference;
    char side;
    std::uint32_t shares;
    std::array<char, 8> stock;
    std::uint32_t price;
};

// F is A with four more bytes. Not a derived struct: a handler written for AddOrder would then
// take F too without anyone deciding that it should.
struct AddOrderMpid {
    static constexpr char type = 'F';
    static constexpr std::size_t wire_size = 40;
    AddOrder order;
    std::array<char, 4> attribution;
};

struct OrderExecuted {
    static constexpr char type = 'E';
    static constexpr std::size_t wire_size = 31;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;
    std::uint64_t match_number;
};

struct OrderExecutedWithPrice {
    static constexpr char type = 'C';
    static constexpr std::size_t wire_size = 36;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;
    std::uint64_t match_number;
    char printable;
    std::uint32_t price;
};

struct OrderCancel {
    static constexpr char type = 'X';
    static constexpr std::size_t wire_size = 23;
    Header header;
    std::uint64_t reference;
    std::uint32_t shares;  // the shares removed, not the shares left
};

struct OrderDelete {
    static constexpr char type = 'D';
    static constexpr std::size_t wire_size = 19;
    Header header;
    std::uint64_t reference;
};

struct OrderReplace {
    static constexpr char type = 'U';
    static constexpr std::size_t wire_size = 35;
    Header header;
    std::uint64_t original_reference;
    std::uint64_t new_reference;
    std::uint32_t shares;
    std::uint32_t price;
};

struct SystemEvent {
    static constexpr char type = 'S';
    static constexpr std::size_t wire_size = 12;
    Header header;
    char event_code;
};

struct StockDirectory {
    static constexpr char type = 'R';
    static constexpr std::size_t wire_size = 39;
    Header header;
    std::array<char, 8> stock;
    char market_category;
    char financial_status;
    std::uint32_t round_lot_size;
    char round_lots_only;
    char issue_classification;
    std::array<char, 2> issue_sub_type;
    char authenticity;
    char short_sale_threshold;
    char ipo_flag;
    char luld_tier;
    char etp_flag;
    std::uint32_t etp_leverage_factor;
    char inverse_indicator;
};

struct TradingAction {
    static constexpr char type = 'H';
    static constexpr std::size_t wire_size = 25;
    Header header;
    std::array<char, 8> stock;
    char trading_state;
    char reserved;
    std::array<char, 4> reason;
};

struct RegShoRestriction {
    static constexpr char type = 'Y';
    static constexpr std::size_t wire_size = 20;
    Header header;
    std::array<char, 8> stock;
    char action;
};

struct ParticipantPosition {
    static constexpr char type = 'L';
    static constexpr std::size_t wire_size = 26;
    Header header;
    std::array<char, 4> mpid;
    std::array<char, 8> stock;
    char primary_market_maker;
    char market_maker_mode;
    char state;
};

struct MwcbDeclineLevel {
    static constexpr char type = 'V';
    static constexpr std::size_t wire_size = 35;
    Header header;
    // Price(8), the only message that uses it
    std::uint64_t level1;
    std::uint64_t level2;
    std::uint64_t level3;
};

struct MwcbStatus {
    static constexpr char type = 'W';
    static constexpr std::size_t wire_size = 12;
    Header header;
    char breached_level;
};

struct IpoQuotingPeriod {
    static constexpr char type = 'K';
    static constexpr std::size_t wire_size = 28;
    Header header;
    std::array<char, 8> stock;
    std::uint32_t release_time;  // seconds since midnight, unlike the header timestamp
    char release_qualifier;
    std::uint32_t price;
};

struct Trade {
    static constexpr char type = 'P';
    static constexpr std::size_t wire_size = 44;
    Header header;
    std::uint64_t reference;
    char side;
    std::uint32_t shares;
    std::array<char, 8> stock;
    std::uint32_t price;
    std::uint64_t match_number;
};

struct CrossTrade {
    static constexpr char type = 'Q';
    static constexpr std::size_t wire_size = 40;
    Header header;
    std::uint64_t shares;  // eight bytes here, four on an order
    std::array<char, 8> stock;
    std::uint32_t price;
    std::uint64_t match_number;
    char cross_type;
};

struct BrokenTrade {
    static constexpr char type = 'B';
    static constexpr std::size_t wire_size = 19;
    Header header;
    std::uint64_t match_number;
};

struct Imbalance {
    static constexpr char type = 'I';
    static constexpr std::size_t wire_size = 50;
    Header header;
    std::uint64_t paired_shares;
    std::uint64_t imbalance_shares;
    char direction;
    std::array<char, 8> stock;
    std::uint32_t far_price;
    std::uint32_t near_price;
    std::uint32_t reference_price;
    char cross_type;
    char variation_indicator;
};

struct LuldCollar {
    static constexpr char type = 'J';
    static constexpr std::size_t wire_size = 35;
    Header header;
    std::array<char, 8> stock;
    std::uint32_t reference_price;
    std::uint32_t upper_price;
    std::uint32_t lower_price;
    std::uint32_t extension;
};

// lower case h. Upper case H is TradingAction, a different message.
struct OperationalHalt {
    static constexpr char type = 'h';
    static constexpr std::size_t wire_size = 21;
    Header header;
    std::array<char, 8> stock;
    char market_code;
    char action;
};

struct RetailInterest {
    static constexpr char type = 'N';
    static constexpr std::size_t wire_size = 20;
    Header header;
    std::array<char, 8> stock;
    char interest_flag;
};

struct DirectListing {
    static constexpr char type = 'O';
    static constexpr std::size_t wire_size = 48;
    Header header;
    std::array<char, 8> stock;
    char open_eligibility;
    std::uint32_t min_price;
    std::uint32_t max_price;
    std::uint32_t near_price;
    std::uint64_t near_time;
    std::uint32_t lower_collar;
    std::uint32_t upper_collar;
};

namespace detail {

template <class... Messages>
constexpr std::array<std::uint8_t, 256> make_length_table() noexcept {
    std::array<std::uint8_t, 256> table{};
    ((table[static_cast<unsigned char>(Messages::type)] = Messages::wire_size), ...);
    return table;
}

}  // namespace detail

// Expected length by type byte, 0 for a byte that isn't a message type.
inline constexpr auto message_lengths = detail::make_length_table<
    SystemEvent, StockDirectory, TradingAction, RegShoRestriction, ParticipantPosition,
    MwcbDeclineLevel, MwcbStatus, IpoQuotingPeriod, LuldCollar, OperationalHalt, AddOrder,
    AddOrderMpid, OrderExecuted, OrderExecutedWithPrice, OrderCancel, OrderDelete, OrderReplace,
    Trade, CrossTrade, BrokenTrade, Imbalance, RetailInterest, DirectListing>();

}  // namespace itch
