#!/usr/bin/env python3
"""Report every silent stretch longer than a second in a WAV, without ffmpeg.

Reads a PCM WAV (16, 24 or 32 bit, any channel count), takes the peak of each
short window, and prints a gap whenever the peak stays under the threshold for
longer than the minimum. Exit code 0 when there is no such gap, 1 when there is.
"""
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


def peak_of_window(payload, start, count, channels, bits):
    width = bits // 8
    step = max(1, (count * channels) // 64)          # sample a slice of the window
    peak = 0
    base = start * channels * width
    end = min(len(payload), base + count * channels * width)
    i = base

    while i + width <= end:
        if width == 3:
            value = int.from_bytes(payload[i:i + 3], "little", signed=True)
        elif width == 2:
            value = struct.unpack("<h", payload[i:i + 2])[0]
        else:
            value = struct.unpack("<i", payload[i:i + 4])[0]

        peak = max(peak, abs(value))
        i += width * channels * step

    return peak / float(1 << (bits - 1))


def main(path, threshold_db=-50.0, min_gap=1.0):
    channels, rate, bits, payload = read_wav(path)
    frames = len(payload) // (channels * (bits // 8))
    seconds = frames / float(rate)
    threshold = 10.0 ** (threshold_db / 20.0)

    window = int(rate * 0.05)
    gaps = []
    run_start = None

    for start in range(0, frames, window):
        peak = peak_of_window(payload, start, min(window, frames - start), channels, bits)

        if peak < threshold:
            if run_start is None:
                run_start = start
        elif run_start is not None:
            length = (start - run_start) / float(rate)

            if length >= min_gap:
                gaps.append((run_start / float(rate), length))

            run_start = None

    if run_start is not None:
        length = (frames - run_start) / float(rate)

        if length >= min_gap:
            gaps.append((run_start / float(rate), length))

    print(f"{path}: {seconds:.3f} s, {rate} Hz, {channels} ch, {bits} bit, "
          f"gaps over {min_gap:g} s below {threshold_db:g} dB: {len(gaps)}")

    for start, length in gaps:
        print(f"  gap at {start:.2f} s for {length:.2f} s")

    return 0 if not gaps else 1


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("usage: silence_check.py <file.wav> [threshold_db] [min_gap_seconds]")

    args = sys.argv[1:]
    sys.exit(main(args[0],
                  float(args[1]) if len(args) > 1 else -50.0,
                  float(args[2]) if len(args) > 2 else 1.0))
