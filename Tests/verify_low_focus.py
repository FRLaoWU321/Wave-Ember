"""Compare LOW AUTO modes after a dry-to-wet handoff on local test fixtures."""
import subprocess
import sys
from pathlib import Path
import numpy as np
from measure_voice_transfer import read_float_wave
from measure_loudness_tracking import rms_frames


def band_levels(samples, rate, switch, lo, hi):
    size, hop = round(.04 * rate), round(.01 * rate)
    spectrum = np.fft.rfftfreq(size, 1 / rate)
    windows = np.lib.stride_tricks.sliding_window_view(samples, size, axis=0)[::hop]
    energy = np.sum(np.abs(np.fft.rfft(windows * np.hanning(size), axis=-1))[:, :, (spectrum >= lo) & (spectrum < hi)] ** 2, axis=(1, 2))
    active = (np.arange(len(energy)) * hop >= switch + .05 * rate) & (np.arange(len(energy)) * hop < switch + .3 * rate)
    return energy, active


def main(exe, root):
    for tag, folder in [('bass', 'materials-0.84'), ('voice', 'external-fixtures-0.84'), ('drums', 'external-fixtures-0.84')]:
        source = Path('Tests/fixtures') / folder / tag / 'recording-original.wav'
        sr, original = read_float_wave(source)
        switch = int(sr * .8 / 128) * 128
        for handoff in ('switch-from-dry.wav', 'switch-from-half.wav'):
          for bus in ("mono", "stereo"):
              for cutoff in (40, 120, 300):
                  output = {}
                  for mode in ('classic', 'focus'):
                      dest = root / tag / handoff / bus / str(cutoff) / mode
                      dest.mkdir(parents=True, exist_ok=True)
                      args = [str(exe.resolve()), '--mix-handoff-material', str(source.resolve()), str(dest.resolve()), str(cutoff), bus]
                      if mode == 'focus':
                          args.append('focus')
                      subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
                      rate, audio = read_float_wave(dest / handoff)
                      if rate != sr or audio.shape != original.shape or not np.isfinite(audio).all() or np.max(np.abs(audio)) > 4:
                          raise AssertionError(f'{tag} {mode}: invalid audio')
                      output[mode] = audio
                  if cutoff == 120 and bus == "stereo":
                      reference_level = rms_frames(original, sr)
                      active = reference_level > reference_level.max() * .03
                      pairs = active[:-1] & active[1:]
                      movements = {}
                      for mode, audio in output.items():
                          level = rms_frames(audio, sr)
                          residual = 20 * np.log10(np.maximum(level, 1e-7) / np.maximum(reference_level, 1e-7))
                          movements[mode] = float(np.percentile(np.abs(np.diff(residual)[pairs]), 90))
                      print(f'{tag} dynamics p90: classic {movements["classic"]:.2f}, focus {movements["focus"]:.2f} dB/10ms')
                      if movements['focus'] > movements['classic'] + .6:
                          raise AssertionError(f'{tag}: focus caused excess short-term level movement')
                      if np.max(np.abs(output['focus'])) > max(1.0, float(np.max(np.abs(output['classic']))) * 1.3):
                          raise AssertionError(f'{tag}: focus peak rose excessively')
                  if tag == "drums" and bus == "stereo" and cutoff == 120 and original.shape[1] == 2:
                      size, hop = round(.08*sr), round(.02*sr)
                      freqs = np.fft.rfftfreq(size, 1/sr)
                      def channel_energy(audio):
                          frames = np.lib.stride_tricks.sliding_window_view(audio, size, axis=0)[::hop]
                          return np.sum(abs(np.fft.rfft(frames*np.hanning(size), axis=-1))[:, :, (freqs>=40)&(freqs<180)]**2, axis=-1)
                      dry_channels = channel_energy(original)
                      for mode, audio in output.items():
                          wet_channels = channel_energy(audio)
                          valid = (dry_channels.min(axis=1)>dry_channels.max()*.0001)&(wet_channels.min(axis=1)>wet_channels.max()*.00001)
                          if valid.sum()<10: raise AssertionError("insufficient stereo low-frequency windows")
                          balance = lambda x: 10*np.log10(np.maximum(x[:,0],1e-20)/np.maximum(x[:,1],1e-20))
                          shift = float(np.percentile(abs(balance(wet_channels)[valid]-balance(dry_channels)[valid]),90))
                          print(f"{tag} {handoff} {mode} low stereo shift p90 {shift:.2f} dB")
                          if not np.isfinite(shift) or shift>2.0: raise AssertionError("low-frequency stereo balance regressed")
                  for lo, hi in ((40, 180), (180, 300)):
                      reference = np.repeat(original[:, :1], original.shape[1], axis=1) if bus == "mono" else original
                      ref, active = band_levels(reference, sr, switch, lo, hi)
                      active &= ref > ref.max() * .001
                      if np.count_nonzero(active) < 5:
                          raise AssertionError(f'{tag}: insufficient active windows')
                      values = {}
                      for mode, audio in output.items():
                          power, _ = band_levels(audio, sr, switch, lo, hi)
                          values[mode] = float(np.percentile(10 * np.log10(np.maximum(power[active], 1e-20) / np.maximum(ref[active], 1e-20)), 10))
                      delta = values['focus'] - values['classic']
                      print(f'{tag} {bus} cutoff {cutoff} {lo}-{hi} Hz p10: classic {values["classic"]:.2f} dB, focus {values["focus"]:.2f} dB, change {delta:+.2f} dB')
                      if tag == 'bass' and cutoff == 120 and lo == 40 and delta < 1.0:
                          raise AssertionError('focus no longer improves bass handoff low-frequency level')
                      if delta < -1.0:
                          raise AssertionError(f'{tag}: focus substantially weakened a measured band')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
