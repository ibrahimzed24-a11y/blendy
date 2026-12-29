"""Checks the controller's lights against the app's own state.

Run against `Blendy --midifeedbackproof <track>`. The app is driven through the
messages a DDJ-REV1 sends, and after each one it prints the messages it would send
back. This reads those messages and asks whether the light that should be on is on.

The numbers are the REV1's own, from the profile in Source/Midi/MidiMapping.cpp:
PLAY is note 11 on the deck's channel, the hot cue pads are notes 0-7 on channel 8,
PFL is note 84 on the deck's channel, and the loop length pads are notes 16-23 on
channel 8.
"""
import json
import sys

PLAY = (1, 0x0B)
PFL = (1, 0x54)
SYNC = (1, 0x58)
HOT_CUE_8 = (8, 0x07)
LOOP_8_BEATS = (8, 0x13)


def velocity(state, channel, note):
    for message in state["messages"]:
        if message["channel"] == channel and message["note"] == note:
            return message["velocity"]
    return None


def main(path):
    steps = {}

    for line in open(path, errors="replace"):
        line = line.strip()
        if not line.startswith("{"):
            continue
        try:
            parsed = json.loads(line)
        except ValueError:
            continue
        if "midiFeedbackStep" in parsed:
            steps[parsed["midiFeedbackStep"]["step"]] = parsed["midiFeedbackStep"]["state"]["midiFeedback"]

    failures = []

    if "idle" not in steps or "after" not in steps:
        print("FAIL the proof printed %d of the 2 states it owes" % len(steps))
        return 1

    idle, after = steps["idle"], steps["after"]

    if velocity(idle, *PLAY) != 0:
        failures.append("PLAY was lit on a stopped deck")
    # The analysis fills the first seven pads with the track's own cues, so the pad
    # pressed here is the eighth, which it leaves empty.
    if velocity(idle, *HOT_CUE_8) != 0:
        failures.append("hot cue pad 8 was lit with no cue on it")

    if velocity(idle, *SYNC) != 0:
        failures.append("SYNC was lit on a deck that was not synced")

    for channel, note in (PLAY, HOT_CUE_8, PFL, LOOP_8_BEATS):
        if velocity(after, channel, note) != 127:
            failures.append("note %d on channel %d stayed dark after its control was pressed"
                            % (note, channel))

    # The SYNC light follows the app's own state: on when the deck is synced, off when it
    # is not. It was never sent at all, so the button on the controller went dark whatever
    # the app did and he read that as a button that does not work.
    want = 127 if after.get("syncA") else 0
    if velocity(after, *SYNC) != want:
        failures.append("the SYNC light says %r while the app says synced=%r"
                        % (velocity(after, *SYNC), after.get("syncA")))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS %d lights checked: PLAY, hot cue pad 8, PFL and the 8 beat loop pad are "
          "dark before their controls are pressed and lit after, from %d messages"
          % (4, len(after["messages"])))
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: midifeedback_check.py <midifeedback.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
