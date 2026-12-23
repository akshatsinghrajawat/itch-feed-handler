#pragma once

#include <stdexcept>
#include <string>

// My own limits running out stops the run and names the limit (ADR-012).

namespace itch {

struct CapacityError : std::runtime_error {
    explicit CapacityError(const std::string& limit)
        : std::runtime_error("capacity reached: " + limit) {}
};

}  // namespace itch
