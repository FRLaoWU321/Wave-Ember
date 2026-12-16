"""Verify Wave Ember handoff fixtures without a DAW (48 kHz, stereo float WAV)."""
import argparse
import math
from pathlib import Path
import struct


def samples(path):
    data = path.read_bytes()
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError(f'{path}: expected RIFF/WAVE')
    offset = 12
    fmt = None
    while offset + 8 <= len(data):
        tag, size = struct.unpack_from('<4sI', data, offset)
        start = offset + 8
        if start + size > len(data):
            raise ValueError(f'{path}: truncated chunk')
        if tag == b'fmt ':
            fmt = struct.unpack_from('<HHIIHH', data, start)
        if tag == b'data':
            if not fmt or (fmt[0], fmt[1], fmt[2], fmt[5]) != (3, 2, 48000, 32):
                raise ValueError(f'{path}: expected stereo float32 at 48 kHz')
            if not size or size % 8:
                raise ValueError(f'{path}: incomplete stereo data')
            return [x for (x,) in struct.iter_unpack('<f', memoryview(data)[start:start+size])]
        offset = start + size + size % 2
    raise ValueError(f'{path}: no data')


def verify(root):
    for instrument in ('pad', 'pluck', 'bass'):
        for mode in ('transient', 'no-transient'):
            path = root / instrument
            x = samples(path / f'evolution-to-direct-{mode}.wav')
            y = samples(path / f'direct-reference-{mode}.wav')
            if len(x) != len(y):
                raise ValueError(f'{instrument}: unmatched lengths')
            start = 2 * ((len(x)//2)*3//4)
            rms = lambda values: math.sqrt(sum(v*v for v in values)/(len(x)-start))
            signal = rms(y[start:])
            error = rms(a-b for a,b in zip(x[start:], y[start:]))
            print(f'{instrument} {mode}: reference RMS={signal:.7g} difference RMS={error:.7g}')
            if not (signal > 1e-5 and error < 1e-5*signal):
                raise ValueError('Handoff did not settle to the audible Direct reference')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    verify(parser.parse_args().directory)
