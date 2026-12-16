"""Exercise short-release tails and subsequent onsets at supported rates."""
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
from measure_voice_transfer import read_float_wave


def main(renderer: Path, destination: Path) -> None:
    for rate in (44100, 48000, 96000):
        folder = destination / str(rate)
        folder.mkdir(parents=True, exist_ok=True)
        time = np.arange(rate * 3) / rate
        phase = np.mod(time, .3)
        envelope = np.where(phase < .1, np.minimum(1, np.minimum(phase, .1 - phase) / .001), 0)
        samples = .25 * envelope * np.sin(2 * np.pi * 400 * time)
        source = folder / 'input.wav'
        with wave.open(str(source), 'wb') as stream:
            stream.setparams((1, 2, rate, 0, 'NONE', 'not compressed'))
            stream.writeframes(np.rint(samples * 32767).astype('<i2').tobytes())
        subprocess.run([str(renderer.resolve()), '--release-compare', str(source.resolve()), str(folder.resolve())],
                       stdout=subprocess.DEVNULL, check=True)
        results = {}
        for release in (5, 15):
            actual_rate, audio = read_float_wave(folder / f'recording-auto-release{release}.wav')
            if actual_rate != rate or len(audio) != len(samples) or not np.isfinite(audio).all():
                raise AssertionError(f'{rate}/{release}: invalid output')
            def rms(start, end):
                segments = [audio[int(rate * (.3 * i + start)):int(rate * (.3 * i + end)), 0]
                            for i in range(2, 9)]
                return float(np.sqrt(np.mean(np.concatenate(segments) ** 2)))
            held, tail, late_tail, onset = rms(.06, .09), rms(.15, .16), rms(.25, .26), rms(.005, .02)
            if held < .01 or onset < held * .3 or late_tail > held * .005 or np.max(np.abs(audio)) > .8:
                raise AssertionError(f'{rate}/{release}: tail or restarted onset regressed')
            results[release] = tail / held
            print(rate, release, 'held', round(held, 5), 'tail/held', round(tail / held, 4),
                  'late/held', round(late_tail / held, 5), 'onset/held', round(onset / held, 4), flush=True)
        if results[5] > results[15] * .8:
            raise AssertionError(f'{rate}: 5 ms release failed to reduce gap tail')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
