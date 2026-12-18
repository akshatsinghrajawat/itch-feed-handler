#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "check.hpp"
#include "fixtures.hpp"
#include "itch/decode.hpp"
#include "itch/encode.hpp"
#include "synthetic.hpp"

namespace {

using synthetic::Rng;

// every byte value, so a field can't hide behind printable ASCII
char any_char(Rng& rng) { return static_cast<char>(rng.next() & 0xFF); }

template <std::size_t N>
std::array<char, N> any_alpha(Rng& rng) {
    std::array<char, N> out;
    for (char& c : out) c = any_char(rng);
    return out;
}

std::uint32_t any32(Rng& rng) { return static_cast<std::uint32_t>(rng.next()); }

void fill(Rng& rng, itch::Header& h) {
    h.stock_locate = static_cast<std::uint16_t>(rng.next());
    h.tracking_number = static_cast<std::uint16_t>(rng.next());
    h.timestamp = rng.next() & 0xFFFF'FFFF'FFFFull;  // six bytes
}

void fill(Rng& rng, itch::AddOrder& m) {
    fill(rng, m.header);
    m.reference = rng.next();
    m.side = any_char(rng);
    m.shares = any32(rng);
    m.stock = any_alpha<8>(rng);
    m.price = any32(rng);
}

void fill(Rng& rng, itch::AddOrderMpid& m) {
    fill(rng, m.order);
    m.attribution = any_alpha<4>(rng);
}

void fill(Rng& rng, itch::OrderExecuted& m) {
    fill(rng, m.header);
    m.reference = rng.next();
    m.shares = any32(rng);
    m.match_number = rng.next();
}

void fill(Rng& rng, itch::OrderExecutedWithPrice& m) {
    fill(rng, m.header);
    m.reference = rng.next();
    m.shares = any32(rng);
    m.match_number = rng.next();
    m.printable = any_char(rng);
    m.price = any32(rng);
}

void fill(Rng& rng, itch::OrderCancel& m) {
    fill(rng, m.header);
    m.reference = rng.next();
    m.shares = any32(rng);
}

void fill(Rng& rng, itch::OrderDelete& m) {
    fill(rng, m.header);
    m.reference = rng.next();
}

void fill(Rng& rng, itch::OrderReplace& m) {
    fill(rng, m.header);
    m.original_reference = rng.next();
    m.new_reference = rng.next();
    m.shares = any32(rng);
    m.price = any32(rng);
}

void fill(Rng& rng, itch::SystemEvent& m) {
    fill(rng, m.header);
    m.event_code = any_char(rng);
}

void fill(Rng& rng, itch::StockDirectory& m) {
    fill(rng, m.header);
    m.stock = any_alpha<8>(rng);
    m.market_category = any_char(rng);
    m.financial_status = any_char(rng);
    m.round_lot_size = any32(rng);
    m.round_lots_only = any_char(rng);
    m.issue_classification = any_char(rng);
    m.issue_sub_type = any_alpha<2>(rng);
    m.authenticity = any_char(rng);
    m.short_sale_threshold = any_char(rng);
    m.ipo_flag = any_char(rng);
    m.luld_tier = any_char(rng);
    m.etp_flag = any_char(rng);
    m.etp_leverage_factor = any32(rng);
    m.inverse_indicator = any_char(rng);
}

void fill(Rng& rng, itch::TradingAction& m) {
    fill(rng, m.header);
    m.stock = any_alpha<8>(rng);
    m.trading_state = any_char(rng);
    m.reserved = any_char(rng);
    m.reason = any_alpha<4>(rng);
}

void fill(Rng& rng, itch::Trade& m) {
    fill(rng, m.header);
    m.reference = rng.next();
    m.side = any_char(rng);
    m.shares = any32(rng);
    m.stock = any_alpha<8>(rng);
    m.price = any32(rng);
    m.match_number = rng.next();
}

void fill(Rng& rng, itch::CrossTrade& m) {
    fill(rng, m.header);
    m.shares = rng.next();
    m.stock = any_alpha<8>(rng);
    m.price = any32(rng);
    m.match_number = rng.next();
    m.cross_type = any_char(rng);
}

void fill(Rng& rng, itch::BrokenTrade& m) {
    fill(rng, m.header);
    m.match_number = rng.next();
}

// The structs have no operator==, and padding would make a memcmp unreliable.
auto key(const itch::Header& h) {
    return std::tie(h.stock_locate, h.tracking_number, h.timestamp);
}
auto key(const itch::AddOrder& m) {
    return std::tuple_cat(key(m.header), std::tie(m.reference, m.side, m.shares, m.stock, m.price));
}
auto key(const itch::AddOrderMpid& m) {
    return std::tuple_cat(key(m.order), std::tie(m.attribution));
}
auto key(const itch::OrderExecuted& m) {
    return std::tuple_cat(key(m.header), std::tie(m.reference, m.shares, m.match_number));
}
auto key(const itch::OrderExecutedWithPrice& m) {
    return std::tuple_cat(key(m.header),
                          std::tie(m.reference, m.shares, m.match_number, m.printable, m.price));
}
auto key(const itch::OrderCancel& m) {
    return std::tuple_cat(key(m.header), std::tie(m.reference, m.shares));
}
auto key(const itch::OrderDelete& m) { return std::tuple_cat(key(m.header), std::tie(m.reference)); }
auto key(const itch::OrderReplace& m) {
    return std::tuple_cat(key(m.header),
                          std::tie(m.original_reference, m.new_reference, m.shares, m.price));
}
auto key(const itch::SystemEvent& m) {
    return std::tuple_cat(key(m.header), std::tie(m.event_code));
}
auto key(const itch::StockDirectory& m) {
    return std::tuple_cat(key(m.header),
                          std::tie(m.stock, m.market_category, m.financial_status,
                                   m.round_lot_size, m.round_lots_only, m.issue_classification,
                                   m.issue_sub_type, m.authenticity, m.short_sale_threshold,
                                   m.ipo_flag, m.luld_tier, m.etp_flag, m.etp_leverage_factor,
                                   m.inverse_indicator));
}
auto key(const itch::TradingAction& m) {
    return std::tuple_cat(key(m.header),
                          std::tie(m.stock, m.trading_state, m.reserved, m.reason));
}
auto key(const itch::Trade& m) {
    return std::tuple_cat(key(m.header), std::tie(m.reference, m.side, m.shares, m.stock, m.price,
                                                  m.match_number));
}
auto key(const itch::CrossTrade& m) {
    return std::tuple_cat(key(m.header),
                          std::tie(m.shares, m.stock, m.price, m.match_number, m.cross_type));
}
auto key(const itch::BrokenTrade& m) {
    return std::tuple_cat(key(m.header), std::tie(m.match_number));
}

template <class Message>
void round_trip(Rng& rng) {
    CHECK(itch::message_lengths[static_cast<unsigned char>(Message::type)] == Message::wire_size);
    for (int i = 0; i < 2000; ++i) {
        Message m{};
        fill(rng, m);
        const auto wire = itch::encode(m);
        CHECK(wire[0] == static_cast<std::byte>(Message::type));
        const Message back = itch::decode<Message>(wire);
        CHECK(key(back) == key(m));
    }
}

void random_fields() {
    Rng rng(7);
    round_trip<itch::AddOrder>(rng);
    round_trip<itch::AddOrderMpid>(rng);
    round_trip<itch::OrderExecuted>(rng);
    round_trip<itch::OrderExecutedWithPrice>(rng);
    round_trip<itch::OrderCancel>(rng);
    round_trip<itch::OrderDelete>(rng);
    round_trip<itch::OrderReplace>(rng);
    round_trip<itch::SystemEvent>(rng);
    round_trip<itch::StockDirectory>(rng);
    round_trip<itch::TradingAction>(rng);
    round_trip<itch::Trade>(rng);
    round_trip<itch::CrossTrade>(rng);
    round_trip<itch::BrokenTrade>(rng);
}

struct Reencode {
    int calls = 0;
    bool encoded = false;
    Bytes bytes;

    template <class Message>
    void on(const Message& m) {
        ++calls;
        if constexpr (requires { itch::encode(m); }) {
            const auto wire = itch::encode(m);
            bytes.assign(wire.begin(), wire.end());
            encoded = true;
        }
    }
};

void fixtures_come_back_unchanged() {
    int covered = 0;
    for (const Bytes* fixture : golden::all) {
        Reencode r;
        itch::Counters counters;
        itch::dispatch(*fixture, r, counters);
        CHECK(r.calls == 1);
        if (!r.encoded) continue;
        ++covered;
        CHECK(r.bytes == *fixture);
    }
    CHECK(covered == 13);
}

void writers() {
    std::array<std::byte, 8> p{};
    itch::store_be48(p.data(), 0x010203040506u);
    CHECK(p[0] == std::byte{1} && p[5] == std::byte{6} && p[6] == std::byte{0});
    itch::store_be64(p.data(), 0x1112131415161718u);
    CHECK(p[0] == std::byte{0x11} && p[7] == std::byte{0x18});
    CHECK(itch::load_be64(p.data()) == 0x1112131415161718u);
    // a value over six bytes loses its top two, which is why callers keep timestamps below 2^48
    itch::store_be48(p.data(), 0xAABB'010203040506ull);
    CHECK(itch::load_be48(p.data()) == 0x010203040506u);
}

}  // namespace

int main() {
    writers();
    random_fields();
    fixtures_come_back_unchanged();
}
