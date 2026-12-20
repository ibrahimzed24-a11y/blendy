#!/usr/bin/env python3
"""Quit and reopen: what is still there in a second process.

The first launch imports a folder, loads a track and sets a cue on it. The second
launch is a different process and cannot re-import anything, so whatever it can
see is what survived the quit. Two things have to survive: the library, without a
rescan, and the cue he set on the track.
"""

import json
import sys


def read(path):
    try:
        with open(path) as handle:
            for line in handle:
                line = line.strip()
                if line.startswith('{"restart"'):
                    return json.loads(line)["restart"]
    except FileNotFoundError:
        return None
    return None


def main():
    written = read(sys.argv[1])
    reopened = read(sys.argv[2])
    failures = 0

    if written is None:
        print(f"FAIL the first launch wrote no state ({sys.argv[1]})")
        return 1

    if reopened is None:
        print(f"FAIL the second launch wrote no state ({sys.argv[2]})")
        return 1

    cue_written = written["cues"][3] if len(written["cues"]) > 3 else -1.0
    cue_reopened = reopened["cues"][3] if len(reopened["cues"]) > 3 else -1.0

    print(f"  measured: first launch library {written['entries']} entries, track "
          f"{written['track']!r}, cue 4 at {cue_written:.2f} s")
    print(f"  measured: second launch library {reopened['entries']} entries, track "
          f"{reopened['track']!r}, cue 4 at {cue_reopened:.2f} s")

    def check(condition, good, bad):
        nonlocal failures
        if condition:
            print("PASS " + good)
        else:
            print("FAIL " + bad)
            failures += 1

    check(cue_written > 5.0, "the cue was set in the first launch",
          f"the first launch set cue 4 at {cue_written:.2f} s")

    check(reopened["entries"] >= written["entries"] and reopened["entries"] > 0,
          "the library came back without a rescan",
          f"the second launch sees {reopened['entries']} entries, not {written['entries']}")

    check(reopened["track"] == written["track"],
          "the track came back on the deck",
          f"the second launch holds {reopened['track']!r}, not {written['track']!r}")

    check(abs(cue_reopened - cue_written) < 0.05,
          "the cue survived the quit",
          f"cue 4 was {cue_written:.2f} s before the quit and {cue_reopened:.2f} s after")

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
