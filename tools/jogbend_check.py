#!/usr/bin/env python3
"""The jog ring, as beatmatching uses it.

A turn has to move the tempo while the deck plays, move it further the further he
turns, and put it back on the fader's rate when he lets go. The numbers come from
the app's own MIDI entry point, so the map, the handler and the bend are the ones
the controller drives.
"""

import json
import sys

PER_TICK = 0.0025


def main():
    path = sys.argv[1]
    states = []

    try:
        with open(path) as handle:
            for line in handle:
                line = line.strip()
                if line.startswith('{"jogBend"'):
                    states.append(json.loads(line)["jogBend"])
    except FileNotFoundError:
        print(f"FAIL no run output at {path}")
        return 1

    if len(states) < 4:
        print(f"FAIL the run reported {len(states)} jog states, not the four it takes")
        return 1

    before, five, twenty, released = states[0], states[1], states[2], states[-1]
    failures = 0

    def check(condition, good, bad):
        nonlocal failures
        if condition:
            print("PASS " + good)
        else:
            print("FAIL " + bad)
            failures += 1

    print(f"  measured: rate before {before['rate']:.5f}, after five detents "
          f"{five['rate']:.5f}, after twenty {twenty['rate']:.5f}, after release "
          f"{released['rate']:.5f}")
    print(f"  measured: readout {five['readout']!r} while five detents in, "
          f"playing {five['playedBpm']:.2f} BPM")

    check(abs(before["rate"] - 1.0) < 1e-4,
          "the deck starts on the fader's rate",
          f"the deck starts at rate {before['rate']}, not 1.0")

    check(five["rate"] > before["rate"] + 0.5 * 5 * PER_TICK,
          "five detents move the tempo forward",
          f"five detents left the rate at {five['rate']}")

    check(twenty["rate"] > five["rate"] + 0.5 * 15 * PER_TICK,
          "twenty detents bend further than five: the bend follows how far he turns",
          f"twenty detents bent {twenty['rate'] - five['rate']:.5f}, no more than five")

    check(abs(released["rate"] - 1.0) < 1e-3,
          "letting go puts the tempo back on the fader's rate",
          f"after release the rate is {released['rate']}, not 1.0")

    check(released["bending"] is False,
          "the bend has ended",
          "the deck is still bending after release")

    readout = float(five["readout"])
    check(abs(readout - five["playedBpm"]) < 0.15,
          f"the readout says {five['readout']}, which is the tempo being played",
          f"the readout says {five['readout']} while the deck plays {five['playedBpm']:.2f}")

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
