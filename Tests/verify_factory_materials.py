"""Render factory presets on their intended materials and check usable output."""
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np
from measure_voice_transfer import read_float_wave

renderer = Path(sys.argv[1]).resolve()
root = Path('logs/factory-materials')
for tag, preset in (('bass', 'bass-anchor'), ('pad', 'wide-pad')):
    source = Path('Tests/fixtures/materials-0.84') / tag / 'recording-original.wav'
    destination = root / tag
    destination.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(renderer), '--preset-compare', str(source.resolve()),
                    str(destination.resolve())], check=True, stdout=subprocess.DEVNULL)
    rate, dry = read_float_wave(destination / 'recording-original.wav')
    wet_rate, wet = read_float_wave(destination / f'recording-{preset}-preset.wav')
    if rate != wet_rate or wet.shape != dry.shape or not np.isfinite(wet).all():
        raise AssertionError(f'{tag}: invalid preset render')
    rms = float(np.sqrt(np.mean(wet.astype(np.float64) ** 2)))
    peak = float(np.max(np.abs(wet)))
    print(f'{tag} {preset}: RMS={rms:.4f}, peak={peak:.4f}')
    if rms < 1e-5 or peak > 2:
        raise AssertionError(f'{tag}: silent or excessive preset output')
    if tag == 'bass':
        blend_rate, blend = read_float_wave(destination / 'recording-bass-blend-preset.wav')
        ref_rate, reference = read_float_wave(Path('logs/direct-default-materials/bass/recording-direct-low-auto120-mix50.wav'))
        full_rate, full = read_float_wave(Path('logs/direct-default-materials/bass/recording-direct-default.wav'))
        if (blend_rate != rate or ref_rate != rate or full_rate != rate
                or blend.shape != dry.shape or full.shape != dry.shape
                or not np.isfinite(blend).all() or not np.isfinite(full).all()
                or np.max(np.abs(blend)) >= 1):
            raise AssertionError('bass: invalid Bass Blend output')
        if reference.shape != blend.shape or not np.isfinite(reference).all() or np.max(np.abs(blend-reference)) > 1e-6:
            raise AssertionError('Bass Blend differs from the verified Direct 50% starting point')
        size, hop = round(rate * .08), round(rate * .02)
        frequencies = np.fft.rfftfreq(size, 1 / rate)
        def low_mid_energy(audio):
            windows = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
            spectrum = np.fft.rfft(windows * np.hanning(size), axis=-1)
            return np.sum(abs(spectrum[:, :, (frequencies >= 180) & (frequencies < 300)]) ** 2, axis=(1, 2))
        input_energy = low_mid_energy(dry)
        active = input_energy > input_energy.max() * .005
        if active.sum() < 10:
            raise AssertionError('bass: insufficient active low-mid material')
        def relative(audio):
            return 10 * np.log10(np.maximum(low_mid_energy(audio)[active], 1e-20) / np.maximum(input_energy[active], 1e-20))
        blend_p10, full_p10 = (float(np.percentile(relative(audio), 10)) for audio in (blend, full))
        print('bass Bass Blend 180-300 Hz p10', round(blend_p10, 2), 'dB; full wet', round(full_p10, 2), 'dB')
        if not np.isfinite(blend_p10) or not np.isfinite(full_p10) or blend_p10 < full_p10 + 3:
            raise AssertionError('Bass Blend did not retain the measured low-mid improvement')
        source96 = Path('logs/direct-rates-quality/bass/96000/upsampled.wav')
        destination96 = root / 'bass-96000'
        destination96.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(renderer), '--preset-compare', str(source96.resolve()), str(destination96.resolve())], check=True, stdout=subprocess.DEVNULL)
        sr96, blend96 = read_float_wave(destination96 / 'recording-bass-blend-preset.wav')
        ref96_rate, ref96 = read_float_wave(Path('logs/direct-rates-quality/bass/96000/recording-direct-low-auto120-mix50.wav'))
        if sr96 != 96000 or ref96_rate != sr96 or blend96.shape != ref96.shape or not np.isfinite(blend96).all() or np.max(np.abs(blend96-ref96)) > 1e-6 or np.max(np.abs(blend96)) >= 1:
            raise AssertionError('Bass Blend differs from its Direct reference at 96 kHz')
        print('bass Bass Blend 96 kHz matches Direct 50%; peak', round(float(np.max(np.abs(blend96))), 3))
        # Downsample the same 48 kHz fixture for a reproducible 44.1 kHz check.
        target = round(len(dry) * 44100 / rate)
        resampled = (np.fft.irfft(np.fft.rfft(dry, axis=0), n=target, axis=0) * target / len(dry)).astype('<f4')
        destination441 = root / 'bass-44100'
        destination441.mkdir(parents=True, exist_ok=True)
        raw, channels = resampled.tobytes(), resampled.shape[1]
        source441 = destination441 / 'input.wav'
        source441.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, channels, 44100, 44100 * channels * 4, channels * 4, 32, b'data', len(raw)) + raw)
        for command in ('--direct-default', '--preset-compare'):
            subprocess.run([str(renderer), command, str(source441.resolve()), str(destination441.resolve())], check=True, stdout=subprocess.DEVNULL)
        sr441, blend441 = read_float_wave(destination441 / 'recording-bass-blend-preset.wav')
        ref441_rate, ref441 = read_float_wave(destination441 / 'recording-direct-low-auto120-mix50.wav')
        if sr441 != 44100 or ref441_rate != sr441 or blend441.shape != ref441.shape or not np.isfinite(blend441).all() or np.max(np.abs(blend441-ref441)) > 1e-6 or np.max(np.abs(blend441)) >= 1:
            raise AssertionError('Bass Blend differs from its Direct reference at 44.1 kHz')
        print('bass Bass Blend 44.1 kHz matches Direct 50%; peak', round(float(np.max(np.abs(blend441))), 3))

# The same starting point remains predictable on non-bass inputs too.
for tag, source_root in (('pad', 'materials-0.84'), ('pluck', 'materials-0.84'), ('voice', 'external-fixtures-0.84'), ('drums', 'external-fixtures-0.84')):
    source = Path('Tests/fixtures') / source_root / tag / 'recording-original.wav'
    destination = root / f'bass-blend-{tag}'
    destination.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(renderer), '--preset-compare', str(source.resolve()), str(destination.resolve())], check=True, stdout=subprocess.DEVNULL)
    rate, actual = read_float_wave(destination / 'recording-bass-blend-preset.wav')
    ref_rate, reference = read_float_wave(Path('logs/direct-default-materials') / tag / 'recording-direct-low-auto120-mix50.wav')
    if (rate != ref_rate or actual.shape != reference.shape or not np.isfinite(actual).all()
            or not np.isfinite(reference).all() or np.max(np.abs(actual-reference)) > 1e-6
            or np.max(np.abs(actual)) >= 1):
        raise AssertionError(f'{tag}: Bass Blend differs from the Direct 50% reference or has an excessive peak')
    print(tag, 'Bass Blend matches Direct 50%; peak', round(float(np.max(np.abs(actual))), 3))
