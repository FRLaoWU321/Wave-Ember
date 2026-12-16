"""RMS-match 32-bit float comparison WAVs without clipping their sample peaks.

The common target is no louder than the original RMS and is lowered if needed
so every matched sample peak stays at or below 0.9. This is not LUFS matching.
"""
import array
import math
import struct
import sys
from pathlib import Path


def read_float_wav(path):
    raw = path.read_bytes()
    if raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError(f"Not a RIFF/WAVE file: {path}")
    offset = 12
    fmt = data = None
    while offset + 8 <= len(raw):
        name, size = struct.unpack_from("<4sI", raw, offset)
        start = offset + 8
        if start + size > len(raw):
            raise ValueError(f"Truncated WAV chunk: {path}")
        if name == b"fmt ":
            fmt = raw[start:start + size]
        elif name == b"data":
            data = raw[start:start + size]
        offset = start + size + (size & 1)
    if fmt is None or data is None or len(fmt) < 16:
        raise ValueError(f"Missing WAV audio: {path}")
    encoding, channels, rate, _, block_align, bits = struct.unpack_from("<HHIIHH", fmt)
    if encoding != 3 or bits != 32 or channels not in (1, 2) or block_align != channels * 4 or len(data) % block_align:
        raise ValueError(f"Expected mono/stereo 32-bit IEEE-float WAV: {path}")
    samples = array.array("f")
    samples.frombytes(data)
    if sys.byteorder != "little":
        samples.byteswap()
    if not samples or not all(math.isfinite(x) for x in samples):
        raise ValueError(f"Empty or nonfinite audio: {path}")
    rms = math.sqrt(sum(float(x) * x for x in samples) / len(samples))
    peak = max(abs(x) for x in samples)
    return channels, rate, samples, rms, peak


def write_float_wav(path, channels, rate, samples):
    data = samples.tobytes()
    if sys.byteorder != "little":
        copy = array.array("f", samples)
        copy.byteswap()
        data = copy.tobytes()
    fmt = struct.pack("<HHIIHH", 3, channels, rate, rate * channels * 4, channels * 4, 32)
    with path.open("wb") as out:
        out.write(b"RIFF" + struct.pack("<I", 4 + 8 + len(fmt) + 12 + 8 + len(data)) + b"WAVE")
        out.write(b"fmt " + struct.pack("<I", len(fmt)) + fmt)
        out.write(b"fact" + struct.pack("<II", 4, len(samples) // channels))
        out.write(b"data" + struct.pack("<I", len(data)) + data)


def main(source, destination):
    files = sorted(source.glob("*.wav"))
    original = source / "recording-original.wav"
    if original not in files:
        raise ValueError("recording-original.wav is required")
    decoded = [(path, read_float_wav(path)) for path in files]
    reference = next(item for path, item in decoded if path == original)
    if reference[3] < 1.0e-9:
        raise ValueError("The original is silent; choose an audible reference for RMS matching")
    if any((item[0], item[1], len(item[2])) != (reference[0], reference[1], len(reference[2])) for _, item in decoded):
        raise ValueError("Inputs must have the same sample rate, channel count and length")
    target = min([reference[3]] + [0.9 * item[3] / item[4] for _, item in decoded if item[3] >= 1.0e-9 and item[4] > 0])
    destination.mkdir(parents=True, exist_ok=True)
    target_db = f"{20 * math.log10(target):.2f}" if target > 0 else "-inf"
    lines = [f"Common whole-file RMS: {target:.8f} ({target_db} dBFS)", "Sample peaks <= 0.9; this is not LUFS or true-peak matching."]
    for path, (channels, rate, samples, rms, _) in decoded:
        gain = target / rms if rms >= 1.0e-9 else 1.0
        matched = array.array("f", (float(x) * gain for x in samples))
        write_float_wav(destination / path.name, channels, rate, matched)
        gain_db = f"{20 * math.log10(gain):+.2f}" if gain > 0 else "-inf"
        lines.append(f"{path.name}: gain {gain_db} dB" + (" (silent; not normalized)" if rms < 1.0e-9 else ""))
    (destination / "MATCHING.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{source.name}: " + lines[0])


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
