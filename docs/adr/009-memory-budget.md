# ADR-009: Memory is decided at startup

2026-12-23

The fast book allocates everything when it is built. Running out of anything stops the run with the name of the limit. Nothing grows quietly in the middle of a day.

- Orders: 4,194,304, from the census peak (ADR-005). Price levels get the same number, because a level holds at least one order.
- Symbols: 16,384.
- Match records, for broken trades: 16,777,216. I haven't counted how many a day needs.

The price levels live in one arena of 8 byte entries (ADR-007): four for every order in the capacity, and the smallest block for both sides of every symbol. A side keeps the largest block it has needed, so the demand is closer to the sum of each side's peak than to what is live at one time. When the arena is used up the run stops.

The `std::map` variant takes its nodes from a pool resource over a buffer of fixed size, 64 bytes a level.

The level and match buffers aren't written at startup, so the pages are only touched as they are used. That keeps the resident size down and means page faults happen during the run.
