#!/usr/bin/env python3
"""What the 44.1 to 48 read path costs, in dB below the tone.

Reads `blendy_selftest --interp` and fails if a tone comes out worse than the floor set
here. The floors are below what the four-point cubic managed (89.5 / 46.5 / 26.4 dB), so a
regression to a shorter filter goes red instead of sounding merely "a bit dull".
"""
import json
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "interp.json"

row = None

for line in open(path):
    line = line.strip()
    if line.startswith('{"interp"'):
        row = json.loads(line)["interp"]

if row is None:
    print("FAIL no interp measurement in " + path)
    raise SystemExit(1)

# tone in Hz -> the worst THD+N allowed at 44.1 kHz in, 48 kHz out
floor = {1000.0: -100.0, 5000.0: -100.0, 10000.0: -90.0}
failures = []
lines = []

for tone in row["tones"]:
    if tone["fileRate"] != row["sourceRate"]:
        # At the file's own rate nothing is resampled; it is a control, not a floor.
        lines.append("  %5.0f Hz at %5.0f Hz: %.1f dB (control)"
                     % (tone["hz"], tone["fileRate"], tone["thdPlusNdb"]))
        continue

    allowed = floor.get(tone["hz"])
    lines.append("  %5.0f Hz at %5.0f Hz: %.1f dB (floor %.1f)"
                 % (tone["hz"], tone["fileRate"], tone["thdPlusNdb"], allowed))

    if allowed is None or tone["thdPlusNdb"] > allowed:
        failures.append("%.0f Hz is %.1f dB" % (tone["hz"], tone["thdPlusNdb"]))

print("\n".join(lines))

if failures:
    print("FAIL the read path is worse than its floor: " + ", ".join(failures))
    raise SystemExit(1)

print("PASS the 44.1 to 48 read path stays below its floor at every tone")
