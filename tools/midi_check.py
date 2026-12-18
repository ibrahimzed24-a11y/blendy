#!/usr/bin/env python3
"""Check the controller map against the list of controls the app promises.

Run against the output of `Blendy --midicheck`. This proves the mapping table
and nothing else: it cannot prove that a real DDJ-REV1 sends these numbers, or
that a control moves audio. Those need the hardware and the deck proofs.
"""

import json
import sys

# Every control the build claims to answer on the DDJ-REV1.
REQUIRED = [
    "DECK A PLAY", "DECK B PLAY",
    "DECK A CUE", "DECK B CUE",
    "DECK A SYNC", "DECK B SYNC",
    "DECK A TEMPO", "DECK B TEMPO",
    "DECK A FADER", "DECK B FADER",
    "DECK A TRIM", "DECK B TRIM",
    "CROSSFADER",
    "DECK A EQ LOW", "DECK A EQ MID", "DECK A EQ HIGH",
    "DECK B EQ LOW", "DECK B EQ MID", "DECK B EQ HIGH",
    "DECK A FILTER", "DECK B FILTER",
    "DECK A JOG", "DECK B JOG",
    "DECK A JOG TOUCH", "DECK B JOG TOUCH",
    "DECK A LOOP IN", "DECK A LOOP OUT", "DECK A LOOP HALVE", "DECK A LOOP DOUBLE",
    "DECK B LOOP IN", "DECK B LOOP OUT", "DECK B LOOP HALVE", "DECK B LOOP DOUBLE",
    "DECK A LOOP 1", "DECK A LOOP 8", "DECK A LOOP 128",
    "DECK B LOOP 1", "DECK B LOOP 8", "DECK B LOOP 128",
    "LOAD DECK A", "LOAD DECK B",
    "BROWSE",
    "MASTER LEVEL",
    "PHONES",
]

for pad in range(1, 9):
    REQUIRED.append("DECK A HOT CUE %d" % pad)
    REQUIRED.append("DECK B HOT CUE %d" % pad)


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

    failures = []

    probe = state.get("midiProbe", {})
    if not probe.get("ok", False):
        failures.append("probe matched %s of %s" % (probe.get("matched"), probe.get("total")))
        for case in probe.get("cases", []):
            if not case.get("ok"):
                failures.append("  %s -> %s" % (case.get("message"), case.get("target")))

    mapped = set(state.get("midiMap", []))
    missing = [name for name in REQUIRED if name not in mapped]

    if missing:
        failures.append("not mapped: " + ", ".join(missing))

    # MIDI LEARN, proved by using it: pick a control, arm the button, move a message
    # the profile does not contain, then move it again and watch the control follow.
    learn = state.get("midiLearn", {})

    if not learn:
        failures.append("learn: the proof did not run")
    else:
        if not learn.get("choseTarget"):
            failures.append("learn: DECK A FADER is not in the learn list")
        if learn.get("wasBound"):
            failures.append("learn: CC 90 ch 5 was already bound, so the case proves nothing")
        if not learn.get("armed"):
            failures.append("learn: the LEARN button did not arm")
        if learn.get("learned") != "DECK A FADER":
            failures.append("learn: the message learned %s, not DECK A FADER" % learn.get("learned"))
        if not learn.get("disarmed"):
            failures.append("learn: the button stayed armed after the message")

        moved = (learn.get("gainHigh") or 0.0) - (learn.get("gainLow") or 0.0)
        if moved < 20.0:
            failures.append("learn: the learned control moved the fader %.1f dB, not the fader range" % moved)
        print("learn: DECK A FADER learned from CC 90 ch 5, fader %.1f dB -> %.1f dB"
              % (learn.get("gainLow"), learn.get("gainHigh")))

    # The output device selector, exercised through the control: the menu has to list
    # the system default plus the devices the machine reports, the named device has to
    # be one of them, and moving the selector has to leave audio running.
    device = state.get("audioDevice", {})

    if not device:
        failures.append("device: the proof did not run")
    else:
        offered = [name for name in (device.get("offered") or "").split("|") if name]
        named = device.get("namedDevice") or ""

        if len(offered) < 2:
            failures.append("device: the selector offers %s" % offered)
        if named and named not in offered:
            failures.append("device: the open device %r is not in the selector" % named)
        if not device.get("deviceOpen"):
            failures.append("device: no audio output is open after the selector moved")
        if device.get("selectedId", 0) <= 0:
            failures.append("device: the open device is not selectable in the menu")

        grew = (device.get("samplesAfter") or 0) - (device.get("samplesBefore") or 0)
        if grew <= 0:
            failures.append("device: the engine stopped rendering across the switch (%s samples)" % grew)

        print("device: %d entries offered, open device %r, %d samples rendered across the switch"
              % (len(offered), named, grew))

    if failures:
        print("FAIL")
        for line in failures:
            print(line)
        return 1

    print("PASS midi profile %s, %d bindings, probe %d of %d, %d required controls mapped"
          % (state.get("midiProfile"), state.get("midiBindings"), probe.get("matched"),
             probe.get("total"), len(REQUIRED)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "midi.out"))
