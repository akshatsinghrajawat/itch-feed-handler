#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "build.hpp"
#include "check.hpp"
#include "census.hpp"
#include "stream.hpp"
#include "synthetic.hpp"

namespace {

struct Run {
    census::Census census;
    itch::Counters counters;
    stream::Outcome outcome;
};

std::unique_ptr<Run> run(const Stream& input, std::size_t piece = 1 << 20) {
    auto r = std::make_unique<Run>();
    stream::MemorySource source(input, piece);
    r->outcome = stream::replay(source, r->census, r->counters);
    r->census.finish();
    return r;
}

std::uint64_t anomaly(const census::Census& c, std::string_view name) {
    std::uint64_t found = 0;
    bool known = false;
    c.anomalies.visit([&](const char* n, std::uint64_t value) {
        if (name == n) {
            found = value;
            known = true;
        }
    });
    CHECK(known);
    return found;
}

// The listed counters have the listed values and every other one is zero.
void only(const Feed& feed, std::initializer_list<std::pair<std::string_view, std::uint64_t>> want) {
    const auto r = run(feed.done());
    CHECK(r->outcome.complete);
    r->census.anomalies.visit([&](const char* name, std::uint64_t value) {
        std::uint64_t expected = 0;
        for (const auto& [n, v] : want) {
            if (n == name) expected = v;
        }
        if (value != expected) {
            std::fprintf(stderr, "%s is %llu, expected %llu\n", name,
                         static_cast<unsigned long long>(value),
                         static_cast<unsigned long long>(expected));
            CHECK(value == expected);
        }
    });
    CHECK(r->counters.wrong_length == 0 && r->counters.unknown_type == 0);
}

Feed two_symbols() {
    Feed feed;
    feed.directory(1);
    feed.directory(2);
    return feed;
}

void peaks_and_levels() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 11, 'B', 100, 5000);  // same level
    feed.add(1, 12, 'S', 100, 5100);
    feed.add(2, 20, 'B', 100, 7000);
    feed.erase(1, 11);
    feed.add(1, 13, 'B', 100, 4900);  // second bid level
    feed.erase(1, 10);
    feed.erase(1, 13);
    const auto r = run(feed.done());
    const census::Census& c = r->census;

    CHECK(c.peak_live == 4);
    CHECK(c.locates[1].peak_live == 3);
    CHECK(c.locates[2].peak_live == 1);
    CHECK(c.locates[1].peak_levels[0] == 2);  // 5000 and 4900
    CHECK(c.locates[1].peak_levels[1] == 1);
    CHECK(c.locates[1].peak_total_levels == 3);
    CHECK(c.locates[1].price_min == 4900 && c.locates[1].price_max == 5100);
    CHECK(c.locates[2].price_min == 7000 && c.locates[2].price_max == 7000);
    CHECK(c.min_reference == 10 && c.max_reference == 20);
    CHECK(c.distinct_references() == 5);
    CHECK(anomaly(c, "live_orders_at_end") == 2);  // 12 and 20
    CHECK(c.by_type['A'] == 5 && c.by_type['D'] == 3 && c.by_type['R'] == 2);
    CHECK(c.first_timestamp == 1);
    CHECK(c.last_timestamp == feed.clock);
}

void executions() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 300, 5000);
    feed.execute(1, 10, 100, 1);
    feed.cancel(1, 10, 100);
    feed.execute_at_price(1, 10, 100, 2, 'Y');  // the last 100
    only(feed, {});
}

void more_shares_than_left() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.execute(1, 10, 101, 1);
    only(feed, {{"share_underflow", 1}});
}

void unknown_references() {
    Feed feed = two_symbols();
    feed.erase(1, 10);
    feed.execute(1, 11, 1, 1);
    feed.cancel(1, 12, 1);
    feed.replace(1, 13, 14, 100, 5000);
    only(feed, {{"unknown_reference", 4}});
}

void live_reference_added_twice() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.add(1, 10, 'S', 200, 6000);
    const auto r = run(feed.done());
    CHECK(anomaly(r->census, "duplicate_live_reference") == 1);
    CHECK(r->census.peak_live == 1);
    CHECK(r->census.locates[1].peak_levels[1] == 0);  // the first one stays
}

void reference_back_after_delete() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.erase(1, 10);
    feed.add(1, 10, 'B', 100, 5000);
    feed.erase(1, 10);
    only(feed, {{"reference_reused_after_delete", 1}});
}

void replaces() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.replace(1, 10, 11, 50, 5100);
    feed.execute(1, 11, 50, 1);  // the new reference is live under the same locate
    {
        const auto r = run(feed.done());
        CHECK(r->census.peak_live == 1);
        // the old level goes before the new one comes, so there is never a second
        CHECK(r->census.locates[1].peak_total_levels == 1);
        CHECK(r->census.locates[1].price_max == 5100);
        CHECK(anomaly(r->census, "live_orders_at_end") == 0);
    }
    only(feed, {});

    Feed same_ref = two_symbols();
    same_ref.add(1, 10, 'B', 100, 5000);
    same_ref.replace(1, 10, 10, 50, 5100);
    only(same_ref, {{"replace_same_ref", 1}, {"live_orders_at_end", 1}});

    Feed no_shares = two_symbols();
    no_shares.add(1, 10, 'B', 100, 5000);
    no_shares.replace(1, 10, 11, 0, 5100);
    only(no_shares, {{"replace_zero_shares", 1}, {"live_orders_at_end", 1}});

    Feed onto_live = two_symbols();
    onto_live.add(1, 10, 'B', 100, 5000);
    onto_live.add(1, 11, 'B', 100, 5000);
    onto_live.replace(1, 10, 11, 50, 5100);
    only(onto_live, {{"duplicate_live_reference", 1}, {"live_orders_at_end", 2}});
}

void locates() {
    Feed mismatch = two_symbols();
    mismatch.add(1, 10, 'B', 100, 5000);
    mismatch.execute(2, 10, 1, 1);
    only(mismatch, {{"locate_mismatch", 1}, {"live_orders_at_end", 1}});

    Feed early;
    early.directory(1);
    early.add(3, 10, 'B', 100, 5000);
    early.directory(3);
    early.erase(3, 10);
    only(early, {{"book_msg_unknown_locate", 1}, {"r_after_book_msg", 1}});
    {
        const auto r = run(early.done());
        CHECK(r->census.locates[3].has_directory);
    }

    Feed zero = two_symbols();
    zero.add(0, 10, 'B', 100, 5000);
    only(zero, {{"locate_zero_book_msg", 1}, {"live_orders_at_end", 1}});

    Feed counted;
    counted.directory(1);
    counted.add(2, 10, 'B', 100, 5000);  // seen, never described
    const auto r = run(counted.done());
    CHECK(r->census.locates[1].seen && r->census.locates[2].seen && !r->census.locates[3].seen);
}

void orders_that_are_not_taken() {
    Feed feed = two_symbols();
    feed.add(1, 0, 'B', 100, 5000);
    feed.add(1, 10, 'X', 100, 5000);
    feed.add(1, 11, 'B', 0, 5000);
    only(feed, {{"zero_reference", 1}, {"bad_side", 1}, {"add_zero_shares", 1}});
}

void time_going_backwards() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 100, 5000);
    feed.clock = 0;
    feed.erase(1, 10);
    only(feed, {{"non_monotonic_timestamp", 1}});
}

void broken_trades() {
    Feed feed = two_symbols();
    feed.add(1, 10, 'B', 1000, 5000);
    feed.execute(1, 10, 100, 1);                  // E
    feed.execute_at_price(1, 10, 100, 2, 'Y');    // printable C
    feed.execute_at_price(1, 10, 100, 3, 'N');    // non-printable C
    feed.cross(4);
    feed.trade(5);
    feed.cross(6);
    feed.broken(1);
    feed.broken(2);
    feed.broken(5);
    feed.broken(3);
    feed.broken(4);
    feed.broken(6);
    feed.broken(3);
    feed.broken(99);
    only(feed, {{"break_matched_nonprintable_c", 1},
                {"break_matched_q", 2},
                {"break_repeat", 1},
                {"break_unknown_match", 1},
                {"live_orders_at_end", 1}});
}

void odd_executions() {
    Feed twice = two_symbols();
    twice.add(1, 10, 'B', 300, 5000);
    twice.execute(1, 10, 100, 7);
    twice.execute(1, 10, 100, 7);
    only(twice, {{"duplicate_match", 1}, {"live_orders_at_end", 1}});

    Feed flag = two_symbols();
    flag.add(1, 10, 'B', 300, 5000);
    flag.execute_at_price(1, 10, 100, 1, 'Z');
    only(flag, {{"bad_printable", 1}, {"live_orders_at_end", 1}});
}

// the synthetic day against the numbers the stream builder kept
void synthetic_day() {
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        synthetic::Facts facts;
        const synthetic::Options options{.seed = seed, .churn = 30'000, .symbols = 7};
        const Stream day = synthetic::make_stream(options, &facts);
        const auto r = run(day);
        const census::Census& c = r->census;

        CHECK(r->outcome.complete && r->outcome.zero_terminator);
        CHECK(c.peak_live == facts.peak_live);
        for (std::uint16_t locate = 1; locate <= 7; ++locate) {
            CHECK(c.locates[locate].peak_live == facts.peak_live_by_locate[locate]);
            CHECK(c.locates[locate].has_directory);
        }
        c.anomalies.visit([&](const char* name, std::uint64_t value) {
            if (std::string_view(name) == "live_orders_at_end") {
                CHECK(value == facts.final_live);
            } else {
                CHECK(value == 0);
            }
        });
        std::uint64_t total = 0;
        for (const std::uint64_t n : c.by_type) total += n;
        CHECK(total == r->outcome.frames && total == c.messages);
        CHECK(c.by_type['R'] == 7 && c.by_type['S'] == 6);
        CHECK(r->counters.wrong_length == 0 && r->counters.unknown_type == 0);
    }
}

// the text doesn't depend on where the buffers happened to end
void same_text_any_chunking() {
    const Stream day = synthetic::make_stream({.seed = 9, .churn = 4000, .symbols = 5});
    const auto whole = run(day);
    const std::string summary = census::summary(whole->census, whole->counters);
    const std::string table = census::csv(whole->census);
    for (const std::size_t piece : {1u, 3u, 100u}) {
        const auto r = run(day, piece);
        CHECK(census::summary(r->census, r->counters) == summary);
        CHECK(census::csv(r->census) == table);
    }
    CHECK(table.rfind("locate,", 0) == 0);
}

void reference_set() {
    census::ReferenceSet set;
    synthetic::Rng rng(11);
    std::uint64_t first = 0;
    for (std::uint64_t i = 0; i < 300'000; ++i) {
        const std::uint64_t key = rng.next() | 1;
        if (i == 0) first = key;
        CHECK(set.insert(key));
        CHECK(!set.insert(key));
    }
    CHECK(set.size() == 300'000);
    CHECK(!set.insert(first));  // still there after the table grew a few times
    for (std::uint64_t key = 2; key < 200'000; key += 2) set.insert(key);
    CHECK(set.size() == 399'999);
}

}  // namespace

int main() {
    peaks_and_levels();
    executions();
    more_shares_than_left();
    unknown_references();
    live_reference_added_twice();
    reference_back_after_delete();
    replaces();
    locates();
    orders_that_are_not_taken();
    time_going_backwards();
    broken_trades();
    odd_executions();
    synthetic_day();
    same_text_any_chunking();
    reference_set();
}
