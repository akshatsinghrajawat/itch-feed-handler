#pragma once

#include <cstdint>

namespace itch {

struct Counters {
    std::uint64_t truncated_frames = 0;
    std::uint64_t msg_after_end_of_messages = 0;
    std::uint64_t wrong_length = 0;
    std::uint64_t unknown_type = 0;
    std::uint64_t price_above_max = 0;
    std::uint64_t unknown_event_code = 0;
};

}  // namespace itch
