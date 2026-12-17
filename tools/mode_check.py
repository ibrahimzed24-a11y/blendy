#!/usr/bin/env python3
"""Measure what each transition mode does to the recording.

Usage: mode_check.py <directory>

The directory holds the master WAV and the JSON the mode proof printed. Each case
in that proof starts from the same place: the outgoing deck alone and playing, the
incoming deck stopped, no tempo match. So the mode is the only thing that changes
the sound, and the recording can be measured against what the mode claims.

The two synthetic tracks carry different chords, so which deck is audible is a
measurement: deck A puts its root at 220 Hz (bass an octave down at 110, third
harmonic at 660), deck B puts its fifth at 196 Hz.

Pure standard library.
"""
import glob
import json
import math
import os
import struct
import sys

A_LOW = 110.0
A_MID = 220.0
A_HIGH = 660.0
B_TONE = 196.0

MODE_NAMES = ["FILTER WASH", "ECHO OUT", "TAPE DROP", "BASS SWAP", "CLUB TENSION"]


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

    return fmt[1], fmt[2], fmt[5], payload


class Audio:
    def __init__(self, path):
        self.channels, self.rate, self.bits, self.payload = read_wav(path)
        self.width = self.bits // 8
        self.frames = len(self.payload) // (self.channels * self.width)

    def mono(self, index):
        base = index * self.channels * self.width
        total = 0.0

        for ch in range(self.channels):
            i = base + ch * self.width
            if self.width == 3:
                total += int.from_bytes(self.payload[i:i + 3], "little", signed=True) / 8388608.0
            elif self.width == 2:
                total += struct.unpack("<h", self.payload[i:i + 2])[0] / 32768.0
            else:
                total += struct.unpack("<i", self.payload[i:i + 4])[0] / 2147483648.0

        return total / self.channels

    def tone(self, start, end, freq):
        first = max(0, int(start * self.rate))
        last = min(int(end * self.rate), self.frames)

        if last - first < 200:
            return -120.0

        w = 2.0 * math.pi * freq / self.rate
        coeff = 2.0 * math.cos(w)
        s1 = s2 = 0.0

        for i in range(first, last):
            s0 = self.mono(i) + coeff * s1 - s2
            s2 = s1
            s1 = s0

        power = s1 * s1 + s2 * s2 - coeff * s1 * s2
        return 20.0 * math.log10(max(math.sqrt(max(power, 0.0)) / ((last - first) / 2.0), 1e-9))

    def rms(self, start, end):
        first = max(0, int(start * self.rate))
        last = min(int(end * self.rate), self.frames)

        if last <= first:
            return -120.0

        total = 0.0
        for i in range(first, last):
            total += self.mono(i) ** 2

        return 20.0 * math.log10(max(math.sqrt(total / (last - first)), 1e-9))

    def peak_freq(self, start, end, low, high, step=2.0):
        best_f, best = low, -120.0
        f = low

        while f <= high:
            level = self.tone(start, end, f)
            if level > best:
                best, best_f = level, f
            f += step

        return best_f, best

    def envelope(self, start, end, freq, step=0.05):
        out = []
        t = start

        while t + step <= end:
            out.append(self.tone(t, t + step, freq))
            t += step

        return out


def load_cases(log_path):
    cases = []
    current = None

    for line in open(log_path):
        line = line.strip()

        if line.startswith('{"modeCase"'):
            current = dict(json.loads(line)["modeCase"])
            current["rows"] = []
            cases.append(current)
        elif line.startswith('{"proof"') and current is not None:
            try:
                current["rows"].append(json.loads(line)["proof"])
            except Exception:
                pass

    return cases


def autocorrelation(values, lag):
    if len(values) <= lag + 2:
        return 0.0

    mean = sum(values) / len(values)
    a = [v - mean for v in values]
    num = sum(a[i] * a[i + lag] for i in range(len(a) - lag))
    den = sum(v * v for v in a)

    return num / den if den > 0 else 0.0


def evaluate(log_path, wav_path, label=""):
    """Measure every case in one log against its own recording."""
    cases = load_cases(log_path)
    audio = Audio(wav_path)

    # Map the app's sample counter onto the recording by length, not by the WAV
    # header alone: the two did not agree, and a window placed by the header rate
    # landed seconds late, on silence. The last sample the app recorded is the end
    # of the file, so their ratio is the correction.
    last_recorded = max((row.get("recordedSamples", 0)
                         for case in cases for row in case["rows"]), default=0)
    scale = audio.frames / last_recorded if last_recorded > 0 else 1.0

    if label:
        print(f"\n=== {label}")
    print(f"recording: {os.path.basename(wav_path)}  {audio.frames / audio.rate:.1f} s")
    print(f"cases: {len(cases)}")

    failures = []

    for case in cases:
        rows = case["rows"]
        starts = [r for r in rows if r.get("startSample", -1) >= 0 and r.get("transition", 0) >= 2]

        if not starts:
            failures.append(f"case {case['index']} never ran a transition")
            print(f"case {case['index']}: no transition")
            continue

        # The recording starts at the engine's rendered sample recordStart, so the
        # transition's own sample index has to be shifted by that to land on the file.
        record_start = starts[0].get("recordStart", 0)
        t0 = max(0.0, (starts[0]["startSample"] - record_start) * scale / audio.rate)
        bpm = 124.0
        length = case["beats"] * 60.0 / bpm
        mode = MODE_NAMES[case["mode"]]

        pre = (t0 - 1.2, t0 - 0.15)
        mid = (t0 + 0.40 * length, t0 + 0.60 * length)
        end = (t0 + 0.80 * length, t0 + 0.95 * length)
        tail = (t0 + 0.9 * length, t0 + length + 2.4)

        a_low_pre = audio.tone(pre[0], pre[1], A_LOW)
        a_low_mid = audio.tone(mid[0], mid[1], A_LOW)
        a_mid_pre = audio.tone(pre[0], pre[1], A_MID)
        a_mid_end = audio.tone(end[0], end[1], A_MID)
        a_high_pre = audio.tone(pre[0], pre[1], A_HIGH)
        a_high_end = audio.tone(end[0], end[1], A_HIGH)
        b_pre = audio.tone(pre[0], pre[1], B_TONE)
        b_end = audio.tone(end[0], end[1], B_TONE)
        rms_pre = audio.rms(pre[0], pre[1])

        print(f"\ncase {case['index']}: {mode} at {case['beats']} beats, start {t0:.2f} s")
        print(f"  A low 110: pre {a_low_pre:6.1f}  mid {a_low_mid:6.1f}   "
              f"A mid 220: pre {a_mid_pre:6.1f}  end {a_mid_end:6.1f}")
        print(f"  A high 660: pre {a_high_pre:6.1f}  end {a_high_end:6.1f}   "
              f"B 196: pre {b_pre:6.1f}  end {b_end:6.1f}   rms pre {rms_pre:6.1f}")

        if mode == "FILTER WASH":
            # The wash is a high-pass sweep, so the signature is the low end leaving
            # while the mids stay: measure the low-to-mid ratio across the whole
            # transition and take the point where the low is furthest down.
            pre_ratio = a_low_pre - a_mid_pre
            worst, worst_at, t = 1e9, t0, t0
            while t + 0.25 <= t0 + length:
                ratio = audio.tone(t, t + 0.25, A_LOW) - audio.tone(t, t + 0.25, A_MID)
                if ratio < worst:
                    worst, worst_at = ratio, t
                t += 0.25
            cut = pre_ratio - worst
            print(f"  measured: the low is cut {cut:+.1f} dB below the mids, "
                  f"deepest {worst_at - t0:.1f} s into the transition")
            if cut < 6.0:
                failures.append(f"case {case['index']}: FILTER WASH did not sweep the low end away")

        elif mode == "ECHO OUT":
            # The echo's own signature is the outgoing deck still sounding after its
            # transport has stopped. The beat-period correlation was too fine a test
            # for an 8-beat case: it read 0.05 in one run and 0.18 in the next on the
            # same code. The level after the stop is what the mode is for.
            t_end = t0 + length
            just_after = audio.tone(t_end + 0.05, t_end + 0.85, A_MID)
            later = audio.tone(t_end + 3.0, t_end + 4.0, A_MID)
            print(f"  measured: the outgoing deck sits at {just_after:6.1f} dB just after the "
                  f"handover and {later:6.1f} dB three seconds on")
            if just_after < -55.0:
                failures.append(f"case {case['index']}: ECHO OUT left nothing after the handover "
                                f"({just_after:6.1f} dB)")
            if just_after - later < 6.0:
                failures.append(f"case {case['index']}: ECHO OUT did not decay "
                                f"({just_after:6.1f} -> {later:6.1f} dB)")

        elif mode == "TAPE DROP":
            # The tape stop engages as the transition runs, so an 8-beat case has
            # barely started by its middle: measure where the drop actually happens.
            f_pre, l_pre = audio.peak_freq(pre[0], pre[1], 180.0, 250.0)
            f_mid, l_mid = audio.peak_freq(end[0], end[1], 60.0, 250.0)
            change = 100.0 * (f_mid - f_pre) / f_pre
            print(f"  measured: the outgoing tone moves {change:+.1f}% "
                  f"({f_pre:.0f} Hz {l_pre:.1f} dB -> {f_mid:.0f} Hz {l_mid:.1f} dB)")
            if change > -1.0:
                failures.append(f"case {case['index']}: TAPE DROP did not lower the pitch")

        elif mode == "BASS SWAP":
            # The swap is a high-pass sweep on the outgoing deck, so the low end leaves
            # while the mids stay. The material's own bass line moves by ten dB from one
            # second to the next, so a fixed window reads the material rather than the
            # mode: the same 16-beat case measured 9.8 dB on one run and 0.1 dB on the
            # next with the engine unchanged. Measure the low-to-mid ratio across the
            # whole transition and take its deepest point, as FILTER WASH does, so the
            # number is the mode's cut and not where the window happened to land.
            pre_ratio = a_low_pre - a_mid_pre
            worst, worst_at, t = 1e9, t0, t0
            # Stop before the outgoing deck is fully gone: past that point both probes
            # read the room, and a noise floor can look like any ratio at all.
            while t + 0.25 <= t0 + 0.85 * length:
                ratio = audio.tone(t, t + 0.25, A_LOW) - audio.tone(t, t + 0.25, A_MID)
                if ratio < worst:
                    worst, worst_at = ratio, t
                t += 0.25
            cut = pre_ratio - worst
            print(f"  measured: the low is cut {cut:+.1f} dB below the mids, "
                  f"deepest {worst_at - t0:.1f} s into the transition")
            if cut < 6.0:
                failures.append(f"case {case['index']}: BASS SWAP did not cut the low end "
                                f"({cut:+.1f} dB below the mids)")

        elif mode == "CLUB TENSION":
            peak = -120.0
            t = t0
            while t < t0 + length:
                peak = max(peak, audio.rms(t, t + 0.25))
                t += 0.25
            end_rms = audio.rms(end[0], end[1])
            print(f"  measured: peak {peak:6.1f} dB against pre {rms_pre:6.1f}, "
                  f"end {end_rms:6.1f} dB")
            if peak < rms_pre + 1.0 or end_rms > peak - 1.0:
                failures.append(f"case {case['index']}: CLUB TENSION did not build then drop")

    return len(cases), failures


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else "modeproof"

    # One case per recording is the reliable shape: ten cases in one long file had
    # to be located by arithmetic, and a window a second out measured silence.
    paired = sorted(glob.glob(os.path.join(directory, "case-*.json")))

    if paired:
        jobs = []
        for log in paired:
            wav = log[:-len(".json")] + ".wav"
            if os.path.exists(wav):
                jobs.append((log, wav, os.path.basename(log)[:-len(".json")]))
            else:
                print(f"{os.path.basename(log)}: no recording beside it")
    else:
        logs = sorted(glob.glob(os.path.join(directory, "*.json")), key=os.path.getmtime)
        wavs = [p for p in sorted(glob.glob(os.path.join(directory, "*.wav")), key=os.path.getmtime)
                if not p.endswith("PHONES.wav")]
        if not logs or not wavs:
            raise SystemExit(f"{directory}: need a JSON log and a master wav")
        jobs = [(logs[-1], wavs[-1], "")]

    measured, failures = 0, []

    for log, wav, label in jobs:
        count, problems = evaluate(log, wav, label)
        measured += count
        failures += problems

    print(f"\ncases measured: {measured}")
    print("PASS: every mode left the signature it claims" if not failures
          else f"FAIL: {len(failures)} cases did not")
    for failure in failures:
        print("  - " + failure)

    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
