"""Generate deterministic synthetic Pad, Pluck and Bass input WAVs for listening.

These are test fixtures, not recorded instruments. No normalization is applied.
"""
import math
import struct
import sys
import wave
from pathlib import Path

RATE = 48000
DURATION = 4.0
TAU = 2.0 * math.pi


def pad(t):
    envelope = min(1.0, t / 0.6, max(0.0, (DURATION - t) / 0.5))
    frequencies = (220.0, 277.1826309769, 329.6275569129)
    return envelope * sum(0.065 * math.sin(TAU * f * t) + 0.023 * math.sin(TAU * 2 * f * t) for f in frequencies)


def pluck(t):
    notes = (440.0, 554.3652619537, 659.2551138258, 830.6093951599)
    beat = int(t / 0.25)
    local = t - beat * 0.25
    envelope = min(1.0, local / 0.004) * math.exp(-local * 14.0)
    frequency = notes[beat % len(notes)]
    return 0.28 * envelope * sum(math.sin(TAU * frequency * harmonic * local) / harmonic for harmonic in range(1, 6)) / 2.3


def bass(t):
    notes = (55.0, 73.4161919794, 82.4068892282, 65.4063913251)
    beat = int(t / 0.5)
    local = t - beat * 0.5
    envelope = min(1.0, local / 0.008) * min(1.0, max(0.0, (0.5 - local) / 0.04))
    frequency = notes[beat % len(notes)]
    return envelope * (0.23 * math.sin(TAU * frequency * local) + 0.07 * math.sin(TAU * 2 * frequency * local) + 0.03 * math.sin(TAU * 3 * frequency * local))


def main(directory):
    directory.mkdir(parents=True, exist_ok=True)
    for name, source in (("pad", pad), ("pluck", pluck), ("bass", bass)):
        frames = bytearray()
        for i in range(int(RATE * DURATION)):
            sample = round(max(-1.0, min(1.0, source(i / RATE))) * 32767)
            frames.extend(struct.pack("<hh", sample, sample))
        with wave.open(str(directory / f"{name}.wav"), "wb") as output:
            output.setnchannels(2)
            output.setsampwidth(2)
            output.setframerate(RATE)
            output.writeframes(frames)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
