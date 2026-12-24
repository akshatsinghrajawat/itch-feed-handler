#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "differential.hpp"
#include "allocation_count.hpp"
#include "histogram.hpp"
#include "itch/counters.hpp"
#include "itch/decode.hpp"
#include "itch/fast_book.hpp"
#include "itch/framing.hpp"
#include "itch/reference_book.hpp"
#include "timing.hpp"

// What gets timed. Every run ends in a checksum that has to match an untimed one, so a loop the
// compiler emptied or one that skipped messages can't pass for a fast one.
namespace bench {

// Calls f for each message of a buffer of whole frames.
template <class F>
std::uint64_t each_message(std::span<const std::byte> frames, F&& f) {
    itch::FrameReader reader(frames);
    std::uint64_t count = 0;
    for (;;) {
        const itch::Frame frame = reader.next();
        if (frame.status != itch::FrameStatus::message) return count;
        f(frame.message);
        ++count;
    }
}

// Decode only. Folds in fields from both ends of each message so none of the decoding is dead.
struct DecodeOnly {
    std::uint64_t sum = 0;

    template <class Message>
    void on(const Message& m) noexcept {
        if constexpr (requires { m.order; }) {
            fold(m.order.header.timestamp);
            fold(m.order.reference);
            fold(m.order.price);
        } else {
            fold(m.header.timestamp);
            if constexpr (requires { m.reference; }) fold(m.reference);
            if constexpr (requires { m.original_reference; }) fold(m.new_reference);
            if constexpr (requires { m.shares; }) fold(m.shares);
            if constexpr (requires { m.price; }) fold(m.price);
            if constexpr (requires { m.match_number; }) fold(m.match_number);
        }
    }

    void fold(std::uint64_t value) noexcept { sum = (sum ^ value) * 0x100000001B3ull; }

    // nothing to build, so the prefix is skipped
    static constexpr bool keeps_state = false;
    std::uint64_t checksum() const noexcept { return sum; }
    std::uint64_t unknown_references() const noexcept { return 0; }
};

template <class Book>
struct BookBuild {
    Book book;

    template <class Message>
    void on(const Message& m) {
        book.on(m);
    }

    static constexpr bool keeps_state = true;
    std::uint64_t checksum() const { return differential::state_hash(book); }
    std::uint64_t unknown_references() const noexcept { return book.anomalies().unknown_reference; }
};

using PlainBuild = BookBuild<itch::ReferenceBook<>>;
using FastBuild = BookBuild<itch::FastBook<>>;
using MapFastBuild = BookBuild<itch::MapFastBook<>>;

struct Round {
    std::uint64_t messages = 0;
    std::uint64_t ticks = 0;
    std::uint64_t checksum = 0;
    std::uint64_t unknown_in_window = 0;
    std::uint64_t allocations = 0;  // inside the window, if the program counts them
};

// Fresh state, built from the prefix outside the clock.
template <class State>
std::unique_ptr<State> prepare(std::span<const std::byte> prefix, itch::Counters& counters) {
    auto state = std::make_unique<State>();
    if constexpr (State::keeps_state) {
        each_message(prefix, [&](auto m) { itch::dispatch(m, *state, counters); });
    }
    return state;
}

template <class State>
Round throughput(std::span<const std::byte> prefix, std::span<const std::byte> window) {
    itch::Counters counters;
    const auto state = prepare<State>(prefix, counters);
    const std::uint64_t unknown = state->unknown_references();
    Round round;
    const std::uint64_t allocated = allocation_count();
    const std::uint64_t from = start_ticks();
    round.messages = each_message(window, [&](auto m) { itch::dispatch(m, *state, counters); });
    round.ticks = stop_ticks() - from;
    round.allocations = allocation_count() - allocated;
    round.checksum = state->checksum();
    round.unknown_in_window = state->unknown_references() - unknown;
    return round;
}

using ByType = std::array<Histogram, 256>;

// The histogram is written after the second reading, outside what is measured.
template <class State>
Round latency(std::span<const std::byte> prefix, std::span<const std::byte> window, ByType& out) {
    itch::Counters counters;
    const auto state = prepare<State>(prefix, counters);
    const std::uint64_t unknown = state->unknown_references();
    Round round;
    round.messages = each_message(window, [&](auto m) {
        const std::uint64_t from = start_ticks();
        itch::dispatch(m, *state, counters);
        const std::uint64_t ticks = stop_ticks() - from;
        out[std::to_integer<std::size_t>(m.front())].record(ticks);
        round.ticks += ticks;
    });
    round.checksum = state->checksum();
    round.unknown_in_window = state->unknown_references() - unknown;
    return round;
}

// The same loop with nothing between the two readings: what the timer itself costs.
inline void timer_cost(std::span<const std::byte> window, Histogram& out) {
    each_message(window, [&](auto) {
        const std::uint64_t from = start_ticks();
        out.record(stop_ticks() - from);
    });
}

}  // namespace bench
