# ADR-009: Memory is decided at startup

2026-12-23

The fast book allocates everything when it is built. Running out of anything stops the run with the name of the limit. Nothing grows quietly in the middle of a day.

- Orders: 4,194,304, from the census peak (ADR-005). Price levels get the same number, because a level holds at least one order.
- Symbols: 16,384.
- Match records, for broken trades: 16,777,216. I haven't counted how many a day needs.

The price index is still `std::map` (ADR-007 is open). Its nodes come from a pool resource over a buffer of fixed size, so it doesn't call operator new either. The buffer allows 64 bytes a level, and a test fills every order onto its own level to check that it lasts.

The level and match buffers aren't written at startup, so the pages are only touched as they are used. That keeps the resident size down and means page faults happen during the run.
