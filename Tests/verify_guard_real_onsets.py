"""Check guarded Direct on recorded attacks after a quiet noise floor."""
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np
from measure_voice_transfer import read_float_wave


def main(renderer, output):
    for tag, root in (('drums', 'external-fixtures-0.84'), ('pluck', 'materials-0.84'), ('voice', 'external-fixtures-0.84')):
        rate, original = read_float_wave(Path('Tests/fixtures') / root / tag / 'recording-original.wav')
        index = int(np.argmax(np.max(np.abs(original), axis=1)))
        start = max(0, index - round(.005 * rate))
        clip = original[start:min(len(original), start + round(.3 * rate))]
        if len(clip) < round(.1 * rate):
            raise AssertionError(f'{tag}: insufficient source for onset test')
        channels = original.shape[1]
        floor = (.0001 * np.sin(2 * np.pi * 117 * np.arange(rate) / rate)).astype('<f4')
        audio = np.concatenate([np.repeat(floor[:, None], channels, axis=1), clip], axis=0).astype('<f4')
        directory = output / tag
        directory.mkdir(parents=True, exist_ok=True)
        raw = audio.tobytes()
        source = directory / 'input.wav'
        source.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, channels, rate, rate * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)
        subprocess.run([str(renderer.resolve()), '--direct-default', str(source.resolve()), str(directory.resolve())], check=True, stdout=subprocess.DEVNULL)
        plain_rate, plain = read_float_wave(directory / 'recording-direct-dynamics-on.wav')
        guard_rate, guard = read_float_wave(directory / 'recording-direct-dynamics-guard.wav')
        if plain_rate != rate or guard_rate != rate or plain.shape != guard.shape or not np.isfinite(plain).all() or not np.isfinite(guard).all():
            raise AssertionError(f'{tag}: invalid guarded output')
        ratios = []
        for duration in (.01, .1):
            section = slice(rate, rate + round(duration * rate))
            plain_peak, guard_peak = (float(np.max(np.abs(a[section]))) for a in (plain, guard))
            if plain_peak < .01:
                raise AssertionError(f'{tag}: insufficient onset level')
            ratios.append(guard_peak / plain_peak)
        print(tag, 'guarded / unguarded peak ratios at 10ms, 100ms:', np.round(ratios, 3))
        if ratios[0] >= .95 or ratios[1] < .8:
            raise AssertionError(f'{tag}: guard onset reduction or recovery regressed')
        recovery = slice(rate + round(.08 * rate), rate + round(.1 * rate))
        plain_rms, guard_rms = (float(np.sqrt(np.mean(a[recovery] ** 2))) for a in (plain, guard))
        if plain_rms < 1e-6 or not .8 <= guard_rms / plain_rms <= 1.2:
            raise AssertionError(f'{tag}: guard level did not recover at 80-100ms')
        print(tag, 'guarded / unguarded 80-100ms RMS:', round(guard_rms / plain_rms, 3))


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
