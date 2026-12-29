#!/usr/bin/env python3
"""The deck at unity must be the file.

Reads the output of `blendy_selftest --null` and fails unless the output is the input
sample for sample. Anything else - a gain, a filter that is meant to be bypassed, a
fade at the top - is the deck colouring the sound, which is what "not hi-fi" meant.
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

if not row["exact"] or row["maxDiff"] != 0.0:
    print("FAIL the deck is not the file: max difference %.9f at sample %d of %d"
          % (row["maxDiff"], row["firstDifferenceSample"], row["samplesCompared"]))
    raise SystemExit(1)

print("PASS the deck at unity is the file: %d samples, largest difference 0.0"
      % row["samplesCompared"])
