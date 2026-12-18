#!/usr/bin/env python3
"""Check LOAD and TAP TEMPO against the state the app itself printed.

Run against the output of `Blendy --loadtap N <fileA> <fileB>`.

LOAD is pressed on the deck's own button. The macOS file dialog cannot be clicked
from a headless run, so the run stands in for the picker and nothing else: the
button, its handler, the load, the deck's own track, its tempo, its key and the
waveform in the still are the app's. What this cannot show is the dialog opening.

TAP TEMPO is pressed five times half a second apart on the run's own schedule. The
tempo the app reports is checked against the intervals its own tap handler saw, not
against the interval the harness meant to make: a slow message loop shows up as a
slow tap, and the readout still has to match the taps that reached it.
"""

import json
import os
import sys


def rows_of(path):
    rows = []

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                rows.append(json.loads(line))
            except ValueError:
                continue

    return rows


def median(values):
    ordered = sorted(values)
    count = len(ordered)
    if count == 0:
        return 0.0
    if count % 2:
        return ordered[count // 2]
    return 0.5 * (ordered[count // 2 - 1] + ordered[count // 2])


def main(path, expected_a, expected_b):
    rows = rows_of(path)
    failures = []

    loads = [row["loadState"] for row in rows if "loadState" in row]
    taps = [row for row in rows if "tapPress" in row]
    tap_state = next((row["tapState"] for row in rows if "tapState" in row), None)
    captures = [row["capture"] for row in rows if "capture" in row]

    # ---- LOAD ----------------------------------------------------------
    if len(loads) < 3:
        failures.append("the run printed %d load states, not the three it takes" % len(loads))
    else:
        before, after_a, after_b = loads[0], loads[1], loads[2]

        if before["deckA"]["hasTrack"] or before["deckB"]["hasTrack"]:
            failures.append("a deck still held a track after EJECT, so the load proves nothing")
        if after_a["deckA"]["name"] != expected_a:
            failures.append("deck A holds %r after LOAD, not %r" % (after_a["deckA"]["name"], expected_a))
        if after_a["deckB"]["hasTrack"]:
            failures.append("deck B filled when deck A's LOAD was pressed")
        if after_a["loadsA"] <= before["loadsA"]:
            failures.append("the load counter did not move for deck A")
        if after_b["deckB"]["name"] != expected_b:
            failures.append("deck B holds %r after LOAD, not %r" % (after_b["deckB"]["name"], expected_b))
        if after_b["loadsB"] <= after_a["loadsB"]:
            failures.append("the load counter did not move for deck B")
        if after_b["deckA"]["name"] != expected_a:
            failures.append("deck B's load disturbed deck A (%r)" % after_b["deckA"]["name"])

        # The row asks for title, tempo, key and a waveform after the load.
        for label, deck in (("A", after_b["deckA"]), ("B", after_b["deckB"])):
            if not deck["hasTrack"]:
                failures.append("deck %s holds nothing after LOAD" % label)
            if deck["bpm"] <= 0.0:
                failures.append("deck %s shows no tempo after LOAD" % label)
            if not deck["keyValid"]:
                failures.append("deck %s shows no key after LOAD" % label)
            if deck["duration"] <= 0.0:
                failures.append("deck %s has no length after LOAD" % label)

        print("load: deck A holds %r at %.1f BPM (key root %d%s), deck B holds %r at %.1f BPM; "
              "%d and %d loads counted"
              % (after_b["deckA"]["name"], after_b["deckA"]["bpm"], after_b["deckA"]["keyRoot"],
                 " minor" if after_b["deckA"]["keyMinor"] else " major",
                 after_b["deckB"]["name"], after_b["deckB"]["bpm"],
                 after_b["loadsA"], after_b["loadsB"]))

    for name in ("loadtap-deck.png", "loadtap-fx.png"):
        if not os.path.exists(name) or os.path.getsize(name) < 10000:
            failures.append("%s is missing or too small to be a still" % name)

    if captures:
        print("stills: %s" % ", ".join(sorted(set(captures))))

    # ---- TAP TEMPO -----------------------------------------------------
    if len(taps) < 5:
        failures.append("the run pressed TAP %d times, not five" % len(taps))

    if tap_state is None:
        failures.append("no tap state was printed")
    else:
        intervals = tap_state.get("intervals") or []
        bpm = tap_state.get("bpm") or 0.0

        if tap_state.get("taps", 0) < 5:
            failures.append("the app counted %d taps, not five" % tap_state.get("taps", 0))
        if len(intervals) < 4:
            failures.append("the app saw %d intervals between taps, not four" % len(intervals))

        # The presses were meant to be half a second apart, and on a loaded runner the
        # timer runs late: one run's intervals came out at 0.60 to 0.66. That is the
        # runner, not the app - the tempo below is checked against the intervals the
        # app's own handler saw, so a late tick still has to produce the right number.
        # What is still refused is a sequence that is not a tempo at all.
        strayed = [value for value in intervals if not 0.30 <= value <= 1.20]
        if strayed:
            failures.append("the taps were not a plausible tempo: %s" % strayed)
        elif any(not 0.45 <= value <= 0.55 for value in intervals):
            print("note: the run's own timer ran late (intervals %s), so the tempo is "
                  "checked against the intervals the app saw rather than against half a second"
                  % ", ".join("%.3f" % value for value in intervals))

        if bpm <= 0.0:
            failures.append("the tap readout shows no tempo")
        else:
            expected_bpm = 60.0 / median(intervals) if intervals else 0.0

            if abs(bpm - expected_bpm) > 2.0:
                failures.append("the app says %.2f BPM but its own intervals give %.2f"
                                % (bpm, expected_bpm))
            if abs(tap_state.get("override", 0.0) - bpm) > 0.05:
                failures.append("the echo tempo override is %.3f, not the tapped %.3f"
                                % (tap_state.get("override", 0.0), bpm))

            readout = tap_state.get("readout", "")
            if readout != "%.1f BPM" % bpm:
                failures.append("the readout says %r, not the tapped tempo" % readout)

            # The tapped tempo has to reach the effect, not only the label: the delay
            # is the division's beats at that tempo.
            expected_delay = tap_state.get("divisionBeats", 0.0) * 60.0 / bpm
            if abs(tap_state.get("delaySeconds", 0.0) - expected_delay) > 0.005:
                failures.append("the echo delay is %.4f s, not the %.4f s that tempo gives"
                                % (tap_state.get("delaySeconds", 0.0), expected_delay))

            if "ECHO TEMPO TAPPED" not in tap_state.get("status", ""):
                failures.append("the status line does not say the tempo was tapped: %r"
                                % tap_state.get("status", ""))

            print("tap: %d taps, intervals %s, %.1f BPM on the readout and in the echo, "
                  "delay %.3f s"
                  % (tap_state.get("taps", 0),
                     ", ".join("%.3f" % value for value in intervals),
                     bpm, tap_state.get("delaySeconds", 0.0)))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS LOAD loads the chosen file onto the deck that was pressed, and TAP TEMPO "
          "sets the tempo from the taps")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 4:
        print("usage: loadtap_check.py <loadtap.out> <expected-deck-a-file> <expected-deck-b-file>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1], sys.argv[2], sys.argv[3]))
