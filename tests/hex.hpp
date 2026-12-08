#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

#include "check.hpp"

using Bytes = std::vector<std::byte>;

// spaces are only there so the fields can be read against the spec table
inline Bytes hex(std::string_view text) {
    const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    Bytes out;
    int high = -1;
    for (const char c : text) {
        if (c == ' ') continue;
        if (high < 0) {
            high = nibble(c);
        } else {
            out.push_back(static_cast<std::byte>(high * 16 + nibble(c)));
            high = -1;
        }
    }
    CHECK(high < 0);
    return out;
}
