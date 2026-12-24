"""Holds validate's minute snapshots against a LOBSTER format book of the same day.

usage: compare_top10.py <prefix-top10.csv> <directory with the LOBSTER files>

Prices are dollars times 10000 in both. LOBSTER has one row per event and puts the ask first;
a snapshot here is the book after every message stamped at that time or earlier.
"""
import csv
import glob
import os
import sys

DEPTH = 10
EMPTY = 9999999999  # LOBSTER price of a level that isn't there, negated for bids


def nanoseconds(seconds):
    whole, _, part = seconds.partition(".")
    return int(whole) * 10**9 + int(part.ljust(9, "0")[:9])


def snapshots(path):
    """{symbol: {time: [(bid price, bid shares, ask price, ask shares), ...]}}"""
    out = {}
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            levels = out.setdefault(row["symbol"], {}).setdefault(int(row["time_ns"]), [])
            levels.append(tuple(int(row[k]) for k in
                                ("bid_price", "bid_shares", "ask_price", "ask_shares")))
    return out


def one(directory, symbol, kind):
    found = glob.glob(os.path.join(directory, f"{symbol}_*_{kind}_{DEPTH}.csv"))
    if len(found) != 1:
        sys.exit(f"expected one {kind} file for {symbol} in {directory}, found {len(found)}")
    return found[0]


def levels_of(row):
    values = [int(v) for v in row.split(",")]
    out = []
    for i in range(0, 4 * DEPTH, 4):
        ask, ask_shares, bid, bid_shares = values[i:i + 4]
        out.append((0 if abs(bid) == EMPTY else bid, bid_shares,
                    0 if abs(ask) == EMPTY else ask, ask_shares))
    return out


def theirs(directory, symbol, times):
    """The last row at or before each time, or None where there is no row yet."""
    out = {}
    waiting = sorted(times)
    last = None
    with open(one(directory, symbol, "message")) as messages, \
            open(one(directory, symbol, "orderbook")) as books:
        for message, book in zip(messages, books, strict=True):
            now = nanoseconds(message.split(",", 1)[0])
            while waiting and waiting[0] < now:
                out[waiting.pop(0)] = last
            last = book
    for time in waiting:
        out[time] = last
    return {time: None if row is None else levels_of(row) for time, row in out.items()}


def clock(time):
    s = time // 10**9
    return f"{s // 3600:02}:{s // 60 % 60:02}:{s % 60:02}"


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    names = ("bid price", "bid shares", "ask price", "ask shares")
    compared_any = different_any = 0
    for symbol, ours in sorted(snapshots(sys.argv[1]).items()):
        other = theirs(sys.argv[2], symbol, ours)
        compared = skipped = same = best_same = cells = 0
        wrong = [0, 0, 0, 0]
        examples = []
        for time in sorted(ours):
            if other[time] is None:
                skipped += 1
                continue
            compared += 1
            same += ours[time] == other[time]
            best_same += ours[time][0] == other[time][0]
            for level, (a, b) in enumerate(zip(ours[time], other[time]), 1):
                for i in range(4):
                    cells += 1
                    if a[i] != b[i]:
                        wrong[i] += 1
                        if len(examples) < 5:
                            examples.append(f"  {clock(time)} level {level} {names[i]}: "
                                            f"mine {a[i]}, theirs {b[i]}")
        print(f"{symbol}: {compared} snapshots compared, {skipped} before their first row")
        print(f"  identical at all {DEPTH} levels: {same}")
        print(f"  identical at the best level: {best_same}")
        print(f"  values that differ, of {cells}: " +
              ", ".join(f"{n} {w}" for n, w in zip(names, wrong)))
        print("\n".join(examples), end="\n" if examples else "")
        compared_any += compared
        different_any += sum(wrong)
    sys.exit(0 if compared_any and not different_any else 1)


main()
