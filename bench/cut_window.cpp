// cut_window <prefix out> <window out> [file]
// Splits a BinaryFILE stream (the file, or standard input without one) at 9:30: everything
// before goes to the first file, 9:30 up to 16:00 or 2 GiB, whichever comes first, to the second.

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>

#include "stream.hpp"
#include "window.hpp"

int main(int argc, char** argv) {
    if (argc < 3 || argc > 4) {
        std::fprintf(stderr, "usage: cut_window <prefix out> <window out> [file]\n");
        return 2;
    }
    int fd = STDIN_FILENO;
    if (argc == 4) {
        fd = ::open(argv[3], O_RDONLY);
        if (fd < 0) {
            std::perror(argv[3]);
            return 2;
        }
    }
    std::FILE* prefix = std::fopen(argv[1], "wb");
    std::FILE* window = std::fopen(argv[2], "wb");
    if (prefix == nullptr || window == nullptr) {
        std::fprintf(stderr, "cannot open the output files\n");
        return 2;
    }

    bool wrote = true;
    const auto into = [&wrote](std::FILE* file) {
        return [&wrote, file](std::span<const std::byte> frame) {
            wrote = wrote && std::fwrite(frame.data(), 1, frame.size(), file) == frame.size();
        };
    };
    stream::FdSource source(fd);
    const bench::CutResult r = bench::cut(source, {}, into(prefix), into(window));
    wrote = std::fclose(prefix) == 0 && wrote;
    wrote = std::fclose(window) == 0 && wrote;

    std::printf("prefix messages: %llu\nwindow messages: %llu\nwindow from %llu to %llu ns%s\n",
                static_cast<unsigned long long>(r.prefix_messages),
                static_cast<unsigned long long>(r.window_messages),
                static_cast<unsigned long long>(r.first_timestamp),
                static_cast<unsigned long long>(r.last_timestamp),
                r.filled ? ", cut short at the size limit" : "");
    if (!wrote || source.failed()) {
        std::fprintf(stderr, "read or write error\n");
        return 2;
    }
    return r.window_messages == 0 ? 1 : 0;
}
