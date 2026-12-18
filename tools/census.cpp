// census <output prefix> [file]
// Replays a BinaryFILE stream (the file, or standard input without one) and writes
// <prefix>.txt, the summary, and <prefix>.csv, one row per stock locate. The summary also goes
// to standard output. Exits with 1 if the stream doesn't reach its end.

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "census.hpp"
#include "stream.hpp"

namespace {

bool write_file(const std::string& path, const std::string& text) {
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return false;
    const bool wrote = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    return std::fclose(file) == 0 && wrote;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::fprintf(stderr, "usage: census <output prefix> [file]\n");
        return 2;
    }
    int fd = STDIN_FILENO;
    if (argc == 3 && std::strcmp(argv[2], "-") != 0) {
        fd = ::open(argv[2], O_RDONLY);
        if (fd < 0) {
            std::perror(argv[2]);
            return 2;
        }
    }

    stream::Stopwatch clock;
    stream::FdSource source(fd);
    census::Census census;
    itch::Counters counters;
    const stream::Outcome outcome = stream::replay(source, census, counters);
    census.finish();

    // the run's own numbers go after the census text, which stays the same for the same input
    std::string text = census::summary(census, counters);
    text += "\nrun\n";
    text += "frames: " + std::to_string(outcome.frames) + '\n';
    text += "bytes: " + std::to_string(outcome.bytes) + '\n';
    text += std::string("zero_length_marker: ") + (outcome.zero_terminator ? "yes" : "no") + '\n';
    text += std::string("reached_the_end: ") + (outcome.complete ? "yes" : "no") + '\n';
    text += "seconds: " + std::to_string(clock.seconds()) + '\n';
    text += "peak_rss_mib: " + std::to_string(static_cast<double>(stream::peak_rss_kib()) / 1024.0) + '\n';

    const std::string prefix = argv[1];
    if (!write_file(prefix + ".txt", text) || !write_file(prefix + ".csv", census::csv(census))) {
        std::fprintf(stderr, "cannot write %s.txt and %s.csv\n", prefix.c_str(), prefix.c_str());
        return 2;
    }
    std::fputs(text.c_str(), stdout);

    if (source.failed()) {
        std::fprintf(stderr, "read error\n");
        return 2;
    }
    return outcome.complete && counters.truncated_frames == 0 ? 0 : 1;
}
