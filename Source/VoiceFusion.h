#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include "CarrierShaper.h"

// Standalone, single-thread-owned DSP. Call prepare before processing, then call
// process once per sample per active channel (0 or 1), in interleaved order:
// channel 0 followed by channel 1 for each stereo frame. Planar order is unsupported. MIDI events and settings changes must
// be delivered by the same thread, at the intended sample boundaries.
//
// Vocode: blend 0 = carrier, 1 = multiband vocoder.
// Fusion: blend 0 = forward vocoder (input envelopes shape carrier bands);
// blend 1 = reverse transfer (carrier envelopes shape input bands).
// Color 0 is neutral; increasing it adds a progressively brighter band tilt.
// MIDI supports eight simultaneous voices with a 5 ms attack and 15 ms release
// (one-pole time constants). After release it reaches exact silence. An absent
// sidechain produces silence immediately. Saw/square use polyBLEP correction.
class VoiceFusion
{
public:
    struct Settings
    {
        enum class Source { InternalAuto, InternalMidi, Sidechain, Input };
        enum class Mode { Vocode, Fusion };
        enum class Waveform { Saw, Square, Sine, Noise, Triangle, SoftSaw, SoftSquare, Organ, Pulse25, Fifth };
        Source source = Source::InternalAuto;
        Mode mode = Mode::Vocode;
        Waveform waveform = Waveform::Saw;
        float blend = 1.0f;
        float color = 0.0f;
        bool sidechainPresent = false;
        bool stereoOutput = false;
        float stereoLink = 0.0f;
        float soloPosition = 0.5f;
        float carrierDrive=0,carrierFold=0,carrierCrush=0,carrierRate=0,carrierRing=0,carrierRingHz=80;
        int bandCount = 24;
        float bandwidth = 1.0f;
        bool adaptiveSparseOverlap = false;
        bool evenCoverage = false;
        float analysisBandwidth = 1.0f;
        float attackMs = 5.0f, releaseMs = 80.0f, holdMs = 0.0f;
        std::array<float,12> evolutionGain {}, mappingShift {}, bandEqDb {}, bandGateDb {}, bandBalance {};
        std::array<float,12> attackScale=ones(), releaseScale=ones(), holdScale=ones(), bandWidth=ones(), bandShift{}, bandSaturation{};
        static std::array<float,12> ones() noexcept { std::array<float,12> a{}; a.fill(1); return a; }
        bool useEvolution = false;
        bool freeze = false;
        // With hostSync, channel 0 configures only on the processor's control tick.
        bool hostSync = false, controlTick = false;
        bool rmsDetection = false;
        int filterStages = 2;
        float formantSemitones = 0.0f, noiseMix = 0.0f;
        float noiseRateComp = 0.0f;
        float synthesisSemitones = 0.0f;
        float modPass = 0.0f, modHighpass = 4000.0f, gateDb = -90.0f;
        float carrierPass=0, carrierPassLP=0, passContourDepth=0, noiseCutoff=2500; int passContour=0, noiseContour=0;
        int evolutionPoints=6;
        int carrierOctave=0; float carrierFine=0, carrierGainDb=0, carrierHP=0, carrierLP=0, carrierPhase=0;
        bool unison=false; float detune=10, unisonBlend=0.5f, stereoSpread=0.5f, subLevel=0; int subOctaves=1;
        float voiceAttackMs=5, voiceDecayMs=100, voiceSustain=1, voiceReleaseMs=15, velocitySensitivity=1; int bendRange=2;
        bool sustainPedal=false, sostenutoPedal=false; float softDepth=0, wheelToUnison=0, pressureDepth=0, bendSlewMs=5;
        int autoMidiNote = 48; // Clamped to [24, 84].
    };

    VoiceFusion() { prepare(48000.0); }

    static float nominalOverlap(int count,int detail) noexcept
    {
        count=std::clamp(count,8,bands);
        if(detail>=3)return 2.0f;
        if(detail==2 && count<24)return std::min(2.0f,24.0f/float(count));
        return 1.0f;
    }

    void prepare(double rate) noexcept
    {
        sampleRate = (std::isfinite(rate) && rate >= 8000.0 && rate <= 384000.0)
                       ? rate : 48000.0;
        noiseRateReference=float(std::sqrt(sampleRate/48000.0));
        constexpr double pi = 3.14159265358979323846;
        // Log-spaced bands; upper edge is kept safely below Nyquist.
        for (int i = 0; i < bands; ++i)
        {
            const double freq = std::min(100.0 * std::pow(60.0, double(i) / (bands - 1)),
                                         sampleRate * 0.42);
            const double w = 2.0 * pi * freq / sampleRate;
            const double alpha = std::sin(w) / (2.0 * 1.2);
            const double inv = 1.0 / (1.0 + alpha);
            coeff[i] = {float(alpha * inv), float(-alpha * inv),
                        float(-2.0 * std::cos(w) * inv), float((1.0 - alpha) * inv)};
        }
        attack = float(1.0 - std::exp(-1.0 / (0.005 * sampleRate)));
        release = float(1.0 - std::exp(-1.0 / (0.060 * sampleRate)));
        midiAttack = float(1.0 - std::exp(-1.0 / (0.005 * sampleRate)));
        midiRelease = float(1.0 - std::exp(-1.0 / (0.015 * sampleRate)));
        rmsCoefficient=float(1.0-std::exp(-1.0/(0.01*sampleRate)));
        // Prompt spectral handoffs with less 10 ms level movement than the
        // previous 3 ms attack on the measured voice fixtures.
        rmsFastCoefficient=float(1.0-std::exp(-1.0/(0.0025*sampleRate)));
        shortReleaseCoefficient=float(1.0-std::exp(-1.0/(0.040*sampleRate)));
        rmsFastHoldThreshold=float(1.0-std::exp(-1.0/(0.020*sampleRate)));
        noiseCoefficient=float(1.0-std::exp(-6.283185307179586*2500/sampleRate));
        contourFilterCoefficient=float(1.0-std::exp(-6.283185307179586*std::min(4000.0,sampleRate*0.45)/sampleRate));
        contourAttack=float(1.0-std::exp(-1.0/(0.005*sampleRate))); contourRelease=float(1.0-std::exp(-1.0/(0.080*sampleRate)));
        reset();
    }

    void reset() noexcept
    {
        configuredCount=-1; configuredWidth=-1; configuredDetectorWidth=-1; coverageGain=1; configuredHighpass=-1; configuredAnalysis=-1; configuredNoiseCutoff=-1; passFrame=0; widthScaleSmooth=unitWidth(); controlFrame=0; mappingSmooth.fill(0); synthesisShiftSmooth=0;
        processedChannels=1; layoutChannels=0;
        channels = {};
        for (auto& c : channels) c.rng = 0x12345678u;

        midiChannels = {};
        voices={}; activeNoteCounts={}; voiceCounter=0;
        inactiveReleaseMs=-1;
        carrierShaper.prepare(sampleRate);
    }

    // The new right channel begins with the history of the mono signal.
    // Ordinary stereo rendering remains independent after this one-time copy.
    void setLayoutChannels(int count) noexcept {
        const int next=count>1 ? 2 : 1;
        if(layoutChannels==1 && next==2) {
            channels[1]=channels[0];previousChannels[1]=previousChannels[0];
            carrierShaper.copyMonoToRight();
        }
        layoutChannels=next;
    }

    void noteOn(int note,float velocity) noexcept { noteOn(1,note,velocity); }
    void noteOn(int channel,int note,float velocity) noexcept
    {
        if(channel<1 || channel>16 || note<0 || note>127) return;
        if(!std::isfinite(velocity) || velocity<=0) { noteOff(channel,note); return; }
        auto& count=activeNoteCounts[size_t(channel-1)][size_t(note)];
        if(count<std::numeric_limits<std::uint32_t>::max())++count;
        int selected=-1;
        for(int i=0;i<8;++i) if(voices[size_t(i)].channel==channel && voices[size_t(i)].note==note && voices[size_t(i)].down) {selected=i;break;}
        if(selected<0) for(int i=0;i<8;++i)
            if(!voices[size_t(i)].down && channels[0].voiceGain[size_t(i)]==0 && channels[1].voiceGain[size_t(i)]==0) {selected=i;break;}
        if(selected<0) {
            // Prefer the quietest released tail before interrupting a held note.
            float quietest=std::numeric_limits<float>::infinity();
            for(int i=0;i<8;++i) if(!voices[size_t(i)].down) {
                const float level=std::max(channels[0].voiceGain[size_t(i)],channels[1].voiceGain[size_t(i)]);
                if(level<quietest) {quietest=level;selected=i;}
            }
            if(selected<0) {
                selected=0;
                // Prefer a pedal-sustained note to cutting off a key still held.
                for(int i=1;i<8;++i) {
                    const auto& candidate=voices[size_t(i)];
                    const auto& current=voices[size_t(selected)];
                    if((!candidate.keyDown && current.keyDown)
                       || (candidate.keyDown==current.keyDown && candidate.stamp<current.stamp))
                        selected=i;
                }
            }
        }
        auto& voice=voices[size_t(selected)];
        if(voice.channel!=channel || voice.note!=note || !voice.down) voice.sostenutoLatched=false;
        voice.channel=channel; voice.keyDown=true; voice.note=note; voice.hz=frequency(note); voice.velocity=std::min(velocity,1.0f);
        voice.down=true; voice.stamp=++voiceCounter;
    }

    void setPitchWheel(int value,int range) noexcept { setPitchWheel(1,value,range); }
    void setPitchWheel(int channel,int value,int range) noexcept {
        if(channel<1 || channel>16) return;
        auto& m=midiChannels[size_t(channel-1)];
        m.wheelPosition=std::clamp(value,0,16383);
        m.bendRatioTarget=float(std::pow(2.0,(double(m.wheelPosition-8192)/8192.0)*std::clamp(range,0,24)/12.0));
    }
    void noteOff(int note) noexcept { noteOff(1,note); }
    void noteOff(int channel,int note) noexcept
    {
        if(channel<1 || channel>16 || note<0 || note>127) return;
        auto& count=activeNoteCounts[size_t(channel-1)][size_t(note)];
        if(count==0) return;
        if(--count>0) return;
        const auto& m=midiChannels[size_t(channel-1)];
        for(auto& voice:voices) if(voice.channel==channel && voice.note==note && voice.keyDown) {
            voice.keyDown=false; voice.down=voice.down && (m.sustainDown || (m.sostenutoDown && voice.sostenutoLatched));
        }
    }
    // Host transport changes release notes without retaining pedal latches. The
    // existing voice envelopes continue their configured release to avoid clicks.
    void releaseForTransport() noexcept {
        for(auto& midi:midiChannels) {midi.sustainDown=false;midi.sostenutoDown=false;}
        activeNoteCounts={};
        for(auto& voice:voices) {voice.keyDown=false;voice.down=false;voice.sostenutoLatched=false;}
    }
    void allNotesOff(bool immediate=false) noexcept { for(int ch=1;ch<=16;++ch) allNotesOff(ch,immediate); }
    void allNotesOff(int channel,bool immediate) noexcept
    {
        if(channel<1 || channel>16) return;
        const auto& m=midiChannels[size_t(channel-1)];
        activeNoteCounts[size_t(channel-1)].fill(0);
        for(size_t i=0;i<voices.size();++i) {
            auto& voice=voices[i];
            if(voice.channel!=channel) continue;
            voice.keyDown=false;
            if(immediate) {
                voice.down=false; voice.sostenutoLatched=false;
                for(auto& audioChannel:channels) audioChannel.voiceGain[i]=0;
            } else voice.down=voice.down && (m.sustainDown || (m.sostenutoDown && voice.sostenutoLatched));
        }
    }
    void setChannelPressure(int value) noexcept { setChannelPressure(1,value); }
    void setChannelPressure(int channel,int value) noexcept {
        if(channel>=1 && channel<=16) midiChannels[size_t(channel-1)].pressure=float(std::clamp(value,0,127))/127.0f;
    }
    void controller(int number,int value,const Settings& settings) noexcept { controller(1,number,value,settings); }
    void controller(int channel,int number,int value,const Settings& settings) noexcept
    {
        if(channel<1 || channel>16) return;
        auto& m=midiChannels[size_t(channel-1)];
        value=std::clamp(value,0,127);
        if(number==1) m.modWheel=float(value)/127.0f;
        else if(number==67) m.softPedal=value>=64 ? 1.0f : 0.0f;
        else if(number==64) { m.sustainDown=settings.sustainPedal && value>=64; releasePedalVoices(channel); }
        else if(number==66) {
            const bool next=settings.sostenutoPedal && value>=64;
            if(next && !m.sostenutoDown) for(auto& voice:voices) if(voice.channel==channel) voice.sostenutoLatched=voice.keyDown;
            if(!next) for(auto& voice:voices) if(voice.channel==channel) voice.sostenutoLatched=false;
            m.sostenutoDown=next; releasePedalVoices(channel);
        } else if(number==121) {
            m=MidiChannel{};
            for(auto& voice:voices) if(voice.channel==channel) voice.sostenutoLatched=false;
            releasePedalVoices(channel);
        }
    }
    // Call once per audio frame while process() renders a non-MIDI source.
    // Decay both stored audio channels so a later stereo route cannot revive a tail.
    void advanceInactiveMidi(const Settings& settings,int audioChannels) noexcept
    {
        if(audioChannels<1) return;
        reconcilePedals(settings);
        const float ms=std::isfinite(settings.voiceReleaseMs) ? std::clamp(settings.voiceReleaseMs,1.0f,5000.0f) : 15.0f;
        if(ms!=inactiveReleaseMs) {
            inactiveReleaseMs=ms;
            inactiveReleaseCoeff=float(1.0-std::exp(-1.0/(0.001*double(ms)*sampleRate)));
        }
        for(size_t i=0;i<voices.size();++i) if(!voices[i].down) for(auto& c:channels) {
            auto& gain=c.voiceGain[i];
            gain+=inactiveReleaseCoeff*(0.0f-gain);
            if(gain<1.0e-5f) gain=0;
        }
    }

    // No vocoder is rendered in the evolution/absent-sidechain fallback.
    // Decay both channels so returning later cannot revive stale noise gain.
    void advanceInactiveNoise() noexcept
    {
        for(auto& channel:channels) {channel.noiseGain+=midiAttack*(0.0f-channel.noiseGain);if(channel.noiseGain<1.0e-6f)channel.noiseGain=0.0f;}
    }

    Settings::Source effectiveSourceForRouting(Settings::Source requested) const noexcept {
        return channels[0].currentSource<0 ? requested : static_cast<Settings::Source>(channels[0].currentSource);
    }
    bool needsMidiProcessing(Settings::Source requested) const noexcept {
        return requested==Settings::Source::InternalMidi || effectiveSourceForRouting(requested)==Settings::Source::InternalMidi;
    }
    float sourceTransitionGain(int channel) const noexcept {
        return channel>=0 && channel<2 ? channels[size_t(channel)].sourceGain : 0.0f;
    }

    // Used alone by the Evolution fallback, or once inside the full vocoder.
    float processModulatorPass(float input,int ch,const Settings& settings) noexcept
    {
        if(ch<0 || ch>=2) return 0;
        if((ch==0 && (passFrame++ & 63u)==0u) || configuredHighpass<0) {
            const double slew=1.0-std::exp(-64.0/(0.02*sampleRate));
            const float requested=std::clamp(std::isfinite(settings.modHighpass) ? settings.modHighpass : 4000.0f,100.0f,float(std::min(12000.0,sampleRate*0.45)));
            configuredHighpass=configuredHighpass<0 ? requested : float(configuredHighpass+slew*(requested-configuredHighpass));
            const double tangent=std::tan(3.141592653589793*configuredHighpass/sampleRate);
            highpassA=float((1.0-tangent)/(1.0+tangent)); highpassB=0.5f*(1.0f+highpassA);
        }
        auto& c=channels[size_t(ch)]; float pass=safeAudio(input);
        // Two cascaded bilinear high-pass sections. Keep them warm when muted.
        for(int stage=0;stage<2;++stage) {
            const float high=highpassB*(pass-c.passInput[size_t(stage)])+highpassA*c.passOutput[size_t(stage)];
            c.passInput[size_t(stage)]=pass; c.passOutput[size_t(stage)]=high; pass=high;
        }
        c.passGain+=midiAttack*(unit(settings.modPass)-c.passGain);
        return pass*c.passGain;
    }
    float process(float input, float sidechain, int ch, const Settings& settings, float analysisInput=std::numeric_limits<float>::quiet_NaN(), float* monitoredCarrier=nullptr, float* monitoredBand=nullptr, float* rawModulatorPass=nullptr) noexcept
    {
        if (ch < 0 || ch >= 2) return 0.0f;
        if (ch == 0) {
            if (settings.hostSync ? settings.controlTick : ((controlFrame & 63u) == 0u)) configure(settings);
            if(settings.stereoOutput && (unit(settings.stereoLink)>0 || channels[0].stereoLink>0 || channels[1].stereoLink>0)) {
                leftEnvelopeBeforeFrame=channels[0].inputEnvelope;
                if(channels[0].countFade<1.0f) previousLeftEnvelopeBeforeFrame=previousChannels[0].inputEnvelope;
            }
            ++controlFrame;
        }
        if(ch==1) processedChannels=2;
        auto& c = channels[static_cast<std::size_t>(ch)];
        const int requestedSource=int(settings.source);
        if(c.currentSource<0) {c.currentSource=requestedSource;c.sourceGain=1.0f;}
        const float sourceStep=float(1.0/(0.005*sampleRate));
        if(c.currentSource!=requestedSource) {
            c.sourceGain=std::max(0.0f,c.sourceGain-sourceStep);
            if(c.sourceGain<=0.0f) c.currentSource=requestedSource;
        } else c.sourceGain=std::min(1.0f,c.sourceGain+sourceStep);
        const auto effectiveSource=static_cast<Settings::Source>(c.currentSource);
        input = safeAudio(input);
        analysisInput=std::isfinite(analysisInput) ? safeAudio(analysisInput) : input;
        sidechain = safeAudio(sidechain);
        const float blendTarget=unit(settings.blend), modeTarget=settings.mode==Settings::Mode::Fusion ? 1.0f : 0.0f;
        if(!c.mixInitialized) {c.blendSmooth=blendTarget;c.modeSmooth=modeTarget;c.colorSmooth=unit(settings.color);c.mixInitialized=true;}
        c.blendSmooth+=midiAttack*(blendTarget-c.blendSmooth);c.modeSmooth+=midiAttack*(modeTarget-c.modeSmooth);
        if(std::abs(c.blendSmooth-blendTarget)<1.0e-6f)c.blendSmooth=blendTarget;
        if(std::abs(c.modeSmooth-modeTarget)<1.0e-6f)c.modeSmooth=modeTarget;
        const float blend=c.blendSmooth, modeMix=c.modeSmooth;
        const float colorTarget = unit(settings.color);
        c.colorSmooth += midiAttack * (colorTarget - c.colorSmooth);
        if (std::abs(c.colorSmooth - colorTarget) < 1.0e-6f) c.colorSmooth = colorTarget;
        const float color = c.colorSmooth;
        float pass=processModulatorPass(input,ch,settings);
        if(rawModulatorPass!=nullptr) *rawModulatorPass=pass;
        const bool internal=effectiveSource==Settings::Source::InternalAuto || effectiveSource==Settings::Source::InternalMidi;
        if(internal) {
            const int requested=int(settings.waveform);
            if(c.lastWave<0) c.lastWave=requested;
            else if(requested!=c.lastWave && c.waveFade>=1.0f) {
                c.previousWave=c.lastWave; c.lastWave=requested; c.waveFade=0.0f;
                c.previousRng=c.rng; c.previousTextureRng=c.textureRng;
            }
        }
        const float noiseRateTarget=1.0f+unit(settings.noiseRateComp)*(noiseRateReference-1.0f);
        if(!c.noiseRateInitialized){c.noiseRateGain=noiseRateTarget;c.noiseRateInitialized=true;}
        else c.noiseRateGain+=midiAttack*(noiseRateTarget-c.noiseRateGain);
        const auto renderWave=[&](double& phase,std::uint32_t& rng,std::uint32_t& oldRng,double hz,double offset) {
            const auto wave=static_cast<Settings::Waveform>(c.lastWave);
            const auto scale=[&c](float sample,Settings::Waveform kind){return kind==Settings::Waveform::Noise && c.noiseRateGain!=1.0f ? sample*c.noiseRateGain : sample;};
            if(c.waveFade>=1.0f) return scale(oscillatorPhase(phase,rng,hz,wave,offset),wave);
            double oldPhase=phase;
            const auto oldWave=static_cast<Settings::Waveform>(c.previousWave);
            const float oldSample=scale(oscillatorPhase(oldPhase,oldRng,hz,oldWave,offset),oldWave);
            const float newSample=scale(oscillatorPhase(phase,rng,hz,wave,offset),wave);
            return oldSample+(newSample-oldSample)*c.waveFade;
        };
        if(internal) {
            c.carrierTune+=midiAttack*(carrierTuneTarget-c.carrierTune);
            
            c.carrierPhase+=midiAttack*(carrierPhaseTarget-c.carrierPhase);
            const float baseBlend=unit(settings.unisonBlend);
            const float wheel=effectiveSource==Settings::Source::InternalMidi ? midiChannels[0].modWheel*unit(settings.wheelToUnison) : 0.0f;
            const float targetBlend=baseBlend+wheel*(1.0f-baseBlend);
            c.unisonMix+=midiAttack*((settings.unison ? 0.5f*targetBlend : 0.0f)-c.unisonMix);
            c.subMix+=midiAttack*(unit(settings.subLevel)*0.5f-c.subMix);
            const float desiredRatio=settings.stereoOutput ? (ch==0 ? unisonLeftRatio : unisonRightRatio) : unisonMonoRatio;
            c.unisonRatio+=midiAttack*(desiredRatio-c.unisonRatio);
            c.subRatio+=midiAttack*((settings.subOctaves>=2 ? 0.25f : 0.5f)-c.subRatio);
        }
        const double phaseOffset=internal && settings.stereoOutput && ch==1 ? c.carrierPhase : 0.0;
        float carrier = 0.0f, second=0.0f, sub=0.0f;
        bool available = true;
        float outputGain = 1.0f, midiNoiseGain=1.0f;
        if (effectiveSource == Settings::Source::Input) { carrier = input; }
        else if (effectiveSource == Settings::Source::Sidechain)
        {
            available = settings.sidechainPresent;
            carrier = available ? sidechain : 0.0f;
        }
        else if (effectiveSource == Settings::Source::InternalMidi)
        {
            int sounding=0; midiNoiseGain=0.0f;
            for(int i=0;i<8;++i) {
                const auto& voice=voices[size_t(i)]; auto& gain=c.voiceGain[size_t(i)];
                const auto& midi=midiChannels[size_t(std::clamp(voice.channel,1,16)-1)];
                const float baseMix=unit(settings.unisonBlend);
                const float wheelMix=midi.modWheel*unit(settings.wheelToUnison);
                const float unisonTarget=settings.unison ? 0.5f*(baseMix+wheelMix*(1.0f-baseMix)) : 0.0f;
                auto& bend=c.voiceBend[size_t(i)]; bend+=bendSlewCoeff*(midi.bendRatioTarget-bend);
                if(c.voiceStamp[size_t(i)]!=voice.stamp) { c.voiceStamp[size_t(i)]=voice.stamp; c.voiceDecayStage[size_t(i)]=false; if(gain<=1.0e-5f) {
                    c.voiceFrequency[size_t(i)]=voice.hz;
                    if(c.voiceChannel[size_t(i)]!=voice.channel) {
                        bend=midi.bendRatioTarget;
                        if(c.voiceChannel[size_t(i)]!=0)c.voiceUnison[size_t(i)]=unisonTarget;
                        c.voicePressure[size_t(i)]=1.0f+midi.pressure*unit(settings.pressureDepth);
                    }
                }
                c.voiceChannel[size_t(i)]=voice.channel; }
                c.voiceFrequency[size_t(i)]+=double(midiAttack)*(voice.hz-c.voiceFrequency[size_t(i)]);
                const float velocity=(1.0f+unit(settings.velocitySensitivity)*(voice.velocity-1.0f))*(1.0f-0.5f*unit(settings.softDepth)*midi.softPedal);
                const float sustain=unit(settings.voiceSustain);
                if(!voice.down) {
                    gain+=voiceReleaseCoeff*(0.0f-gain);
                    if(gain<1.0e-5f) gain=0;
                } else if(sustain>=0.99999f) {
                    gain+=(velocity>gain ? voiceAttackCoeff : voiceReleaseCoeff)*(velocity-gain);
                } else if(!c.voiceDecayStage[size_t(i)]) {
                    gain+=(velocity>gain ? voiceAttackCoeff : voiceReleaseCoeff)*(velocity-gain);
                    if(gain>=velocity*0.99f) c.voiceDecayStage[size_t(i)]=true;
                } else {
                    const float target=velocity*sustain;
                    gain+=(target>gain ? voiceAttackCoeff : voiceDecayCoeff)*(target-gain);
                }
                if(gain>0) {
                    auto& expression=c.voicePressure[size_t(i)];
                    expression+=midiAttack*(1.0f+midi.pressure*unit(settings.pressureDepth)-expression);
                    const float voiceLevel=gain*expression;
                    midiNoiseGain=std::max(midiNoiseGain,voiceLevel);
                    auto& mix=c.voiceUnison[size_t(i)];
                    mix+=midiAttack*(unisonTarget-mix);
                    carrier+=voiceLevel*(1.0f-mix)*renderWave(c.voicePhase[size_t(i)],c.rng,c.previousRng,c.voiceFrequency[size_t(i)]*c.carrierTune*bend,phaseOffset);
                    if(mix>1e-6f) carrier+=mix*voiceLevel*renderWave(c.secondVoicePhase[size_t(i)],c.textureRng,c.previousTextureRng,c.voiceFrequency[size_t(i)]*c.carrierTune*bend*c.unisonRatio,phaseOffset);
                    if(c.subMix>1e-6f) carrier+=c.subMix*voiceLevel*oscillatorPhase(c.subVoicePhase[size_t(i)],c.textureRng,c.voiceFrequency[size_t(i)]*c.carrierTune*bend*c.subRatio,Settings::Waveform::Sine,phaseOffset);
                    ++sounding;
                }
            }
            const float normalization=1.0f/std::sqrt(float(std::max(1,sounding)));
            c.polyNorm+=midiAttack*(normalization-c.polyNorm);
            carrier*=c.polyNorm; second*=c.polyNorm; sub*=c.polyNorm;
            available=sounding>0;
        }        else
        {
            const int note = std::max(24, std::min(84, settings.autoMidiNote));
            if (note != c.autoNote)
            {
                c.autoNote = note;
                c.autoFrequency = frequency(note);
            }
            carrier = renderWave(c.phase,c.rng,c.previousRng,c.autoFrequency*c.carrierTune,phaseOffset);
            if(c.unisonMix>1e-6f) second=renderWave(c.secondPhase,c.textureRng,c.previousTextureRng,c.autoFrequency*c.carrierTune*c.unisonRatio,phaseOffset);
            if(c.subMix>1e-6f) sub=oscillatorPhase(c.subPhase,c.textureRng,c.autoFrequency*c.carrierTune*c.subRatio,Settings::Waveform::Sine,phaseOffset);
        }

        if(effectiveSource==Settings::Source::InternalAuto && (c.unisonMix>1e-6f || c.subMix>1e-6f)) carrier=carrier*(1.0f-c.unisonMix)+second*c.unisonMix+sub*c.subMix;
        if(internal) {
            if(c.waveFade<1.0f) {
                c.waveFade=std::min(1.0f,c.waveFade+float(1.0/(0.005*sampleRate)));
                if(c.waveFade>=1.0f && c.previousWave==int(Settings::Waveform::Noise)) {c.rng=c.previousRng;c.textureRng=c.previousTextureRng;}
            }
        }
        // Broadband envelope controls: high-frequency modulator energy and
        // the carrier before added noise. They remain warm when disabled.
        c.contourLow+=contourFilterCoefficient*(input-c.contourLow);
        const float highs=std::abs(input-c.contourLow), carrierMagnitude=std::abs(carrier);
        c.contourHigh+=(highs>c.contourHigh ? contourAttack : contourRelease)*(highs-c.contourHigh);
        c.contourCarrier+=(carrierMagnitude>c.contourCarrier ? contourAttack : contourRelease)*(carrierMagnitude-c.contourCarrier);
        const auto contourValue=[&](int mode) { return mode==1 ? unit(c.contourHigh*8.0f) : mode==2 ? unit(c.contourCarrier*4.0f) : 1.0f; };
        const float passShape=1.0f-unit(settings.passContourDepth)*(1.0f-contourValue(settings.passContour));
        const float noiseShape=contourValue(settings.noiseContour);
        if(!c.contourInitialized) {c.passContourGain=passShape; c.noiseContourGain=noiseShape; c.contourInitialized=true;}
        c.passContourGain+=midiAttack*(passShape-c.passContourGain); pass*=c.passContourGain;
        c.noiseContourGain+=midiAttack*(noiseShape-c.noiseContourGain);
        const float requestedNoise=unit(settings.noiseMix);
        c.noiseGain+=midiAttack*(requestedNoise-c.noiseGain);
        if(requestedNoise==0.0f && c.noiseGain<1.0e-6f)c.noiseGain=0.0f;
        if(c.noiseGain>0.0f) {
            c.noiseRng^=c.noiseRng<<13; c.noiseRng^=c.noiseRng>>17; c.noiseRng^=c.noiseRng<<5;
            const float noise=float(double(c.noiseRng)/2147483648.0-1.0);
            c.noiseLow+=noiseCoefficient*(noise-c.noiseLow);
            carrier+=c.noiseGain*0.4f*(noise-c.noiseLow)*midiNoiseGain*c.noiseContourGain;
        }
        if(internal) {
            const float expression=1.0f;
            c.pressureGain+=midiAttack*(expression-c.pressureGain); carrier*=c.pressureGain;
            c.carrierGain+=midiAttack*(carrierGainTarget-c.carrierGain);
            c.hpMix+=midiAttack*(carrierHPOn-c.hpMix); c.lpMix+=midiAttack*(carrierLPOn-c.lpMix);
            c.hpAlpha+=midiAttack*(carrierHPAlpha-c.hpAlpha); c.lpAlpha+=midiAttack*(carrierLPAlpha-c.lpAlpha);
            c.hpLow+=c.hpAlpha*(carrier-c.hpLow);
            const float high=carrier-c.hpLow; carrier+=c.hpMix*(high-carrier);
            c.lpLow+=c.lpAlpha*(carrier-c.lpLow);
            carrier+=c.lpMix*(c.lpLow-carrier);
            carrier*=c.carrierGain;
        }
        carrier=carrierShaper.process(carrier,ch);
        if(monitoredCarrier!=nullptr) *monitoredCarrier=available ? carrier*c.sourceGain : 0.0f;
        c.carrierPassLPAlpha+=midiAttack*(carrierPassLPAlpha-c.carrierPassLPAlpha);
        c.carrierPassLow+=c.carrierPassLPAlpha*(carrier-c.carrierPassLow);
        c.carrierPassLPBlend+=midiAttack*(carrierPassLPOn-c.carrierPassLPBlend);
        c.carrierPassGain+=midiAttack*(unit(settings.carrierPass)-c.carrierPassGain);
        const float carrierDry=(carrier+c.carrierPassLPBlend*(c.carrierPassLow-carrier))*c.carrierPassGain;
        const float detailTarget=settings.filterStages>=2 ? 1.0f : 0.0f;
        if(!c.detailInitialized) {c.detailBlend=detailTarget; c.detailInitialized=true;}
        c.detailBlend+=midiAttack*(detailTarget-c.detailBlend);
        const float detectorTarget=settings.rmsDetection ? 1.0f : 0.0f;
        if(!c.detectorInitialized) {c.detectorBlend=detectorTarget;c.detectorInitialized=true;}
        c.detectorBlend+=midiAttack*(detectorTarget-c.detectorBlend);
        if(std::abs(c.detectorBlend-detectorTarget)<1.0e-6f)c.detectorBlend=detectorTarget;
        c.gateThreshold+=midiAttack*(gateTarget-c.gateThreshold);
        c.stereoLink+=midiAttack*(unit(settings.stereoLink)-c.stereoLink);
        // Both banks receive the live input and carrier during a count transition.
        // The previous bank has its own filters/envelopes and frozen coefficients.
        const auto renderBank=[&](Channel& bank,bool previous,float& forward,float& reverse,float& soloForward,float& soloReverse) {
            const int activeBands=previous ? previousBank.count : this->activeBands;
            const float soloIndex=unit(settings.soloPosition)*float(activeBands-1);
            const int lowerSolo=int(soloIndex), upperSolo=std::min(activeBands-1,lowerSolo+1);
            const float soloFraction=soloIndex-float(lowerSolo);
            const float rmsCoefficient=previous ? previousBank.rmsCoefficient : this->rmsCoefficient;
            const float bankAttackRate=previous ? previousBank.attack : this->attack;
            const float bankReleaseRate=previous ? previousBank.release : this->release;
            const auto& coeff=previous ? previousBank.coeff : this->coeff;
            const auto& analysisCoeff=previous ? previousBank.analysisCoeff : this->analysisCoeff;
            const auto& inputRms=previous ? previousBank.inputRms : this->inputRms;
            const auto& bandHold=previous ? previousBank.bandHold : this->bandHold;
            const auto& bandAttack=previous ? previousBank.bandAttack : this->bandAttack;
            const auto& bandRelease=previous ? previousBank.bandRelease : this->bandRelease;
            const auto& gainTargets=previous ? previousBank.gainTargets : this->gainTargets;
            const auto& eqTargets=previous ? previousBank.eqTargets : this->eqTargets;
            const auto& gateTargets=previous ? previousBank.gateTargets : this->gateTargets;
            const auto& edgeTargets=previous ? previousBank.edgeTargets : this->edgeTargets;
            const auto& balanceTargets=previous ? previousBank.balanceTargets : this->balanceTargets;
            const auto& saturationTargets=previous ? previousBank.saturationTargets : this->saturationTargets;
        for (int i = 0; i < activeBands; ++i)
        {
            const float position = float(i) / float(activeBands - 1);
            float inputBand = filter(analysisInput, analysisCoeff[i], bank.analysis[i]);
            const float secondInput=filter(inputBand,analysisCoeff[i],bank.analysisSecond[i]);
            inputBand+=bank.detailBlend*(secondInput-inputBand);
            float carrierBand = filter(carrier, coeff[i], bank.synthesis[i]);
            const float secondCarrier=filter(carrierBand,coeff[i],bank.synthesisSecond[i]);
            carrierBand+=bank.detailBlend*(4.0f*secondCarrier-carrierBand);
            bank.edgeGain[size_t(i)]+=midiAttack*(edgeTargets[size_t(i)]-bank.edgeGain[size_t(i)]);
            carrierBand*=bank.edgeGain[size_t(i)];
            const float inputSquare=inputBand*inputBand;
            // A short Release needs prompt RMS attacks above the bass range;
            // leave low bands on the slower detector to keep bass weight steady.
            const float rmsRate=inputSquare>bank.inputPower[size_t(i)] && bandRelease[size_t(i)]>shortReleaseCoefficient
                && inputRms[size_t(i)]>=rmsFastHoldThreshold && position>0.23f
                ? std::max(inputRms[size_t(i)],rmsFastCoefficient) : inputRms[size_t(i)];
            bank.inputPower[size_t(i)]+=rmsRate*(inputSquare-bank.inputPower[size_t(i)]);
            bank.carrierPower[size_t(i)]+=rmsCoefficient*(carrierBand*carrierBand-bank.carrierPower[size_t(i)]);
            const float inputPeak=std::abs(inputBand);
            const float magnitude=c.detectorBlend<=0 ? inputPeak : c.detectorBlend>=1 ? std::sqrt(std::max(0.0f,bank.inputPower[size_t(i)])) : inputPeak+c.detectorBlend*(std::sqrt(std::max(0.0f,bank.inputPower[size_t(i)]))-inputPeak);
            if(!settings.freeze) {
                // Do not retain an obsolete hold after automation or a detector-mode switch.
                bank.hold[i]=std::min(bank.hold[i],bandHold[size_t(i)]);
                if(magnitude>=bank.inputEnvelope[i]) bank.hold[i]=bandHold[size_t(i)];
                if(bank.hold[i]>0 && magnitude<bank.inputEnvelope[i]) --bank.hold[i];
                else bank.inputEnvelope[i]+=(magnitude>bank.inputEnvelope[i] ? bandAttack[size_t(i)] : bandRelease[size_t(i)])*(magnitude-bank.inputEnvelope[i]);
            }
            const float carrierPeak=std::abs(carrierBand);
            const float carrierMagnitudeBand=c.detectorBlend<=0 ? carrierPeak : c.detectorBlend>=1 ? std::sqrt(std::max(0.0f,bank.carrierPower[size_t(i)])) : carrierPeak+c.detectorBlend*(std::sqrt(std::max(0.0f,bank.carrierPower[size_t(i)]))-carrierPeak);
            auto& carrierEnv=bank.carrierEnvelope[i];
            carrierEnv+=(carrierMagnitudeBand>carrierEnv ? bankAttackRate : bankReleaseRate)*(carrierMagnitudeBand-carrierEnv);
            if(carrierEnv<1.0e-20f) carrierEnv=0;
            const float tilt = 1.0f + color * (2.0f * position - 1.0f);
            const float move=gainTargets[size_t(i)];
            bank.bandGain[size_t(i)]+=midiAttack*(move-bank.bandGain[size_t(i)]);
            bank.eqGain[size_t(i)]+=midiAttack*(eqTargets[size_t(i)]-bank.eqGain[size_t(i)]);
            bank.gateGain[size_t(i)]+=midiAttack*(gateTargets[size_t(i)]-bank.gateGain[size_t(i)]);
            bank.balance[size_t(i)]+=midiAttack*(balanceTargets[size_t(i)]-bank.balance[size_t(i)]);
            const float stereoGain=!settings.stereoOutput ? 1.0f : ch==0 ? 1.0f-std::max(0.0f,bank.balance[size_t(i)]) : 1.0f+std::min(0.0f,bank.balance[size_t(i)]);
            bank.saturation[size_t(i)]+=midiAttack*(saturationTargets[size_t(i)]-bank.saturation[size_t(i)]);
            float detected=bank.inputEnvelope[i];
            if(settings.stereoOutput && c.stereoLink>0) {
                // Each channel observes the other channel from the preceding
                // sample, so channel processing order cannot bias the link.
                const float other=ch==0 ? (previous ? previousChannels[1] : channels[1]).inputEnvelope[size_t(i)]
                                        : (previous ? previousLeftEnvelopeBeforeFrame : leftEnvelopeBeforeFrame)[size_t(i)];
                detected+=c.stereoLink*(0.5f*(detected+other)-detected);
            }
            const float env=std::max(0.0f,detected-bank.gateThreshold*bank.gateGain[size_t(i)]);
            const float shaped=env+bank.saturation[size_t(i)]*(env/(1.0f+2.0f*env)-env);
            const float forwardBand=stereoGain * carrierBand * shaped * tilt * bank.bandGain[size_t(i)] * bank.eqGain[size_t(i)];
            const float reverseBand=stereoGain * inputBand * bank.carrierEnvelope[i] * tilt * bank.eqGain[size_t(i)];
            forward+=forwardBand; reverse+=reverseBand;
            if(monitoredBand!=nullptr) {
                const float weight=i==lowerSolo ? 1.0f-soloFraction : i==upperSolo ? soloFraction : 0.0f;
                soloForward+=weight*forwardBand; soloReverse+=weight*reverseBand;
            }
        }

            const float gain=previous ? previousBank.coverageGain : coverageGain;
            const float makeup=2.0f*std::sqrt(float(activeBands)/24.0f)*gain;
            forward*=makeup; reverse*=makeup; soloForward*=makeup; soloReverse*=makeup;
        };
        float forward=0.0f, reverse=0.0f, soloForward=0.0f, soloReverse=0.0f;
        renderBank(c,false,forward,reverse,soloForward,soloReverse);
        if(c.countFade<1.0f) {
            float oldForward=0.0f, oldReverse=0.0f, oldSoloForward=0.0f, oldSoloReverse=0.0f;
            renderBank(previousChannels[size_t(ch)],true,oldForward,oldReverse,oldSoloForward,oldSoloReverse);
            const float mix=c.countFade;
            forward=oldForward+(forward-oldForward)*mix;
            reverse=oldReverse+(reverse-oldReverse)*mix;
            soloForward=oldSoloForward+(soloForward-oldSoloForward)*mix;
            soloReverse=oldSoloReverse+(soloReverse-oldSoloReverse)*mix;
            c.countFade=std::min(1.0f,c.countFade+float(1.0/(0.02*sampleRate)));
        }
        if(monitoredBand!=nullptr) {
            const float fusionSolo=(1.0f-blend)*soloForward+blend*soloReverse;
            const float solo=modeMix<=0.0f ? soloForward : modeMix>=1.0f ? fusionSolo : soloForward+modeMix*(fusionSolo-soloForward);
            *monitoredBand=available ? solo*c.sourceGain : 0.0f;
        }
        float result=pass;
        if(available) {
            const float vocode=(1.0f-blend)*carrier+blend*forward;
            const float fusion=(1.0f-blend)*forward+blend*reverse;
            const float voiced=modeMix<=0.0f ? vocode : modeMix>=1.0f ? fusion : vocode+modeMix*(fusion-vocode);
            if(c.sourceGain>=1.0f) result=pass+carrierDry+outputGain*voiced;
            else result=pass+c.sourceGain*(carrierDry+outputGain*voiced);
        }
        return result;
    }

    int copyEnvelopes(float* destination,int channelCount=0) const noexcept {
        if(destination==nullptr) return 0;
        for(int i=0;i<activeBands;++i)
            destination[i]=(channelCount==1 || (channelCount==0 && processedChannels==1)) ? channels[0].inputEnvelope[size_t(i)] : 0.5f*(channels[0].inputEnvelope[size_t(i)]+channels[1].inputEnvelope[size_t(i)]);
        return activeBands;
    }
private:
    static constexpr int bands = 48;
    int activeBands=24, configuredCount=-1; float configuredWidth=-1, configuredDetectorWidth=-1, coverageGain=1;
    float configuredHighpass=-1, configuredAnalysis=-1, configuredNoiseCutoff=-1, highpassA=0, highpassB=0, gateTarget=0;
    float contourFilterCoefficient=0, contourAttack=0, contourRelease=0, carrierPassLPAlpha=0, carrierPassLPOn=0;
    float carrierTuneTarget=1, carrierGainTarget=1, carrierPhaseTarget=0, carrierHPAlpha=0, carrierLPAlpha=0, carrierHPOn=0, carrierLPOn=0;
    float unisonLeftRatio=1, unisonRightRatio=1, unisonMonoRatio=1;
    unsigned passFrame=0, controlFrame=0; int holdSamples=0, processedChannels=1, layoutChannels=0;
    std::array<double,bands> mappingSmooth {};
    double synthesisShiftSmooth=0.0;
    std::array<float,bands> gainTargets=unitGains(), eqTargets=unitGains(), gateTargets=unitGains(), edgeTargets=unitGains();
    std::array<float,bands> balanceTargets {}, bandAttack {}, bandRelease {}, inputRms {}, saturationTargets {};
    std::array<double,bands> widthScaleSmooth=unitWidth();
    static std::array<double,bands> unitWidth() noexcept { std::array<double,bands> a{}; a.fill(1); return a; }
    std::array<int,bands> bandHold {};
    struct Coeff { double b0 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct FilterState { double z1 = 0, z2 = 0; };
    static std::array<float,bands> unitGains() noexcept { std::array<float,bands> result {}; result.fill(1); return result; }
    struct Channel
    {
        std::array<FilterState, bands> analysis{}, synthesis{}, analysisSecond{}, synthesisSecond{};
        std::array<float,bands> inputPower {}, carrierPower {};
        std::array<float,2> passInput {}, passOutput {}; float passGain=0;
        std::uint32_t noiseRng=0x98765432u; float noiseLow=0, noiseGain=0;
        std::array<float, bands> inputEnvelope{}, carrierEnvelope{};
        std::array<int,bands> hold {};
        std::array<float,bands> bandGain=unitGains(), eqGain=unitGains(), gateGain=unitGains(), edgeGain=unitGains();
        std::array<float,bands> balance {}, saturation {};
        float midiGain = 0.0f, polyNorm=1.0f, detailBlend=1.0f, gateThreshold=0.0f, stereoLink=0.0f;
        float carrierTune=1, carrierGain=1, carrierPhase=0, hpLow=0, lpLow=0, hpMix=0, lpMix=0, hpAlpha=0, lpAlpha=0;
        float contourLow=0, contourHigh=0, contourCarrier=0, passContourGain=1, noiseContourGain=1; bool contourInitialized=false;
        float carrierPassLow=0, carrierPassLPAlpha=0, carrierPassLPBlend=0, carrierPassGain=0;
        bool detailInitialized=false, detectorInitialized=false, mixInitialized=false, noiseRateInitialized=false; float detectorBlend=0, blendSmooth=1, modeSmooth=0, colorSmooth=0, countFade=1, sourceGain=1, noiseRateGain=1; int currentSource=-1; int lastWave=-1, previousWave=-1; float waveFade=1;
        std::uint32_t previousRng=0x12345678u, previousTextureRng=0x67a4b19du;
        std::array<float,8> voiceGain {}, voiceUnison {};
        std::array<float,8> voiceBend {1,1,1,1,1,1,1,1}, voicePressure {1,1,1,1,1,1,1,1};
        std::array<int,8> voiceChannel {}; std::array<std::uint64_t,8> voiceStamp {}; std::array<bool,8> voiceDecayStage {};
        std::array<double,8> voicePhase {}, secondVoicePhase {}, subVoicePhase {}, voiceFrequency {};
        double secondPhase=0, subPhase=0; std::uint32_t textureRng=0x67a4b19du;
        float unisonMix=0, subMix=0, unisonRatio=1, subRatio=0.5f, bendRatio=1, pressureGain=1;
        double phase = 0.0, autoFrequency = 0.0;
        int autoNote = -1;
        std::uint32_t rng = 0x12345678u;
    };
    std::array<Coeff, bands> coeff{}, analysisCoeff{};
    std::array<Channel, 2> channels{};
    std::array<Channel, 2> previousChannels{};
    std::array<float,bands> leftEnvelopeBeforeFrame{}, previousLeftEnvelopeBeforeFrame{};
    struct PreviousBank {
        int count=24;
        float attack=0, release=0, rmsCoefficient=0, coverageGain=1;
        std::array<Coeff,bands> coeff{}, analysisCoeff{};
        std::array<float,bands> inputRms{}, bandAttack{}, bandRelease{}, gainTargets{}, eqTargets{}, gateTargets{}, edgeTargets{}, balanceTargets{}, saturationTargets{};
        std::array<int,bands> bandHold{};
    } previousBank;

    std::array<int, 128> held{};
    std::array<float, 128> velocities{};
    struct NoteVoice { int channel=1, note=-1; double hz=0; float velocity=0; bool down=false, keyDown=false, sostenutoLatched=false; std::uint64_t stamp=0; };
    std::array<NoteVoice,8> voices {};
    std::array<std::array<std::uint32_t,128>,16> activeNoteCounts {};
    std::uint64_t voiceCounter=0;
    struct MidiChannel { int wheelPosition=8192; bool sustainDown=false, sostenutoDown=false; float softPedal=0, modWheel=0, pressure=0, bendRatioTarget=1; };
    std::array<MidiChannel,16> midiChannels {};
    void releasePedalVoices(int channel) noexcept {
        const auto& m=midiChannels[size_t(channel-1)];
        for(auto& voice:voices) if(voice.channel==channel && !voice.keyDown && !m.sustainDown && !(m.sostenutoDown && voice.sostenutoLatched)) voice.down=false;
    }
    void reconcilePedals(const Settings& s) noexcept {
        for(int channel=1;channel<=16;++channel) {
            auto& m=midiChannels[size_t(channel-1)];
            if((m.sustainDown && !s.sustainPedal) || (m.sostenutoDown && !s.sostenutoPedal)) {
                if(!s.sustainPedal) m.sustainDown=false;
                if(!s.sostenutoPedal) {m.sostenutoDown=false; for(auto& voice:voices) if(voice.channel==channel) voice.sostenutoLatched=false;}
                releasePedalVoices(channel);
            }
        }
    }
    int heldCount=0;
    float voiceAttackCoeff=0, voiceDecayCoeff=0, voiceReleaseCoeff=0, bendSlewCoeff=0;
    float inactiveReleaseMs=-1, inactiveReleaseCoeff=0;
    double sampleRate = 48000.0, midiFrequency = 0.0; float noiseRateReference=1.0f;
    CarrierShaper carrierShaper;
    float attack = 0.0f, release = 0.0f;
    float rmsCoefficient=0.002f,rmsFastCoefficient=0.007f,shortReleaseCoefficient=0.0005f,rmsFastHoldThreshold=0.001f,noiseCoefficient=0.2f;
    float midiAttack = 0.0f, midiRelease = 0.0f;

    void configure(const Settings& s) noexcept
    {
        CarrierShaper::Settings shaping; shaping.drive=s.carrierDrive; shaping.fold=s.carrierFold; shaping.crush=s.carrierCrush; shaping.rate=s.carrierRate; shaping.ring=s.carrierRing; shaping.ringHz=s.carrierRingHz; carrierShaper.set(shaping);
        int count=std::clamp(s.bandCount,8,bands);
        if(configuredCount>=0 && count!=configuredCount) {
            // Finish the current fade before accepting another count change.
            // This keeps both live banks continuous even for closely spaced ticks.
            if(channels[0].countFade<1.0f) count=activeBands;
            else {
                previousChannels=channels;
                previousBank.count=activeBands;
                previousBank.attack=attack; previousBank.release=release; previousBank.rmsCoefficient=rmsCoefficient;
                previousBank.coverageGain=coverageGain;
                previousBank.coeff=coeff; previousBank.analysisCoeff=analysisCoeff;
                previousBank.inputRms=inputRms; previousBank.bandAttack=bandAttack; previousBank.bandRelease=bandRelease;
                previousBank.bandHold=bandHold; previousBank.gainTargets=gainTargets; previousBank.eqTargets=eqTargets;
                previousBank.gateTargets=gateTargets; previousBank.edgeTargets=edgeTargets; previousBank.balanceTargets=balanceTargets; previousBank.saturationTargets=saturationTargets;
                for(size_t ch=0;ch<channels.size();++ch) {
                    auto& channel=channels[ch];
                    channel.analysis={}; channel.analysisSecond={}; channel.synthesis={}; channel.synthesisSecond={};
                    channel.inputPower={}; channel.carrierPower={}; channel.inputEnvelope={}; channel.carrierEnvelope={}; channel.hold={};
                    for(int i=0;i<count;++i) {
                        const double position=double(i)*(previousBank.count-1)/double(count-1);
                        const int lo=int(position), hi=std::min(previousBank.count-1,lo+1);
                        const float fraction=float(position-lo);
                        const auto& old=previousChannels[ch];
                        channel.inputEnvelope[size_t(i)]=old.inputEnvelope[size_t(lo)]+fraction*(old.inputEnvelope[size_t(hi)]-old.inputEnvelope[size_t(lo)]);
                        channel.carrierEnvelope[size_t(i)]=old.carrierEnvelope[size_t(lo)]+fraction*(old.carrierEnvelope[size_t(hi)]-old.carrierEnvelope[size_t(lo)]);
                    }
                    channel.countFade=0;
                }
            }
        }
        const float gateDb=std::isfinite(s.gateDb) ? std::clamp(s.gateDb,-90.0f,-24.0f) : -90.0f;
        gateTarget=gateDb<=-89.9f ? 0.0f : float(std::pow(10.0,double(gateDb)/20.0));
        reconcilePedals(s);
        const float slewMs=std::isfinite(s.bendSlewMs) ? std::clamp(s.bendSlewMs,0.0f,200.0f) : 5.0f;
        bendSlewCoeff=slewMs<=0 ? 1.0f : float(1.0-std::exp(-1.0/(0.001*double(slewMs)*sampleRate)));
        const auto timeCoeff=[&](float ms,float fallback) {
            const double t=std::isfinite(ms) ? std::clamp(double(ms),1.0,5000.0) : double(fallback);
            return float(1.0-std::exp(-1.0/(0.001*t*sampleRate)));
        };
        voiceAttackCoeff=timeCoeff(s.voiceAttackMs,5); voiceDecayCoeff=timeCoeff(s.voiceDecayMs,100); voiceReleaseCoeff=timeCoeff(s.voiceReleaseMs,15);
        for(auto& m:midiChannels) {
            const double wheel=double(m.wheelPosition-8192)/8192.0;
            m.bendRatioTarget=float(std::pow(2.0,wheel*std::clamp(s.bendRange,0,24)/12.0));
        }
        const float detune=std::isfinite(s.detune) ? std::clamp(s.detune,0.0f,50.0f) : 10.0f;
        const float spread=unit(s.stereoSpread);
        unisonMonoRatio=float(std::pow(2.0,double(detune)/1200.0));
        unisonLeftRatio=float(std::pow(2.0,double(detune*(1.0f-spread))/1200.0));
        unisonRightRatio=float(std::pow(2.0,double(detune*(1.0f+spread))/1200.0));
        const float fine=std::isfinite(s.carrierFine) ? std::clamp(s.carrierFine,-100.0f,100.0f) : 0.0f;
        carrierTuneTarget=float(std::pow(2.0,double(std::clamp(s.carrierOctave,-2,2))+double(fine)/1200.0));
        carrierGainTarget=float(std::pow(10.0,double(std::isfinite(s.carrierGainDb) ? std::clamp(s.carrierGainDb,-24.0f,12.0f) : 0.0f)/20.0));
        carrierPhaseTarget=(std::isfinite(s.carrierPhase) ? std::clamp(s.carrierPhase,0.0f,180.0f) : 0.0f)/360.0f;
        const float hp=std::isfinite(s.carrierHP) ? std::clamp(s.carrierHP,0.0f,8000.0f) : 0.0f;
        const float lp=std::isfinite(s.carrierLP) ? std::clamp(s.carrierLP,0.0f,20000.0f) : 0.0f;
        carrierHPOn=hp>0 ? 1.0f : 0.0f; carrierLPOn=lp>0 ? 1.0f : 0.0f;
        carrierHPAlpha=float(1.0-std::exp(-6.283185307179586*std::min(double(hp>0 ? hp : 100.0f),sampleRate*0.45)/sampleRate));
        carrierLPAlpha=float(1.0-std::exp(-6.283185307179586*std::min(double(lp>0 ? lp : 18000.0f),sampleRate*0.45)/sampleRate));
        const float userWidth=std::isfinite(s.bandwidth)?std::clamp(s.bandwidth,0.5f,2.0f):1.0f;
        // Sparse banks otherwise leave deep tonal holes between their bands.
        // This optional mode overlaps them more while keeping the old bank
        // response available for projects saved with Broad or Detailed.
        const bool directEven=s.evenCoverage && s.source==Settings::Source::Input;
        const float overlap=nominalOverlap(count,directEven ? 3 : s.adaptiveSparseOverlap ? 2 : 1);
        const float requestedWidth=userWidth*overlap;
        const double slew=1.0-std::exp(-64.0/(0.02*sampleRate));
        const float noiseHz=std::clamp(std::isfinite(s.noiseCutoff) ? s.noiseCutoff : 2500.0f,500.0f,float(std::min(12000.0,sampleRate*0.45)));
        configuredNoiseCutoff=configuredNoiseCutoff<0 ? noiseHz : float(configuredNoiseCutoff+slew*(noiseHz-configuredNoiseCutoff));
        noiseCoefficient=float(1.0-std::exp(-6.283185307179586*configuredNoiseCutoff/sampleRate));
        const float passLP=std::isfinite(s.carrierPassLP) ? std::clamp(s.carrierPassLP,0.0f,20000.0f) : 0.0f;
        carrierPassLPOn=passLP>0 ? 1.0f : 0.0f;
        carrierPassLPAlpha=float(1.0-std::exp(-6.283185307179586*std::min(double(passLP>0 ? passLP : 18000.0f),sampleRate*0.45)/sampleRate));
        const float analysis=std::isfinite(s.analysisBandwidth) ? std::clamp(s.analysisBandwidth,0.25f,4.0f) : 1.0f;
        configuredAnalysis=configuredAnalysis<0 ? analysis : float(configuredAnalysis+slew*(analysis-configuredAnalysis));
        const float width=configuredWidth<0 ? requestedWidth : float(configuredWidth+slew*(requestedWidth-configuredWidth));
        // Even Coverage fills synthesis gaps, while the input detector keeps
        // its narrower selectivity so a short Release follows note changes.
        const float detectorTarget=directEven ? userWidth : requestedWidth;
        const float detectorWidth=configuredDetectorWidth<0 ? detectorTarget : float(configuredDetectorWidth+slew*(detectorTarget-configuredDetectorWidth));
        const double safeAttack=std::clamp(std::isfinite(s.attackMs) ? double(s.attackMs) : 5.0,0.2,200.0);
        const double safeRelease=std::clamp(std::isfinite(s.releaseMs) ? double(s.releaseMs) : 80.0,5.0,1000.0);
        const double safeHold=std::clamp(std::isfinite(s.holdMs) ? double(s.holdMs) : 0.0,0.0,500.0);
        attack=float(1.0-std::exp(-1.0/(0.001*safeAttack*sampleRate)));
        release=float(1.0-std::exp(-1.0/(0.001*safeRelease*sampleRate)));
        holdSamples=s.rmsDetection ? 0 : int(0.001*safeHold*sampleRate);
        rmsCoefficient=float(1.0-std::exp(-1.0/((0.01+0.001*safeHold)*sampleRate)));
        // Analysis mapping can evolve even when the carrier filter grid is unchanged.
        activeBands=count; configuredCount=count; configuredWidth=width; configuredDetectorWidth=detectorWidth;
        // The synthesis sum grows faster than the desired spectral coverage
        // when a user also turns BANDWIDTH up. Keep the sparse overlap's
        // tonal benefit without multiplying its peak level. This follows the
        // smoothed filter width and leaves both legacy modes unchanged.
        coverageGain=std::pow(std::min(1.0f,2.0f/std::max(width,0.001f)),1.3f);
        const double upper=std::min(12000.0,sampleRate*0.42);
        const double ratio=std::pow(upper/80.0,1.0/double(count-1));
        const double spacing=2.0*std::sinh(std::log(ratio)/2.0);
        const double q=1.0/(spacing*width),detectorQ=1.0/(spacing*detectorWidth);
        const double synthesisShift=std::isfinite(s.synthesisSemitones) ? std::clamp(double(s.synthesisSemitones),-12.0,12.0)/12.0 : 0.0;
        synthesisShiftSmooth+=slew*(synthesisShift-synthesisShiftSmooth);
        const double synthesisRatio=std::pow(2.0,synthesisShiftSmooth);
        for(int i=0;i<count;++i) {
            const double freq=80.0*std::pow(ratio,i);
            const double shiftedFrequency=freq*synthesisRatio;
            // Fade bands approaching the upper safe edge instead of stacking
            // all out-of-range bands on the same clamped filter frequency.
            edgeTargets[size_t(i)]=float(std::clamp((sampleRate*0.45-shiftedFrequency)/(sampleRate*0.03),0.0,1.0));
            const double w=6.283185307179586*std::clamp(shiftedFrequency,30.0,sampleRate*0.45)/sampleRate;
            const int points=std::clamp(s.evolutionPoints,2,12);
            const double coordinate=double(points-1)*i/double(count-1);
            const int lower=std::min(points-1,int(coordinate)), higher=std::min(points-1,lower+1);
            const auto mapped=[&](const std::array<float,12>& values) {
                const double a=std::isfinite(values[size_t(lower)]) ? values[size_t(lower)] : 1.0;
                const double b=std::isfinite(values[size_t(higher)]) ? values[size_t(higher)] : 1.0;
                return std::clamp(a+(coordinate-lower)*(b-a),0.25,4.0);
            };
            widthScaleSmooth[size_t(i)]+=slew*(mapped(s.bandWidth)-widthScaleSmooth[size_t(i)]);
            const double bandQ=q/widthScaleSmooth[size_t(i)];
            const double alpha=std::sin(w)/(2.0*bandQ), inv=1.0/(1.0+alpha);
            coeff[size_t(i)]={alpha*inv,-alpha*inv,-2.0*std::cos(w)*inv,(1.0-alpha)*inv};
            const auto interp=[&](const std::array<float,12>& values) {
                const double a=std::isfinite(values[size_t(lower)]) ? values[size_t(lower)] : 0.0;
                const double b=std::isfinite(values[size_t(higher)]) ? values[size_t(higher)] : 0.0;
                return a+(coordinate-lower)*(b-a);
            };
            saturationTargets[size_t(i)]=float(std::clamp(interp(s.bandSaturation),0.0,1.0));
            const double at=safeAttack*mapped(s.attackScale);
            const double rel=safeRelease*mapped(s.releaseScale);
            const double hold=safeHold*mapped(s.holdScale);
            bandAttack[size_t(i)]=float(1.0-std::exp(-1.0/(0.001*at*sampleRate)));
            bandRelease[size_t(i)]=float(1.0-std::exp(-1.0/(0.001*rel*sampleRate)));
            bandHold[size_t(i)]=s.rmsDetection ? 0 : int(0.001*hold*sampleRate);
            inputRms[size_t(i)]=float(1.0-std::exp(-1.0/((0.01+0.001*hold)*sampleRate)));
            const double balance=s.bandBalance[size_t(lower)]+(coordinate-lower)*(s.bandBalance[size_t(higher)]-s.bandBalance[size_t(lower)]);
            balanceTargets[size_t(i)]=float(std::clamp(std::isfinite(balance) ? balance : 0.0,-1.0,1.0));
            const double gateOffset=s.bandGateDb[size_t(lower)]+(coordinate-lower)*(s.bandGateDb[size_t(higher)]-s.bandGateDb[size_t(lower)]);
            gateTargets[size_t(i)]=float(std::pow(10.0,std::clamp(std::isfinite(gateOffset) ? gateOffset : 0.0,-12.0,12.0)/20.0));
            const double eqDb=s.bandEqDb[size_t(lower)]+(coordinate-lower)*(s.bandEqDb[size_t(higher)]-s.bandEqDb[size_t(lower)]);
            eqTargets[size_t(i)]=float(std::pow(10.0,std::clamp(std::isfinite(eqDb) ? eqDb : 0.0,-24.0,12.0)/20.0));
            const double gainDb=s.evolutionGain[size_t(lower)]+(coordinate-lower)*(s.evolutionGain[size_t(higher)]-s.evolutionGain[size_t(lower)]);
            gainTargets[size_t(i)]=s.useEvolution ? float(std::pow(10.0,std::clamp(std::isfinite(gainDb) ? gainDb : 0.0,-12.0,12.0)/20.0)) : 1.0f;
            const double interpolated=s.mappingShift[size_t(lower)]+(coordinate-lower)*(s.mappingShift[size_t(higher)]-s.mappingShift[size_t(lower)]);
            const double evolutionShift=s.useEvolution ? std::clamp(std::isfinite(interpolated) ? interpolated : 0.0,-1.0,1.0) : 0.0;
            const double shift=evolutionShift-(std::clamp(std::isfinite(s.formantSemitones) ? double(s.formantSemitones) : 0.0,-12.0,12.0)+std::clamp(interp(s.bandShift),-12.0,12.0))/12.0;
            mappingSmooth[size_t(i)]+=slew*(shift-mappingSmooth[size_t(i)]);
            const double aw=6.283185307179586*std::clamp(freq*std::pow(2.0,mappingSmooth[size_t(i)]),30.0,sampleRate*0.45)/sampleRate;
            const double detectorBandQ=detectorQ/widthScaleSmooth[size_t(i)];
            const double aa=std::sin(aw)*configuredAnalysis/(2*detectorBandQ), ai=1.0/(1+aa);
            analysisCoeff[size_t(i)]={aa*ai,-aa*ai,-2*std::cos(aw)*ai,(1-aa)*ai};
        }
    }
    static float unit(float x) noexcept
    {
        return std::isfinite(x) ? std::max(0.0f, std::min(1.0f, x)) : 0.0f;
    }
    static float safeAudio(float x) noexcept
    {
        return std::isfinite(x) ? std::max(-16.0f, std::min(16.0f, x)) : 0.0f;
    }
    static double frequency(int note) noexcept
    {
        return 440.0 * std::pow(2.0, (double(note) - 69.0) / 12.0);
    }
    void removeHeld(int note) noexcept
    {
        for (int i = 0; i < heldCount; ++i)
            if (held[i] == note)
            {
                for (int j = i + 1; j < heldCount; ++j) held[j - 1] = held[j];
                --heldCount;
                break;
            }
    }
    void updateMidiFrequency() noexcept
    {
        if (heldCount) midiFrequency = frequency(held[heldCount - 1]);
    }
    float oscillator(Channel& c,double hz,Settings::Waveform wave) const noexcept
    { return oscillatorPhase(c.phase,c.rng,hz,wave); }
    float oscillatorPhase(double& currentPhase,std::uint32_t& rng, double hz, Settings::Waveform wave,double phaseOffset=0.0) const noexcept
    {
        constexpr double twoPi = 6.28318530717958647692;
        double phase = currentPhase+phaseOffset;
        if(phase>=1.0) phase-=1.0;
        const double normalizedFrequency=hz/sampleRate;
        const double step = std::min(normalizedFrequency, 0.49);
        currentPhase += step;
        if (currentPhase >= 1.0) currentPhase -= 1.0;
        // Never clamp an ultrasonic oscillator into a loud, wrong-pitched tone.
        // Smooth its disappearance before Nyquist; noise has no pitched partial.
        const double position=std::clamp((0.5-normalizedFrequency)/0.05,0.0,1.0);
        const double fundamentalFade=position*position*(3.0-2.0*position);
        switch (wave)
        {
            case Settings::Waveform::Square:
            {
                const double shifted = phase < 0.5 ? phase + 0.5 : phase - 0.5;
                return float(fundamentalFade*((phase < 0.5 ? 1.0 : -1.0)
                             + polyBlep(phase, step) - polyBlep(shifted, step)));
            }
            case Settings::Waveform::Triangle:
            case Settings::Waveform::SoftSaw:
            case Settings::Waveform::SoftSquare:
            case Settings::Waveform::Organ:
            case Settings::Waveform::Fifth:
            {
                // Limited additive harmonics; omit partials above Nyquist.
                if(normalizedFrequency>=0.5) return 0.0f;
                double value=0;
                for(int harmonic=1;harmonic<=7;++harmonic) {
                    if(normalizedFrequency*harmonic>=0.5) break;
                    double weight=0;
                    if(wave==Settings::Waveform::Triangle && (harmonic&1)) weight=((harmonic%4)==1 ? 0.81 : -0.81)/(harmonic*harmonic);
                    else if(wave==Settings::Waveform::SoftSaw) weight=0.5/double(harmonic);
                    else if(wave==Settings::Waveform::SoftSquare && (harmonic&1)) weight=0.75/double(harmonic);
                    else if(wave==Settings::Waveform::Organ) weight=harmonic==1 ? 0.55 : harmonic==2 ? 0.25 : harmonic==3 ? 0.15 : 0.0;
                    else if(wave==Settings::Waveform::Fifth) weight=harmonic==1 ? 0.7 : harmonic==3 ? 0.3 : 0.0;
                    // Fade partials over the top 10% of the Nyquist range so
                    // pitch bends do not abruptly add or remove a harmonic.
                    const double position=std::clamp((0.5-normalizedFrequency*harmonic)/0.05,0.0,1.0);
                    const double fade=position*position*(3.0-2.0*position);
                    if(weight!=0) value+=weight*fade*std::sin(twoPi*phase*harmonic);
                }
                return float(value);
            }
            case Settings::Waveform::Pulse25:
            {
                const double shifted=phase<0.25 ? phase+0.75 : phase-0.25;
                return float(fundamentalFade*((phase<0.25 ? 1.0 : -1.0)+0.5+polyBlep(phase,step)-polyBlep(shifted,step))/1.5);
            }
            case Settings::Waveform::Sine: return float(fundamentalFade*std::sin(twoPi * phase));
            case Settings::Waveform::Noise:
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                return float(double(rng) * (2.0 / 4294967295.0) - 1.0);
            default: return float(fundamentalFade*(2.0 * phase - 1.0 - polyBlep(phase, step)));
        }
    }
    void follow(float magnitude, float& envelope) const noexcept
    {
        envelope += (magnitude > envelope ? attack : release) * (magnitude - envelope);
        if (envelope < 1.0e-20f) envelope = 0.0f;
    }
    static double polyBlep(double phase, double step) noexcept
    {
        if (step <= 0.0) return 0.0;
        if (phase < step)
        {
            const double t = phase / step;
            return t + t - t * t - 1.0;
        }
        if (phase > 1.0 - step)
        {
            const double t = (phase - 1.0) / step;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }
    static float filter(float x, const Coeff& k, FilterState& s) noexcept
    {
        const double y = k.b0 * x + s.z1;
        s.z1 = -k.a1 * y + s.z2;
        s.z2 = k.b2 * x - k.a2 * y;
        if (std::abs(s.z1) < 1.0e-20f) s.z1 = 0.0f;
        if (std::abs(s.z2) < 1.0e-20f) s.z2 = 0.0f;
        return float(y);
    }
};




































