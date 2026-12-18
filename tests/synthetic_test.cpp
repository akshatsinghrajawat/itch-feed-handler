#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include "check.hpp"
#include "itch/encode.hpp"
#include "itch/framing.hpp"
#include "synthetic.hpp"

namespace {

using Stream = std::vector<std::byte>;

void deterministic() {
    const synthetic::Options options{.seed = 5, .churn = 5000};
    CHECK(synthetic::make_stream(options) == synthetic::make_stream(options));
    CHECK(synthetic::make_stream(options) != synthetic::make_stream({.seed = 6, .churn = 5000}));
}

// If this changes, either the stream changed on purpose or something stopped being portable.
void golden_hash() {
    const auto stream = synthetic::make_stream({.seed = 1, .churn = 20'000});
    CHECK(synthetic::fnv1a(stream) == 0xde6db98872b35456ull);
}

void shape() {
    const synthetic::Options options{.seed = 3, .churn = 20'000, .symbols = 10};
    const Stream stream = synthetic::make_stream(options);

    itch::FrameReader reader(stream);
    itch::Session session;
    itch::Counters counters;
    std::set<char> types;
    std::uint64_t messages = 0;
    char first = 0;
    char last = 0;

    for (;;) {
        const auto frame = reader.next();
        session.observe(frame, counters);
        if (frame.status != itch::FrameStatus::message) {
            CHECK(frame.status == itch::FrameStatus::end_marker);
            break;
        }
        const char type = static_cast<char>(frame.message[0]);
        if (messages == 0) first = type == 'S' ? static_cast<char>(frame.message[11]) : type;
        last = type == 'S' ? static_cast<char>(frame.message[11]) : type;
        types.insert(type);
        ++messages;
    }
    session.finish(counters);

    CHECK(first == 'O');
    CHECK(last == 'C');
    CHECK(session.complete() && session.saw_zero_terminator());
    CHECK(reader.consumed() == stream.size());
    // O, the directories, S, Q, the churn, M, E, C
    CHECK(messages == 1 + 10 + 1 + 1 + 20'000 + 1 + 1 + 1);
    CHECK((types == std::set<char>{'S', 'R', 'A', 'F', 'E', 'C', 'X', 'D', 'U'}));
    CHECK(counters.wrong_length == 0 && counters.unknown_type == 0);
}

void coherent() {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        const auto stream = synthetic::make_stream({.seed = seed, .churn = 20'000});
        CHECK(synthetic::check(stream).total() == 0);
    }
}

// The check has to notice a broken stream, or a clean result on the real one means nothing.

template <class Message>
void append(Stream& out, const Message& m) {
    const auto wire = itch::encode(m);
    out.push_back(std::byte{0});
    out.push_back(static_cast<std::byte>(wire.size()));
    out.insert(out.end(), wire.begin(), wire.end());
}

std::uint64_t clock_ = 0;

itch::Header at(std::uint16_t locate) { return {locate, 0, ++clock_}; }

itch::AddOrder add(std::uint64_t reference, std::uint32_t shares) {
    return {at(1), reference, 'B', shares, {'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '}, 1000000};
}

itch::OrderExecuted execute(std::uint64_t reference, std::uint32_t shares,
                            std::uint64_t match, std::uint16_t locate = 1) {
    return {at(locate), reference, shares, match};
}

// a two symbol day around whatever the caller puts between Q and M
template <class Book>
Stream day(Book&& book, bool close = true) {
    clock_ = 0;
    Stream out;
    append(out, itch::SystemEvent{at(0), 'O'});
    for (const std::uint16_t locate : std::array<std::uint16_t, 2>{1, 2}) {
        append(out, itch::StockDirectory{at(locate), {'Z', 'V', 'Z', 'Z', 'T', ' ', ' ', ' '}, 'Q',
                                         'N', 100, 'N', 'C', {'Z', ' '}, 'P', 'N', ' ', '1', 'N',
                                         0, 'N'});
    }
    append(out, itch::SystemEvent{at(0), 'S'});
    append(out, itch::SystemEvent{at(0), 'Q'});
    book(out);
    append(out, itch::SystemEvent{at(0), 'M'});
    append(out, itch::SystemEvent{at(0), 'E'});
    if (close) append(out, itch::SystemEvent{at(0), 'C'});
    out.push_back(std::byte{0});
    out.push_back(std::byte{0});
    return out;
}

void detects_what_it_should() {
    const auto clean = day([](Stream& s) {
        append(s, add(10, 300));
        append(s, execute(10, 100, 1));
        append(s, itch::OrderCancel{at(1), 10, 50});
        append(s, itch::OrderDelete{at(1), 10});
    });
    CHECK(synthetic::check(clean).total() == 0);

    auto only = [](const Stream& stream, std::uint64_t synthetic::Violations::*field) {
        const auto v = synthetic::check(stream);
        CHECK(v.*field == 1);
        CHECK(v.total() == 1);
    };

    using V = synthetic::Violations;
    only(day([](Stream& s) { append(s, execute(10, 1, 1)); }), &V::unknown_reference);
    only(day([](Stream& s) {
             append(s, add(10, 100));
             append(s, execute(10, 101, 1));
         }),
         &V::bad_shares);
    only(day([](Stream& s) {
             append(s, add(10, 100));
             append(s, itch::OrderDelete{at(1), 10});
             append(s, itch::OrderDelete{at(1), 10});
         }),
         &V::unknown_reference);
    only(day([](Stream& s) {
             append(s, add(10, 100));
             append(s, itch::OrderDelete{at(1), 10});
             append(s, add(10, 100));
         }),
         &V::reused_reference);
    only(day([](Stream& s) {
             append(s, add(10, 100));
             append(s, execute(10, 1, 1, 2));
         }),
         &V::locate_mismatch);
    only(day([](Stream& s) {
             auto a = add(10, 100);
             a.header.stock_locate = 3;
             append(s, a);
         }),
         &V::unknown_locate);
    only(day([](Stream& s) {
             append(s, add(10, 300));
             append(s, execute(10, 1, 7));
             append(s, execute(10, 1, 7));
         }),
         &V::reused_match);
    only(day([](Stream& s) {
             append(s, add(10, 300));
             append(s, itch::OrderExecutedWithPrice{at(1), 10, 1, 1, 'Z', 5});
         }),
         &V::bad_printable);
    only(day([](Stream& s) {
             append(s, add(10, 300));
             append(s, itch::OrderDelete{{1, 0, 1}, 10});
         }),
         &V::timestamp);
    only(day([](Stream&) {}, false), &V::sequence);
}

}  // namespace

int main() {
    deterministic();
    golden_hash();
    shape();
    coherent();
    detects_what_it_should();
}
