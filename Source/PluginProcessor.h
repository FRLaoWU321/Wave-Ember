#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Evolution.h"
#include "VoiceFusion.h"
#include "SpectralControls.h"
#include "OutputSoftClip.h"
#include "LowBandPreserver.h"
#include "DirectDynamics.h"
#include "ControlEditing.h"

class WaveEmberProcessor final : public juce::AudioProcessor
{
public:
 WaveEmberProcessor();
 void prepareToPlay(double,int) override;
 void releaseResources() override {}
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
 void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
 bool lastBlockWasBypassed() const noexcept {return reportedBypass.load(std::memory_order_relaxed);}
 bool isBusesLayoutSupported(const BusesLayout&) const override;
 juce::AudioProcessorEditor* createEditor() override;
 bool hasEditor() const override { return true; }
 const juce::String getName() const override { return "Wave Ember"; }
 bool acceptsMidi() const override { return true; }
 bool producesMidi() const override { return false; }
 bool isMidiEffect() const override { return false; }
 double getTailLengthSeconds() const override;
 int getNumPrograms() override { return 1; }
 int getCurrentProgram() override { return 0; }
 void setCurrentProgram(int) override {}
 const juce::String getProgramName(int) override { return {}; }
 void changeProgramName(int,const juce::String&) override {}
 void getStateInformation(juce::MemoryBlock&) override;
 void setStateInformation(const void*,int) override;
 juce::AudioProcessorValueTreeState& parameters() noexcept { return params; }
 ControlEditHistory& editHistory() noexcept { return controlHistory; }
 bool lowKeepAppliesToSource(int source) const noexcept { return source==4 || legacyLowKeepAllSources.load(std::memory_order_relaxed); }
 // Single consumer (editor thread) only; preserve frames arriving after this snapshot.
 void discardSpectrumHistory() noexcept {spectrumFifo.finishedRead(spectrumFifo.getNumReady());}
 int readSpectrumSamples(float* left,float* right,int maximum) noexcept;
 void readFilterCoefficients(float* dst) const noexcept;
 int readVocoderEnvelopes(float* dst) const noexcept;
 float getSidechainPeak() const noexcept { return sidechainPeak.load(std::memory_order_relaxed); }
 std::uint64_t getSidechainSignalSequence() const noexcept { return sidechainSignalSequence.load(std::memory_order_acquire); }
 float getGuardReduction() const noexcept {return displayedGuardReduction.load(std::memory_order_relaxed);}
 int getLowAutoStatus() const noexcept {return lowAutoStatus.load(std::memory_order_relaxed);}
 bool isSidechainEnabled() const noexcept { return sidechainEnabled.load(std::memory_order_relaxed); }
 bool isStabilizerBoostLimited() const noexcept { return stabilizerBoostLimited.load(std::memory_order_relaxed); }
 float getInputPeak() const noexcept { return inputPeak.load(std::memory_order_relaxed); }
 float getOutputPeak() const noexcept { return outputPeak.load(std::memory_order_relaxed); }
 std::uint64_t getMeterSequence() const noexcept { return meterSequence.load(std::memory_order_acquire); }
 std::uint64_t getInputOverSequence() const noexcept { return inputOverSequence.load(std::memory_order_relaxed); }
 std::uint64_t getOutputOverSequence() const noexcept { return outputOverSequence.load(std::memory_order_relaxed); }
private:
 static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
 juce::AudioProcessorValueTreeState params;
 ControlEditHistory controlHistory;
 Evolution evolution;
 VoiceFusion voiceFusion;
 SpectralControls spectralControls;
 OutputSoftClip softClipper;
 LowBandPreserver lowBandPreserver;
 DirectDynamics directDynamics;
 std::atomic<float>* bands; std::atomic<float>* depth; std::atomic<float>* rate;
 std::atomic<float>* motion; std::atomic<float>* link; std::atomic<float>* variation;
 std::atomic<float>* mix; std::atomic<float>* mode; std::atomic<float>* loopBeats;
 std::atomic<float>* stabilize; std::atomic<float>* output;
 std::atomic<float>* lowPreserve; std::atomic<float>* lowCutoff; std::atomic<float>* lowPolarity; std::atomic<float>* lowAuto; std::atomic<float>* lowAware; std::atomic<float>* directDynamicsAmount; std::atomic<float>* directGuard; std::atomic<float>* directSmooth;
 std::atomic<float>* analysisGain; std::atomic<float>* analysisHP; std::atomic<float>* analysisLP; std::atomic<float>* analysisDrive; std::atomic<float>* transientMix; std::atomic<float>* wetWidth;
 std::atomic<float>* envelopeLink;
 std::atomic<float>* monitorMode;
 std::atomic<float>* sidechainRole;
 std::atomic<float>* soloFrequency;
 std::atomic<float>* carrierDrive; std::atomic<float>* carrierFold; std::atomic<float>* carrierCrush; std::atomic<float>* carrierRate; std::atomic<float>* carrierRing; std::atomic<float>* carrierRingHz;
 std::atomic<float>* synthesisShift;
 std::atomic<float>* stabilizeRange; std::atomic<float>* stabilizeTime;
 std::atomic<float>* outputClip; std::atomic<float>* clipCeiling;
 std::atomic<float>* clipQuality;
 std::atomic<float>* transientCutoff; std::atomic<float>* transientRelease; std::atomic<float>* transientSensitivity;
 std::atomic<float>* unvoicedMix; std::atomic<float>* unvoicedCutoff; std::atomic<float>* unvoicedThreshold;
 std::atomic<float>* carrierPass; std::atomic<float>* carrierPassLP; std::atomic<float>* passContour; std::atomic<float>* passContourDepth; std::atomic<float>* noiseContour; std::atomic<float>* noiseCutoff; std::atomic<float>* noiseRateComp;
 std::atomic<float>* sustainPedal; std::atomic<float>* sostenutoPedal; std::atomic<float>* softDepth; std::atomic<float>* wheelToUnison; std::atomic<float>* pressureDepth; std::atomic<float>* bendSlew;
 std::atomic<float>* voiceAttack; std::atomic<float>* voiceDecay; std::atomic<float>* voiceSustain; std::atomic<float>* voiceRelease; std::atomic<float>* velocitySensitivity; std::atomic<float>* bendRange;
 std::atomic<float>* carrierUnison; std::atomic<float>* carrierDetune; std::atomic<float>* carrierBlend; std::atomic<float>* carrierSpread; std::atomic<float>* carrierSub; std::atomic<float>* carrierSubOct;
 std::atomic<float>* carrierOctave; std::atomic<float>* carrierFine; std::atomic<float>* carrierGain; std::atomic<float>* carrierHP; std::atomic<float>* carrierLP; std::atomic<float>* carrierPhase;
 std::atomic<float>* sourceMode; std::atomic<float>* sourceWave; std::atomic<float>* sourceBank; std::atomic<float>* sourcePitch;
 std::atomic<float>* fusionMode; std::atomic<float>* fusionBlend; std::atomic<float>* color;
 std::atomic<float>* evolveStyle;
 std::atomic<float>* vocFreeze;
 std::atomic<float>* modPass; std::atomic<float>* modHighpass; std::atomic<float>* analysisWidth; std::atomic<float>* gateDb;
 std::atomic<float>* envelopeMode; std::atomic<float>* formant; std::atomic<float>* carrierNoise; std::atomic<float>* filterOrder;
 std::atomic<float>* vocBands; std::atomic<float>* vocWidth; std::atomic<float>* vocAttack; std::atomic<float>* vocRelease; std::atomic<float>* vocHold;
 double vocoderTime=0;
 std::uint64_t vocoderSampleCounter=0; double lastLoopControlBucket=-1.0; std::array<float,12> cachedGain {}, cachedMapping {};
 std::array<std::atomic<float>*,Evolution::maxBands> bandDepth{},bandMotion{},bandRate{},bandEq{},bandGate{},bandBalance{},bandAttack{},bandRelease{},bandHold{},bandWidth{},bandShift{},bandSaturation{};
 std::atomic<bool> legacyEngine { false }, legacyLowKeepAllSources { false };
 std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, sidechainPeak { 0.0f };
 std::atomic<std::uint64_t> meterSequence { 0 }, inputOverSequence { 0 }, outputOverSequence { 0 }, sidechainSignalSequence { 0 };
 std::atomic<bool> sidechainEnabled { false }, stabilizerBoostLimited { false };
 std::atomic<int> lowAutoStatus {0};
 std::atomic<float> displayedGuardReduction {0};
 float guardReductionHold=0;
 juce::AbstractFifo spectrumFifo { 8192 };
 std::array<float,8192> spectrumSamples {}, spectrumRightSamples {};
 std::array<std::atomic<float>,Evolution::maxBands*5> displayedCoefficients {};
 std::atomic<unsigned> responseSequence { 0 };
 std::array<std::atomic<float>,48> vocoderEnvelopes {}; std::atomic<int> envelopeCount { 0 };
 juce::SmoothedValue<float> mixSmooth, outputSmooth, stabilizeSmooth, engineMixSmooth, directRoutingSmooth;
 float previousWetGain=1.0f;
 int lastVocoderSource=4; bool engineMixInitialized=false;
 juce::SmoothedValue<float> monitorAnalysisSmooth, monitorCarrierSmooth;
 juce::SmoothedValue<float> sidechainRoleSmooth;
 juce::SmoothedValue<float> monitorSoloSmooth, soloPositionSmooth;
 juce::SmoothedValue<float> outputClipSmooth, clipCeilingSmooth;
 juce::SmoothedValue<float> clipQualitySmooth;
 double sampleRateHz=48000.0, fallbackBeat=0.0;
 bool haveTransport=false, previousPlaying=false, previousPpqValid=false;
 bool bypassProcessing=false;
 std::atomic<bool> reportedBypass{false};
 double expectedPpq=0.0,previousBeatIncrement=0.0;
 int previousBlockLength=0;
 bool previousSamplePositionValid=false; juce::int64 expectedSamplePosition=0;
 float inPower=0.0f, wetPower=0.0f, compensatedGain=1.0f;
 float quickInputPower=0.0f, quickWetPower=0.0f, slowInputPower=0.0f, slowWetPower=0.0f, releaseBalanceGain=1.0f;
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveEmberProcessor)
};
























