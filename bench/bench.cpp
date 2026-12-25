// bench <w1|w2|w3|w4> --cpu N [--prefix file --window file] [--locate N] [--rounds N] [--out file]
// w1 decodes the window, w2 also builds every book, w3 does w2 for the one symbol at --locate,
// w4 is w2 on the synthetic stream and needs no files. --book picks plain (default), fast, or fast-map for the
// fast book on std::map price levels. --prefetch on, for the two fast books, looks one message ahead.
// prefix and window come from cut_window.
// Exits with 1 if a round's checksum is wrong or the window met an unknown order.

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "allocation_hooks.hpp"
#include "environment.hpp"
#include "stream.hpp"
#include "synthetic.hpp"
#include "window.hpp"
#include "workload.hpp"

namespace {

using Frames = std::vector<std::byte>;

struct Arguments {
    std::string workload;
    std::string prefix;
    std::string window;
    std::string out;
    std::string book = "plain";
    std::string prefetch = "off";
    int cpu = -1;
    int locate = -1;
    int rounds = 3;
};

int usage() {
    std::fprintf(stderr,
                 "usage: bench <w1|w2|w3|w4> --cpu N [--prefix file --window file] [--locate N]\n"
                 "             [--book plain|fast|fast-map] [--prefetch on|off] [--rounds N]\n"
                 "             [--out file]\n");
    return 2;
}

bool number(const char* text, int& out) {
    const char* end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, out);
    return result.ec == std::errc{} && result.ptr == end && out >= 0;
}

bool parse(int argc, char** argv, Arguments& a) {
    if (argc < 2 || argc % 2 != 0) return false;
    a.workload = argv[1];
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string key = argv[i];
        const char* value = argv[i + 1];
        if (key == "--prefix") a.prefix = value;
        else if (key == "--window") a.window = value;
        else if (key == "--out") a.out = value;
        else if (key == "--book") a.book = value;
        else if (key == "--prefetch") a.prefetch = value;
        else if (key == "--cpu") { if (!number(value, a.cpu)) return false; }
        else if (key == "--locate") { if (!number(value, a.locate)) return false; }
        else if (key == "--rounds") { if (!number(value, a.rounds)) return false; }
        else return false;
    }
    const bool files = !a.prefix.empty() && !a.window.empty();
    if (a.cpu < 0 || a.rounds < 1) return false;
    if (a.book != "plain" && a.book != "fast" && a.book != "fast-map") return false;
    if (a.prefetch != "on" && a.prefetch != "off") return false;
    // the plain book has nothing to prefetch, and w1 has no book
    if (a.prefetch == "on" && (a.book == "plain" || a.workload == "w1")) return false;
    if (a.workload == "w4") return !files;
    if (a.workload == "w3") return files && a.locate > 0 && a.locate <= 0xFFFF;
    return files && (a.workload == "w1" || a.workload == "w2");
}

// read() into the vector touches every page before anything is timed
bool load(const std::string& path, Frames& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    out.resize(static_cast<std::size_t>(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(in);
}

void synthetic_day(Frames& prefix, Frames& window) {
    const Frames day = synthetic::make_stream({.seed = 1, .churn = 20'000'000, .symbols = 1000});
    stream::MemorySource source(day, day.size());
    const auto into = [](Frames& to) {
        return [&to](std::span<const std::byte> f) { bench::keep(to, f); };
    };
    // the churn starts at 9:30 and ends before 16:00
    bench::cut(source, {}, into(prefix), into(window));
}

std::string fixed(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", value);
    return text;
}

std::string percentiles(const bench::Histogram& h, double rate) {
    const auto ns = [rate](std::uint64_t ticks) { return fixed(static_cast<double>(ticks) / rate); };
    return std::to_string(h.count()) + ',' + ns(h.percentile(50)) + ',' + ns(h.percentile(99)) +
           ',' + ns(h.percentile(99.9)) + ',' + ns(h.percentile(99.99)) + ',' + ns(h.max());
}

template <class State, bool Prefetch = false>
int measure(const Arguments& a, const Frames& prefix, const Frames& window, std::string report) {
    const double rate = bench::ticks_per_ns();

    // the reference run goes through the stream reader, not the loop that gets timed
    itch::Counters counters;
    const auto expected = bench::prepare<State>(prefix, counters);
    stream::MemorySource source(window, window.size());
    const stream::Outcome outcome = stream::replay(source, *expected, counters);
    const std::uint64_t checksum = expected->checksum();

    bool good = true;
    std::uint64_t allocations = 0;
    const auto check = [&](const bench::Round& r) {
        good = good && r.checksum == checksum && r.messages == outcome.frames &&
               r.unknown_in_window == 0;
    };

    report += "window_messages: " + std::to_string(outcome.frames) + '\n';
    report += "tsc_ticks_per_ns: " + fixed(rate) + '\n';

    report += "\nround,messages_per_second,ns_per_message,khz_after\n";
    double slowest = 0;
    double fastest = 0;
    for (int i = 1; i <= a.rounds; ++i) {
        const bench::Round r = bench::throughput<State, Prefetch>(prefix, window);
        check(r);
        allocations += r.allocations;
        const double ns = static_cast<double>(r.ticks) / rate / static_cast<double>(r.messages);
        slowest = std::max(slowest, ns);
        fastest = i == 1 ? ns : std::min(fastest, ns);
        report += std::to_string(i) + ',' + fixed(1e9 / ns) + ',' + fixed(ns) + ',' +
                  bench::cpu_khz(a.cpu) + '\n';
    }
    report += "spread_percent: " + fixed((slowest - fastest) / fastest * 100.0) + '\n';

    const auto by_type = std::make_unique<bench::ByType>();
    double fenced = 0;
    for (int i = 0; i < a.rounds; ++i) {
        const bench::Round r = bench::latency<State, Prefetch>(prefix, window, *by_type);
        check(r);
        fenced += static_cast<double>(r.ticks) / rate / static_cast<double>(r.messages);
    }
    fenced /= a.rounds;
    bench::Histogram all;
    bench::Histogram timer;
    for (const bench::Histogram& h : *by_type) all.add(h);
    bench::timer_cost(window, timer);

    // a serialized upper bound, the throughput rounds are the headline
    report += "\nlatency_ns,samples,p50,p99,p99.9,p99.99,max\n";
    report += "timer_alone," + percentiles(timer, rate) + '\n';
    report += "all," + percentiles(all, rate) + '\n';
    for (std::size_t type = 0; type < by_type->size(); ++type) {
        const bench::Histogram& h = (*by_type)[type];
        if (h.count() != 0) {
            report += std::string(1, static_cast<char>(type)) + ',' + percentiles(h, rate) + '\n';
        }
    }
    report += "mean_fenced_ns: " + fixed(fenced) + '\n';
    report += std::string("fenced_mean_not_below_throughput_cost: ") +
              (fenced >= fastest ? "yes" : "no") + '\n';
    report += "allocations_in_window: " + std::to_string(allocations) + '\n';
    report += "peak_rss_mib: " + std::to_string(stream::peak_rss_kib() / 1024) + '\n';
    report += std::string("checksums_match: ") + (good ? "yes" : "no") + '\n';

    std::fputs(report.c_str(), stdout);
    if (!a.out.empty()) {
        std::ofstream out(a.out, std::ios::binary);
        out << report;
        if (!out.flush()) {
            std::fprintf(stderr, "cannot write %s\n", a.out.c_str());
            return 2;
        }
    }
    return good ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    Arguments a;
    if (!parse(argc, argv, a)) return usage();
#ifdef ITCH_EXPECT_SANITIZERS
    // -O3 doesn't switch the sanitizers off, and a cached ITCH_SANITIZE=ON is easy to miss
    std::fprintf(stderr, "this is a sanitizer build, configure with -DITCH_SANITIZE=OFF\n");
    return 2;
#endif
    if (!bench::pin(a.cpu)) {
        std::fprintf(stderr, "cannot pin to core %d\n", a.cpu);
        return 2;
    }

    Frames prefix;
    Frames window;
    std::string report = "workload: " + a.workload + '\n' +
                         (a.workload == "w1" ? "" : "book: " + a.book + '\n') +
                         (a.workload == "w1" ? "" : "prefetch: " + a.prefetch + '\n') +
                         bench::environment(a.cpu);
    if (a.workload == "w4") {
        synthetic_day(prefix, window);
        report += "input: synthetic seed 1, 20000000 book messages, 1000 symbols\n";
    } else {
        if (!load(a.prefix, prefix) || !load(a.window, window)) {
            std::fprintf(stderr, "cannot read the prefix or the window\n");
            return 2;
        }
        report += "prefix: " + a.prefix + " fnv1a " + std::to_string(synthetic::fnv1a(prefix)) + '\n';
        report += "window: " + a.window + " fnv1a " + std::to_string(synthetic::fnv1a(window)) + '\n';
    }
    if (a.workload == "w3") {
        const auto locate = static_cast<std::uint16_t>(a.locate);
        prefix = bench::only_locate(prefix, locate);
        window = bench::only_locate(window, locate);
        report += "locate: " + std::to_string(a.locate) + '\n';
    }
    if (window.empty()) {
        std::fprintf(stderr, "the window is empty\n");
        return 2;
    }

    if (a.workload == "w1") return measure<bench::DecodeOnly>(a, prefix, window, report);
    const bool ahead = a.prefetch == "on";
    if (a.book == "fast") {
        return ahead ? measure<bench::FastBuild, true>(a, prefix, window, report)
                     : measure<bench::FastBuild>(a, prefix, window, report);
    }
    if (a.book == "fast-map") {
        return ahead ? measure<bench::MapFastBuild, true>(a, prefix, window, report)
                     : measure<bench::MapFastBuild>(a, prefix, window, report);
    }
    return measure<bench::PlainBuild>(a, prefix, window, report);
}
