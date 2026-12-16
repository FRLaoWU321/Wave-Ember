"""Compare Direct low-band preservation across resampled recorded fixtures."""
from pathlib import Path
import struct
import subprocess
import sys
import numpy as np
from measure_voice_transfer import read_float_wave
from measure_loudness_tracking import rms_frames


def main(renderer, output):
    for tag in ('voice', 'drums', 'pad', 'pluck', 'bass'):
        for rate in (48000, 96000):
            destination = output / tag / str(rate)
            destination.mkdir(parents=True, exist_ok=True)
            if tag in ('voice', 'drums'):
                source = Path('logs/carrier-rates') / tag / str(rate) / 'upsampled.wav'
            else:
                original = Path('Tests/fixtures/materials-0.84') / tag / 'recording-original.wav'
                source_rate, audio = read_float_wave(original)
                if source_rate != 48000:
                    raise AssertionError(f'{tag}: expected 48 kHz fixture')
                source = original
                if rate != source_rate:
                    target = round(len(audio) * rate / source_rate)
                    spectrum = np.fft.rfft(audio, axis=0)
                    if len(audio) % 2 == 0:
                        spectrum[-1] *= .5
                    audio = (np.fft.irfft(spectrum, n=target, axis=0) * target / len(audio)).astype('<f4')
                    raw, channels = audio.tobytes(), audio.shape[1]
                    source = destination / 'upsampled.wav'
                    source.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, channels, rate, rate * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)
            subprocess.run([str(renderer.resolve()), '--direct-default', str(source.resolve()), str(destination.resolve())], check=True, stdout=subprocess.DEVNULL)
            sr, dry = read_float_wave(destination / 'recording-original.wav')
            out_rate, wet = read_float_wave(destination / 'recording-direct-default.wav')
            if sr != rate or out_rate != rate or wet.shape != dry.shape or not np.isfinite(wet).all() or np.max(np.abs(wet)) >= 1:
                raise AssertionError(f'{tag} {rate}: invalid output')
            dry_level, wet_level = rms_frames(dry, rate), rms_frames(wet, rate)
            active = dry_level > dry_level.max() * .03
            pairs = active[:-1] & active[1:]
            relative = 20 * np.log10(np.maximum(wet_level, 1e-7) / np.maximum(dry_level, 1e-7))
            movement = float(np.percentile(np.abs(np.diff(relative)[pairs]), 90))
            if not np.isfinite(movement) or movement > {'voice': 2.7, 'drums': 4, 'pad': 2.5, 'pluck': 3, 'bass': 2.5}[tag]:
                raise AssertionError(f'{tag} {rate}: dynamic tracking regressed')
            size, hop = round(rate * .08), round(rate * .02)
            freq = np.fft.rfftfreq(size, 1 / rate)
            bands = ((freq >= 40) & (freq < 180), (freq >= 180) & (freq < 300))
            def band_energies(audio):
                windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
                spectrum = abs(np.fft.rfft(windows * np.hanning(size), axis=-1)) ** 2
                return tuple(np.sum(spectrum[:, :, band], axis=(1, 2)) for band in bands)
            baseline, baseline_mid = band_energies(dry)
            usable = baseline > baseline.max() * .005
            usable_mid = baseline_mid > baseline_mid.max() * .005
            if usable.sum() < 10 or usable_mid.sum() < 10:
                raise AssertionError(f'{tag} {rate}: insufficient low or low-mid content')
            lows, mids = [], []
            for mix in (50, 75):
                mixed_rate, mixed = read_float_wave(destination / f'recording-direct-low-auto120-mix{mix}.wav')
                if mixed_rate != rate or mixed.shape != dry.shape or not np.isfinite(mixed).all():
                    raise AssertionError(f'{tag} {rate}: invalid {mix}% render')
                mixed_low, mixed_mid = band_energies(mixed)
                change = 10 * np.log10(np.maximum(mixed_low[usable], 1e-20) / np.maximum(baseline[usable], 1e-20))
                low_p10 = float(np.percentile(change, 10))
                lows.append(low_p10)
                if not np.isfinite(low_p10) or low_p10 < -4:
                    raise AssertionError(f'{tag} {rate}: low-band cancellation at {mix}% wet')
                mid_change = 10 * np.log10(np.maximum(mixed_mid[usable_mid], 1e-20) / np.maximum(baseline_mid[usable_mid], 1e-20))
                mid_p10 = float(np.percentile(mid_change, 10))
                mids.append(mid_p10)
                if not np.isfinite(mid_p10) or mid_p10 < (-5.5 if mix == 50 else -7.5):
                    raise AssertionError(f'{tag} {rate}: low-mid level regressed at {mix}% wet')
            _, wet_mid = band_energies(wet)
            wet_mid_change = 10 * np.log10(np.maximum(wet_mid[usable_mid], 1e-20) / np.maximum(baseline_mid[usable_mid], 1e-20))
            full_mid = float(np.percentile(wet_mid_change, 10))
            if not np.isfinite(full_mid) or full_mid < -10:
                raise AssertionError(f'{tag} {rate}: full-wet low-mid level regressed')
            print(tag, rate, 'movement p90 dB/10ms', round(movement, 2), 'low p10 dB (50/75%)', np.round(lows, 2), 'low-mid p10 dB (50/75/100%)', np.round(mids + [full_mid], 2))


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
