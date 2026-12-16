"""Exercise an actual Wave Ember processor build with six equal-RMS modulator tones."""
import argparse
import csv
from pathlib import Path
import subprocess
import wave

import numpy as np
from measure_voice_transfer import read_float_wave


def verify(renderer, directory):
    directory.mkdir(parents=True, exist_ok=True)
    sr = 48000
    tones = np.array([250, 400, 850, 1600, 3200, 6000])
    edges = np.r_[120, np.sqrt(tones[:-1]*tones[1:]), 9000]
    t = np.arange(sr//2)/sr
    env = np.sin(np.pi/2*np.minimum(1, np.minimum(t, .5-t)/.005))**2
    x = np.concatenate([.25*env*np.sin(2*np.pi*f*t) for f in np.tile(tones, 2)])
    probe = directory/'probe.wav'
    with wave.open(str(probe),'wb') as out:
        out.setparams((1,2,sr,0,'NONE','not compressed'))
        out.writeframes(np.rint(x*32767).astype('<i2').tobytes())
    subprocess.run([str(renderer.resolve()), '--detail-compare', str(probe.resolve()),
                    str((directory/'renders').resolve())],check=True)
    failures = []
    with (directory/'band-selectivity.csv').open('w', newline='') as out:
        writer = csv.writer(out)
        writer.writerow(['carrier','input_hz','largest_output_band_hz','target_power_fraction','rms'])
        for name in ('recording-auto-vocoder','recording-auto-g3-vocoder'):
            rate,y = read_float_wave(directory/'renders'/(name+'.wav'))
            if rate != sr or len(y) != len(x):
                raise ValueError('renderer changed sample rate or duration')
            for i,f in enumerate(tones):
                seg=y[int(sr*(3+i*.5+.2)):int(sr*(3+i*.5+.45)),0]
                hz=np.fft.rfftfreq(len(seg),1/sr)
                power=abs(np.fft.rfft(seg*np.hanning(len(seg))))**2
                bands=np.array([power[(hz>=a)&(hz<b)].sum() for a,b in zip(edges,edges[1:])])
                share=bands[i]/max(bands.sum(),1e-30)
                dominant=tones[bands.argmax()]
                rms=np.sqrt(np.mean(seg**2))
                writer.writerow([name,f,dominant,round(share,4),round(rms,6)])
                if not (dominant==f and share>.75 and rms>.001):
                    failures.append(f'{name}: {f} Hz, share={share:.3f}, rms={rms:.5f}')
    if failures:
        raise ValueError('; '.join(failures))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renderer',type=Path)
    parser.add_argument('directory',type=Path)
    args=parser.parse_args()
    verify(args.renderer,args.directory)
