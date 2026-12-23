# ADR-016: Volume and broken trades

2026-12-23

Volume is the shares in E, printable C, P and Q, less whatever a B later takes back. A B carries only a match number, so something has to remember which execution each number was.

I do it in one pass. Every execution is kept by match number with its shares, locate and type, and a B subtracts from that record. Two passes, one to collect the broken numbers and one to add up, would need less memory, but the day is piped out of `zcat` and reading it twice means decompressing it twice. The price of one pass is that a B arriving before its execution is counted as unknown and takes nothing off. The spec describes B as breaking an execution that already happened, so I don't expect one.

The census of the sample day found 4324 match numbers that appear first on a non-printable C and again on an E, P or printable C. So when a number repeats, the record moves to the execution that was counted, and a break takes that one off. The other choice, keeping the first, would leave broken shares in the total. The census follows the same rule, so its break counters agree with the book's.

A broken trade comes off the share and trade totals. The last printed price is not wound back.

The sample day has no B at all, so hand-built streams are the only check this has had. Memory for the records over a full day is not measured yet.
