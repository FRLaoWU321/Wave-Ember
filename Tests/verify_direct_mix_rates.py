"""Measure 5 ms Direct low-frequency retention across sweep speeds and rates."""
import sys
from pathlib import Path

import numpy as np

from verify_direct_short_mix import (
    check_automated_drum_attacks,
    measure_sweep_retention,
    read_float_wave,
    render,
    write_float,
)


def resample(audio, input_rate, output_rate):
    if input_rate == output_rate:
        return audio
    # Treat the finite recording as a period and retain only shared FFT bins.
    # Pad first to avoid an abrupt boundary between the recording's ends.
    margin = round(input_rate * .05)
    padded = np.pad(audio, ((margin, margin), (0, 0)))
    count = round(len(padded) * output_rate / input_rate)
    spectrum = np.fft.rfft(padded, axis=0)
    common = min(len(padded), count)
    spectrum = spectrum[:common // 2 + 1].copy()
    if common % 2 == 0:
        spectrum[-1] *= .5 if count > len(padded) else 2
    converted = np.fft.irfft(spectrum, n=count, axis=0) * (count / len(padded))
    start = round(margin * output_rate / input_rate)
    return converted[start:start + round(len(audio) * output_rate / input_rate)]


def main(renderer, destination):
    for tag, group in (('bass', 'materials-0.84'), ('drums', 'external-fixtures-0.84'),
                       ('voice', 'external-fixtures-0.84')):
        source = Path('Tests/fixtures') / group / tag / 'recording-original.wav'
        original_rate, original = read_float_wave(source)
        sweeps = [('triangle', p) for p in (.18, .24, .36, .72)]
        sweeps += [('cosine', p) for p in (.18, .36, .72)]
        minima = {sweep: [] for sweep in sweeps}
        for rate in (44100, 48000, 96000):
            folder = destination / tag / str(rate)
            folder.mkdir(parents=True, exist_ok=True)
            recording = folder / 'input.wav'
            dry = resample(original, original_rate, rate).astype('<f4')[:10 * rate]
            write_float(recording, rate, dry)
            for shape, period in sweeps:
                cosine = shape == 'cosine'
                swept, wet = render(renderer, recording, folder / shape / str(period), 5, period, cosine)
                p05, minimum = measure_sweep_retention(tag, rate, dry, swept, wet, 5, period, cosine)
                print(f'{tag} {rate} {shape} {period:.2f} s 40-180 Hz p05={p05:+.3f} min={minimum:+.3f}',
                      flush=True)
                minima[shape, period].append(minimum)
                if tag == 'bass':
                    limit = -.12 if not cosine and period <= .24 else -.4
                    if period == .18:
                        limit = -.08
                else:
                    limit = -.30 if tag == 'drums' and period == .18 else -.85
                if minimum < limit:
                    raise AssertionError(f'{tag}/{rate}/{shape}/{period}: excessive low-end loss')
            if tag == 'drums':
                peak = int(np.argmax(np.max(np.abs(dry), axis=1)))
                clip = dry[max(0, peak - round(.007 * rate)):peak + round(.16 * rate)]
                for period in (.18, .24):
                    check_automated_drum_attacks(renderer, folder / f'attack-{period}',
                                                 rate, clip, period, releases=(5,))
                check_automated_drum_attacks(renderer, folder / 'attack-cosine-.18',
                                             rate, clip, .18, releases=(5,), cosine=True)
        for (shape, period), values in minima.items():
            if max(values) - min(values) > .12:
                raise AssertionError(f'{tag}/{shape}/{period}: low-end retention varies across rates')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
