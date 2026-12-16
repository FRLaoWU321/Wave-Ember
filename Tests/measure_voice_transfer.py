"""Measure time-aligned speech-band motion independently of overall frame level."""
import argparse
import struct
from pathlib import Path
import numpy as np


def read_float_wave(path):
    raw = path.read_bytes()
    if raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError(f"not a RIFF WAVE file: {path}")
    fmt = None
    offset = 12
    while offset + 8 <= len(raw):
        tag, length = struct.unpack_from("<4sI", raw, offset)
        start = offset + 8
        if start + length > len(raw):
            raise ValueError("truncated WAV chunk")
        if tag == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", raw, start)
        if tag == b"data":
            if not fmt or fmt[0] != 3 or fmt[5] != 32:
                raise ValueError("expected JUCE float32 render")
            return fmt[2], np.frombuffer(raw, "<f4", length//4, start).reshape(-1, fmt[1])
        offset = start + length + length % 2
    raise ValueError("missing waveform")


def band_motion(samples, rate):
    size, hop = round(rate*.04), round(rate*.01)
    frames = np.lib.stride_tricks.sliding_window_view(samples, size, axis=0)[::hop]
    power = (abs(np.fft.rfft(frames*np.hanning(size), axis=-1))**2).mean(axis=1)
    hz = np.fft.rfftfreq(size, 1/rate)
    edges = (150, 300, 600, 1200, 2400, 4800, 8000)
    bands = np.stack([power[:, (hz>=lo)&(hz<hi)].sum(axis=1) for lo,hi in zip(edges,edges[1:])],axis=1)
    total = bands.sum(axis=1)
    return np.log10(np.maximum(bands / np.maximum(total[:,None],1e-20),1e-6)), total


def compare(root):
    sr, dry = read_float_wave(root/'recording-original.wav')
    x, energy = band_motion(dry,sr)
    active = energy > energy.max()*.001
    if active.sum()<30: raise ValueError("insufficient active speech")
    for name in ('recording-auto-vocoder','recording-auto-g3-vocoder'):
        rate, wet = read_float_wave(root/(name+'.wav'))
        if rate!=sr or len(wet)!=len(dry): raise ValueError("unmatched renders")
        y,_ = band_motion(wet,sr)
        def score(z):
            return np.array([np.corrcoef(x[active,b],z[active,b])[0,1] for b in range(x.shape[1])])
        aligned = score(y)
        shifted = [np.median(score(np.roll(y,round(len(y)*f),axis=0))) for f in (.25,.5,.75)]
        # Same input frames for all offsets, with no wrap at the recording boundary.
        subset=active.copy()
        subset[-10:]=False
        idx=np.flatnonzero(subset)
        if len(idx)<30: raise ValueError("insufficient frames for lag comparison")
        lag_scores=[np.median([np.corrcoef(x[idx,b],y[idx+lag,b])[0,1] for b in range(6)]) for lag in range(11)]
        best=int(np.argmax(lag_scores))
        print(f'{name}: output-offset sweep (10 ms steps) best={best*10} ms, median={lag_scores[best]:.3f}; descriptive, not plugin latency')
        print(f'{name}: active frames={active.sum()}, aligned band correlations={np.round(aligned,2)}, median={np.median(aligned):.3f}, shifted control median={np.median(shifted):.3f}')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    compare(parser.parse_args().directory)
