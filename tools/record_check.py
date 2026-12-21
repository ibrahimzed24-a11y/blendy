"""Reads the record proof and decides whether a recording works end to end.

The numbers are the file's own: its size, the peak read back out of it, and the
deck playing it from the library row it landed in. A recording that opens a file
and writes nothing, or a file the library never takes, fails here.
"""
import json
import sys

lines = [line for line in open(sys.argv[1]) if line.strip()]
rows = [json.loads(line) for line in lines if line.lstrip().startswith("{")]

record = next((r["record"] for r in rows if "record" in r), None)
library = next((r["recordLibrary"] for r in rows if "recordLibrary" in r), None)

failures = []

if record is None:
    failures.append("the record proof printed no record block")
if library is None:
    failures.append("the record proof printed no library block")

if record and library:
    # The report is printed after the stop, so the writer is closed here by design;
    # what proves it was running is the audio that reached the file.
    if record["writerActive"]:
        failures.append("the writer was still open after the stop")
    if record["bytes"] < 100000:
        failures.append(f"the file is only {record['bytes']} bytes")
    if record["secondsWritten"] < 5.0:
        failures.append(f"only {record['secondsWritten']} s reached the file")
    if record["fileSeconds"] < 5.0:
        failures.append(f"the file reads back as {record['fileSeconds']} s")
    if record["peakInFile"] <= 0.05:
        failures.append(f"the file is silent: peak {record['peakInFile']}")
    if record["droppedBlocks"] > 0:
        failures.append(f"{record['droppedBlocks']} blocks were dropped while recording")

    if library["rowIndex"] < 0:
        failures.append("the recording is not in the library")
    if not library["deckHoldsRecording"]:
        failures.append("the deck is not holding the recording")
    if not library["deckPlaying"]:
        failures.append("the deck is not playing the recording back")
    if library["deckPosition"] < 0.3:
        failures.append(f"the deck has not moved: {library['deckPosition']} s")
    if library["deckPeak"] <= 0.05:
        failures.append(f"the deck plays the recording silently: peak {library['deckPeak']}")

if failures:
    print("FAIL record proof")
    for failure in failures:
        print(f"  {failure}")
    sys.exit(1)

print(
    "PASS record {bytes} bytes, {secs} s written, {file_secs} s in the file, peak {peak}, "
    "0 dropped blocks; library row {row} ({title}) analysed={analysed}; "
    "deck plays it at {pos} s, peak {deck_peak}".format(
        bytes=record["bytes"],
        secs=round(record["secondsWritten"], 2),
        file_secs=round(record["fileSeconds"], 2),
        peak=record["peakInFile"],
        row=library["rowIndex"],
        title=library["rowTitle"],
        analysed=library["rowAnalysed"],
        pos=round(library["deckPosition"], 2),
        deck_peak=library["deckPeak"],
    )
)
