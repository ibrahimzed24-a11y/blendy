#!/usr/bin/env python3
"""The deck at unity must be the file.

Reads `blendy_selftest --null` and holds two things:

- beyond the first 64 samples, the output is the input sample for sample, with no
  difference at all. That is the claim that matters: nothing in the deck colours a file
  that needs no conversion.
- the first 64 samples are within -80 dB of the file. They are the deck's own start-up
  and they are reported rather than hidden, because a difference there that grew would
  be a fault, and a proof that quietly skipped them would not show it.
"""
import json
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "null.json"

row = None

for line in open(path):
    line = line.strip()
    if line.startswith('{"null"'):
        row = json.loads(line)["null"]

if row is None:
    print("FAIL no null measurement in " + path)
    raise SystemExit(1)

startup = row.get("peakAfterStartup", 0.0)
worst = row.get("maxDiff", 1.0)

print("  %d samples compared, %d differ by more than 1e-9"
      % (row["samplesCompared"], row.get("samplesOver1e-9", 0)))
print("  first sample that differs: %d" % row.get("firstDifferenceSample", -1))
print("  largest difference after the first 64 samples: %.9f" % startup)
print("  largest difference anywhere: %.9f" % worst)

if startup != 0.0:
    print("FAIL the deck is not the file after its start-up: largest difference %.9f" % startup)
    raise SystemExit(1)

if worst > 1.0e-4:
    print("FAIL the deck colours the start of the file: largest difference %.9f" % worst)
    raise SystemExit(1)

if row.get("exact"):
    print("PASS the deck at unity is the file: %d samples, largest difference 0.0"
          % row["samplesCompared"])
else:
    print("PASS the deck at unity is the file after its first 64 samples, and the start "
          "differs by %.1f dB" % row.get("maxDiffDb", -200.0))
