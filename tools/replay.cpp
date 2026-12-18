// replay [file]
// Reads a BinaryFILE stream from the file, or from standard input without one, decodes every
// message and prints what it saw. Nothing is kept per message, so a day streamed out of zcat
// works. Exits with 1 if the stream doesn't reach its end.

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

#include "stream.hpp"

namespace {

using ull = unsigned long long;

}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) {
        std::fprintf(stderr, "usage: replay [file]\n");
        return 2;
    }
    int fd = STDIN_FILENO;
    if (argc == 2 && std::strcmp(argv[1], "-") != 0) {
        fd = ::open(argv[1], O_RDONLY);
        if (fd < 0) {
            std::perror(argv[1]);
            return 2;
        }
    }

    stream::Stopwatch clock;
    stream::FdSource source(fd);
    stream::TypeCounts types;
    itch::Counters counters;
    const stream::Outcome outcome = stream::replay(source, types, counters);

    for (std::size_t type = 0; type < types.by_type.size(); ++type) {
        if (itch::message_lengths[type] == 0) continue;
        std::printf("%c: %llu\n", static_cast<char>(type), ull{types.by_type[type]});
    }
    std::printf("unknown_type: %llu\n", ull{counters.unknown_type});
    std::printf("wrong_length: %llu\n", ull{counters.wrong_length});
    std::printf("price_above_max: %llu\n", ull{counters.price_above_max});
    std::printf("unknown_event_code: %llu\n", ull{counters.unknown_event_code});
    std::printf("msg_after_end_of_messages: %llu\n", ull{counters.msg_after_end_of_messages});
    std::printf("truncated_frames: %llu\n", ull{counters.truncated_frames});
    std::printf("\nframes: %llu\nbytes: %llu\n", ull{outcome.frames}, ull{outcome.bytes});
    std::printf("zero_length_marker: %s\n", outcome.zero_terminator ? "yes" : "no");
    std::printf("reached_the_end: %s\n", outcome.complete ? "yes" : "no");
    std::printf("seconds: %.1f\npeak_rss_mib: %.1f\n", clock.seconds(),
                static_cast<double>(stream::peak_rss_kib()) / 1024.0);

    if (source.failed()) {
        std::fprintf(stderr, "read error\n");
        return 2;
    }
    return outcome.complete && counters.truncated_frames == 0 ? 0 : 1;
}
