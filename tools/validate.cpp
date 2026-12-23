// validate <output prefix> [--symbols A,B,C] [file]
// Runs the reference book over a BinaryFILE stream (the file, or standard input without one).
// Writes <prefix>.txt with the totals, <prefix>-samples.txt with example messages and, with
// --symbols, <prefix>-top10.csv with their ten best levels every minute from 9:30 to 16:00.
// Exits with 1 if the stream doesn't reach its end or a symbol never showed up.

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "stream.hpp"
#include "validate.hpp"

namespace {

bool write_file(const std::string& path, const std::string& text) {
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return false;
    const bool wrote = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    return std::fclose(file) == 0 && wrote;
}

int usage() {
    std::fprintf(stderr, "usage: validate <output prefix> [--symbols A,B,C] [file]\n");
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    const std::string prefix = argv[1];
    validate::Options options;
    const char* path = nullptr;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--symbols") == 0) {
            if (++i == argc) return usage();
            const std::string list = argv[i];
            for (std::size_t from = 0; from <= list.size();) {
                const std::size_t comma = std::min(list.find(',', from), list.size());
                if (comma > from) options.symbols.push_back(list.substr(from, comma - from));
                from = comma + 1;
            }
        } else if (path == nullptr) {
            path = argv[i];
        } else {
            return usage();
        }
    }
    int fd = STDIN_FILENO;
    if (path != nullptr && std::strcmp(path, "-") != 0) {
        fd = ::open(path, O_RDONLY);
        if (fd < 0) {
            std::perror(path);
            return 2;
        }
    }

    stream::Stopwatch clock;
    stream::FdSource source(fd);
    const bool snapshots = !options.symbols.empty();
    const auto validator = std::make_unique<validate::Validator>(std::move(options));
    itch::Counters counters;
    const stream::Outcome outcome = stream::replay(source, *validator, counters);
    validator->finish();

    std::string text = validator->summary(counters);
    text += "\nrun\n";
    text += std::string("reached_the_end: ") + (outcome.complete ? "yes" : "no") + '\n';
    text += "seconds: " + std::to_string(clock.seconds()) + '\n';
    text += "peak_rss_mib: " + std::to_string(stream::peak_rss_kib() / 1024) + '\n';

    if (!write_file(prefix + ".txt", text) ||
        !write_file(prefix + "-samples.txt", validator->samples()) ||
        (snapshots && !write_file(prefix + "-top10.csv", validator->snapshots()))) {
        std::fprintf(stderr, "cannot write the output files at %s\n", prefix.c_str());
        return 2;
    }
    std::fputs(text.c_str(), stdout);

    if (source.failed()) {
        std::fprintf(stderr, "read error\n");
        return 2;
    }
    for (const std::string& symbol : validator->missing()) {
        std::fprintf(stderr, "no stock directory message for %s\n", symbol.c_str());
    }
    return outcome.complete && counters.truncated_frames == 0 && validator->missing().empty() ? 0
                                                                                             : 1;
}
