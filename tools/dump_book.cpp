// Prints the first messages of each book type as raw hex plus the decoded values, for
// crosscheck.py. Reads an uncompressed BinaryFILE stream on stdin.

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

#include "itch/decode.hpp"
#include "itch/framing.hpp"

namespace {

constexpr std::string_view types = "AFECXDU";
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
};

}  // namespace

int main() {
    std::vector<std::byte> buffer(1 << 20);  // far more than the longest frame
    std::size_t have = 0;
    std::array<int, types.size()> seen{};
    std::size_t wanted = types.size() * per_type;
    itch::Counters counters;
    Printer printer;

    while (wanted > 0) {
        const std::size_t got =
            std::fread(buffer.data() + have, 1, buffer.size() - have, stdin);
        if (got == 0) break;
        have += got;

        itch::FrameReader reader({buffer.data(), have});
        itch::Frame frame = reader.next();
        for (; frame.status == itch::FrameStatus::message; frame = reader.next()) {
            const auto type = types.find(static_cast<char>(frame.message.front()));
            if (type == std::string_view::npos || seen[type] == per_type) continue;

            const auto wrong_before = counters.wrong_length;
            for (const std::byte b : frame.message) {
                std::printf("%02x", std::to_integer<unsigned>(b));
            }
            itch::dispatch(frame.message, printer, counters);
            std::printf("\n");
            if (counters.wrong_length != wrong_before) continue;
            ++seen[type];
            --wanted;
        }
        if (frame.status == itch::FrameStatus::end_marker) break;

        have -= reader.consumed();
        std::memmove(buffer.data(), buffer.data() + reader.consumed(), have);
    }

    for (std::size_t i = 0; i < types.size(); ++i) {
        std::fprintf(stderr, "%c: %d\n", types[i], seen[i]);
    }
    std::fprintf(stderr, "wrong_length: %llu\n", ull{counters.wrong_length});
}
