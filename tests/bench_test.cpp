#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <vector>

#include "build.hpp"
#include "check.hpp"
#include "histogram.hpp"
#include "stream.hpp"
#include "synthetic.hpp"
#include "window.hpp"
#include "workload.hpp"

namespace {

void histogram_against_sorted_samples() {
    synthetic::Rng rng(9);
    bench::Histogram h;
    std::vector<std::uint64_t> all;
    for (int i = 0; i < 100'000; ++i) {
        const std::uint64_t v = rng.below(1u << (1 + rng.below(30)));
        h.record(v);
        all.push_back(v);
    }
    std::sort(all.begin(), all.end());
    for (const double p : {0.0, 50.0, 99.0, 99.9, 99.99, 100.0}) {
        const std::size_t rank = static_cast<std::size_t>(p / 100.0 * 100'000 + 0.999999);
        const std::uint64_t exact = all[rank == 0 ? 0 : rank - 1];
        const std::uint64_t got = h.percentile(p);
        CHECK(got >= exact && got <= exact + exact / 32);
    }
    CHECK(h.count() == 100'000 && h.max() == all.back());
}

void histogram_extremes() {
    bench::Histogram h;
    CHECK(h.percentile(50) == 0);
    h.record(63);
    CHECK(h.percentile(100) == 63);
    h.record(~0ull);
    CHECK(h.percentile(100) == ~0ull);
}

struct Parts {
    Stream prefix;
    Stream window;
    bench::CutResult result;
};

Parts split(const Stream& day, const bench::Cut& at, std::size_t piece = 1 << 20) {
    Parts out;
    stream::MemorySource source(day, piece);
    const auto into = [](Stream& to) {
        return [&to](std::span<const std::byte> f) { bench::keep(to, f); };
    };
    out.result = bench::cut(source, at, into(out.prefix), into(out.window));
    return out;
}

void cut_at_the_edges() {
    Feed feed;
    for (std::uint64_t t : {99u, 100u, 199u, 200u, 201u}) {
        feed.clock = t - 1;
        feed.add(1, t, 'B', 1, 1);
    }
    const bench::Cut at{.start = 100, .end = 200};
    for (const std::size_t piece : {std::size_t{1}, std::size_t{7}, std::size_t{1} << 20}) {
        const Parts p = split(feed.done(), at, piece);
        CHECK(p.result.prefix_messages == 1 && p.result.window_messages == 2);
        CHECK(p.result.first_timestamp == 100 && p.result.last_timestamp == 199);
        CHECK(!p.result.filled);
        CHECK(p.prefix.size() == 38 && p.window.size() == 76);
    }
    // room for one frame and a half
    const Parts small = split(feed.done(), {.start = 100, .end = 200, .max_window = 57});
    CHECK(small.result.filled && small.result.window_messages == 1 && small.window.size() == 38);
}

void one_symbol_only() {
    Feed feed;
    feed.event('O');
    feed.add(1, 10, 'B', 1, 1);
    feed.add(2, 20, 'B', 1, 1);
    feed.erase(1, 10);
    const Stream one = bench::only_locate(feed.out, 1);
    std::uint64_t types = 0;
    bench::each_message(one, [&](auto m) { types = types * 256 + std::to_integer<unsigned>(m[0]); });
    CHECK(types == ('S' * 65536ull + 'A' * 256 + 'D'));
}

void the_next_message_is_the_next_one() {
    Feed feed;
    feed.event('O');
    feed.add(1, 10, 'B', 1, 1);
    feed.erase(1, 10);
    std::vector<char> now;
    std::vector<char> next;
    CHECK(bench::each_message_and_next(feed.done(), [&](auto m, auto n) {
              now.push_back(static_cast<char>(m[0]));
              next.push_back(n.empty() ? '.' : static_cast<char>(n[0]));
          }) == now.size());
    CHECK(now.size() >= 3 && next.back() == '.');
    CHECK(std::equal(now.begin() + 1, now.end(), next.begin()));
}

void runs_agree_with_the_reference_run() {
    const Stream day = synthetic::make_stream({.seed = 2, .churn = 50'000, .symbols = 8});
    const Parts p = split(day, {.start = 34'200ull * 1'000'000'000 + 10'000'000});
    CHECK(p.result.prefix_messages > 1000 && p.result.window_messages > 1000);

    const bench::Round r = bench::throughput<bench::PlainBuild>(p.prefix, p.window);
    CHECK(r.messages == p.result.window_messages && r.unknown_in_window == 0 && r.ticks > 0);

    // without the prefix the window meets orders it never saw
    const bench::Round bare = bench::throughput<bench::PlainBuild>({}, p.window);
    CHECK(bare.unknown_in_window > 0);

    // the same state as one pass over the whole day, up to where the cut stopped
    bench::PlainBuild whole;
    itch::Counters counters;
    stream::MemorySource source(day, day.size());
    stream::replay(source, whole, counters);
    CHECK(r.checksum == whole.checksum());

    // a timed loop that did nothing would leave the book as the prefix built it
    CHECK(bench::throughput<bench::PlainBuild>(p.prefix, {}).checksum != r.checksum);

    // a loop that stops one message early is caught
    Stream shorter = p.window;
    shorter.resize(shorter.size() * 9 / 10);
    CHECK(bench::throughput<bench::PlainBuild>(p.prefix, shorter).checksum != r.checksum);

    const auto by_type = std::make_unique<bench::ByType>();
    const bench::Round timed = bench::latency<bench::PlainBuild>(p.prefix, p.window, *by_type);
    CHECK(timed.checksum == r.checksum);
    std::uint64_t samples = 0;
    for (const auto& h : *by_type) samples += h.count();
    CHECK(samples == r.messages);

    const bench::Round fast = bench::throughput<bench::FastBuild>(p.prefix, p.window);
    CHECK(fast.checksum == r.checksum && fast.messages == r.messages);
    const bench::Round early = bench::throughput<bench::FastBuild, true>(p.prefix, p.window);
    CHECK(early.checksum == r.checksum && early.messages == r.messages);
    const auto early_by_type = std::make_unique<bench::ByType>();
    CHECK((bench::latency<bench::FastBuild, true>(p.prefix, p.window, *early_by_type).checksum ==
           r.checksum));

    const bench::Round decode = bench::throughput<bench::DecodeOnly>(p.prefix, p.window);
    CHECK(decode.checksum != 0 && decode.messages == r.messages);
    CHECK(bench::throughput<bench::DecodeOnly>(p.prefix, shorter).checksum != decode.checksum);
}

}  // namespace

int main() {
    histogram_against_sorted_samples();
    histogram_extremes();
    cut_at_the_edges();
    one_symbol_only();
    the_next_message_is_the_next_one();
    runs_agree_with_the_reference_run();
    std::puts("ok");
}
