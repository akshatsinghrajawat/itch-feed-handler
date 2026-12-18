# ADR-013: Timestamps

2026-12-07

A timestamp is six bytes of nanoseconds since midnight, and there is no six-byte integer in C++. I read the bytes with explicit shifts into a `uint64_t` and keep the value as it is. There is no conversion to wall-clock time anywhere, and the date comes from the file name, since the feed doesn't carry it.

The replay counts messages whose timestamp is lower than the one before, because nothing in the spec promises the feed is monotonic. A decoder sees one message at a time and can't know the previous one, so the counter lives in `tools/census.hpp`.

I could read eight bytes and mask off the top two, but in the 12-byte messages (S and W) that reads one byte past the end of the message. `std::chrono` types would work, but nothing here needs a date.

Six bytes hold up to 2^48 - 1 nanoseconds, which is far more than a day. The "Data Types" section of the spec gives the unit.
