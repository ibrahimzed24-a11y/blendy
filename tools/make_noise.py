#!/usr/bin/env python3
"""A flat test signal for measuring the deck controls.

The synthetic tracks are music: they have a kick, a bass and a pad, and almost
nothing at 1 kHz or 8 kHz. An EQ cut measured at a frequency the track does not
contain reads as noise. This writes plain noise, so every band has something in
it and a shelf or a filter shows up as a level change at the frequency it claims.
"""

import math
import random
import struct
import sys
import wave

SECONDS = 24.0
RATE = 48000
CHANNELS = 2
LEVEL = 0.12          # about -18 dBFS, loud enough to measure, well clear of clipping


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "noise.wav"
    rng = random.Random(20261216)
    frames = int(SECONDS * RATE)

    samples = bytearray()
    fade = int(0.25 * RATE)

    for i in range(frames):
        value = rng.uniform(-1.0, 1.0)
        envelope = 1.0

        if i < fade:
            envelope = i / fade
        elif i > frames - fade:
            envelope = (frames - i) / fade

        sample = int(max(-1.0, min(1.0, value * LEVEL * envelope)) * 32767)
        packed = struct.pack("<h", sample)
        samples += packed * CHANNELS

    with wave.open(path, "wb") as out:
        out.setnchannels(CHANNELS)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(bytes(samples))

    print(f"{path}: {SECONDS:.0f} s, {RATE} Hz, {CHANNELS} channels, level {LEVEL}")


if __name__ == "__main__":
    main()
