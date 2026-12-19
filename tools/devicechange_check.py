#!/usr/bin/env python3
"""The output device is taken away mid-session.

Unplugging a controller or a pair of headphones leaves the app with no output.
Nothing in the app ever asked for a device again, so the decks went silent and
stayed silent. This reads what the app did after the device closed: it has to
have found one on its own, without anybody touching the selector.
"""

import json
import sys


def main():
    path = sys.argv[1]
    rows = []

    try:
        with open(path) as handle:
            for line in handle:
                line = line.strip()
                if line.startswith('{"deviceChange"'):
                    rows.append(json.loads(line)["deviceChange"])
    except FileNotFoundError:
        print(f"FAIL no run output at {path}")
        return 1

    if not rows:
        print("FAIL the run never reported the device state after losing it")
        return 1

    state = rows[-1]
    failures = 0

    print(f"  measured: after the device was taken away the app reports "
          f"hasDevice={state.get('hasDevice')} deviceOpen={state.get('deviceOpen')} "
          f"name={state.get('name')!r}")

    if state.get("hasDevice") is not True:
        print("FAIL the app did not find an output device again")
        failures += 1
    else:
        print("PASS the app found an output device again on its own")

    if state.get("deviceOpen") is not True:
        print("FAIL the app still thinks it has no output")
        failures += 1
    else:
        print("PASS the app says it has an output")

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
