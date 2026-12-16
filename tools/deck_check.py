#!/usr/bin/env python3
"""Measure one deck control per recording.

Each control runs in its own app launch with its own recording: a flat deck
playing from the top, one press six seconds in, then ten more seconds of the
same material. Comparing the two halves of that file says what the press did,
without any other control or any earlier case in the way.
"""

import glob
import json
import os
import sys

from mode_check import Audio, autocorrelation

CASES = [
    "GAIN -6 dB",
    "LOW -18 dB",
    "MID -18 dB",
    "HIGH -18 dB",
    "FILTER",
    "LOOP 4 beats",
    "SYNC",
]

# The app's own crossovers: a low shelf at 200 Hz, a peak at 1 kHz, a high shelf at
# 4 kHz, and the knobs clamp at 12 dB. Probing anywhere else measures the material,
# not the control.
LOW, MID, HIGH = 80.0, 1000.0, 8000.0
BPM = 124.0
PRE = (2.5, 4.5)
POST = (8.0, 12.0)


def rows_of(path):
    out = []
    for line in open(path):
        line = line.strip()
        if line.startswith('{"proof"'):
            try:
                out.append(json.loads(line)["proof"])
            except Exception:
                pass
    return out


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else "deckproof"
    logs = sorted(glob.glob(os.path.join(directory, "case-*.json")))
    if not logs:
        raise SystemExit(f"{directory}: no case-*.json")

    failures = []
    measured = 0

    for log in logs:
        name = os.path.basename(log)[len("case-"):-len(".json")]
        try:
            index = int(name)
        except ValueError:
            continue

        wav = log[:-len(".json")] + ".wav"
        if not os.path.exists(wav):
            failures.append(f"case {index}: no recording")
            continue

        audio = Audio(wav)
        rows = rows_of(log)
        label = CASES[index] if index < len(CASES) else f"case {index}"
        measured += 1
        print(f"\ncase {index}: {label}  ({audio.frames / audio.rate:.1f} s)")

        pre_low, pre_mid, pre_high = (audio.tone(PRE[0], PRE[1], f) for f in (LOW, MID, HIGH))
        post_low, post_mid, post_high = (audio.tone(POST[0], POST[1], f) for f in (LOW, MID, HIGH))
        pre_rms, post_rms = audio.rms(*PRE), audio.rms(*POST)
        print(f"  {LOW:.0f} Hz {pre_low:6.1f} -> {post_low:6.1f}   {MID:.0f} Hz {pre_mid:6.1f} -> {post_mid:6.1f}   "
              f"{HIGH:.0f} Hz {pre_high:6.1f} -> {post_high:6.1f}   rms {pre_rms:6.1f} -> {post_rms:6.1f}")

        if index == 0:
            change = post_rms - pre_rms
            print(f"  measured: the level moves {change:+.1f} dB")
            if not (-9.5 <= change <= -3.0):
                failures.append(f"case 0: GAIN -6 dB moved the level {change:+.1f} dB")

        elif index in (1, 2, 3):
            band = {1: (LOW, "LOW"), 2: (MID, "MID"), 3: (HIGH, "HIGH")}[index]
            freq, band_name = band
            own = {LOW: (pre_low, post_low), MID: (pre_mid, post_mid), HIGH: (pre_high, post_high)}[freq]
            drop = own[0] - own[1]
            others = [abs(a - b) for f, (a, b) in
                      {LOW: (pre_low, post_low), MID: (pre_mid, post_mid), HIGH: (pre_high, post_high)}.items()
                      if f != freq]
            print(f"  measured: {band_name} falls {drop:+.1f} dB, the other bands move "
                  f"{max(others):.1f} dB at most")
            if drop < 8.0:
                failures.append(f"case {index}: {band_name} fell only {drop:+.1f} dB")
            if max(others) > 5.0:
                failures.append(f"case {index}: {band_name} moved the other bands by {max(others):.1f} dB")

        elif index == 4:
            top = pre_high - post_high
            low = abs(pre_low - post_low)
            print(f"  measured: the top falls {top:+.1f} dB while the low moves {low:.1f} dB")
            if top < 8.0:
                failures.append(f"case 4: FILTER did not take the top down ({top:+.1f} dB)")
            if low > 6.0:
                failures.append(f"case 4: FILTER moved the low band {low:.1f} dB")

        elif index == 5:
            step = 0.05
            env = audio.envelope(POST[0], POST[1], MID, step)
            lag = max(1, int(round((4 * 60.0 / BPM) / step)))
            r = autocorrelation(env, lag)
            print(f"  measured: the loop repeats at 4 beats, correlation {r:+.2f} "
                  f"(lag {lag * step:.2f} s)")
            if r < 0.35:
                failures.append(f"case 5: LOOP did not repeat at 4 beats ({r:+.2f})")

        elif index == 6:
            rate = None
            for row in reversed(rows):
                controls = row.get("deckAControls") or {}
                if "rate" in controls:
                    rate = controls["rate"]
                    break
            want = 128.0 / 124.01
            print(f"  measured: SYNC left deck A's rate at {rate} (deck B is 128, deck A 124, "
                  f"so {want:.4f})")
            if rate is None or abs(rate - want) > 0.02:
                failures.append(f"case 6: SYNC left the rate at {rate}")

    print(f"\ncases measured: {measured}")
    print("PASS: every deck control did what it claims" if not failures
          else f"FAIL: {len(failures)} checks did not")
    for failure in failures:
        print("  - " + failure)

    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
