"""Exercise LOW AUTO with a quiet noise floor before a bass note."""
from pathlib import Path
import re
import struct
import subprocess
import sys
import numpy as np


def main(renderer, output):
    rate = 48000
    for level in (1e-4, 1e-3):
        rng = np.random.default_rng(20)
        audio = (rng.standard_normal((rate * 4, 2)) * level).astype('<f4')
        time = np.arange(rate) / rate
        audio[2 * rate:3 * rate] += (.2 * np.sin(2 * np.pi * 110 * time))[:, None].astype('<f4')
        folder = output / str(level)
        folder.mkdir(parents=True, exist_ok=True)
        raw = audio.tobytes()
        source = folder / 'input.wav'
        source.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(raw), b'WAVE', b'fmt ', 16, 3, 2, rate, rate * 8, 8, 32, b'data', len(raw)) + raw)
        result = subprocess.run([str(renderer.resolve()), '--direct-default', str(source.resolve()), str(folder.resolve())], check=True, capture_output=True, text=True)
        states = [(float(t), int(s)) for t, s in re.findall(r'LOW AUTO mode=80 seconds=([0-9.]+) status=(\d+)', result.stdout)]
        print('noise level', level, 'LOW AUTO transitions', states)
        if not states or any(state == 2 for time, state in states if time < 2):
            raise AssertionError('noise floor caused an inverted decision before the note')
        note_states = [state for time, state in states if time <= 2.2]
        if not note_states or note_states[-1] != 1:
            raise AssertionError('LOW AUTO did not settle to normal after the bass note')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
