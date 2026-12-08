#!/usr/bin/env python3
"""Compare the output of dump_messages with what itchfeed reads from the same bytes."""

import sys
from collections import Counter

from itch import messages

PARSERS = {
    "A": messages.AddOrderNoMPIAttributionMessage,
    "F": messages.AddOrderMPIDAttribution,
    "E": messages.OrderExecutedMessage,
    "C": messages.OrderExecutedWithPriceMessage,
    "X": messages.OrderCancelMessage,
    "D": messages.OrderDeleteMessage,
    "U": messages.OrderReplaceMessage,
    "S": messages.SystemEventMessage,
    "R": messages.StockDirectoryMessage,
    "H": messages.StockTradingActionMessage,
    "Y": messages.RegSHOMessage,
    "L": messages.MarketParticipantPositionMessage,
    "V": messages.MWCBDeclineLeveMessage,
    "W": messages.MWCBStatusMessage,
    "K": messages.IPOQuotingPeriodUpdateMessage,
    "P": messages.NonCrossTradeMessage,
    "Q": messages.CrossTradeMessage,
    "B": messages.BrokenTradeMessage,
    "I": messages.NOIIMessage,
    "J": messages.LULDAuctionCollarMessage,
    "h": messages.OperationalHaltMessage,
    "N": messages.RetailPriceImprovementIndicator,
    "O": messages.DLCRMessage,
}


def main():
    checked = Counter()
    differences = 0
    for line in sys.stdin:
        raw_hex, *fields = line.split()
        raw = bytes.fromhex(raw_hex)
        kind = chr(raw[0])
        if not fields:
            print(f"{kind}: my decoder rejected {raw_hex}")
            differences += 1
            continue
        theirs = PARSERS[kind](raw)
        for field in fields:
            name, mine = field.split("=")
            value = getattr(theirs, name)
            expected = value.hex() if isinstance(value, bytes) else str(value)
            if mine != expected:
                print(f"{kind} {name}: mine {mine}, itchfeed {expected}, bytes {raw_hex}")
                differences += 1
        checked[kind] += 1

    for kind in PARSERS:
        print(f"{kind}: {checked[kind]} messages")
    print(f"differences: {differences}")
    return 0 if checked and not differences else 1


if __name__ == "__main__":
    sys.exit(main())
