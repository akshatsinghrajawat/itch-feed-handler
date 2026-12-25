# Benchmark methodology

How I measure, and what came out. The results for W2 are at the end. W1, W3 and W4 haven't been run.

## Workloads

- W1: decode only, the market hours window.
- W2: the same window, decoding and building every symbol's book.
- W3: W2 for one heavy symbol, with the input filtered to it first so its book fits in cache. It shows what the algorithm costs without the memory misses. It is never the headline and never the cost of a feed handler.
- W4: W2 on the synthetic stream, seed 1, 20 million book messages, 1000 symbols. Anyone can reproduce it without the exchange file.

`--book plain`, `--book fast` or `--book fast-map` picks the book for W2, W3 and W4. The last two are the same fast book, with sorted arrays or `std::map` for the price levels (ADR-007).

`--prefetch on`, for the two fast books, reads one message ahead and asks for the order table slot it will need before handling the current one. A replay from memory always has the next message. A live feed has it only if it has already arrived.

The window starts at 9:30 and ends at 16:00 or at 2 GiB, whichever comes first, so on a busy day it is the first part of the session. The pre-market isn't timed, it is mostly directory and status messages. Before every round the book is rebuilt from everything before 9:30, and a round that meets an unknown order inside the window fails.

## What is measured

Throughput is the headline: the whole window between two readings of the time stamp counter, nothing else inside.

Latency is a separate run with a fenced reading on each side of every message, into a fixed histogram. The fences stop the pipeline from overlapping messages, so these figures are an upper bound. The same loop with nothing inside gives the cost of the timer, and it is printed beside them. I don't subtract it; anything near that cost is just bounded by it. Histogram buckets are within 1/32 of the value.

The mean fenced latency should not come out below the time per message from throughput. The results file says whether it did.

Every round ends in a checksum, of the final book or for W1 of the decoded fields, and it has to equal the one from an untimed run, along with the message count. The book's checksum alone wouldn't notice skipped messages whose orders are all gone again by the end.

Allocations inside the timed window are counted through a replaced operator new and printed with the results.

## Machine

i5-1135G7, one pinned core, performance governor, turbo off, the core's other hardware thread offline, and every other program closed:

```
sudo snap stop auto-cpufreq
echo performance | sudo tee /sys/devices/system/cpu/cpu3/cpufreq/scaling_governor
echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo
echo 0 | sudo tee /sys/devices/system/cpu/cpu7/online
```

`sudo snap start auto-cpufreq`, writing 0 to `no_turbo` and 1 to `cpu7/online` put it back. `cpu7` shares a core with `cpu3` on this machine; `thread_siblings_list` says which one does.

`build/` must have `ITCH_SANITIZE=OFF`. The setting is cached and `Release` doesn't clear it, so `bench` refuses to run in a sanitizer build.

## Running

```
cmake -S . -B build
cmake --build build -j
mkdir -p data bench/results
zcat <file>.gz | ./build/cut_window data/prefix.itch data/window.itch
./build/bench w1 --cpu 3 --prefix data/prefix.itch --window data/window.itch --out bench/results/w1.txt
./build/bench w4 --cpu 3 --out bench/results/w4.txt
perf stat -e cycles,ref-cycles,instructions,LLC-load-misses,dTLB-load-misses ./build/bench w2 --cpu 3 --prefix data/prefix.itch --window data/window.itch
```

`data/` holds exchange data and stays out of git. The `perf stat` counts cover the whole process, including loading and rebuilding, so they describe the run and not the timed window alone. W3 also takes `--locate`, one of the busiest from the census.

Before and after comparisons are interleaved, at least three rounds each, same window, with the spread stated. Rounds that don't agree within 1% don't count.

## What flatters these numbers

The window is in memory and replayed flat out, so the caches stay warm in a way they wouldn't for a live feed, which arrives far more slowly and between other work. Nothing here is wire to book or tick to trade, and I don't compare nanoseconds per message with anyone else's machine.

## Results: W2, 25 December 2026

Window: 70,189,870 messages from 9:30 to about 10:37 on the sample day, where it reached 2 GiB. GCC 15.2, `-O3 -march=native -fno-plt`. Three runs of three rounds for each book, taking turns. The files are in `bench/results/`.

| book | ns per message, median of 9 rounds | lowest to highest | million messages a second |
|---|---|---|---|
| `fast`, sorted array levels | 259 | 258 to 262 | 3.86 |
| `fast-map`, `std::map` levels | 476 | 475 to 480 | 2.10 |
| `plain` | 622 | 618 to 627 | 1.61 |

Within a run the rounds agree to 0.7% or better. Across the three runs they differ by up to 1.5%, the third being about 1% slower for every book. That is more than the 1% above, and the differences between books are many times larger.

Fenced latency in ns, the range over the three runs:

| book | p50 | p99 | p99.9 | p99.99 |
|---|---|---|---|---|
| `fast` | 291 to 297 | 846 | 3915 to 4127 | 5926 to 6031 |
| `fast-map` | 436 to 449 | 1587 to 1666 | 4656 to 4761 | 6349 to 8677 |
| `plain` | 582 to 595 | 1851 | 4973 to 5291 | 7618 to 8889 |

`fast` and `fast-map` made no allocations in the window, `plain` made 273,894,036. Every checksum matched.

The longest single message in `plain` took 152 to 156 ms in all three runs. I haven't found out which one or why.

Earlier runs with a browser open and `cpu7` online spread by up to 18%, and I don't use them.

### Prefetching the next order's slot

The same window, build and machine, `fast` only, with `--prefetch` off and on taking turns, three runs of three rounds each.

| | ns per message, median of 9 rounds | lowest to highest | p50 | p99 | p99.9 |
|---|---|---|---|---|---|
| off | 262.2 | 261.5 to 263.0 | 297 | 873 | 3915 |
| on | 225.6 | 224.8 to 225.7 | 231 | 767 | 2698 to 3068 |

That is 14% less time per message, or 16% more messages a second (4.43 million against 3.81). The percentiles are fenced latency in ns. Every checksum matched and there were no allocations in the window. The files are `bench/results/w2-prefetch-*.txt`.

I expect the gain comes from the table slot already being in cache when the lookup runs. I haven't counted cache misses, so that is not shown. I haven't run it with `fast-map`.
