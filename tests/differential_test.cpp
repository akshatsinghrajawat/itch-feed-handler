#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "build.hpp"
#include "census.hpp"
#include "check.hpp"
#include "differential.hpp"
#include "itch/counters.hpp"
#include "itch/reference_book.hpp"
#include "stream.hpp"
#include "synthetic.hpp"

namespace {

using itch::ReferenceBook;
using itch::Side;

template <class Handler>
void replay(const Stream& input, Handler& handler) {
    stream::MemorySource source(input, 1 << 20);
    itch::Counters counters;
    CHECK(stream::replay(source, handler, counters).complete);
}

// The generator keeps its own list of live orders. References only go up, so at one price the
// queue must be in reference order.
void synthetic_day_matches_the_generator(std::uint64_t seed) {
    synthetic::Facts facts;
    const Stream input =
        synthetic::make_stream({.seed = seed, .churn = 100'000, .symbols = 16}, &facts);
    auto book = std::make_unique<ReferenceBook<>>();
    replay(input, *book);

    CHECK(book->live_orders() == facts.final_live);
    auto expected = facts.open_orders;
    std::sort(expected.begin(), expected.end(), [](const auto& a, const auto& b) {
        const auto key = [](const synthetic::Order& o) {
            // best price first: highest for bids, lowest for asks
            const std::int64_t rank = o.side == 'B' ? -std::int64_t{o.price} : o.price;
            return std::tuple(o.locate, o.side != 'B', rank, o.reference);
        };
        return key(a) < key(b);
    });
    std::size_t next = 0;
    for (std::uint16_t locate = 1; locate <= 16; ++locate) {
        for (const Side side : {Side::bid, Side::ask}) {
            book->for_each_order(locate, side, [&](std::uint32_t price, std::uint64_t reference,
                                                   std::uint32_t shares) {
                CHECK(next < expected.size());
                const synthetic::Order& o = expected[next++];
                CHECK(o.locate == locate && o.side == (side == Side::bid ? 'B' : 'S'));
                CHECK(o.price == price && o.reference == reference && o.shares == shares);
            });
        }
    }
    CHECK(next == expected.size());

    auto a = book->anomalies();
    CHECK(a.head_of_queue_miss > 0);  // the generator executes any order, not the first
    a.head_of_queue_miss = 0;
    CHECK(a == itch::BookAnomalies{});
    CHECK(book->volume_anomalies() == itch::VolumeAnomalies{});
}

// Nonsense on purpose: few references, few match numbers, wrong locates, zero shares.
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
        switch (rng.below(12)) {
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
            default:
                if (rng.below(20) == 0) feed.directory(locate);
        }
    }
    return feed.done();
}

// The census counts the same things with its own code and no book.
void book_counts_match_the_census(std::uint64_t seed) {
    const Stream input = dirty_day(seed);
    auto book = std::make_unique<ReferenceBook<>>();
    auto census = std::make_unique<census::Census>();
    replay(input, *book);
    replay(input, *census);
    census->finish();

    const auto& b = book->anomalies();
    const auto& v = book->volume_anomalies();
    const auto& c = census->anomalies;
    CHECK(b.book_msg_unknown_locate == c.book_msg_unknown_locate);
    CHECK(b.r_after_book_msg == c.r_after_book_msg);
    CHECK(b.locate_zero_book_msg == c.locate_zero_book_msg);
    CHECK(b.duplicate_live_reference == c.duplicate_live_reference);
    CHECK(b.unknown_reference == c.unknown_reference);
    CHECK(b.share_underflow == c.share_underflow);
    CHECK(b.replace_same_ref == c.replace_same_ref);
    CHECK(b.replace_zero_shares == c.replace_zero_shares);
    CHECK(b.locate_mismatch == c.locate_mismatch);
    CHECK(b.zero_reference == c.zero_reference);
    CHECK(b.add_zero_shares == c.add_zero_shares);
    CHECK(b.bad_side == c.bad_side);
    CHECK(b.bad_printable == c.bad_printable);
    CHECK(v.duplicate_match == c.duplicate_match);
    CHECK(v.break_unknown_match == c.break_unknown_match);
    CHECK(v.break_matched_q == c.break_matched_q);
    CHECK(v.break_matched_nonprintable_c == c.break_matched_nonprintable_c);
    CHECK(v.break_repeat == c.break_repeat);
    CHECK(book->live_orders() == c.live_orders_at_end);
}

template <template <class> class Other>
std::unique_ptr<differential::Harness<ReferenceBook, Other>> compare(const Stream& input,
                                                                     std::uint64_t hash_every) {
    auto harness = std::make_unique<differential::Harness<ReferenceBook, Other>>(hash_every);
    replay(input, *harness);
    harness->finish();
    return harness;
}

// Books that are wrong on purpose, to show the harness notices.

template <class OnChange>
struct ForgetsOneDelete : ReferenceBook<OnChange> {
    using ReferenceBook<OnChange>::ReferenceBook;
    using ReferenceBook<OnChange>::on;
    int deletes = 0;
    void on(const itch::OrderDelete& m) {
        if (++deletes != 100) ReferenceBook<OnChange>::on(m);
    }
};

// right totals, queue read backwards
template <class OnChange>
struct BackwardsQueue : ReferenceBook<OnChange> {
    using ReferenceBook<OnChange>::ReferenceBook;

    template <class Visitor>
    void for_each_order(std::uint16_t locate, Side side, Visitor&& f) const {
        std::vector<std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>> all;
        ReferenceBook<OnChange>::for_each_order(
            locate, side, [&](std::uint32_t p, std::uint64_t r, std::uint32_t s) {
                all.emplace_back(p, r, s);
            });
        for (auto it = all.rbegin(); it != all.rend(); ++it) {
            std::apply(f, *it);
        }
    }
};

template <class OnChange>
struct NeverSaysAnything : ReferenceBook<itch::IgnoreChanges> {
    explicit NeverSaysAnything(OnChange) {}
};

void harness() {
    const Stream input = synthetic::make_stream({.seed = 2, .churn = 20'000, .symbols = 4});

    const auto same = compare<ReferenceBook>(input, 5000);
    CHECK(same->agreed() && same->messages() > 20'000);

    const auto lost = compare<ForgetsOneDelete>(input, 1'000'000);
    CHECK(!lost->agreed());
    CHECK(lost->failure().find(" D ") != std::string::npos);
    // the header, the column names and twenty messages
    CHECK(std::count(lost->failure().begin(), lost->failure().end(), '\n') == 22);

    const auto order = compare<BackwardsQueue>(input, 1000);
    CHECK(order->failure().starts_with("full book state differs after message 1000\n"));

    const auto silent = compare<NeverSaysAnything>(input, 1'000'000);
    CHECK(silent->failure().starts_with("change callbacks differ"));
}

}  // namespace

int main() {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) synthetic_day_matches_the_generator(seed);
    for (std::uint64_t seed = 1; seed <= 10; ++seed) book_counts_match_the_census(seed);
    harness();
    std::puts("ok");
}
