#include <cstddef>

#include "check.hpp"
#include "consume.hpp"
#include "fixtures.hpp"

namespace {

Bytes framed(const Bytes& m) {
    Bytes out{static_cast<std::byte>(m.size() >> 8), static_cast<std::byte>(m.size() & 0xFF)};
    out.insert(out.end(), m.begin(), m.end());
    return out;
}

// the file stops early
void cut_files(const Bytes& fixture) {
    const Bytes whole = framed(fixture);
    for (std::size_t length = 0; length <= whole.size(); ++length) {
        consume(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(length)));
    }
}

// the prefix agrees with the bytes, but the message is short
void short_messages(const Bytes& fixture) {
    for (std::size_t length = 1; length < fixture.size(); ++length) {
        const Bytes part(fixture.begin(), fixture.begin() + static_cast<std::ptrdiff_t>(length));
        Sink sink;
        itch::Counters counters;
        itch::dispatch(part, sink, counters);
        CHECK(sink.calls == 0);
        CHECK(counters.wrong_length == 1);
        consume(framed(part));
    }
}

// every value of every byte, length prefix included
void one_byte_changed(const Bytes& fixture) {
    const Bytes whole = framed(fixture);
    for (std::size_t at = 0; at < whole.size(); ++at) {
        for (int value = 0; value < 256; ++value) {
            Bytes changed = whole;
            changed[at] = static_cast<std::byte>(value);
            consume(changed);
        }
    }
}

}  // namespace

int main() {
    CHECK(golden::all.size() == 23);
    for (const Bytes* fixture : golden::all) {
        cut_files(*fixture);
        short_messages(*fixture);
        one_byte_changed(*fixture);
    }
}
