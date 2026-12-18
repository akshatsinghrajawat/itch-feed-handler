#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "build.hpp"
#include "check.hpp"
#include "fixtures.hpp"
#include "stream.hpp"
#include "synthetic.hpp"

namespace {

struct Result {
    std::array<std::uint64_t, 256> by_type;
    itch::Counters counters;
    stream::Outcome outcome;
};

constexpr std::size_t whole = std::numeric_limits<std::size_t>::max();

// piece: how many bytes the source gives per call. chunk: how many the loop asks for.
Result run(const Stream& input, std::size_t piece = whole, std::size_t chunk = 1 << 20) {
    stream::MemorySource source(input, piece);
    stream::TypeCounts types;
    Result r{};
    r.outcome = stream::replay(source, types, r.counters, chunk);
    r.by_type = types.by_type;
    return r;
}

void same(const Result& a, const Result& b) {
    CHECK(a.by_type == b.by_type);
    CHECK(a.counters.truncated_frames == b.counters.truncated_frames);
    CHECK(a.counters.msg_after_end_of_messages == b.counters.msg_after_end_of_messages);
    CHECK(a.counters.wrong_length == b.counters.wrong_length);
    CHECK(a.counters.unknown_type == b.counters.unknown_type);
    CHECK(a.counters.price_above_max == b.counters.price_above_max);
    CHECK(a.counters.unknown_event_code == b.counters.unknown_event_code);
    CHECK(a.outcome.complete == b.outcome.complete);
    CHECK(a.outcome.zero_terminator == b.outcome.zero_terminator);
    CHECK(a.outcome.frames == b.outcome.frames);
    CHECK(a.outcome.bytes == b.outcome.bytes);
}

// the same bytes cut into pieces at every awkward size give the same answer
void any_chunking(const Stream& input) {
    const Result expected = run(input);
    CHECK(expected.outcome.bytes == input.size());
    for (const std::size_t piece : {1u, 2u, 3u, 5u, 7u, 36u, 64u, 1000u, 4096u}) {
        same(run(input, piece), expected);
    }
    for (const std::size_t chunk : {1u, 2u, 3u, 40u}) {
        same(run(input, whole, chunk), expected);
        same(run(input, 5, chunk), expected);
    }
}

Stream all_fixtures() {
    Stream out;
    for (const Bytes* fixture : golden::all) {
        out.push_back(static_cast<std::byte>(fixture->size() >> 8));
        out.push_back(static_cast<std::byte>(fixture->size() & 0xFF));
        out.insert(out.end(), fixture->begin(), fixture->end());
    }
    return out;
}

void pieces() {
    Stream fixtures = all_fixtures();
    end_marker(fixtures);
    any_chunking(fixtures);
    const Result r = run(fixtures);
    CHECK(r.outcome.frames == 23);
    CHECK(r.outcome.complete && r.outcome.zero_terminator);

    any_chunking(synthetic::make_stream({.seed = 4, .churn = 3000, .symbols = 5}));
}

void cut_inside_a_frame() {
    Stream input = all_fixtures();
    input.resize(input.size() - 3);
    any_chunking(input);
    const Result r = run(input, 1);
    CHECK(r.outcome.frames == 22);
    CHECK(r.counters.truncated_frames == 1);
    CHECK(!r.outcome.complete);

    Stream half = all_fixtures();
    half.push_back(std::byte{0});
    CHECK(run(half, 1).counters.truncated_frames == 1);
}

void no_zero_length_marker() {
    Feed feed;
    feed.event('O');
    feed.event('C');
    const Result r = run(feed.out, 1);
    CHECK(r.outcome.complete);
    CHECK(!r.outcome.zero_terminator);
    CHECK(r.counters.truncated_frames == 0);

    Feed unfinished;
    unfinished.event('O');
    CHECK(!run(unfinished.out, 1).outcome.complete);
}

void nothing_after_the_marker() {
    Feed feed;
    feed.event('O');
    Stream input = feed.done();
    const Result plain = run(input);
    input.insert(input.end(), {std::byte{0xFF}, std::byte{0xFF}, std::byte{'Z'}});
    same(run(input, 1), plain);
    CHECK(plain.outcome.complete);
}

void longest_frame() {
    // an unknown type with the biggest length the two bytes can hold
    Stream input{std::byte{0xFF}, std::byte{0xFF}, std::byte{'Z'}};
    input.resize(2 + 65535, std::byte{0x55});
    Feed feed;
    feed.event('O');
    feed.event('C');
    input.insert(input.end(), feed.out.begin(), feed.out.end());
    end_marker(input);

    for (const std::size_t piece : {1u, 4096u}) {
        for (const std::size_t chunk : {1u, 7u, 1u << 20}) {
            const Result r = run(input, piece, chunk);
            CHECK(r.counters.unknown_type == 1);
            CHECK(r.outcome.frames == 3);
            CHECK(r.outcome.complete);
        }
    }
}

void empty_input() {
    const Result r = run({});
    CHECK(r.outcome.frames == 0);
    CHECK(!r.outcome.complete);
    CHECK(r.counters.truncated_frames == 0);
}

}  // namespace

int main() {
    pieces();
    cut_inside_a_frame();
    no_zero_length_marker();
    nothing_after_the_marker();
    longest_frame();
    empty_input();
}
