#!/usr/bin/env python3
"""Check the bar the analyser reports against the bar a DJ would tap.

`Blendy-selftest --leadin` builds a track whose music starts after a six-beat lead-in
of silence and analyses it. Six beats is not a whole number of bars, so an analyser
that puts bar one on the silence instead of on the first kick comes out half a bar
out: every bar after it is inverted, and a transition starts on the wrong bar of the
music while every number in the app looks right.

What has to hold: the tempo is found, and bar one - first beat plus bar phase - sits a
whole number of bars from the first kick, within a tenth of a beat.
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
            if "leadin" in parsed:
                out.append(parsed["leadin"])
    return out


def main(argv):
    if len(argv) != 2:
        print("usage: leadin_check.py <leadin.out>")
        return 2

    found = rows(argv[1])

    if not found:
        print("FAIL no leadin line in the output")
        return 1

    row = found[-1]
    failures = []

    if not row.get("tempoFound"):
        failures.append("the tempo was not found")

    if not row.get("onTheBar"):
        failures.append("bar one is %.2f bars from the first kick, so the bars are out"
                        % row.get("barsOff", 0.0))

    print("tempo %.2f, lead-in %.1f beats (%.4f s)" % (row.get("bpm", 0.0),
                                                       row.get("leadInBeats", 0.0),
                                                       row.get("leadInSeconds", 0.0)))
    print("first beat %.4f s, bar phase %d, so bar one starts at %.4f s"
          % (row.get("firstBeatSeconds", 0.0), row.get("barPhaseBeats", 0),
             row.get("barOneSeconds", 0.0)))
    print("that is %.3f beats (%.3f bars) from the first kick, %.3f beats off a whole bar"
          % (row.get("gapBeats", 0.0), row.get("barsOff", 0.0), row.get("errorBeats", 0.0)))

    for failure in failures:
        print("FAIL " + failure)

    if failures:
        return 1

    print("PASS bar one lands a whole number of bars from the first kick")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
