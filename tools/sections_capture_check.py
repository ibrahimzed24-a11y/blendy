"""Checks that the deck actually draws its section meter.

Run against the JSON the capture prints for a track that has sections. A meter that
is drawn has a section name, a bar count and a row to draw in; a meter that is not
drawn reports zeros, which is what this catches.
"""
import json
import sys


def main(path):
    state = None

    for line in open(path, errors="replace"):
        line = line.strip()
        if not line.startswith("{"):
            continue
        try:
            parsed = json.loads(line)
        except ValueError:
            continue
        if "sectionMetersAtShot" in parsed:
            state = parsed["sectionMetersAtShot"]

    if state is None:
        print("FAIL the capture printed no meter state")
        return 1

    deck = state.get("a", {})
    failures = []

    if deck.get("sections", 0) < 1:
        failures.append("the fixture has no sections, so the meter cannot be judged")
    if not deck.get("section"):
        failures.append("deck A is in no section")
    if deck.get("bars", 0) < 1:
        failures.append("the section has no bars")
    if not deck.get("text"):
        failures.append("the meter has no text to draw")
    # The strip reserves six pixels for this row and draws the meter in it, so a drawn
    # meter is six tall. This asked for eight, a number nobody measured, and it failed a
    # meter that was drawn correctly: 1132 x 6 px, on a deck in GROOVE with eight bars.
    # What the check is for is a row that is not there at all, which reads zero.
    if deck.get("rowHeight", 0) < 4 or deck.get("rowWidth", 0) < 100:
        failures.append("the meter's row is %s x %s px"
                        % (deck.get("rowWidth"), deck.get("rowHeight")))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS the meter reads \"%s\" in %s, %d bars, row %d x %d px"
          % (deck["text"], deck["colour"], deck["bars"], deck["rowWidth"], deck["rowHeight"]))
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: sections_capture_check.py <sections-capture.json>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
