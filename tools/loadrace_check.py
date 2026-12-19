#!/usr/bin/env python3
"""Reads the result of the two-loads-into-one-deck run.

The crash was a second load arriving while the first was still decoding: the
first load's object was deleted under its own thread, and its result could land
on top of the newer track. The deck has to end up holding the second file.
"""

import json
import sys


def main():
    path = sys.argv[1]

    try:
        with open(path) as handle:
            payload = json.load(handle)
    except Exception as error:  # noqa: BLE001 - the message is the point
        print(f"FAIL the run wrote no readable result at {path}: {error}")
        return 1

    race = payload.get("loadRace")

    if not race:
        print("FAIL the run reported no load race")
        return 1

    failures = 0
    first, second, held = race.get("first"), race.get("second"), race.get("held")

    if held == second:
        print(f"PASS the deck holds the second file, {second}")
    else:
        print(f"FAIL the deck holds {held!r}, not the second file {second!r}")
        failures += 1

    if held != first or first == second:
        print("PASS the replaced load did not land on top of the newer one")
    else:
        print(f"FAIL the replaced load landed: the deck holds the first file {first!r}")
        failures += 1

    if race.get("pass") is True:
        print("PASS the run agreed with its own measurement")
    else:
        print("FAIL the run said it did not pass")
        failures += 1

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
