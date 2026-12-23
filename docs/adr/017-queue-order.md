# ADR-017: Order within a price level

2026-12-24

A level's queue is kept by order reference number, lowest first, and not in the order the adds arrive.

On the sample day the two differ. With queues in arrival order, 10565 of 5722824 E messages take an order that has another ahead of it at its price. In reference order every E takes the first one. My reading is that the number is given when an order is accepted and some orders reach the feed later, but the spec doesn't say so and I haven't found a rule that does.

This rests on one day of one file. The rule came from those executions, so the head of queue count on the same day can't confirm it.

Nearly every add belongs at the back, so both books walk from the tail until they find a lower number. A late add in a deep queue walks a long way. I haven't measured how long. Shares and prices per level don't depend on any of this.
