#pragma once

#include <cstddef>
#include <span>

#include "itch/bytes.hpp"
#include "itch/counters.hpp"

namespace itch {

enum class FrameStatus { message, end_marker, end_of_buffer, truncated };

struct Frame {
    FrameStatus status;
    std::span<const std::byte> message;  // empty unless status is message
};

// Walks one buffer of BinaryFILE frames. The day gets streamed in pieces, so on truncated I leave
// consumed() at the start of the cut frame and the caller carries those bytes into the next buffer.
class FrameReader {
public:
    explicit FrameReader(std::span<const std::byte> buffer) noexcept : buffer_(buffer) {}

    Frame next() noexcept {
        if (ended_) return {FrameStatus::end_marker, {}};

        const std::size_t left = buffer_.size() - pos_;
        if (left == 0) return {FrameStatus::end_of_buffer, {}};
        if (left < 2) return {FrameStatus::truncated, {}};

        const std::size_t length = load_be16(buffer_.data() + pos_);
        if (length == 0) {
            pos_ += 2;
            ended_ = true;
            return {FrameStatus::end_marker, {}};
        }
        // not pos_ + 2 + length > size: subtracting from what is left can't wrap
        if (length > left - 2) return {FrameStatus::truncated, {}};

        const auto message = buffer_.subspan(pos_ + 2, length);
        pos_ += 2 + length;
        return {FrameStatus::message, message};
    }

    std::size_t consumed() const noexcept { return pos_; }

private:
    std::span<const std::byte> buffer_;
    std::size_t pos_ = 0;
    bool ended_ = false;
};

// Spec 1.1: system event, 12 bytes, event code at offset 11.
inline bool is_end_of_messages(std::span<const std::byte> m) noexcept {
    return m.size() == 12 && m[0] == std::byte{'S'} && m[11] == std::byte{'C'};
}

// What has to survive from one buffer to the next.
class Session {
public:
    void observe(const Frame& frame, Counters& counters) noexcept {
        last_ = frame.status;
        if (frame.status == FrameStatus::end_marker) saw_zero_terminator_ = true;
        if (frame.status != FrameStatus::message) return;

        if (saw_end_of_messages_) ++counters.msg_after_end_of_messages;
        last_message_ended_day_ = is_end_of_messages(frame.message);
        saw_end_of_messages_ = saw_end_of_messages_ || last_message_ended_day_;
    }

    // Call once, after the last buffer. A cut frame before that is just a buffer boundary.
    void finish(Counters& counters) const noexcept {
        if (last_ == FrameStatus::truncated) ++counters.truncated_frames;
    }

    bool saw_zero_terminator() const noexcept { return saw_zero_terminator_; }

    // Either marker is enough. Without the zero length, C has to be the very last thing.
    bool complete() const noexcept {
        return saw_zero_terminator_ ||
               (last_ == FrameStatus::end_of_buffer && last_message_ended_day_);
    }

private:
    FrameStatus last_ = FrameStatus::end_of_buffer;
    bool saw_zero_terminator_ = false;
    bool saw_end_of_messages_ = false;
    bool last_message_ended_day_ = false;
};

}  // namespace itch
