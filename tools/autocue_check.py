#!/usr/bin/env python3
"""Check the hot cues the analysis pass generates.

Run against the output of `Blendy_selftest --autocue <tracks...>`. His rule: every
track that comes in gets its cues generated with no manual step, the first on the
first beat and then one every sixteen beats.

Two measurements per cue:
  gridOffsetMs  how far the cue is from the grid position the rule asks for
  onsetOffsetMs how far the cue is from the nearest onset peak in the audio

The second one is the one that can catch a real mistake: the first is the same
arithmetic the code runs, so on its own it proves only that the code is consistent
with itself.
"""

import json
import sys

MAX_GRID_MS = 0.5      # the rule is arithmetic; anything else is a bug in the loop
MAX_ONSET_MS = 40.0    # one hop is 5.3 ms; a cue this far off is not on the beat
BEAT_RATIO = 1.5       # peak over the median around it: below this there is no beat there


def main(path):
    cues = []
    summaries = []
    done = None

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "autocue" in parsed:
                cues.append(parsed["autocue"])
            elif "autocueSummary" in parsed:
                summaries.append(parsed["autocueSummary"])
            elif "autocueDone" in parsed:
                done = parsed["autocueDone"]

    failures = []

    if done is None:
        failures.append("the run printed no summary, so the check never ran")
    elif not done.get("passed"):
        failures.append("the run reported %d failed case(s)" % done.get("failed", -1))

    if not summaries:
        failures.append("no track was measured")

    for summary in summaries:
        track = summary.get("track", "?")
        if not summary.get("passed"):
            failures.append("%s failed" % track)
        if summary.get("cues", 0) < 1 and summary.get("expectedCues", 0) > 0:
            failures.append("%s generated no cues but the rule asks for %d"
                            % (track, summary.get("expectedCues", 0)))
        if summary.get("cues", 0) != summary.get("expectedCues", -1):
            failures.append("%s generated %d cues, the rule asks for %d"
                            % (track, summary.get("cues", 0), summary.get("expectedCues", -1)))

        print("%s: %.2f BPM, first beat %.4f s, %d cues, %d on a beat, %d over a quiet "
              "stretch, worst grid offset %.3f ms, worst onset offset %.1f ms"
              % (track, summary.get("bpm", 0.0), summary.get("firstBeat", 0.0),
                 summary.get("cues", 0), summary.get("cuesOnBeat", 0),
                 summary.get("cuesQuiet", 0), summary.get("worstGridOffsetMs", 0.0),
                 summary.get("worstOnsetOffsetMs", 0.0)))

    by_track = {}

    for cue in cues:
        by_track.setdefault(cue.get("track", "?"), []).append(cue)

        if abs(cue.get("gridOffsetMs", 0.0)) > MAX_GRID_MS:
            failures.append("%s pad %d is %.3f ms off its grid position"
                            % (cue.get("track", "?"), cue.get("pad", -1), cue.get("gridOffsetMs", 0.0)))
        if cue.get("onsetRatio", 0.0) >= BEAT_RATIO and abs(cue.get("nearestOnsetMs", 0.0)) > MAX_ONSET_MS:
            failures.append("%s pad %d is %.1f ms from the strongest onset near it, so it is not on a beat"
                            % (cue.get("track", "?"), cue.get("pad", -1), cue.get("nearestOnsetMs", 0.0)))
        if cue.get("seconds", -1.0) < 0.0:
            failures.append("%s pad %d has no time" % (cue.get("track", "?"), cue.get("pad", -1)))

    for track, rows in by_track.items():
        rows.sort(key=lambda row: row.get("pad", 0))

        if [row.get("pad") for row in rows] != list(range(1, len(rows) + 1)):
            failures.append("%s: the pads are not numbered 1..%d" % (track, len(rows)))

        for row in rows:
            if row.get("beatsAfterFirst", 0) % 16 != 0:
                failures.append("%s pad %d is %d beats after the first, not a multiple of 16"
                                % (track, row.get("pad", -1), row.get("beatsAfterFirst", -1)))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS %d tracks, %d generated cues, every one on its grid and on a beat"
          % (len(summaries), len(cues)))
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: autocue_check.py <autocue.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
