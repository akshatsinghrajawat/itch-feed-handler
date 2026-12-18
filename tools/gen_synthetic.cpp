// gen_synthetic <seed> <book messages> <output file>
// Writes a BinaryFILE stream of synthetic book churn, then replays it and counts the ways it
// breaks its own rules. Exits with 1 if there is any.

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "synthetic.hpp"

namespace {

bool parse(const char* text, std::uint64_t& out) {
    const char* end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, out);
    return result.ec == std::errc{} && result.ptr == end;
}

void print_nonzero(const char* name, std::uint64_t count) {
    if (count != 0) std::printf("  %s: %llu\n", name, static_cast<unsigned long long>(count));
}

}  // namespace

int main(int argc, char** argv) {
    synthetic::Options options;
    if (argc != 4 || !parse(argv[1], options.seed) || !parse(argv[2], options.churn)) {
        std::fprintf(stderr, "usage: gen_synthetic <seed> <book messages> <output file>\n");
        return 2;
    }

    const auto stream = synthetic::make_stream(options);
    const auto violations = synthetic::check(stream);

    std::FILE* file = std::fopen(argv[3], "wb");
    if (file == nullptr || std::fwrite(stream.data(), 1, stream.size(), file) != stream.size() ||
        std::fclose(file) != 0) {
        std::fprintf(stderr, "cannot write %s\n", argv[3]);
        return 2;
    }

    std::printf("seed %llu: %zu bytes, hash %016llx, %llu violations\n",
                static_cast<unsigned long long>(options.seed), stream.size(),
                static_cast<unsigned long long>(synthetic::fnv1a(stream)),
                static_cast<unsigned long long>(violations.total()));
    print_nonzero("framing", violations.framing);
    print_nonzero("sequence", violations.sequence);
    print_nonzero("timestamp", violations.timestamp);
    print_nonzero("unknown_locate", violations.unknown_locate);
    print_nonzero("locate_mismatch", violations.locate_mismatch);
    print_nonzero("unknown_reference", violations.unknown_reference);
    print_nonzero("reused_reference", violations.reused_reference);
    print_nonzero("bad_shares", violations.bad_shares);
    print_nonzero("bad_printable", violations.bad_printable);
    print_nonzero("reused_match", violations.reused_match);
    print_nonzero("other_type", violations.other_type);
    return violations.total() == 0 ? 0 : 1;
}
