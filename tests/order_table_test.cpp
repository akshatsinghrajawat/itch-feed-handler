#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <unordered_map>

#include "check.hpp"
#include "itch/order_table.hpp"
#include "itch/pool.hpp"
#include "synthetic.hpp"

namespace {

// every key lands where its low bits say, to build long runs on purpose
struct Identity {
    std::uint64_t operator()(std::uint64_t x) const noexcept { return x; }
};

template <class Hash>
void churn(std::uint64_t seed, std::size_t capacity, std::uint32_t keys) {
    itch::OrderTable<Hash> table(capacity);
    std::unordered_map<std::uint64_t, std::uint32_t> expected;
    synthetic::Rng rng(seed);
    for (int step = 0; step < 200'000; ++step) {
        const std::uint64_t key = 1 + rng.below(keys);
        if (rng.below(2) == 0 && expected.size() < capacity) {
            if (expected.try_emplace(key, step).second) {
                table.insert(key, static_cast<std::uint32_t>(step));
            }
        } else {
            CHECK(table.erase(key) == (expected.erase(key) == 1));
        }
        CHECK(table.size() == expected.size());
        // the key just touched every time, all of them now and then
        const std::uint32_t* found = table.find(key);
        CHECK((found != nullptr) == expected.contains(key));
        if (step % 97 == 0) {
            for (std::uint64_t k = 1; k <= keys; ++k) {
                const std::uint32_t* at = table.find(k);
                const auto it = expected.find(k);
                CHECK(it == expected.end() ? at == nullptr : at != nullptr && *at == it->second);
            }
        }
    }
}

// with 8 slots, 7 and 15 start in the last one and the run wraps to the front
void erase_across_the_end() {
    itch::OrderTable<Identity> table(4);
    CHECK(table.slots() == 8);
    table.insert(7, 1);
    table.insert(15, 2);
    table.insert(8, 3);  // home 0, pushed to 1
    CHECK(table.erase(7));
    CHECK(*table.find(15) == 2 && *table.find(8) == 3 && table.find(7) == nullptr);
}

void full_table() {
    itch::OrderTable<> table(8);
    for (std::uint64_t k = 1; k <= 8; ++k) table.insert(k, 0);
    CHECK(table.find(999) == nullptr);  // half empty, so a miss ends
    bool threw = false;
    try {
        table.insert(9, 0);
    } catch (const itch::CapacityError&) {
        threw = true;
    }
    CHECK(threw && table.size() == 8);
    CHECK(table.find(0) == nullptr && !table.erase(0));
}

struct Node {
    std::uint32_t next;
};

void pool_reuses_and_runs_out() {
    itch::Pool<Node, &Node::next> pool(2, "test nodes");
    const std::uint32_t a = pool.allocate();
    const std::uint32_t b = pool.allocate();
    CHECK(a != b);
    bool threw = false;
    try {
        pool.allocate();
    } catch (const itch::CapacityError&) {
        threw = true;
    }
    CHECK(threw);
    pool.release(a);
#ifndef NDEBUG
    CHECK(!pool.live(a) && pool.live(b));
#endif
    CHECK(pool.allocate() == a);
}

}  // namespace

int main() {
    erase_across_the_end();
    full_table();
    pool_reuses_and_runs_out();
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
        churn<itch::MixHash>(seed, 64, 100);
        churn<Identity>(seed, 64, 300);
    }
    std::puts("ok");
}
