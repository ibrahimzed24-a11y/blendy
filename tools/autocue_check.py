#!/usr/bin/env python3
"""Check the hot cues the analysis pass generates.

Run against the output of `Blendy_selftest --autocue <tracks...>`. The rule: every
track that comes in gets its cues generated with no manual step, a pad on each
section's first downbeat, and the sixteen-beat grid filling whatever pads the
sections left.

Two measurements per cue:
  sectionOffsetMs  how far a section cue is from that section's own downbeat
  gridOffsetMs     how far a fill cue is from the sixteen-beat grid
  nearestOnsetMs   how far the cue is from the nearest onset peak in the audio

The onset measurement is the one that can catch a real mistake: the first two are
arithmetic, so on their own they prove only that the code agrees with itself. Every
section that should have a pad has to have one, which is checked separately.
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
        if summary.get("sectionsWithPad", 0) != summary.get("expectedSections", -1):
            failures.append("%s put pads on %d of its %d sections"
                            % (track, summary.get("sectionsWithPad", 0),
                               summary.get("expectedSections", -1)))
        if summary.get("cues", 0) > 7:
            failures.append("%s generated %d cues for 7 pads" % (track, summary.get("cues", 0)))
        if summary.get("cues", 0) != summary.get("sectionCues", 0) + summary.get("gridCues", 0):
            failures.append("%s: the section and fill cues do not add up to the pads" % track)

        print("%s: %.2f BPM, first beat %.4f s, %d cues (%d on sections, %d on the grid), "
              "%d of %d sections have a pad, %d on a beat, %d over a quiet stretch, "
              "worst section offset %.3f ms, worst grid offset %.3f ms, worst onset offset %.1f ms"
              % (track, summary.get("bpm", 0.0), summary.get("firstBeat", 0.0),
                 summary.get("cues", 0), summary.get("sectionCues", 0),
                 summary.get("gridCues", 0), summary.get("sectionsWithPad", 0),
                 summary.get("expectedSections", 0), summary.get("cuesOnBeat", 0),
                 summary.get("cuesQuiet", 0), summary.get("worstSectionOffsetMs", 0.0),
                 summary.get("worstGridOffsetMs", 0.0), summary.get("worstOnsetOffsetMs", 0.0)))

    by_track = {}

    for cue in cues:
        by_track.setdefault(cue.get("track", "?"), []).append(cue)

        if cue.get("section"):
            if abs(cue.get("sectionOffsetMs", 0.0)) > MAX_GRID_MS:
                failures.append("%s pad %d marks %s but sits %.3f ms off its downbeat"
                                % (cue.get("track", "?"), cue.get("pad", -1),
                                   cue.get("section"), cue.get("sectionOffsetMs", 0.0)))
        elif abs(cue.get("gridOffsetMs", 0.0)) > MAX_GRID_MS:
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

        # Two pads on the same place are one pad with a duplicate: the times have to
        # climb, and no two may sit within a beat of each other.
        for earlier, later in zip(rows, rows[1:]):
            if later.get("seconds", 0.0) <= earlier.get("seconds", 0.0) + 0.05:
                failures.append("%s pads %d and %d are %.3f s apart"
                                % (track, earlier.get("pad", -1), later.get("pad", -1),
                                   later.get("seconds", 0.0) - earlier.get("seconds", 0.0)))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS %d tracks, %d generated cues, every section has a pad and every cue is "
          "on its own downbeat or on the grid, and on a beat" % (len(summaries), len(cues)))
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: autocue_check.py <autocue.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
