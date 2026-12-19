#!/usr/bin/env python3
"""Read what the analyser makes of real music, and where a transition lands on it.

`blendy_selftest <track A> <track B>` prints one JSON document: each track's tempo,
confidence, key, first beat and bar phase, then the transition it played and where it
started against the grid it armed for.

This check does not pass or fail the build on musical taste. It prints the numbers a
DJ would care about and flags the cases where the analysis is guessing: a tempo it is
not sure of, a first beat that lands late in the track, or a transition that started
somewhere other than the downbeat it aimed at.
"""

import json
import sys


def main(argv):
    if len(argv) != 2:
        print("usage: realmusic_check.py <realmusic.out>")
        return 2

    text = open(argv[1], "r", errors="replace").read()

    # The document starts at the first line that is a lone brace: the binary prints its
    # JSON after whatever it logged first.
    start = -1

    for index, line in enumerate(text.splitlines(True)):
        if line.strip() == "{":
            start = sum(len(previous) for previous in text.splitlines(True)[:index])
            break

    if start < 0:
        print("FAIL no analysis JSON in the output")
        return 1

    try:
        document = json.loads(text[start:])
    except ValueError as error:
        print("FAIL the analysis JSON does not parse: %s" % error)
        return 1

    concerns = []

    for track in document.get("tracks", []):
        print("%s" % track.get("title", "?"))
        print("  tempo %.2f BPM, confidence %.2f, key %s (%s)"
              % (track.get("bpm", 0.0), track.get("bpmConfidence", 0.0),
                 track.get("key", "?"), track.get("camelot", "?")))
        print("  first beat %.4f s, bar phase %d, %d sections, %d s of music analysed in %.2f s"
              % (track.get("firstBeatSeconds", 0.0), track.get("barPhaseBeats", 0),
                 track.get("sections", 0), round(track.get("durationSeconds", 0)),
                 track.get("analysisSeconds", 0.0)))

        if track.get("bpmConfidence", 1.0) < 0.5:
            concerns.append("%s: the tempo is a guess, confidence %.2f"
                            % (track.get("title", "?"), track.get("bpmConfidence", 0.0)))

        if track.get("firstBeatSeconds", 0.0) > 2.0:
            concerns.append("%s: the first beat is %.2f s in, so this track has a real lead-in"
                            % (track.get("title", "?"), track.get("firstBeatSeconds", 0.0)))

        if track.get("keyAmbiguous"):
            concerns.append("%s: two keys fit, shown as %s"
                            % (track.get("title", "?"), track.get("keyDetail", "")))

    transition = document.get("transition", {})

    if transition:
        print("transition: %d beats at %.2f BPM is %.3f s"
              % (transition.get("beats", 0), transition.get("bpm", 0.0),
                 transition.get("lengthSeconds", 0.0)))
        print("  armed for the downbeat at %.4f s, started at %.4f s, %.1f ms out"
              % (transition.get("expectedStartSeconds", 0.0),
                 transition.get("actualStartSeconds", 0.0),
                 transition.get("startErrorMs", 0.0)))

        if abs(transition.get("startErrorMs", 0.0)) > 15.0:
            concerns.append("the transition started %.1f ms from the downbeat it armed for"
                            % transition.get("startErrorMs", 0.0))

    for concern in concerns:
        print("NOTE %s" % concern)

    print("read %d tracks and one transition from real music" % len(document.get("tracks", [])))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
