#!/usr/bin/env python3
"""Check that a handover puts the incoming deck in beat phase with the outgoing one.

`Blendy-selftest --handover` builds two synthetic tracks at the same tempo, the
incoming one with a 0.31 s lead-in before its first kick, loads the incoming deck
stopped at the top of the file, plays the outgoing deck, and presses the transition.

What the numbers have to say:

- the analyser found the lead-in, so the fixture is the one that was asked for. If it
  did not, this check proves nothing and says so;
- the rack started at all, and says how many blocks it waited;
- at the block the transition started on, the two decks' beat phases agree. That is
  the number that matters: a deck started from the top of its file sits a lead-in
  away from the outgoing beat, and every repeat of the kick clashes for the whole
  fade;
- the handover landed on a downbeat of the outgoing deck, not merely on a beat, since
  the checklist asks for the next bar and a fade from beat 3 ends on beat 3.

One block of engine lag is shared by both decks and cancels out of the difference, so
the tolerance is 6 ms rather than a block.
"""

import json
import sys


def rows(path):
    out = []
    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "handover" in parsed:
                out.append(parsed["handover"])
    return out


def main(argv):
    if len(argv) != 2:
        print("usage: handover_check.py <handover.out>")
        return 2

    found = rows(argv[1])

    if not found:
        print("FAIL no handover line in the output")
        return 1

    row = found[-1]
    failures = []

    if not row.get("leadInFound"):
        failures.append("the analyser did not find the lead-in, so the fixture does not test the thing")

    if not row.get("started"):
        failures.append("the transition never started")

    if not row.get("inPhase"):
        failures.append("the two decks' beats do not agree at the handover")

    if not row.get("onDownbeat"):
        failures.append("the handover did not land on a downbeat of the outgoing deck")

    print("tempo %.2f, lead-in %.3f s, the analyser found its first beat at %.4f s (bar phase %d)"
          % (row.get("bpm", 0.0), row.get("leadIn", 0.0),
             row.get("analysedFirstBeatB", 0.0), row.get("barPhaseB", 0)))
    print("the rack started %d blocks after the press" % row.get("blocksToStart", 0))
    print("outgoing at %.4f s, incoming at %.4f s, its downbeat is %.4f s"
          % (row.get("outgoingPos", 0.0), row.get("incomingPos", 0.0),
             row.get("incomingDownbeat", 0.0)))
    print("the two beats are %.4f s apart (%.4f of a beat)"
          % (row.get("phaseGapSeconds", 0.0), row.get("phaseGapBeats", 0.0)))
    print("the handover landed on beat %.4f of the outgoing grid, %.4f of a beat off a downbeat"
          % (row.get("beatIndexA", 0.0), row.get("downbeatOffsetBeats", 0.0)))

    for failure in failures:
        print("FAIL " + failure)

    if failures:
        return 1

    print("PASS the rack starts on a downbeat and brings the incoming deck in on its own, in beat phase")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
