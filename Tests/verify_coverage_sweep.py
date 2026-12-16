"""Check Direct bank coverage across 80 Hz–12 kHz using stationary tones."""
from pathlib import Path
import csv
import math
import subprocess
import sys

renderer = Path(sys.argv[1]).resolve()
log = Path('logs/direct-coverage-width.csv')
with log.open('w', newline='') as output:
    subprocess.run([str(renderer), '--coverage-sweep'], stdout=output, check=True)
results = {}
with log.open(newline='') as source:
    for row in csv.reader(source):
        if len(row) != 3:
            raise AssertionError(f'invalid coverage row: {row}')
        variant, frequency, rms = int(row[0]), float(row[1]), float(row[2])
        if not math.isfinite(frequency) or not math.isfinite(rms):
            raise AssertionError('nonfinite coverage result')
        results.setdefault(variant, []).append((frequency, rms))
for variant in (1, 3, 4, 5, 6, 7):
    values = results.get(variant, [])
    if len(values) != 97:
        raise AssertionError(f'variant {variant}: expected 97 frequency points')
    lowest = min(values, key=lambda item: item[1])
    print(f'variant {variant}: minimum RMS={lowest[1]:.5f} at {lowest[0]:.0f} Hz')
    if variant == 3 and lowest[1] < .015:
        raise AssertionError('Even Coverage developed a deep tonal hole')
    if variant == 5 and lowest[1] < .035:
        raise AssertionError('Even Coverage at 1.5 bandwidth developed a deep tonal hole')
    if variant == 6 and lowest[1] < .06:
        raise AssertionError('high-band width map developed a deep tonal hole')
    if variant == 7 and lowest[1] < .035:
        raise AssertionError('gentle high-band width map developed a deep tonal hole')
for rate in (44100, 96000):
    path = Path(f'logs/air-sweep-{rate}.csv')
    with path.open('w', newline='') as output:
        subprocess.run([str(renderer), '--coverage-sweep-rate', str(rate)], stdout=output, check=True)
    by_variant = {3: [], 6: [], 7: []}
    with path.open(newline='') as source:
        for row in csv.reader(source):
            if len(row) != 3:
                raise AssertionError(f'invalid coverage row: {row}')
            variant, frequency, rms = int(row[0]), float(row[1]), float(row[2])
            if variant not in by_variant or not math.isfinite(frequency) or not math.isfinite(rms):
                raise AssertionError('invalid rate-specific coverage result')
            by_variant[variant].append((frequency, rms))
    if any(len(values) != 97 for values in by_variant.values()):
        raise AssertionError(f'{rate}: expected 97 frequency points per variant')
    lowest = min(by_variant[6], key=lambda item: item[1])
    print(f'{rate} Hz high-band map: minimum RMS={lowest[1]:.5f} at {lowest[0]:.0f} Hz')
    if lowest[1] < .055:
        raise AssertionError(f'{rate}: high-band map developed a deep tonal hole')
    gentle_lowest = min(by_variant[7], key=lambda item: item[1])
    print(f'{rate} Hz gentle high-band map: minimum RMS={gentle_lowest[1]:.5f} at {gentle_lowest[0]:.0f} Hz')
    if gentle_lowest[1] < .03:
        raise AssertionError(f'{rate}: gentle high-band map developed a deep tonal hole')
