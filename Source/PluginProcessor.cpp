#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <limits>

namespace {
// Some hosts write fractional normalized values even for a discrete switch.
// Report the same canonical value that APVTS serializes and the DSP uses.
class CanonicalBoolParameter final : public juce::AudioParameterBool {
public:
 using juce::AudioParameterBool::AudioParameterBool;
 float getValue() const override { return get() ? 1.0f : 0.0f; }
};
}

WaveEmberProcessor::WaveEmberProcessor()
: AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
                 .withInput("Sidechain",juce::AudioChannelSet::stereo(),false)
                 .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
  params(*this,nullptr,"WaveEmber",makeLayout())
{
 for(int i=0;i<Evolution::maxBands;++i) displayedCoefficients[size_t(i*5)].store(1.0f,std::memory_order_relaxed);
 bands=params.getRawParameterValue("bands"); depth=params.getRawParameterValue("depth");
 rate=params.getRawParameterValue("rate"); motion=params.getRawParameterValue("motion");
 link=params.getRawParameterValue("link"); variation=params.getRawParameterValue("variation");
 mix=params.getRawParameterValue("mix"); mode=params.getRawParameterValue("mode");
 loopBeats=params.getRawParameterValue("loopBeats");
 stabilize=params.getRawParameterValue("stabilize"); output=params.getRawParameterValue("output");
 lowPreserve=params.getRawParameterValue("lowPreserve"); lowCutoff=params.getRawParameterValue("lowCutoff"); lowPolarity=params.getRawParameterValue("lowPolarity"); lowAuto=params.getRawParameterValue("lowAuto"); lowAware=params.getRawParameterValue("lowAware"); directDynamicsAmount=params.getRawParameterValue("directDynamics"); directGuard=params.getRawParameterValue("directGuard"); directSmooth=params.getRawParameterValue("directSmooth");
 analysisGain=params.getRawParameterValue("analysisGain"); analysisHP=params.getRawParameterValue("analysisHP"); analysisLP=params.getRawParameterValue("analysisLP"); analysisDrive=params.getRawParameterValue("analysisDrive"); transientMix=params.getRawParameterValue("transientMix"); wetWidth=params.getRawParameterValue("wetWidth");
 envelopeLink=params.getRawParameterValue("envelopeLink");
 monitorMode=params.getRawParameterValue("monitorMode");
 sidechainRole=params.getRawParameterValue("sidechainRole");
 soloFrequency=params.getRawParameterValue("soloFrequency");
 carrierDrive=params.getRawParameterValue("carrierDrive"); carrierFold=params.getRawParameterValue("carrierFold"); carrierCrush=params.getRawParameterValue("carrierCrush"); carrierRate=params.getRawParameterValue("carrierRate"); carrierRing=params.getRawParameterValue("carrierRing"); carrierRingHz=params.getRawParameterValue("carrierRingHz");
 synthesisShift=params.getRawParameterValue("synthesisShift");
 stabilizeRange=params.getRawParameterValue("stabilizeRange"); stabilizeTime=params.getRawParameterValue("stabilizeTime");
 outputClip=params.getRawParameterValue("outputClip"); clipCeiling=params.getRawParameterValue("clipCeiling");
 clipQuality=params.getRawParameterValue("clipQuality");
 transientCutoff=params.getRawParameterValue("transientCutoff"); transientRelease=params.getRawParameterValue("transientRelease"); transientSensitivity=params.getRawParameterValue("transientSensitivity");
 unvoicedMix=params.getRawParameterValue("unvoicedMix"); unvoicedCutoff=params.getRawParameterValue("unvoicedCutoff"); unvoicedThreshold=params.getRawParameterValue("unvoicedThreshold");
 gateDb=params.getRawParameterValue("gateDb"); analysisWidth=params.getRawParameterValue("analysisWidth");
 modPass=params.getRawParameterValue("modPass"); modHighpass=params.getRawParameterValue("modHighpass");
 carrierPass=params.getRawParameterValue("carrierPass"); carrierPassLP=params.getRawParameterValue("carrierPassLP"); passContour=params.getRawParameterValue("passContour");
 passContourDepth=params.getRawParameterValue("passContourDepth"); noiseContour=params.getRawParameterValue("noiseContour"); noiseCutoff=params.getRawParameterValue("noiseCutoff"); noiseRateComp=params.getRawParameterValue("noiseRateComp");
 sustainPedal=params.getRawParameterValue("sustainPedal"); sostenutoPedal=params.getRawParameterValue("sostenutoPedal"); softDepth=params.getRawParameterValue("softDepth");
 wheelToUnison=params.getRawParameterValue("wheelToUnison"); pressureDepth=params.getRawParameterValue("pressureDepth"); bendSlew=params.getRawParameterValue("bendSlew");
 voiceAttack=params.getRawParameterValue("voiceAttack"); voiceDecay=params.getRawParameterValue("voiceDecay"); voiceSustain=params.getRawParameterValue("voiceSustain");
 voiceRelease=params.getRawParameterValue("voiceRelease"); velocitySensitivity=params.getRawParameterValue("velocitySensitivity"); bendRange=params.getRawParameterValue("bendRange");
 carrierUnison=params.getRawParameterValue("carrierUnison"); carrierDetune=params.getRawParameterValue("carrierDetune"); carrierBlend=params.getRawParameterValue("carrierBlend");
 carrierSpread=params.getRawParameterValue("carrierSpread"); carrierSub=params.getRawParameterValue("carrierSub"); carrierSubOct=params.getRawParameterValue("carrierSubOct");
 carrierOctave=params.getRawParameterValue("carrierOctave"); carrierFine=params.getRawParameterValue("carrierFine"); carrierGain=params.getRawParameterValue("carrierGain");
 carrierHP=params.getRawParameterValue("carrierHP"); carrierLP=params.getRawParameterValue("carrierLP"); carrierPhase=params.getRawParameterValue("carrierPhase");
 sourceBank=params.getRawParameterValue("sourceBank");
 sourceMode=params.getRawParameterValue("sourceMode"); sourceWave=params.getRawParameterValue("sourceWave");
 sourcePitch=params.getRawParameterValue("sourcePitch"); fusionMode=params.getRawParameterValue("fusionMode");
 fusionBlend=params.getRawParameterValue("fusionBlend"); color=params.getRawParameterValue("color");
 evolveStyle=params.getRawParameterValue("evolveStyle");
 vocFreeze=params.getRawParameterValue("vocFreeze");
 envelopeMode=params.getRawParameterValue("envelopeMode"); formant=params.getRawParameterValue("formant");
 carrierNoise=params.getRawParameterValue("carrierNoise"); filterOrder=params.getRawParameterValue("filterOrder");
 vocBands=params.getRawParameterValue("vocBands"); vocWidth=params.getRawParameterValue("vocWidth");
 vocAttack=params.getRawParameterValue("vocAttack"); vocRelease=params.getRawParameterValue("vocRelease"); vocHold=params.getRawParameterValue("vocHold");
 for(int i=0;i<Evolution::maxBands;++i) {
  auto suffix=juce::String(i+1);
  bandDepth[size_t(i)]=params.getRawParameterValue("bandDepth"+suffix);
  bandMotion[size_t(i)]=params.getRawParameterValue("bandMotion"+suffix);
  bandRate[size_t(i)]=params.getRawParameterValue("bandRate"+suffix);
  bandEq[size_t(i)]=params.getRawParameterValue("bandEq"+suffix);
  bandGate[size_t(i)]=params.getRawParameterValue("bandGate"+suffix);
  bandBalance[size_t(i)]=params.getRawParameterValue("bandBalance"+suffix);
  bandAttack[size_t(i)]=params.getRawParameterValue("bandAttack"+suffix);
  bandRelease[size_t(i)]=params.getRawParameterValue("bandRelease"+suffix);
  bandHold[size_t(i)]=params.getRawParameterValue("bandHold"+suffix);
  bandWidth[size_t(i)]=params.getRawParameterValue("bandWidth"+suffix); bandShift[size_t(i)]=params.getRawParameterValue("bandShift"+suffix); bandSaturation[size_t(i)]=params.getRawParameterValue("bandSaturation"+suffix);
 }
}
juce::AudioProcessorValueTreeState::ParameterLayout WaveEmberProcessor::makeLayout()
{
 using namespace juce;
 AudioProcessorValueTreeState::ParameterLayout p;
 // Parameter IDs and version hints used by 0.2.0 must remain unchanged.
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"bands",1},"Bands",2,12,6));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"depth",1},"Evolution Depth",NormalisableRange<float>(0,1),0.25f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"rate",1},"Rate (Hz)",NormalisableRange<float>(0.01f,1.0f,0.001f,0.4f),0.12f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"motion",1},"Frequency Motion",NormalisableRange<float>(0,1),0.2f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"link",1},"Band Link",NormalisableRange<float>(0,1),0.0f));
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"variation",1},"Variation",1,1000,1));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"mix",1},"Mix",NormalisableRange<float>(0,1),1.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"mode",1},"Mode",StringArray{"Free","Host Loop"},0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"loopBeats",1},"Loop Length",StringArray{"1 Beat","2 Beats","4 Beats","8 Beats","16 Beats"},2));
 for(int i=1;i<=Evolution::maxBands;++i) {
  auto n=String(i);
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandDepth"+n,1},"Band "+n+" Depth",NormalisableRange<float>(0,2,0.01f),1.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandMotion"+n,1},"Band "+n+" Motion",NormalisableRange<float>(0,2,0.01f),1.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandWidth"+n,1},"Band "+n+" Width",NormalisableRange<float>(0.25f,4.0f,0.01f),1.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandShift"+n,1},"Band "+n+" Mod Shift (semitones)",NormalisableRange<float>(-12,12,0.1f),0.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandSaturation"+n,1},"Band "+n+" Envelope Saturation",NormalisableRange<float>(0,1,0.01f),0.0f));
  for(const auto* name : {"bandAttack","bandRelease","bandHold"})
   p.add(std::make_unique<AudioParameterFloat>(ParameterID{String(name)+n,1},String("Band ")+n+" "+name+" Scale",NormalisableRange<float>(0.25f,4.0f,0.01f),1.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandBalance"+n,1},"Band "+n+" Stereo Balance",NormalisableRange<float>(-1,1,0.01f),0.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandGate"+n,1},"Band "+n+" Gate Offset (dB)",NormalisableRange<float>(-12,12,0.1f),0.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandEq"+n,1},"Band "+n+" Gain (dB)",NormalisableRange<float>(-24,12,0.1f),0.0f));
  p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bandRate"+n,1},"Band "+n+" Rate",NormalisableRange<float>(0.5f,4,0.01f),1.0f));
 }
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"stabilize",1},"Loudness Stability",NormalisableRange<float>(0,1),0.7f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"output",1},"Output (dB)",NormalisableRange<float>(-24,12,0.1f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sourceMode",1},"Carrier Source",StringArray{"Evolution Only","Internal Auto","Internal MIDI","Sidechain","Input / Direct"},4));
 // Keep the four existing choice values, but expose every bank's meaning to hosts.
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sourceWave",1},"Waveform",StringArray{
  "Saw / Triangle / Pulse 25%", "Square / Soft Saw / Fifth",
  "Sine / Soft Square / Sine", "Noise / Organ / Noise"},0));
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"sourcePitch",1},"Auto Pitch",24,84,48));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"fusionMode",1},"Interaction",StringArray{"Vocode","Fusion"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"fusionBlend",1},"Fusion Blend",NormalisableRange<float>(0,1),1.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"color",1},"Color",NormalisableRange<float>(0,1),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"evolveStyle",1},"Evolution Style",StringArray{"Flow","Rhythm","Mutation"},0));
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"vocBands",1},"Vocoder Bands",8,48,24));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"vocWidth",1},"Vocoder Bandwidth",NormalisableRange<float>(0.5f,2.0f),1.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"vocAttack",1},"Attack (ms)",NormalisableRange<float>(0.2f,200.0f,0.1f,0.4f),5.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"vocRelease",1},"Release (ms)",NormalisableRange<float>(5.0f,1000.0f,0.1f,0.4f),80.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"vocHold",1},"Hold (ms)",NormalisableRange<float>(0.0f,500.0f),0.0f));
 p.add(std::make_unique<CanonicalBoolParameter>(ParameterID{"vocFreeze",1},"Freeze Modulator",false));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"envelopeMode",1},"Envelope Detector",StringArray{"Peak","RMS"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"formant",1},"Formant (semitones)",NormalisableRange<float>(-12.0f,12.0f,0.1f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierNoise",1},"Carrier Noise",NormalisableRange<float>(0.0f,1.0f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"filterOrder",1},"Band Detail",StringArray{"Broad","Detailed","Full Coverage","Even Coverage"},3));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"modPass",1},"Modulator Pass",NormalisableRange<float>(0,1),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"modHighpass",1},"Modulator Highpass (Hz)",NormalisableRange<float>(100,12000,1,0.4f),4000.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"analysisWidth",1},"Modulator Bandwidth",NormalisableRange<float>(0.25f,4.0f,0.01f,0.5f),1.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"gateDb",1},"Modulator Gate (dB)",NormalisableRange<float>(-90,-24,0.1f),-90.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sourceBank",1},"Carrier Bank",StringArray{"Classic","Warm","Digital"},0));
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"carrierOctave",1},"Carrier Octave",-2,2,0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierFine",1},"Carrier Fine (cents)",NormalisableRange<float>(-100,100,1),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierGain",1},"Carrier Gain (dB)",NormalisableRange<float>(-24,12,0.1f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierHP",1},"Carrier Highpass (Hz)",NormalisableRange<float>(0,8000,1,0.4f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierLP",1},"Carrier Lowpass (Hz)",NormalisableRange<float>(0,20000,1,0.4f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierPhase",1},"Carrier Stereo Phase (degrees)",NormalisableRange<float>(0,180,1),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"carrierUnison",1},"Carrier Unison",StringArray{"Off","On"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierDetune",1},"Unison Detune (cents)",NormalisableRange<float>(0,50,0.1f),10.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierBlend",1},"Unison Blend",NormalisableRange<float>(0,1,0.01f),0.5f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierSpread",1},"Unison Stereo Spread",NormalisableRange<float>(0,1,0.01f),0.5f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierSub",1},"Sub Oscillator Level",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"carrierSubOct",1},"Sub Oscillator Octave",StringArray{"-1 Octave","-2 Octaves"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"voiceAttack",1},"MIDI Carrier Attack (ms)",NormalisableRange<float>(1,5000,0.1f,0.35f),5.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"voiceDecay",1},"MIDI Carrier Decay (ms)",NormalisableRange<float>(1,5000,0.1f,0.35f),100.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"voiceSustain",1},"MIDI Carrier Sustain",NormalisableRange<float>(0,1,0.01f),1.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"voiceRelease",1},"MIDI Carrier Release (ms)",NormalisableRange<float>(1,5000,0.1f,0.35f),15.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"velocitySensitivity",1},"MIDI Velocity Sensitivity",NormalisableRange<float>(0,1,0.01f),1.0f));
 p.add(std::make_unique<AudioParameterInt>(ParameterID{"bendRange",1},"MIDI Pitch Bend Range (semitones)",0,24,2));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sustainPedal",1},"MIDI Sustain Pedal",StringArray{"Off","On"},0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sostenutoPedal",1},"MIDI Sostenuto Pedal",StringArray{"Off","On"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"softDepth",1},"MIDI Soft Pedal Depth",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"wheelToUnison",1},"Mod Wheel to Unison",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"pressureDepth",1},"Channel Pressure Gain",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"bendSlew",1},"Pitch Bend Smoothing (ms)",NormalisableRange<float>(0,200,0.1f),5.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierPass",1},"Carrier Pass",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierPassLP",1},"Carrier Pass Lowpass (Hz)",NormalisableRange<float>(0,20000,1,0.4f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"passContour",1},"Modulator Pass Contour",StringArray{"Off","Input Highs","Carrier"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"passContourDepth",1},"Pass Contour Depth",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"noiseContour",1},"Noise Contour",StringArray{"Off","Input Highs","Carrier"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"noiseCutoff",1},"Noise Highpass (Hz)",NormalisableRange<float>(500,12000,1,0.5f),2500.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"analysisGain",1},"Analysis Gain (dB)",NormalisableRange<float>(-24,24,0.1f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"analysisHP",1},"Analysis Highpass (Hz)",NormalisableRange<float>(0,12000,1,0.4f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"analysisLP",1},"Analysis Lowpass (Hz)",NormalisableRange<float>(0,20000,1,0.4f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"analysisDrive",1},"Analysis Drive",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"transientMix",1},"Transient Detail",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"wetWidth",1},"Wet Stereo Width",NormalisableRange<float>(0,2,0.01f),1.0f));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"envelopeLink",1},"Stereo Envelope Link",NormalisableRange<float>(0,1,0.01f),0.0f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"monitorMode",1},"Wet Monitor",StringArray{"Vocoder","Analysis","Carrier"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"transientCutoff",1},"Transient Highpass (Hz)",NormalisableRange<float>(500,10000,1,0.5f),2000));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"transientRelease",1},"Transient Window (ms)",NormalisableRange<float>(20,400,1,0.5f),80));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"transientSensitivity",1},"Transient Sensitivity",NormalisableRange<float>(1,12,0.1f),6));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"unvoicedMix",1},"Unvoiced Detail",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"unvoicedCutoff",1},"Unvoiced Highpass (Hz)",NormalisableRange<float>(1000,12000,1,0.5f),4000));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"unvoicedThreshold",1},"Unvoiced Threshold",NormalisableRange<float>(0.1f,1,0.01f),0.5f));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"sidechainRole",1},"Sidechain Role",StringArray{"Carrier","Modulator"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"soloFrequency",1},"Band Solo Frequency (Hz)",NormalisableRange<float>(0,12000,1,0.4f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierDrive",1},"Carrier Drive",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierFold",1},"Carrier Fold",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierCrush",1},"Carrier Bit Reduction",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierRate",1},"Carrier Sample Hold",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierRing",1},"Carrier Ring Mix",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"carrierRingHz",1},"Carrier Ring Frequency (Hz)",NormalisableRange<float>(0,2000,1,0.4f),80));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"synthesisShift",1},"Carrier Band Shift (semitones)",NormalisableRange<float>(-12,12,0.1f),0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"stabilizeRange",1},"Stabilizer Maximum Boost",StringArray{"2x / +6 dB","4x / +12 dB","8x / +18 dB"},0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"stabilizeTime",1},"Stabilizer Response",StringArray{"Fast","Normal","Slow"},1));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"outputClip",1},"Output Soft Clip",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"clipCeiling",1},"Soft Clip Ceiling (dB)",NormalisableRange<float>(-12,0,0.1f),0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"clipQuality",1},"Soft Clip Mode",StringArray{"Standard","Anti-alias"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"lowPreserve",1},"Low Frequency Preserve",NormalisableRange<float>(0,1,0.01f),1));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"lowCutoff",1},"Low Preserve Cutoff (Hz)",NormalisableRange<float>(40,300,1),120));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"lowPolarity",1},"Low Preserve Polarity",StringArray{"Normal","Inverted"},0));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"directDynamics",1},"Direct Dynamics",NormalisableRange<float>(0,1,0.01f),1));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"lowAuto",1},"Low Auto Polarity",StringArray{"Off","Auto"},1));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"directGuard",1},"Direct Dynamics Guard",NormalisableRange<float>(0,1,0.01f),1));
 p.add(std::make_unique<AudioParameterFloat>(ParameterID{"directSmooth",1},"Direct Dynamics Smoothing",NormalisableRange<float>(0,1,0.01f),0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"noiseRateComp",1},"Noise Rate Compensation",StringArray{"Off","On"},0));
 p.add(std::make_unique<AudioParameterChoice>(ParameterID{"lowAware",1},"Low Auto Focus",StringArray{"Classic","Low Focus"},0));
 return p;
}
void WaveEmberProcessor::prepareToPlay(double sr,int)
{
 reportedBypass.store(false,std::memory_order_relaxed);
 sampleRateHz=sr>0?sr:48000.0; fallbackBeat=0; haveTransport=false; previousPlaying=false; previousPpqValid=false; previousSamplePositionValid=false; vocoderTime=0; vocoderSampleCounter=0; lastLoopControlBucket=-1.0; cachedGain.fill(0); cachedMapping.fill(0);
 evolution.prepare(sampleRateHz); voiceFusion.prepare(sampleRateHz); spectralControls.prepare(sampleRateHz); lowBandPreserver.prepare(sampleRateHz); directDynamics.prepare(sampleRateHz); lowAutoStatus.store(0,std::memory_order_relaxed);displayedGuardReduction.store(0,std::memory_order_relaxed);guardReductionHold=0;previousWetGain=1.0f;
 mixSmooth.reset(sampleRateHz,0.02); outputSmooth.reset(sampleRateHz,0.02); stabilizeSmooth.reset(sampleRateHz,0.05);
 engineMixSmooth.reset(sampleRateHz,0.02); directRoutingSmooth.reset(sampleRateHz,0.005);
 lastVocoderSource=4;engineMixInitialized=false;
 outputClipSmooth.reset(sampleRateHz,0.02);clipCeilingSmooth.reset(sampleRateHz,0.02);
 clipQualitySmooth.reset(sampleRateHz,0.02);clipQualitySmooth.setCurrentAndTargetValue(clipQuality->load()>0.5f ? 1.0f : 0.0f);softClipper.reset();
 outputClipSmooth.setCurrentAndTargetValue(outputClip->load());clipCeilingSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(clipCeiling->load()));
 monitorAnalysisSmooth.reset(sampleRateHz,0.02); monitorCarrierSmooth.reset(sampleRateHz,0.02);
 monitorSoloSmooth.reset(sampleRateHz,0.02); soloPositionSmooth.reset(sampleRateHz,0.02);
 sidechainRoleSmooth.reset(sampleRateHz,0.02); sidechainRoleSmooth.setCurrentAndTargetValue(sidechainRole->load()>0.5f ? 1.0f : 0.0f);
 const bool soloInitially=soloFrequency->load()>0.5f;
 monitorAnalysisSmooth.setCurrentAndTargetValue(!soloInitially && monitorMode->load()==1 ? 1.0f : 0.0f); monitorCarrierSmooth.setCurrentAndTargetValue(!soloInitially && monitorMode->load()==2 ? 1.0f : 0.0f);
 monitorSoloSmooth.setCurrentAndTargetValue(soloInitially ? 1.0f : 0.0f);
 const double soloUpper=std::min(12000.0,sampleRateHz*0.42);
 const double soloHz=double(soloInitially ? soloFrequency->load() : 1000.0f);
 const double soloBase=juce::jlimit(80.0,soloUpper,soloHz/std::pow(2.0,double(synthesisShift->load())/12.0));
 soloPositionSmooth.setCurrentAndTargetValue(float(std::log(soloBase/80.0)/std::log(soloUpper/80.0)));
 mixSmooth.setCurrentAndTargetValue(mix->load());
 outputSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(output->load()));
 stabilizeSmooth.setCurrentAndTargetValue(stabilize->load());
 inPower=wetPower=0; compensatedGain=1; quickInputPower=quickWetPower=slowInputPower=slowWetPower=0; releaseBalanceGain=1; inputPeak=0; outputPeak=0; stabilizerBoostLimited.store(false,std::memory_order_relaxed); meterSequence.fetch_add(1,std::memory_order_release);
 setLatencySamples(0);
}
double WaveEmberProcessor::getTailLengthSeconds() const
{
 // Hosts may cache this value. MIDI notes can remain held indefinitely, and
 // frozen envelopes or an internal carrier pass can sustain without input.
 const int source=int(sourceMode->load(std::memory_order_relaxed));
 const bool sustainedCarrier=source==1 || source==3 || (source==4 && carrierNoise->load(std::memory_order_relaxed)>0.0f);
 if(source==2 || (sustainedCarrier && (monitorMode->load(std::memory_order_relaxed)>1.5f || vocFreeze->load(std::memory_order_relaxed)>0.5f || carrierPass->load(std::memory_order_relaxed)>0.0f || (fusionMode->load(std::memory_order_relaxed)<0.5f && fusionBlend->load(std::memory_order_relaxed)<1.0f))))
  return std::numeric_limits<double>::infinity();
 if(source==0) return 5.0; // Evolution and MOD PASS have only filter tails.
 float releaseScale=1.0f, holdScale=1.0f;
 for(const auto* parameter:bandRelease) releaseScale=std::max(releaseScale,parameter->load(std::memory_order_relaxed));
 for(const auto* parameter:bandHold) holdScale=std::max(holdScale,parameter->load(std::memory_order_relaxed));
 const double releaseMs=std::clamp(double(vocRelease->load(std::memory_order_relaxed)),5.0,1000.0);
 const double holdMs=std::clamp(double(vocHold->load(std::memory_order_relaxed)),0.0,500.0);
 // Fourteen envelope time constants plus a two-second filter/smoothing margin.
 return 2.0+0.001*holdMs*holdScale+0.014*releaseMs*releaseScale;
}
bool WaveEmberProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
 auto in=l.getMainInputChannelSet(), side=l.getChannelSet(true,1);
 return (in==juce::AudioChannelSet::mono() || in==juce::AudioChannelSet::stereo())
     && in==l.getMainOutputChannelSet()
     && (side.isDisabled() || side==juce::AudioChannelSet::mono() || side==juce::AudioChannelSet::stereo());
}
void WaveEmberProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi)
{
 // Hosts may deliver note-offs, pedal changes and transport jumps while
 // bypassed. Keep the same real-time state moving while outputting dry input.
 const juce::ScopedValueSetter<bool> scopedBypass(bypassProcessing,true);
 processBlock(buffer,midi);
}
void WaveEmberProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi)
{
 reportedBypass.store(bypassProcessing,std::memory_order_relaxed);
 juce::ScopedNoDenormals noDenormals;
 auto main=getBusBuffer(buffer,true,0);
 // Single-producer/single-consumer FIFO: copy dry input before writing output.
 int w1=0,n1=0,w2=0,n2=0;
 spectrumFifo.prepareToWrite(main.getNumSamples(),w1,n1,w2,n2);
 for(int j=0;j<n1+n2;++j) {
  const float left=main.getNumChannels()>0 ? main.getSample(0,j) : 0.0f;
  const float right=main.getNumChannels()>1 ? main.getSample(1,j) : left;
  const auto index=size_t(j<n1 ? w1+j : w2+j-n1);
  spectrumSamples[index]=std::isfinite(left)?left:0.0f;
  spectrumRightSamples[index]=std::isfinite(right)?right:0.0f;
 }
 spectrumFifo.finishedWrite(n1+n2);
 auto* sideBus=getBus(true,1);
 const bool sideEnabled=sideBus != nullptr && sideBus->isEnabled();
 auto side=sideEnabled ? getBusBuffer(buffer,true,1) : juce::AudioBuffer<float>();
 Evolution::Settings s;
 s.bands=int(bands->load()); s.depth=depth->load(); s.rate=rate->load();
 s.motion=motion->load(); s.link=link->load(); s.variation=int(variation->load());
 s.loop=mode->load()>0.5f; s.style=int(evolveStyle->load()); s.legacy=legacyEngine.load(std::memory_order_relaxed) && s.style==0;
 static constexpr double lengths[]={1,2,4,8,16};
 s.loopBeats=lengths[juce::jlimit(0,4,int(loopBeats->load()))];
 for(int i=0;i<Evolution::maxBands;++i) {
  auto j=size_t(i);
  s.bandDepth[j]=bandDepth[j]->load(); s.bandMotion[j]=bandMotion[j]->load(); s.bandRate[j]=bandRate[j]->load();
 }
 const int source=int(sourceMode->load());
 const bool renderVocoder=source!=0 && (source!=3 || sideEnabled);
 if(!engineMixInitialized) {
  engineMixSmooth.setCurrentAndTargetValue(renderVocoder ? 1.0f : 0.0f);
  directRoutingSmooth.setCurrentAndTargetValue(source==4 ? 1.0f : 0.0f);
  sidechainRoleSmooth.setCurrentAndTargetValue(source==3 && sideEnabled && sidechainRole->load()>0.5f ? 1.0f : 0.0f);
  engineMixInitialized=true;
 }
 if(renderVocoder) lastVocoderSource=source;
 const int dspSource=renderVocoder ? source : lastVocoderSource;
 engineMixSmooth.setTargetValue(renderVocoder ? 1.0f : 0.0f);
 sidechainRoleSmooth.setTargetValue(source==3 && sideEnabled && sidechainRole->load()>0.5f ? 1.0f : 0.0f);
 const int monitor=juce::jlimit(0,2,int(monitorMode->load()));
 const bool solo=renderVocoder && soloFrequency->load()>0.5f;
 monitorAnalysisSmooth.setTargetValue(renderVocoder && !solo && monitor==1 ? 1.0f : 0.0f);
 monitorCarrierSmooth.setTargetValue(renderVocoder && !solo && monitor==2 ? 1.0f : 0.0f);
 monitorSoloSmooth.setTargetValue(solo ? 1.0f : 0.0f);
 if(solo) { const double upper=std::min(12000.0,sampleRateHz*0.42), hz=double(soloFrequency->load())/std::pow(2.0,double(synthesisShift->load())/12.0), base=juce::jlimit(80.0,upper,hz); soloPositionSmooth.setTargetValue(float(std::log(base/80.0)/std::log(upper/80.0))); }
 const bool captureSolo=solo || monitorSoloSmooth.isSmoothing() || monitorSoloSmooth.getCurrentValue()>0.0f;
 SpectralControls::Settings sc; sc.gainDb=analysisGain->load(); sc.highpass=analysisHP->load(); sc.lowpass=analysisLP->load(); sc.drive=analysisDrive->load(); sc.transient=transientMix->load(); sc.width=wetWidth->load();
 sc.transientCutoff=transientCutoff->load(); sc.transientRelease=transientRelease->load(); sc.transientSensitivity=transientSensitivity->load(); sc.unvoicedMix=unvoicedMix->load(); sc.unvoicedCutoff=unvoicedCutoff->load(); sc.unvoicedThreshold=unvoicedThreshold->load(); spectralControls.set(sc); spectralControls.setAnalysisChannels(main.getNumChannels()); voiceFusion.setLayoutChannels(main.getNumChannels()); evolution.setLayoutChannels(main.getNumChannels()); softClipper.setLayoutChannels(main.getNumChannels());
 VoiceFusion::Settings vs;
 vs.source=dspSource==4 ? VoiceFusion::Settings::Source::Input : dspSource==2 ? VoiceFusion::Settings::Source::InternalMidi : dspSource==3 ? VoiceFusion::Settings::Source::Sidechain : VoiceFusion::Settings::Source::InternalAuto;
 vs.mode=int(fusionMode->load())==0 ? VoiceFusion::Settings::Mode::Vocode : VoiceFusion::Settings::Mode::Fusion;
 const int wave=juce::jlimit(0,3,int(sourceWave->load())), bank=juce::jlimit(0,2,int(sourceBank->load()));
 const int waveform=bank==1 ? wave+4 : bank==2 && wave<2 ? wave+8 : wave;
 vs.waveform=static_cast<VoiceFusion::Settings::Waveform>(waveform);
 vs.autoMidiNote=int(sourcePitch->load()); vs.blend=fusionBlend->load(); vs.color=color->load(); vs.noiseRateComp=noiseRateComp->load(); vs.sidechainPresent=sideEnabled || (!renderVocoder && dspSource==3);
 vs.carrierPass=carrierPass->load(); vs.carrierPassLP=carrierPassLP->load(); vs.passContour=int(passContour->load()); vs.passContourDepth=passContourDepth->load(); vs.noiseContour=int(noiseContour->load()); vs.noiseCutoff=noiseCutoff->load();
 vs.sustainPedal=sustainPedal->load()>0.5f; vs.sostenutoPedal=sostenutoPedal->load()>0.5f; vs.softDepth=softDepth->load(); vs.wheelToUnison=wheelToUnison->load(); vs.pressureDepth=pressureDepth->load(); vs.bendSlewMs=bendSlew->load();
 vs.voiceAttackMs=voiceAttack->load(); vs.voiceDecayMs=voiceDecay->load(); vs.voiceSustain=voiceSustain->load(); vs.voiceReleaseMs=voiceRelease->load(); vs.velocitySensitivity=velocitySensitivity->load(); vs.bendRange=int(bendRange->load());
 vs.unison=carrierUnison->load()>0.5f; vs.detune=carrierDetune->load(); vs.unisonBlend=carrierBlend->load(); vs.stereoSpread=carrierSpread->load(); vs.subLevel=carrierSub->load(); vs.subOctaves=1+int(carrierSubOct->load());
 vs.carrierOctave=int(carrierOctave->load()); vs.carrierFine=carrierFine->load(); vs.carrierGainDb=carrierGain->load(); vs.carrierHP=carrierHP->load(); vs.carrierLP=carrierLP->load(); vs.carrierPhase=carrierPhase->load();
 vs.carrierDrive=carrierDrive->load(); vs.carrierFold=carrierFold->load(); vs.carrierCrush=carrierCrush->load(); vs.carrierRate=carrierRate->load(); vs.carrierRing=carrierRing->load(); vs.carrierRingHz=carrierRingHz->load();
 vs.stereoOutput=main.getNumChannels()>1; vs.gateDb=gateDb->load(); vs.analysisBandwidth=analysisWidth->load();
 vs.stereoLink=envelopeLink->load();
 vs.synthesisSemitones=synthesisShift->load();
 vs.modPass=modPass->load(); vs.modHighpass=modHighpass->load();
 vs.freeze=vocFreeze->load()>0.5f;
 vs.rmsDetection=envelopeMode->load()>0.5f; vs.formantSemitones=formant->load();
 vs.noiseMix=carrierNoise->load(); vs.filterStages=filterOrder->load()>0.5f ? 2 : 1;
 vs.adaptiveSparseOverlap=filterOrder->load()>1.5f && filterOrder->load()<2.5f;
 vs.evenCoverage=filterOrder->load()>2.5f;
 for(int i=0;i<12;++i) { vs.bandEqDb[size_t(i)]=bandEq[size_t(i)]->load(); vs.bandGateDb[size_t(i)]=bandGate[size_t(i)]->load(); vs.bandBalance[size_t(i)]=bandBalance[size_t(i)]->load(); vs.attackScale[size_t(i)]=bandAttack[size_t(i)]->load(); vs.releaseScale[size_t(i)]=bandRelease[size_t(i)]->load(); vs.holdScale[size_t(i)]=bandHold[size_t(i)]->load(); vs.bandWidth[size_t(i)]=bandWidth[size_t(i)]->load(); vs.bandShift[size_t(i)]=bandShift[size_t(i)]->load(); vs.bandSaturation[size_t(i)]=bandSaturation[size_t(i)]->load(); }
 vs.useEvolution=true; vs.evolutionGain=cachedGain; vs.mappingShift=cachedMapping;
 vs.evolutionPoints=s.bands;
 vs.bandCount=int(vocBands->load()); vs.bandwidth=vocWidth->load();
 vs.attackMs=vocAttack->load(); vs.releaseMs=vocRelease->load(); vs.holdMs=vocHold->load();
 mixSmooth.setTargetValue(mix->load());
 outputSmooth.setTargetValue(juce::Decibels::decibelsToGain(output->load()));
 stabilizeSmooth.setTargetValue(stabilize->load());
 // New instances learn LOW AUTO only after the requested Direct carrier has
 // finished its source and Evolution crossfades. Earlier projects keep their
 // original all-source LOW KEEP routing.
 const bool legacyLowRoute=legacyLowKeepAllSources.load(std::memory_order_relaxed);
 const bool directCarrierReady=source==4 && renderVocoder &&
     voiceFusion.effectiveSourceForRouting(vs.source)==VoiceFusion::Settings::Source::Input &&
     voiceFusion.sourceTransitionGain(0)>0.99f && engineMixSmooth.getCurrentValue()>0.99f;
 bool lowKeepRoute=legacyLowRoute || directCarrierReady;
 lowBandPreserver.set(lowKeepRoute ? lowPreserve->load() : 0.0f,lowCutoff->load(),lowPolarity->load()>0.5f,lowAuto->load()>0.5f,main.getNumChannels(),lowAware->load()>0.5f && std::abs(synthesisShift->load())<0.05f && std::abs(formant->load())<0.05f);
 directDynamics.set(source==4 ? directDynamicsAmount->load() : 0.0f,directGuard->load(),directSmooth->load());
 outputClipSmooth.setTargetValue(outputClip->load());clipCeilingSmooth.setTargetValue(juce::Decibels::decibelsToGain(clipCeiling->load()));
 clipQualitySmooth.setTargetValue(clipQuality->load()>0.5f ? 1.0f : 0.0f);
 double bpm=120.0, beat=fallbackBeat; bool hostStopped=false;
 bool transportAvailable=false, playing=false, ppqValid=false, loopValid=false, hostLooping=false, samplePositionValid=false;
 juce::int64 samplePosition=0;
 double loopStart=0.0, loopEnd=0.0;
 if(auto* playhead=getPlayHead()) if(auto pos=playhead->getPosition()) {
  transportAvailable=true; playing=pos->getIsPlaying(); hostStopped=!playing;
  if(auto tempo=pos->getBpm()) if(*tempo>0 && std::isfinite(*tempo)) bpm=*tempo;
  if(auto ppq=pos->getPpqPosition()) if(std::isfinite(*ppq)) { beat=*ppq; ppqValid=true; }
  if(auto time=pos->getTimeInSamples()) { samplePosition=*time; samplePositionValid=true; }
  hostLooping=pos->getIsLooping();
  if(hostLooping) if(auto points=pos->getLoopPoints()) {
   loopStart=points->ppqStart; loopEnd=points->ppqEnd;
   loopValid=std::isfinite(loopStart) && std::isfinite(loopEnd) && loopEnd>loopStart;
  }
 }
 const double increment=hostStopped ? 0.0 : bpm/(60.0*sampleRateHz);
 if(transportAvailable && haveTransport) {
  bool discontinuity=false;
  if(previousPpqValid && ppqValid && playing==previousPlaying) {
   const double tolerance=std::max(4.0*increment,1.0e-5);
   const double previousPpq=expectedPpq-previousBeatIncrement*previousBlockLength;
   const auto matchesPlayback=[&](double predicted) {
    // Hosts can play past the loop end while the loop switch remains on.
    if(std::abs(beat-predicted)<=tolerance) return true;
    if(!playing || !loopValid || previousPpq>=loopEnd || predicted<loopEnd) return false;
    const double wrapped=loopStart+std::fmod(predicted-loopStart,loopEnd-loopStart);
    return std::abs(beat-wrapped)<=tolerance;
   };
   discontinuity=!matchesPlayback(expectedPpq);
   // Without loop bounds a backward PPQ jump is indistinguishable from a
   // normal wrap. Preserve held notes; forward seeks still release them.
   if(hostLooping && !loopValid && beat<expectedPpq-tolerance) discontinuity=false;
   // The previous prediction assumes constant BPM. Hosts with a tempo ramp
   // may instead integrate a linear change between the two block tempos.
   if(discontinuity && playing && previousSamplePositionValid && samplePositionValid
      && expectedSamplePosition==samplePosition) {
    const double rampEnd=expectedPpq+0.5*(increment-previousBeatIncrement)*previousBlockLength;
    discontinuity=!matchesPlayback(rampEnd);
   }
  }
  else if(previousSamplePositionValid && samplePositionValid && playing==previousPlaying) {
   const double delta=double(samplePosition)-double(expectedSamplePosition);
   discontinuity=std::abs(delta)>4.0;
   if(hostLooping && delta<0) {
    if(loopValid) {
     const double duration=(loopEnd-loopStart)*60.0*sampleRateHz/bpm;
     const double cycles=std::round(-delta/duration);
     if(cycles>=1 && std::abs(delta+cycles*duration)<=4.0) discontinuity=false;
    } else discontinuity=false;
   }
  }
  if((previousPlaying && !playing) || discontinuity) voiceFusion.releaseForTransport();
 }
 haveTransport=transportAvailable; previousPlaying=playing; previousPpqValid=ppqValid;
 previousBeatIncrement=increment;previousBlockLength=main.getNumSamples();
 expectedPpq=beat+increment*previousBlockLength;
 previousSamplePositionValid=samplePositionValid;
 if(samplePositionValid) expectedSamplePosition=samplePosition+(playing ? main.getNumSamples() : 0);
 const float powerCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*0.35));
 const float quickPowerCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*0.015));
 const float slowPowerCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*0.09));
 const float balanceCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*0.012));
 const float directBalanceCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*0.004));
 const float carrierReleaseBalance=(source==1 || source==2) ? juce::jlimit(0.0f,1.0f,(40.0f-vs.releaseMs)/25.0f) : 0.0f;
 // Tame excess wet-level motion at short Direct releases without changing
 // the band envelopes. Follow the existing dynamics and guard controls.
 const float directReleaseBalance=juce::jlimit(0.0f,1.0f,(30.0f-vs.releaseMs)/25.0f)
                                 *directGuard->load()*directDynamicsAmount->load();
 static constexpr float gainTimes[]={0.2f,0.7f,2.0f}, maxBoosts[]={2.0f,4.0f,8.0f};
 const float gainCoeff=1.0f-std::exp(-1.0f/float(sampleRateHz*gainTimes[juce::jlimit(0,2,int(stabilizeTime->load()))]));
 const float maxBoost=maxBoosts[juce::jlimit(0,2,int(stabilizeRange->load()))];
 float blockIn=0,blockOut=0,blockSide=0,blockGuard=0;
 auto it=midi.cbegin(), end=midi.cend();
 const auto dispatchMidi=[&](const auto& event) noexcept {
  const auto* bytes=event.data;
  if(event.numBytes>=2 && bytes!=nullptr) {
   const int status=bytes[0]&0xf0;
   const int channel=(bytes[0]&0x0f)+1;
   if(status==0xd0) voiceFusion.setChannelPressure(channel,bytes[1]);
   else if(event.numBytes>=3) {
    if(status==0x90 && bytes[2]!=0) voiceFusion.noteOn(channel,bytes[1],float(bytes[2])/127.0f);
    else if(status==0x80 || (status==0x90 && bytes[2]==0)) voiceFusion.noteOff(channel,bytes[1]);
    else if(status==0xb0 && (bytes[1]==120 || bytes[1]==123)) voiceFusion.allNotesOff(channel,bytes[1]==120);
    else if(status==0xb0) voiceFusion.controller(channel,bytes[1],bytes[2],vs);
    else if(status==0xe0) voiceFusion.setPitchWheel(channel,int(bytes[1]) | (int(bytes[2])<<7),vs.bendRange);
   }
  }
 };
 // A zero-length callback has no sample boundary; consume its MIDI now so
 // note-offs and all-sounds-off cannot disappear before the next audio block.
 if(main.getNumSamples()==0) while(it!=end) {dispatchMidi(*it);++it;}
 for(int i=0;i<main.getNumSamples();++i) {
  while(it!=end && (*it).samplePosition<=i) {dispatchMidi(*it);++it;}
  const bool runVocoder=renderVocoder || engineMixSmooth.getCurrentValue()>0.0f;
  const bool runEvolution=!renderVocoder || engineMixSmooth.getCurrentValue()<1.0f;
  if(!runVocoder || !voiceFusion.needsMidiProcessing(vs.source)) voiceFusion.advanceInactiveMidi(vs,main.getNumChannels());
  if(!runVocoder) voiceFusion.advanceInactiveNoise();
  s.beatPosition=beat;
  bool updateModulation=(vocoderSampleCounter & 63u)==0;
  if(s.loop && !hostStopped) {
   // Anchor the control grid to each musical cycle, including the short final
   // interval when the cycle does not contain a multiple of 64 samples.
   double phase=std::fmod(beat,s.loopBeats);
   if(phase<0.0) phase+=s.loopBeats;
   const double bucket=std::floor((phase*60.0*sampleRateHz/bpm)/64.0);
   updateModulation=bucket!=lastLoopControlBucket;
   lastLoopControlBucket=bucket;
  } else lastLoopControlBucket=-1.0;
  if(updateModulation) {
   vs.useEvolution=true;
   for(int band=0;band<12;++band) {
    vs.evolutionGain[size_t(band)]=float(7.0*s.depth*s.bandDepth[size_t(band)]*
      Evolution::modulationAt(s,band,s.loop?beat:vocoderTime,s.loop));
    vs.mappingShift[size_t(band)]=float(s.motion*s.bandMotion[size_t(band)]*0.45*std::sin(Evolution::phaseAt(s,band,s.loop?beat:vocoderTime,s.loop)+1.3));
   }
  }
  s.hostSync=vs.hostSync=s.loop && !hostStopped;
  s.controlTick=vs.controlTick=updateModulation;
  cachedGain=vs.evolutionGain; cachedMapping=vs.mappingShift;
  ++vocoderSampleCounter; vocoderTime+=1.0/sampleRateHz;
  float dry[2]={0,0}, modInput[2]={0,0}, wet[2]={0,0}, fallbackWet[2]={0,0}, vocoderWet[2]={0,0}, auditionAnalysis[2]={0,0}, auditionCarrier[2]={0,0}, auditionBand[2]={0,0}; float ip=0,wp=0;
  vs.soloPosition=soloPositionSmooth.getNextValue();
  const float sideRole=sidechainRoleSmooth.getNextValue();
  const int channels=main.getNumChannels();
  for(int ch=0;ch<channels;++ch) {
   const float input=main.getSample(ch,i);
   dry[ch]=std::isfinite(input)?input:0.0f;
   modInput[ch]=dry[ch];
   if(runEvolution) fallbackWet[ch]=evolution.process(dry[ch],ch,s);
   if(runVocoder) {
    float carrier=side.getNumChannels()>0 ? side.getSample(juce::jmin(ch,side.getNumChannels()-1),i) : 0;
    if(channels==1 && side.getNumChannels()>1) {
     const float left=std::isfinite(carrier)?carrier:0.0f;
     const float right=side.getSample(1,i);
     carrier=0.5f*left+0.5f*(std::isfinite(right)?right:0.0f);
    }
    if(std::isfinite(carrier)) blockSide=juce::jmax(blockSide,std::abs(carrier));
    if(!std::isfinite(carrier)) carrier=0.0f;
    const float sideSignal=carrier;
    if(sideRole>0.0f) {
     const float safeMain=juce::jlimit(-16.0f,16.0f,dry[ch]), safeSide=juce::jlimit(-16.0f,16.0f,sideSignal);
     modInput[ch]=safeMain+sideRole*(safeSide-safeMain);
     if(voiceFusion.effectiveSourceForRouting(vs.source)==VoiceFusion::Settings::Source::Sidechain)
      carrier=safeSide+sideRole*(safeMain-safeSide);
    }
    const float conditioned=spectralControls.analysis(modInput[ch],ch);
    float rawPass=0.0f;
    const float processed=voiceFusion.process(modInput[ch],carrier,ch,vs,conditioned,&auditionCarrier[ch],captureSolo ? &auditionBand[ch] : nullptr,&rawPass);
    auditionAnalysis[ch]=conditioned*voiceFusion.sourceTransitionGain(ch);
    vocoderWet[ch]=std::isfinite(processed)?processed:0.0f;
    if(runEvolution) fallbackWet[ch]+=rawPass;
   } else if(runEvolution) {
    // Warm analysis conditioning as well as output-detail detectors while the
    // vocoder is inactive. Its result is unused until that path is re-enabled.
    spectralControls.analysis(dry[ch],ch);
    fallbackWet[ch]+=voiceFusion.processModulatorPass(dry[ch],ch,vs);
   }
   const float measuredInput=juce::jlimit(-16.0f,16.0f,dry[ch]);
   ip+=measuredInput*measuredInput/float(channels);
   blockIn=juce::jmax(blockIn,std::abs(dry[ch]));
  }
  // Keep transient/detail detectors following the live input while the vocoder
  // is inactive, so returning to it does not invent an attack from stale state.
  // When inactive, vocoderWet is discarded by the routing below.
  spectralControls.output(modInput[0],modInput[1],vocoderWet[0],vocoderWet[1],channels);
  const float directGain=directDynamics.process(dry[0],dry[1],channels);
  const bool routeDirect=runVocoder && source==4 && voiceFusion.effectiveSourceForRouting(vs.source)==VoiceFusion::Settings::Source::Input;
  directRoutingSmooth.setTargetValue(routeDirect ? 1.0f : 0.0f);
  const float directRoute=directRoutingSmooth.getNextValue();
  blockGuard=juce::jmax(blockGuard,directRoute*directDynamics.guardReduction());
  const float routedGain=directRoute>=1.0f ? directGain : directRoute<=0.0f ? 1.0f : 1.0f+directRoute*(directGain-1.0f);
  if(routedGain!=1.0f && runVocoder) for(int ch=0;ch<channels;++ch) vocoderWet[ch]*=routedGain;
  const float engineMix=engineMixSmooth.getNextValue();
  // Source and engine fades advance per sample. Activate LOW KEEP as soon as
  // both have settled rather than waiting for the next host audio block.
  const bool lowReadyNow=legacyLowRoute || (renderVocoder && routeDirect &&
      voiceFusion.sourceTransitionGain(0)>0.99f && engineMix>0.99f);
  if(lowReadyNow!=lowKeepRoute) {
   lowKeepRoute=lowReadyNow;
   lowBandPreserver.set(lowKeepRoute ? lowPreserve->load() : 0.0f,lowCutoff->load(),lowPolarity->load()>0.5f,lowAuto->load()>0.5f,channels,lowAware->load()>0.5f && std::abs(synthesisShift->load())<0.05f && std::abs(formant->load())<0.05f);
  }
  for(int ch=0;ch<channels;++ch) {
   wet[ch]=runVocoder && runEvolution ? fallbackWet[ch]+engineMix*(vocoderWet[ch]-fallbackWet[ch]) : runVocoder ? vocoderWet[ch] : fallbackWet[ch];
   if(!std::isfinite(wet[ch])) wet[ch]=0.0f;
   wet[ch]=lowBandPreserver.process(dry[ch],wet[ch],ch,mixSmooth.getCurrentValue(),previousWetGain);
   const float measuredWet=juce::jlimit(-16.0f,16.0f,wet[ch]); wp+=measuredWet*measuredWet/float(channels);
  }
  inPower+=powerCoeff*(ip-inPower); wetPower+=powerCoeff*(wp-wetPower);
  quickInputPower+=quickPowerCoeff*(ip-quickInputPower); quickWetPower+=quickPowerCoeff*(wp-quickWetPower);
  slowInputPower+=slowPowerCoeff*(ip-slowInputPower); slowWetPower+=slowPowerCoeff*(wp-slowWetPower);
  const float directMotionBalance=directRoute*directReleaseBalance;
  // LOW KEEP changes the wet level as it transitions between polarities.
  // Ease the short-release correction during fast MIX automation to avoid
  // chasing those level changes and pulling down the bass at the same time.
  const float mixAutomation=lowBandPreserver.fastMixLowKeepWeight();
  const float balanceAmount=juce::jmax(carrierReleaseBalance,
    directMotionBalance*(1.0f-.50f*mixAutomation));
  float balanceTarget=1.0f;
  if(balanceAmount>0 && quickInputPower>1.0e-8f && slowInputPower>1.0e-8f && quickWetPower>1.0e-8f && slowWetPower>1.0e-8f) {
   // Compare short-term input/wet energy against their own longer averages.
   // This preserves input dynamics while reducing carrier-dependent pumping.
   const float inputMotion=quickInputPower/slowInputPower;
   const float wetMotion=quickWetPower/slowWetPower;
   balanceTarget=std::pow(juce::jlimit(0.5f,1.0f,std::sqrt(inputMotion/wetMotion)),balanceAmount);
  }
  const float mixBeforeRamp=mixSmooth.getCurrentValue();
  const float wetMix=mixSmooth.getNextValue();
  const float fallingSpeed=(mixBeforeRamp-wetMix)*float(sampleRateHz);
  if(directMotionBalance>0.0f && mixAutomation>0.0f && fallingSpeed>9.0f && quickInputPower>.035f) {
   // Returning dry level can reinforce the wet body after a strong hit.
   // Follow the actual smoothed slope and wait for the input power to build.
   const float fastFall=juce::jlimit(0.0f,1.0f,(fallingSpeed-9.0f)/3.0f);
   const float accent=juce::jlimit(0.0f,1.0f,(quickInputPower-2.0f*slowInputPower)/.02f);
   const float body=juce::jlimit(0.0f,1.0f,(quickInputPower-.035f)/.025f);
   // Apply the extra reduction only when the returning dry signal already
   // carries much of the hit and the wet signal can still reinforce it.
   const float dryReturn=juce::jlimit(0.0f,1.0f,(.55f-wetMix)/.20f);
   const float wetStillPresent=juce::jlimit(0.0f,1.0f,(wetMix-.26f)/.08f);
   const float bodyReduction=.28f+.24f*dryReturn*wetStillPresent;
   balanceTarget*=1.0f-bodyReduction*directMotionBalance*mixAutomation*fastFall*accent*body;
  }
  // Catch excess post-attack level sooner on short Direct releases. Keep
  // the original recovery time so the gain does not rebound between hits.
  const float correction=balanceTarget-releaseBalanceGain;
  const float directAttack=correction<0.0f ? directRoute*directReleaseBalance : 0.0f;
  const float coefficient=balanceCoeff+directAttack*(directBalanceCoeff-balanceCoeff);
  releaseBalanceGain+=coefficient*correction;
  const float wanted=(inPower>1.0e-8f && wetPower>1.0e-8f)
      ? juce::jlimit(0.5f,maxBoost,std::sqrt(inPower/wetPower)) : 1.0f;
  compensatedGain+=gainCoeff*(wanted-compensatedGain);
  const float gain=(1.0f+stabilizeSmooth.getNextValue()*(compensatedGain-1.0f))*releaseBalanceGain;
  previousWetGain=gain;
  const float outGain=outputSmooth.getNextValue();
  const float clipMix=outputClipSmooth.getNextValue(), ceiling=clipCeilingSmooth.getNextValue(), clipMode=clipQualitySmooth.getNextValue();
  const float analysisMonitor=monitorAnalysisSmooth.getNextValue(), carrierMonitor=monitorCarrierSmooth.getNextValue(), soloMonitor=monitorSoloSmooth.getNextValue();
  const float processedWeight=juce::jmax(0.0f,1.0f-analysisMonitor-carrierMonitor-soloMonitor);
  for(int ch=0;ch<channels;++ch) {
   const float audition=wet[ch]*gain*processedWeight+auditionAnalysis[ch]*analysisMonitor+auditionCarrier[ch]*carrierMonitor+auditionBand[ch]*soloMonitor;
   float processed=(dry[ch]+(audition-dry[ch])*wetMix)*outGain;
   if(!std::isfinite(processed)) processed=0.0f;
   if(clipMix>0.0f) {const float shaped=softClipper.process(processed,ch,ceiling,clipMode);processed=(1.0f-clipMix)*processed+clipMix*shaped;}
   else softClipper.observe(processed,ch);
   const float result=bypassProcessing ? dry[ch] : processed;
   main.setSample(ch,i,result); blockOut=juce::jmax(blockOut,std::abs(result));
  }
  beat+=increment;
 }
 fallbackBeat=beat;
 float bandLevels[48] {};
 const int active=renderVocoder ? voiceFusion.copyEnvelopes(bandLevels,main.getNumChannels()) : 0;
 for(int b=0;b<active;++b) vocoderEnvelopes[size_t(b)].store(bandLevels[b],std::memory_order_relaxed);
 envelopeCount.store(active,std::memory_order_release);
 std::array<float,Evolution::maxBands*5> coefficients {};
 evolution.copyCoefficients(coefficients);
 responseSequence.fetch_add(1,std::memory_order_seq_cst);
 for(size_t k=0;k<coefficients.size();++k)
  displayedCoefficients[k].store(coefficients[k],std::memory_order_seq_cst);
 responseSequence.fetch_add(1,std::memory_order_seq_cst);
 const float meterDecay=float(std::exp(-double(main.getNumSamples())/(0.75*sampleRateHz)));
 inputPeak.store(juce::jmax(blockIn,inputPeak.load(std::memory_order_relaxed)*meterDecay),std::memory_order_relaxed);
 outputPeak.store(juce::jmax(blockOut,outputPeak.load(std::memory_order_relaxed)*meterDecay),std::memory_order_relaxed);
 stabilizerBoostLimited.store(stabilize->load()>0.001f && inPower>1.0e-8f && wetPower>1.0e-8f && inPower>=wetPower*maxBoost*maxBoost,std::memory_order_relaxed);
 if(blockIn>=1.0f) inputOverSequence.fetch_add(1,std::memory_order_relaxed);
 if(blockOut>=1.0f) outputOverSequence.fetch_add(1,std::memory_order_relaxed);
 meterSequence.fetch_add(1,std::memory_order_release);
 guardReductionHold=juce::jmax(blockGuard,guardReductionHold*float(std::exp(-double(main.getNumSamples())/(0.3*sampleRateHz))));
 displayedGuardReduction.store(guardReductionHold,std::memory_order_relaxed);
 lowAutoStatus.store(lowBandPreserver.autoPolarityStatus(),std::memory_order_relaxed);
 sidechainPeak.store(blockSide,std::memory_order_relaxed); sidechainEnabled.store(sideEnabled,std::memory_order_relaxed);
 if(blockSide>1.0e-6f) sidechainSignalSequence.fetch_add(1,std::memory_order_release);
}
int WaveEmberProcessor::readVocoderEnvelopes(float* dst) const noexcept
{
 const int count=envelopeCount.load(std::memory_order_acquire);
 if(dst!=nullptr) for(int i=0;i<count;++i) dst[i]=vocoderEnvelopes[size_t(i)].load(std::memory_order_relaxed);
 return count;
}
void WaveEmberProcessor::readFilterCoefficients(float* dst) const noexcept
{
 if(dst==nullptr) return;
 std::array<float,Evolution::maxBands*5> snapshot {};
 for(int attempt=0;attempt<4;++attempt) {
  const auto first=responseSequence.load(std::memory_order_seq_cst);
  if((first & 1u)!=0) continue;
  for(size_t i=0;i<displayedCoefficients.size();++i)
   snapshot[i]=displayedCoefficients[i].load(std::memory_order_seq_cst);
  const auto last=responseSequence.load(std::memory_order_seq_cst);
  if(first==last) { std::copy(snapshot.begin(),snapshot.end(),dst); return; }
 }
 // A GUI read can safely display an identity response until the next timer tick.
 for(size_t i=0;i<displayedCoefficients.size();++i) dst[i]=(i%5==0) ? 1.0f : 0.0f;
}
int WaveEmberProcessor::readSpectrumSamples(float* left,float* right,int maximum) noexcept
{
 if(left==nullptr || right==nullptr || maximum<=0) return 0;
 int r1=0,n1=0,r2=0,n2=0;
 spectrumFifo.prepareToRead(maximum,r1,n1,r2,n2);
 for(int i=0;i<n1;++i) {left[i]=spectrumSamples[size_t(r1+i)];right[i]=spectrumRightSamples[size_t(r1+i)];}
 for(int i=0;i<n2;++i) {left[n1+i]=spectrumSamples[size_t(r2+i)];right[n1+i]=spectrumRightSamples[size_t(r2+i)];}
 spectrumFifo.finishedRead(n1+n2);
 return n1+n2;
}
juce::AudioProcessorEditor* WaveEmberProcessor::createEditor() { return new WaveEmberEditor(*this); }
void WaveEmberProcessor::getStateInformation(juce::MemoryBlock& data)
{
 auto state=params.copyState();
 state.setProperty("schemaVersion",2,nullptr);
 state.setProperty("legacyEngine",legacyEngine.load(std::memory_order_relaxed),nullptr);
 state.setProperty("legacyLowKeepAllSources",legacyLowKeepAllSources.load(std::memory_order_relaxed),nullptr);
 if (auto xml=state.createXml()) copyXmlToBinary(*xml,data);
}
void WaveEmberProcessor::setStateInformation(const void* data,int size)
{
 if(auto xml=getXmlFromBinary(data,size)) if(xml->hasTagName(params.state.getType())) {
  auto state=juce::ValueTree::fromXml(*xml);
  const bool old=!state.hasProperty("schemaVersion");
  const int schema=int(state.getProperty("schemaVersion",0));
  legacyLowKeepAllSources.store(bool(state.getProperty("legacyLowKeepAllSources",schema<2)),std::memory_order_relaxed);
  if(old) {
   // 0.2.0 had no automatic gain or carrier. Preserve its sound on restore.
   for(const auto* id : {"stabilize","sourceMode","output","color","evolveStyle"}) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0,nullptr);
    state.appendChild(child,nullptr);
   }
  }
  legacyEngine.store(old || bool(state.getProperty("legacyEngine",false)),std::memory_order_relaxed);
  if(!state.getChildWithProperty("id","vocFreeze").isValid()) {
   juce::ValueTree child("PARAM"); child.setProperty("id","vocFreeze",nullptr); child.setProperty("value",0.0f,nullptr);
   state.appendChild(child,nullptr);
  }
  for(const auto* id : {"envelopeMode","formant","carrierNoise","filterOrder"}) {
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr);
    child.setProperty("value",0.0f,nullptr); // Older states used the broad single-stage detector.
    state.appendChild(child,nullptr);
   }
  }
  for(const auto* id : {"modPass","modHighpass","analysisWidth"}) {
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr);
    child.setProperty("value",juce::String(id)=="modHighpass" ? 4000.0f : juce::String(id)=="analysisWidth" ? 1.0f : 0.0f,nullptr);
    state.appendChild(child,nullptr);
   }
  }
  for(int i=1;i<=12;++i) {
   const auto id="bandEq"+juce::String(i);
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);
   }
  }
  if(!state.getChildWithProperty("id","gateDb").isValid()) {
   juce::ValueTree child("PARAM"); child.setProperty("id","gateDb",nullptr); child.setProperty("value",-90.0f,nullptr); state.appendChild(child,nullptr);
  }
  for(int i=1;i<=12;++i) {
   const auto id="bandGate"+juce::String(i);
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);
   }
  }
  for(int i=1;i<=12;++i) {
   const auto id="bandBalance"+juce::String(i);
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);
   }
  }
  for(int i=1;i<=12;++i) for(const auto* name : {"bandAttack","bandRelease","bandHold"}) {
   const auto id=juce::String(name)+juce::String(i);
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",1.0f,nullptr); state.appendChild(child,nullptr);
   }
  }
  for(int i=1;i<=12;++i) for(const auto* name : {"bandWidth","bandShift","bandSaturation"}) {
   const auto id=juce::String(name)+juce::String(i);
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(name)=="bandWidth" ? 1.0f : 0.0f,nullptr); state.appendChild(child,nullptr);
   }
  }
  if(!state.getChildWithProperty("id","noiseRateComp").isValid()) {juce::ValueTree child("PARAM");child.setProperty("id","noiseRateComp",nullptr);child.setProperty("value",0.0f,nullptr);state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","sourceBank").isValid()) {
   juce::ValueTree child("PARAM"); child.setProperty("id","sourceBank",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);
  }
  for(const auto* id : {"carrierOctave","carrierFine","carrierGain","carrierHP","carrierLP","carrierPhase"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);
   }
  for(const auto* id : {"carrierUnison","carrierDetune","carrierBlend","carrierSpread","carrierSub","carrierSubOct"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    const juce::String name(id); const float value=name=="carrierDetune" ? 10.0f : (name=="carrierBlend" || name=="carrierSpread") ? 0.5f : 0.0f;
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",value,nullptr); state.appendChild(child,nullptr);
   }
  for(const auto* id : {"voiceAttack","voiceDecay","voiceSustain","voiceRelease","velocitySensitivity","bendRange"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    const juce::String name(id); const float value=name=="voiceAttack" ? 5.0f : name=="voiceDecay" ? 100.0f : (name=="voiceSustain" || name=="velocitySensitivity") ? 1.0f : name=="voiceRelease" ? 15.0f : 0.0f;
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",value,nullptr); state.appendChild(child,nullptr);
   }
  for(const auto* id : {"sustainPedal","sostenutoPedal","softDepth","wheelToUnison","pressureDepth","bendSlew"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(id)=="bendSlew" ? 5.0f : 0.0f,nullptr); state.appendChild(child,nullptr);
   }
  for(const auto* id : {"carrierPass","carrierPassLP","passContour","passContourDepth","noiseContour","noiseCutoff"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(id)=="noiseCutoff" ? 2500.0f : 0.0f,nullptr); state.appendChild(child,nullptr);
   }
  for(const auto* id : {"analysisGain","analysisHP","analysisLP","analysisDrive","transientMix","wetWidth"})
   if(!state.getChildWithProperty("id",id).isValid()) {
    juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(id)=="wetWidth" ? 1.0f : 0.0f,nullptr); state.appendChild(child,nullptr);
   }
  if(!state.getChildWithProperty("id","envelopeLink").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","envelopeLink",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","monitorMode").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","monitorMode",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","sidechainRole").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","sidechainRole",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","soloFrequency").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","soloFrequency",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  for(const auto* id : {"carrierDrive","carrierFold","carrierCrush","carrierRate","carrierRing","carrierRingHz"}) if(!state.getChildWithProperty("id",id).isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(id)=="carrierRingHz" ? 80.0f : 0.0f,nullptr); state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","synthesisShift").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","synthesisShift",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  for(const auto* id : {"stabilizeRange","stabilizeTime"}) if(!state.getChildWithProperty("id",id).isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",juce::String(id)=="stabilizeTime" ? 1.0f : 0.0f,nullptr); state.appendChild(child,nullptr);}
  for(const auto* id : {"outputClip","clipCeiling"}) if(!state.getChildWithProperty("id",id).isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  if(!state.getChildWithProperty("id","clipQuality").isValid()) {juce::ValueTree child("PARAM"); child.setProperty("id","clipQuality",nullptr); child.setProperty("value",0.0f,nullptr); state.appendChild(child,nullptr);}
  for(const auto* id : {"lowPreserve","lowCutoff"}) if(!state.getChildWithProperty("id",id).isValid()) {juce::ValueTree child("PARAM");child.setProperty("id",id,nullptr);child.setProperty("value",juce::String(id)=="lowCutoff" ? 120.0f : 0.0f,nullptr);state.appendChild(child,nullptr);}
  for(const auto* id : {"transientCutoff","transientRelease","transientSensitivity","unvoicedMix","unvoicedCutoff","unvoicedThreshold"}) if(!state.getChildWithProperty("id",id).isValid()) {
   const juce::String name(id); const float value=name=="transientCutoff" ? 2000 : name=="transientRelease" ? 80 : name=="transientSensitivity" ? 6 : name=="unvoicedCutoff" ? 4000 : name=="unvoicedThreshold" ? 0.5f : 0;
   juce::ValueTree child("PARAM"); child.setProperty("id",id,nullptr); child.setProperty("value",value,nullptr); state.appendChild(child,nullptr);
  }
  for(const auto* id : {"lowPolarity","directDynamics","lowAuto","directGuard","directSmooth","lowAware"}) if(!state.getChildWithProperty("id",id).isValid()) {juce::ValueTree child("PARAM");child.setProperty("id",id,nullptr);child.setProperty("value",0.0f,nullptr);state.appendChild(child,nullptr);}
  params.replaceState(state);
  controlHistory.invalidate();
 }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WaveEmberProcessor(); }




































