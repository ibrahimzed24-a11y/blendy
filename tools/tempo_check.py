#!/usr/bin/env python3
"""Measure the beat period of a recorded stretch, in pure standard library.

Usage: tempo_check.py <file.wav> <start:end> [<start:end> ...]

Each window is given in seconds. The script prints the beat period it finds in
each window and, when there are two, fails if they differ by more than 1.5 per
cent, which is the tolerance for "the two tracks are playing at the same tempo".

The envelope is taken at 200 frames a second, which is plenty to resolve a beat
period to a few milliseconds, and the autocorrelation is over the plausible
range of 80 to 200 BPM.
"""
import math
import struct
import sys
import wave


def read_mono(path):
    w = wave.open(path, 'rb')
    sr, ch, n, sw = w.getframerate(), w.getnchannels(), w.getnframes(), w.getsampwidth()
    raw = w.readframes(n)
    w.close()

    if sw == 3:
        step = 3 * ch
        frames = []
        for i in range(0, len(raw), step):
            frame = []
            for c in range(ch):
                b = raw[i + c * 3:i + c * 3 + 3]
                v = b[0] | (b[1] << 8) | (b[2] << 16)
                if v >= 1 << 23:
                    v -= 1 << 24
                frame.append(v / 8388608.0)
            frames.append(sum(frame) / ch)
    elif sw == 2:
        count = len(raw) // (2 * ch)
        values = struct.unpack('<%dh' % (count * ch), raw[:count * ch * 2])
        frames = [sum(values[i * ch:(i + 1) * ch]) / ch / 32768.0 for i in range(count)]
    else:
        raise SystemExit('unsupported sample width')

    return frames, sr


def beat_period(frames, sr, start, end):
    a, b = int(start * sr), int(end * sr)
    a, b = max(0, a), min(len(frames), b)
    seg = frames[a:b]

    # Envelope at 200 frames a second.
    hop = max(1, sr // 200)
    env = []
    for i in range(0, len(seg) - hop, hop):
        total = 0.0
        for v in seg[i:i + hop]:
            total += v * v
        env.append(math.sqrt(total / hop))

    mean = sum(env) / len(env)
    env = [v - mean for v in env]

    lo = int(0.30 * 200)   # 200 BPM
    hi = int(0.75 * 200)   # 80 BPM

    best_lag, best = lo, -1e18
    for lag in range(lo, min(hi, len(env) - 1)):
        acc = 0.0
        for i in range(len(env) - lag):
            acc += env[i] * env[i + lag]
        if acc > best:
            best, best_lag = acc, lag

    return best_lag / 200.0


def main():
    path = sys.argv[1]
    windows = []
    for spec in sys.argv[2:]:
        start, end = spec.split(':')
        windows.append((float(start), float(end)))

    frames, sr = read_mono(path)
    periods = []

    for start, end in windows:
        period = beat_period(frames, sr, start, end)
        periods.append(period)
        print(f'{start:6.1f}-{end:6.1f}s  beat period {period * 1000:6.1f} ms  '
              f'{60.0 / period:6.1f} BPM')

    if len(periods) >= 2:
        fastest, slowest = min(periods), max(periods)
        spread = (slowest - fastest) / fastest * 100.0
        print(f'tempo spread across the windows: {spread:.2f}%')

        if spread > 1.5:
            print('FAIL: the two stretches are not at the same tempo')
            return 1

        print('PASS: same tempo on both sides of the handover')

    return 0


if __name__ == '__main__':
    sys.exit(main())
