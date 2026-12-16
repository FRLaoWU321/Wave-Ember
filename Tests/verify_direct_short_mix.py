"""Measure short Direct attacks and low-band retention during MIX sweeps."""
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

from measure_voice_transfer import read_float_wave


def render(renderer, source, folder, release, period=.72, cosine=False):
    folder.mkdir(parents=True, exist_ok=True)
    args = [str(renderer.resolve()), '--direct-short-mix', str(source.resolve()),
            str(folder.resolve()), str(release), str(period)]
    if cosine:
        args.append('cosine')
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
    return [read_float_wave(folder / name)[1]
            for name in ('mix-sweep.wav', 'reference-full.wav')]


def write_float(path, rate, audio):
    channels = audio.shape[1]
    raw = audio.astype('<f4').tobytes()
    path.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw),
                                 b'WAVE', b'fmt ', 16, 3, channels, rate,
                                 rate * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)


def low_power(audio, rate):
    size, hop = round(.08 * rate), round(.01 * rate)
    windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
    frequency = np.fft.rfftfreq(size, 1 / rate)
    bins = (frequency >= 40) & (frequency <= 180)
    return np.abs(np.fft.rfft(windows * np.hanning(size), axis=-1)[..., bins]) ** 2


def measure_sweep_retention(tag, rate, dry, swept, wet, release, period, cosine=False):
    # Model the host's block-rate automation and the processor's 20 ms ramp.
    mix = np.empty(len(swept))
    ramp_length = int(.02 * rate)
    previous = target = 0.0
    step = 0.0
    remaining = 0
    for start in range(0, len(mix), 128):
        phase = (max(0.0, start / rate - .25) % period) / period
        goal = .5 * (1 - np.cos(2 * np.pi * phase)) if cosine else 1 - abs(2 * phase - 1)
        if goal != target:
            target = goal
            remaining = ramp_length
            step = (target - previous) / ramp_length
        count = min(128, len(mix) - start)
        mix[start:start + count] = previous + step * np.minimum(np.arange(1, count + 1), remaining)
        remaining = max(0, remaining - count)
        previous = mix[start + count - 1] if remaining else target
    if any(audio.shape != dry.shape or not np.isfinite(audio).all() or np.max(np.abs(audio)) > 4
           for audio in (swept, wet)):
        raise AssertionError(f'{tag}/{release}/{period}: invalid MIX sweep output')
    dry_power = low_power(dry * (1 - mix[:, None]), rate).sum(axis=-1)
    wet_power = low_power(wet * mix[:, None], rate).sum(axis=-1)
    reference = dry_power + wet_power
    actual = low_power(swept, rate).sum(axis=-1)
    center = np.arange(len(reference)) * round(.01 * rate) + round(.08 * rate) // 2
    mid_mix = mix[center, None]
    active = (reference > reference.max() * .003) & (mid_mix > .25) & (mid_mix < .98)
    if np.count_nonzero(active) < 12:
        raise AssertionError(f'{tag}/{release}/{period}: insufficient active MIX sweep windows')
    retention = 10 * np.log10(np.maximum(actual[active], 1e-20) / reference[active])
    return float(np.percentile(retention, 5)), float(np.min(retention))


def check_sweep_retention(tag, rate, dry, swept, wet, release, period):
    p05, minimum = measure_sweep_retention(tag, rate, dry, swept, wet, release, period)
    print(tag, release, period, 'sweep low retention p05/min',
          np.round([p05, minimum], 2), flush=True)
    limits = {
        ('bass', 5, .36): -.4,
        ('bass', 15, .36): -.7,
        ('bass', 80, .36): -.65,
        ('bass', 80, .72): -1.8,
        ('drums', 80, .36): -.8,
    }
    minimum_allowed = limits.get((tag, release, period), -2.6)
    if minimum < minimum_allowed:
        raise AssertionError(f'{tag}/{release}/{period}: excessive low-end loss during MIX sweep')


def check_automated_drum_attacks(renderer, folder, rate, clip, period=.36, releases=(5, 15), cosine=False):
    # Hit roughly halfway through the rise and fall of an ongoing MIX sweep.
    for direction, fraction in (('rising', .25), ('falling', .75)):
        section = folder / direction
        section.mkdir(parents=True, exist_ok=True)
        start = round((.25 + (round(.72 / period) + fraction) * period) * rate)
        floor = .0001 * np.sin(2 * np.pi * 117 * np.arange(start) / rate)
        floor = np.repeat(floor[:, None], clip.shape[1], axis=1)
        source = section / 'onset-input.wav'
        write_float(source, rate, np.concatenate([floor, clip, floor[:rate // 3]]))
        for release in releases:
            swept, _ = render(renderer, source, section / str(release), release, period, cosine)
            attack = swept[start:start + round(.03 * rate)]
            split = round(.01 * rate)
            if len(attack) <= split or not np.isfinite(attack).all():
                raise AssertionError(f'{direction}/{release}: invalid automated drum attack')
            first = float(np.max(np.abs(attack[:split])))
            later = float(np.max(np.abs(attack[split:])))
            shape = 'cosine' if cosine else 'triangle'
            print(f'drums {rate} Hz {release} ms {period:.2f} s {shape} {direction} MIX '
                  f'attack peaks {first:.4f}/{later:.4f}', flush=True)
            # A fast falling sweep admits more dry signal in the second window.
            limit = 1.0
            minimum_first = .45
            if period < .36 and direction == 'falling':
                limit = 1.075 if cosine else 1.1
                if cosine:
                    minimum_first = .49
            if not minimum_first <= first <= .8 or later >= first * limit:
                raise AssertionError(f'{direction}/{release}: drum attack lost or rebounded during MIX')


def main(renderer, destination):
    for tag, base in [('voice', 'external-fixtures-0.84'), ('drums', 'external-fixtures-0.84'),
                      ('bass', 'materials-0.84')]:
        source = Path('Tests/fixtures') / base / tag / 'recording-original.wav'
        rate, dry = read_float_wave(source)
        dry = dry[:10 * rate]
        dry_power = low_power(dry, rate).sum(axis=-1)
        folder = destination / tag
        folder.mkdir(parents=True, exist_ok=True)
        peak = int(np.argmax(np.max(np.abs(dry), axis=1)))
        clip = dry[max(0, peak - round(.007 * rate)):peak + round(.16 * rate)]
        t = np.arange(rate) / rate
        floor = np.repeat((.0001 * np.sin(2 * np.pi * 117 * t))[:, None], dry.shape[1], axis=1)
        onset = folder / 'onset-input.wav'
        write_float(onset, rate, np.concatenate([floor, clip, floor[:rate // 3]]))
        if tag == 'drums':
            check_automated_drum_attacks(renderer, folder / 'automated-onsets', rate, clip)
        for release in (5, 15, 80):
            swept, wet = render(renderer, source, folder / str(release), release)
            if any(a.shape != dry.shape or not np.isfinite(a).all() or np.max(np.abs(a)) > 4
                   for a in (swept, wet)):
                raise AssertionError(f'{tag}/{release}: invalid output')
            swept_power = low_power(swept, rate).sum(axis=-1)
            wet_power = low_power(wet, rate).sum(axis=-1)
            times = np.arange(len(swept_power)) * round(.01 * rate) / rate + .03
            mix = 1 - np.abs(2 * (np.maximum(0, times - .25) % .72) / .72 - 1)
            reference = (1 - mix[:, None]) ** 2 * dry_power + mix[:, None] ** 2 * wet_power
            active = ((dry_power > dry_power.max() * .003) & (mix[:, None] > .25)
                      & (mix[:, None] < .85))
            if np.count_nonzero(active) < 12:
                raise AssertionError(f'{tag}: too few active MIX sweep windows')
            retention = 10 * np.log10(np.maximum(swept_power[active], 1e-20)
                                      / np.maximum(reference[active], 1e-20))
            check_sweep_retention(tag, rate, dry, swept, wet, release, .72)
            for period in (.36, 1.44):
                sweep, full = render(renderer, source, folder / f'{release}-{period}', release, period)
                check_sweep_retention(tag, rate, dry, sweep, full, release, period)
            _, attack = render(renderer, onset, folder / f'onset-{release}', release)
            attack = attack[rate:rate + round(.12 * rate)]
            if not np.isfinite(attack).all() or np.max(np.abs(attack)) < .005:
                raise AssertionError(f'{tag}/{release}: invalid onset')
            windows = [(0, 10), (10, 30), (30, 60), (80, 110)]
            peaks = [np.max(np.abs(attack[round(a * rate / 1000):round(b * rate / 1000)]))
                     for a, b in windows]
            p05, minimum = np.percentile(retention, 5), np.min(retention)
            print(tag, release, 'MIX low retention p05/min', np.round([p05, minimum], 2),
                  'onset peaks', np.round(peaks, 4), flush=True)
            if p05 < -1.0 or minimum < -3.0:
                raise AssertionError(f'{tag}/{release}: low-band cancellation during MIX sweep')
            if tag == 'bass' and release == 80 and (p05 < -.5 or minimum < -2.3):
                raise AssertionError('bass: low-end dips during the 80 ms MIX sweep')
            if tag == 'drums' and release in (5, 15):
                limit = {5: 1.38, 15: 1.375}[release]
                if peaks[0] < .26 or peaks[1] > peaks[0] * limit:
                    raise AssertionError(f'{release} ms: drum attack lost or post-attack peak rebounded')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
