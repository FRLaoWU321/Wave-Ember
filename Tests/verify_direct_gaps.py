"""Check LOW AUTO after controlled gaps in recorded voice and drums."""
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np
from measure_voice_transfer import read_float_wave


def main(renderer, output):
    for tag in ('voice', 'drums'):
        source = Path('Tests/fixtures/external-fixtures-0.84') / tag / 'recording-original.wav'
        rate, audio = read_float_wave(source)
        audio = audio.copy()
        for start in np.arange(.45, len(audio) / rate, .5):
            audio[round(start * rate):round((start + .05) * rate)] = 0
        directory = output / tag
        directory.mkdir(parents=True, exist_ok=True)
        raw = audio.astype('<f4').tobytes()
        channels = audio.shape[1]
        gated = directory / 'gated.wav'
        gated.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, channels, rate, rate * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)
        subprocess.run([str(renderer.resolve()), '--direct-default', str(gated.resolve()), str(directory.resolve())], check=True, stdout=subprocess.DEVNULL)
        _, dry = read_float_wave(directory / 'recording-original.wav')
        size = round(.08 * rate)
        band = (np.fft.rfftfreq(size, 1 / rate) >= 40) & (np.fft.rfftfreq(size, 1 / rate) < 180)
        window = np.hanning(size)[None, :]
        for mix in (50, 75):
            wet_rate, wet = read_float_wave(directory / f'recording-direct-low-auto120-mix{mix}.wav')
            if wet_rate != rate or wet.shape != dry.shape or not np.isfinite(wet).all():
                raise AssertionError(f'{tag}: invalid {mix}% output')
            changes = []
            for time in np.arange(.5, len(dry) / rate - .1, .5):
                start = round(time * rate)
                x = np.abs(np.fft.rfft(dry[start:start + size].T * window))[:, band] ** 2
                y = np.abs(np.fft.rfft(wet[start:start + size].T * window))[:, band] ** 2
                if x.sum() > 1e-6:
                    changes.append(10 * np.log10(max(y.sum(), 1e-20) / x.sum()))
            print(tag, mix, 'post-gap 40-180 Hz dB:', np.round(changes, 2))
            if len(changes) < 2 or min(changes) < -4.5:
                raise AssertionError(f'{tag}: {mix}% low-band level after gap regressed')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
