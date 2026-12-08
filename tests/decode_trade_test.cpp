#include <array>
#include <cstddef>
#include <cstdint>

#include "check.hpp"
#include "hex.hpp"
#include "itch/decode.hpp"

namespace {

//   type, locate, tracking, timestamp, then the body in spec order
const Bytes trade = hex(
    "50 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344 "
    "5152535455565758");
const Bytes cross = hex(
    "51 1234 5678 010203040506 2122232425262728 5a565a5a54202020 41424344 5152535455565758 4f");
const Bytes broken = hex("42 1234 5678 010203040506 5152535455565758");
const Bytes imbalance = hex(
    "49 1234 5678 010203040506 1112131415161718 2122232425262728 42 5a565a5a54202020 "
    "41424344 51525354 61626364 43 4c");
const Bytes collar = hex(
    "4a 1234 5678 010203040506 5a565a5a54202020 41424344 51525354 61626364 31323334");
const Bytes halt = hex("68 1234 5678 010203040506 5a565a5a54202020 51 48");
const Bytes retail = hex("4e 1234 5678 010203040506 5a565a5a54202020 41");
const Bytes listing = hex(
    "4f 1234 5678 010203040506 5a565a5a54202020 59 41424344 51525354 61626364 "
    "1112131415161718 71727374 21222324");

struct Recorder {
    int calls = 0;
    itch::Trade p{};
    itch::CrossTrade q{};
    itch::BrokenTrade b{};
    itch::Imbalance i{};
    itch::LuldCollar j{};
    itch::OperationalHalt h{};
    itch::RetailInterest n{};
    itch::DirectListing o{};

    void on(const itch::Trade& m) { ++calls, p = m; }
    void on(const itch::CrossTrade& m) { ++calls, q = m; }
    void on(const itch::BrokenTrade& m) { ++calls, b = m; }
    void on(const itch::Imbalance& m) { ++calls, i = m; }
    void on(const itch::LuldCollar& m) { ++calls, j = m; }
    void on(const itch::OperationalHalt& m) { ++calls, h = m; }
    void on(const itch::RetailInterest& m) { ++calls, n = m; }
    void on(const itch::DirectListing& m) { ++calls, o = m; }
    template <class Other>
    void on(const Other&) {
        ++calls;
    }
};

// returns the price counter, which the second test needs
std::uint64_t decode_into(const Bytes& m, Recorder& rec) {
    itch::Counters counters;
    itch::dispatch(m, rec, counters);
    CHECK(rec.calls == 1);
    CHECK(counters.wrong_length == 0);
    CHECK(counters.unknown_type == 0);
    return counters.price_above_max;
}

void check_header(const itch::Header& h) {
    CHECK(h.stock_locate == 0x1234);
    CHECK(h.tracking_number == 0x5678);
    CHECK(h.timestamp == 0x010203040506u);
}

constexpr std::array<char, 8> stock{'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '};
constexpr std::uint64_t match = 0x5152535455565758u;

void fixtures() {
    {
        Recorder rec;
        CHECK(decode_into(trade, rec) == 0);
        check_header(rec.p.header);
        CHECK(rec.p.reference == 0x1112131415161718u);
        CHECK(rec.p.side == 'S');
        CHECK(rec.p.shares == 0x31323334u);
        CHECK(rec.p.stock == stock);
        CHECK(rec.p.price == 0x41424344u);
        CHECK(rec.p.match_number == match);
    }
    {
        Recorder rec;
        CHECK(decode_into(cross, rec) == 0);
        check_header(rec.q.header);
        CHECK(rec.q.shares == 0x2122232425262728u);
        CHECK(rec.q.stock == stock);
        CHECK(rec.q.price == 0x41424344u);
        CHECK(rec.q.match_number == match);
        CHECK(rec.q.cross_type == 'O');
    }
    {
        Recorder rec;
        CHECK(decode_into(broken, rec) == 0);
        check_header(rec.b.header);
        CHECK(rec.b.match_number == match);
    }
    {
        Recorder rec;
        CHECK(decode_into(imbalance, rec) == 0);
        check_header(rec.i.header);
        CHECK(rec.i.paired_shares == 0x1112131415161718u);
        CHECK(rec.i.imbalance_shares == 0x2122232425262728u);
        CHECK(rec.i.direction == 'B');
        CHECK(rec.i.stock == stock);
        CHECK(rec.i.far_price == 0x41424344u);
        CHECK(rec.i.near_price == 0x51525354u);
        CHECK(rec.i.reference_price == 0x61626364u);
        CHECK(rec.i.cross_type == 'C');
        CHECK(rec.i.variation_indicator == 'L');
    }
    {
        Recorder rec;
        CHECK(decode_into(collar, rec) == 0);
        check_header(rec.j.header);
        CHECK(rec.j.stock == stock);
        CHECK(rec.j.reference_price == 0x41424344u);
        CHECK(rec.j.upper_price == 0x51525354u);
        CHECK(rec.j.lower_price == 0x61626364u);
        CHECK(rec.j.extension == 0x31323334u);
    }
    {
        Recorder rec;
        CHECK(decode_into(halt, rec) == 0);
        check_header(rec.h.header);
        CHECK(rec.h.stock == stock);
        CHECK(rec.h.market_code == 'Q');
        CHECK(rec.h.action == 'H');
    }
    {
        Recorder rec;
        CHECK(decode_into(retail, rec) == 0);
        check_header(rec.n.header);
        CHECK(rec.n.stock == stock);
        CHECK(rec.n.interest_flag == 'A');
    }
    {
        Recorder rec;
        CHECK(decode_into(listing, rec) == 0);
        check_header(rec.o.header);
        CHECK(rec.o.stock == stock);
        CHECK(rec.o.open_eligibility == 'Y');
        CHECK(rec.o.min_price == 0x41424344u);
        CHECK(rec.o.max_price == 0x51525354u);
        CHECK(rec.o.near_price == 0x61626364u);
        CHECK(rec.o.near_time == 0x1112131415161718u);
        CHECK(rec.o.lower_collar == 0x71727374u);
        CHECK(rec.o.upper_collar == 0x21222324u);
    }
}

// every Price(4) field is counted on its own
void prices_over_the_limit() {
    struct Case {
        const Bytes* message;
        std::size_t offset;
    };
    const Case cases[] = {{&trade, 32},     {&cross, 27},   {&imbalance, 36}, {&imbalance, 40},
                          {&imbalance, 44}, {&collar, 19},  {&collar, 23},    {&collar, 27},
                          {&listing, 20},   {&listing, 24}, {&listing, 28},   {&listing, 40},
                          {&listing, 44}};
    for (const auto& [message, offset] : cases) {
        Recorder before_rec;
        const auto before = decode_into(*message, before_rec);
        Bytes changed = *message;
        changed[offset] = std::byte{0xFF};
        Recorder after_rec;
        CHECK(decode_into(changed, after_rec) == before + 1);
    }
}

}  // namespace

int main() {
    fixtures();
    prices_over_the_limit();
}
