# ADR-014: One thread

2026-12-07

Everything runs on one thread pinned to one core, in v0.1 and v1.0. There is no queue between decoding and the book.

The program reads a file and applies messages in order, and benchmark numbers only mean something if the thread isn't moved around or interrupted by other work of mine. I did think about a decode thread feeding a book thread through a single-producer single-consumer queue. I'm leaving it out because I can't defend a lock-free queue I wrote alone, and it would make the per-message timings harder to explain. It is on the list of things the README says I'm not doing.

This is a scope decision, not something I measured.
