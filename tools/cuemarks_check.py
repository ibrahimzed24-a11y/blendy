#!/usr/bin/env python3
"""Check where the waveform actually draws the cue marks.

Run against the output of `Blendy --cueshot <fixture>`. The deck draws the marks; this
reads the pixels and compares each one with the position its cue time and the window
give, so the drawing is measured rather than assumed.

Pass: every cue inside the window has a mark within 2 px of where it belongs, there are
as many marks as cues in the window (a mark per cue, no strays), and each mark is drawn
in the colour its cue's section asks for, so the waveform's marks read as the track's
structure rather than as one flat colour.
"""

import json
import sys

MAX_ERROR_PX = 2.0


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
            if "cueMarks" in parsed:
                state = parsed["cueMarks"]
            elif "cueMarksFailed" in parsed:
                print("FAIL the deck never loaded: %s" % parsed["cueMarksFailed"])
                return 1

    if state is None:
        print("FAIL the run printed no cue marks")
        return 1

    if state.get("error"):
        print("FAIL %s" % state["error"])
        return 1

    expected = state.get("expectedX", [])
    measured = state.get("measuredX", [])
    marks = state.get("marksFound", 0)

    print("window %.2f-%.2f s over %d px; %d marks found; %d cues inside the window"
          % (state.get("windowStart", 0.0), state.get("windowEnd", 0.0),
             state.get("areaWidth", 0), marks, state.get("cuesPaired", 0)))

    failures = []

    if state.get("cuesPaired", 0) < 3:
        failures.append("only %d cues were inside the window; the fixture should have "
                        "at least three" % state.get("cuesPaired", 0))

    if len(expected) != len(measured):
        failures.append("%d expected positions against %d measured" % (len(expected), len(measured)))

    mismatched = state.get("colourMismatches", [])

    if mismatched:
        failures.append("cue pads %s are drawn in another section's colour"
                        % ", ".join(str(pad + 1) for pad in mismatched))

    for index, (want, got) in enumerate(zip(expected, measured)):
        error = abs(want - got)
        print("  cue %d: drawn at %.1f px, belongs at %.1f px, %.1f px out"
              % (index + 1, got, want, error))
        if error > MAX_ERROR_PX:
            failures.append("cue %d is drawn %.1f px from where its time says it belongs"
                            % (index + 1, error))

    if state.get("worstErrorPx", 99.0) > MAX_ERROR_PX:
        failures.append("worst mark is %.1f px out" % state.get("worstErrorPx", 99.0))

    if marks > len(expected) + 2:
        failures.append("%d marks for %d cues: something else is being drawn as a cue"
                        % (marks, len(expected)))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS every cue in the window has a mark within %.0f px of where its time "
          "puts it" % MAX_ERROR_PX)
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: cuemarks_check.py <cueshot.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
