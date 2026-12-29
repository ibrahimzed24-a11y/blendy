"""The crossfader, switched off, is out of the path.

Reads `audiocheck.json` from `blendy_selftest --audiocheck`, which writes one JSON object
per line. Deck A plays a steady tone and deck B is silent.

The fader's convention, from `MixEngine`: 0.0 is deck A's own end, where deck A is fully
open (gainA = cos(0) = 1), and 1.0 is the far end, where it is shut. So the proof has two
halves: with the fader in the path, deck A is loud at its own end and silent at the far
one; with it switched off, deck A keeps its level at both ends and the two ends measure
the same. A check that only looked at the open end passed on a fader it had never heard
working, which is what went red on d64e844.
"""
import json
import sys


def load_measurements(path):
    """Every top-level object the harness printed, merged. Falls back to one document
    when the file really is a single object."""
    merged = {}

    with open(path) as handle:
        text = handle.read()

    for line in text.splitlines():
        line = line.strip()

        if not line.startswith("{"):
            continue

        try:
            document = json.loads(line)
        except json.JSONDecodeError:
            continue

        if isinstance(document, dict):
            merged.update(document)

    if merged:
        return merged

    return json.loads(text)


def main(path):
    data = load_measurements(path)
    off = data.get("crossfaderOff")

    if not isinstance(off, dict):
        print("FAIL no crossfaderOff measurement in %s" % path)
        return 1

    in_at_a = float(off["inAtA"])
    in_at_b = float(off["inAtB"])
    off_at_a = float(off["offAtA"])
    off_at_b = float(off["offAtB"])

    failures = []

    # In the path: deck A open at its own end, shut at the far end.
    if in_at_a < 0.1:
        failures.append("deck A measured %.4f with the fader at its own end, so the fader "
                        "was not passing deck A at all" % in_at_a)

    if in_at_b > 0.05:
        failures.append("deck A measured %.4f with the fader thrown to the far end, so the "
                        "fader was not in the path to begin with" % in_at_b)

    # Switched off: deck A keeps its level at both ends.
    if off_at_a < 0.1:
        failures.append("deck A measured %.4f with the crossfader switched off, so the "
                        "switch did not take the fader out" % off_at_a)

    if off_at_b < 0.1:
        failures.append("deck A measured %.4f at the far end with the crossfader switched "
                        "off, so the switch did not take the fader out" % off_at_b)

    worst = max(off_at_a, off_at_b, 1e-9)
    if abs(off_at_a - off_at_b) / worst > 0.02:
        failures.append("the two ends measured %.4f and %.4f with the fader off, so the "
                        "handle still moved the mix" % (off_at_a, off_at_b))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the crossfader out of the path: deck A %.4f at its own end and %.4f at the "
          "far end with the fader in the mix, against %.4f and %.4f with it switched off"
          % (in_at_a, in_at_b, off_at_a, off_at_b))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "audiocheck.json"))
