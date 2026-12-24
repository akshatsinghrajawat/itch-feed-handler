# ADR-007: Price levels

2026-12-24

Each symbol and side needs its prices in order: the best one after every change, and a price looked up on every add and every emptied level.

On the sample day the deepest side reached 4227 levels.

Three designs:

- A, `std::map`. A node per level, and a search follows pointers. Kept as the baseline, `MapFastBook`.
- B, a sorted array of 8 byte entries, price and level index, best price last. The search is a binary search over contiguous memory. An insert or erase moves every entry between it and the best price. `FastBook`.
- C, a paged array indexed by price with bitmaps of the occupied slots. Finding a price costs the same at any depth, but the memory depends on how far apart the prices are and not on how many there are. I haven't built or measured it.

B's arrays come from one arena. Blocks are powers of two from 8 entries up, with a free list per size. There is no limit per symbol, only the arena as a whole. A freed block serves only its own size, so the arena can run out with space still on the free lists. A side that empties keeps its block.

A is what I have to beat. B's weak case is a new price far from the best on a deep side, where it moves thousands of entries. I haven't measured how often that happens, and I haven't timed either one on a pinned core, so this isn't decided.
