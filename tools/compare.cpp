// compare [file]
// compare --synthetic <seeds> <book messages>
// Runs the reference book and the fast book on the same messages and stops at the first
// difference. Exits with 1 on a difference or a stream that doesn't reach its end.

#include <fcntl.h>
#include <unistd.h>

#include <charconv>
#include <cstdio>
#include <cstring>
#include <memory>

#include "differential.hpp"
#include "itch/fast_book.hpp"
#include "itch/reference_book.hpp"
#include "stream.hpp"
#include "synthetic.hpp"

namespace {

using Harness = differential::Harness<itch::ReferenceBook, itch::FastBook>;

template <class Source>
bool compare(Source& source, const char* what) {
    const auto harness = std::make_unique<Harness>();
    itch::Counters counters;
    const stream::Outcome outcome = stream::replay(source, *harness, counters);
    harness->finish();
    std::printf("%s: %llu messages, %s\n", what,
                static_cast<unsigned long long>(harness->messages()),
                harness->agreed() ? "the books agree" : harness->failure().c_str());
    if (!outcome.complete) std::printf("%s: the stream stopped early\n", what);
    return harness->agreed() && outcome.complete;
}

bool parse(const char* text, std::uint64_t& out) {
    const char* end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, out);
    return result.ec == std::errc{} && result.ptr == end;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::strcmp(argv[1], "--synthetic") == 0) {
            std::uint64_t seeds = 0;
            std::uint64_t churn = 0;
            if (argc != 4 || !parse(argv[2], seeds) || !parse(argv[3], churn)) {
                std::fprintf(stderr, "usage: compare --synthetic <seeds> <book messages>\n");
                return 2;
            }
            bool good = true;
            for (std::uint64_t seed = 1; seed <= seeds; ++seed) {
                const auto day =
                    synthetic::make_stream({.seed = seed, .churn = churn, .symbols = 1000});
                stream::MemorySource source(day, std::size_t{1} << 20);
                char name[32];
                std::snprintf(name, sizeof name, "seed %llu",
                              static_cast<unsigned long long>(seed));
                good = compare(source, name) && good;
            }
            return good ? 0 : 1;
        }
        int fd = STDIN_FILENO;
        if (argc == 2) {
            fd = ::open(argv[1], O_RDONLY);
            if (fd < 0) {
                std::perror(argv[1]);
                return 2;
            }
        }
        stream::FdSource source(fd);
        const bool good = compare(source, "file");
        std::printf("peak_rss_mib: %llu\n",
                    static_cast<unsigned long long>(stream::peak_rss_kib() / 1024));
        return good && !source.failed() ? 0 : 1;
    } catch (const itch::CapacityError& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
}
