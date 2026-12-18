#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "itch/encode.hpp"

// Small hand-built days, one message at a time, with a clock that only goes forward.
using Stream = std::vector<std::byte>;

template <class Message>
void append(Stream& out, const Message& m) {
    const auto wire = itch::encode(m);
    out.push_back(static_cast<std::byte>(wire.size() >> 8));
    out.push_back(static_cast<std::byte>(wire.size() & 0xFF));
    out.insert(out.end(), wire.begin(), wire.end());
}

inline void end_marker(Stream& out) {
    out.push_back(std::byte{0});
    out.push_back(std::byte{0});
}

class Feed {
public:
    Stream out;
    std::uint64_t clock = 0;

    itch::Header at(std::uint16_t locate) { return {locate, 0, ++clock}; }

    void event(char code) { append(out, itch::SystemEvent{at(0), code}); }

    void directory(std::uint16_t locate) {
        append(out, itch::StockDirectory{at(locate), name, 'Q', 'N', 100, 'N', 'C', {'Z', ' '}, 'P',
                                         'N', ' ', '1', 'N', 0, 'N'});
    }

    void add(std::uint16_t locate, std::uint64_t reference, char side, std::uint32_t shares,
             std::uint32_t price) {
        append(out, itch::AddOrder{at(locate), reference, side, shares, name, price});
    }

    void execute(std::uint16_t locate, std::uint64_t reference, std::uint32_t shares,
                 std::uint64_t match) {
        append(out, itch::OrderExecuted{at(locate), reference, shares, match});
    }

    void execute_at_price(std::uint16_t locate, std::uint64_t reference, std::uint32_t shares,
                          std::uint64_t match, char printable) {
        append(out, itch::OrderExecutedWithPrice{at(locate), reference, shares, match, printable,
                                                 1});
    }

    void cancel(std::uint16_t locate, std::uint64_t reference, std::uint32_t shares) {
        append(out, itch::OrderCancel{at(locate), reference, shares});
    }

    void erase(std::uint16_t locate, std::uint64_t reference) {
        append(out, itch::OrderDelete{at(locate), reference});
    }

    void replace(std::uint16_t locate, std::uint64_t from, std::uint64_t to, std::uint32_t shares,
                 std::uint32_t price) {
        append(out, itch::OrderReplace{at(locate), from, to, shares, price});
    }

    void trade(std::uint64_t match) {
        append(out, itch::Trade{at(1), 0, 'B', 100, name, 1, match});
    }

    void cross(std::uint64_t match) {
        append(out, itch::CrossTrade{at(1), 100, name, 1, match, 'O'});
    }

    void broken(std::uint64_t match) { append(out, itch::BrokenTrade{at(0), match}); }

    Stream done() const {
        Stream copy = out;
        end_marker(copy);
        return copy;
    }

private:
    static constexpr std::array<char, 8> name{'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '};
};
