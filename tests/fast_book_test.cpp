#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "build.hpp"
#include "check.hpp"
#include "differential.hpp"
#include "itch/fast_book.hpp"
#include "itch/reference_book.hpp"
#include "stream.hpp"
#include "synthetic.hpp"

namespace {

constexpr itch::Capacities small{.orders = 1 << 13, .symbols = 128, .matches = 1 << 16};

template <class OnChange>
struct SmallFast : itch::FastBook<OnChange> {
    explicit SmallFast(OnChange on_change) : itch::FastBook<OnChange>(on_change, small) {}
};

template <class OnChange>
struct SmallMap : itch::MapFastBook<OnChange> {
    explicit SmallMap(OnChange on_change) : itch::MapFastBook<OnChange>(on_change, small) {}
};


template <template <class> class Fast>
void agree_with(const Stream& input, std::uint64_t hash_every) {
    using Harness = differential::Harness<itch::ReferenceBook, Fast>;
    const auto harness = std::make_unique<Harness>(hash_every);
    stream::MemorySource source(input, 1 << 20);
    itch::Counters counters;
    CHECK(stream::replay(source, *harness, counters).complete);
    harness->finish();
    if (!harness->agreed()) std::fputs(harness->failure().c_str(), stderr);
    CHECK(harness->agreed());
}

void agree(const Stream& input, std::uint64_t hash_every) {
    agree_with<SmallFast>(input, hash_every);
    agree_with<SmallMap>(input, hash_every);
}

// Few references and prices, wrong locates, zero shares, trading states, market hours.
Stream dirty_day(std::uint64_t seed) {
    synthetic::Rng rng(seed);
    Feed feed;
    feed.directory(1);
    feed.directory(2);
    for (int i = 0; i < 20'000; ++i) {
        const auto locate = static_cast<std::uint16_t>(rng.below(4));
        const std::uint64_t reference = rng.below(40);
        const std::uint64_t other = rng.below(40);
        const std::uint32_t shares = rng.below(5) * 100;
        const std::uint32_t price = 1000 + rng.below(6) * 100;
        const std::uint64_t match = rng.below(3000);
        switch (rng.below(13)) {
            case 0:
            case 1:
            case 2: feed.add(locate, reference, "BBSSX"[rng.below(5)], shares, price); break;
            case 3: feed.execute(locate, reference, shares, match); break;
            case 4:
                feed.execute_at_price(locate, reference, shares, match, "YN?"[rng.below(3)]);
                break;
            case 5: feed.cancel(locate, reference, shares); break;
            case 6: feed.erase(locate, reference); break;
            case 7: feed.replace(locate, reference, other, shares, price); break;
            case 8: feed.trade(match); break;
            case 9: feed.cross(match); break;
            case 10: feed.broken(match); break;
            case 11:
                if (rng.below(2) == 0) {
                    feed.event(rng.below(2) == 0 ? 'Q' : 'M');
                } else {
                    append(feed.out, itch::TradingAction{feed.at(locate), {},
                                                         rng.below(2) == 0 ? 'T' : 'H', ' ', {}});
                }
                break;
            default:
                if (rng.below(20) == 0) feed.directory(locate);
        }
    }
    return feed.done();
}

void late_add_takes_its_place() {
    const auto book = std::make_unique<itch::FastBook<>>(itch::IgnoreChanges{}, small);
    for (const std::uint64_t reference : {20u, 30u, 10u, 25u}) {
        book->on(itch::AddOrder{{1, 0, 1}, reference, 'S', 100, {}, 1000});
    }
    std::vector<std::uint64_t> queue;
    book->for_each_order(1, itch::Side::ask,
                         [&](std::uint32_t, std::uint64_t reference, std::uint32_t) {
                             queue.push_back(reference);
                         });
    CHECK((queue == std::vector<std::uint64_t>{10, 20, 25, 30}));
}

template <class Call>
std::string limit_hit(Call&& call) {
    try {
        call();
    } catch (const itch::CapacityError& e) {
        return e.what();
    }
    return {};
}

void limits_are_named() {
    const auto book = std::make_unique<itch::FastBook<>>(
        itch::IgnoreChanges{}, itch::Capacities{.orders = 2, .symbols = 1, .matches = 16});
    const auto add = [&](std::uint16_t locate, std::uint64_t reference) {
        book->on(itch::AddOrder{{locate, 0, 1}, reference, 'B', 100, {}, 1000});
    };
    add(1, 1);
    add(1, 2);
    CHECK(limit_hit([&] { add(1, 3); }) == "capacity reached: order pool");
    CHECK(limit_hit([&] { add(2, 4); }) == "capacity reached: symbols");
    CHECK(limit_hit([&] {
              for (std::uint64_t m = 1; m < 1'000'000; ++m) {
                  book->on(itch::Trade{{1, 0, 1}, 0, 'B', 1, {}, 1, m});
              }
          }) == "capacity reached: match records");
}

// as many levels as orders: the node memory has to last that far
void every_order_on_its_own_level() {
    constexpr std::uint32_t n = 1 << 16;
    const auto book = std::make_unique<itch::FastBook<>>(
        itch::IgnoreChanges{}, itch::Capacities{.orders = n, .symbols = 16, .matches = 16});
    for (int round = 0; round < 3; ++round) {
        for (std::uint32_t i = 1; i <= n; ++i) {
            const auto locate = static_cast<std::uint16_t>(1 + i % 8);
            book->on(itch::AddOrder{{locate, 0, 1}, i, i % 2 == 0 ? 'B' : 'S', 100, {}, i});
        }
        CHECK(book->live_orders() == n);
        for (std::uint32_t i = 1; i <= n; ++i) {
            const auto locate = static_cast<std::uint16_t>(1 + i % 8);
            book->on(itch::OrderDelete{{locate, 0, 1}, i});
        }
        CHECK(book->live_orders() == 0);
    }
}

}  // namespace

int main() {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        agree(synthetic::make_stream({.seed = seed, .churn = 100'000, .symbols = 16}), 10'000);
        agree(dirty_day(seed), 500);
    }
    late_add_takes_its_place();
    limits_are_named();
    every_order_on_its_own_level();
    std::puts("ok");
}
