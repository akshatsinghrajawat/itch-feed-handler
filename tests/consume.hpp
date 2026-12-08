#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "check.hpp"
#include "itch/decode.hpp"
#include "itch/framing.hpp"

// Reads a whole BinaryFILE buffer the way a caller would. Shared by the fuzzer and the
// malformed input test.

struct Sink {
    std::uint64_t calls = 0;
    unsigned char folded = 0;

    // touches every byte of the struct, or the optimiser can drop the loads I want checked
    template <class Message>
    void on(const Message& m) {
        ++calls;
        const auto* p = reinterpret_cast<const unsigned char*>(&m);
        for (std::size_t i = 0; i < sizeof m; ++i) folded ^= p[i];
    }
};

inline void consume(std::span<const std::byte> input) {
    itch::FrameReader reader(input);
    itch::Session session;
    itch::Counters counters;
    Sink sink;
    std::uint64_t messages = 0;

    for (;;) {
        const auto frame = reader.next();
        session.observe(frame, counters);
        if (frame.status != itch::FrameStatus::message) break;
        ++messages;
        // A copy of exactly this length. Decoding in place, a read past the message would land
        // in the next frame and AddressSanitizer would see nothing wrong.
        const std::vector<std::byte> exact(frame.message.begin(), frame.message.end());
        itch::dispatch(exact, sink, counters);
    }
    session.finish(counters);

    // nothing disappears without being counted
    CHECK(sink.calls + counters.unknown_type + counters.wrong_length == messages);
    CHECK(reader.consumed() <= input.size());
    [[maybe_unused]] volatile unsigned char keep = sink.folded;
}
