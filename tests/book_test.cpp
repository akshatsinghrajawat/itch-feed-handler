#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <tuple>
#include <vector>

#include "build.hpp"
#include "check.hpp"
#include "itch/counters.hpp"
#include "itch/reference_book.hpp"
#include "stream.hpp"

namespace {

using itch::Bbo;
using itch::BookAnomalies;
using itch::Side;

struct Changes {
    std::vector<Bbo>* out;
    void operator()(std::uint16_t, const Bbo& bbo) const { out->push_back(bbo); }
};
using Book = itch::ReferenceBook<Changes>;

struct Run {
    std::vector<Bbo> changes;
    Book book{Changes{&changes}};
};

std::unique_ptr<Run> run(const Feed& feed) {
    auto r = std::make_unique<Run>();
    const Stream input = feed.done();
    stream::MemorySource source(input, 1 << 20);
    itch::Counters counters;
    const auto outcome = stream::replay(source, r->book, counters);
    CHECK(outcome.complete);
    CHECK(counters.wrong_length == 0 && counters.unknown_type == 0);
    return r;
}

Feed one_symbol() {
    Feed feed;
    feed.directory(1);
    return feed;
}

// (price, reference, shares) in priority order
std::vector<std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>> queue(const Book& book,
                                                                           Side side) {
    std::vector<std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>> out;
    book.for_each_order(1, side, [&](std::uint32_t p, std::uint64_t r, std::uint32_t s) {
        out.emplace_back(p, r, s);
    });
    return out;
}

using Queue = std::vector<std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>>;

void add_both_types_and_order_of_levels() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 200, 5100);
    append(feed.out, itch::AddOrderMpid{{feed.at(1), 12, 'B', 300, {}, 5000}, {}});
    feed.add(1, 20, 'S', 400, 5300);
    feed.add(1, 21, 'S', 500, 5200);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::bid) == Queue{{5100, 11, 200}, {5000, 10, 100}, {5000, 12, 300}}));
    CHECK((queue(r->book, Side::ask) == Queue{{5200, 21, 500}, {5300, 20, 400}}));
    CHECK((r->book.bbo(1) == Bbo{5100, 200, 5200, 500}));
    CHECK(r->book.order_count(1) == 5 && r->book.total_shares(1) == 1500);

    std::vector<std::uint64_t> seen;
    r->book.levels(1, Side::bid, 1, [&](std::uint32_t price, std::uint64_t shares,
                                        std::uint64_t orders) { seen = {price, shares, orders}; });
    CHECK((seen == std::vector<std::uint64_t>{5100, 200, 1}));
}

void partial_then_full(char how) {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    const auto reduce = [&](std::uint32_t shares, std::uint64_t match) {
        if (how == 'E') feed.execute(1, 10, shares, match);
        if (how == 'C') feed.execute_at_price(1, 10, shares, match, 'Y');
        if (how == 'X') feed.cancel(1, 10, shares);
    };
    reduce(40, 1);
    const auto part = run(feed);
    CHECK((queue(part->book, Side::bid) == Queue{{5000, 10, 60}}));
    CHECK(part->book.total_shares(1) == 60);

    reduce(60, 2);
    const auto full = run(feed);
    CHECK(full->book.live_orders() == 0);
    CHECK((full->book.bbo(1) == Bbo{}));
    CHECK((full->changes.back() == Bbo{}));
    CHECK(full->changes.size() == 3);
    CHECK(full->book.anomalies().share_underflow == 0);
}

// execute_at_price prints at price 1, far from the order's 5000
void c_takes_shares_from_the_order_price() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 1);
    feed.execute_at_price(1, 10, 30, 1, 'Y');
    const auto r = run(feed);
    CHECK((queue(r->book, Side::bid) == Queue{{5000, 10, 70}, {1, 11, 100}}));
    CHECK(r->book.stats(1).last_price == 1);
}

void delete_removes_only_that_order() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'S', 100, 5000);
    feed.add(1, 11, 'S', 100, 5000);
    feed.erase(1, 10);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::ask) == Queue{{5000, 11, 100}}));
    CHECK((r->book.bbo(1) == Bbo{0, 0, 5000, 100}));
}

void a_change_behind_the_best_is_silent() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 4900);
    feed.cancel(1, 11, 10);
    feed.erase(1, 11);
    const auto r = run(feed);
    CHECK(r->changes.size() == 1);
}

void replace_with_a_new_price() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'S', 100, 5000);
    feed.add(1, 11, 'S', 100, 5100);
    feed.replace(1, 10, 12, 300, 5100);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::ask) == Queue{{5100, 11, 100}, {5100, 12, 300}}));
    CHECK((r->changes.back() == Bbo{0, 0, 5100, 400}));
    CHECK(r->changes.size() == 2);
}

// The level empties and refills inside one message. One callback, never an empty book in between.
void replace_of_the_only_order_at_the_best() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.replace(1, 10, 11, 200, 5000);
    const auto r = run(feed);
    CHECK(r->changes.size() == 2);
    CHECK((r->changes.back() == Bbo{5000, 200, 0, 0}));

    // same size and price: the order changed but nothing a subscriber can see did
    feed.replace(1, 11, 12, 200, 5000);
    CHECK(run(feed)->changes.size() == 2);
}

void replace_that_is_refused(std::uint64_t from, std::uint64_t to, std::uint32_t shares,
                             std::uint64_t BookAnomalies::*counter) {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 4900);
    feed.replace(1, from, to, shares, 5050);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::bid) == Queue{{5000, 10, 100}, {4900, 11, 100}}));
    CHECK(r->changes.size() == 1);
    CHECK(r->book.anomalies().*counter == 1);
}

void adds_that_are_refused() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 10, 'B', 999, 6000);
    feed.add(1, 0, 'B', 100, 5000);
    feed.add(1, 11, 'X', 100, 5000);
    feed.add(1, 12, 'B', 0, 5000);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::bid) == Queue{{5000, 10, 100}}));
    const BookAnomalies& a = r->book.anomalies();
    CHECK(a.duplicate_live_reference == 1 && a.zero_reference == 1);
    CHECK(a.bad_side == 1 && a.add_zero_shares == 1);
}

void unknown_underflow_and_wrong_locate() {
    Feed feed = one_symbol();
    feed.directory(2);
    feed.add(1, 10, 'B', 100, 5000);
    feed.erase(1, 99);
    feed.cancel(2, 10, 500);  // locate 2, but the order is on 1
    const auto r = run(feed);
    const BookAnomalies& a = r->book.anomalies();
    CHECK(a.unknown_reference == 1 && a.share_underflow == 1 && a.locate_mismatch == 1);
    CHECK(r->book.live_orders() == 0);
    CHECK(r->book.total_shares(1) == 0);
}

void directory_and_locate_rules() {
    Feed feed;
    feed.add(3, 10, 'B', 100, 5000);  // before its R
    feed.add(0, 11, 'B', 100, 5000);
    feed.directory(3);
    feed.add(3, 12, 'B', 100, 5000);
    const auto r = run(feed);
    const BookAnomalies& a = r->book.anomalies();
    CHECK(a.book_msg_unknown_locate == 1 && a.r_after_book_msg == 1);
    CHECK(a.locate_zero_book_msg == 1);
    CHECK(r->book.order_count(3) == 2 && r->book.order_count(0) == 1);
}

void head_of_queue() {
    Feed feed = one_symbol();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 5000);
    feed.execute(1, 11, 10, 1);  // second in line
    feed.execute(1, 10, 10, 2);
    const auto r = run(feed);
    CHECK(r->book.anomalies().head_of_queue_miss == 1);
    CHECK(r->book.stats(1).head_of_queue_hits == 1);
}

// an add can come after one with a higher reference, and it still stands ahead of it
void queue_is_in_reference_order() {
    Feed feed = one_symbol();
    feed.add(1, 20, 'B', 100, 5000);
    feed.add(1, 30, 'B', 100, 5000);
    feed.add(1, 10, 'B', 100, 5000);  // to the front
    feed.add(1, 25, 'B', 100, 5000);  // to the middle
    feed.execute(1, 10, 100, 1);
    feed.replace(1, 30, 22, 100, 5000);
    const auto r = run(feed);
    CHECK((queue(r->book, Side::bid) == Queue{{5000, 20, 100}, {5000, 22, 100}, {5000, 25, 100}}));
    CHECK(r->book.anomalies().head_of_queue_miss == 0);
}

void crossed_only_counts_while_trading_in_market_hours() {
    const auto crossed = [](char state, bool open, bool closed) {
        Feed feed = one_symbol();
        append(feed.out, itch::TradingAction{feed.at(1), {}, state, ' ', {}});
        if (open) feed.event('Q');
        if (closed) feed.event('M');
        feed.add(1, 10, 'B', 100, 5000);
        feed.add(1, 11, 'S', 100, 5000);
        return run(feed)->book.anomalies().crossed_in_market_hours;
    };
    CHECK(crossed('T', true, false) == 1);
    CHECK(crossed('H', true, false) == 0);
    CHECK(crossed('T', false, false) == 0);
    CHECK(crossed('T', true, true) == 0);
}

}  // namespace

int main() {
    add_both_types_and_order_of_levels();
    partial_then_full('E');
    partial_then_full('C');
    partial_then_full('X');
    c_takes_shares_from_the_order_price();
    delete_removes_only_that_order();
    a_change_behind_the_best_is_silent();
    replace_with_a_new_price();
    replace_of_the_only_order_at_the_best();
    replace_that_is_refused(10, 12, 0, &BookAnomalies::replace_zero_shares);
    replace_that_is_refused(10, 11, 50, &BookAnomalies::duplicate_live_reference);
    replace_that_is_refused(10, 10, 50, &BookAnomalies::replace_same_ref);
    replace_that_is_refused(99, 12, 50, &BookAnomalies::unknown_reference);
    replace_that_is_refused(10, 0, 50, &BookAnomalies::zero_reference);
    adds_that_are_refused();
    unknown_underflow_and_wrong_locate();
    directory_and_locate_rules();
    head_of_queue();
    queue_is_in_reference_order();
    crossed_only_counts_while_trading_in_market_hours();
    std::puts("ok");
}
