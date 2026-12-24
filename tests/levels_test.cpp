#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "check.hpp"
#include "itch/levels.hpp"
#include "synthetic.hpp"

namespace {

using itch::LevelRef;
using itch::Side;
using itch::SortedLevels;

std::vector<std::uint32_t> prices(const SortedLevels& levels, const SortedLevels::Index& index,
                                  Side side) {
    std::vector<std::uint32_t> out;
    levels.walk(index, side, [&](const LevelRef& e) {
        out.push_back(e.price);
        return true;
    });
    return out;
}

void add(SortedLevels& levels, SortedLevels::Index& index, Side side, std::uint32_t price) {
    std::uint32_t& slot = levels.find_or_insert(index, side, price);
    if (slot == itch::nil) slot = price + 1;
}

void best_price_comes_first() {
    SortedLevels levels(64, 1);
    SortedLevels::Index bids = levels.make();
    SortedLevels::Index asks = levels.make();
    for (const std::uint32_t price : {300u, 100u, 200u, 100u}) {
        add(levels, bids, Side::bid, price);
        add(levels, asks, Side::ask, price);
    }
    CHECK((prices(levels, bids, Side::bid) == std::vector<std::uint32_t>{300, 200, 100}));
    CHECK((prices(levels, asks, Side::ask) == std::vector<std::uint32_t>{100, 200, 300}));
    CHECK(levels.best(bids, Side::bid)->level == 301);
    levels.erase(bids, Side::bid, 300);
    levels.erase(asks, Side::ask, 200);
    CHECK((prices(levels, bids, Side::bid) == std::vector<std::uint32_t>{200, 100}));
    CHECK((prices(levels, asks, Side::ask) == std::vector<std::uint32_t>{100, 300}));
}

void an_outgrown_block_is_reused() {
    SortedLevels levels(64, 4);
    SortedLevels::Index first = levels.make();
    SortedLevels::Index second = levels.make();
    for (std::uint32_t price = 1; price <= 9; ++price) add(levels, first, Side::bid, price);
    CHECK(levels.used() == 8 + 16);
    add(levels, second, Side::bid, 1);
    CHECK(levels.used() == 8 + 16);
    CHECK(second.offset == 0);
}

void a_full_arena_is_named() {
    SortedLevels levels(4, 1);  // 32 entries: blocks of 8 and 16 fit, one of 32 doesn't
    SortedLevels::Index index = levels.make();
    std::string what;
    std::uint32_t price = 1;
    try {
        for (; price <= 100; ++price) add(levels, index, Side::bid, price);
    } catch (const itch::CapacityError& e) {
        what = e.what();
    }
    CHECK(what == "capacity reached: level arena");
    CHECK(price == 17);
    CHECK(prices(levels, index, Side::bid).size() == 16);
}

// many sides growing and shrinking against std::map, so a block handed out twice shows
void agrees_with_a_map() {
    constexpr std::size_t sides = 16;
    SortedLevels levels(4096, sides);
    std::vector<SortedLevels::Index> indexes(sides);
    std::vector<std::map<std::uint32_t, std::uint32_t>> maps(sides);
    synthetic::Rng rng(1);
    for (int step = 0; step < 200'000; ++step) {
        const std::size_t s = rng.below(sides);
        const Side side = s % 2 == 0 ? Side::bid : Side::ask;
        const std::uint32_t price = 1 + rng.below(s < 2 ? 2000 : 100);
        if (maps[s].contains(price) && rng.below(2) == 0) {
            levels.erase(indexes[s], side, price);
            maps[s].erase(price);
        } else {
            add(levels, indexes[s], side, price);
            maps[s].emplace(price, price + 1);
        }
        if (step % 1000 != 0) continue;
        for (std::size_t i = 0; i < sides; ++i) {
            const Side of = i % 2 == 0 ? Side::bid : Side::ask;
            std::vector<std::uint32_t> expected;
            for (const auto& entry : maps[i]) expected.push_back(entry.first);
            if (of == Side::bid) expected = {expected.rbegin(), expected.rend()};
            CHECK(prices(levels, indexes[i], of) == expected);
        }
    }
}

}  // namespace

int main() {
    best_price_comes_first();
    an_outgrown_block_is_reused();
    a_full_arena_is_named();
    agrees_with_a_map();
    std::puts("ok");
}
