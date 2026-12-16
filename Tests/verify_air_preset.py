"""Check the Air Coverage preset on speech, drums and a plucked synth."""
from pathlib import Path
import subprocess
import sys
import numpy as np
from measure_voice_transfer import read_float_wave, band_motion
from measure_loudness_tracking import rms_frames

renderer = Path(sys.argv[1]).resolve()
for tag, root in (('pluck', 'materials-0.84'), ('voice', 'external-fixtures-0.84'), ('drums', 'external-fixtures-0.84')):
    source = Path('Tests/fixtures') / root / tag / 'recording-original.wav'
    folder = Path('logs/air-coverage') / tag
    folder.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(renderer), '--air-preset', str(source.resolve()), str(folder.resolve())], check=True, stdout=subprocess.DEVNULL)
    rate, base = read_float_wave(folder / 'recording-direct-default.wav')
    wet_rate, wet = read_float_wave(folder / 'recording-air-coverage-preset.wav')
    gentle_rate, gentle = read_float_wave(folder / 'recording-air-gentle-preset.wav')
    dry_rate, dry = read_float_wave(folder / 'recording-original.wav')
    if rate != wet_rate or rate != gentle_rate or rate != dry_rate or base.shape != wet.shape or base.shape != gentle.shape or base.shape != dry.shape or not np.isfinite(wet).all() or not np.isfinite(gentle).all():
        raise AssertionError(f'{tag}: invalid Air Coverage render')
    size, hop = 2048, 1024
    frequencies = np.fft.rfftfreq(size, 1 / rate)
    def energy(audio, low, high):
        frames = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
        spectrum = np.fft.rfft(frames * np.hanning(size), axis=-1)
        return float(np.sum(np.abs(spectrum[:, :, (frequencies >= low) & (frequencies < high)]) ** 2))
    def change(low, high):
        return 10 * np.log10(max(energy(wet, low, high), 1e-20) / max(energy(base, low, high), 1e-20))
    high, low, peak = float(change(7000, 12000)), float(change(80, 1000)), float(np.max(np.abs(wet)))
    print(f'{tag}: 7–12 kHz change={high:.2f} dB, 80–1000 Hz change={low:.2f} dB, peak={peak:.3f}')
    if not all(np.isfinite([high, low, peak])) or peak >= 1 or abs(low) > 1.5:
        raise AssertionError(f'{tag}: Air Coverage level or low-frequency response regressed')
    if tag in ('voice', 'drums') and high < 2:
        raise AssertionError(f'{tag}: Air Coverage no longer improves tested high-frequency energy')
    gentle_high = float(10 * np.log10(max(energy(gentle, 7000, 12000), 1e-20) / max(energy(base, 7000, 12000), 1e-20)))
    gentle_low = float(10 * np.log10(max(energy(gentle, 80, 1000), 1e-20) / max(energy(base, 80, 1000), 1e-20)))
    gentle_peak = float(np.max(np.abs(gentle)))
    print(f'{tag}: Air Gentle 7–12 kHz change={gentle_high:.2f} dB, 80–1000 Hz change={gentle_low:.2f} dB, peak={gentle_peak:.3f}')
    if not np.isfinite(gentle_high) or not np.isfinite(gentle_low) or abs(gentle_low) > 1.5 or not np.isfinite(gentle_peak) or gentle_peak >= 1:
        raise AssertionError(f'{tag}: invalid Air Gentle output')
    if tag in ('voice', 'drums') and (gentle_high < 1 or gentle_high > high - .5):
        raise AssertionError(f'{tag}: Air Gentle high-frequency increase is not between default and Air Coverage')
    input_bands, energy_in = band_motion(dry, rate)
    base_bands, _ = band_motion(base, rate)
    wet_bands, _ = band_motion(wet, rate)
    gentle_bands, _ = band_motion(gentle, rate)
    active = energy_in > energy_in.max() * .001
    if active.sum() < 30:
        raise AssertionError(f'{tag}: insufficient active frames for spectral tracking')
    def correlations(bands):
        return np.array([np.corrcoef(input_bands[active, i], bands[active, i])[0, 1]
                         for i in range(input_bands.shape[1])])
    before, after, gentle_tracking = correlations(base_bands), correlations(wet_bands), correlations(gentle_bands)
    if not np.isfinite(before).all() or not np.isfinite(after).all() or not np.isfinite(gentle_tracking).all():
        raise AssertionError(f'{tag}: invalid spectral tracking measurement')
    print(f'{tag}: median spectral tracking {np.median(before):.3f} -> {np.median(after):.3f}; '
          f'worst band change {np.min(after-before):+.3f}')
    if np.median(after) < np.median(before) - .05 or np.min(after-before) < -.1:
        raise AssertionError(f'{tag}: Air Coverage spectral tracking regressed')
    if np.median(gentle_tracking) < np.median(before) - .05 or np.min(gentle_tracking-before) < -.1:
        raise AssertionError(f'{tag}: Air Gentle spectral tracking regressed')
    if tag == 'pluck':
        half_rate, half = read_float_wave(folder / 'recording-air-coverage-mix50.wav')
        if half_rate != rate or half.shape != dry.shape or not np.isfinite(half).all():
            raise AssertionError('pluck: invalid half-wet render')
        size, hop = round(rate * .08), round(rate * .02)
        frequencies = np.fft.rfftfreq(size, 1 / rate)
        def low_energy(audio):
            frames = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
            spectrum = np.fft.rfft(frames * np.hanning(size), axis=-1)
            return np.sum(np.abs(spectrum[:, :, (frequencies >= 40) & (frequencies < 180)]) ** 2, axis=(1, 2))
        dry_low, wet_low = low_energy(dry), low_energy(half)
        active_low = dry_low > dry_low.max() * .005
        if active_low.sum() < 10:
            raise AssertionError('pluck: insufficient low-frequency frames')
        low_change = 10 * np.log10(np.maximum(wet_low[active_low], 1e-20) / np.maximum(dry_low[active_low], 1e-20))
        p10 = float(np.percentile(low_change, 10))
        print(f'pluck: half-wet 40-180 Hz level change p10={p10:.2f} dB')
        if not np.isfinite(p10) or p10 < -3:
            raise AssertionError('pluck: half-wet low frequencies cancel excessively')
        gentle_half_rate, gentle_half = read_float_wave(folder / 'recording-air-gentle-mix50.wav')
        if gentle_half_rate != rate or gentle_half.shape != dry.shape or not np.isfinite(gentle_half).all():
            raise AssertionError('pluck: invalid Air Gentle half-wet render')
        gentle_low = low_energy(gentle_half)
        gentle_change = 10 * np.log10(np.maximum(gentle_low[active_low], 1e-20) / np.maximum(dry_low[active_low], 1e-20))
        gentle_p10 = float(np.percentile(gentle_change, 10))
        print(f'pluck: Air Gentle half-wet 40-180 Hz level change p10={gentle_p10:.2f} dB')
        if not np.isfinite(gentle_p10) or gentle_p10 < -3:
            raise AssertionError('pluck: Air Gentle half-wet low frequencies cancel excessively')
    dry_rms, base_rms, wet_rms, gentle_rms = (rms_frames(samples, rate) for samples in (dry, base, wet, gentle))
    active_pair = (dry_rms[:-1] > dry_rms.max() * .03) & (dry_rms[1:] > dry_rms.max() * .03)
    dry_rise = np.diff(20 * np.log10(np.maximum(dry_rms, 1e-7)))
    onset = active_pair & (dry_rise > 2)
    if onset.sum() < 10:
        raise AssertionError(f'{tag}: insufficient onset frames')
    base_motion = np.diff(20 * np.log10(np.maximum(base_rms, 1e-7)))
    wet_motion = np.diff(20 * np.log10(np.maximum(wet_rms, 1e-7)))
    gentle_motion = np.diff(20 * np.log10(np.maximum(gentle_rms, 1e-7)))
    before_movement = float(np.percentile(np.abs(base_motion[active_pair]), 90))
    after_movement = float(np.percentile(np.abs(wet_motion[active_pair]), 90))
    before_rise = float(np.median(base_motion[onset] / dry_rise[onset]))
    after_rise = float(np.median(wet_motion[onset] / dry_rise[onset]))
    gentle_movement = float(np.percentile(np.abs(gentle_motion[active_pair]), 90))
    gentle_rise = float(np.median(gentle_motion[onset] / dry_rise[onset]))
    print(f'{tag}: movement p90 {before_movement:.2f} -> {after_movement:.2f} dB/10 ms; '
          f'onset rise {before_rise:.2f} -> {after_rise:.2f}')
    if not all(np.isfinite([before_movement, after_movement, before_rise, after_rise])) or after_movement > before_movement + .75 or after_rise < before_rise * .8:
        raise AssertionError(f'{tag}: Air Coverage dynamics or onset response regressed')
    print(f'{tag}: Air Gentle movement p90={gentle_movement:.2f} dB/10 ms; onset rise={gentle_rise:.2f}')
    if not np.isfinite(gentle_movement) or not np.isfinite(gentle_rise) or gentle_movement > before_movement + .75 or gentle_rise < before_rise * .8:
        raise AssertionError(f'{tag}: Air Gentle dynamics or onset response regressed')
