"""The crossfader, switched off, is out of the path.

Reads `selftest.json` from `blendy_selftest --synthetic`. Deck A plays a steady tone and
deck B is silent, so at the fader's A end the mix is deck A faded out. With the crossfader
switched off, deck A has to keep its level wherever the handle is, and the two ends have to
measure the same: a fader that is out of the path cannot favour either deck.
"""
import json
import sys


def main(path):
    data = json.load(open(path))
    off = data.get("crossfaderOff")

    if not isinstance(off, dict):
        print("FAIL no crossfaderOff measurement in %s" % path)
        return 1

    in_at_a = float(off["inAtA"])
    off_at_a = float(off["offAtA"])
    off_at_b = float(off["offAtB"])

    failures = []

    # With the fader in the path at A's end, deck A is faded out: it has to be quiet.
    if in_at_a > 0.05:
        failures.append("deck A measured %.4f with the fader at its own end, so the fader "
                        "was not in the path to begin with" % in_at_a)

    # Switched off, deck A keeps its level, and both ends measure the same.
    if off_at_a < 0.1:
        failures.append("deck A measured %.4f with the crossfader switched off, so the "
                        "switch did not take the fader out" % off_at_a)

    worst = max(off_at_a, off_at_b, 1e-9)
    if abs(off_at_a - off_at_b) / worst > 0.02:
        failures.append("the two ends measured %.4f and %.4f with the fader off, so the "
                        "handle still moved the mix" % (off_at_a, off_at_b))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the crossfader out of the path: deck A %.4f at the fader's own end and "
          "%.4f at the far end, against %.4f with the fader in the mix"
          % (off_at_a, off_at_b, in_at_a))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "selftest.json"))
