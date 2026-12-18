#!/usr/bin/env python3
"""Check the output device selector against what the machine reports.

Run against the state line of `Blendy --deviceproof N`. The proof moves the selector
through the control itself and reports what the menu offered, which device is open,
and how many samples the engine rendered across the reopen. It cannot prove a switch
between two different physical interfaces: CI has one virtual output.
"""

import json
import sys


def main(path):
    state = None

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "proof" in parsed:
                state = parsed["proof"]

    if state is None:
        print("FAIL no state line in %s" % path)
        return 1

    device = state.get("audioDevice", {})
    failures = []

    if not device:
        failures.append("the device proof did not run")
    else:
        offered = [name for name in (device.get("offered") or "").split("|") if name]
        named = device.get("namedDevice") or ""
        # Reopening the device resets the engine's counter, so the growth that matters
        # is the growth after the reopen, not across it.
        grew = (device.get("samplesLater") or 0) - (device.get("samplesAfter") or 0)

        if len(offered) < 2:
            failures.append("the selector offers %s" % offered)
        if named and named not in offered:
            failures.append("the open device %r is not in the selector" % named)
        if not device.get("deviceOpen"):
            failures.append("no audio output is open after the selector moved")
        if device.get("selectedId", 0) <= 0:
            failures.append("the open device is not selectable in the menu")
        if grew <= 0:
            failures.append("the engine stopped rendering across the switch (%s samples)" % grew)

        print("device: %d entries offered, open device %r, status %r, %d samples rendered "
              "across the switch" % (len(offered), named, device.get("status"), grew))

    if failures:
        print("FAIL")
        for line in failures:
            print(line)
        return 1

    print("PASS the output selector lists the machine's outputs, keeps audio open and keeps rendering")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "device.out"))
