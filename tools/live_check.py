#!/usr/bin/env python3
"""Check the transition state line and the deck meters.

Run against the output of `Blendy --liveproof N`. Deck A is started with its own PLAY
button, ECHO OUT is chosen, and a still is taken at each state the transition passes
through: READY, ARMED, RUNNING and TAIL. The state and the deck's own peak are printed
beside each still, so a still with an empty meter can be told from one taken while the
deck had gone quiet. The stills themselves are looked at by eye as well.
"""

import json
import os
import sys

ORDER = ["IDLE", "ARMED", "RUNNING", "TAIL"]
FILES = {
    "IDLE": "live-idle.png",
    "ARMED": "live-armed.png",
    "RUNNING": "live-running.png",
    "TAIL": "live-tail.png",
}


def main(path):
    states = []
    failures = []
    chip_presses = []

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "live" in parsed:
                states.append(parsed["live"])
            if "livePress" in parsed:
                chip_presses.append(parsed)

    if not states:
        print("FAIL no state line in %s" % path)
        return 1

    # The press has to be the chip on the faceplate. The transition's own button is off
    # the faceplate and the chip that carries its state was only drawn, so the automatic
    # transition had no control a person could press at all.
    if not chip_presses:
        failures.append("no press of the transition chip was recorded")
    else:
        for press in chip_presses:
            if press.get("livePress") != "TRANSITION CHIP":
                failures.append("the transition was fired by %r, not by the chip"
                                % press.get("livePress"))
            # juce::Rectangle::toString gives "x y width height", four plain numbers.
            chip = str(press.get("chip") or "").split()

            if len(chip) != 4 or not all(part.lstrip("-").isdigit() for part in chip) \
                    or int(chip[2]) <= 0 or int(chip[3]) <= 0:
                failures.append("the chip had no box to press: %r" % " ".join(chip))

    seen = [state.get("state") for state in states]
    print("states seen, in order: %s" % ", ".join(seen))

    for wanted in ORDER:
        if wanted not in seen:
            failures.append("the stills never caught %s" % wanted)

    # The order matters, but the pass may arm more than once: if it misses the armed
    # window it waits for the rack to come back to idle and tries again, and the stills
    # on disk are from the last attempt. So the order is checked on the last complete
    # pass, from the last READY onwards, not on the whole run.
    if "IDLE" in seen:
        last_pass = seen[len(seen) - 1 - seen[::-1].index("IDLE"):]
        indices = [ORDER.index(name) for name in last_pass if name in ORDER]

        if indices != sorted(indices):
            failures.append("the last pass came out of order: %s" % last_pass)
        if last_pass and last_pass[0] != "IDLE":
            failures.append("the last pass did not start from READY: %s" % last_pass)
    else:
        failures.append("the run never showed READY")

    for name, filename in FILES.items():
        if not os.path.exists(filename) or os.path.getsize(filename) < 10000:
            failures.append("%s is missing or too small to be a still" % filename)

    # The meter row needs a deck that is actually sounding. Two of the four stills are
    # enough: the tail is taken after the outgoing deck has stopped.
    loud = [state for state in states if (state.get("deckAPeak") or 0.0) > 0.01]
    if len(loud) < 2:
        failures.append("deck A's meter never moved (peaks %s)"
                        % [state.get("deckAPeak") for state in states])

    for state in states:
        print("%-8s deck A peak %-7s deck B peak %-7s progress %-6s status %r"
              % (state.get("state"), state.get("deckAPeak"), state.get("deckBPeak"),
                 state.get("progress"), state.get("status")))

    # The strip along the bottom is read as often as the panel. It said the
    # transition was armed while it was running and while it rang out, which is the
    # same kind of small lie as a device box naming a device that is not open.
    by_state = {state.get("state"): state for state in states}
    for wanted, word in (("RUNNING", "RUNNING"), ("TAIL", "TAIL")):
        status = (by_state.get(wanted) or {}).get("status", "")
        if word not in status:
            failures.append("the status strip does not say %s while it is %s: %r"
                            % (word, wanted, status))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the chip on the faceplate starts the transition, the state line shows "
          "READY, ARMED, RUNNING and TAIL in order, and the deck meter moves while it plays")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: live_check.py <live.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
