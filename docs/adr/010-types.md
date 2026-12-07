# ADR-010: Integer types

2026-12-07

The wire widths are fixed, and a type narrower than the wire loses data without telling anyone. A wider type costs bytes in the order node, which I care about for the fast book. So each quantity gets the width the spec gives it:

- Price: `uint32_t`. Price(4) has a stated maximum of 200,000.0000, which is 0x77359400 and fits.
- Shares on an order: `uint32_t`. A, F, E, C, X, U and P use 4 bytes.
- Shares on a cross: `uint64_t`. Q and the two share fields in I use 8 bytes.
- Every volume total: `uint64_t`. They add up shares over a whole day.
- Order reference and match number: `uint64_t`.
- Timestamp: `uint64_t`, see ADR-013.

A price above the stated maximum is kept as it is and counted. I don't reject it.

Prices could be floating point, but they're integers with implied decimals and compare exactly as integers. The widths come from the "Data Types" section and sections 1.3.1 to 1.6 of the spec (see docs/spec.md).
