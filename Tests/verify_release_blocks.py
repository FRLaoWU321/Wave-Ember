"""Check fixed-parameter release rendering across host buffer sizes."""
import subprocess
import sys
from pathlib import Path

import numpy as np
from measure_voice_transfer import read_float_wave


def main(renderer: Path, destination: Path) -> None:
    fixtures = {
        'alternating': Path('logs/release-speed-regression/48000/30/input.wav'),
        'gaps': Path('logs/release-gaps-regression/48000/input.wav'),
        'voice': Path('Tests/fixtures/external-fixtures-0.84/voice/recording-original.wav'),
        'drums': Path('Tests/fixtures/external-fixtures-0.84/drums/recording-original.wav'),
    }
    for label, source in fixtures.items():
        root = destination / label
        for size in (16, 128, 1024):
            folder = root / str(size)
            folder.mkdir(parents=True, exist_ok=True)
            subprocess.run([str(renderer.resolve()), '--release-compare', str(source.resolve()),
                            str(folder.resolve()), str(size)], stdout=subprocess.DEVNULL, check=True)
        for name in ('recording-auto-vocoder', 'recording-auto-release15', 'recording-auto-release5'):
            rate, reference = read_float_wave(root / '128' / (name + '.wav'))
            reference_rms = float(np.sqrt(np.mean(reference ** 2)))
            if reference_rms < 1e-5:
                raise AssertionError(f'{label}/{name}: silent reference')
            for size in (16, 1024):
                actual_rate, audio = read_float_wave(root / str(size) / (name + '.wav'))
                if actual_rate != rate or audio.shape != reference.shape or not np.isfinite(audio).all():
                    raise AssertionError(f'{label}/{name}/{size}: invalid output')
                relative = float(np.sqrt(np.mean((audio - reference) ** 2))) / reference_rms
                print(label, name, size, 'relative RMS difference', relative, flush=True)
                if relative > 1e-5:
                    raise AssertionError(f'{label}/{name}/{size}: output changed with block size')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
