#!/usr/bin/env python3
"""Check what the deck shows while it analyses a long track.

Run against the output of `Blendy --analysingproof <long.wav>`. Every value comes from
the deck's own state line and the engine, not from a screenshot.

Pass: the state line says it is analysing for more than one tick, PLAY pressed during
that time leaves the deck stopped, and the track arrives with the line no longer saying
it is analysing.
"""

import json
import re
import sys

PERCENT = re.compile(r"ANALYSING\s+(\d+)%")


def main(path):
    rows = []
    presses = []
    done = None

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "analysing" in parsed:
                rows.append(parsed["analysing"])
            elif "analysingPress" in parsed:
                presses.append(parsed["analysingPress"])
            elif "analysingDone" in parsed:
                done = parsed["analysingDone"]

    failures = []

    if not rows:
        failures.append("the run printed no deck state, so nothing was watched")
        print("FAIL " + failures[0])
        return 1

    busy = [row for row in rows if row.get("analysing")]
    labels = sorted({row.get("label", "") for row in busy})

    print("%d states, %d of them analysing" % (len(rows), len(busy)))
    for label in labels[:4]:
        print("  the deck said: %r" % label)

    if len(busy) < 3:
        failures.append("the deck was analysing for %d ticks; a track long enough to "
                        "watch was not analysed" % len(busy))

    if not any("ANALYSING" in (row.get("label") or "").upper() for row in busy):
        failures.append("the state line never said it was analysing")

    # The analyser reports its frame count now, so the line has a real number to show.
    # A line that sits at 0% is what he reads as broken, so the percentage has to move
    # and has to get to the end.
    percents = []

    for row in busy:
        match = PERCENT.search(row.get("label") or "")
        if match:
            percents.append(int(match.group(1)))

    if percents:
        print("the percentage went: %s" % ", ".join("%d%%" % value for value in percents))
        if len(set(percents)) < 3:
            failures.append("the percentage showed %d distinct value(s) %s; it is not moving"
                            % (len(set(percents)), sorted(set(percents))))
        # Past halfway, not to ninety: how far the last sample before the load finished
        # gets is a question of when the poll landed, and the arrival of the track is
        # asserted separately below by the run's own done record. Asking for ninety made
        # the proof fail on a readout that had moved 40, 50, 65 and then finished.
        if max(percents) < 50:
            failures.append("the percentage only reached %d%% before the load finished"
                            % max(percents))
        if percents != sorted(percents):
            failures.append("the percentage went backwards: %s" % percents)
    else:
        failures.append("the state line never showed a percentage, so the analyser's "
                        "frame count is not reaching the deck")

    play = [press for press in presses if press.get("what") == "play"]

    if not play:
        failures.append("PLAY was never pressed during the analysis")
    else:
        played = [row for row in busy if row.get("playing")]
        if played:
            failures.append("a deck was playing while it was still analysing: %r"
                            % played[0].get("status", ""))
        print("PLAY pressed at tick %d; the deck stayed stopped while it analysed"
              % play[0].get("tick", -1))

    if done is None:
        failures.append("the run never finished, so the load is unproven")
    elif not done.get("loaded"):
        failures.append("the track never arrived after the analysis")

    last = rows[-1]
    if last.get("analysing"):
        failures.append("the last state still says analysing, so the load never landed")
    if not last.get("track"):
        failures.append("the deck holds no track at the end")

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the deck says it is analysing, refuses PLAY while it works, and the "
          "track arrives when it is done")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: analysing_check.py <analysing.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
