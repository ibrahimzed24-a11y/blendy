"""The cue mix reaches a second device without drifting.

Two audio devices are two clocks. `blendy_selftest --cuefeed N` pushes a ramp into the
cue feed at the master's rate and pulls it back at a cue rate that is deliberately wrong
by seven parts in a thousand, which is far more than two real devices differ by, for N
seconds of audio. This reads what that run measured and asks the questions that matter:

  - the feed never ran dry and never overflowed
  - the reader settled on the ratio between the two clocks, to better than a fifth of a
    percent
  - the distance between what the master pushed and what the cue device got did not move
    by more than fifty milliseconds over the whole run, which is the drift
"""
import json
import sys


def main(path):
    rows = []

    for line in open(path):
        line = line.strip()

        if line.startswith('{"cueFeed"'):
            rows.append(json.loads(line)["cueFeed"])

    if not rows:
        print("FAIL no cueFeed measurement in %s" % path)
        return 1

    row = rows[-1]
    failures = []

    if row["underruns"] != 0:
        failures.append("the cue device asked for %d frames it did not get" % row["underruns"])

    if row["overruns"] != 0:
        failures.append("the master pushed %d frames into a full buffer" % row["overruns"])

    if row["minFill"] <= 0:
        failures.append("the buffer ran dry: minFill %d" % row["minFill"])

    if row["correctionError"] > 0.002:
        failures.append("the correction settled %.6f from the ratio between the clocks"
                        % row["correctionError"])

    if row["latencySpreadFrames"] > 0.05 * 48000.0:
        failures.append("the distance between the two devices moved by %.1f frames over %.0f s"
                        % (row["latencySpreadFrames"], row["seconds"]))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the cue feed over %.0f s at a %.4f%% clock difference: fill %d-%d of %d, "
          "correction %.6f against %.6f, drift %.1f frames (%.2f ms), %d underruns"
          % (row["seconds"], (row["rateRatio"] - 1.0) * -100.0, row["minFill"], row["maxFill"],
             row["targetFill"], row["correction"], row["rateRatio"], row["latencySpreadFrames"],
             row["latencySpreadFrames"] / 48.0, row["underruns"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "cuefeed.json"))
