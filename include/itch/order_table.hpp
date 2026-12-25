#pragma once

#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "itch/capacity.hpp"

// Order reference number to pool index (ADR-005). Linear probing, at most half full.

namespace itch {

struct MixHash {
    std::uint64_t operator()(std::uint64_t x) const noexcept {
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }
};

template <class Hash = MixHash>
class OrderTable {
public:
    explicit OrderTable(std::size_t max_orders)
        : slots_(std::bit_ceil(max_orders) * 2), mask_(slots_.size() - 1), max_(max_orders) {}

    // Key 0 marks an empty slot. No order has reference 0.
    const std::uint32_t* find(std::uint64_t key) const noexcept {
        if (key == 0) return nullptr;
        for (std::size_t i = home(key);; i = (i + 1) & mask_) {
            if (slots_[i].key == key) return &slots_[i].value;
            if (slots_[i].key == 0) return nullptr;
        }
    }

    // Only asks for the cache line a lookup of this key would start at.
    void prefetch(std::uint64_t key) const noexcept { __builtin_prefetch(&slots_[home(key)]); }

    // the caller has checked that the key isn't there
    void insert(std::uint64_t key, std::uint32_t value) {
        assert(key != 0 && find(key) == nullptr);
        if (size_ == max_) throw CapacityError("live orders");
        std::size_t i = home(key);
        while (slots_[i].key != 0) i = (i + 1) & mask_;
        slots_[i] = {key, value};
        ++size_;
    }

    bool erase(std::uint64_t key) noexcept {
        if (key == 0) return false;
        std::size_t hole = home(key);
        while (slots_[hole].key != key) {
            if (slots_[hole].key == 0) return false;
            hole = (hole + 1) & mask_;
        }
        // I shift entries back instead of leaving tombstones, so probes don't grow over a day.
        // An entry may move into the hole only if the hole isn't before its home slot.
        for (std::size_t i = (hole + 1) & mask_; slots_[i].key != 0; i = (i + 1) & mask_) {
            if (((i - home(slots_[i].key)) & mask_) >= ((i - hole) & mask_)) {
                slots_[hole] = slots_[i];
                hole = i;
            }
        }
        slots_[hole] = {};
        --size_;
        return true;
    }

    std::size_t size() const noexcept { return size_; }
    std::size_t slots() const noexcept { return slots_.size(); }

private:
    struct Slot {
        std::uint64_t key = 0;
        std::uint32_t value = 0;
    };

    std::size_t home(std::uint64_t key) const noexcept {
        return static_cast<std::size_t>(Hash{}(key)) & mask_;
    }

    std::vector<Slot> slots_;
    std::size_t mask_;
    std::size_t max_;
    std::size_t size_ = 0;
};

}  // namespace itch
