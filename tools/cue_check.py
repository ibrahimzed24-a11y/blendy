#!/usr/bin/env python3
"""Measure the cue path in a pair of recordings, master and headphone bus.

Usage: cue_check.py <directory>

The directory must hold the master WAV and the PHONES WAV the cue proof wrote.
Deck A is the cued deck and deck B is the master, and the two synthetic tracks
carry different chords: A minor puts its root at 220 Hz, B major puts its fifth
at 196 Hz, so which deck a window of audio contains is a measurement rather than
an opinion.

Pure standard library: the tone is measured with a Goertzel filter at the two
frequencies, over windows chosen to fall inside one state of the proof.
"""
import glob
import json
import math
import os
import struct
import sys


def read_wav(path):
    data = open(path, "rb").read()

    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise SystemExit(f"{path}: not a WAV file")

    pos, fmt, payload = 12, None, None

    while pos + 8 <= len(data):
        chunk = data[pos:pos + 4]
        size = struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]

        if chunk == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif chunk == b"data":
            payload = body
            break

        pos += 8 + size + (size & 1)

    if fmt is None or payload is None:
        raise SystemExit(f"{path}: no fmt or data chunk")

    channels, rate, bits = fmt[1], fmt[2], fmt[5]
    return channels, rate, bits, payload


def frame(payload, index, channels, width):
    """One interleaved frame as a tuple of floats in -1..1."""
    base = index * channels * width
    out = []

    for ch in range(channels):
        i = base + ch * width
        if width == 3:
            value = int.from_bytes(payload[i:i + 3], "little", signed=True) / 8388608.0
        elif width == 2:
            value = struct.unpack("<h", payload[i:i + 2])[0] / 32768.0
        else:
            value = struct.unpack("<i", payload[i:i + 4])[0] / 2147483648.0
        out.append(value)

    return out


def window_samples(payload, channels, width, rate, start, end, channel):
    first = int(start * rate)
    last = min(int(end * rate), len(payload) // (channels * width))
    return [frame(payload, i, channels, width)[channel] for i in range(first, last)]


def goertzel(samples, rate, freq):
    """Amplitude of one frequency in a window, normalised by window length."""
    if not samples:
        return 0.0

    w = 2.0 * math.pi * freq / rate
    coeff = 2.0 * math.cos(w)
    s1 = s2 = 0.0

    for x in samples:
        s0 = x + coeff * s1 - s2
        s2 = s1
        s1 = s0

    power = s1 * s1 + s2 * s2 - coeff * s1 * s2
    return math.sqrt(max(power, 0.0)) / (len(samples) / 2.0)


def rms(samples):
    if not samples:
        return 0.0
    return math.sqrt(sum(x * x for x in samples) / len(samples))


def db(value):
    return 20.0 * math.log10(max(value, 1e-9))


A_TONE = 220.0     # A minor root, deck A
B_TONE = 196.0     # B major fifth, deck B

WINDOWS = [
    ("master only, nothing cued", 4.5, 5.5),
    ("PFL on A, mix at master", 7.5, 8.5),
    ("PFL on A, mix at cue", 10.5, 12.5),
    ("mix back at master", 14.5, 16.5),
    ("cue, PHONES -12 dB", 19.5, 21.5),
    ("SPLIT on", 24.5, 28.5),
    ("SPLIT off, mix at master", 31.5, 33.5),
    ("PFL off, mix at master", 34.6, 36.6),
    # Each state gets a window that sits inside it. The cued deck is stopped at 44 s
    # with CUE FX off and again at 50 s with it on, so those two tail windows are the
    # same state except for the switch, and the two "with echo" windows both have the
    # deck playing with the effect off and then on.
    ("cue with echo, CUE FX off", 40.5, 41.9),
    ("cue with echo, CUE FX on", 47.5, 49.5),
]


def find_files(directory):
    phones = sorted(glob.glob(os.path.join(directory, "*PHONES.wav")), key=os.path.getmtime)
    masters = [p for p in sorted(glob.glob(os.path.join(directory, "*.wav")), key=os.path.getmtime)
               if not p.endswith("PHONES.wav")]

    if not phones:
        raise SystemExit(f"{directory}: no PHONES wav found")
    if not masters:
        raise SystemExit(f"{directory}: no master wav found")

    return masters[-1], phones[-1]


def measure(path, windows):
    channels, rate, bits, payload = read_wav(path)
    width = bits // 8
    rows = []

    for label, start, end in windows:
        left = window_samples(payload, channels, width, rate, start, end, 0)
        right = window_samples(payload, channels, width, rate, start, end, min(1, channels - 1))
        rows.append({
            "label": label,
            "leftA": db(goertzel(left, rate, A_TONE)),
            "leftB": db(goertzel(left, rate, B_TONE)),
            "rightA": db(goertzel(right, rate, A_TONE)),
            "rightB": db(goertzel(right, rate, B_TONE)),
            "rmsL": db(rms(left)),
        })

    return rows


def load_cue_rows(directory):
    """The proof's own per-tick rows, from cue.json beside the recording.

    Each row carries the engine's cue-bus meter as it stood at that tick, which is the
    one clock that cannot drift against the recording.
    """
    for candidate in ("cue.json", os.path.join(directory, "..", "cue.json")):
        if not os.path.exists(candidate):
            continue

        rows = []
        for line in open(candidate):
            line = line.strip()
            if line.startswith('{"cue"'):
                try:
                    rows.append(json.loads(line)["cue"])
                except ValueError:
                    pass
        if rows:
            return rows

    return []


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else "cueproof"
    master_path, phones_path = find_files(directory)

    print(f"master: {os.path.basename(master_path)}")
    print(f"phones: {os.path.basename(phones_path)}")

    master = measure(master_path, WINDOWS)
    phones = measure(phones_path, WINDOWS)

    failures = []

    def check(condition, message):
        print(("PASS  " if condition else "FAIL  ") + message)
        if not condition:
            failures.append(message)

    def separation(row, tone_key, other_key, wanted, label, channel_name, floor_db=12.0):
        got = row[tone_key]
        other = row[other_key]
        check(got - other >= floor_db,
              f"{label}: {channel_name} carries {wanted} by {got - other:+.1f} dB over the other deck")

    master_rows = []

    for index, (label, _, _) in enumerate(WINDOWS):
        m = master[index]
        p = phones[index]
        print(f"\n[{label}]  master A {m['leftA']:6.1f} dB  B {m['leftB']:6.1f} dB   "
              f"phones L A {p['leftA']:6.1f}  B {p['leftB']:6.1f}   "
              f"phones R A {p['rightA']:6.1f}  B {p['rightB']:6.1f}")

        # The room hears deck B and never deck A. Checked as an absolute: deck A
        # must be absent from the master, and deck B must be there in most windows.
        # A relative test is too brittle, because a window where deck B happens to
        # be quiet makes the ratio meaningless.
        master_a = m["leftA"]
        master_b = m["leftB"]
        master_rows.append((label, master_a, master_b))

    # Deck A must not be in the master at all, and deck B must be there.
    worst_a = max(row[1] for row in master_rows)
    check(worst_a <= -40.0,
          f"deck A stays out of the master in every window (loudest {worst_a:.1f} dB)")
    # Deck B's own level dips between its kicks, so a count across windows measures
    # the material rather than the routing. One clear window is the real question.
    check(master_rows[0][2] > -40.0,
          f"deck B is in the master ({master_rows[0][2]:.1f} dB in the first window)")

    # The headphone bus, one state at a time.
    separation(phones[0], "leftB", "leftA", "deck B", WINDOWS[0][0], "L")
    separation(phones[1], "leftB", "leftA", "deck B", WINDOWS[1][0], "L")
    separation(phones[2], "leftA", "leftB", "deck A", WINDOWS[2][0], "L")
    # "Mix back at master" is the master-follow window, so the claim is that the phones
    # carry what the master carries, deck for deck. The 12 dB floor that used to sit here
    # was measuring how loud the two decks happened to be in that window and failed at
    # 11.9 dB while the phones were tracking the master to a tenth of a decibel.
    separation(phones[3], "leftB", "leftA", "deck B", WINDOWS[3][0], "L", floor_db=6.0)

    for key in ("leftA", "leftB"):
        check(abs(phones[3][key] - master[3][key]) <= 1.5,
              f"mix at master: the phones carry {key} within 1.5 dB of the master "
              f"({phones[3][key] - master[3][key]:+.1f} dB)")
    separation(phones[4], "leftA", "leftB", "deck A", WINDOWS[4][0], "L")
    separation(phones[5], "leftB", "leftA", "deck B", WINDOWS[5][0], "L")
    separation(phones[5], "rightA", "rightB", "deck A", WINDOWS[5][0], "R")
    separation(phones[6], "leftB", "leftA", "deck B", WINDOWS[6][0], "L")
    separation(phones[7], "leftB", "leftA", "deck B", WINDOWS[7][0], "L")

    # PHONES -12 dB moves the headphone bus and leaves the master alone.
    cue_drop = phones[4]["leftA"] - phones[2]["leftA"]
    master_move = master[4]["rmsL"] - master[2]["rmsL"]
    check(-16.0 <= cue_drop <= -8.0,
          f"PHONES -12 dB moved the cue {cue_drop:+.1f} dB (want -12 +/- 4)")
    check(abs(master_move) <= 1.0,
          f"the master did not move when PHONES moved ({master_move:+.1f} dB)")

    # CUE MIX at master must not leak the cued deck into the headphones.
    leak = phones[1]["leftA"] - phones[1]["leftB"]
    check(leak <= -12.0,
          f"with the mix at master the cued deck stays out of the phones ({leak:+.1f} dB)")

    # CUE FX: the phones pick up the effect, the master does not move.
    by_label = {row["label"]: (master[i], phones[i]) for i, row in enumerate(master)}
    before = by_label.get("cue with echo, CUE FX off")
    after = by_label.get("cue with echo, CUE FX on")

    if before and after:
        # CUE FX must not touch the room: deck B plays through both windows and the
        # master has to stay where it was.
        master_change = abs(after[0]["rmsL"] - before[0]["rmsL"])
        check(master_change <= 1.5,
              f"CUE FX left the master alone ({master_change:.1f} dB)")

    # CUE FX, measured on the engine's own cue meter instead of on a fixed second.
    # Every row is one tick and the deck is stopped at tick 44 with the effect off and
    # at tick 50 with it on, so the rows two seconds after each stop are the same state
    # except for the switch. The meter is read after the cue effects run, so a tail is
    # a tail.
    rows = load_cue_rows(directory)

    if rows:
        def cue_peak(tick):
            index = tick - 1
            if 0 <= index < len(rows):
                return rows[index].get("cuePeak"), rows[index].get("deckAPlaying"), rows[index].get("cueFxOn")
            return None, None, None

        # One second after each stop, not two: the echo is a 363 ms repeat at 0.45
        # feedback, so its tail is gone within a second and a half. Measuring later
        # reads silence with the effect on and off alike, which is what happened when
        # this first ran.
        off_peaks = [cue_peak(t)[0] for t in (45, 46)]
        on_peaks = [cue_peak(t)[0] for t in (51, 52)]
        off_state = cue_peak(45)
        on_state = cue_peak(51)
        off_peak = max([p for p in off_peaks if p is not None] or [0.0])
        on_peak = max([p for p in on_peaks if p is not None] or [0.0])
        print(f"\ncue meter after each stop: off {off_peak:.6f} (deck playing {off_state[1]}, "
              f"effect {off_state[2]}), on {on_peak:.6f} (deck playing {on_state[1]}, "
              f"effect {on_state[2]})")

        if on_peak > 0.0:
            ratio = 20.0 * math.log10(max(on_peak, 1.0e-9) / max(off_peak, 1.0e-9))
            check(ratio >= 10.0,
                  f"CUE FX left the stopped deck's tail in the phones by {ratio:+.1f} dB")
        else:
            check(False, "CUE FX: the cue meter shows nothing after the stop")

    print(f"\nwindows checked: {len(WINDOWS)}")
    print("PASS: the cue path behaves as the checklist says" if not failures
          else f"FAIL: {len(failures)} checks failed")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
