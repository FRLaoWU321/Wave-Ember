"""Exercise the default Peak detector and RMS alternative on real recordings."""
from pathlib import Path
import subprocess
import sys

import numpy as np
from measure_loudness_tracking import rms_frames
from measure_voice_transfer import band_motion, read_float_wave


def verify(renderer, output):
    fixtures = [('voice', '0.84/voice', .60, 13.0, .515, 12.7, 5.6),
                ('voice2', '0.82/voice2', .58, 1.7, .47, 1.7, 1.3),
                ('drums', '0.84/drums', .55, 8.2, .52, 8.3, 6.3)]
    for tag, folder, min_correlation, max_level_error, min_rms_correlation, max_rms_error, max_rms_movement in fixtures:
        source = Path('Tests/fixtures/external-fixtures-' + folder + '/recording-original.wav')
        destination = output / tag
        destination.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(renderer.resolve()), '--release-detectors', str(source.resolve()),
                        str(destination.resolve())], check=True, stdout=subprocess.DEVNULL)
        rate, dry = read_float_wave(destination / 'recording-original.wav')
        bands, energy = band_motion(dry, rate)
        active = energy > energy.max() * .001
        dry_level = rms_frames(dry, rate)
        level_active = dry_level > dry_level.max() * .03
        outcomes = {}
        for mode, file in [('peak80', 'recording-auto-release80-peak.wav'),
                           ('peak15', 'recording-auto-release15-peak.wav'),
                           ('rms15', 'recording-auto-release15.wav')]:
            wet_rate, wet = read_float_wave(destination / file)
            if wet_rate != rate or wet.shape != dry.shape or not np.isfinite(wet).all():
                raise ValueError(f'{tag}/{mode}: invalid render')
            wet_bands, _ = band_motion(wet, rate)
            usable = [i for i in range(6) if np.ptp(bands[active, i]) > 1e-8
                      and np.ptp(wet_bands[active, i]) > 1e-8]
            correlation = np.median([np.corrcoef(bands[active, i], wet_bands[active, i])[0, 1]
                                     for i in usable])
            wet_level = rms_frames(wet, rate)
            relative = 20 * np.log10(np.maximum(wet_level, 1e-7) / np.maximum(dry_level, 1e-7))
            relative -= np.median(relative[level_active])
            level_error = np.percentile(np.abs(relative[level_active]), 90)
            pairs = level_active[:-1] & level_active[1:]
            movement = np.percentile(np.abs(np.diff(relative)[pairs]), 90)
            outcomes[mode] = correlation, level_error, movement
            print(tag, mode, 'band correlation', round(correlation, 3),
                  'level error p90', round(level_error, 3), 'relative movement p90', round(movement, 3))
        fast = outcomes['peak15']
        if not (fast[0] >= min_correlation and fast[1] <= max_level_error
                and fast[0] > outcomes['peak80'][0] + .07):
            raise AssertionError(f'{tag}: short-release default detector regressed')
        if (outcomes['rms15'][0] < min_rms_correlation or
                outcomes['rms15'][1] > max_rms_error or
                outcomes['rms15'][2] > max_rms_movement):
            raise AssertionError(f'{tag}: short-release RMS detector is too slow')


if __name__ == '__main__':
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
