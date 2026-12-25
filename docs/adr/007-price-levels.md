# ADR-007: Price levels

2026-12-24

Each symbol and side needs its prices in order: the best one after every change, and a price looked up on every add and every emptied level.

From the census of the sample day, counting each side at its own peak:

- 8892 symbols had price levels, 17783 sides between them.
- 99% of sides never held more than 321 levels, about 2.5 KB of entries. The deepest held 4227, about 33 KB.
- The peaks add up to 883,240 levels.

Prices are far more spread out than they are many. From a symbol's lowest price to its highest, both sides together, the median is $11.11. For at least one symbol in ten it is $199,999.98, almost the whole price scale.

Three designs:

- A, `std::map`. A node per level, and a search follows pointers. Kept as the baseline, `MapFastBook`.
- B, a sorted array of 8 byte entries, price and level index, best price last. The search is a binary search over contiguous memory. An insert or erase moves every entry between it and the best price. `FastBook`.
- C, a paged array indexed by price with bitmaps of the occupied slots. Finding a price costs the same at any depth, but the memory depends on how far apart the prices are and not on how many there are. A flat array over a range of $199,999.98 in cents is 20 million slots, 80 MB at 4 bytes a slot, and there are at least 889 such symbols. So it would need pages and a sparse directory above them. I haven't built or measured it.

B's arrays come from one arena. Blocks are powers of two from 8 entries up, with a free list per size. There is no limit per symbol, only the arena as a whole. A freed block serves only its own size, so the arena can run out with space still on the free lists. A side that empties keeps its block. The arena holds 17,039,360 entries. Going by the peaks, the day needs under 3.9 million, counting rounding and outgrown blocks.

I'm using B. On the first 67 minutes of the sample day the fast book took a median 259 ns a message with B and 476 ns with A, about 1.8 times as much, with the same order table and pools under both. p99 and p99.9 were lower with B as well (`docs/benchmark-methodology.md`).

B's weak case is a new price far from the best on a deep side, where it moves thousands of entries. I haven't measured how often that happens or what it costs by itself. I also haven't measured why B is faster; I expect it is the cache, and I haven't counted misses to show it.
