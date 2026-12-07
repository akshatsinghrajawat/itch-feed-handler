# ITCH 5.0 notes

My notes from the Nasdaq TotalView-ITCH 5.0 specification (the last revision log entry is 28 April 2023) and the BinaryFILE format document. Section numbers follow the spec's current numbering, which isn't the old numbering its own revision log mentions. When I write a fixture I check its offsets against the PDF, not against this file.

## Data types (specification, "Data Types")

- Integers are big-endian and unsigned unless noted.
- Alpha fields are ASCII, left justified, right padded with spaces.
- Price(4) is an integer with 4 implied decimals. Stated maximum is 200,000.0000 (0x77359400). Price(8) appears only in message V.
- Timestamps are nanoseconds since midnight, 6 bytes.
- Stock locate codes start at 1, are assigned per day through the stock directory (R) and are meant to index an array. Locate 0 is used on messages that don't depend on a stock.

## BinaryFILE framing

A 2-byte big-endian length, then that many bytes of message. A length of zero ends the session. Source: BinaryFILE document.

## Common header

Every message starts with the same 11 bytes.

| Offset | Length | Field |
|--------|--------|-------|
| 0 | 1 | Message type |
| 1 | 2 | Stock locate |
| 3 | 2 | Tracking number |
| 5 | 6 | Timestamp |

## Messages

Length is the message length in bytes, without the 2-byte frame prefix. Fields are listed as `offset/length` and start after the header. "Book" marks the seven types that change an order book.

| Type | Message | Length | Section | Book |
|------|---------|--------|---------|------|
| S | System event | 12 | 1.1 | |
| R | Stock directory | 39 | 1.2.1 | |
| H | Stock trading action | 25 | 1.2.2 | |
| Y | Reg SHO restriction | 20 | 1.2.3 | |
| L | Market participant position | 26 | 1.2.4 | |
| V | MWCB decline level | 35 | 1.2.5.1 | |
| W | MWCB status | 12 | 1.2.5.2 | |
| K | IPO quoting period update | 28 | 1.2.6 | |
| J | LULD auction collar | 35 | 1.2.7 | |
| h | Operational halt | 21 | 1.2.8 | |
| A | Add order | 36 | 1.3.1 | yes |
| F | Add order with MPID | 40 | 1.3.2 | yes |
| E | Order executed | 31 | 1.4.1 | yes |
| C | Order executed with price | 36 | 1.4.2 | yes |
| X | Order cancel | 23 | 1.4.3 | yes |
| D | Order delete | 19 | 1.4.4 | yes |
| U | Order replace | 35 | 1.4.5 | yes |
| P | Trade (non-cross) | 44 | 1.5.1 | |
| Q | Cross trade | 40 | 1.5.2 | |
| B | Broken trade | 19 | 1.5.3 | |
| I | Net order imbalance | 50 | 1.6 | |
| N | Retail price improvement | 20 | 1.7 | |
| O | Direct listing price discovery | 48 | 1.8 | |

### Fields after the header

- **S**: event code 11/1
- **R**: stock 11/8, market category 19/1, financial status 20/1, round lot size 21/4, round lots only 25/1, issue classification 26/1, issue sub-type 27/2, authenticity 29/1, short sale threshold 30/1, IPO flag 31/1, LULD reference price tier 32/1, ETP flag 33/1, ETP leverage factor 34/4, inverse indicator 38/1
- **H**: stock 11/8, trading state 19/1, reserved 20/1, reason 21/4
- **Y**: stock 11/8, Reg SHO action 19/1
- **L**: MPID 11/4, stock 15/8, primary market maker 23/1, market maker mode 24/1, market participant state 25/1
- **V**: level 1 11/8, level 2 19/8, level 3 27/8 (all Price(8))
- **W**: breached level 11/1
- **K**: stock 11/8, IPO quotation release time 19/4, release qualifier 23/1, IPO price 24/4 (Price(4))
- **J**: stock 11/8, auction collar reference price 19/4, upper collar price 23/4, lower collar price 27/4, collar extension 31/4
- **h**: stock 11/8, market code 19/1, operational halt action 20/1
- **A**: order reference 11/8, buy/sell 19/1, shares 20/4, stock 24/8, price 32/4
- **F**: as A, plus attribution (MPID) 36/4
- **E**: order reference 11/8, executed shares 19/4, match number 23/8
- **C**: order reference 11/8, executed shares 19/4, match number 23/8, printable 31/1, execution price 32/4
- **X**: order reference 11/8, cancelled shares 19/4
- **D**: order reference 11/8
- **U**: original order reference 11/8, new order reference 19/8, shares 27/4, price 31/4
- **P**: order reference 11/8, buy/sell 19/1, shares 20/4, stock 24/8, price 32/4, match number 36/8
- **Q**: shares 11/8, stock 19/8, cross price 27/4, match number 31/8, cross type 39/1
- **B**: match number 11/8
- **I**: paired shares 11/8, imbalance shares 19/8, imbalance direction 27/1, stock 28/8, far price 36/4, near price 40/4, current reference price 44/4, cross type 48/1, price variation indicator 49/1
- **N**: stock 11/8, interest flag 19/1
- **O**: stock 11/8, open eligibility status 19/1, minimum allowable price 20/4, maximum allowable price 24/4, near execution price 28/4, near execution time 32/8, lower price range collar 40/4, upper price range collar 44/4

## System event codes (S, section 1.1)

| Code | Meaning |
|------|---------|
| O | Start of messages. First message of the day. |
| S | Start of system hours |
| Q | Start of market hours |
| M | End of market hours |
| E | End of system hours. Broken trade and order delete messages can still arrive afterwards. |
| C | End of messages. Always the last message of the day. |

The 2008 entries in the revision log mention emergency market condition codes (A, R, B). They are not in the current table. An event code outside the six above is counted, not rejected.

## Rules the decoder and books depend on

- Order reference numbers are unique for the day (section 1.3 overview).
- E, C and X reduce an order's shares and are cumulative. An order with zero shares left is dead and leaves the book (section 1.4).
- E has no price field. C carries an execution price that can differ from the order's display price, and a printable flag. Non-printable executions are meant to be left out of volume because a later bulk print covers them (section 1.4.2).
- U kills the original order and adds a new reference number. Side, stock and MPID are not repeated, so they come from the original add (section 1.4.5).
- P does not touch the book. Its order reference is zero and its side is always B (section 1.5.1).
- B refers to a match number from an E, C or P message (section 1.5.3). Q is not named there. A trade break is final.
- `h` (operational halt) and `H` (trading action) are different messages. `O` the message type and `O` the event code are different things.

## Things I still need to look at in the real file

1. Does the 2019-12-30 file end with a zero length marker, or just stop after system event C? (M1, commit 2)
2. Which of the 23 types are in it at all? `O` can't be, it was added in April 2023. `N` probably isn't, since the revision log says the retail program ended on 31 December 2014.
3. Can B refer to a Q match number? Section 1.5.3 doesn't name Q.
4. Do any E, C or X messages carry a different locate than the add message for their order?
5. Is P always side B with order reference zero in this file?
6. K describes the IPO price as decimal text padded with spaces, but the field is typed Price(4) in 4 bytes. I'll read it as a binary integer until a real K message says otherwise.
7. Are there messages after system event C, and which types?
8. Peak live orders, the range of order reference numbers and the number of levels per symbol. The census (M3) answers these.
