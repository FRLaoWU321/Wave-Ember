from pathlib import Path
import sys,subprocess
import numpy as np
sys.path.insert(0,'Tests')
from measure_voice_transfer import read_float_wave, band_motion
for tag,folder in [('voice','0.84/voice'),('voice2','0.82/voice2'),('drums','0.84/drums')]:
    root=Path('logs/release-materials')/tag
    root.mkdir(parents=True,exist_ok=True)
    src=Path('Tests/fixtures/external-fixtures-'+folder+'/recording-original.wav')
    subprocess.run([str(Path('build/ProcessorTests_artefacts/Release/ProcessorTests.exe').resolve()),'--release-detectors',str(src.resolve()),str(root.resolve())],check=True,stdout=subprocess.DEVNULL)
    sr,x=read_float_wave(root/'recording-original.wav')
    b,e=band_motion(x,sr)
    active=e>e.max()*.001
    pair=active[:-1]&active[1:]
    input_motion=np.diff(10*np.log10(np.maximum(e,1e-25)))
    preset_metrics={}
    release_metrics={}
    for name in ('recording-auto-vocoder','recording-auto-release15','recording-auto-release15-peak','recording-auto-release20-peak','recording-auto-release30','recording-auto-release30-peak','recording-fast-carrier','recording-balanced-carrier','recording-noise-veil'):
        rate,y=read_float_wave(root/(name+'.wav'))
        assert rate==sr and y.shape==x.shape and np.isfinite(y).all()
        c,f=band_motion(y,sr)
        db=10*np.log10(np.maximum(f,1e-25))
        usable=[i for i in range(6) if np.ptp(b[active,i])>1e-8 and np.ptp(c[active,i])>1e-8]
        corr=np.median([np.corrcoef(b[active,i],c[active,i])[0,1] for i in usable]) if usable else np.nan
        delta=np.percentile(np.abs(np.diff(db)[pair]),90)
        print(tag,name,'active',active.sum(),'bands',len(usable),'corr',round(corr,3),'p90-delta-dB/10ms',round(delta,2))
        if name in ('recording-auto-release15-peak','recording-auto-release20-peak','recording-auto-release30-peak'):
            if not np.isfinite(corr) or not np.isfinite(delta):
                raise AssertionError(f'{tag}: invalid release comparison')
            release_metrics[name]=(corr,delta)
        if name=='recording-auto-release20-peak':
            output_motion=np.diff(db)
            if pair.sum()<20 or np.ptp(input_motion[pair])<1e-8 or np.ptp(output_motion[pair])<1e-8:
                raise AssertionError(f'{tag}: insufficient level movement for release comparison')
            motion_correlation=float(np.corrcoef(input_motion[pair],output_motion[pair])[0,1])
            residual=float(np.percentile(np.abs(output_motion[pair]-input_motion[pair]),90))
            print(tag,'20ms level-motion correlation',round(motion_correlation,3),'residual p90 dB/10ms',round(residual,2))
            limits={'voice':(.28,6.0),'voice2':(.30,1.3),'drums':(.25,6.5)}
            minimum,maximum=limits[tag]
            if not np.isfinite(motion_correlation) or not np.isfinite(residual) or motion_correlation<minimum or residual>maximum:
                raise AssertionError(f'{tag}: short release no longer follows source level changes')
            # One 10 ms frame of alignment measures envelope following rather
            # than reporting plugin latency; require active frames on both sides.
            aligned=pair[:-1]&pair[1:]
            if aligned.sum()<20 or np.ptp(input_motion[:-1][aligned])<1e-8 or np.ptp(output_motion[1:][aligned])<1e-8:
                raise AssertionError(f'{tag}: insufficient aligned level movement')
            aligned_correlation=float(np.corrcoef(input_motion[:-1][aligned],output_motion[1:][aligned])[0,1])
            print(tag,'20ms level-motion correlation at 10ms alignment',round(aligned_correlation,3))
            if not np.isfinite(aligned_correlation) or aligned_correlation < {'voice':.50,'voice2':.55,'drums':.70}[tag]:
                raise AssertionError(f'{tag}: aligned short-release level following regressed')
            spectral_active=active[:-1]&active[1:]
            aligned_bands=[i for i in range(b.shape[1]) if np.ptp(b[:-1,i][spectral_active])>1e-8 and np.ptp(c[1:,i][spectral_active])>1e-8]
            if spectral_active.sum()<20 or not aligned_bands:
                raise AssertionError(f'{tag}: insufficient aligned spectral movement')
            aligned_spectral=float(np.median([np.corrcoef(b[:-1,i][spectral_active],c[1:,i][spectral_active])[0,1] for i in aligned_bands]))
            print(tag,'20ms spectral correlation at 10ms alignment',round(aligned_spectral,3))
            if not np.isfinite(aligned_spectral) or aligned_spectral < {'voice':.60,'voice2':.65,'drums':.56}[tag]:
                raise AssertionError(f'{tag}: aligned short-release spectral following regressed')
        if name in ('recording-fast-carrier','recording-balanced-carrier'):
            peak=float(np.max(np.abs(y)))
            if not np.isfinite(corr) or not np.isfinite(delta) or not np.isfinite(peak) or peak>=1:
                raise AssertionError(f'{tag}: invalid carrier preset render')
            preset_metrics[name]=(corr,delta)
        if name=='recording-noise-veil':
            peak=float(np.max(np.abs(y)))
            rms=float(np.sqrt(np.mean(y*y)))
            if not np.isfinite(corr) or corr<.2 or not np.isfinite(peak) or peak>=1 or rms<.001:
                raise AssertionError(f'{tag}: Noise Veil output or spectral tracking regressed')
        if name=='recording-auto-release15':
            limits={'voice':(3.55,0.46),'voice2':(0.75,0.42),'drums':(2.85,0.48)}
            max_delta,min_corr=limits[tag]
            if not (np.isfinite(corr) and corr>=min_corr and delta<=max_delta):
                raise AssertionError(f'{tag}: short release balance regressed: corr={corr:.3f}, delta={delta:.3f}')
        if name=='recording-auto-release15-peak':
            limits={'voice':(4.4,0.56),'voice2':(1.2,0.53),'drums':(4.0,0.51)}
            max_delta,min_corr=limits[tag]
            if not (np.isfinite(corr) and corr>=min_corr and delta<=max_delta):
                raise AssertionError(f'{tag}: Peak short release regressed: corr={corr:.3f}, delta={delta:.3f}')
    short=release_metrics['recording-auto-release15-peak']
    middle=release_metrics['recording-auto-release20-peak']
    long=release_metrics['recording-auto-release30-peak']
    if middle[0]<long[0]-.05 or middle[1]>short[1]+.15:
        raise AssertionError(f'{tag}: 20ms release tracking or movement regressed')
    fast_corr,fast_delta=preset_metrics['recording-fast-carrier']
    balanced_corr,balanced_delta=preset_metrics['recording-balanced-carrier']
    if balanced_corr < {'voice':.43,'voice2':.58,'drums':.48}[tag] or balanced_delta > fast_delta + .15:
        raise AssertionError(f'{tag}: Balanced Carrier tracking or movement regressed')
    chord_rate,chord=read_float_wave(root/'recording-chord-carrier.wav')
    midpoint=len(chord)//2
    if chord_rate!=sr or chord.shape!=x.shape or not np.isfinite(chord).all() or np.max(np.abs(chord))>=1 or midpoint+int(sr*.2)>=len(chord):
        raise AssertionError(f'{tag}: invalid Chord Carrier render')
    held=float(np.sqrt(np.mean(chord[int(sr*.1):midpoint]**2)))
    tail=float(np.sqrt(np.mean(chord[midpoint+int(sr*.2):]**2)))
    print(tag,'Chord Carrier held RMS',round(held,5),'released RMS',round(tail,7))
    if held<.001 or tail>1e-4:
        raise AssertionError(f'{tag}: Chord Carrier did not sound or release')

