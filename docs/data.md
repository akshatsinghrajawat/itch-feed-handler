# Data

What I know about the sample file. Where it says "not checked", I haven't checked it. I'll fill these in as I go and commit each change separately.

**The file.** The day is 30 December 2019, file `12302019.NASDAQ_ITCH50.gz` from `https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/`. It is 3,524,013,057 bytes compressed and 8,251,407,909 bytes uncompressed, and it passes gzip's integrity check. SHA-256 is `ef03df46a27e6bda4dead017f84c2e3979df7211f02c7868b51d53fceb99c689`. I haven't compared it with Nasdaq's MD5 file. Another project reports 268,744,780 messages for the day. My census counts the same.

**Terms of use.** Unresolved. I haven't found a usage notice for the sample directory. Nasdaq's website terms restrict copying, distributing and creating derivative works, and I don't know whether they cover these files. No exchange data goes in this repo and I won't publish per-symbol results.

**Disk.** Not measured. I stream the file from the `.gz` and never store it uncompressed.

**Outside data for the book comparison.** Top-ten-level data from a vendor for 2019-12-30 on three symbols: cost, terms and availability not checked. Official closing prices for that day: not checked. That one is only a bonus check.

**Decoder cross-check.** `tools/dump_messages` prints the first 100 messages of each type with the values my decoders read, plus per-type totals and the error counters for the whole input, and `tools/crosscheck.py` parses the same bytes with [itchfeed](https://github.com/bbalouki/itch) 1.6.4 and compares every field. Run on the first 1 GiB of the compressed file: no differences and all error counters zero. B, W, h, N and O don't appear in that part, and they don't occur anywhere that day, so my tests are their only check.

```
python3 -m venv .venv
.venv/bin/pip install itchfeed==1.6.4
zcat data/prefix-1g.gz | ./build/dump_messages | .venv/bin/python tools/crosscheck.py
```

**Replay and census.** `tools/replay` reads a file or standard input to the end marker and prints the per-type totals, the decoder's error counters, run time and peak memory. `tools/census` does the same and also writes a summary and a CSV with one row per stock locate: peak live orders and price levels, price range, whether the symbol had an R message, and a count for every anomaly I can check without a book. `crossed_in_market_hours` and `head_of_queue_miss` need a book; `docs/validation.md` has them. I ran the census on the whole day. In a Release build without sanitizers it took 2 minutes 4 seconds with a peak of 3417 MiB. There is no zero-length marker at the end. Peak live orders were 1924078 and the deepest side of any book had 4227 price levels. The one anomaly is 4324 repeated match numbers: each was first on a non-printable C and again on an E (4250), a P (68) or a printable C (6). I don't know why. `replay` also read the whole day, with the same per-type totals and every decoder counter zero. It took 56 seconds with a peak of 4.7 MiB. Its own CPU time was under 8 seconds, so most of that was waiting for `zcat`.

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
