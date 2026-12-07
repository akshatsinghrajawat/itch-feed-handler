# ADR-012: What gets counted and what stops the run

2026-12-07

A real trading day will do things I don't expect: an execution for an order I never saw, a replace onto a reference that is already live, messages after the end-of-day event. If the program stops at the first one, it never reaches the rest of the file.

So there are two kinds of problems. Things the feed does are counted in one counter struct and the run carries on. That covers unknown message types, wrong lengths, unknown order references, share underflow, duplicate live references, reference 0, a locate that doesn't match the order's, messages after system event C and prices above the stated maximum. The counters are printed at the end of every run.

Things that mean my own limits ran out stop the run with an error that names the limit: the order table or pool is full, the level arena is used up.

Anything the feed does that I haven't thought of should still get a counter, in the same commit that handles it. The spec says deletes and broken trades can arrive after the end-of-system-hours event (section 1.1), so a tidy stream isn't something to count on. I considered stopping at the first anomaly and dropping anomalies without counting them. The first hides most of the day, and the second hides what the data actually does.
