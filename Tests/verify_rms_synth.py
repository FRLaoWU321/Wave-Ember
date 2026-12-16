"""Check short-release RMS levels on pad, pluck and bass recordings."""
from pathlib import Path
import subprocess
import sys

import numpy as np
from measure_loudness_tracking import rms_frames
from measure_voice_transfer import read_float_wave


def verify(renderer, directory):
    limits = {'pad': (1.0, 1.3), 'pluck': (4.5, 3.0), 'bass': (2.4, 5.5)}
    for tag, (max_movement, max_error) in limits.items():
        original = Path('Tests/fixtures/materials-0.84') / tag / 'recording-original.wav'
        output = directory / tag
        output.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(renderer.resolve()), '--release-detectors', str(original.resolve()),
                        str(output.resolve())], check=True, stdout=subprocess.DEVNULL)
        rate, dry = read_float_wave(output / 'recording-original.wav')
        wet_rate, wet = read_float_wave(output / 'recording-auto-release15.wav')
        if rate != wet_rate or dry.shape != wet.shape or not np.isfinite(wet).all():
            raise ValueError(f'{tag}: invalid output')
        input_level = rms_frames(dry, rate)
        output_level = rms_frames(wet, rate)
        active = input_level > input_level.max() * .03
        ratio = 20 * np.log10(np.maximum(output_level, 1e-7) / np.maximum(input_level, 1e-7))
        ratio -= np.median(ratio[active])
        movement = np.percentile(np.abs(np.diff(ratio)[active[:-1] & active[1:]]), 90)
        error = np.percentile(np.abs(ratio[active]), 90)
        print(tag, 'relative movement p90', round(movement, 3), 'level error p90', round(error, 3))
        if movement > max_movement or error > max_error:
            raise AssertionError(f'{tag}: short-release RMS level regressed')


if __name__ == '__main__':
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
