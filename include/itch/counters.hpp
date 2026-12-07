#pragma once

#include <cstdint>

namespace itch {

struct Counters {
    std::uint64_t truncated_frames = 0;
    std::uint64_t msg_after_end_of_messages = 0;
};

}  // namespace itch
