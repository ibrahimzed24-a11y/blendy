#!/usr/bin/env python3
"""Check that a pad still holds its cue after a long session.

Run against `Blendy --soak 20 ...`. The soak prints the cue pads every thirty seconds, so
this compares the first reading with the last: a pad that held a cue at the start has to
hold it at the end, and the count must not fall.
"""

import json
import sys


def pads(text):
    """The pad record is JSON inside a JSON string: parse it as what it is."""
    try:
        return {int(row["pad"]): bool(row["set"]) for row in json.loads(text or "[]")}
    except (ValueError, TypeError, KeyError):
        return {}


def main(path):
    rows = []

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith('{"soak"'):
                continue
            try:
                rows.append(json.loads(line)["soak"])
            except ValueError:
                continue

    if len(rows) < 4:
        print("FAIL the soak printed %d readings; a long session was not run" % len(rows))
        return 1

    first, last = rows[0], rows[-1]
    failures = []

    for deck in ("A", "B"):
        start = pads(first.get("cuePads" + deck, ""))
        end = pads(last.get("cuePads" + deck, ""))
        held_start = sorted(pad for pad, is_set in start.items() if is_set)
        held_end = sorted(pad for pad, is_set in end.items() if is_set)

        print("deck %s: pads %s at the start, %s at %.1f s"
              % (deck, held_start, held_end, last.get("wallSeconds", 0.0)))

        if not held_start:
            failures.append("deck %s had no cue pads set at the start, so nothing was "
                            "being watched" % deck)
            continue

        lost = [pad for pad in held_start if pad not in held_end]
        if lost:
            failures.append("deck %s lost pads %s over the session" % (deck, lost))

    if last.get("droppedBlocks", 1) != 0:
        failures.append("the audio engine dropped %d blocks" % last.get("droppedBlocks"))

    if last.get("recordedSeconds", 0.0) <= 0.0:
        failures.append("the session recorded nothing")

    print("session: %.1f s wall, %.1f s recorded, %d dropped blocks, %d transitions"
          % (last.get("wallSeconds", 0.0), last.get("recordedSeconds", 0.0),
             last.get("droppedBlocks", -1), last.get("transitions", -1)))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the pads held their cues across the session and the engine dropped nothing")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: soak_cues_check.py <soak.json>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
