# ADR-001: Its own repo

2026-12-07

The matching engine is finished and I don't want to open it again, so this lives in a new repo and shares no code with it. The book here only applies what the exchange says happened. It never matches anything, so even the parts that look similar, like price levels and order queues, end up different.

I thought about adding it to the matching engine repo as another module. That repo is frozen, and a second project would bury its history.
