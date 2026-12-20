#!/usr/bin/env python3
"""Check the eight cue pads on deck A.

Run against the output of `Blendy --cuepadsproof N`. For each pad the proof places the
playhead, presses the pad to set a cue, moves the playhead most of a track away, presses
the same pad again, and reads where the playhead is. The playhead is placed by the
proof; the pads are the controls under test, and every press is the pad's own click.
"""

import json
import re
import sys

SET = re.compile(r"CUE (\d+) SET AT ([0-9.]+) S")


def main(path):
    sets, recalls = {}, {}
    failures = []

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            state = parsed.get("cuePad")
            if not state:
                continue
            if state.get("phase") == "set":
                sets[state["pad"]] = state
            else:
                recalls[state["pad"]] = state

    if len(sets) < 8 or len(recalls) < 8:
        failures.append("the run printed %d set states and %d recall states, not eight each"
                        % (len(sets), len(recalls)))

    positions = []

    for pad in range(1, 9):
        set_state = sets.get(pad)
        recall_state = recalls.get(pad)

        if set_state is None or recall_state is None:
            failures.append("pad %d has no set and recall state" % pad)
            continue

        match = SET.search(set_state.get("status", ""))
        if not match or int(match.group(1)) != pad:
            failures.append("pad %d did not say it set a cue: %r" % (pad, set_state.get("status", "")))
            continue

        cue_at = float(match.group(2))
        positions.append(cue_at)

        if abs(set_state.get("pos", -1.0) - cue_at) > 0.05:
            failures.append("pad %d set its cue at %.3f but the playhead was at %.3f"
                            % (pad, cue_at, set_state.get("pos", -1.0)))

        landed = recall_state.get("pos", -1.0)
        status = recall_state.get("status", "")

        if "SET AT" in status:
            failures.append("pad %d set a cue on the recall press instead of jumping: %r"
                            % (pad, status))
        if not status.startswith("CUE %d" % pad):
            failures.append("pad %d's recall does not say which cue it took: %r" % (pad, status))
        if abs(landed - cue_at) > 0.05:
            failures.append("pad %d recalled %.3f, not the cue at %.3f" % (pad, landed, cue_at))
        if abs(landed - 21.0) < 5.0:
            failures.append("pad %d left the playhead where it was (%.3f s)" % (pad, landed))

        print("pad %d: set at %.2f s, playhead moved to 21.00 s, pad took it back to %.2f s"
              % (pad, cue_at, landed))

    # The same eight cues, pressed on the controller: the note the DDJ-REV1 profile
    # binds to each pad, through the handler a real message takes.
    midi_rows = {}

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            state = parsed.get("cuePadMidi")
            if state:
                midi_rows[state.get("pad")] = state

    if len(midi_rows) < 8:
        failures.append("the controller pressed %d pads, not eight" % len(midi_rows))

    for pad in range(1, 9):
        state = midi_rows.get(pad)

        if state is None:
            failures.append("pad %d was never pressed on the controller" % pad)
            continue
        if not state.get("bound"):
            failures.append("pad %d's note is not bound to that hot cue in the map" % pad)
        if abs(state.get("errorMs", 999.0)) > 5.0:
            failures.append("pad %d's note landed %.2f ms from its cue"
                            % (pad, state.get("errorMs", 999.0)))

        print("pad %d: controller CH %d NOTE %d -> cue %.2f s, playhead %.2f s, %.2f ms off"
              % (pad, state.get("channel", -1), state.get("note", -1),
                 state.get("cueSeconds", -1.0), state.get("pos", -1.0), state.get("errorMs", 0.0)))

    if len(set(positions)) != len(positions):
        failures.append("two pads set their cue at the same place: %s" % positions)

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS all eight cue pads set a cue where the playhead was and jump back to it, and the controller's notes take the same eight cues")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: cuepads_check.py <cuepads.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
