#!/usr/bin/env python3
"""Reads the trail the app wrote and says whether it would explain a crash.

Tonight the app quit with no word at all: no dialog, no log, nothing to read. The
trail exists so that the next exit names itself. This checks the file is really
written by a real run - the start, the device, both files, the last thing the app
said and the quit - rather than trusting that the code that writes it was called.
"""

import pathlib
import sys

REQUIRED = [
    ("START", "the app recorded its own start"),
    ("DEVICE  opened", "the audio device it opened is on the record"),
    ("LOAD  deck A", "the file loaded into deck A is on the record"),
    ("LOAD  deck B", "the file loaded into deck B is on the record"),
    ("STATUS", "the last thing the app said is on the record"),
    ("QUIT", "the app recorded that it closed"),
]


def body(line):
    parts = line.split("  ", 1)
    return parts[1] if len(parts) == 2 else ""


def main():
    path = pathlib.Path(sys.argv[1])
    failures = 0

    if not path.exists():
        print(f"FAIL no trail was written at {path}")
        return 1

    lines = [l for l in path.read_text(errors="replace").splitlines() if l.strip()]

    if not lines:
        print(f"FAIL the trail at {path} is empty")
        return 1

    for prefix, what in REQUIRED:
        found = any(body(l).startswith(prefix) for l in lines)
        if found:
            print(f"PASS {what}")
        else:
            print(f"FAIL {what}: no line beginning {prefix!r}")
            failures += 1

    stamped = sum(1 for l in lines if body(l) != "")
    if stamped == len(lines):
        print(f"PASS every one of the {len(lines)} lines carries a timestamp")
    else:
        print(f"FAIL {len(lines) - stamped} of {len(lines)} lines have no timestamp")
        failures += 1

    print(f"{len(lines)} lines at {path}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
