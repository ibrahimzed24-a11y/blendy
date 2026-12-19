#!/usr/bin/env python3
"""Check that the echo locks to the beat the deck is actually playing at.

`Blendy-selftest --echorate` plays one hit and then silence on a deck running at rate
0.8, with the master echo set to one beat and a long feedback, and records eight
seconds of the master.

What the numbers have to say:

- the delay the app reports for the echo equals the deck's real beat period, which is
  the file's period divided by the rate;
- the repeats in the recording are that far apart too, so the readout and the audio
  agree with the music rather than with the file.

Every tempo-matched transition runs one deck at a rate other than 1, so an echo set to
the file's tempo is a flam on every repeat of the tail. The mode proof plays at rate 1,
where the two numbers are the same and the defect cannot show.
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
            if "echorate" in parsed:
                out.append(parsed["echorate"])
    return out


def main(argv):
    if len(argv) != 2:
        print("usage: echorate_check.py <echorate.out>")
        return 2

    found = rows(argv[1])

    if not found:
        print("FAIL no echorate line in the output")
        return 1

    row = found[-1]
    failures = []

    if not row.get("readoutLocks"):
        failures.append("the echo delay the app reports does not match the deck's real beat")

    if not row.get("repeatsLock"):
        failures.append("the repeats in the recording are not on the deck's beat")

    print("deck at %.2f BPM, rate %.3f, so its beat is %.4f s"
          % (row.get("bpm", 0.0), row.get("rate", 1.0), row.get("beatSeconds", 0.0)))
    print("the echo delay is %.4f s, and %d onsets in the recording are a median %.4f s apart"
          % (row.get("delaySeconds", 0.0), row.get("onsets", 0), row.get("medianOnsetSeconds", 0.0)))

    for failure in failures:
        print("FAIL " + failure)

    if failures:
        return 1

    print("PASS the echo follows the deck's rate, in the readout and in the recording")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
