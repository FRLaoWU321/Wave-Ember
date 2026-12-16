"""Create deterministic synthetic voiced/noisy material for offline checks."""
import math
import random
import struct
import sys
import wave

path = sys.argv[1]
rate = 48000
noise = random.Random(260)
low = 0.0
alpha = 1.0 - math.exp(-2.0 * math.pi * 3500.0 / rate)
frames = bytearray()
for i in range(rate * 4):
    t = i / rate
    # Voiced, voiced+noise, noise alone, and repeated short attacks.
    voice = 0.12 * math.sin(2 * math.pi * 180 * t) if t < 2.4 else 0.0
    voice += 0.05 * math.sin(2 * math.pi * 360 * t) if t < 2.4 else 0.0
    raw = noise.uniform(-1.0, 1.0)
    low += alpha * (raw - low)
    active = 1.1 <= t < 3.0 or (t >= 3.0 and (t - 3.0) % 0.2 < 0.04)
    value = voice + (0.22 * (raw - low) if active else 0.0)
    sample = max(-32768, min(32767, round(value * 32767)))
    frames.extend(struct.pack('<hh', sample, sample))
with wave.open(path, 'wb') as out:
    out.setnchannels(2)
    out.setsampwidth(2)
    out.setframerate(rate)
    out.writeframes(frames)
