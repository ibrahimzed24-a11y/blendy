#!/usr/bin/env python3
"""Check that PLAY with no output device refuses and says why.

Run against the output of `Blendy --nodeviceproof N`. A runner has an audio device,
so the app is put into the state a machine with no output leaves it in: the device
is closed, and PLAY is then pressed on the deck's own button. What this measures is
the refusal - the line, the deck staying stopped, nothing rendering - not the
unplugging of hardware, which no runner can do.
"""

import json
import os
import sys


def main(path):
    proof = None

    with open(path, "r", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                parsed = json.loads(line)
            except ValueError:
                continue
            if "proof" in parsed:
                proof = parsed["proof"]

    failures = []

    if proof is None:
        print("FAIL no state line in %s" % path)
        return 1

    state = proof.get("noDevice") or {}

    if not state:
        failures.append("the no-device proof did not run")
    else:
        if not state.get("noDevice"):
            failures.append("an output device was still open when PLAY was pressed")
        if state.get("deviceOpen"):
            failures.append("the app still reports the device as open")
        if "NO AUDIO OUTPUT" not in state.get("status", ""):
            failures.append("the status line does not say there is no output: %r"
                            % state.get("status", ""))
        # The press has to be refused for the device, not for an empty deck: the line
        # has to name the deck it would not start.
        if "CANNOT PLAY" not in state.get("status", ""):
            failures.append("PLAY was not refused with a reason: %r" % state.get("status", ""))
        if not state.get("deckAHasTrack"):
            failures.append("the deck was empty, so PLAY would have been refused for the "
                            "wrong reason")
        if state.get("deckAPlaying"):
            failures.append("the deck started with no output device")
        if state.get("samplesAfter") != state.get("samplesBefore"):
            failures.append("the engine kept rendering with no device (%s to %s samples)"
                            % (state.get("samplesBefore"), state.get("samplesAfter")))

        # The box is read before the status line, so it has to say there is no device
        # rather than keeping the name of the one that used to be open.
        selector = state.get("selector", "")
        if "NO OUTPUT DEVICE" not in selector:
            failures.append("the device box still names a device with none open: %r" % selector)

        print("no device: status %r, box %r, deck A %s playing, %s samples rendered"
              % (state.get("status", ""),
                 selector,
                 "kept" if state.get("deckAPlaying") else "not",
                 (state.get("samplesAfter") or 0) - (state.get("samplesBefore") or 0)))

    if not os.path.exists("nodevice.png") or os.path.getsize("nodevice.png") < 10000:
        failures.append("nodevice.png is missing or too small to be a still")

    if failures:
        for failure in failures:
            print("FAIL %s" % failure)
        return 1

    print("PASS PLAY with no output device refuses and says why")
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: nodevice_check.py <nodevice.out>")
        raise SystemExit(2)

    raise SystemExit(main(sys.argv[1]))
