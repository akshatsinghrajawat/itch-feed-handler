#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "itch/capacity.hpp"

namespace itch {

inline constexpr std::uint32_t nil = 0xFFFFFFFF;

// Nodes allocated once, handed out by index. A free node keeps the next free one in Link.
template <class Node, std::uint32_t Node::*Link>
class Pool {
public:
    Pool(std::size_t capacity, const char* name) : nodes_(capacity), name_(name) {
        assert(capacity < nil);
#ifndef NDEBUG
        live_.assign(capacity, false);
#endif
    }

    std::uint32_t allocate() {
        std::uint32_t i = free_;
        if (i != nil) {
            free_ = nodes_[i].*Link;
        } else {
            if (used_ == nodes_.size()) throw CapacityError(name_);
            i = static_cast<std::uint32_t>(used_++);
        }
#ifndef NDEBUG
        live_[i] = true;
#endif
        return i;
    }

    void release(std::uint32_t i) noexcept {
        assert(live(i));
        nodes_[i].*Link = free_;
        free_ = i;
#ifndef NDEBUG
        live_[i] = false;
#endif
    }

#ifndef NDEBUG
    // catches an index that outlived its node
    bool live(std::uint32_t i) const noexcept { return i < live_.size() && live_[i]; }
#endif

    Node& operator[](std::uint32_t i) noexcept {
        assert(live(i));
        return nodes_[i];
    }
    const Node& operator[](std::uint32_t i) const noexcept {
        assert(live(i));
        return nodes_[i];
    }

private:
    std::vector<Node> nodes_;
    const char* name_;
    std::uint32_t free_ = nil;
    std::size_t used_ = 0;  // nodes past this one have never been handed out
#ifndef NDEBUG
    std::vector<bool> live_;
#endif
};

}  // namespace itch
