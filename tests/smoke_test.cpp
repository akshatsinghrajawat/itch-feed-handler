#include <cstdint>
#include <cstdio>

// Field widths from ADR-010. If one of these stops holding, the decoder's reads are wrong.
static_assert(sizeof(std::uint16_t) == 2);
static_assert(sizeof(std::uint32_t) == 4);
static_assert(sizeof(std::uint64_t) == 8);

#if defined(__SANITIZE_ADDRESS__)
#define ITCH_ASAN_ON 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ITCH_ASAN_ON 1
#endif
#endif

int main() {
#if defined(ITCH_EXPECT_SANITIZERS) && !defined(ITCH_ASAN_ON)
    std::puts("sanitizers were requested but AddressSanitizer is not active");
    return 1;
#else
    return 0;
#endif
}
