# Nasdaq ITCH 5.0

I'm writing a decoder for Nasdaq's TotalView-ITCH 5.0 feed in C++, and on top of it an order book builder that tracks many symbols at once. It's my next project after the order matching engine.

## Where it stands

The BinaryFILE framing, the big-endian readers and the decoders for all 23 message types work and are tested on hand-made bytes. Unknown types and wrong lengths are counted and skipped. A libFuzzer target runs over framing and decoding for ten minutes on every push; that shows it holds up against bad input, not that the values it reads are right. On the first 1 GiB of the compressed sample file my decoders agree with a second parser on every field it compared (details in `docs/data.md`). The work is split into milestones M0 to M9 and every commit subject starts with its milestone, so the history shows the order I did things in.

There is an encoder for 13 of the types, and `gen_synthetic` writes a seeded day of book churn (adds, executions, cancels, deletes, replaces) and replays it to check that it follows its own rules. The round trip tests only show that the encoder and the decoder agree with each other. If I read an offset wrong in the spec, both are wrong in the same way and the tests still pass.

`replay` and `census` read a day in pieces from a file or from standard input, so a `zcat` pipe works and the day never has to exist uncompressed. `replay` only decodes and counts. `census` also keeps a live order table, price levels and every reference and execution number, and writes how many of each message there were, the peak live orders and levels per symbol, and a count for each odd thing the feed does. It isn't a book. It has run over the whole sample day; `docs/data.md` says what it found.

The plain book is written: best bid and ask, depth, a callback when the best changes, and volume per symbol with broken trades taken out. A queue is kept by order reference number, which isn't always the order the adds arrive in (ADR-017). It is tested on hand-built streams and on the synthetic day, where its final queues have to match the generator's own list of live orders. The fast book keeps orders in a preallocated pool behind a flat hash table, and allocates nothing after startup, which a test checks. `compare` runs both books on the same input and stops at the first difference. On the whole sample day they agree. The fast book keeps its price levels in sorted arrays, and a second build of it on `std::map` is there to compare against (ADR-007). The sorted arrays were about 1.8 times as fast, and are what the fast book uses. `validate` runs the plain book over a day and checks where executions land; `docs/validation.md` has what it found and what hasn't been checked. For three symbols, ten levels once a minute match a book somebody else wrote (itch-book).

I'll rewrite this README as parts get built. Until something is built and measured, I won't say it works.

## The two books

The decoder handles all 23 message types in the BinaryFILE format. A book only needs seven of them: Add, Add with MPID, Executed, Executed with Price, Cancel, Delete and Replace.

The plain book is `std::map` plus `std::unordered_map`, and its job is to be obviously correct. The fast book is the one I care about: a flat hash table for orders, a preallocated pool and intrusive queues per price level. I check it against the plain one on the same input.

When the data does something odd, like a cancel for an order the book never saw, the code counts it and keeps going. The counts are part of the output.

## What I'm not doing

A/B feed arbitration, snapshot recovery, multithreaded pipelines, kernel bypass, FPGAs. I couldn't build any of these properly on my own, and I'd rather leave them out than fake them. If I get further, I'll try MoldUDP64 over local UDP multicast, but that's not promised.

## Data

I'm using Nasdaq's sample file for 30 December 2019, about 3.5 GB compressed. I haven't checked its terms of use yet, so I'm not committing any exchange data to the repo, and I'll stream it straight from the `.gz` instead of unpacking it.

## Numbers

The fast book takes a median 259 ns a message, about 3.86 million messages a second, decoding and building every symbol's book on one pinned core of an i5-1135G7 with turbo off. The same book with `std::map` price levels takes 476 ns and the plain book 622 ns. That is the first 67 minutes of trading on the sample day, replayed from memory as fast as it will go, which keeps the caches warmer than a live feed would. Looking one message ahead and prefetching its slot in the order table brings the fast book to 226 ns, against 262 ns without it in the same session. That needs the next message to have arrived already, which a replay from memory always has. It says nothing about tick-to-trade or wire-to-book latency. The method, percentiles and limits are in `docs/benchmark-methodology.md`.

## What could be wrong

Every check I write is written by me, so if I misread the spec, my tests will probably misread it the same way. The second parser and the outside book reduce that risk without removing it: the parser ran on the first 1 GiB of the compressed file, and the book comparison covers three symbols on one day. `docs/validation.md` says how far each check goes.

## Building

You need CMake 3.20 or newer and a C++20 compiler.

```
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

For the sanitizer build add `-DCMAKE_BUILD_TYPE=Debug -DITCH_SANITIZE=ON` to the first command.

The synthetic stream, for example 1 million book messages from seed 1. It prints a hash and the violations the replay found, and exits with 1 if there are any:

```
./build/gen_synthetic 1 1000000 /tmp/day.bin
./build/dump_messages < /tmp/day.bin
./build/replay < /tmp/day.bin
./build/census /tmp/day-census /tmp/day.bin
```

`census` writes `/tmp/day-census.txt` and `/tmp/day-census.csv`. For a real day, stream it:

```
zcat <file>.gz | ./build/census out/census-2019-12-30
```

The fuzzer needs Clang and its runtime:

```
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DITCH_FUZZ=ON
cmake --build build-fuzz -j --target fuzz_decode make_seeds
./build-fuzz/make_seeds corpus
./build-fuzz/fuzz_decode -max_total_time=60 corpus
```
