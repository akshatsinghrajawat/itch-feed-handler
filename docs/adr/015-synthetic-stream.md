# ADR-015: Random numbers for the synthetic stream

2026-12-10

The stream tool and the tests need the same bytes for the same seed, and the golden hash in `synthetic_test` only means something if that holds on every compiler and standard library I build with. So the stream uses its own SplitMix64 and a multiply-shift to get a number below n, both plain integer arithmetic.

`std::mt19937` is fully specified, but `std::uniform_int_distribution` is not. The standard doesn't say how it turns engine output into a range, so libstdc++ and libc++ can give different numbers for one seed. Keeping the engine and writing my own range reduction would work too. I didn't, because SplitMix64 is three lines and I would rather not depend on a library engine for a hash I commit.

The reduction has a small bias for n that doesn't divide 2^32. For a few thousand price ticks it is far below anything the stream is used for. Nothing here is a statistical claim.

I checked the hash for seed 1 with GCC and Clang, Debug and Release, and it matched. If another compiler changes it, I'll find out from the test and look at why, instead of updating the constant.
