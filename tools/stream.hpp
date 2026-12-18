#pragma once

#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "itch/decode.hpp"
#include "itch/framing.hpp"

// Reads a BinaryFILE stream in pieces, so a day piped out of zcat never has to exist uncompressed.
namespace stream {

// A source hands out bytes in whatever pieces it likes. Zero means it is finished.
class FdSource {
public:
    explicit FdSource(int fd) noexcept : fd_(fd) {}

    std::size_t read(std::byte* out, std::size_t max) noexcept {
        for (;;) {
            const ssize_t n = ::read(fd_, out, max);
            if (n >= 0) return static_cast<std::size_t>(n);
            if (errno == EINTR) continue;
            failed_ = true;
            return 0;
        }
    }

    bool failed() const noexcept { return failed_; }

private:
    int fd_;
    bool failed_ = false;
};

// For tests: at most `piece` bytes per call, to put the buffer boundaries in odd places.
class MemorySource {
public:
    MemorySource(std::span<const std::byte> data, std::size_t piece) noexcept
        : data_(data), piece_(piece) {}

    std::size_t read(std::byte* out, std::size_t max) noexcept {
        const std::size_t n = std::min({max, piece_, data_.size() - pos_});
        if (n == 0) return 0;
        std::memcpy(out, data_.data() + pos_, n);
        pos_ += n;
        return n;
    }

private:
    std::span<const std::byte> data_;
    std::size_t piece_;
    std::size_t pos_ = 0;
};

struct Outcome {
    bool complete = false;  // a zero length marker, or system event C as the very last message
    bool zero_terminator = false;
    std::uint64_t frames = 0;  // every frame handed to dispatch, good or not
    std::uint64_t bytes = 0;   // read from the source
};

// A frame is two length bytes and at most 65535 of message.
inline constexpr std::size_t longest_frame = 2 + 65535;

// Bytes after the zero length marker are never read. A cut frame at the end of the input is
// counted in truncated_frames.
template <class Source, class Handler>
Outcome replay(Source& source, Handler& handler, itch::Counters& counters,
               std::size_t chunk = std::size_t{1} << 20) {
    std::vector<std::byte> buffer(chunk + longest_frame);
    std::size_t have = 0;
    itch::Session session;
    Outcome outcome;
    bool finished = false;

    while (!finished) {
        // what is left over is one cut frame, so there is always room for a whole chunk
        const std::size_t got = source.read(buffer.data() + have, std::min(chunk, buffer.size() - have));
        have += got;
        outcome.bytes += got;

        itch::FrameReader reader({buffer.data(), have});
        for (;;) {
            const itch::Frame frame = reader.next();
            session.observe(frame, counters);
            if (frame.status == itch::FrameStatus::message) {
                ++outcome.frames;
                itch::dispatch(frame.message, handler, counters);
                continue;
            }
            finished = frame.status == itch::FrameStatus::end_marker;
            break;
        }
        have -= reader.consumed();
        std::memmove(buffer.data(), buffer.data() + reader.consumed(), have);
        if (got == 0) finished = true;
    }

    session.finish(counters);
    outcome.complete = session.complete();
    outcome.zero_terminator = session.saw_zero_terminator();
    return outcome;
}

// Messages per type, for a run that only reads.
struct TypeCounts {
    std::array<std::uint64_t, 256> by_type{};

    template <class Message>
    void on(const Message&) noexcept {
        ++by_type[static_cast<unsigned char>(Message::type)];
    }
};

inline std::uint64_t peak_rss_kib() noexcept {
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    return static_cast<std::uint64_t>(usage.ru_maxrss);  // kibibytes on Linux
}

class Stopwatch {
public:
    double seconds() const noexcept {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

}  // namespace stream
