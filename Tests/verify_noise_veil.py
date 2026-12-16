"""Verify that the Noise Veil preset is modulated and does not leak at rest."""
from pathlib import Path
import subprocess
import sys
import wave
import numpy as np
from measure_voice_transfer import read_float_wave

renderer=Path(sys.argv[1]).resolve()
folder=Path(sys.argv[2]).resolve()
folder.mkdir(parents=True,exist_ok=True)
rate=48000
samples=np.zeros(rate*3,dtype=np.int16)
time=np.arange(rate//2)/rate
samples[rate:rate+len(time)]=(.2*32767*np.sin(2*np.pi*220*time)).astype(np.int16)
source=folder/'noise-veil-input.wav'
with wave.open(str(source),'wb') as file:
    file.setnchannels(1);file.setsampwidth(2);file.setframerate(rate)
    file.writeframes(samples.astype('<i2').tobytes())
subprocess.run([str(renderer),'--release-detectors',str(source),str(folder)],check=True,stdout=subprocess.DEVNULL)
sr,output=read_float_wave(folder/'recording-noise-veil.wav')
if sr!=rate or len(output)!=len(samples) or not np.isfinite(output).all():
    raise AssertionError('Noise Veil invalid output')
before=float(np.max(np.abs(output[:rate])))
active=float(np.sqrt(np.mean(output[rate:rate+len(time)]**2)))
tail=float(np.max(np.abs(output[int(rate*2.5):])))
peak=float(np.max(np.abs(output)))
print(f'Noise Veil pre={before:.8f} active RMS={active:.5f} tail={tail:.8f} peak={peak:.4f}')
if before>1e-6 or active<.005 or tail>1e-5 or peak>=1:
    raise AssertionError('Noise Veil leaked at rest, failed to sound, or exceeded peak limit')
