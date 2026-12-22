# Data

What I know about the sample file. Where it says "not checked", I haven't checked it. I'll fill these in as I go and commit each change separately.

**The file.** The day is 30 December 2019. Another project lists the day files under `https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/`, but I haven't opened that listing myself, so the download location, the file name and the SHA-256 are all not recorded yet. It should be around 3.5 GB compressed, going by that project, and I haven't measured it. The uncompressed size is not measured either. The same project reports 268,744,780 messages for the day. I'll compare that with my own count after M3.

**Terms of use.** Unresolved. I haven't found a usage notice for the sample directory. Nasdaq's website terms restrict copying, distributing and creating derivative works, and I don't know whether they cover these files. No exchange data goes in this repo and I won't publish per-symbol results.

**Disk.** Not measured. I stream the file from the `.gz` and never store it uncompressed.

**Outside data for the book comparison.** Top-ten-level data from a vendor for 2019-12-30 on three symbols: cost, terms and availability not checked. Official closing prices for that day: not checked. That one is only a bonus check.

**Decoder cross-check.** `tools/dump_messages` prints the first 100 messages of each type with the values my decoders read, plus per-type totals and the error counters for the whole input, and `tools/crosscheck.py` parses the same bytes with [itchfeed](https://github.com/bbalouki/itch) 1.6.4 and compares every field. Run on the first 1 GiB of the compressed file: no differences and all error counters zero. B, W, h, N and O don't appear in that part, so they are still unchecked on real data.

```
python3 -m venv .venv
.venv/bin/pip install itchfeed==1.6.4
zcat data/prefix-1g.gz | ./build/dump_messages | .venv/bin/python tools/crosscheck.py
```

**Replay and census.** `tools/replay` reads a file or standard input to the end marker and prints the per-type totals, the decoder's error counters, run time and peak memory. `tools/census` does the same and also writes a summary and a CSV with one row per stock locate: peak live orders and price levels, price range, whether the symbol had an R message, and a count for every anomaly I can check without a book. `crossed_in_market_hours` and `head_of_queue_miss` wait for the reference book. Neither tool has run on the real file. Memory for a full day is not measured: the census keeps every reference number it has seen and every execution's match number, so that is what I expect to be big. If it doesn't fit, I'll find out from the peak memory line.

```
zcat <file>.gz | /usr/bin/time -v ./build/replay
zcat <file>.gz | /usr/bin/time -v ./build/census out/census-2019-12-30
```

## Commands

```
df -h ~
sha256sum <file>.gz
zcat <file>.gz | wc -c
```

The last one reads the whole file and takes a while.

For development I cut a 1 GB prefix and keep it under `data/`, which git ignores:

```
mkdir -p data
head -c 1G <file>.gz > data/prefix-1g.gz
zcat data/prefix-1g.gz | head -c 100
```

`zcat` complains about an unexpected end of file on a cut prefix. The data before the cut still comes out.
