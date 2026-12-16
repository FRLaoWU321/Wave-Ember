"""Catch low-frequency cancellation when Direct auto-polarity meets dry/wet mix."""
from pathlib import Path
import subprocess
import sys

import numpy as np
from measure_voice_transfer import read_float_wave


def verify(renderer, directory):
    source = Path('Tests/fixtures/materials-0.84/bass/recording-original.wav')
    directory.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(renderer.resolve()), '--direct-default', str(source.resolve()),
                    str(directory.resolve())], check=True, stdout=subprocess.DEVNULL)
    rate, dry = read_float_wave(directory / 'recording-original.wav')
    auto_rate, auto = read_float_wave(directory / 'recording-direct-low-auto120-mix50.wav')
    manual_rate, manual = read_float_wave(directory / 'recording-direct-low-manual120-mix50.wav')
    auto75_rate, auto75 = read_float_wave(directory / 'recording-direct-low-auto120-mix75.wav')
    auto100_rate, auto100 = read_float_wave(directory / 'recording-direct-default.wav')
    if (any(sr != rate for sr in (auto_rate, manual_rate, auto75_rate, auto100_rate))
            or not np.isfinite(dry).all()
            or any(x.shape != dry.shape or not np.isfinite(x).all() for x in (auto, manual, auto75, auto100))):
        raise ValueError('unmatched Direct renders')
    ratios, manual_ratios, ratios75, ratios100 = [], [], [], []
    for time in (.25, .7, 1.15, 1.65, 2.15, 2.7, 3.15, 3.65):
        start, end = round(time * rate), round((time + .1) * rate)
        level = np.sqrt(np.mean(dry[start:end] ** 2))
        ratios.append(np.sqrt(np.mean(auto[start:end] ** 2)) / max(level, 1e-8))
        manual_ratios.append(np.sqrt(np.mean(manual[start:end] ** 2)) / max(level, 1e-8))
        ratios75.append(np.sqrt(np.mean(auto75[start:end] ** 2)) / max(level, 1e-8))
        ratios100.append(np.sqrt(np.mean(auto100[start:end] ** 2)) / max(level, 1e-8))
    print('manual-polarity bass mix=50% minimum', round(float(min(manual_ratios)), 3))
    for mix, levels in ((50, ratios), (75, ratios75), (100, ratios100)):
        print(f'auto-polarity bass mix={mix}% note levels', np.round(levels, 3))
        if min(levels) < .6 or max(levels) > 1.6:
            raise AssertionError(f'automatic low-band polarity or level regressed at {mix}% wet mix')


if __name__ == '__main__':
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
