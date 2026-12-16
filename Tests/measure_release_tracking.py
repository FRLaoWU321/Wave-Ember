"""Measure energy remaining in the previous band after repeated frequency switches."""
from pathlib import Path
import sys, subprocess, wave
import numpy as np
from measure_voice_transfer import read_float_wave

def run(renderer, dest):
    dest.mkdir(exist_ok=True, parents=True)
    sr = 48000
    n = 8640  # 180 ms: whole cycles at both frequencies
    tones = (400, 2400)
    t = np.arange(n) / sr
    env = np.minimum(1, np.minimum(t, n/sr-t)/.001)
    x = np.concatenate([.25*env*np.sin(2*np.pi*tones[i%2]*t) for i in range(32)])
    with wave.open(str(dest/'switches.wav'), 'wb') as w:
        w.setparams((1,2,sr,0,'NONE','not compressed'))
        w.writeframes(np.rint(x*32767).astype('<i2').tobytes())
    subprocess.run([renderer.resolve(), '--release-compare', (dest/'switches.wav').resolve(), dest.resolve()],check=True)
    results = []
    for name in ('recording-auto-vocoder','recording-auto-release15'):
        rate,y = read_float_wave(dest/(name+'.wav'))
        assert rate == sr and len(y) == len(x)
        levels = [[],[]]
        for i in range(2,32):
            old = (i-1)%2
            lo,hi = ((260,650),(1500,3300))[old]
            def power(ms):
                start = i*n+ms*48
                seg = y[start:start+960,0]
                hz = np.fft.rfftfreq(len(seg),1/sr)
                spec = np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2
                return spec[(hz>=lo)&(hz<=hi)].sum()
            levels[old].append(10*np.log10(max(power(50),1e-30)/max(power(-30),1e-30)))
        results.append(np.median(levels, axis=1))
        print(name, 'old-band dB (400, 2400 Hz):',results[-1])
    if not np.all(results[1] < results[0]-3):
        raise AssertionError('short release did not reduce both residuals by 3 dB')

if __name__ == '__main__':
    run(Path(sys.argv[1]), Path(sys.argv[2]))
