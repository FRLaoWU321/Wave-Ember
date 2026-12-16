"""Check short-release tracking across note speeds and sample rates."""
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
from measure_voice_transfer import read_float_wave


def main(renderer: Path, destination: Path) -> None:
    for rate in (44100, 48000, 96000):
        for milliseconds in (30, 45, 60, 90, 180):
            length = round(milliseconds * rate / 1000)
            time = np.arange(length) / rate
            envelope = np.minimum(1, np.minimum(time, length / rate - time) / .001)
            samples = np.concatenate([.25 * envelope * np.sin(2*np.pi*(400 if i % 2 == 0 else 2400)*time) for i in range(48)])
            folder = destination / str(rate) / str(milliseconds)
            folder.mkdir(exist_ok=True, parents=True)
            source = folder / 'input.wav'
            with wave.open(str(source), 'wb') as stream:
                stream.setparams((1, 2, rate, 0, 'NONE', 'not compressed'))
                stream.writeframes(np.rint(samples * 32767).astype('<i2').tobytes())
            subprocess.run([str(renderer.resolve()), '--release-compare', str(source.resolve()), str(folder.resolve())], stdout=subprocess.DEVNULL, check=True)
            results = {}
            for name in ('recording-auto-vocoder', 'recording-auto-release15', 'recording-auto-release5'):
                actual_rate, audio = read_float_wave(folder / (name + '.wav'))
                if actual_rate != rate or len(audio) != len(samples) or not np.isfinite(audio).all():
                    raise AssertionError(f'{rate}/{milliseconds}: invalid output')
                peak = float(np.max(np.abs(audio)))
                if peak > .8:
                    raise AssertionError(f'{rate}/{milliseconds}: unexpected peak {peak:.3f}')
                values = [[], []]
                size = round((.01 if milliseconds == 30 else .02) * rate)
                frequency = np.fft.rfftfreq(size, 1/rate)
                def power(start, band):
                    segment = audio[start:start+size, 0]
                    spectrum = np.abs(np.fft.rfft(segment*np.hanning(size)))**2
                    return spectrum[(frequency >= band[0]) & (frequency <= band[1])].sum()
                for i in range(2, 48):
                    old = (i-1) % 2
                    band = (260, 650) if old == 0 else (1500, 3300)
                    after = i*length + round((10 if milliseconds == 30 else min(30, milliseconds-25))*rate/1000)
                    before = i*length - round((.015 if milliseconds == 30 else .03)*rate)
                    values[old].append(10*np.log10(max(power(after, band), 1e-25) / max(power(before, band), 1e-25)))
                results[name] = np.median(values, axis=1)
                print(rate, milliseconds, name, 'old-band median dB', np.round(results[name], 2).tolist(), flush=True)
            if np.any(results['recording-auto-release5'] > results['recording-auto-release15'] - (1.0 if milliseconds == 30 else 2.0)):
                raise AssertionError(f'{rate} Hz, {milliseconds} ms: 5 ms release tracking regressed')
            if not np.isfinite(list(results.values())).all() or np.any(results['recording-auto-release15'] > results['recording-auto-vocoder']-(1.0 if milliseconds == 30 else 3.0)):
                raise AssertionError(f'{rate}/{milliseconds}: short-release spectral tracking regressed')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
