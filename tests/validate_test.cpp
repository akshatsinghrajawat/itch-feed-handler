#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "build.hpp"
#include "check.hpp"
#include "itch/counters.hpp"
#include "stream.hpp"
#include "synthetic.hpp"
#include "validate.hpp"

namespace {

std::unique_ptr<validate::Validator> run(const Stream& input, validate::Options options = {}) {
    auto v = std::make_unique<validate::Validator>(std::move(options));
    stream::MemorySource source(input, 1 << 20);
    itch::Counters counters;
    CHECK(stream::replay(source, *v, counters).complete);
    v->finish();
    return v;
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void executions_at_and_behind_the_best() {
    Feed feed;
    feed.directory(1);
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 4900);
    feed.add(1, 20, 'S', 100, 5100);
    feed.add(1, 21, 'S', 100, 5200);
    feed.execute(1, 10, 10, 1);                    // best bid
    feed.execute(1, 11, 10, 2);                    // behind it
    feed.execute(1, 20, 10, 3);                    // best ask
    feed.execute_at_price(1, 21, 10, 4, 'Y');      // behind it
    feed.execute_at_price(1, 10, 10, 5, 'Y');      // best bid
    feed.execute(1, 99, 10, 6);                    // unknown, in neither count
    const auto v = run(feed.done());
    CHECK(v->touch_e().at_best == 2 && v->touch_e().behind == 1);
    CHECK(v->touch_c().at_best == 1 && v->touch_c().behind == 1);
    const std::string samples = v->samples();
    CHECK(contains(samples, "reference 11 match 2 bid price 4900 best 5000 ahead 0\n"));
    CHECK(contains(samples, "reference 21 match 4 ask price 5200 best 5100 ahead 0\n"));
    CHECK(contains(samples, "unknown_reference: message 11 type E"));
}

// the order that jumped the queue is filled and gone by the time the miss is seen
void a_queue_miss_is_described_as_it_was() {
    Feed feed;
    feed.directory(1);
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 5000);
    feed.add(1, 12, 'B', 100, 5000);
    feed.execute(1, 12, 100, 1);
    const auto v = run(feed.done());
    CHECK(contains(v->samples(), "reference 12 match 1 bid price 5000 best 5000 ahead 2\n"));
}

void snapshots_are_taken_after_everything_stamped_at_that_time() {
    Feed feed;
    feed.directory(1);  // named ZVZZT by the builder
    feed.clock = 99;
    feed.add(1, 10, 'B', 100, 5000);  // at 100
    feed.add(1, 20, 'S', 300, 5100);  // at 101
    feed.clock = 199;
    feed.add(1, 11, 'B', 200, 5050);  // at 200
    feed.clock = 300;
    feed.erase(1, 10);  // at 301
    const auto v = run(feed.done(), {.symbols = {"ZVZZT"}, .first = 100, .last = 300, .step = 100});
    const std::string csv = v->snapshots();
    CHECK(contains(csv, "\n100,ZVZZT,1,5000,100,0,0\n"));
    CHECK(contains(csv, "\n100,ZVZZT,2,0,0,0,0\n"));
    CHECK(contains(csv, "\n200,ZVZZT,1,5050,200,5100,300\n"));
    CHECK(contains(csv, "\n200,ZVZZT,2,5000,100,0,0\n"));
    CHECK(contains(csv, "\n300,ZVZZT,2,5000,100,0,0\n"));
    CHECK(v->missing().empty());
}

void a_day_that_stops_early_takes_no_later_snapshots() {
    Feed feed;
    feed.directory(1);
    feed.clock = 149;
    feed.add(1, 10, 'B', 100, 5000);
    const auto v = run(feed.done(), {.symbols = {"ZVZZT", "NOPE"}, .first = 100, .last = 300,
                                     .step = 100});
    CHECK(contains(v->snapshots(), "\n100,ZVZZT,1,0,0,0,0\n"));
    CHECK(!contains(v->snapshots(), "\n200,"));
    CHECK(v->missing().size() == 1 && v->missing()[0] == "NOPE");
}

void totals_agree_with_the_book() {
    const Stream input = synthetic::make_stream({.seed = 4, .churn = 50'000, .symbols = 8});
    const auto v = run(input);
    const auto& a = v->book().anomalies();
    CHECK(v->touch_e().behind > 0 && v->touch_e().at_best > 0);
    CHECK(a.head_of_queue_miss > 0 && a.unknown_reference == 0);
    const std::string text = v->summary({});
    CHECK(contains(text, "e_behind_best_price: " + std::to_string(v->touch_e().behind) + '\n'));
    CHECK(contains(text, "live_orders_at_end: " + std::to_string(v->book().live_orders()) + '\n'));
    CHECK(contains(text, "non_monotonic_timestamp: 0\n"));
}

}  // namespace

int main() {
    executions_at_and_behind_the_best();
    a_queue_miss_is_described_as_it_was();
    snapshots_are_taken_after_everything_stamped_at_that_time();
    a_day_that_stops_early_takes_no_later_snapshots();
    totals_agree_with_the_book();
    std::puts("ok");
}
