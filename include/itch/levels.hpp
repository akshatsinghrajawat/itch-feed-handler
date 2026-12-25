#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <memory_resource>

#include "itch/capacity.hpp"
#include "itch/pool.hpp"
#include "itch/view.hpp"

// The price index of one side of one symbol, from a price to its level in the pool (ADR-007).
// Two designs behind the same four calls, so the fast book can be built on either.

namespace itch {

struct LevelRef {
    std::uint32_t price;
    std::uint32_t level;
};

// Sorted array, best price last: bids ascending, asks descending. Most changes are near the
// touch, so an insert or erase there moves few entries.
class SortedLevels {
public:
    struct Index {
        std::uint32_t offset = 0;
        std::uint32_t size = 0;
        std::uint32_t capacity = 0;
    };

    // Blocks are powers of two cut from one arena, with a free list for each size. A freed block
    // only serves its own size again, so the arena can run out while free lists hold space.
    SortedLevels(std::size_t max_orders, std::size_t max_symbols)
        : limit_(max_orders * 4 + max_symbols * 2 * smallest),
          entries_(std::make_unique_for_overwrite<LevelRef[]>(limit_)) {
        assert(limit_ < nil);
        free_.fill(nil);
    }

    Index make() noexcept { return {}; }

    // The level of this price. A new entry holds nil, and the caller fills it in.
    std::uint32_t& find_or_insert(Index& index, Side side, std::uint32_t price) {
        std::uint32_t at = position(index, side, price);
        if (at != index.size && data(index)[at].price == price) return data(index)[at].level;
        if (index.size == index.capacity) grow(index);
        LevelRef* first = data(index);
        std::memmove(first + at + 1, first + at, (index.size - at) * sizeof(LevelRef));
        first[at] = {price, nil};
        ++index.size;
        return first[at].level;
    }

    // the price is in the index
    void erase(Index& index, Side side, std::uint32_t price) noexcept {
        const std::uint32_t at = position(index, side, price);
        LevelRef* first = data(index);
        assert(at < index.size && first[at].price == price);
        std::memmove(first + at, first + at + 1, (index.size - at - 1) * sizeof(LevelRef));
        --index.size;
    }

    // nullptr for an empty side
    const LevelRef* best(const Index& index, Side) const noexcept {
        return index.size == 0 ? nullptr : data(index) + index.size - 1;
    }

    // best price first, until f returns false
    template <class Visitor>
    void walk(const Index& index, Side, Visitor&& f) const {
        for (std::uint32_t i = index.size; i != 0; --i) {
            if (!f(data(index)[i - 1])) return;
        }
    }

    std::size_t used() const noexcept { return used_; }

private:
    static constexpr std::uint32_t smallest = 8;

    LevelRef* data(const Index& index) noexcept { return entries_.get() + index.offset; }
    const LevelRef* data(const Index& index) const noexcept {
        return entries_.get() + index.offset;
    }

    // where the price is, or where it would go
    std::uint32_t position(const Index& index, Side side, std::uint32_t price) const noexcept {
        const LevelRef* first = data(index);
        const LevelRef* found = std::partition_point(
            first, first + index.size, [side, price](const LevelRef& e) {
                return side == Side::bid ? e.price < price : e.price > price;
            });
        return static_cast<std::uint32_t>(found - first);
    }

    static std::size_t size_class(std::uint32_t capacity) noexcept {
        return static_cast<std::size_t>(std::countr_zero(capacity / smallest));
    }

    // a free block keeps the next one in its first entry
    void grow(Index& index) {
        const std::uint32_t wanted = index.capacity == 0 ? smallest : index.capacity * 2;
        std::uint32_t offset = free_[size_class(wanted)];
        if (offset != nil) {
            free_[size_class(wanted)] = entries_[offset].level;
        } else {
            if (wanted > limit_ - used_) throw CapacityError("level arena");
            offset = static_cast<std::uint32_t>(used_);
            used_ += wanted;
        }
        if (index.capacity != 0) {
            std::memcpy(entries_.get() + offset, data(index), index.size * sizeof(LevelRef));
            entries_[index.offset].level = free_[size_class(index.capacity)];
            free_[size_class(index.capacity)] = index.offset;
        }
        index.offset = offset;
        index.capacity = wanted;
    }

    std::size_t limit_;
    std::size_t used_ = 0;
    std::unique_ptr<LevelRef[]> entries_;
    // one per value countr_zero can return for 32 bits
    std::array<std::uint32_t, 33> free_{};
};

// std::map, with its nodes from a pool over a buffer of fixed size. The baseline.
class MapLevels {
public:
    // by price, so the best bid is the last one and the best ask the first
    using Index = std::pmr::map<std::uint32_t, std::uint32_t>;

    MapLevels(std::size_t max_orders, std::size_t)
        : bytes_(max_orders * bytes_per_level + slack),
          memory_(std::make_unique_for_overwrite<std::byte[]>(bytes_)),
          arena_(memory_.get(), bytes_, std::pmr::null_memory_resource()),
          nodes_({.max_blocks_per_chunk = 4096, .largest_required_pool_block = 64}, &arena_) {}

    Index make() { return Index(&nodes_); }

    std::uint32_t& find_or_insert(Index& index, Side, std::uint32_t price) {
        return index.try_emplace(price, nil).first->second;
    }

    void erase(Index& index, Side, std::uint32_t price) noexcept { index.erase(price); }

    const LevelRef* best(const Index& index, Side side) const noexcept {
        if (index.empty()) return nullptr;
        const auto& node = side == Side::bid ? *index.rbegin() : *index.begin();
        best_ = {node.first, node.second};
        return &best_;
    }

    template <class Visitor>
    void walk(const Index& index, Side side, Visitor&& f) const {
        if (side == Side::bid) {
            for (auto it = index.rbegin(); it != index.rend(); ++it) {
                if (!f(LevelRef{it->first, it->second})) return;
            }
        } else {
            for (const auto& [price, level] : index) {
                if (!f(LevelRef{price, level})) return;
            }
        }
    }

private:
    // room for a map node plus what the pool resource spends around it
    static constexpr std::size_t bytes_per_level = 64;
    static constexpr std::size_t slack = std::size_t{1} << 20;

    std::size_t bytes_;
    std::unique_ptr<std::byte[]> memory_;
    std::pmr::monotonic_buffer_resource arena_;
    std::pmr::unsynchronized_pool_resource nodes_;
    mutable LevelRef best_{};
};

}  // namespace itch
