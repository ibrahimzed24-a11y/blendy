#!/usr/bin/env python3
"""Check the beat grid: the nudge, the queue on it, and it being kept.

Two runs of `Blendy --gridproof`: the first presses the deck's own grid button four
times - a quarter beat, then a whole beat - and the second loads the same file again
in a new process and reads what the deck and the queue are on.

What the numbers have to say:

- the deck starts on the grid the analyser found;
- a press moves the grid by a quarter beat, and the queue's mix-out, which snaps to
  the nearest beat, moves with it to a different beat;
- four presses move the grid a whole beat, and the mix-out lands back on the same
  musical point: every snap point moved with the grid, so the mix did not drift;
- after a restart the deck and the queue are still on the grid that was set.

The check does not require the mix-out to move a fixed distance on a quarter beat,
because that distance depends on which side of a beat the arithmetic landed. What it
requires is that the mix-out is always on the grid, and that moving the grid moves it.
"""

import json
import sys


def states_of(path):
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
            if "grid" in parsed:
                out.append(parsed["grid"])
    return out


def off_grid(state, beat):
    """How far the queue's mix-out sits from a beat of the deck's grid, in beats."""
    delta = (state["planStart"] - state["deckA"]["first"]) / beat
    return abs(delta - round(delta))


def main(write_path, read_path):
    failures = []

    write_states = states_of(write_path)
    read_states = states_of(read_path)

    if len(write_states) < 3:
        print("FAIL the first run printed %d grid states, not three" % len(write_states))
        return 1
    if not read_states:
        print("FAIL the second run printed no grid state")
        return 1

    before, quarter, whole = write_states[0], write_states[1], write_states[2]
    reloaded = read_states[-1]

    beat = 60.0 / before["deckA"]["bpm"]

    for name, state in (("before", before), ("quarter", quarter), ("whole", whole),
                        ("reloaded", reloaded)):
        print("%-8s first beat %.4f s, mix-out %.4f s, %.3f beats off the grid"
              % (name, state["deckA"]["first"], state["planStart"], off_grid(state, beat)))

    if abs(before["deckA"]["first"] - before["deckA"]["analysed"]) > 0.001:
        failures.append("the deck did not start on the analysed grid (%.4f against %.4f)"
                        % (before["deckA"]["first"], before["deckA"]["analysed"]))

    for name, state in (("before", before), ("quarter", quarter), ("whole", whole),
                        ("reloaded", reloaded)):
        if off_grid(state, beat) > 0.01:
            failures.append("the queue's mix-out is not on the grid %s (%.4f s, %.3f beats off)"
                            % (name, state["planStart"], off_grid(state, beat)))

    quarter_moved = quarter["deckA"]["first"] - before["deckA"]["first"]
    print("one press moved the grid %.4f s (a quarter beat is %.4f s)"
          % (quarter_moved, beat * 0.25))
    if abs(quarter_moved - beat * 0.25) > 0.01:
        failures.append("one press moved the grid %.4f s, not the %.4f s of a quarter beat"
                        % (quarter_moved, beat * 0.25))

    if abs(quarter["planStart"] - before["planStart"]) < 0.01:
        failures.append("the queue's mix-out did not move when the grid did")

    whole_moved = whole["deckA"]["first"] - before["deckA"]["first"]
    print("four presses moved the grid %.4f s (one beat is %.4f s)" % (whole_moved, beat))
    if abs(whole_moved - beat) > 0.01:
        failures.append("four presses moved the grid %.4f s, not the %.4f s of one beat"
                        % (whole_moved, beat))

    drifted = whole["planStart"] - before["planStart"]
    print("on a whole beat of grid the mix-out is %.4f s from where it started" % drifted)
    if abs(drifted) > 0.02:
        failures.append("the mix-out drifted %.4f s on a whole-beat grid shift" % drifted)

    if abs(reloaded["deckA"]["first"] - whole["deckA"]["first"]) > 0.001:
        failures.append("the grid was not kept: %.4f s after a restart, %.4f s before it"
                        % (reloaded["deckA"]["first"], whole["deckA"]["first"]))
    if abs(reloaded["planStart"] - whole["planStart"]) > 0.02:
        failures.append("the queue was not on the kept grid after a restart (%.4f against %.4f)"
                        % (reloaded["planStart"], whole["planStart"]))

    if len(write_states) >= 4:
        moved = write_states[3]
        print("the downbeat moved to beat %d (from %d), first beat %.4f s, mix-out %.4f s"
              % (moved["deckA"]["phase"] + 1, whole["deckA"]["phase"] + 1,
                 moved["deckA"]["first"], moved["planStart"]))

        if moved["deckA"]["phase"] != (whole["deckA"]["phase"] + 1) % 4:
            failures.append("the phase button moved the downbeat to %d from %d"
                            % (moved["deckA"]["phase"], whole["deckA"]["phase"]))
        if abs(moved["deckA"]["first"] - whole["deckA"]["first"]) > 0.001:
            failures.append("moving the downbeat moved the first beat by %.4f s"
                            % (moved["deckA"]["first"] - whole["deckA"]["first"]))
        if abs(moved["planStart"] - whole["planStart"]) > 0.02:
            failures.append("moving the downbeat moved the queue's mix-out by %.4f s"
                            % (moved["planStart"] - whole["planStart"]))
        if read_states and read_states[-1]["deckA"]["phase"] != moved["deckA"]["phase"]:
            failures.append("the downbeat was not kept: %d after a restart, %d before it"
                            % (read_states[-1]["deckA"]["phase"], moved["deckA"]["phase"]))

    if "GRID" not in whole.get("status", ""):
        failures.append("the status line did not mention the grid: %r" % whole.get("status", ""))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the grid moves a quarter beat a press, the queue snaps to it, and it is kept")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print("usage: grid_check.py <grid-write.out> <grid-read.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1], sys.argv[2]))
