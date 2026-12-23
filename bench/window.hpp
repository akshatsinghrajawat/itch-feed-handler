#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "itch/bytes.hpp"
#include "itch/framing.hpp"
#include "stream.hpp"

// A day cut at two times: what comes before the window, which builds the book, and the window,
// which is what gets timed. Both stay as BinaryFILE frames.
namespace bench {

struct Cut {
    std::uint64_t start = 34'200ull * 1'000'000'000;  // 9:30
    std::uint64_t end = 57'600ull * 1'000'000'000;    // 16:00
    std::size_t max_window = std::size_t{1} << 31;
};

struct CutResult {
    std::uint64_t prefix_messages = 0;
    std::uint64_t window_messages = 0;
    std::uint64_t first_timestamp = 0;  // of the window
    std::uint64_t last_timestamp = 0;
    bool filled = false;  // the window hit max_window before its end time
};

// Stops at the first message stamped `end` or later. The sinks get one whole frame at a time.
// A message too short to carry a timestamp stays with whatever came before it.
template <class Source, class PrefixSink, class WindowSink>
CutResult cut(Source& source, const Cut& at, PrefixSink&& prefix, WindowSink&& window) {
    constexpr std::size_t chunk = std::size_t{1} << 20;
    std::vector<std::byte> buffer(chunk + stream::longest_frame);
    std::size_t have = 0;
    std::size_t window_bytes = 0;
    std::uint64_t timestamp = 0;
    CutResult result;

    for (;;) {
        const std::size_t got = source.read(buffer.data() + have, chunk);
        have += got;
        itch::FrameReader reader({buffer.data(), have});
        for (;;) {
            const std::size_t from = reader.consumed();
            const itch::Frame frame = reader.next();
            if (frame.status == itch::FrameStatus::end_marker) return result;
            if (frame.status != itch::FrameStatus::message) break;
            if (frame.message.size() >= 11) timestamp = itch::load_be48(frame.message.data() + 5);
            if (timestamp >= at.end) return result;
            const std::span<const std::byte> whole{buffer.data() + from, reader.consumed() - from};
            if (timestamp < at.start) {
                prefix(whole);
                ++result.prefix_messages;
                continue;
            }
            if (whole.size() > at.max_window - window_bytes) {
                result.filled = true;
                return result;
            }
            window(whole);
            window_bytes += whole.size();
            if (result.window_messages++ == 0) result.first_timestamp = timestamp;
            result.last_timestamp = timestamp;
        }
        have -= reader.consumed();
        std::memmove(buffer.data(), buffer.data() + reader.consumed(), have);
        if (got == 0) return result;
    }
}

// Not vector::insert: GCC 13 reports a -Wrestrict overlap in it that isn't there.
inline void keep(std::vector<std::byte>& out, std::span<const std::byte> frame) {
    const std::size_t at = out.size();
    out.resize(at + frame.size());
    std::memcpy(out.data() + at, frame.data(), frame.size());
}

// The frames of one symbol, plus those with locate 0, which belong to everyone.
inline std::vector<std::byte> only_locate(std::span<const std::byte> frames, std::uint16_t locate) {
    std::vector<std::byte> out;
    itch::FrameReader reader(frames);
    for (;;) {
        const std::size_t from = reader.consumed();
        const itch::Frame frame = reader.next();
        if (frame.status != itch::FrameStatus::message) return out;
        if (frame.message.size() < 3) continue;
        const std::uint16_t here = itch::load_be16(frame.message.data() + 1);
        if (here != locate && here != 0) continue;
        keep(out, frames.subspan(from, reader.consumed() - from));
    }
}

}  // namespace bench
