"""Render Direct defaults on synthetic instruments, two voices and drums."""
from pathlib import Path
import subprocess
import sys

import numpy as np
from measure_voice_transfer import read_float_wave, band_motion
from measure_loudness_tracking import rms_frames


def main(renderer, output):
    fixtures = {
        'pad': ('Tests/fixtures/materials-0.84', 4, None),
        'pluck': ('Tests/fixtures/materials-0.84', 5.3, None),
        'bass': ('Tests/fixtures/materials-0.84', 6, None),
        'voice': ('Tests/fixtures/external-fixtures-0.84', 11, 2.7),
        'voice2': ('Tests/fixtures/external-fixtures-0.82', 4, 2),
        'drums': ('Tests/fixtures/external-fixtures-0.84', 8, 4),
    }
    for tag, (source_root, max_error, max_movement) in fixtures.items():
        source = Path(source_root) / tag / 'recording-original.wav'
        destination = output / tag
        destination.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(renderer.resolve()), '--direct-default', str(source.resolve()),
                        str(destination.resolve())], check=True, stdout=subprocess.DEVNULL)
        rate, dry = read_float_wave(destination / 'recording-original.wav')
        _, default = read_float_wave(destination / 'recording-direct-default.wav')
        _, explicit = read_float_wave(destination / 'recording-direct-low-auto120-dynamics.wav')
        if default.shape != dry.shape or not np.isfinite(default).all():
            raise AssertionError(f'{tag}: invalid Direct render')
        if not np.array_equal(default, explicit):
            raise AssertionError(f'{tag}: new Direct defaults differ from tested settings')
        dry_level, wet_level = rms_frames(dry, rate), rms_frames(default, rate)
        active = dry_level > dry_level.max() * .03
        level = 20 * np.log10(np.maximum(wet_level, 1e-7) / np.maximum(dry_level, 1e-7))
        level -= np.median(level[active])
        error = float(np.percentile(np.abs(level[active]), 90))
        pairs = active[:-1] & active[1:]
        movement = float(np.percentile(np.abs(np.diff(level)[pairs]), 90))
        peak = float(np.max(np.abs(default)))
        print(tag, 'relative level error p90', round(error, 2), 'dB; movement p90',
              round(movement, 2), 'dB/10ms; peak', round(peak, 3))
        if error > max_error or (max_movement is not None and movement > max_movement) or peak >= 1:
            raise AssertionError(f'{tag}: Direct dynamics or peak regressed')
        if tag in ('voice', 'drums'):
            input_bands, band_energy = band_motion(dry, rate)
            output_bands, _ = band_motion(default, rate)
            band_active = band_energy > band_energy.max() * .001
            if band_active.sum() < 30:
                raise AssertionError(f'{tag}: insufficient active frames for spectral tracking')
            tracking = np.array([np.corrcoef(input_bands[band_active, i], output_bands[band_active, i])[0, 1]
                                 for i in range(input_bands.shape[1])])
            median_tracking = float(np.median(tracking))
            print(tag, 'Direct median spectral tracking', round(median_tracking, 3),
                  'worst band', round(float(np.min(tracking)), 3))
            if not np.isfinite(tracking).all() or median_tracking < (.85 if tag == 'voice' else .8) or np.min(tracking) < .65:
                raise AssertionError(f'{tag}: Direct spectral tracking regressed')
        size, hop = round(rate * .08), round(rate * .02)
        frequencies = np.fft.rfftfreq(size, 1 / rate)
        def low_energy(audio):
            windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
            spectrum = np.fft.rfft(windows * np.hanning(size), axis=-1)
            return np.sum(abs(spectrum[:, :, (frequencies >= 40) & (frequencies < 180)]) ** 2, axis=(1, 2))
        def low_mid_energy(audio):
            windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
            spectrum = np.fft.rfft(windows * np.hanning(size), axis=-1)
            return np.sum(abs(spectrum[:, :, (frequencies >= 180) & (frequencies < 300)]) ** 2, axis=(1, 2))
        dry_low = low_energy(dry)
        dry_low_mid = low_mid_energy(dry)
        active_low = dry_low > dry_low.max() * .005
        active_low_mid = dry_low_mid > dry_low_mid.max() * .005
        if active_low.sum() < 10:
            raise AssertionError(f'{tag}: insufficient active low-frequency frames')
        if active_low_mid.sum() < 10:
            raise AssertionError(f'{tag}: insufficient active low-mid frames')
        for mix in (50, 75):
            mix_rate, mixed = read_float_wave(destination / f'recording-direct-low-auto120-mix{mix}.wav')
            if mix_rate != rate or mixed.shape != dry.shape or not np.isfinite(mixed).all():
                raise AssertionError(f'{tag}: invalid {mix}% wet Direct render')
            mixed_low = low_energy(mixed)
            low_change = 10 * np.log10(np.maximum(mixed_low[active_low], 1e-20) / np.maximum(dry_low[active_low], 1e-20))
            low_p10 = float(np.percentile(low_change, 10))
            print(tag, f'{mix}% wet 40-180 Hz level change p10', round(low_p10, 2), 'dB')
            if not np.isfinite(low_p10) or low_p10 < -4:
                raise AssertionError(f'{tag}: {mix}% wet low-frequency cancellation regressed')
            mid_change = 10 * np.log10(np.maximum(low_mid_energy(mixed)[active_low_mid], 1e-20) / np.maximum(dry_low_mid[active_low_mid], 1e-20))
            mid_p10 = float(np.percentile(mid_change, 10))
            print(tag, f'{mix}% wet 180-300 Hz level change p10', round(mid_p10, 2), 'dB')
            if not np.isfinite(mid_p10) or mid_p10 < (-5.5 if mix == 50 else -7.5):
                raise AssertionError(f'{tag}: {mix}% wet low-mid level regressed')
        full_mid_change = 10 * np.log10(np.maximum(low_mid_energy(default)[active_low_mid], 1e-20) / np.maximum(dry_low_mid[active_low_mid], 1e-20))
        full_mid_p10 = float(np.percentile(full_mid_change, 10))
        print(tag, '100% wet 180-300 Hz level change p10', round(full_mid_p10, 2), 'dB')
        if not np.isfinite(full_mid_p10) or full_mid_p10 < -10:
            raise AssertionError(f'{tag}: full-wet low-mid level regressed')
        if tag == 'drums' and dry.shape[1] == 2:
            # Preserve the recording's own stereo balance specifically in the
            # LOW KEEP crossover region, not just across the full spectrum.
            def low_channels(audio):
                windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
                spectrum = np.fft.rfft(windows * np.hanning(size), axis=-1)
                return np.sum(abs(spectrum[:, :, (frequencies >= 40) & (frequencies < 180)]) ** 2, axis=-1)
            dry_low_channels = low_channels(dry)
            for name, limit in (('recording-direct-default.wav', 2.0), ('recording-direct-low-auto120-mix50.wav', 1.0), ('recording-direct-low-auto120-mix75.wav', 1.3)):
                _, candidate = read_float_wave(destination / name)
                output_low_channels = low_channels(candidate)
                usable = ((dry_low_channels.min(axis=1) > dry_low_channels.max() * .0001)
                          & (output_low_channels.min(axis=1) > output_low_channels.max() * .00001))
                if usable.sum() < 10:
                    raise AssertionError('drums: insufficient stereo low-frequency material')
                def balance_db(energy):
                    return 10 * np.log10(np.maximum(energy[:, 0], 1e-20) / np.maximum(energy[:, 1], 1e-20))
                shift = balance_db(output_low_channels)[usable] - balance_db(dry_low_channels)[usable]
                shift_p90 = float(np.percentile(np.abs(shift), 90))
                print('drums', name, '40-180Hz stereo balance shift p90', round(shift_p90, 2), 'dB')
                if not np.isfinite(shift_p90) or shift_p90 > limit:
                    raise AssertionError(f'drums: low-frequency stereo balance regressed for {name}')
            # Preserve the recording's own left/right balance across active windows.
            size, hop = round(rate * .1), round(rate * .025)
            def channel_levels(audio):
                windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
                return np.sqrt(np.mean(windows * windows, axis=2))
            dry_channels, wet_channels = channel_levels(dry), channel_levels(default)
            usable = ((dry_channels.min(axis=1) > dry_channels.max() * .03)
                      & (wet_channels.min(axis=1) > wet_channels.max() * .01))
            if usable.sum() < 10:
                raise AssertionError('drums: insufficient stereo material')
            def balance(levels):
                return 20 * np.log10(np.maximum(levels[:, 0], 1e-7) / np.maximum(levels[:, 1], 1e-7))
            shift = balance(wet_channels)[usable] - balance(dry_channels)[usable]
            shift_p90 = float(np.percentile(np.abs(shift), 90))
            print('drums stereo balance shift p90', round(shift_p90, 2), 'dB;', usable.sum(), 'windows')
            if not np.isfinite(shift_p90) or shift_p90 > 1.8:
                raise AssertionError('drums: short-term stereo balance regressed')
        # Compare frame-to-frame rises, independent of the static input/output level.
        # Require enough attacks so a single event cannot decide the result.
        if tag in ('pluck', 'voice', 'drums'):
            dry_change = np.diff(20 * np.log10(np.maximum(dry_level, 1e-7)))
            wet_change = np.diff(20 * np.log10(np.maximum(wet_level, 1e-7)))
            onsets = pairs & (dry_change > 2.0)
            if onsets.sum() < 10:
                raise AssertionError(f'{tag}: insufficient active onsets for Direct check')
            onset_ratio = float(np.median(wet_change[onsets] / dry_change[onsets]))
            correlation = float(np.corrcoef(dry_change[pairs], wet_change[pairs])[0, 1])
            print(tag, 'onsets', onsets.sum(), 'median rise ratio', round(onset_ratio, 3),
                  'level-change correlation', round(correlation, 3))
            if not np.isfinite(onset_ratio) or not np.isfinite(correlation) or onset_ratio < 0.5 or correlation < 0.5:
                raise AssertionError(f'{tag}: Direct transient tracking regressed')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
