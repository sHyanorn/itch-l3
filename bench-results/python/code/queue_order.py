#!/usr/bin/env python3
"""How often an Order Executed message takes the first order of its price, with the queues made from
orders: each order at the end of its price's queue when it comes, a U's new order too.

Usage: queue_order.py FILE OUT.json --commit COMMIT [--symbols A,B,...]

itchl3 is the one of the Python that runs this script. For each symbol the output holds the E
messages, those that took an order with others before it (out of turn), the distinct orders that
were taken so and those that they passed, how many orders are in both sets, and of the orders taken
so their type, how many were reduced by an X before, and the seconds after 9:30 of the first and the
last of them to come. A C is left out, since it can execute away from its order's price. The output
holds counts and times alone.
"""

import argparse
import json
from collections import Counter
from pathlib import Path

import itchl3

NAMES = ("type", "locate", "timestamp", "ref", "old_ref", "side", "price", "remaining")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--commit", required=True)
    parser.add_argument("--symbols", type=lambda text: text.split(","), default=["AAPL", "AMD", "CSCO", "INTC", "MSFT"])
    args = parser.parse_args()
    queues, live, executed = {}, {}, Counter()  # queue: the references at a price, first to last
    turns, early, passed = Counter(), {}, {}
    tables = itchl3.orders(args.file, args.symbols)
    for table in tables:
        for kind, locate, time, ref, old, side, price, left in zip(*(table[name].tolist() for name in NAMES)):
            if kind == b"U":
                del live.pop(old)[0][old]
            if kind in (b"A", b"F", b"U"):
                queue = queues.setdefault((locate, side, price), {})
                queue[ref] = None
                live[ref] = [queue, kind.decode(), time, False]
                continue
            queue = live[ref][0]
            if kind == b"E":
                executed[locate] += 1
                if next(iter(queue)) != ref:
                    turns[locate] += 1
                    early.setdefault(locate, {})[ref] = live[ref][1:]
                    for other in queue:
                        if other == ref:
                            break
                        passed.setdefault(locate, set()).add(other)
            live[ref][3] |= kind == b"X"
            if left == 0:
                del queue[ref], live[ref]
    result = {"file": Path(args.file).name, "commit": args.commit, "symbols": {}}
    for locate, symbol in sorted(tables.symbols.items(), key=lambda item: item[1]):
        orders, others = early.get(locate, {}), passed.get(locate, set())
        result["symbols"][symbol] = {"executed": executed[locate], "out_of_turn": turns[locate],
                                     "orders_taken_early": len(orders), "orders_passed": len(others),
                                     "in_both": len(orders.keys() & others)}
        if orders:
            came = [round(time / 1e9 - 34_200, 3) for _, time, _ in orders.values()]
            result["symbols"][symbol] |= {"types": Counter(kind for kind, *_ in orders.values()),
                                          "reduced_before": sum(cut for *_, cut in orders.values()),
                                          "came_seconds_after_9_30": [min(came), max(came)]}
    result["executed"], result["out_of_turn"] = sum(executed.values()), sum(turns.values())
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
