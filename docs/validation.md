# Validation

What has been checked against the real day, and what each check can and can't catch. Where it says "not run", I haven't run it.

My tests share one reading of the spec, mine. Only four things here can show that the reading is wrong: the second parser on the decoders, where executions land against the best price, the head of queue count, and a comparison with a book somebody else built.

## Commands

```
cmake -S . -B build
cmake --build build -j
mkdir -p out
zcat <file>.gz | ./build/validate out/day --symbols <A>,<B>,<C>
```

`out/day.txt` has the totals. `out/day-samples.txt` has single messages and `out/day-top10.csv` has ten levels of the three symbols every minute from 9:30 to 16:00. The last two are exchange data and `out/` is ignored by git.

## Decoders against a second parser

Run on the first 1 GiB of the compressed file, no differences. The command is in `docs/data.md`. It says nothing about the book.

## Fast book against the reference book

```
./build/compare --synthetic 10 10000000
zcat <file>.gz | ./build/compare
```

Ten synthetic seeds of ten million book messages each show no difference. Neither does the whole sample day, 268744780 messages, with a peak of 2045 MiB.

It compares the best bid and ask, order count, total shares and the callback after every message, and every order in queue order every million messages. It shows the fast book does what the plain one does. It says nothing about whether either has read the spec correctly. The synthetic stream keeps only a few thousand orders live, far fewer than the real day.

## Anomaly counts

The whole sample day, `validate` with three symbols: it reached the end, took 844 seconds and peaked at 1248 MiB. Every decoder counter is zero. So is every anomaly except these two:

| counter | count |
|---|---|
| crossed_in_market_hours | 642 |
| duplicate_match | 4324 |

No order is live at the end. The census found the same 4324 repeated match numbers (ADR-016).

The 642 are messages that left a book locked or crossed, not 642 separate episodes. The first is a C just after a halt cross, with the stock already marked as trading while the auction's fills were still arriving. I haven't checked the others.

Catches state that goes wrong visibly: a reference the book doesn't know, more shares taken than an order had, a locked or crossed book while trading. It can't catch an error that stays consistent with itself.

## Executions at the best price

For each E and C on a live order: was the order at the best price of its side just before the message.

| message | at the best | behind it |
|---|---|---|
| E | 5722824 | 0 |
| C | 99644 | 273 |

The C examples I looked at are non-printable fills at a halt or IPO reopening, where the book is crossed and the auction takes orders from both sides. I haven't classified all 273.

A wrong price or side in the book would show up here. It says nothing about share counts.

## Head of queue

For each E: was the order first in line at its price, with the line in reference order (ADR-017). All 5722824 were. With the line in arrival order, 10565 of them aren't.

This checks the queue against what the exchange actually did. The ordering rule was taken from the sample day's executions, so a low count on that day isn't independent support for it. Another day would be.

## Outside comparison

Not done. I have neither vendor data nor another builder's output for this day yet.

It is the only check here on share counts at each level that doesn't rest on my own code.
