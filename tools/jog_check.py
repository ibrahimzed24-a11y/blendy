#!/usr/bin/env python3
"""Check the jog wheel and the platter touch, as the controller sends them.

Run against the output of `Blendy --jogproof`. Every message goes through the app's
own controller map: CC 0x22 on channel 1 for the wheel and note 0x36 for the platter
touch, which is what the DDJ-REV1 profile says.

What is measured, and why it matters:

- a stopped deck: ten ticks of the wheel move the playhead a tenth of a second, and
  ten ticks back bring it home;
- a hand on the platter: half a second of wall time does not move the playhead, which
  is the difference between scratching and playing with jumps;
- the same hand: twenty ticks move it two tenths, exactly what the wheel sent;
- the hand off: ten more ticks move it another tenth;
- playing with no hand on the platter: the wheel bends the rate instead of jumping.
"""

import json
import sys

TICK = 0.01


def main(path):
    states = {}

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "jog" in parsed:
                states[parsed["jog"]["phase"]] = parsed["jog"]

    failures = []
    needed = ["stopped", "forward", "back", "held", "scrub", "nudge", "playing", "bend", "after"]

    for phase in needed:
        if phase not in states:
            failures.append("the run never printed the %s state" % phase)

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    stopped = states["stopped"]["pos"]
    forward = states["forward"]["pos"]
    back = states["back"]["pos"]
    held = states["held"]["pos"]
    scrub = states["scrub"]["pos"]
    nudge = states["nudge"]["pos"]
    playing = states["playing"]["pos"]
    bend = states["bend"]
    after = states["after"]["pos"]

    print("stopped at %.3f s" % stopped)

    moved = forward - stopped
    print("ten ticks forward: %.3f s (wanted %.2f)" % (moved, 10 * TICK))
    if abs(moved - 10 * TICK) > 0.02:
        failures.append("the wheel moved the playhead %.3f s, not the %.2f s it sent"
                        % (moved, 10 * TICK))

    returned = back - stopped
    print("ten ticks back: %.3f s from where it started" % returned)
    if abs(returned) > 0.03:
        failures.append("ten ticks back left the playhead %.3f s from home" % returned)

    if not states["held"]["scrubbing"]:
        failures.append("the platter touch did not put the deck into scrub")
    drifted = held - back
    print("half a second with the platter held: %.3f s of movement (wanted 0.000)" % drifted)
    if abs(drifted) > 0.01:
        failures.append("the clock moved the playhead %.3f s while a hand was on the platter"
                        % drifted)

    scrubbed = scrub - held
    print("twenty ticks with the hand on: %.3f s (wanted %.2f)" % (scrubbed, 20 * TICK))
    if abs(scrubbed - 20 * TICK) > 0.02:
        failures.append("the scratch moved the playhead %.3f s, not the %.2f s it sent"
                        % (scrubbed, 20 * TICK))
    # The hand is still on the platter at this point, so the deck has to be scrubbing.
    # The release is the press after it, and the nudge state is where that shows.
    if not states["scrub"]["scrubbing"]:
        failures.append("the deck stopped scrubbing while the hand was still on the platter")
    if states["nudge"]["scrubbing"]:
        failures.append("the deck was still scrubbing after the platter was released")

    nudged = nudge - scrub
    print("ten ticks with the hand off: %.3f s (wanted %.2f)" % (nudged, 10 * TICK))
    if abs(nudged - 10 * TICK) > 0.02:
        failures.append("with the platter released the wheel moved the playhead %.3f s, "
                        "not the %.2f s it sent" % (nudged, 10 * TICK))

    if not states["playing"]["playing"]:
        failures.append("PLAY did not start the deck for the bend")
    if after <= playing:
        failures.append("the playing deck did not advance (%.3f to %.3f)" % (playing, after))
    else:
        print("playing: %.3f s, then %.3f s after the wheel" % (playing, after))

    rate = bend["rate"]
    print("a turned wheel with no hand on it: rate %.4f" % rate)
    if abs(rate - 1.0) < 0.005:
        failures.append("the wheel did not bend the pitch on a playing deck (rate %.4f)" % rate)
    if abs(rate - 1.0) > 0.06:
        failures.append("the bend ran to %.4f, past what the wheel asked for" % rate)
    if bend["scrubbing"]:
        failures.append("the deck was scrubbing with no hand on the platter")

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the wheel scratches under a hand, moves a stopped deck, and bends a playing one")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: jog_check.py <jog.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
