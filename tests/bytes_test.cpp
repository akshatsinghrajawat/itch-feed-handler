#include <cstddef>
#include <vector>

#include "check.hpp"
#include "itch/bytes.hpp"

namespace {

// exact-size heap buffers, so ASan sees a read one byte past either end
std::vector<std::byte> make(std::initializer_list<unsigned> values) {
    std::vector<std::byte> out;
    for (unsigned v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

void reads_each_width() {
    const auto b = make({0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08});
    CHECK(itch::load_be16(b.data()) == 0x0102u);
    CHECK(itch::load_be32(b.data()) == 0x01020304u);
    CHECK(itch::load_be48(b.data()) == 0x010203040506ull);
    CHECK(itch::load_be64(b.data()) == 0x0102030405060708ull);
}

void reads_at_the_last_valid_offset() {
    const auto b = make({0x00, 0x00, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18});
    const std::byte* end = b.data() + b.size();
    CHECK(itch::load_be16(end - 2) == 0x1718u);
    CHECK(itch::load_be32(end - 4) == 0x15161718u);
    CHECK(itch::load_be48(end - 6) == 0x131415161718ull);
    CHECK(itch::load_be64(end - 8) == 0x1112131415161718ull);
}

void top_bits_survive() {
    const auto b = make({0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8});
    CHECK(itch::load_be16(b.data()) == 0xF1F2u);
    CHECK(itch::load_be32(b.data()) == 0xF1F2F3F4u);
    CHECK(itch::load_be48(b.data()) == 0xF1F2F3F4F5F6ull);
    CHECK(itch::load_be64(b.data()) == 0xF1F2F3F4F5F6F7F8ull);
}

}  // namespace

int main() {
    reads_each_width();
    reads_at_the_last_valid_offset();
    top_bits_survive();
}
