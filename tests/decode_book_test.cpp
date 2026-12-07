#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "itch/decode.hpp"

namespace {

using Bytes = std::vector<std::byte>;

int nibble(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

// spaces are only there so the fields can be read against the spec table
Bytes hex(std::string_view text) {
    Bytes out;
    int high = -1;
    for (const char c : text) {
        if (c == ' ') continue;
        if (high < 0) {
            high = nibble(c);
        } else {
            out.push_back(static_cast<std::byte>(high * 16 + nibble(c)));
            high = -1;
        }
    }
    CHECK(high < 0);
    return out;
}

// No two fields of a fixture share a value, so a swapped offset can't pass.
//   type, locate, tracking, timestamp, then the body in spec order
const Bytes add = hex(
    "41 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344");
const Bytes add_mpid = hex(
    "46 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344 51575254");
const Bytes executed = hex("45 1234 5678 010203040506 1112131415161718 31323334 5152535455565758");
const Bytes executed_price = hex(
    "43 1234 5678 010203040506 1112131415161718 31323334 5152535455565758 4e 61626364");
const Bytes cancel = hex("58 1234 5678 010203040506 1112131415161718 31323334");
const Bytes erase = hex("44 1234 5678 010203040506 1112131415161718");
const Bytes replace = hex(
    "55 1234 5678 010203040506 1112131415161718 2122232425262728 31323334 41424344");

struct Recorder {
    int calls = 0;
    itch::AddOrder a{};
    itch::AddOrderMpid f{};
    itch::OrderExecuted e{};
    itch::OrderExecutedWithPrice c{};
    itch::OrderCancel x{};
    itch::OrderDelete d{};
    itch::OrderReplace u{};

    void on(const itch::AddOrder& m) { ++calls, a = m; }
    void on(const itch::AddOrderMpid& m) { ++calls, f = m; }
    void on(const itch::OrderExecuted& m) { ++calls, e = m; }
    void on(const itch::OrderExecutedWithPrice& m) { ++calls, c = m; }
    void on(const itch::OrderCancel& m) { ++calls, x = m; }
    void on(const itch::OrderDelete& m) { ++calls, d = m; }
    void on(const itch::OrderReplace& m) { ++calls, u = m; }
};

Recorder decoded(const Bytes& m) {
    Recorder r;
    itch::Counters counters;
    itch::dispatch(m, r, counters);
    CHECK(r.calls == 1);
    CHECK(counters.wrong_length == 0);
    CHECK(counters.price_above_max == 0);
    return r;
}

void check_header(const itch::Header& h) {
    CHECK(h.stock_locate == 0x1234);
    CHECK(h.tracking_number == 0x5678);
    CHECK(h.timestamp == 0x010203040506u);
}

constexpr std::uint64_t reference = 0x1112131415161718u;
constexpr std::uint64_t match = 0x5152535455565758u;
constexpr std::array<char, 8> stock{'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '};
constexpr std::array<char, 4> mpid{'Q', 'W', 'R', 'T'};

void check_add(const itch::AddOrder& a) {
    check_header(a.header);
    CHECK(a.reference == reference);
    CHECK(a.side == 'S');
    CHECK(a.shares == 0x31323334u);
    CHECK(a.stock == stock);
    CHECK(a.price == 0x41424344u);
}

void fixtures() {
    check_add(decoded(add).a);

    const auto f = decoded(add_mpid).f;
    check_add(f.order);
    CHECK(f.attribution == mpid);

    const auto e = decoded(executed).e;
    check_header(e.header);
    CHECK(e.reference == reference);
    CHECK(e.shares == 0x31323334u);
    CHECK(e.match_number == match);

    const auto c = decoded(executed_price).c;
    check_header(c.header);
    CHECK(c.reference == reference);
    CHECK(c.shares == 0x31323334u);
    CHECK(c.match_number == match);
    CHECK(c.printable == 'N');
    CHECK(c.price == 0x61626364u);

    const auto x = decoded(cancel).x;
    check_header(x.header);
    CHECK(x.reference == reference);
    CHECK(x.shares == 0x31323334u);

    const auto d = decoded(erase).d;
    check_header(d.header);
    CHECK(d.reference == reference);

    const auto u = decoded(replace).u;
    check_header(u.header);
    CHECK(u.original_reference == reference);
    CHECK(u.new_reference == 0x2122232425262728u);
    CHECK(u.shares == 0x31323334u);
    CHECK(u.price == 0x41424344u);
}

void wrong_lengths() {
    for (const Bytes* good : {&add, &add_mpid, &executed, &executed_price, &cancel, &erase,
                              &replace}) {
        Bytes shorter = *good;
        shorter.pop_back();
        Bytes longer = *good;
        longer.push_back(std::byte{0});

        for (const Bytes& bad : {shorter, longer, Bytes{good->front()}}) {
            Recorder r;
            itch::Counters counters;
            itch::dispatch(bad, r, counters);
            CHECK(r.calls == 0);
            CHECK(counters.wrong_length == 1);
        }
    }
}

// overwrites the four price bytes and returns how often the message was counted
std::uint64_t counted_with_price(Bytes m, std::size_t offset, std::uint32_t price) {
    for (std::size_t i = 0; i < 4; ++i) {
        m[offset + i] = static_cast<std::byte>(price >> (24 - 8 * i));
    }
    Recorder r;
    itch::Counters counters;
    itch::dispatch(m, r, counters);
    CHECK(r.calls == 1);
    return counters.price_above_max;
}

void prices_above_the_maximum() {
    struct Case {
        const Bytes* message;
        std::size_t offset;
    };
    for (const auto [message, offset] :
         {Case{&add, 32}, Case{&add_mpid, 32}, Case{&executed_price, 32}, Case{&replace, 31}}) {
        CHECK(counted_with_price(*message, offset, 2'000'000'000u) == 0);
        CHECK(counted_with_price(*message, offset, 2'000'000'001u) == 1);
        CHECK(counted_with_price(*message, offset, 0xFFFFFFFFu) == 1);
    }
}

void empty_message() {
    Recorder r;
    itch::Counters counters;
    itch::dispatch({}, r, counters);
    CHECK(r.calls == 0);
    CHECK(counters.wrong_length == 1);
}

void other_types_are_left_alone() {
    Bytes system_event(12, std::byte{0});
    system_event.front() = std::byte{'S'};
    Recorder r;
    itch::Counters counters;
    itch::dispatch(system_event, r, counters);
    CHECK(r.calls == 0);
    CHECK(counters.wrong_length == 0);
}

}  // namespace

int main() {
    fixtures();
    wrong_lengths();
    prices_above_the_maximum();
    empty_message();
    other_types_are_left_alone();
}
