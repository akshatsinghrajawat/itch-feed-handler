#include <cstddef>

#include "check.hpp"
#include "hex.hpp"
#include "itch/decode.hpp"

namespace {

struct Expected {
    char type;
    std::size_t length;
};

// Typed in from the spec's message formats, not derived from the structs.
constexpr Expected spec[] = {
    {'S', 12}, {'R', 39}, {'H', 25}, {'Y', 20}, {'L', 26}, {'V', 35}, {'W', 12}, {'K', 28},
    {'J', 35}, {'h', 21}, {'A', 36}, {'F', 40}, {'E', 31}, {'C', 36}, {'X', 23}, {'D', 19},
    {'U', 35}, {'P', 44}, {'Q', 40}, {'B', 19}, {'I', 50}, {'N', 20}, {'O', 48}};

std::size_t spec_length(int byte) {
    for (const auto& e : spec) {
        if (static_cast<unsigned char>(e.type) == byte) return e.length;
    }
    return 0;
}

struct Which {
    int calls = 0;
    char type = 0;

    template <class Message>
    void on(const Message&) {
        ++calls;
        type = Message::type;
    }
};

Bytes message(char type, std::size_t length) {
    Bytes m(length, std::byte{0});
    m.front() = static_cast<std::byte>(type);
    return m;
}

void table_matches_the_spec() {
    static_assert(sizeof(spec) / sizeof(spec[0]) == 23);
    for (int byte = 0; byte < 256; ++byte) {
        CHECK(itch::message_lengths[static_cast<std::size_t>(byte)] == spec_length(byte));
    }
}

void every_type_reaches_its_own_overload() {
    for (const auto& e : spec) {
        Which which;
        itch::Counters counters;
        itch::dispatch(message(e.type, e.length), which, counters);
        CHECK(which.calls == 1);
        CHECK(which.type == e.type);
        CHECK(counters.unknown_type == 0);
        CHECK(counters.wrong_length == 0);

        for (const std::size_t length : {e.length - 1, e.length + 1}) {
            Which none;
            itch::Counters bad;
            itch::dispatch(message(e.type, length), none, bad);
            CHECK(none.calls == 0);
            CHECK(bad.wrong_length == 1);
            CHECK(bad.unknown_type == 0);
        }
    }
}

void every_other_byte_is_unknown() {
    int unknown = 0;
    for (int byte = 0; byte < 256; ++byte) {
        if (spec_length(byte) != 0) continue;
        Which which;
        itch::Counters counters;
        itch::dispatch(message(static_cast<char>(byte), 20), which, counters);
        CHECK(which.calls == 0);
        CHECK(counters.unknown_type == 1);
        CHECK(counters.wrong_length == 0);
        ++unknown;
    }
    CHECK(unknown == 256 - 23);
}

// h and H differ only in case; O is both a message type and an event code
void look_alikes() {
    Which which;
    itch::Counters counters;
    itch::dispatch(message('h', 25), which, counters);
    itch::dispatch(message('H', 21), which, counters);
    CHECK(which.calls == 0);
    CHECK(counters.wrong_length == 2);

    Bytes start_of_messages = message('S', 12);
    start_of_messages.back() = std::byte{'O'};
    itch::Counters clean;
    itch::dispatch(start_of_messages, which, clean);
    CHECK(which.type == 'S');
    CHECK(clean.unknown_event_code == 0);
}

}  // namespace

int main() {
    table_matches_the_spec();
    every_type_reaches_its_own_overload();
    every_other_byte_is_unknown();
    look_alikes();
}
