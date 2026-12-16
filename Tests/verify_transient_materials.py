"""Compare Direct transient detail on pluck, drums and speech."""
from pathlib import Path
import subprocess
import sys

import numpy as np
from measure_loudness_tracking import rms_frames
from measure_voice_transfer import read_float_wave

renderer = Path(sys.argv[1]).resolve()
for tag, source_root in (('pluck', 'materials-0.84'),
                         ('drums', 'external-fixtures-0.84'),
                         ('voice', 'external-fixtures-0.84')):
    source = Path('Tests/fixtures') / source_root / tag / 'recording-original.wav'
    folder = Path('logs/transient-study') / tag
    folder.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(renderer), '--transient-compare', str(source.resolve()),
                    str(folder.resolve())], check=True, stdout=subprocess.DEVNULL)
    rate, dry = read_float_wave(folder / 'recording-original.wav')
    base_rate, base = read_float_wave(folder / 'recording-direct-default.wav')
    wet_rate, wet = read_float_wave(folder / 'recording-direct-transient-default.wav')
    if rate != base_rate or rate != wet_rate or base.shape != dry.shape or wet.shape != dry.shape or not np.isfinite(wet).all():
        raise AssertionError(f'{tag}: invalid transient comparison')
    # Ensure the comparison uses the same default render as the main quality gate.
    _, expected = read_float_wave(Path('logs/direct-default-materials') / tag / 'recording-direct-default.wav')
    if not np.array_equal(base, expected):
        raise AssertionError(f'{tag}: comparison baseline differs from Direct defaults')
    d, a, b = (rms_frames(signal, rate) for signal in (dry, base, wet))
    active = (d[:-1] > d.max() * .03) & (d[1:] > d.max() * .03)
    rise = np.diff(20 * np.log10(np.maximum(d, 1e-7)))
    indices = np.flatnonzero(active & (rise > 2)) + 1
    if len(indices) < 10:
        raise AssertionError(f'{tag}: insufficient active onset frames')
    delta = 20 * np.log10(np.maximum(b[indices], 1e-7) / np.maximum(a[indices], 1e-7))
    peak = float(np.max(np.abs(wet)))
    print(f'{tag}: onset frames={len(indices)}, median change={np.median(delta):.3f} dB, '
          f'p90 change={np.percentile(delta, 90):.3f} dB, peak={peak:.3f}')
    if not np.isfinite(delta).all() or peak >= 1:
        raise AssertionError(f'{tag}: invalid transient output or excessive peak')
    if tag in ('pluck', 'drums') and np.percentile(delta, 90) < .3:
        raise AssertionError(f'{tag}: transient setting no longer affects measured attacks')
    if tag == 'voice' and np.count_nonzero(delta < -.5) > 1:
        raise AssertionError(f'{tag}: transient and LOW AUTO suppress too many attack frames')
