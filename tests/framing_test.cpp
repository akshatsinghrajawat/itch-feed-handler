#include <cstddef>
#include <initializer_list>
#include <span>
#include <vector>

#include "check.hpp"
#include "itch/framing.hpp"

namespace {

using itch::FrameStatus;
using Bytes = std::vector<std::byte>;

Bytes message(char type, std::size_t length, char last = 0) {
    Bytes m(length, std::byte{0});
    m.front() = static_cast<std::byte>(type);
    if (last != 0) m.back() = static_cast<std::byte>(last);
    return m;
}

Bytes event(char code) { return message('S', 12, code); }

void append(Bytes& out, const Bytes& m) {
    out.push_back(static_cast<std::byte>(m.size() >> 8));
    out.push_back(static_cast<std::byte>(m.size() & 0xFF));
    out.insert(out.end(), m.begin(), m.end());
}

Bytes frames(std::initializer_list<Bytes> messages) {
    Bytes out;
    for (const auto& m : messages) append(out, m);
    return out;
}

Bytes with_marker(Bytes b) {
    b.insert(b.end(), 2, std::byte{0});
    return b;
}

struct Result {
    std::size_t messages = 0;
    FrameStatus last = FrameStatus::message;
    std::size_t consumed = 0;
    bool complete = false;
    bool saw_zero = false;
    itch::Counters counters;
};

Result run(const Bytes& buffer) {
    Result r;
    itch::FrameReader reader(buffer);
    itch::Session session;
    for (;;) {
        const auto frame = reader.next();
        session.observe(frame, r.counters);
        r.last = frame.status;
        if (frame.status != FrameStatus::message) break;
        ++r.messages;
    }
    session.finish(r.counters);
    r.consumed = reader.consumed();
    r.complete = session.complete();
    r.saw_zero = session.saw_zero_terminator();
    return r;
}

void every_truncation_point() {
    const Bytes whole = frames({message('A', 36), message('D', 19), message('X', 23)});
    const std::size_t ends[] = {0, 38, 59, 84};
    CHECK(whole.size() == ends[3]);

    for (std::size_t cut = 0; cut <= whole.size(); ++cut) {
        // a copy of exactly cut bytes, not a view into the whole thing
        const Bytes part(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(cut));
        std::size_t done = 0;
        while (done < 3 && ends[done + 1] <= cut) ++done;
        const bool boundary = ends[done] == cut;

        const Result r = run(part);
        CHECK(r.messages == done);
        CHECK(r.consumed == ends[done]);
        CHECK(r.last == (boundary ? FrameStatus::end_of_buffer : FrameStatus::truncated));
        CHECK(r.counters.truncated_frames == (boundary ? 0u : 1u));
        CHECK(!r.complete);
    }
}

void message_view_is_the_body() {
    const Bytes b = frames({event('O')});
    itch::FrameReader reader(b);
    const auto frame = reader.next();
    CHECK(frame.status == FrameStatus::message);
    CHECK(frame.message.data() == b.data() + 2);
    CHECK(frame.message.size() == 12);
}

void end_marker() {
    const Result r = run(with_marker(frames({event('O'), event('C')})));
    CHECK(r.messages == 2);
    CHECK(r.last == FrameStatus::end_marker);
    CHECK(r.consumed == 30);
    CHECK(r.complete);
    CHECK(r.saw_zero);
}

void nothing_is_read_after_the_marker() {
    Bytes b = with_marker(frames({event('O')}));
    append(b, event('C'));
    itch::FrameReader reader(b);
    CHECK(reader.next().status == FrameStatus::message);
    CHECK(reader.next().status == FrameStatus::end_marker);
    CHECK(reader.next().status == FrameStatus::end_marker);
    CHECK(reader.consumed() == 16);
}

void clean_end_after_event_c() {
    const Result r = run(frames({event('O'), event('C')}));
    CHECK(r.last == FrameStatus::end_of_buffer);
    CHECK(r.complete);
    CHECK(!r.saw_zero);
}

void incomplete_sessions() {
    CHECK(!run(frames({event('O'), event('E')})).complete);
    // right length and a C at offset 11, wrong type
    CHECK(!run(frames({message('W', 12, 'C')})).complete);
    // right type and a C at the end, wrong length
    CHECK(!run(frames({message('S', 13, 'C')})).complete);

    Bytes cut = frames({event('C'), message('D', 19)});
    cut.pop_back();
    const Result r = run(cut);
    CHECK(!r.complete);
    CHECK(r.counters.truncated_frames == 1);
}

void messages_after_event_c() {
    const Bytes tail = frames({event('C'), message('D', 19), message('B', 19)});
    const Result open = run(tail);
    CHECK(open.messages == 3);
    CHECK(open.counters.msg_after_end_of_messages == 2);
    CHECK(!open.complete);

    CHECK(run(with_marker(tail)).complete);
}

void longest_prefix() {
    Bytes cut(10, std::byte{0});
    cut[0] = cut[1] = std::byte{0xFF};
    const Result r = run(cut);
    CHECK(r.messages == 0);
    CHECK(r.last == FrameStatus::truncated);
    CHECK(r.consumed == 0);

    const Result whole = run(frames({message('A', 65535)}));
    CHECK(whole.messages == 1);
    CHECK(whole.consumed == 65537);
}

void empty_buffer() {
    const Result r = run({});
    CHECK(r.messages == 0);
    CHECK(r.last == FrameStatus::end_of_buffer);
    CHECK(!r.complete);
}

// the same stream cut into two buffers anywhere has to give the same answer
void split_in_two() {
    const Bytes whole = frames({event('O'), event('C'), message('D', 19)});
    for (std::size_t cut = 0; cut <= whole.size(); ++cut) {
        const std::span<const std::byte> all(whole);
        itch::Counters counters;
        itch::Session session;
        std::size_t messages = 0;
        std::size_t start = 0;
        for (std::size_t end : {cut, whole.size()}) {
            const auto piece = all.subspan(start, end - start);
            const Bytes buffer(piece.begin(), piece.end());
            itch::FrameReader reader(buffer);
            for (;;) {
                const auto frame = reader.next();
                session.observe(frame, counters);
                if (frame.status != FrameStatus::message) break;
                ++messages;
            }
            start += reader.consumed();
        }
        session.finish(counters);
        CHECK(messages == 3);
        CHECK(start == whole.size());
        CHECK(counters.truncated_frames == 0);
        CHECK(counters.msg_after_end_of_messages == 1);
    }
}

}  // namespace

int main() {
    every_truncation_point();
    message_view_is_the_body();
    end_marker();
    nothing_is_read_after_the_marker();
    clean_end_after_event_c();
    incomplete_sessions();
    messages_after_event_c();
    longest_prefix();
    empty_buffer();
    split_in_two();
}
