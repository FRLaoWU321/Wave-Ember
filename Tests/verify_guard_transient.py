"""Exercise guarded and unguarded Direct through the full processor."""
from pathlib import Path
import subprocess
import sys
import wave
import numpy as np
from measure_voice_transfer import read_float_wave

renderer = Path(sys.argv[1]).resolve()
folder = Path(sys.argv[2]).resolve()
folder.mkdir(parents=True, exist_ok=True)
rate = 48000
samples = np.zeros(rate * 2, dtype=np.int16)
time = np.arange(round(rate * .1)) / rate
samples[rate:rate + len(time)] = (.8 * 32767 * np.cos(2 * np.pi * 220 * time)).astype(np.int16)
source = folder / 'guard-transient-input.wav'
with wave.open(str(source), 'wb') as file:
    file.setnchannels(1)
    file.setsampwidth(2)
    file.setframerate(rate)
    file.writeframes(samples.astype('<i2').tobytes())
subprocess.run([str(renderer), '--direct-default', str(source), str(folder)], check=True, stdout=subprocess.DEVNULL)
plain_rate, plain = read_float_wave(folder / 'recording-direct-dynamics-on.wav')
guard_rate, guard = read_float_wave(folder / 'recording-direct-dynamics-guard.wav')
if plain_rate != rate or guard_rate != rate or plain.shape != guard.shape or not np.isfinite(plain).all() or not np.isfinite(guard).all():
    raise AssertionError('invalid Direct guard renders')
first = slice(rate, rate + round(rate * .01))
plain_peak, guard_peak = (float(np.max(np.abs(x[first]))) for x in (plain, guard))
print(f'Direct transient first 10ms peak: unguarded={plain_peak:.4f}, guarded={guard_peak:.4f}')
if plain_peak < .05 or guard_peak >= .8 * plain_peak:
    raise AssertionError('Direct guard does not reduce the tested sudden onset')

# A quiet signal followed by a short pause is a different state from a long
# silence: the linked normaliser has already accumulated gain.
samples.fill(0)
quiet = np.arange(round(rate * .5)) / rate
samples[rate:rate + len(quiet)] = (.01 * 32767 * np.sin(2 * np.pi * 110 * quiet)).astype(np.int16)
start = rate + len(quiet) + round(rate * .01)
samples[start:start + len(time)] = (.8 * 32767 * np.cos(2 * np.pi * 220 * time)).astype(np.int16)
with wave.open(str(source), 'wb') as file:
    file.setnchannels(1)
    file.setsampwidth(2)
    file.setframerate(rate)
    file.writeframes(samples.astype('<i2').tobytes())
subprocess.run([str(renderer), '--direct-default', str(source), str(folder)], check=True, stdout=subprocess.DEVNULL)
_, plain = read_float_wave(folder / 'recording-direct-dynamics-on.wav')
_, guard = read_float_wave(folder / 'recording-direct-dynamics-guard.wav')
first = slice(start, start + round(rate * .01))
plain_peak, guard_peak = (float(np.max(np.abs(x[first]))) for x in (plain, guard))
print(f'Direct short-gap first 10ms peak: unguarded={plain_peak:.4f}, guarded={guard_peak:.4f}')
if not np.isfinite(plain_peak) or not np.isfinite(guard_peak) or plain_peak < .05 or guard_peak >= .8 * plain_peak:
    raise AssertionError('Direct guard does not reduce the tested short-gap onset')

# A nonzero noise floor must not leave stale gain on the next strong onset.
samples = (.0001 * 32767 * np.sin(2 * np.pi * 117 * np.arange(rate * 2) / rate)).astype(np.int16)
samples[rate:rate + len(time)] = (.8 * 32767 * np.cos(2 * np.pi * 220 * time)).astype(np.int16)
with wave.open(str(source), 'wb') as file:
    file.setnchannels(1)
    file.setsampwidth(2)
    file.setframerate(rate)
    file.writeframes(samples.astype('<i2').tobytes())
subprocess.run([str(renderer), '--direct-default', str(source), str(folder)], check=True, stdout=subprocess.DEVNULL)
_, plain = read_float_wave(folder / 'recording-direct-dynamics-on.wav')
_, guard = read_float_wave(folder / 'recording-direct-dynamics-guard.wav')
plain_peak, guard_peak = (float(np.max(np.abs(x[rate:rate + round(rate * .01)]))) for x in (plain, guard))
print(f'Direct noise-floor onset first 10ms peak: unguarded={plain_peak:.4f}, guarded={guard_peak:.4f}')
if not np.isfinite(plain_peak) or not np.isfinite(guard_peak) or plain_peak < .05 or guard_peak >= .8 * plain_peak:
    raise AssertionError('Direct guard does not reduce onset after a nonzero noise floor')

# A gradual Pad-like fade-in should not be held down by the onset protection.
clock = np.arange(rate * 2) / rate
envelope = np.clip((clock - 1) / .2, 0, 1)
samples = (32767 * (.0001 * np.sin(2 * np.pi * 117 * clock)
                    + .3 * envelope * np.sin(2 * np.pi * 110 * clock))).astype(np.int16)
with wave.open(str(source), 'wb') as file:
    file.setnchannels(1)
    file.setsampwidth(2)
    file.setframerate(rate)
    file.writeframes(samples.astype('<i2').tobytes())
subprocess.run([str(renderer), '--direct-default', str(source), str(folder)], check=True, stdout=subprocess.DEVNULL)
_, plain = read_float_wave(folder / 'recording-direct-dynamics-on.wav')
_, guard = read_float_wave(folder / 'recording-direct-dynamics-guard.wav')
differences = []
for start in np.arange(1.02, 1.31, .02):
    window = slice(round(start * rate), round((start + .02) * rate))
    plain_rms, guard_rms = (float(np.sqrt(np.mean(x[window] ** 2))) for x in (plain, guard))
    if plain_rms < 1e-7 or not np.isfinite(guard_rms):
        raise AssertionError('invalid gradual-onset render')
    differences.append(20 * np.log10(max(guard_rms, 1e-9) / plain_rms))
print('Direct gradual onset maximum GUARD level change', round(float(np.max(np.abs(differences))), 3), 'dB')
if np.max(np.abs(differences)) > .5:
    raise AssertionError('GUARD excessively changes a gradual onset')
