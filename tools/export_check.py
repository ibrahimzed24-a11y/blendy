#!/usr/bin/env python3
"""Where the recording went, as the app itself says it.

RECORD is pressed, the decks play, the recording is stopped, then SHOW is pressed.
The folder the app names has to be the folder the file is in: a control that says
"here it is" while pointing somewhere else is the same complaint as no control at
all.
"""

import json
import sys


def main():
    path = sys.argv[1]
    state = None

    try:
        with open(path) as handle:
            for line in handle:
                line = line.strip()
                if line.startswith('{"export"'):
                    state = json.loads(line)["export"]
    except FileNotFoundError:
        print(f"FAIL no run output at {path}")
        return 1

    if state is None:
        print("FAIL the run reported nothing about where the recording went")
        return 1

    print(f"  measured: file {state['file']!r} in {state['folder']!r}, "
          f"exists {state['exists']}, {state['bytes']} bytes")
    print(f"  measured: after SHOW the line says {state['status']!r}")

    failures = 0

    def check(condition, good, bad):
        nonlocal failures
        if condition:
            print("PASS " + good)
        else:
            print("FAIL " + bad)
            failures += 1

    check(state["exists"] is True and state["bytes"] > 0,
          "pressing RECORD through the button wrote a file",
          f"no file was written ({state['bytes']} bytes)")

    check(state["folder"].endswith("Recordings"),
          "the recording is in its own folder, not the folder the library scans",
          f"the recording went to {state['folder']!r}")

    check(state["folder"].upper() in state["status"].upper(),
          "SHOW names the folder the file is actually in",
          f"SHOW says {state['status']!r}, which is not {state['folder']!r}")

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
