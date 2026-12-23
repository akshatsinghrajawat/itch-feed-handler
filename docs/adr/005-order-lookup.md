# ADR-005: Finding an order by its reference number

2026-12-23

Every E, C, X, D and U starts with this lookup. I use one open-addressed table from the reference number to a pool index, with linear probing and a power of two size. It is sized once, at twice the order capacity or more, so it is never more than half full and a miss always reaches an empty slot.

Deleting shifts later entries back into the hole. Tombstones would pile up over a day with far more deletes than live orders. Reference 0 marks an empty slot, and the book rejects it before it gets here.

`std::unordered_map` allocates a node per order, which rules it out. An array indexed by the reference number needs no hashing, but the census counted 140 million distinct references against 1.9 million live at the peak, so it would be mostly holes. I haven't measured that choice.

The hash is the SplitMix64 finaliser. Capacity is the census peak of 1,924,078 times two, rounded up to 4,194,304.
