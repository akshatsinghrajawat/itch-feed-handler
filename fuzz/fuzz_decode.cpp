#include <cstddef>
#include <cstdint>

#include "consume.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    consume({reinterpret_cast<const std::byte*>(data), size});
    return 0;
}
