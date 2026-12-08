#include <array>
#include <cstddef>

#include "check.hpp"
#include "hex.hpp"
#include "itch/decode.hpp"

namespace {

//   type, locate, tracking, timestamp, then the body in spec order
const Bytes event = hex("53 1234 5678 010203040506 51");
const Bytes directory = hex(
    "52 1234 5678 010203040506 5a565a5a54202020 47 44 31323334 4e 43 5859 50 4d 4b 32 4a "
    "41424344 57");
const Bytes action = hex("48 1234 5678 010203040506 5a565a5a54202020 54 52 4c554450");
const Bytes reg_sho = hex("59 1234 5678 010203040506 5a565a5a54202020 31");
const Bytes participant = hex("4c 1234 5678 010203040506 51575254 5a565a5a54202020 59 4e 41");
const Bytes decline = hex(
    "56 1234 5678 010203040506 1112131415161718 2122232425262728 3132333435363738");
const Bytes breach = hex("57 1234 5678 010203040506 32");
const Bytes ipo = hex("4b 1234 5678 010203040506 5a565a5a54202020 31323334 41 41424344");

struct Recorder {
    int calls = 0;
    itch::SystemEvent s{};
    itch::StockDirectory r{};
    itch::TradingAction h{};
    itch::RegShoRestriction y{};
    itch::ParticipantPosition l{};
    itch::MwcbDeclineLevel v{};
    itch::MwcbStatus w{};
    itch::IpoQuotingPeriod k{};

    void on(const itch::SystemEvent& m) { ++calls, s = m; }
    void on(const itch::StockDirectory& m) { ++calls, r = m; }
    void on(const itch::TradingAction& m) { ++calls, h = m; }
    void on(const itch::RegShoRestriction& m) { ++calls, y = m; }
    void on(const itch::ParticipantPosition& m) { ++calls, l = m; }
    void on(const itch::MwcbDeclineLevel& m) { ++calls, v = m; }
    void on(const itch::MwcbStatus& m) { ++calls, w = m; }
    void on(const itch::IpoQuotingPeriod& m) { ++calls, k = m; }
    template <class Other>
    void on(const Other&) {
        ++calls;
    }
};

Recorder decoded(const Bytes& m) {
    Recorder rec;
    itch::Counters counters;
    itch::dispatch(m, rec, counters);
    CHECK(rec.calls == 1);
    CHECK(counters.wrong_length == 0);
    CHECK(counters.price_above_max == 0);
    CHECK(counters.unknown_event_code == 0);
    return rec;
}

void check_header(const itch::Header& h) {
    CHECK(h.stock_locate == 0x1234);
    CHECK(h.tracking_number == 0x5678);
    CHECK(h.timestamp == 0x010203040506u);
}

constexpr std::array<char, 8> stock{'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '};

void fixtures() {
    const auto s = decoded(event).s;
    check_header(s.header);
    CHECK(s.event_code == 'Q');

    const auto r = decoded(directory).r;
    check_header(r.header);
    CHECK(r.stock == stock);
    CHECK(r.market_category == 'G');
    CHECK(r.financial_status == 'D');
    CHECK(r.round_lot_size == 0x31323334u);
    CHECK(r.round_lots_only == 'N');
    CHECK(r.issue_classification == 'C');
    CHECK((r.issue_sub_type == std::array<char, 2>{'X', 'Y'}));
    CHECK(r.authenticity == 'P');
    CHECK(r.short_sale_threshold == 'M');
    CHECK(r.ipo_flag == 'K');
    CHECK(r.luld_tier == '2');
    CHECK(r.etp_flag == 'J');
    CHECK(r.etp_leverage_factor == 0x41424344u);
    CHECK(r.inverse_indicator == 'W');

    const auto h = decoded(action).h;
    check_header(h.header);
    CHECK(h.stock == stock);
    CHECK(h.trading_state == 'T');
    CHECK(h.reserved == 'R');
    CHECK((h.reason == std::array<char, 4>{'L', 'U', 'D', 'P'}));

    const auto y = decoded(reg_sho).y;
    check_header(y.header);
    CHECK(y.stock == stock);
    CHECK(y.action == '1');

    const auto l = decoded(participant).l;
    check_header(l.header);
    CHECK((l.mpid == std::array<char, 4>{'Q', 'W', 'R', 'T'}));
    CHECK(l.stock == stock);
    CHECK(l.primary_market_maker == 'Y');
    CHECK(l.market_maker_mode == 'N');
    CHECK(l.state == 'A');

    const auto v = decoded(decline).v;
    check_header(v.header);
    CHECK(v.level1 == 0x1112131415161718u);
    CHECK(v.level2 == 0x2122232425262728u);
    CHECK(v.level3 == 0x3132333435363738u);

    const auto w = decoded(breach).w;
    check_header(w.header);
    CHECK(w.breached_level == '2');

    const auto k = decoded(ipo).k;
    check_header(k.header);
    CHECK(k.stock == stock);
    CHECK(k.release_time == 0x31323334u);
    CHECK(k.release_qualifier == 'A');
    CHECK(k.price == 0x41424344u);
}

void wrong_lengths() {
    for (const Bytes* good : {&event, &directory, &action, &reg_sho, &participant, &decline,
                              &breach, &ipo}) {
        Bytes shorter = *good;
        shorter.pop_back();
        Bytes longer = *good;
        longer.push_back(std::byte{0});

        for (const Bytes& bad : {shorter, longer}) {
            Recorder rec;
            itch::Counters counters;
            itch::dispatch(bad, rec, counters);
            CHECK(rec.calls == 0);
            CHECK(counters.wrong_length == 1);
        }
    }
}

void event_codes() {
    for (int code = 0; code < 256; ++code) {
        Bytes m = event;
        m.back() = static_cast<std::byte>(code);
        Recorder rec;
        itch::Counters counters;
        itch::dispatch(m, rec, counters);

        const char c = static_cast<char>(code);
        const bool listed = c == 'O' || c == 'S' || c == 'Q' || c == 'M' || c == 'E' || c == 'C';
        CHECK(rec.calls == 1);  // counted, still delivered
        CHECK(counters.unknown_event_code == (listed ? 0u : 1u));
    }
}

void ipo_price_above_the_maximum() {
    Bytes m = ipo;
    m[24] = std::byte{0xFF};
    Recorder rec;
    itch::Counters counters;
    itch::dispatch(m, rec, counters);
    CHECK(rec.calls == 1);
    CHECK(counters.price_above_max == 1);
}

}  // namespace

int main() {
    fixtures();
    wrong_lengths();
    event_codes();
    ipo_price_above_the_maximum();
}
