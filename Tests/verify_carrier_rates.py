"""Compare the actual internal-carrier presets across resampled fixtures."""
from pathlib import Path
import struct
import subprocess
import sys
import numpy as np
from measure_voice_transfer import read_float_wave, band_motion

renderer=Path(sys.argv[1]).resolve()
for tag in ('voice','drums'):
    noise_levels=[]
    source=Path('Tests/fixtures/external-fixtures-0.84')/tag/'recording-original.wav'
    original_rate,original=read_float_wave(source)
    if original_rate!=44100:
        raise AssertionError(f'{tag}: expected 44.1 kHz fixture')
    for rate in (44100,48000,96000):
        folder=Path('logs/carrier-rates')/tag/str(rate)
        folder.mkdir(parents=True,exist_ok=True)
        if rate==original_rate:
            path=source
        else:
            target=round(len(original)*rate/original_rate)
            spectrum=np.fft.rfft(original,axis=0)
            if len(original)%2==0:
                spectrum[-1]*=.5
            audio=(np.fft.irfft(spectrum,n=target,axis=0)*(target/len(original))).astype('<f4')
            raw=audio.tobytes();channels=audio.shape[1]
            path=folder/'upsampled.wav'
            path.write_bytes(struct.pack('<4sI4s4sIHHIIHH4sI',b'RIFF',36+len(raw),b'WAVE',b'fmt ',16,3,channels,rate,rate*channels*4,channels*4,32,b'data',len(raw))+raw)
        subprocess.run([str(renderer),'--release-detectors',str(path.resolve()),str(folder.resolve())],check=True,stdout=subprocess.DEVNULL)
        sr,dry=read_float_wave(folder/'recording-original.wav')
        input_bands,input_energy=band_motion(dry,sr)
        active=input_energy>input_energy.max()*.001
        pairs=active[:-1]&active[1:]
        if sr!=rate or active.sum()<30 or pairs.sum()<20:
            raise AssertionError(f'{tag} {rate}: invalid or insufficient input')
        metrics=[]
        for name in ('recording-fast-carrier','recording-balanced-carrier'):
            output_rate,output=read_float_wave(folder/(name+'.wav'))
            if output_rate!=sr or output.shape!=dry.shape or not np.isfinite(output).all() or np.max(np.abs(output))>=1:
                raise AssertionError(f'{tag} {rate}: invalid {name} output')
            bands,energy=band_motion(output,sr)
            usable=[i for i in range(input_bands.shape[1]) if np.ptp(input_bands[active,i])>1e-8 and np.ptp(bands[active,i])>1e-8]
            correlation=float(np.median([np.corrcoef(input_bands[active,i],bands[active,i])[0,1] for i in usable])) if usable else np.nan
            motion=float(np.percentile(np.abs(np.diff(10*np.log10(np.maximum(energy,1e-25)))[pairs]),90))
            metrics.append((correlation,motion))
        fast,balanced=metrics
        print(f'{tag} {rate}: Fast corr/motion={fast[0]:.3f}/{fast[1]:.2f}; Balanced={balanced[0]:.3f}/{balanced[1]:.2f}')
        if not all(np.isfinite(v) for pair in metrics for v in pair) or balanced[0]<(.4 if tag=='voice' else .45) or balanced[1]>fast[1]+.2:
            raise AssertionError(f'{tag} {rate}: Balanced Carrier tracking or motion regressed')
        release_rate,release=read_float_wave(folder/'recording-auto-release20-peak.wav')
        if release_rate!=rate or release.shape!=dry.shape or not np.isfinite(release).all() or np.max(np.abs(release))>=1:
            raise AssertionError(f'{tag} {rate}: invalid 20ms release output')
        release_bands,release_energy=band_motion(release,sr)
        aligned_active=active[:-1]&active[1:]
        usable=[i for i in range(input_bands.shape[1]) if np.ptp(input_bands[:-1,i][aligned_active])>1e-8 and np.ptp(release_bands[1:,i][aligned_active])>1e-8]
        aligned_pairs=pairs[:-1]&pairs[1:]
        input_motion=np.diff(10*np.log10(np.maximum(input_energy,1e-25)))
        release_motion=np.diff(10*np.log10(np.maximum(release_energy,1e-25)))
        if aligned_active.sum()<20 or aligned_pairs.sum()<20 or not usable or np.ptp(input_motion[:-1][aligned_pairs])<1e-8 or np.ptp(release_motion[1:][aligned_pairs])<1e-8:
            raise AssertionError(f'{tag} {rate}: insufficient aligned 20ms release material')
        spectral=float(np.median([np.corrcoef(input_bands[:-1,i][aligned_active],release_bands[1:,i][aligned_active])[0,1] for i in usable]))
        motion=float(np.corrcoef(input_motion[:-1][aligned_pairs],release_motion[1:][aligned_pairs])[0,1])
        print(f'{tag} {rate}: 20ms aligned spectral/motion={spectral:.3f}/{motion:.3f}')
        if not np.isfinite(spectral) or not np.isfinite(motion) or spectral<(.60 if tag=='voice' else .56) or motion<(.50 if tag=='voice' else .70):
            raise AssertionError(f'{tag} {rate}: aligned 20ms release tracking regressed')
        chord_rate,chord=read_float_wave(folder/'recording-chord-carrier.wav')
        midpoint=len(chord)//2
        if chord_rate!=rate or chord.shape!=dry.shape or not np.isfinite(chord).all() or np.max(np.abs(chord))>=1 or midpoint+int(rate*.2)>=len(chord):
            raise AssertionError(f'{tag} {rate}: invalid Chord Carrier output')
        held=float(np.sqrt(np.mean(chord[int(rate*.1):midpoint]**2)))
        tail=float(np.sqrt(np.mean(chord[midpoint+int(rate*.2):]**2)))
        print(f'{tag} {rate}: Chord Carrier held/released RMS={held:.5f}/{tail:.7f}')
        if held<.001 or tail>1e-4:
            raise AssertionError(f'{tag} {rate}: Chord Carrier did not sound or release')
        noise_rate,noise=read_float_wave(folder/'recording-noise-veil.wav')
        if noise_rate!=rate or noise.shape!=dry.shape or not np.isfinite(noise).all() or np.max(np.abs(noise))>=1:
            raise AssertionError(f'{tag} {rate}: invalid Noise Veil output')
        noise_bands,_=band_motion(noise,sr)
        usable=[i for i in range(input_bands.shape[1]) if np.ptp(input_bands[active,i])>1e-8 and np.ptp(noise_bands[active,i])>1e-8]
        noise_corr=float(np.median([np.corrcoef(input_bands[active,i],noise_bands[active,i])[0,1] for i in usable])) if usable else np.nan
        noise_rms=float(np.sqrt(np.mean(noise*noise)))
        noise_levels.append(noise_rms)
        print(f'{tag} {rate}: Noise Veil tracking={noise_corr:.3f}, RMS={noise_rms:.5f}')
        if not np.isfinite(noise_corr) or noise_corr<.2 or noise_rms<.001:
            raise AssertionError(f'{tag} {rate}: Noise Veil tracking or level regressed')
    if max(noise_levels)/min(noise_levels)>1.25:
        raise AssertionError(f'{tag}: Noise Veil level changes excessively across sample rates: {noise_levels}')
