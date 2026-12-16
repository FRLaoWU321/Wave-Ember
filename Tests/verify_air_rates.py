"""Compare Air Coverage on 44.1 kHz recordings and band-limited upsampled copies."""
from pathlib import Path
import struct
import subprocess
import sys
import numpy as np
from measure_voice_transfer import read_float_wave

renderer = Path(sys.argv[1]).resolve()
for tag in ('voice', 'drums'):
    source = Path('Tests/fixtures/external-fixtures-0.84') / tag / 'recording-original.wav'
    original_rate, original = read_float_wave(source)
    if original_rate != 44100:
        raise AssertionError(f'{tag}: expected 44.1 kHz fixture')
    for rate in (44100, 48000, 96000):
        folder = Path('logs/air-rates') / tag / str(rate)
        folder.mkdir(parents=True, exist_ok=True)
        audio = original
        if rate != original_rate:
            # FFT zero-padding is band-limited; it treats the clip as periodic.
            target_size = round(len(original) * rate / original_rate)
            spectrum = np.fft.rfft(original, axis=0)
            if len(original) % 2 == 0:
                spectrum[-1] *= .5
            audio = (np.fft.irfft(spectrum, n=target_size, axis=0) * (target_size / len(original))).astype('<f4')
            raw = audio.tobytes()
            channels = audio.shape[1]
            path = folder / 'upsampled.wav'
            path.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, channels, rate, rate * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)
        else:
            path = source
        subprocess.run([str(renderer), '--air-preset', str(path.resolve()), str(folder.resolve())], check=True, stdout=subprocess.DEVNULL)
        sr, base = read_float_wave(folder / 'recording-direct-default.wav')
        wet_sr, wet = read_float_wave(folder / 'recording-air-coverage-preset.wav')
        gentle_sr, gentle = read_float_wave(folder / 'recording-air-gentle-preset.wav')
        if sr != rate or wet_sr != rate or gentle_sr != rate or base.shape != wet.shape or base.shape != gentle.shape or not np.isfinite(wet).all() or not np.isfinite(gentle).all():
            raise AssertionError(f'{tag} {rate}: invalid render')
        size, hop = round(rate * .04), round(rate * .02)
        hz = np.fft.rfftfreq(size, 1 / rate)
        def energy(samples):
            frames = np.lib.stride_tricks.sliding_window_view(samples, size, axis=0)[::hop]
            spectrum = np.fft.rfft(frames * np.hanning(size), axis=-1)
            return float(np.sum(np.abs(spectrum[:, :, (hz >= 7000) & (hz < 12000)]) ** 2))
        change = 10 * np.log10(max(energy(wet), 1e-20) / max(energy(base), 1e-20))
        gentle_change = 10 * np.log10(max(energy(gentle), 1e-20) / max(energy(base), 1e-20))
        peak = float(np.max(np.abs(wet)))
        gentle_peak = float(np.max(np.abs(gentle)))
        print(f'{tag} {rate}: 7–12 kHz Air Coverage={change:.2f} dB, Air Gentle={gentle_change:.2f} dB; peaks={peak:.3f}/{gentle_peak:.3f}')
        if not np.isfinite(change) or not np.isfinite(gentle_change) or peak >= 1 or gentle_peak >= 1 or gentle_change < 1 or gentle_change > change - .5:
            raise AssertionError(f'{tag} {rate}: invalid output or excessive peak')
