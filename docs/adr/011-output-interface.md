# ADR-011: What a book shows the outside

2026-12-07

The reference book, the fast book, the differential harness and the benchmarks all read book state. If they read it in different ways, a difference between the two books could come from the reading and not from the book. So both books show the same four things:

- best bid and best ask for a stock locate
- the top N levels of a side
- a callback, passed as a template parameter, that fires at most once per message, and only when the touched symbol's bid price, bid quantity, ask price or ask quantity changed
- per-symbol statistics

A replace (U) takes the best bid and ask first, makes the whole change, then fires at most once. Nobody outside the book sees the moment between removing the old order and adding the new one.

I didn't use a virtual interface or `std::function` for the callback. That's a cost on every message, and the book type is known at compile time anyway.

Nothing measured here yet. If the harness turns out to need something else, I'll change this and say why.
