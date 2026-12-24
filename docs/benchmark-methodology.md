# Benchmark methodology

No results yet. This is how I intend to get them.

## Workloads

- W1: decode only, the market hours window.
- W2: the same window, decoding and building every symbol's book.
- W3: W2 for one heavy symbol, with the input filtered to it first so its book fits in cache. It shows what the algorithm costs without the memory misses. It is never the headline and never the cost of a feed handler.
- W4: W2 on the synthetic stream, seed 1, 20 million book messages, 1000 symbols. Anyone can reproduce it without the exchange file.

`--book plain`, `--book fast` or `--book fast-map` picks the book for W2, W3 and W4. The last two are the same fast book, with sorted arrays or `std::map` for the price levels (ADR-007).

The window starts at 9:30 and ends at 16:00 or at 2 GiB, whichever comes first, so on a busy day it is the first part of the session. The pre-market isn't timed, it is mostly directory and status messages. Before every round the book is rebuilt from everything before 9:30, and a round that meets an unknown order inside the window fails.

## What is measured

Throughput is the headline: the whole window between two readings of the time stamp counter, nothing else inside.

Latency is a separate run with a fenced reading on each side of every message, into a fixed histogram. The fences stop the pipeline from overlapping messages, so these figures are an upper bound. The same loop with nothing inside gives the cost of the timer, and it is printed beside them. I don't subtract it; anything near that cost is just bounded by it. Histogram buckets are within 1/32 of the value.

The mean fenced latency should not come out below the time per message from throughput. The results file says whether it did.

Every round ends in a checksum, of the final book or for W1 of the decoded fields, and it has to equal the one from an untimed run, along with the message count. The book's checksum alone wouldn't notice skipped messages whose orders are all gone again by the end.

Allocations inside the timed window are counted through a replaced operator new and printed with the results.

## Machine

i5-1135G7, one pinned core, performance governor, turbo off:

```
sudo snap stop auto-cpufreq
echo performance | sudo tee /sys/devices/system/cpu/cpu3/cpufreq/scaling_governor
echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo
```

`sudo snap start auto-cpufreq` and writing 0 to `no_turbo` put it back.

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
