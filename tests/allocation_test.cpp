#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "allocation_hooks.hpp"
#include "build.hpp"
#include "check.hpp"
#include "itch/counters.hpp"
#include "itch/decode.hpp"
#include "itch/fast_book.hpp"
#include "itch/framing.hpp"
#include "itch/reference_book.hpp"
#include "synthetic.hpp"

namespace {

// allocations made while the stream goes through a book that already exists
template <class Book>
std::uint64_t allocations_during(const Stream& input, Book& book) {
    itch::Counters counters;
    itch::FrameReader reader(input);
    const std::uint64_t before = bench::allocation_count();
    for (;;) {
        const itch::Frame frame = reader.next();
        if (frame.status != itch::FrameStatus::message) break;
        itch::dispatch(frame.message, book, counters);
    }
    return bench::allocation_count() - before;
}

Stream with_breaks() {
    Feed feed;
    feed.directory(1);
    for (std::uint64_t i = 1; i <= 500; ++i) {
        feed.add(1, i, 'B', 100, static_cast<std::uint32_t>(1000 + i));
        feed.execute(1, i, 100, i);
        feed.broken(i);
    }
    return feed.done();
}

constexpr itch::Capacities small{.orders = 1 << 13, .symbols = 128, .matches = 1 << 17};

}  // namespace

int main() {
    // the counter counts, and the plain book shows it on the same input
    const std::uint64_t before = bench::allocation_count();
    // not a new expression, which the compiler is allowed to remove altogether
    ::operator delete(::operator new(4));
    CHECK(bench::allocation_count() == before + 1);

    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
        const Stream input =
            synthetic::make_stream({.seed = seed, .churn = 200'000, .symbols = 64});
        const auto plain = std::make_unique<itch::ReferenceBook<>>();
        CHECK(allocations_during(input, *plain) > 0);
        const auto fast = std::make_unique<itch::FastBook<>>(itch::IgnoreChanges{}, small);
        CHECK(allocations_during(input, *fast) == 0);
        CHECK(fast->live_orders() == plain->live_orders());
    }

    const auto fast = std::make_unique<itch::FastBook<>>(itch::IgnoreChanges{}, small);
    CHECK(allocations_during(with_breaks(), *fast) == 0);
    CHECK(fast->stats(1).breaks.size() == 500);
    std::puts("ok");
}
