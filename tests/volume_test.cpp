#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "build.hpp"
#include "check.hpp"
#include "itch/counters.hpp"
#include "itch/reference_book.hpp"
#include "stream.hpp"

namespace {

using Book = itch::ReferenceBook<>;
using itch::Execution;

std::unique_ptr<Book> run(const Feed& feed) {
    auto book = std::make_unique<Book>();
    const Stream input = feed.done();
    stream::MemorySource source(input, 1 << 20);
    itch::Counters counters;
    CHECK(stream::replay(source, *book, counters).complete);
    return book;
}

// one resting order of 1000 shares at 5000 to execute against
Feed resting() {
    Feed feed;
    feed.directory(1);
    feed.add(1, 10, 'B', 1000, 5000);
    return feed;
}

void expect(const Feed& feed, std::uint64_t shares, std::uint64_t trades,
            const itch::VolumeAnomalies& anomalies = {}) {
    const auto book = run(feed);
    CHECK(book->stats(1).shares == shares);
    CHECK(book->stats(1).trades == trades);
    CHECK(book->volume_anomalies() == anomalies);
}

void what_is_counted() {
    Feed e = resting();
    e.execute(1, 10, 100, 7);
    expect(e, 100, 1);
    CHECK(run(e)->stats(1).last_price == 5000);

    Feed printable = resting();
    printable.execute_at_price(1, 10, 100, 7, 'Y');
    expect(printable, 100, 1);

    Feed hidden = resting();
    hidden.execute_at_price(1, 10, 100, 7, 'N');
    expect(hidden, 0, 0);
    CHECK(run(hidden)->stats(1).last_price == 0);

    Feed p = resting();
    p.trade(7);
    expect(p, 100, 1);

    Feed q = resting();
    q.cross(7);
    expect(q, 100, 1);

    Feed empty_cross = resting();
    empty_cross.trade(6);
    append(empty_cross.out, itch::CrossTrade{empty_cross.at(1), 0, {}, 0, 7, 'O'});
    expect(empty_cross, 100, 2);
    CHECK(run(empty_cross)->stats(1).last_price == 1);
}

void a_cross_can_pass_32_bits() {
    Feed feed = resting();
    append(feed.out, itch::CrossTrade{feed.at(1), 5'000'000'000ull, {}, 1, 7, 'O'});
    expect(feed, 5'000'000'000ull, 1);
}

void broken(Feed feed, Execution kind, const itch::VolumeAnomalies& anomalies = {}) {
    feed.broken(7);
    expect(feed, 0, 0, anomalies);
    const auto book = run(feed);
    CHECK(book->stats(1).breaks.size() == 1);
    CHECK(book->stats(1).breaks[0].match_number == 7);
    CHECK(book->stats(1).breaks[0].kind == kind);
}

void breaks() {
    Feed e = resting();
    e.execute(1, 10, 100, 7);
    broken(e, Execution::order);

    Feed c = resting();
    c.execute_at_price(1, 10, 100, 7, 'Y');
    broken(c, Execution::printable_with_price);

    Feed hidden = resting();
    hidden.execute_at_price(1, 10, 100, 7, 'N');
    broken(hidden, Execution::non_printable_with_price, {.break_matched_nonprintable_c = 1});

    Feed p = resting();
    p.trade(7);
    broken(p, Execution::trade);

    Feed q = resting();
    q.cross(7);
    broken(q, Execution::cross, {.break_matched_q = 1});

    Feed unknown = resting();
    unknown.execute(1, 10, 100, 7);
    unknown.broken(8);
    expect(unknown, 100, 1, {.break_unknown_match = 1});

    Feed twice = resting();
    twice.execute(1, 10, 100, 6);
    twice.execute(1, 10, 100, 7);
    twice.broken(7);
    twice.broken(7);
    expect(twice, 100, 1, {.break_repeat = 1});
}

// The sample day does this: a number first on a non-printable C, then on the print that counts.
void a_number_used_again_by_a_counted_print() {
    Feed feed = resting();
    feed.execute_at_price(1, 10, 100, 7, 'N');
    feed.trade(7);
    expect(feed, 100, 1, {.duplicate_match = 1});
    broken(feed, Execution::trade, {.duplicate_match = 1});
}

}  // namespace

int main() {
    what_is_counted();
    a_cross_can_pass_32_bits();
    breaks();
    a_number_used_again_by_a_counted_print();
    std::puts("ok");
}
