// Prints the first messages of each type as raw hex plus the decoded values, for crosscheck.py.
// Reads an uncompressed BinaryFILE stream on stdin to the end and reports totals on stderr.

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

#include "itch/decode.hpp"
#include "itch/framing.hpp"

namespace {

constexpr int per_type = 100;

using ull = unsigned long long;

struct Printer {
    static void header(const itch::Header& h) {
        std::printf(" stock_locate=%u tracking_number=%u timestamp=%llu",
                    unsigned{h.stock_locate}, unsigned{h.tracking_number}, ull{h.timestamp});
    }
    static void number(const char* name, ull value) { std::printf(" %s=%llu", name, value); }
    template <std::size_t N>
    static void alpha(const char* name, const std::array<char, N>& value) {
        std::printf(" %s=", name);
        for (const char c : value) std::printf("%02x", static_cast<unsigned char>(c));
    }
    static void flag(const char* name, char value) { alpha(name, std::array<char, 1>{value}); }

    // names are the ones itchfeed uses; alpha fields go out as hex so spaces survive
    void on(const itch::AddOrder& m) {
        header(m.header);
        number("order_reference_number", m.reference);
        flag("buy_sell_indicator", m.side);
        number("shares", m.shares);
        alpha("stock", m.stock);
        number("price", m.price);
    }
    void on(const itch::AddOrderMpid& m) {
        on(m.order);
        alpha("attribution", m.attribution);
    }
    void on(const itch::OrderExecuted& m) {
        header(m.header);
        number("order_reference_number", m.reference);
        number("executed_shares", m.shares);
        number("match_number", m.match_number);
    }
    void on(const itch::OrderExecutedWithPrice& m) {
        header(m.header);
        number("order_reference_number", m.reference);
        number("executed_shares", m.shares);
        number("match_number", m.match_number);
        flag("printable", m.printable);
        number("execution_price", m.price);
    }
    void on(const itch::OrderCancel& m) {
        header(m.header);
        number("order_reference_number", m.reference);
        number("cancelled_shares", m.shares);
    }
    void on(const itch::OrderDelete& m) {
        header(m.header);
        number("order_reference_number", m.reference);
    }
    void on(const itch::OrderReplace& m) {
        header(m.header);
        number("order_reference_number", m.original_reference);
        number("new_order_reference_number", m.new_reference);
        number("shares", m.shares);
        number("price", m.price);
    }
    void on(const itch::SystemEvent& m) {
        header(m.header);
        flag("event_code", m.event_code);
    }
    void on(const itch::StockDirectory& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("market_category", m.market_category);
        flag("financial_status_indicator", m.financial_status);
        number("round_lot_size", m.round_lot_size);
        flag("round_lots_only", m.round_lots_only);
        flag("issue_classification", m.issue_classification);
        alpha("issue_sub_type", m.issue_sub_type);
        flag("authenticity", m.authenticity);
        flag("short_sale_threshold_indicator", m.short_sale_threshold);
        flag("ipo_flag", m.ipo_flag);
        flag("luld_ref", m.luld_tier);
        flag("etp_flag", m.etp_flag);
        number("etp_leverage_factor", m.etp_leverage_factor);
        flag("inverse_indicator", m.inverse_indicator);
    }
    void on(const itch::TradingAction& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("trading_state", m.trading_state);
        flag("reserved", m.reserved);
        alpha("reason", m.reason);
    }
    void on(const itch::RegShoRestriction& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("reg_sho_action", m.action);
    }
    void on(const itch::ParticipantPosition& m) {
        header(m.header);
        alpha("mpid", m.mpid);
        alpha("stock", m.stock);
        flag("primary_market_maker", m.primary_market_maker);
        flag("market_maker_mode", m.market_maker_mode);
        flag("market_participant_state", m.state);
    }
    void on(const itch::MwcbDeclineLevel& m) {
        header(m.header);
        number("level1_price", m.level1);
        number("level2_price", m.level2);
        number("level3_price", m.level3);
    }
    void on(const itch::MwcbStatus& m) {
        header(m.header);
        flag("breached_level", m.breached_level);
    }
    void on(const itch::IpoQuotingPeriod& m) {
        header(m.header);
        alpha("stock", m.stock);
        number("ipo_release_time", m.release_time);
        flag("ipo_release_qualifier", m.release_qualifier);
        number("ipo_price", m.price);
    }
    void on(const itch::Trade& m) {
        header(m.header);
        number("order_reference_number", m.reference);
        flag("buy_sell_indicator", m.side);
        number("shares", m.shares);
        alpha("stock", m.stock);
        number("price", m.price);
        number("match_number", m.match_number);
    }
    void on(const itch::CrossTrade& m) {
        header(m.header);
        number("shares", m.shares);
        alpha("stock", m.stock);
        number("cross_price", m.price);
        number("match_number", m.match_number);
        flag("cross_type", m.cross_type);
    }
    void on(const itch::BrokenTrade& m) {
        header(m.header);
        number("match_number", m.match_number);
    }
    void on(const itch::Imbalance& m) {
        header(m.header);
        number("paired_shares", m.paired_shares);
        number("imbalance_shares", m.imbalance_shares);
        flag("imbalance_direction", m.direction);
        alpha("stock", m.stock);
        number("far_price", m.far_price);
        number("near_price", m.near_price);
        number("current_reference_price", m.reference_price);
        flag("cross_type", m.cross_type);
        flag("variation_indicator", m.variation_indicator);
    }
    void on(const itch::LuldCollar& m) {
        header(m.header);
        alpha("stock", m.stock);
        number("auction_collar_reference_price", m.reference_price);
        number("upper_auction_collar_price", m.upper_price);
        number("lower_auction_collar_price", m.lower_price);
        number("auction_collar_extention", m.extension);  // itchfeed's spelling
    }
    void on(const itch::OperationalHalt& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("market_code", m.market_code);
        flag("operational_halt_action", m.action);
    }
    void on(const itch::RetailInterest& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("interest_flag", m.interest_flag);
    }
    void on(const itch::DirectListing& m) {
        header(m.header);
        alpha("stock", m.stock);
        flag("open_eligibility_status", m.open_eligibility);
        number("minimum_allowable_price", m.min_price);
        number("maximum_allowable_price", m.max_price);
        number("near_execution_price", m.near_price);
        number("near_execution_time", m.near_time);
        number("lower_price_range_collar", m.lower_collar);
        number("upper_price_range_collar", m.upper_collar);
    }
};

struct Ignore {
    template <class Message>
    void on(const Message&) {}
};

}  // namespace

int main() {
    std::vector<std::byte> buffer(1 << 20);  // far more than the longest frame
    std::size_t have = 0;
    std::array<ull, 256> seen{};
    itch::Counters counters;  // over the whole input, not just what gets printed
    Printer printer;
    Ignore ignore;

    for (;;) {
        const std::size_t got =
            std::fread(buffer.data() + have, 1, buffer.size() - have, stdin);
        if (got == 0) break;
        have += got;

        itch::FrameReader reader({buffer.data(), have});
        itch::Frame frame = reader.next();
        for (; frame.status == itch::FrameStatus::message; frame = reader.next()) {
            const auto type = std::to_integer<std::size_t>(frame.message.front());
            itch::dispatch(frame.message, ignore, counters);
            // unknown types and wrong lengths are only counted
            if (itch::message_lengths[type] != frame.message.size()) continue;
            if (seen[type]++ >= per_type) continue;

            for (const std::byte b : frame.message) {
                std::printf("%02x", std::to_integer<unsigned>(b));
            }
            itch::Counters printed_again;
            itch::dispatch(frame.message, printer, printed_again);
            std::printf("\n");
        }
        if (frame.status == itch::FrameStatus::end_marker) break;

        have -= reader.consumed();
        std::memmove(buffer.data(), buffer.data() + reader.consumed(), have);
    }

    for (std::size_t type = 0; type < seen.size(); ++type) {
        if (itch::message_lengths[type] == 0) continue;
        std::fprintf(stderr, "%c: %llu\n", static_cast<char>(type), seen[type]);
    }
    std::fprintf(stderr, "unknown_type: %llu\n", ull{counters.unknown_type});
    std::fprintf(stderr, "wrong_length: %llu\n", ull{counters.wrong_length});
    std::fprintf(stderr, "price_above_max: %llu\n", ull{counters.price_above_max});
    std::fprintf(stderr, "unknown_event_code: %llu\n", ull{counters.unknown_event_code});
}
