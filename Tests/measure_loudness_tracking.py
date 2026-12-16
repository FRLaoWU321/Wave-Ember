"""Compare short-release output level against the original performance."""
from pathlib import Path
import sys

import numpy as np
from measure_voice_transfer import read_float_wave


def rms_frames(audio, rate):
    size, hop = round(rate * .02), round(rate * .01)
    windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
    return np.sqrt(np.mean(windows * windows, axis=(1, 2)))


def measure(directory):
    for tag in ('voice', 'voice2', 'drums'):
        root = directory / tag
        rate, dry = read_float_wave(root / 'recording-original.wav')
        dry_level = rms_frames(dry, rate)
        active = dry_level > dry_level.max() * .03
        if active.sum() < 30:
            raise ValueError(f'{tag}: not enough active frames')
        _, wet = read_float_wave(root / 'recording-auto-release15.wav')
        if wet.shape != dry.shape or not np.isfinite(wet).all():
            raise ValueError(f'{tag}: invalid render')
        wet_level = rms_frames(wet, rate)
        relative_db = 20 * np.log10(np.maximum(wet_level, 1e-7) / np.maximum(dry_level, 1e-7))
        relative_db -= np.median(relative_db[active])
        pairs = active[:-1] & active[1:]
        movement = np.percentile(np.abs(np.diff(relative_db)[pairs]), 90)
        level_error = np.percentile(np.abs(relative_db[active]), 90)
        print(tag, 'relative change p90', round(movement, 3), 'level error p90', round(level_error, 3))


if __name__ == '__main__':
    measure(Path(sys.argv[1]))
