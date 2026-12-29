"""The crossfader, switched off, is out of the path.

Reads `selftest.json` from `blendy_selftest --synthetic`. The harness writes one JSON
object per line, so the file is a stream of documents rather than one object: this reads
every line, merges the objects, and only then looks for the measurement. Reading it with
a single `json.load` was the bug that turned a working measurement into a red build.
"""
import json
import sys


def load_measurements(path):
    """Every top-level object the harness printed, merged. Falls back to one document
    when the file really is a single object."""
    merged = {}

    with open(path) as handle:
        text = handle.read()

    lines = [line.strip() for line in text.splitlines() if line.strip()]

    for line in lines:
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
