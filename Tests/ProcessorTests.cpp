#include "../Source/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <chrono>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

static void set(WaveEmberProcessor& p,const char* id,float value)
{
 auto* param=p.parameters().getParameter(id);
 if(param==nullptr) { std::cerr<<"Missing parameter "<<id<<"\n"; std::exit(1); }
 param->setValueNotifyingHost(param->convertTo0to1(value));
}
// JUCE file streams open at EOF. Replace previous PNG data on every capture.
static std::unique_ptr<juce::FileOutputStream> snapshotStream(const char* filename)
{
 auto stream=juce::File::getCurrentWorkingDirectory().getChildFile(filename).createOutputStream();
 if(!stream || !stream->setPosition(0) || stream->truncate().failed())return {};
 return stream;
}
static bool evenCoverage24Test()
{
 const auto render=[](int detail){
  auto processor=std::make_unique<WaveEmberProcessor>();
  set(*processor,"sourceMode",4);set(*processor,"vocBands",24);
  set(*processor,"filterOrder",float(detail));set(*processor,"envelopeMode",1);
  set(*processor,"stabilize",0);set(*processor,"lowPreserve",0);
  set(*processor,"directDynamics",0);set(*processor,"depth",0);
  processor->setRateAndBufferSizeDetails(48000,128);processor->prepareToPlay(48000,128);
  double power=0;juce::MidiBuffer midi;
  for(int start=0;start<48000;start+=128){
   const int count=std::min(128,48000-start);juce::AudioBuffer<float> block(2,count);
   for(int i=0;i<count;++i){const float x=float(.2*std::sin(6.283185307179586*4500*(start+i)/48000));block.setSample(0,i,x);block.setSample(1,i,x);}
   processor->processBlock(block,midi);
   if(start>=24000)for(int i=0;i<count;++i){const float y=block.getSample(0,i);if(!std::isfinite(y))return std::numeric_limits<double>::quiet_NaN();power+=double(y)*y;}
  }
  return std::sqrt(power/24000);
 };
 const double detailed=render(1),even=render(3);
 std::cout<<"24-band 4.5 kHz Direct RMS Detailed="<<detailed<<" Even="<<even<<"\n";
 return std::isfinite(even) && even>0.05 && even>detailed*4.0;
}
static int coverageSweep(double rate=48000.0,bool twoVariants=false)
{
 for(int variant : {1,3,4,5,6,7}) {if(twoVariants && variant!=3 && variant!=6 && variant!=7)continue;for(int i=0;i<=96;++i) {
  const double hz=80.0*std::pow(150.0,i/96.0);
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"vocBands",24);set(*p,"filterOrder",float(variant==1 ? 1 : 3));set(*p,"vocWidth",variant==4 ? 1.25f : variant==5 ? 1.5f : 1.0f);
  if(variant==6 || variant==7){set(*p,"bands",12);for(int point : {10,11,12})set(*p,("bandWidth"+juce::String(point)).toRawUTF8(),variant==6 ? 1.5f : 1.2f);}
  set(*p,"envelopeMode",1);set(*p,"stabilize",0);set(*p,"lowPreserve",0);set(*p,"directDynamics",0);set(*p,"depth",0);set(*p,"motion",0);
  p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;double power=0;int samples=0;
  const int length=int(rate*.5),settle=int(rate*.25);
  for(int start=0;start<length;start+=128){const int n=std::min(128,length-start);juce::AudioBuffer<float> audio(2,n);for(int j=0;j<n;++j){const float x=float(.2*std::sin(6.283185307179586*hz*(start+j)/rate));audio.setSample(0,j,x);audio.setSample(1,j,x);}p->processBlock(audio,midi);for(int j=0;j<n;++j)if(start+j>=settle){const float x=audio.getSample(0,j);if(!std::isfinite(x))return 1;power+=double(x)*x;++samples;}}
  std::cout<<variant<<","<<hz<<","<<std::sqrt(power/samples)<<"\n";
 }}
 return 0;
}
static int renderRecording(const juce::File& input,const juce::File& directory,bool detailsOnly=false,bool handoffOnly=false,bool releaseOnly=false,bool detectorOnly=false,bool directDefaultOnly=false,bool presetsOnly=false,bool transientOnly=false,bool airOnly=false,bool airDiagnostics=false,int blockSize=128)
{
 juce::AudioFormatManager formats; formats.registerBasicFormats();
 std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(input));
 if(!reader || !directory.createDirectory()) return 30;
 const int length=int(std::min(10.0*reader->sampleRate,double(reader->lengthInSamples)));
 const int channels=std::min(2,int(reader->numChannels));
 juce::AudioBuffer<float> original(channels,length);
 if(!reader->read(&original,0,length,0,true,true)) return 31;
 const std::vector<int> modes=airDiagnostics ? std::vector<int>{-1,80,89,100,101,102,103,104} : airOnly ? std::vector<int>{-1,80,89,100,101,106,107} : transientOnly ? std::vector<int>{-1,80,91,92,93,94,95,96,97,98,99} : presetsOnly ? std::vector<int>{-1,52,53,117} : directDefaultOnly ? std::vector<int>{-1,80,81,82,83,84,85,86,87,88,89,90,105} : detectorOnly ? std::vector<int>{-1,49,77,78,79,108,109,110,111,112,113,114} : releaseOnly ? std::vector<int>{-1,49,77,118} : handoffOnly ? std::vector<int>{-1,73,74,75,76} : detailsOnly ? std::vector<int>{-1,4,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72} : std::vector<int>{-1,4,1,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42};
 for(int mode : modes) { // 5/6 and 43–48 are Direct comparison settings, not SOURCE MODE indices.
  juce::AudioBuffer<float> output(original);
  if(mode>=0) {
   WaveEmberProcessor processor; set(processor,"sourceMode",float(mode>=5 ? 4 : mode)); set(processor,"envelopeMode",1);
   if(mode>=7 && mode<=42) {set(processor,"sourceMode",1); set(processor,"sourceBank",mode<=10 ? 1.0f : 2.0f); set(processor,"sourceWave",float(mode<=10 ? mode-7 : mode-11));}
   if(mode>=13 && mode<=42) {
    set(processor,"sourceMode",1); set(processor,"sourceBank",1); set(processor,"sourceWave",1);
    if(mode==13) set(processor,"carrierOctave",1);
    if(mode==14) set(processor,"carrierFine",50);
    if(mode==15) set(processor,"carrierGain",-6);
    if(mode==16) set(processor,"carrierHP",800);
    if(mode==17) set(processor,"carrierLP",2000);
    if(mode==18) set(processor,"carrierPhase",120);
   }
   if(mode>=19 && mode<=24) {
    set(processor,"sourceMode",1); set(processor,"sourceBank",1); set(processor,"sourceWave",1);
    if(mode<=22) set(processor,"carrierUnison",1);
    if(mode==20) set(processor,"carrierDetune",45);
    if(mode==21) set(processor,"carrierBlend",1);
    if(mode==22) set(processor,"carrierSpread",1);
    if(mode>=23) set(processor,"carrierSub",0.8f);
    if(mode==24) set(processor,"carrierSubOct",1);
   }
   if(mode>=25 && mode<=36) {
    set(processor,"sourceMode",2); set(processor,"sourceBank",1); set(processor,"sourceWave",1); set(processor,"output",-6);
    if(mode==25) set(processor,"voiceAttack",400);
    if(mode==26) {set(processor,"voiceDecay",300); set(processor,"voiceSustain",0.2f);}
    if(mode==27) {set(processor,"voiceDecay",30); set(processor,"voiceSustain",0.3f);}
    if(mode==28) set(processor,"voiceRelease",600);
    if(mode==29) set(processor,"velocitySensitivity",0);
    if(mode==30 || mode==36) set(processor,"bendRange",12);
    if(mode==31) set(processor,"sustainPedal",1);
    if(mode==32) set(processor,"sostenutoPedal",1);
    if(mode==33) set(processor,"softDepth",1);
    if(mode==34) {set(processor,"carrierUnison",1);set(processor,"carrierBlend",0);set(processor,"carrierDetune",30);set(processor,"wheelToUnison",1);}
    if(mode==35) set(processor,"pressureDepth",1);
    if(mode==36) set(processor,"bendSlew",150);
   }
   if(mode>=37 && mode<=42) {
    set(processor,"sourceMode",1); set(processor,"sourceBank",1); set(processor,"sourceWave",1); set(processor,"output",-6);
    if(mode==37 || mode==38) set(processor,"carrierPass",0.25f);
    if(mode==38) set(processor,"carrierPassLP",1000);
    if(mode==39 || mode==40) {set(processor,"modPass",0.3f);set(processor,"passContourDepth",1);set(processor,"passContour",mode==39 ? 1.0f : 2.0f);}
    if(mode==41 || mode==42) set(processor,"carrierNoise",0.5f);
    if(mode==41) set(processor,"noiseContour",1);
    if(mode==42) set(processor,"noiseCutoff",8000);
   }
   if(mode==6) {set(processor,"gateDb",-45); for(int i=7;i<=12;++i) set(processor,("bandGate"+juce::String(i)).toRawUTF8(),6); }
   if(mode==5) {set(processor,"modPass",0.35f); set(processor,"modHighpass",3500); set(processor,"analysisWidth",1.5f);}
   if(detailsOnly) {set(processor,"stabilize",0); set(processor,"depth",0);}
   if(mode>=80 && mode<=99) {set(processor,"sourceMode",4);set(processor,"envelopeMode",0);set(processor,"stabilize",0.7f);set(processor,"depth",0.25f);if(mode==81 || mode==82 || mode>=87)set(processor,"directDynamics",1);if(mode==82 || mode>=87)set(processor,"directGuard",1);if(mode>=83){set(processor,"lowPreserve",mode==86 || mode==88 ? 0.85f : 1.0f);set(processor,"lowCutoff",mode==83 || mode==85 ? 80 : 120);set(processor,"lowAuto",mode==85 || mode==90 ? 0 : 1);}if(mode>=89 && mode<=90)set(processor,"mix",0.5f);}
   if(mode==81)set(processor,"directGuard",0);
  if(mode==105){set(processor,"sourceMode",4);set(processor,"envelopeMode",0);set(processor,"stabilize",0.7f);set(processor,"depth",0.25f);set(processor,"directDynamics",1);set(processor,"directGuard",1);set(processor,"lowPreserve",1);set(processor,"lowCutoff",120);set(processor,"lowAuto",1);set(processor,"mix",0.75f);}
   if(mode==91 || mode==93 || mode==95 || mode==97 || mode==99){set(processor,"transientMix",0.5f);set(processor,"transientCutoff",1500);set(processor,"transientRelease",120);}
   if(mode>=92 && mode<=99)set(processor,"directDynamics",0);
   if(mode>=94 && mode<=99)set(processor,"stabilize",0);
   if(mode>=96 && mode<=97)set(processor,"lowPreserve",0);
   if(mode>=98 && mode<=99)set(processor,"lowAuto",0);
   if(mode==43) {set(processor,"unvoicedMix",0.65f);set(processor,"unvoicedThreshold",0.4f);}
   if(mode==44) {set(processor,"transientMix",0.65f);set(processor,"transientCutoff",1500);set(processor,"transientRelease",160);}
   if(mode==45) set(processor,"synthesisShift",12);
   if(mode==46) set(processor,"synthesisShift",-12);
   if(mode==47 || mode==48) {set(processor,"synthesisShift",-12);set(processor,"stabilize",1);set(processor,"stabilizeRange",mode==47 ? 0.0f : 1.0f);}
   if(mode==49 || mode==50 || mode==77 || mode==78 || mode==79 || mode==108 || mode==109 || mode==114 || mode==118) {set(processor,"sourceMode",mode==50 ? 2.0f : 1.0f);if(mode==77 || mode==78)set(processor,"vocRelease",15);if(mode==118)set(processor,"vocRelease",5);if(mode==78 || mode==79 || mode==109 || mode==114)set(processor,"envelopeMode",0);if(mode==114)set(processor,"vocRelease",20);if(mode==108 || mode==109)set(processor,"vocRelease",30);set(processor,"sourceWave",0);set(processor,"sourcePitch",48);}
   if(mode==51) {set(processor,"lowPreserve",1);set(processor,"lowCutoff",120);}
   if(mode==54) {set(processor,"sourceMode",1);set(processor,"sourceWave",0);set(processor,"sourcePitch",55);}
   if(mode>=55 && mode<=58) {const float cutoff[]={40,80,160,300};set(processor,"lowPreserve",1);set(processor,"lowCutoff",cutoff[mode-55]);}
   if(mode==59) {set(processor,"stabilize",1);set(processor,"stabilizeRange",2);set(processor,"stabilizeTime",0);}
   if(mode==60) {set(processor,"transientMix",1);set(processor,"transientCutoff",500);set(processor,"transientRelease",160);set(processor,"transientSensitivity",12);}
   if(mode==61) {set(processor,"lowPreserve",1);set(processor,"lowCutoff",120);set(processor,"lowPolarity",1);}
   if(mode==62) set(processor,"directDynamics",1);
   if(mode==70 || mode==71) {set(processor,"directDynamics",1);set(processor,"directSmooth",1);if(mode==71)set(processor,"directGuard",1);}
   if(mode>=73 && mode<=76) {set(processor,"sourceMode",mode==73 || mode==75 ? 0 : 4);set(processor,"transientMix",mode<=74 ? 1 : 0);set(processor,"transientCutoff",500);set(processor,"transientSensitivity",12);set(processor,"transientRelease",250);}
   if(mode==72) {set(processor,"sourceMode",2);set(processor,"sourceWave",2);set(processor,"fusionBlend",1);set(processor,"output",-6);}
   if(mode==63) {set(processor,"lowPreserve",1);set(processor,"lowCutoff",120);set(processor,"lowAuto",1);}
   if(mode==64) {set(processor,"directDynamics",1);set(processor,"directGuard",1);}
   if(mode==67 || mode==68 || mode==69) {set(processor,"directDynamics",1);set(processor,"transientMix",1);set(processor,"transientCutoff",500);set(processor,"transientSensitivity",12);set(processor,"transientRelease",160);if(mode==68 || mode==69)set(processor,"directGuard",1);if(mode==69){set(processor,"outputClip",1);set(processor,"clipCeiling",-1);}}
   if(mode==65 || mode==66) {set(processor,"sourceMode",4);set(processor,"sourcePitch",48);if(mode==65){set(processor,"directDynamics",1);set(processor,"directGuard",1);}}
   if(mode==52 || mode==53 || mode==117 || mode==106 || mode==107 || mode==110 || mode==111 || mode==112 || mode==113 || (mode>=100 && mode<=104)) {
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    std::function<juce::ComboBox*(juce::Component*)> findFactory=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()>=9 && box->getItemText(0)=="Warm Drift" && box->getItemText(8)=="Bass Anchor")return box;for(auto* child:node->getChildren())if(auto* found=findFactory(child))return found;return nullptr;};
    auto* factory=findFactory(editor.get());if(factory==nullptr)return 34;factory->setSelectedId(mode==117 ? 16 : mode==52 ? 9 : mode==53 ? 8 : (mode==106 || mode==107) ? 12 : mode==110 ? 13 : mode==111 ? 10 : mode==112 ? 14 : mode==113 ? 15 : 11,juce::sendNotificationSync);
    if((mode>=101 && mode<=104) || mode==107)set(processor,"mix",0.5f);
    if(mode==102 || mode==104)set(processor,"lowAuto",0);
    if(mode==103)set(processor,"lowPreserve",0);
    if(mode==104)set(processor,"lowPolarity",1);
   }
   processor.setRateAndBufferSizeDetails(reader->sampleRate,blockSize); processor.prepareToPlay(reader->sampleRate,blockSize);
   int previousLowStatus=-1;
   for(int start=0;start<length;start+=blockSize) {
    if(start>=length/2 && start-blockSize<length/2) {
     if(mode==65 || mode==66)set(processor,"sourceMode",1); // Direct to Auto
     if(mode==73 || mode==75)set(processor,"sourceMode",4); // Evolution to Direct
    }
    const int count=std::min(blockSize,length-start); juce::AudioBuffer<float> block(2,count);
    for(int ch=0;ch<2;++ch) block.copyFrom(ch,0,original,std::min(ch,channels-1),start,count);
    juce::MidiBuffer events;
    if(mode==72) {const double times[]={.25,.75,1.25,2.75};for(int event=0;event<4;++event){const int sample=int(times[event]*reader->sampleRate);if(start<=sample && start+count>sample){if(event<2)events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),sample-start);else events.addEvent(juce::MidiMessage::noteOff(1,60),sample-start);}}}
    if(mode==50 || mode==112) {
     if(start==0) for(int note : {48,52,55})events.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);
     const int noteEnd=mode==112 ? length/2 : length-1;if(start<=noteEnd && start+count>noteEnd)for(int note : {48,52,55})events.addEvent(juce::MidiMessage::noteOff(1,note),noteEnd-start);
    }
    if(mode>=25 && mode<=36) {
     if(start==0) events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(mode==29 ? 35 : 100)),0);
     if(start<=length/2 && start+count>length/2) events.addEvent(juce::MidiMessage::noteOff(1,60),length/2-start);
     if(start<=length/4 && start+count>length/4) {
      const int offset=length/4-start;
      if(mode==30 || mode==36) events.addEvent(juce::MidiMessage::pitchWheel(1,16383),offset);
      if(mode==31) events.addEvent(juce::MidiMessage::controllerEvent(1,64,127),offset);
      if(mode==32) events.addEvent(juce::MidiMessage::controllerEvent(1,66,127),offset);
      if(mode==33) events.addEvent(juce::MidiMessage::controllerEvent(1,67,127),offset);
      if(mode==34) events.addEvent(juce::MidiMessage::controllerEvent(1,1,127),offset);
      if(mode==35) events.addEvent(juce::MidiMessage::channelPressureChange(1,127),offset);
     }
     if((mode==31 || mode==32) && start<=3*length/4 && start+count>3*length/4) events.addEvent(juce::MidiMessage::controllerEvent(1,mode==31 ? 64 : 66,0),3*length/4-start);
    }
    processor.processBlock(block,events);
    if((directDefaultOnly && mode==80) || (transientOnly && (mode==94 || mode==95)) || (airOnly && mode==101)) {const int status=processor.getLowAutoStatus();if(status!=previousLowStatus){std::cout<<"LOW AUTO mode="<<mode<<" seconds="<<double(start)/reader->sampleRate<<" status="<<status<<"\n";previousLowStatus=status;}}
    for(int ch=0;ch<channels;++ch) output.copyFrom(ch,start,block,ch,0,count);
   }
  }
  double energy=0; float peak=0;
  for(int ch=0;ch<channels;++ch) for(int i=0;i<length;++i) {
   const float x=output.getSample(ch,i); if(!std::isfinite(x)) return 32;
   energy+=double(x)*x; peak=std::max(peak,std::abs(x));
  }
  const auto name=mode==105 ? "recording-direct-low-auto120-mix75.wav" : mode==102 ? "recording-air-manual-mix50.wav" : mode==103 ? "recording-air-no-low-mix50.wav" : mode==104 ? "recording-air-invert-mix50.wav" : mode==101 ? "recording-air-coverage-mix50.wav" : mode==100 ? "recording-air-coverage-preset.wav" : mode==98 ? "recording-direct-low-manual.wav" : mode==99 ? "recording-direct-transient-low-manual.wav" : mode==96 ? "recording-direct-no-low.wav" : mode==97 ? "recording-direct-transient-no-low.wav" : mode==94 ? "recording-direct-no-balance.wav" : mode==95 ? "recording-direct-transient-no-balance.wav" : mode==92 ? "recording-direct-no-dynamics.wav" : mode==93 ? "recording-direct-transient-no-dynamics.wav" : mode==91 ? "recording-direct-transient-default.wav" : mode<0 ? "recording-original.wav" : mode==4 ? "recording-direct-no-midi.wav" : mode==5 ? "recording-direct-detail.wav" : mode==6 ? "recording-direct-gated.wav" : mode==7 ? "carrier-triangle.wav" : mode==8 ? "carrier-soft-saw.wav" : mode==9 ? "carrier-soft-square.wav" : mode==10 ? "carrier-organ.wav" : mode==11 ? "carrier-pulse25.wav" : mode==12 ? "carrier-fifth.wav" : mode==13 ? "setting-octave.wav" : mode==14 ? "setting-fine.wav" : mode==15 ? "setting-gain.wav" : mode==16 ? "setting-highpass.wav" : mode==17 ? "setting-lowpass.wav" : mode==18 ? "setting-phase.wav" : mode==19 ? "texture-unison.wav" : mode==20 ? "texture-detune.wav" : mode==21 ? "texture-blend.wav" : mode==22 ? "texture-spread.wav" : mode==23 ? "texture-sub.wav" : mode==24 ? "texture-sub-two-octaves.wav" : mode==25 ? "midi-attack.wav" : mode==26 ? "midi-decay.wav" : mode==27 ? "midi-sustain.wav" : mode==28 ? "midi-release.wav" : mode==29 ? "midi-velocity.wav" : mode==30 ? "midi-bend.wav" : mode==31 ? "midi-sustain-pedal.wav" : mode==32 ? "midi-sostenuto.wav" : mode==33 ? "midi-soft-pedal.wav" : mode==34 ? "midi-wheel-unison.wav" : mode==35 ? "midi-pressure.wav" : mode==36 ? "midi-bend-slew.wav" : mode==37 ? "mix-carrier-pass.wav" : mode==38 ? "mix-carrier-pass-low.wav" : mode==39 ? "mix-mod-high-contour.wav" : mode==40 ? "mix-mod-carrier-contour.wav" : mode==41 ? "mix-noise-contour.wav" : mode==42 ? "mix-noise-highpass.wav" : "recording-auto-carrier.wav";
  auto file=directory.getChildFile(mode==118 ? "recording-auto-release5.wav" : mode==117 ? "recording-bass-blend-preset.wav" : mode==114 ? "recording-auto-release20-peak.wav" : mode==113 ? "recording-noise-veil.wav" : mode==112 ? "recording-chord-carrier.wav" : mode==110 ? "recording-balanced-carrier.wav" : mode==111 ? "recording-fast-carrier.wav" : mode==108 ? "recording-auto-release30.wav" : mode==109 ? "recording-auto-release30-peak.wav" : mode==107 ? "recording-air-gentle-mix50.wav" : mode==106 ? "recording-air-gentle-preset.wav" : mode==80 ? "recording-direct-default.wav" : mode==81 ? "recording-direct-dynamics-on.wav" : mode==82 ? "recording-direct-dynamics-guard.wav" : mode==83 ? "recording-direct-low-auto80.wav" : mode==84 ? "recording-direct-low-auto120.wav" : mode==85 ? "recording-direct-low-manual80.wav" : mode==86 ? "recording-direct-low-auto120-85.wav" : mode==87 ? "recording-direct-low-auto120-dynamics.wav" : mode==88 ? "recording-direct-low-auto120-85-dynamics.wav" : mode==89 ? "recording-direct-low-auto120-mix50.wav" : mode==90 ? "recording-direct-low-manual120-mix50.wav" : mode==78 ? "recording-auto-release15-peak.wav" : mode==79 ? "recording-auto-release80-peak.wav" : mode==77 ? "recording-auto-release15.wav" : mode==43 ? "recording-direct-unvoiced.wav" : mode==44 ? "recording-direct-transients.wav" : mode==45 ? "recording-direct-carrier-up.wav" : mode==46 ? "recording-direct-carrier-down.wav" : mode==47 ? "recording-shift-down-stab-2x.wav" : mode==48 ? "recording-shift-down-stab-4x.wav" : mode==49 ? "recording-auto-vocoder.wav" : mode==50 ? "recording-midi-chord-vocoder.wav" : mode==51 ? "recording-direct-low-preserve.wav" : mode==52 ? "recording-bass-anchor-preset.wav" : mode==53 ? "recording-wide-pad-preset.wav" : mode==54 ? "recording-auto-g3-vocoder.wav" : mode==55 ? "recording-low-40.wav" : mode==56 ? "recording-low-80.wav" : mode==57 ? "recording-low-160.wav" : mode==58 ? "recording-low-300.wav" : mode==59 ? "recording-direct-stabilized.wav" : mode==60 ? "recording-direct-strong-transients.wav" : mode==61 ? "recording-low-inverted.wav" : mode==62 ? "recording-direct-dynamics.wav" : mode==63 ? "recording-low-auto.wav" : mode==64 ? "recording-direct-guard.wav" : mode==65 ? "recording-handoff-dynamics.wav" : mode==66 ? "recording-handoff-reference.wav" : mode==67 ? "recording-dynamics-transient.wav" : mode==68 ? "recording-guard-transient.wav" : mode==69 ? "recording-guard-transient-softclip.wav" : mode==70 ? "recording-direct-smoothed.wav" : mode==71 ? "recording-direct-smooth-guard.wav" : mode==72 ? "recording-overlapping-midi.wav" : mode==73 ? "evolution-to-direct-transient.wav" : mode==74 ? "direct-reference-transient.wav" : mode==75 ? "evolution-to-direct-no-transient.wav" : mode==76 ? "direct-reference-no-transient.wav" : name); file.deleteFile();
  std::unique_ptr<juce::OutputStream> stream=file.createOutputStream();
  auto options=juce::AudioFormatWriterOptions{}.withSampleRate(reader->sampleRate).withNumChannels(channels).withBitsPerSample(detailsOnly ? 32 : 24);
  if(detailsOnly) options=options.withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
  auto writer=juce::WavAudioFormat().createWriterFor(stream,options);
  if(!writer || !writer->writeFromAudioSampleBuffer(output,0,length)) return 33;
  std::cout<<file.getFileName()<<" RMS="<<std::sqrt(energy/(length*channels))<<" peak="<<peak<<" (original gain, no normalization)\n";
 }
 return 0;
}
static int renderMixHandoffMaterial(const juce::File& input,const juce::File& directory,float cutoff,bool monoBus,bool focus,float release=80.0f,double sweepPeriod=0.0,bool cosineSweep=false)
{
 juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(input));
 if(!reader || reader->sampleRate<8000 || reader->lengthInSamples<int(reader->sampleRate*1.3) || !directory.createDirectory())return 210;
 const int length=int(std::min(10.0*reader->sampleRate,double(reader->lengthInSamples))),channels=std::min(2,int(reader->numChannels));
 juce::AudioBuffer<float> original(channels,length);if(!reader->read(&original,0,length,0,true,true))return 211;
 const int switchSample=int(reader->sampleRate*.8/128)*128;
 for(int variant=0;variant<3;++variant){WaveEmberProcessor p;if(monoBus){auto layout=p.getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());if(!p.setBusesLayout(layout))return 214;}set(p,"sourceMode",4);set(p,"lowCutoff",cutoff);set(p,"lowAware",focus?1:0);set(p,"vocRelease",release);set(p,"mix",variant==0?0.0f:variant==1?.5f:1.0f);p.setRateAndBufferSizeDetails(reader->sampleRate,128);p.prepareToPlay(reader->sampleRate,128);juce::AudioBuffer<float> output(channels,length);int status=-1;
  for(int start=0;start<length;start+=128){if(sweepPeriod>0.0 && variant==0) {
   const double seconds=double(start)/reader->sampleRate;
   const double phase=std::fmod(std::max(0.0,seconds-.25),sweepPeriod)/sweepPeriod;
   const double mix=cosineSweep ? .5*(1.0-std::cos(juce::MathConstants<double>::twoPi*phase))
                                : 1.0-std::abs(2.0*phase-1.0);
   set(p,"mix",float(mix));
  } else if(sweepPeriod==0.0 && start==switchSample)set(p,"mix",1);const int n=std::min(128,length-start);juce::AudioBuffer<float> block(monoBus?1:2,n);for(int ch=0;ch<block.getNumChannels();++ch)block.copyFrom(ch,0,original,std::min(ch,channels-1),start,n);juce::MidiBuffer midi;p.processBlock(block,midi);const int current=p.getLowAutoStatus();if(current!=status){std::cout<<"variant="<<variant<<" seconds="<<double(start)/reader->sampleRate<<" status="<<current<<"\n";status=current;}for(int ch=0;ch<channels;++ch){for(int i=0;i<n;++i)if(!std::isfinite(block.getSample(std::min(ch,block.getNumChannels()-1),i)))return 212;output.copyFrom(ch,start,block,std::min(ch,block.getNumChannels()-1),0,n);}}
  auto file=directory.getChildFile(variant==0?(sweepPeriod>0.0?"mix-sweep.wav":"switch-from-dry.wav"):variant==1?"switch-from-half.wav":"reference-full.wav");file.deleteFile();std::unique_ptr<juce::OutputStream> stream=file.createOutputStream();auto options=juce::AudioFormatWriterOptions{}.withSampleRate(reader->sampleRate).withNumChannels(channels).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);auto writer=juce::WavAudioFormat().createWriterFor(stream,options);if(!writer || !writer->writeFromAudioSampleBuffer(output,0,length))return 213;
 }
 std::cout<<"switch sample="<<switchSample<<" rate="<<reader->sampleRate<<"\n";return 0;
}
static int testReviewFixes()
{
 WaveEmberProcessor processor;
 std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
 const auto find = [](auto&& self, juce::Component& component, const auto& match) -> juce::Component* {
  if (match(component)) return &component;
  for (auto* child : component.getChildren())
   if (auto* found=self(self,*child,match)) return found;
  return nullptr;
 };
 const auto byName = [&](const juce::String& name) {
  return find(find,*editor,[&](const auto& component) { return component.getName()==name; });
 };
 const auto button = [&](const juce::String& text) {
  return dynamic_cast<juce::TextButton*>(find(find,*editor,[&](auto& component) {
   const auto* found=dynamic_cast<juce::TextButton*>(&component);
   return found && found->getButtonText()==text;
  }));
 };
 const auto tick = [] {
  juce::Thread::sleep(45);
  juce::Timer::callPendingTimersSynchronously();
 };
 const auto value = [&](const char* id) { return processor.parameters().getRawParameterValue(id)->load(); };
 const auto near = [](float a,float b) {return std::abs(a-b)<1.0e-5f;};
 const auto check = [](bool pass,const char* message) {
  if (!pass) std::cerr << "Review regression: " << message << '\n';
  return pass;
 };
 auto* mix=dynamic_cast<juce::Slider*>(byName("WET MIX"));
 auto* output=dynamic_cast<juce::Slider*>(byName("OUTPUT (dB)"));
 auto* source=dynamic_cast<juce::ComboBox*>(byName("SOURCE MODE"));
 auto* undo=button("UNDO");
 auto* skip=button("SKIP");
 auto* compare=button("A/B: A");
 auto* carrier=button("CARRIER");
 auto* shape=button("SHAPE");
 auto* preset=dynamic_cast<juce::ComboBox*>(find(find,*editor,[](auto& component) {
  const auto* combo=dynamic_cast<juce::ComboBox*>(&component);
  return combo && combo->getNumItems()==16 && combo->getItemText(15)=="Bass Blend";
 }));
 if (!check(mix && output && source && undo && skip && compare && carrier && shape && preset,
            "all public controls are present")) return 1;
 mix->setValue(.64,juce::sendNotificationSync);
 source->setSelectedItemIndex(1,juce::sendNotificationSync);
 undo->onClick();
 if (!check(value("sourceMode")==4 && near(value("mix"),.64f),
            "UNDO restores the most recent mode change without changing the prior MIX edit")) return 2;
 undo->onClick();
 if (!check(near(value("mix"),1), "the older edit remains independently undoable")) return 3;

 output->setValue(-3,juce::sendNotificationSync);
 mix->setValue(.62,juce::sendNotificationSync);
 set(processor,"mix",.72f);
 tick();
 auto* conflict=dynamic_cast<juce::Label*>(byName("Undo conflict"));
 if (!check(!undo->isEnabled() && skip->isVisible() && skip->getTooltip().contains("Mix")
            && conflict && conflict->isVisible() && conflict->getText().contains("Mix"),
            "the newest conflict names its parameter and exposes SKIP")) return 4;
 skip->onClick();
 if (!check(undo->isEnabled() && !skip->isVisible() && !conflict->isVisible()
            && near(value("mix"),.72f) && near(value("output"),-3),
            "SKIP changes only the history")) return 5;
 undo->onClick();
 if (!check(near(value("output"),0) && near(value("mix"),.72f),
            "the earlier OUTPUT edit is restored while host MIX is retained")) return 6;

 compare->onClick();
 preset->setSelectedId(16,juce::sendNotificationSync);
 if (!check(preset->getTextWhenNothingSelected()=="Applied: Bass Blend" && near(value("mix"),.5f),
            "factory application records its name and original values in B")) return 7;
 mix->setValue(.38,juce::sendNotificationSync);
 tick();
 if (!check(preset->getTextWhenNothingSelected()=="Applied: Bass Blend *" && preset->getDescription().contains("modified"),
            "a manual parameter edit marks the active preset as modified")) return 8;
 undo->onClick();
 if (!check(near(value("mix"),.5f) && preset->getTextWhenNothingSelected()=="Applied: Bass Blend",
            "undoing the modification restores the factory state marker")) return 9;
 undo->onClick();
 if (!check(near(value("mix"),.72f) && preset->getTextWhenNothingSelected()=="Choose a preset...",
            "undoing the preset restores the pre-load parameters and origin label")) return 10;
 preset->setSelectedId(16,juce::sendNotificationSync);
 compare->onClick();
 if (!check(preset->getTextWhenNothingSelected()=="Choose a preset..." && near(value("mix"),.72f),
            "A preserves its own origin and values while comparing B")) return 11;
 compare->onClick();
 if (!check(preset->getTextWhenNothingSelected()=="Applied: Bass Blend" && near(value("mix"),.5f),
            "returning to B restores its own factory origin")) return 12;

 auto stateSource=std::make_unique<WaveEmberProcessor>();
 set(*stateSource,"mix",.43f);
 juce::MemoryBlock restoredState;
 stateSource->getStateInformation(restoredState);
 processor.setStateInformation(restoredState.getData(),int(restoredState.getSize()));
 compare->onClick();
 if (!check(near(value("mix"),.43f) && compare->getButtonText()=="A/B: B"
            && preset->getTextWhenNothingSelected()=="Choose a preset..."
            && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "immediate A/B after a host restore starts a fresh comparison without rewriting restored parameters")) return 17;
 preset->setSelectedId(16,juce::sendNotificationSync);
 processor.setStateInformation(restoredState.getData(),int(restoredState.getSize()));
 const auto editorReset=[&] {
  return compare->getButtonText()=="A/B: A" && preset->getTextWhenNothingSelected()=="Choose a preset..." && !undo->isEnabled();
 };
 for (int poll=0; poll<12 && !editorReset(); ++poll) tick();
 if (!check(near(value("mix"),.43f) && editorReset(),
            "the open editor clears both comparison slots and preset feedback after a host restore")) {
  std::cerr << "MIX=" << value("mix") << " slot=" << compare->getButtonText()
            << " preset=" << preset->getTextWhenNothingSelected() << " undo=" << undo->isEnabled() << '\n';
  return 18;
 }

 auto* graph=find(find,*editor,[](const auto& component) {
  return component.isVisible() && component.getName()=="Envelope edit map";
 });
 if (!check(graph!=nullptr,"the envelope map is visible")) return 19;
 const juce::Point<float> start(48,78), finish(870,192);
 const auto mouseEvent=[&](juce::Point<float> position, bool dragged, int modifiers) {
  const auto now=juce::Time::getCurrentTime();
  return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),position,
   juce::ModifierKeys(modifiers),0,0,0,0,0,graph,graph,now,start,now,1,dragged);
 };
 mix->setValue(.61,juce::sendNotificationSync);
 graph->mouseDown(mouseEvent(start,false,juce::ModifierKeys::leftButtonModifier));
 graph->mouseDrag(mouseEvent(finish,true,juce::ModifierKeys::leftButtonModifier));
 graph->mouseUp(mouseEvent(finish,true,0));
 if (!check(!near(value("bandDepth1"),1) && !near(value("bandDepth2"),1),
            "the stroke edits multiple band points")) return 20;
 undo->onClick();
 if (!check(near(value("bandDepth1"),1) && near(value("bandDepth2"),1) && near(value("mix"),.61f),
            "one undo restores the whole map stroke before any earlier control edit")) return 21;
 undo->onClick();
 if (!check(near(value("mix"),.43f) && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "the preceding MIX edit is a separate undo entry")) return 22;
 graph->mouseDown(mouseEvent(start,false,juce::ModifierKeys::leftButtonModifier));
 graph->mouseDrag(mouseEvent(finish,true,juce::ModifierKeys::leftButtonModifier));
 set(processor,"bandDepth2",2);
 graph->mouseDrag(mouseEvent(start,true,juce::ModifierKeys::leftButtonModifier));
 graph->mouseUp(mouseEvent(start,true,0));
 if (!check(near(value("bandDepth2"),2) && processor.editHistory().status()==ControlEditHistory::UndoStatus::changedExternally,
            "host changes to a visited point survive a stroke and block partial undo")) return 23;
 skip->onClick();
 if (!check(near(value("bandDepth2"),2) && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "skipping the conflicting stroke leaves all parameters untouched")) return 24;
 processor.setStateInformation(restoredState.getData(),int(restoredState.getSize()));
 graph->mouseDown(mouseEvent(start,false,juce::ModifierKeys::leftButtonModifier));
 processor.setStateInformation(restoredState.getData(),int(restoredState.getSize()));
 graph->mouseDrag(mouseEvent(finish,true,juce::ModifierKeys::leftButtonModifier));
 graph->mouseUp(mouseEvent(finish,true,0));
 if (!check(near(value("bandDepth1"),1) && near(value("bandDepth2"),1)
            && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "a host restore interrupts an active stroke and prevents stale writes and history")) return 25;

 graph->mouseDown(mouseEvent(start,false,juce::ModifierKeys::leftButtonModifier));
 const float painted=value("bandDepth1");
 preset->setSelectedId(16,juce::sendNotificationSync);
 graph->mouseDrag(mouseEvent(finish,true,juce::ModifierKeys::leftButtonModifier));
 graph->mouseUp(mouseEvent(finish,true,0));
 if (!check(!near(painted,1) && near(value("bandDepth1"),1) && near(value("bandDepth2"),1),
            "late graph motion cannot edit the applied preset")) return 26;
 undo->onClick();
 if (!check(near(value("bandDepth1"),painted) && near(value("mix"),.43f),
            "undoing the preset restores the sound at the end of the interrupted stroke")) return 27;
 undo->onClick();
 if (!check(near(value("bandDepth1"),1) && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "the completed portion of the stroke is independently undoable")) return 28;

 preset->setSelectedId(16,juce::sendNotificationSync);
 compare->onClick();
 undo->onClick();
 if (!check(compare->getButtonText()=="A/B: B" && near(value("mix"),.43f)
            && preset->getTextWhenNothingSelected()=="Choose a preset...",
            "undo immediately after the first clone restores B's inherited origin with its parameters")) return 29;
 compare->onClick();
 if (!check(near(value("mix"),.5f) && preset->getTextWhenNothingSelected()=="Applied: Bass Blend",
            "undo in the first clone preserves the original slot's factory origin")) return 30;
 mix->setValue(.57,juce::sendNotificationSync);
 compare->onClick();
 set(processor,"mix",.78f);
 tick();
 if (!check(skip->isVisible() && skip->getTooltip().contains("current A/B slot"),
            "a conflicting A/B switch explains that older records cross slots")) return 31;
 skip->onClick();
 if (!check(compare->getButtonText()=="A/B: B" && near(value("mix"),.78f)
            && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "skipping a conflicting switch keeps the current sound and retires history from the other slot")) return 32;
 mix->setValue(.68,juce::sendNotificationSync);
 undo->onClick();
 if (!check(near(value("mix"),.78f) && compare->getButtonText()=="A/B: B",
            "fresh edits are undoable after skipping a conflicting switch")) return 33;

 carrier->setToggleState(true,juce::dontSendNotification);
 carrier->onClick();
 shape->setToggleState(true,juce::dontSendNotification);
 shape->onClick();
 editor->setSize(864,738);
 if (!check(source->isVisible() && source->getItemText(0)=="Evolution Only" && button("LOW") && button("STAB+"),
            "source mode and stable output page names remain at minimum size")) return 13;
 if (!check(mix->getTitle()=="WET MIX" && output->getTitle()=="OUTPUT (dB)",
            "numeric controls export their actual parameter names")) return 14;

 processor.setRateAndBufferSizeDetails(48000,128);
 processor.prepareToPlay(48000,128);
 juce::AudioBuffer<float> audio(2,128);
 juce::MidiBuffer midi;
 audio.clear();
 processor.processBlockBypassed(audio,midi);
 if (!check(processor.lastBlockWasBypassed(),"the real bypass callback reports bypass")) return 15;
 processor.processBlock(audio,midi);
 if (!check(!processor.lastBlockWasBypassed(),"normal processing clears the bypass report")) return 16;
 std::cout << "Review fixes passed: graph stroke undo, host restore, choice undo, conflict skip, preset metadata, control names, small layout and bypass signal.\n";
 return 0;
}

static int testControlEditing()
{
 WaveEmberProcessor processor;
 std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
 const auto find = [](auto&& self, juce::Component& component, const auto& match) -> juce::Component* {
  if (match(component)) return &component;
  for (auto* child : component.getChildren())
   if (auto* found = self(self, *child, match)) return found;
  return nullptr;
 };
 auto* mix = dynamic_cast<juce::Slider*>(find(find, *editor, [](auto& component) {
  return component.getName() == "WET MIX";
 }));
 if (!mix) {
  std::cerr << "WET MIX is not exposed as a named numeric control\n";
  return 1;
 }
 if (mix->getTitle() != "WET MIX") {
  std::cerr << "WET MIX has no exported accessibility title\n";
  return 35;
 }
 auto* parameter = processor.parameters().getParameter("mix");
 struct Gestures final : juce::AudioProcessorParameter::Listener
 {
  explicit Gestures(juce::AudioProcessorParameter& p) : observed(p) { observed.addListener(this); }
  ~Gestures() override { observed.removeListener(this); }
  void parameterValueChanged(int, float) override { ++values; }
  void parameterGestureChanged(int, bool began) override { if (began) ++begins; else ++ends; }
  juce::AudioProcessorParameter& observed;
  int begins=0, ends=0, values=0;
 } gestures(*parameter);
 const auto near = [](double a, double b) { return std::abs(a - b) < 1.0e-5; };
 const auto check = [](bool condition, const char* test) {
  if (!condition) std::cerr << "Control editing: " << test << '\n';
  return condition;
 };
 parameter->setValueNotifyingHost(0.5f);
 const auto event = [&](juce::Point<float> pos, juce::ModifierKeys::Flags mods, bool dragged, int clicks=1) {
  const auto origin = mix->getLocalBounds().getCentre().toFloat().withY(22.0f);
  const auto now = juce::Time::getCurrentTime();
  return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys(mods),
                          0, 0, 0, 0, 0, mix, mix, now, origin, now, clicks, dragged);
 };
 const auto origin = mix->getLocalBounds().getCentre().toFloat().withY(22.0f);
 const auto left = juce::ModifierKeys::leftButtonModifier;
 const auto shift = static_cast<juce::ModifierKeys::Flags>(left | juce::ModifierKeys::shiftModifier);
 mix->mouseDown(event(origin, shift, false));
 mix->mouseDrag(event(origin.translated(25, 0), shift, true));
 if (std::abs(parameter->getValue() - 0.51f) > 1.0e-5f) {
  std::cerr << "Shift drag did not advance WET MIX from .50 to .51\n";
  return 2;
 }
 mix->mouseDrag(event(origin.translated(25, 0), left, true));
 if (std::abs(parameter->getValue() - 0.51f) > 1.0e-5f) return 3;
 mix->mouseDrag(event(origin.translated(50, 0), left, true));
 mix->mouseUp(event(origin.translated(50, 0), juce::ModifierKeys::noModifiers, true));
 if (!check(near(parameter->getValue(), .61) && gestures.begins==1 && gestures.ends==1,
            "one matched host gesture for both drag speeds")) return 4;
 if (!check(processor.editHistory().undo() && near(parameter->getValue(), .5)
            && !processor.editHistory().undo(), "one undo restores the entire drag")) return 5;
 mix->mouseDown(event(origin,left,false));
 mix->mouseUp(event(origin,left,false));
 if (!check(near(parameter->getValue(),.5), "single knob click only sets focus")) return 30;
 const auto secondClick=event(origin,left,false,2);
 mix->mouseDown(secondClick);
 mix->mouseUp(secondClick);
 mix->mouseDoubleClick(secondClick);
 if (!check(near(parameter->getValue(),1) && processor.editHistory().undo() && near(parameter->getValue(),.5),
            "double-click resets to the parameter default with one undo")) return 31;
 mix->mouseWheelMove(event(origin,juce::ModifierKeys::noModifiers,false),{0,0.4f,false,false,false});
 if (!check(near(parameter->getValue(),.5) && !processor.editHistory().undo(),
            "the mouse wheel does not edit a numeric parameter")) return 32;

 const auto openDraft = [&](juce::Slider& slider) {
  slider.keyPressed(juce::KeyPress(juce::KeyPress::F2Key));
  return dynamic_cast<juce::TextEditor*>(find(find, slider, [](auto& component) {
   return component.isVisible() && dynamic_cast<juce::TextEditor*>(&component)!=nullptr;
  }));
 };
 auto* draft = openDraft(*mix);
 if (!check(draft!=nullptr, "F2 opens the numeric editor")) return 6;
 if (!check(draft->getTitle()=="WET MIX value", "the editor exports a parameter-specific title")) return 36;
 const auto beginsBeforeDraft = gestures.begins;
 draft->setText("0.25",false);
 draft->setHighlightedRegion({2,4});
 parameter->setValueNotifyingHost(.72f);
 if (!check(draft->isVisible() && draft->getText()=="0.25" && draft->getHighlightedRegion()==juce::Range<int>(2,4)
            && near(mix->getValue(), .72) && gestures.begins==beginsBeforeDraft,
            "host update preserves text and selection while updating actual value")) return 7;
 draft->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
 if (!check(!draft->isVisible() && near(mix->getValue(), .72) && near(parameter->getValue(), .72)
            && !processor.editHistory().undo(), "Escape reveals newest host value without a history entry")) return 8;
 draft = openDraft(*mix);
 if (!draft) return 9;
 draft->setText("0.38",false);
 parameter->setValueNotifyingHost(.81f);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 if (!check(!draft->isVisible() && near(parameter->getValue(), .38) && gestures.begins==beginsBeforeDraft+1
            && gestures.begins==gestures.ends && processor.editHistory().undo() && near(parameter->getValue(), .81),
            "Enter commits once and undo uses the value at submission")) return 10;
 parameter->setValueNotifyingHost(.5f);
 draft=openDraft(*mix);
 if (!draft) return 37;
 parameter->setValueNotifyingHost(.81f);
 draft->selectAll();
 draft->insertTextAtCaret("0.5");
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 if (!check(near(parameter->getValue(),.5) && processor.editHistory().undo() && near(parameter->getValue(),.81),
            "retyping the initial value overrides the live automated value and is undoable")) return 38;
 draft=openDraft(*mix);
 if (!draft) return 39;
 parameter->setValueNotifyingHost(.76f);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 if (!check(near(parameter->getValue(),.76) && !processor.editHistory().undo(),
            "an untouched draft leaves the live value alone")) return 40;
 parameter->setValueNotifyingHost(.81f);

 const auto beginsBeforeEscape = gestures.begins;
 mix->mouseDown(event(origin, left, false));
 mix->mouseDrag(event(origin.translated(-15,0), left, true));
 mix->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
 mix->mouseUp(event(origin.translated(-15,0), juce::ModifierKeys::noModifiers, true));
 if (!check(near(parameter->getValue(),.81) && !processor.editHistory().undo()
            && gestures.begins==beginsBeforeEscape+1 && gestures.begins==gestures.ends,
            "Escape rolls back a drag and pairs its host gesture")) return 11;
 mix->mouseDown(event(origin, left, false));
 mix->mouseDrag(event(origin.translated(-15,0), left, true));
 parameter->setValueNotifyingHost(.65f);
 mix->mouseDrag(event(origin.translated(-25,0), left, true));
 mix->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
 if (!check(near(parameter->getValue(),.65) && !processor.editHistory().undo(),
            "Escape never replaces a concurrent host value")) return 12;

 const auto stateSource=std::make_unique<WaveEmberProcessor>();
 const auto stateWithMix=[&](float mixValue) {
  set(*stateSource,"mix",mixValue);
  juce::MemoryBlock state;
  stateSource->getStateInformation(state);
  return state;
 };
 const auto restore=[&](const juce::MemoryBlock& state) {
  processor.setStateInformation(state.getData(),int(state.getSize()));
 };
 const auto recall43=stateWithMix(.43f);
 const auto recall60=stateWithMix(.60f);
 bool restoreSafe=true;
 draft=openDraft(*mix);
 if (!draft) return 41;
 draft->setText(".28",false);
 const auto beforeDraftRestore=gestures.begins;
 restore(recall43);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 restoreSafe &= check(!draft->isVisible() && near(mix->getValue(),.43) && near(parameter->getValue(),.43)
                      && gestures.begins==beforeDraftRestore
                      && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
                      "Enter cannot submit a draft belonging to the previous host state");

 parameter->setValueNotifyingHost(.50f);
 const auto beforeDragRestore=gestures.begins;
 mix->mouseDown(event(origin,left,false));
 mix->mouseDrag(event(origin.translated(25,0),left,true));
 if (!check(near(parameter->getValue(),.60) && gestures.begins==beforeDragRestore+1,
            "the knob gesture is in progress before loading state")) return 42;
 restore(recall60);
 mix->mouseDrag(event(origin.translated(50,0),left,true));
 mix->mouseUp(event(origin.translated(50,0),juce::ModifierKeys::noModifiers,true));
 restoreSafe &= check(near(mix->getValue(),.60) && near(parameter->getValue(),.60)
                      && gestures.begins==beforeDragRestore+1 && gestures.ends==gestures.begins
                      && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
                      "a host recall at the same value still ends the old drag and discards its undo entry");

 parameter->setValueNotifyingHost(.40f);
 const auto beforePendingRestore=gestures.begins;
 mix->mouseDown(event(origin,left,false));
 restore(recall60);
 mix->mouseDrag(event(origin.translated(25,0),left,true));
 mix->mouseUp(event(origin.translated(25,0),juce::ModifierKeys::noModifiers,true));
 restoreSafe &= check(near(mix->getValue(),.60) && near(parameter->getValue(),.60)
                      && gestures.begins==beforePendingRestore
                      && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
                      "the restored value survives movement of a pointer captured before the restore");

 restore(recall43);
 draft=openDraft(*mix);
 if (!draft) return 43;
 draft->setText(".33",false);
 restore(recall43);
 for (int poll=0;poll<12 && draft->isVisible();++poll) {
  juce::Thread::sleep(45);
  juce::Timer::callPendingTimersSynchronously();
 }
 restoreSafe &= check(!draft->isVisible() && near(mix->getValue(),.43)
                      && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
                      "the open editor closes a stale draft even if the restored value is unchanged");
 if (!restoreSafe) return 44;

 auto* release = dynamic_cast<juce::Slider*>(find(find, *editor, [](auto& component) {
  return component.getName()=="RELEASE (ms)";
 }));
 if (!release || !(draft=openDraft(*release))) return 13;
 draft->setText("10 Hz",false);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 if (!check(draft->isVisible() && near(release->getValue(),80) && draft->getHelpText().contains("ms"),
            "invalid unit preserves draft and parameter and explains the expected unit")) return 14;
 draft->setText("4 ms",false);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 if (!check(near(release->getValue(),5), "finite text is clamped to the legal minimum")) return 15;
 release->keyPressed(juce::KeyPress(juce::KeyPress::rightKey));
 if (!check(near(release->getValue(),5.1), "keyboard uses the parameter interval")) return 16;

 auto* output = dynamic_cast<juce::Slider*>(find(find, *editor, [](auto& component) {
  return component.getName()=="OUTPUT (dB)";
 }));
 if (!output || !output->isVisible()) return 17;
 const auto sliderEvent = [&](juce::Point<float> pos, juce::Point<float> down, juce::ModifierKeys::Flags mods, bool dragged) {
  const auto now=juce::Time::getCurrentTime();
  return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),pos,
   juce::ModifierKeys(mods),0,0,0,0,0,output,output,now,down,now,1,dragged);
 };
 const auto farEnd = juce::Point<float>(output->getPositionOfValue(-15.0), float(output->getHeight())*.5f);
 const auto outputStart = output->getValue();
 output->mouseDown(sliderEvent(farEnd,farEnd,left,false));
 if (!check(near(output->getValue(),outputStart), "track mouse-down does not commit")) return 18;
 const auto outside = farEnd.withY(-12);
 output->mouseDrag(sliderEvent(outside,farEnd,left,true));
 output->mouseUp(sliderEvent(outside,farEnd,juce::ModifierKeys::noModifiers,true));
 if (!check(near(output->getValue(),outputStart), "leaving the track cancels its candidate")) return 19;
 output->mouseDown(sliderEvent(farEnd,farEnd,left,false));
 output->mouseUp(sliderEvent(farEnd,farEnd,juce::ModifierKeys::noModifiers,false));
 if (!check(near(output->getValue(),-15), "track click commits at mouse-up")) return 20;
 const auto quarterTrack=(output->getPositionOfValue(12)-output->getPositionOfValue(-24))*.25f;
 const auto fineTarget=farEnd.translated(quarterTrack,0);
 output->mouseDown(sliderEvent(farEnd,farEnd,shift,false));
 output->mouseDrag(sliderEvent(fineTarget,farEnd,shift,true));
 output->mouseUp(sliderEvent(fineTarget,farEnd,juce::ModifierKeys::noModifiers,true));
 if (!check(near(output->getValue(),-14.1) && processor.editHistory().undo() && near(output->getValue(),-15),
            "slider fine drag changes by a tenth of normal travel and undoes in one step")) return 27;
 const auto maximum = farEnd.withX(output->getPositionOfValue(12));
 output->mouseDown(sliderEvent(maximum,maximum,left,false));
 output->mouseUp(sliderEvent(maximum,maximum,juce::ModifierKeys::noModifiers,false));
 if (!check(near(output->getValue(),12), "the right endpoint is clickable")) return 33;
 const auto awayFromMaximum = maximum.translated(-quarterTrack,0);
 output->mouseDown(sliderEvent(maximum,maximum,left,false));
 output->mouseDrag(sliderEvent(awayFromMaximum,maximum,left,true));
 output->mouseUp(sliderEvent(awayFromMaximum,maximum,juce::ModifierKeys::noModifiers,true));
 if (!check(near(output->getValue(),3) && processor.editHistory().undo() && near(output->getValue(),12),
            "the thumb can be dragged away from the maximum")) return 34;
 output->mouseDown(sliderEvent(farEnd,farEnd,left,false));
 restore(recall60);
 output->mouseUp(sliderEvent(farEnd,farEnd,juce::ModifierKeys::noModifiers,false));
 if (!check(near(output->getValue(),0) && processor.editHistory().status()==ControlEditHistory::UndoStatus::empty,
            "recall cancels a track click that was waiting for mouse-up")) return 45;
 restore(recall60);
 output->setValue(-6,juce::sendNotificationSync);
 if (!check(near(output->getValue(),-6) && processor.editHistory().undo() && near(output->getValue(),0),
            "an explicit new value edit works immediately after recall")) return 46;

 const auto button = [&](const char* text) {
  return dynamic_cast<juce::Button*>(find(find,*editor,[text](auto& component) {
   if (auto* b=dynamic_cast<juce::Button*>(&component)) return b->getButtonText()==text;
   return false;
  }));
 };

 auto* compare=button("A/B: A");
 auto* preset=dynamic_cast<juce::ComboBox*>(find(find,*editor,[](auto& component) {
  auto* combo=dynamic_cast<juce::ComboBox*>(&component);
  return combo && combo->getNumItems()==16 && combo->getItemText(15)=="Bass Blend";
 }));
 if (!compare || !preset) return 47;
 bool switchSafe=true;
 restore(recall60);
 draft=openDraft(*mix);
 if (!draft) return 48;
 draft->setText(".21",false);
 preset->setSelectedId(16,juce::sendNotificationSync);
 draft->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
 switchSafe &= check(!draft->isVisible() && near(parameter->getValue(),.5)
                     && processor.editHistory().undo() && near(parameter->getValue(),.6)
                     && !processor.editHistory().undo(),
                     "preset load discards an old draft and produces just one undo step");

 restore(recall60);
 compare->onClick();
 set(processor,"mix",.5f);
 mix->mouseDown(event(origin,left,false));
 mix->mouseDrag(event(origin.translated(25,0),left,true));
 const bool dragWasOpen=near(parameter->getValue(),.6) && gestures.begins==gestures.ends+1;
 compare->onClick();
 mix->mouseDrag(event(origin.translated(50,0),left,true));
 mix->mouseUp(event(origin.translated(50,0),juce::ModifierKeys::noModifiers,true));
 switchSafe &= check(dragWasOpen && gestures.begins==gestures.ends && near(parameter->getValue(),.6)
                     && processor.editHistory().undo() && compare->getButtonText()=="A/B: B"
                     && near(parameter->getValue(),.6)
                     && processor.editHistory().undo() && near(parameter->getValue(),.5),
                     "an equal-valued A/B switch ends the old drag and undoes before the drag");

 restore(recall60);
 preset->setSelectedId(16,juce::sendNotificationSync);
 compare->onClick();
 output->mouseDown(sliderEvent(farEnd,farEnd,left,false));
 compare->onClick();
 output->mouseUp(sliderEvent(farEnd,farEnd,juce::ModifierKeys::noModifiers,false));
 switchSafe &= check(near(output->getValue(),0) && processor.editHistory().undo()
                     && compare->getButtonText()=="A/B: B" && near(output->getValue(),0)
                     && preset->getTextWhenNothingSelected()=="Applied: Bass Blend",
                     "an A/B switch cancels a pending track click and restores the slot on undo");
 if (!switchSafe) return 49;
 restore(recall60);
 auto* source=dynamic_cast<juce::ComboBox*>(find(find,*editor,[](auto& component) {
  return component.getName()=="SOURCE MODE";
 }));
 auto* freeze=button("FREEZE MOD");
 auto* freezeParam=processor.parameters().getParameter("vocFreeze");
 const juce::KeyPress space(juce::KeyPress::spaceKey);
 if (!source || !freeze) return 50;
 auto& keyboard=static_cast<juce::Component&>(*freeze);
 keyboard.keyPressed(space);
 source->setSelectedItemIndex(1,juce::sendNotificationAsync);
 compare->onClick();
 keyboard.keyStateChanged(false);
 if (!check(freezeParam->getValue()==0,"releasing a button held before A/B leaves the new slot unchanged")) return 52;
 preset->setSelectedId(16,juce::sendNotificationAsync);
 compare->onClick();
 auto* carrier=button("CARRIER");
 auto* envelope=button("ENV");
 auto* shape=button("SHAPE");
 if (!carrier || !envelope || !shape || !button("UNDO")) return 21;
 const auto selectPage=[](juce::Button& b) {
  b.setToggleState(!b.getToggleState(), juce::dontSendNotification);
  b.onClick();
 };
 selectPage(*carrier);
 selectPage(*envelope);
 selectPage(*shape);
 if (!check(!envelope->getToggleState() && shape->getToggleState(),"carrier pages are mutually exclusive")) return 22;
 selectPage(*shape);
 if (!check(!envelope->getToggleState() && !shape->getToggleState(),"closing SHAPE returns to carrier settings")) return 23;

 if (!check(keyboard.keyPressed(space) && keyboard.keyPressed(space) && freezeParam->getValue()==0,
            "holding or repeating Space does not activate a button")) return 25;
 keyboard.keyStateChanged(false);
 draft=openDraft(*mix);
 if (!draft) return 28;
 draft->setText("0.11",false);
 std::thread automation([parameter] { parameter->setValueNotifyingHost(.68f); });
 automation.join();
 int keyboardResult=26;
 auto* messages=juce::MessageManager::getInstance();
 juce::MessageManager::callAsync([&] {
  if (!check(near(processor.parameters().getRawParameterValue("sourceMode")->load(),4)
             && preset->getTextWhenNothingSelected()=="Choose a preset...",
             "queued combo and preset selections cannot apply after an A/B switch")) {
   keyboardResult=51;
   messages->stopDispatchLoop();
   return;
  }
  if (check(freezeParam->getValue()==1 && processor.editHistory().undo() && freezeParam->getValue()==0,
            "Space release flips once and adds one undo entry")) {
   keyboardResult=29;
   if (check(draft->isVisible() && draft->getText()=="0.11" && near(mix->getValue(),.68),
             "asynchronous host parameter transport preserves the open draft")) {
    draft->keyPressed(juce::KeyPress(juce::KeyPress::tabKey));
    if (check(!draft->isVisible() && near(parameter->getValue(),.68), "Tab discards the draft")) keyboardResult=0;
   }
  }
  messages->stopDispatchLoop();
 });
 messages->runDispatchLoop();
 if (keyboardResult!=0) return keyboardResult;
 std::cout << "Control editing passed: Shift drag, gesture pairing and undo, automation while typing, host recall, preset and A/B switches, track clicks and keyboard buttons.\n";
 return 0;
}

#if JUCE_WINDOWS
int wmain(int argc,wchar_t** argv)
#else
int main(int argc,char** argv)
#endif
{
 juce::ScopedJuceInitialiser_GUI gui;
 if (argc > 1 && juce::String(argv[1]) == "--control-editing") return testControlEditing();
 if (argc > 1 && juce::String(argv[1]) == "--review-fixes") return testReviewFixes();
 if(argc>=5 && argc<=7 && juce::String(argv[1])=="--direct-short-mix") {
  const float release=juce::jlimit(5.0f,80.0f,juce::String(argv[4]).getFloatValue());
  const double period=argc>=6 ? juce::String(argv[5]).getDoubleValue() : .72;
  if(!std::isfinite(period) || period<.1 || period>4.0) return 215;
  const bool cosineSweep=argc==7 && juce::String(argv[6])=="cosine";
  if(argc==7 && !cosineSweep) return 215;
  return renderMixHandoffMaterial(juce::File(argv[2]),juce::File(argv[3]),120.0f,false,true,release,period,cosineSweep);
 }
 if((argc>=4 && argc<=7) && juce::String(argv[1])=="--mix-handoff-material")return renderMixHandoffMaterial(juce::File(argv[2]),juce::File(argv[3]),argc>=5 ? juce::String(argv[4]).getFloatValue() : 120.0f,argc>=6 && juce::String(argv[5])=="mono",argc==7 && juce::String(argv[6])=="focus");
 if(argc==2 && (juce::String(argv[1])=="--mix-handoff-probe" || juce::String(argv[1])=="--mix-handoff-check")) {
  const bool checkHandoff=juce::String(argv[1])=="--mix-handoff-check";
  for(double rate : {44100.0,48000.0,96000.0}) for(double hz : {55.0,110.0,165.0,220.0,330.0}) {
   std::array<double,3> earlyRatios{},lateRatios{};int variant=0;
   for(float initial : {0.0f,.5f,1.0f}) {
   std::array<std::unique_ptr<WaveEmberProcessor>,3> ps;for(int k=0;k<3;++k){ps[k]=std::make_unique<WaveEmberProcessor>();set(*ps[k],"sourceMode",4);set(*ps[k],"mix",initial);set(*ps[k],"depth",0);set(*ps[k],"motion",0);set(*ps[k],"stabilize",0);set(*ps[k],"directDynamics",0);set(*ps[k],"lowAuto",k==0?1:0);set(*ps[k],"lowPolarity",k==2?1:0);ps[k]->setRateAndBufferSizeDetails(rate,128);ps[k]->prepareToPlay(rate,128);}
   double energy[3]{},late[3]{};int previous=0,settled=-1;const int switchBlock=int(rate*1.0/128),last=switchBlock+int(rate*.9/128)+1;
   for(int block=0;block<last;++block){if(block==switchBlock){previous=ps[0]->getLowAutoStatus();for(auto& p:ps)set(*p,"mix",1);}std::array<juce::AudioBuffer<float>,3> bs;for(auto& b:bs){b.setSize(2,128);for(int j=0;j<128;++j){const float x=float(.2*std::sin(6.283185307179586*hz*(block*128+j)/rate));b.setSample(0,j,x);b.setSample(1,j,x);}}juce::MidiBuffer midi;for(int k=0;k<3;++k)ps[k]->processBlock(bs[k],midi);if(block>=switchBlock && settled<0 && ps[0]->getLowAutoStatus()==2)settled=(block-switchBlock)*128;for(int j=0;j<128;++j){const int t=(block-switchBlock)*128+j;if((t>=int(rate*.05)&&t<int(rate*.15))||(t>=int(rate*.7)&&t<int(rate*.8)))for(int k=0;k<3;++k){const double x=bs[k].getSample(0,j);if(!std::isfinite(x))return 220;if(t<int(rate*.15))energy[k]+=x*x;else late[k]+=x*x;}}}
   const double best=std::max(energy[1],energy[2]),lateBest=std::max(late[1],late[2]);if(best<1e-10 || lateBest<1e-10)return 219;
   earlyRatios[size_t(variant)]=std::sqrt(energy[0]/best);lateRatios[size_t(variant)]=std::sqrt(late[0]/lateBest);++variant;
   std::cout<<"rate="<<rate<<" hz="<<hz<<" mix="<<initial<<" status="<<previous<<" settledMs="<<(settled<0 ? -1.0 : 1000.0*settled/rate)<<" auto/best="<<earlyRatios[size_t(variant-1)]<<" late="<<lateRatios[size_t(variant-1)]<<" final="<<ps[0]->getLowAutoStatus()<<"\n";
   }
   if(checkHandoff && (earlyRatios[0]+.08<earlyRatios[2] || earlyRatios[1]+.08<earlyRatios[2] || lateRatios[0]+.08<lateRatios[2] || lateRatios[1]+.08<lateRatios[2])) {
    std::cerr<<"LOW AUTO lost excessive level after MIX handoff at "<<rate<<" Hz, tone "<<hz<<" Hz\n";return 218;
   }
  }
  return 0;
 }
 if(argc==3 && juce::String(argv[1])=="--ui-low-small") {
  WaveEmberProcessor p;std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());editor->setSize(864,738);
  std::function<juce::TextButton*(juce::Component*)> findLow=[&](juce::Component* node)->juce::TextButton*{if(auto* b=dynamic_cast<juce::TextButton*>(node))if(b->getButtonText()=="LOW")return b;for(auto* child:node->getChildren())if(auto* x=findLow(child))return x;return nullptr;};auto* button=findLow(editor.get());if(!button)return 195;button->setToggleState(true,juce::dontSendNotification);button->onClick();
  std::function<bool(juce::Component*)> checkMode=[&](juce::Component* node){if(auto* l=dynamic_cast<juce::Label*>(node))if(l->isVisible()&&l->getText()=="AUTO MODE"){auto bounds=editor->getLocalArea(l,l->getLocalBounds());return editor->getLocalBounds().contains(bounds);}for(auto* child:node->getChildren())if(checkMode(child))return true;return false;};if(!checkMode(editor.get()))return 196;
  auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream(juce::String(argv[2]).toRawUTF8());if(!stream||!juce::PNGImageFormat().writeImageToStream(image,*stream))return 197;return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--low-shift-label") {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"lowPreserve",1);set(p,"lowAware",1);set(p,"formant",12);set(p,"lowAuto",0);std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
  auto tick=[] {juce::Thread::sleep(70);juce::Timer::callPendingTimersSynchronously();};tick();
  std::function<bool(juce::Component*,const juce::String&)> has=[&](juce::Component* node,const juce::String& text){if(auto* l=dynamic_cast<juce::Label*>(node))if(l->getText()==text)return true;for(auto* child:node->getChildren())if(has(child,text))return true;return false;};
  if(has(editor.get(),"MODE: SHIFT"))return 200;set(p,"lowAuto",1);tick();if(!has(editor.get(),"MODE: SHIFT"))return 201;
  juce::MemoryBlock saved;p.getStateInformation(saved);set(p,"sourceMode",1);tick();if(has(editor.get(),"MODE: SHIFT"))return 202;
  p.setStateInformation(saved.getData(),int(saved.getSize()));tick();if(!has(editor.get(),"MODE: SHIFT"))return 203;
  set(p,"formant",0);tick();if(has(editor.get(),"MODE: SHIFT"))return 204;set(p,"synthesisShift",12);tick();if(!has(editor.get(),"MODE: SHIFT"))return 205;
  set(p,"lowPreserve",0);tick();if(has(editor.get(),"MODE: SHIFT"))return 206;return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--low-aware-feature") {
  WaveEmberProcessor p;auto* param=p.parameters().getRawParameterValue("lowAware");if(!param){std::cerr<<"Missing LOW AUTO mode parameter\n";return 205;}if(param->load()!=0)return 206;
  set(p,"lowAware",1);juce::MemoryBlock state;p.getStateInformation(state);WaveEmberProcessor restored;restored.setStateInformation(state.getData(),int(state.getSize()));if(restored.parameters().getRawParameterValue("lowAware")->load()!=1)return 207;
  auto tree=p.parameters().copyState();auto child=tree.getChildWithProperty("id","lowAware");tree.removeChild(child,nullptr);juce::MemoryBlock oldState;auto xml=tree.createXml();juce::AudioProcessor::copyXmlToBinary(*xml,oldState);restored.setStateInformation(oldState.getData(),int(oldState.getSize()));if(restored.parameters().getRawParameterValue("lowAware")->load()!=0)return 208;
  for(double rate : {44100.0,48000.0,96000.0}) {WaveEmberProcessor a,b;for(auto* q:{&a,&b}){set(*q,"sourceMode",4);set(*q,"lowAuto",1);set(*q,"lowPreserve",1);set(*q,"mix",0);q->setRateAndBufferSizeDetails(rate,128);q->prepareToPlay(rate,128);}set(b,"lowAware",1);juce::MidiBuffer midi;double difference=0,energy=0;float previous=0,maxStep=0;
   for(int block=0;block<int(rate*2/128);++block){if(block==int(rate*.8/128))for(auto* q:{&a,&b})set(*q,"mix",1);if(block>int(rate*1.2/128)&&block%31==0)set(b,"lowAware",(block/31)%2);juce::AudioBuffer<float>x(2,128),y(2,128);for(int i=0;i<128;++i){const double t=(block*128+i)/rate;const float v=float(.14*std::sin(6.283185307179586*55*t)+.06*std::sin(6.283185307179586*220*t));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}a.processBlock(x,midi);b.processBlock(y,midi);for(int i=0;i<128;++i){const float v=y.getSample(0,i);if(!std::isfinite(v))return 201;if(block>1)maxStep=std::max(maxStep,std::abs(v-previous));previous=v;const double d=v-x.getSample(0,i);difference+=d*d;energy+=v*v;}}
   std::cout<<"LOW AUTO mode "<<rate<<" delta="<<std::sqrt(difference/std::max(energy,1e-20))<<" maxStep="<<maxStep<<"\n";if(difference<1e-7 || maxStep>.08f)return 202;
  }
  std::cout<<"LOW AUTO mode defaults and state migration passed\n";return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--mono-direct-equivalence") {
  for(double rate : {44100.0,48000.0,96000.0}) for(bool focus : {false,true}) {
   WaveEmberProcessor mono,stereo;auto layout=mono.getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());if(!mono.setBusesLayout(layout))return 215;
   for(auto* p : {&mono,&stereo}) {set(*p,"sourceMode",4);set(*p,"lowAware",focus?1.0f:0.0f);set(*p,"mix",0.0f);set(*p,"lowPreserve",1);set(*p,"lowAuto",1);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);}
   double error=0,energy=0;juce::MidiBuffer midi;const int blocks=int(rate*1.4/128);
   for(int block=0;block<blocks;++block){if(block==int(rate*.8/128))for(auto* p:{&mono,&stereo})set(*p,"mix",1);juce::AudioBuffer<float> a(1,128),b(2,128);for(int i=0;i<128;++i){double t=(block*128+i)/rate;const float x=float(.14*std::sin(6.283185307179586*55*t)+.06*std::sin(6.283185307179586*220*t));a.setSample(0,i,x);b.setSample(0,i,x);b.setSample(1,i,x);}mono.processBlock(a,midi);stereo.processBlock(b,midi);for(int i=0;i<128;++i){const double x=a.getSample(0,i),y=b.getSample(0,i);if(!std::isfinite(x)||!std::isfinite(y))return 216;error+=(x-y)*(x-y);energy+=y*y;}}
   const double relative=std::sqrt(error/std::max(energy,1e-20));std::cout<<"mono/stereo direct "<<rate<<" focus="<<focus<<" relative RMS="<<relative<<"\n";if(energy<1e-6 || relative>.01)return 217;
  }
  return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--focus-phase-sweep") {
  constexpr double sr=48000,pi=3.141592653589793;double worst=0,worstA=0,worstB=0;int worstHz=0,worstFormant=0,worstShift=0;
  for(int hz:{40,55,80,100,120,150,180,220,300,500}) for(int formant:{-12,0,12}) for(int shift:{-12,0,12}) {
   WaveEmberProcessor a,b;for(auto* p:{&a,&b}){set(*p,"sourceMode",4);set(*p,"lowAuto",1);set(*p,"lowPreserve",1);set(*p,"mix",1);set(*p,"depth",0);set(*p,"motion",0);set(*p,"formant",float(formant));set(*p,"synthesisShift",float(shift));p->setRateAndBufferSizeDetails(sr,128);p->prepareToPlay(sr,128);}set(b,"lowAware",1);double ea=0,eb=0;juce::MidiBuffer midi;
   for(int block=0;block<int(sr/128);++block){juce::AudioBuffer<float>x(2,128),y(2,128);for(int i=0;i<128;++i){const float v=float(.2*std::sin(2*pi*hz*(block*128+i)/sr));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}a.processBlock(x,midi);b.processBlock(y,midi);if(block*128>sr*.75)for(int i=0;i<128;++i){const double xa=x.getSample(0,i),yb=y.getSample(0,i);if(!std::isfinite(xa)||!std::isfinite(yb))return 198;ea+=xa*xa;eb+=yb*yb;}}
   const double db=10*std::log10(std::max(eb,1e-20)/std::max(ea,1e-20));if(db<worst){worst=db;worstA=ea;worstB=eb;worstHz=hz;worstFormant=formant;worstShift=shift;}
  }
  std::cout<<"minimum focus/classic="<<worst<<" dB frequency="<<worstHz<<" formant="<<worstFormant<<" shift="<<worstShift<<" classicEnergy="<<worstA<<" focusEnergy="<<worstB<<"\n";return worst < -3.0 ? 199 : 0;
 }
 if(argc==2 && juce::String(argv[1])=="--focus-settings-sweep") {
  constexpr double sr=48000,pi=3.141592653589793;double worst=0,worstA=0,worstB=0;int worstHz=0,worstFormant=0,worstShift=0;
  for(int hz:{40,55,80,100,120,150,180,220,300,500}) for(int formant:{8,24,48}) for(int shift:{1,2,4}) {
   WaveEmberProcessor a,b;for(auto* p:{&a,&b}){set(*p,"sourceMode",4);set(*p,"lowAuto",1);set(*p,"lowPreserve",1);set(*p,"mix",1);set(*p,"depth",0);set(*p,"motion",0);set(*p,"vocBands",float(formant));set(*p,"vocWidth",float(shift)*.5f);p->setRateAndBufferSizeDetails(sr,128);p->prepareToPlay(sr,128);}set(b,"lowAware",1);double ea=0,eb=0;juce::MidiBuffer midi;
   for(int block=0;block<int(sr/128);++block){juce::AudioBuffer<float>x(2,128),y(2,128);for(int i=0;i<128;++i){const float v=float(.2*std::sin(2*pi*hz*(block*128+i)/sr));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}a.processBlock(x,midi);b.processBlock(y,midi);if(block*128>sr*.75)for(int i=0;i<128;++i){const double xa=x.getSample(0,i),yb=y.getSample(0,i);if(!std::isfinite(xa)||!std::isfinite(yb))return 198;ea+=xa*xa;eb+=yb*yb;}}
   const double db=10*std::log10(std::max(eb,1e-20)/std::max(ea,1e-20));if(db<worst){worst=db;worstA=ea;worstB=eb;worstHz=hz;worstFormant=formant;worstShift=shift;}
  }
  std::cout<<"minimum focus/classic="<<worst<<" dB frequency="<<worstHz<<" bands="<<worstFormant<<" widthX2="<<worstShift<<" classicEnergy="<<worstA<<" focusEnergy="<<worstB<<"\n";return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--cpu-block-distribution") {
  for(double rate : {48000.0,96000.0}) for(int blockSize : {64,256}) for(int profile=0;profile<4;++profile) {
   WaveEmberProcessor p;set(p,"sourceMode",profile==1?1.0f:profile==3?2.0f:4.0f);set(p,"vocBands",profile>=2?48.0f:24.0f);
   if(profile==3){set(p,"carrierUnison",1);set(p,"carrierSub",.5f);}
   p.setRateAndBufferSizeDetails(rate,blockSize);p.prepareToPlay(rate,blockSize);
   juce::AudioBuffer<float> block(2,blockSize);juce::MidiBuffer midi;if(profile==3)for(int note : {48,52,55,60,64,67,72,76})midi.addEvent(juce::MidiMessage::noteOn(1,note,.8f),0);
   std::vector<double> times;times.reserve(800);double energy=0;
   for(int n=0;n<900;++n){for(int i=0;i<blockSize;++i){const float x=float(.15*std::sin(6.283185307179586*220*(n*blockSize+i)/rate));block.setSample(0,i,x);block.setSample(1,i,x);}
    const auto start=std::chrono::steady_clock::now();p.processBlock(block,midi);const auto end=std::chrono::steady_clock::now();midi.clear();
    if(n>=100){times.push_back(std::chrono::duration<double>(end-start).count());for(int channel=0;channel<2;++channel)for(int i=0;i<blockSize;++i){const float x=block.getSample(channel,i);if(!std::isfinite(x))return 238;energy+=double(x)*x;}}}
   if(energy<1e-8){std::cerr<<"Benchmark produced silence for profile "<<profile<<"\n";return 239;}
   std::sort(times.begin(),times.end());double sum=0;for(double x:times)sum+=x;
   const double budget=blockSize/rate;std::cout<<"rate="<<rate<<" block="<<blockSize<<" profile="<<profile<<" mean%="<<100*sum/times.size()/budget<<" p95%="<<100*times[times.size()*95/100]/budget<<" p99%="<<100*times[times.size()*99/100]/budget<<"\n";
  }
  return 0;
 }
 if(argc==2 && juce::String(argv[1])=="--even-coverage")return evenCoverage24Test() ? 0 : 255;
 if(argc==2 && juce::String(argv[1])=="--coverage-sweep")return coverageSweep();
 if(argc==3 && juce::String(argv[1])=="--coverage-sweep-rate") {const double rate=juce::String(argv[2]).getDoubleValue();if(rate!=44100.0 && rate!=48000.0 && rate!=96000.0)return 1;return coverageSweep(rate,true);}
 if(argc==3 && juce::String(argv[1])=="--ui-noise-small") {
  WaveEmberProcessor processor;std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());if(!editor)return 240;
  editor->setSize(864,738);
  std::function<juce::ComboBox*(juce::Component*)> preset=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))for(int i=0;i<box->getNumItems();++i)if(box->getItemText(i)=="Noise Veil")return box;for(auto* child:node->getChildren())if(auto* found=preset(child))return found;return nullptr;};
  auto* menu=preset(editor.get());if(!menu)return 241;for(int i=0;i<menu->getNumItems();++i)if(menu->getItemText(i)=="Noise Veil"){menu->setSelectedItemIndex(i,juce::sendNotificationSync);break;}
  std::function<juce::TextButton*(juce::Component*,const juce::String&)> button=[&](juce::Component* node,const juce::String& text)->juce::TextButton* {if(auto* b=dynamic_cast<juce::TextButton*>(node))if(b->getButtonText()==text)return b;for(auto* child:node->getChildren())if(auto* found=button(child,text))return found;return nullptr;};
  auto* carrier=button(editor.get(),"CARRIER");if(!carrier)return 242;carrier->setToggleState(true,juce::dontSendNotification);carrier->onClick();
  auto* mix=button(editor.get(),"CONTOUR / MIX");if(!mix || !mix->isVisible())return 243;mix->setToggleState(true,juce::dontSendNotification);mix->onClick();
  juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  std::function<juce::ComboBox*(juce::Component*)> control=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->isVisible() && box->getTooltip().contains("referenced to 48 kHz"))return box;for(auto* child:node->getChildren())if(auto* found=control(child))return found;return nullptr;};
  auto* noise=control(editor.get());if(!noise || !noise->isEnabled() || noise->getText()!="On")return 244;
  set(processor,"sourceWave",0);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(noise->isEnabled()){std::cerr<<"Noise rate remains enabled for pitched waveform\n";return 244;}
  set(processor,"sourceWave",3);set(processor,"sourceBank",1);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(noise->isEnabled()){std::cerr<<"Noise rate remains enabled for Warm Organ\n";return 244;}
  set(processor,"sourceBank",2);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(!noise->isEnabled()){std::cerr<<"Noise rate disabled for Digital Noise\n";return 244;}
  set(processor,"sourceBank",0);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  set(processor,"sourceMode",2);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(!noise->isEnabled()){std::cerr<<"Noise rate disabled for MIDI Noise\n";return 244;}
  set(processor,"sourceMode",4);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(noise->isEnabled()){std::cerr<<"Noise rate remains enabled in Direct mode\n";return 244;}
  set(processor,"sourceMode",1);juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  if(!noise->isEnabled() || noise->getText()!="On"){std::cerr<<"Noise rate did not retain its setting through mode changes\n";return 244;}
  auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=juce::File(argv[2]).createOutputStream();
  if(!stream || !stream->setPosition(0) || !stream->truncate().wasOk() || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 246;
  const auto noiseBounds=editor->getLocalArea(noise,noise->getLocalBounds()),mixBounds=editor->getLocalArea(mix,mix->getLocalBounds());
  if(!editor->getLocalBounds().contains(noiseBounds) || mixBounds.getBottom()>noiseBounds.getY()){
   std::cerr<<"Noise control overlaps the Contour / Mix header or leaves the visible editor\n";return 245;
  }
  auto* shape=button(editor.get(),"SHAPE");if(!shape || !shape->isVisible())return 247;shape->setToggleState(true,juce::dontSendNotification);shape->onClick();
  juce::Timer::callPendingTimersSynchronously();
  std::function<juce::Slider*(juce::Component*)> shift=[&](juce::Component* node)->juce::Slider* {if(auto* slider=dynamic_cast<juce::Slider*>(node))if(slider->isVisible() && slider->getTooltip().contains("Shift carrier filter-bank centers"))return slider;for(auto* child:node->getChildren())if(auto* found=shift(child))return found;return nullptr;};
  auto* grid=shift(editor.get());if(!grid || !grid->isEnabled())return 248;
  auto shapeImage=editor->createComponentSnapshot(editor->getLocalBounds());auto shapeStream=juce::File(argv[2]).getSiblingFile("ui-shape-small.png").createOutputStream();
  if(!shapeStream || !shapeStream->setPosition(0) || !shapeStream->truncate().wasOk() || !juce::PNGImageFormat().writeImageToStream(shapeImage,*shapeStream))return 246;
  const auto gridBounds=editor->getLocalArea(grid,grid->getLocalBounds()),shapeBounds=editor->getLocalArea(shape,shape->getLocalBounds());
  if(!editor->getLocalBounds().contains(gridBounds) || shapeBounds.getBottom()>gridBounds.getY()){
   std::cerr<<"Carrier grid overlaps the Shape header or leaves the visible editor\n";return 245;
  }
  return 0;
 }
 if(argc==3 && (juce::String(argv[1])=="--ui-chord-map" || juce::String(argv[1])=="--ui-chord-fusion")) {
  WaveEmberProcessor processor;std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());if(!editor)return 249;
  std::function<juce::ComboBox*(juce::Component*)> preset=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()>=15 && box->getItemText(13)=="Chord Carrier")return box;for(auto* child:node->getChildren())if(auto* found=preset(child))return found;return nullptr;};
  auto* menu=preset(editor.get());if(!menu)return 250;menu->setSelectedId(14,juce::sendNotificationSync);
  if(juce::String(argv[1])=="--ui-chord-fusion")set(processor,"fusionMode",1);
  std::function<juce::TextButton*(juce::Component*,const juce::String&)> button=[&](juce::Component* node,const juce::String& text)->juce::TextButton* {if(auto* b=dynamic_cast<juce::TextButton*>(node))if(b->getButtonText()==text)return b;for(auto* child:node->getChildren())if(auto* found=button(child,text))return found;return nullptr;};
  auto* carrier=button(editor.get(),"CARRIER");if(!carrier)return 251;carrier->setToggleState(true,juce::dontSendNotification);carrier->onClick();
  auto* map=button(editor.get(),"MIDI MAP");if(!map || !map->isVisible())return 252;map->setToggleState(true,juce::dontSendNotification);map->onClick();
  juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  std::function<bool(juce::Component*)> sustainOn=[&](juce::Component* node){if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->isVisible() && box->isEnabled() && box->getText()=="On" && box->getTooltip().contains("CC64"))return true;for(auto* child:node->getChildren())if(sustainOn(child))return true;return false;};
  if(!sustainOn(editor.get())){std::cerr<<"Chord Carrier sustain control is not visible and enabled\n";return 253;}
  auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=juce::File(argv[2]).createOutputStream();
  return stream && stream->setPosition(0) && stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image,*stream) ? 0 : 254;
 }
 if(argc==3 && (juce::String(argv[1])=="--ui-default" || juce::String(argv[1])=="--ui-default-small" || juce::String(argv[1])=="--ui-band-layout" || juce::String(argv[1])=="--ui-band-layout-auto")) {
  const bool bandLayout=juce::String(argv[1])=="--ui-band-layout" || juce::String(argv[1])=="--ui-band-layout-auto";
  WaveEmberProcessor processor;
  if(juce::String(argv[1])=="--ui-band-layout-auto")set(processor,"sourceMode",1);
  std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
  if(!editor)return 249;
  if(juce::String(argv[1])=="--ui-default-small")editor->setSize(864,738);
  juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
  std::function<bool(juce::Component*,const juce::String&)> visibleLabel=[&](juce::Component* node,const juce::String& value){
   if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()==value)return true;
   for(auto* child:node->getChildren())if(visibleLabel(child,value))return true;
   return false;
  };
  if(!bandLayout && (!visibleLabel(editor.get(),"LOW KEEP") || !visibleLabel(editor.get(),"DIRECT DYN")))return 251;
  if(bandLayout){
   std::function<juce::ComboBox*(juce::Component*)> findView=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()==4 && box->getItemText(3)=="Vocoder band layout")return box;
    for(auto* child:node->getChildren())if(auto* found=findView(child))return found;
    return nullptr;
   };
   auto* view=findView(editor.get());if(view==nullptr)return 257;
   view->setSelectedId(4,juce::sendNotificationSync);
   juce::Timer::callPendingTimersSynchronously();
   const auto before=editor->createComponentSnapshot(editor->getLocalBounds());
   set(processor,"synthesisShift",-12);
   const auto shifted=editor->createComponentSnapshot(editor->getLocalBounds());
   int changed=0;for(int y=260;y<480;++y)for(int x=60;x<900;++x)if(before.getPixelAt(x,y)!=shifted.getPixelAt(x,y))++changed;
   if(changed<200){std::cerr<<"Vocoder band layout did not follow synthesis shift; changed pixels="<<changed<<"\n";return 258;}
   {auto stream=snapshotStream("ui-band-layout-shifted.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(shifted,*stream))return 259;}
   set(processor,"synthesisShift",0);
   set(processor,"sourceMode",0);
   juce::Thread::sleep(60);juce::Timer::callPendingTimersSynchronously();
   if(view->getSelectedId()!=4 || !view->isItemEnabled(4)){std::cerr<<"Inactive vocoder layout was dismissed by timer\n";return 259;}
   const auto inactive=editor->createComponentSnapshot(editor->getLocalBounds());
   {auto stream=snapshotStream("ui-band-layout-inactive.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(inactive,*stream))return 259;}
   set(processor,"sourceMode",3);juce::Thread::sleep(60);juce::Timer::callPendingTimersSynchronously();
   if(view->getSelectedId()!=4 || !view->isItemEnabled(4)){std::cerr<<"Unavailable sidechain layout was dismissed by timer\n";return 259;}
   const auto noSidechain=editor->createComponentSnapshot(editor->getLocalBounds());
   {auto stream=snapshotStream("ui-band-layout-no-sidechain.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(noSidechain,*stream))return 259;}
   set(processor,"sourceMode",juce::String(argv[1])=="--ui-band-layout-auto" ? 1.0f : 4.0f);
  }
  auto image=editor->createComponentSnapshot(editor->getLocalBounds());
  auto stream=juce::File(argv[2]).createOutputStream();
  return stream && stream->setPosition(0) && stream->truncate().wasOk()
      && juce::PNGImageFormat().writeImageToStream(image,*stream) ? 0 : 250;
 }
 if(argc==4 && juce::String(argv[1])=="--direct-default") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,false,true);
 if(argc==4 && juce::String(argv[1])=="--preset-compare") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,false,false,true);
 if(argc==4 && juce::String(argv[1])=="--transient-compare") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,false,false,false,true);
 if(argc==4 && juce::String(argv[1])=="--air-preset") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,false,false,false,false,true);
 if(argc==4 && juce::String(argv[1])=="--air-diagnose") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,false,false,false,false,false,true);
 if(argc==4 && juce::String(argv[1])=="--release-detectors") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,false,true);
 if((argc==4 || argc==5) && juce::String(argv[1])=="--release-compare") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,false,true,false,false,false,false,false,false,argc==5 ? juce::jlimit(1,4096,juce::String(argv[4]).getIntValue()) : 128);
 if(argc==4 && juce::String(argv[1])=="--handoff-compare") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true,true);
 if(argc==4 && juce::String(argv[1])=="--detail-compare") return renderRecording(juce::File(argv[2]),juce::File(argv[3]),true);
 if(argc==3) return renderRecording(juce::File(argv[1]),juce::File(argv[2]));
 if(argc==2 && (juce::String(argv[1])=="--cpu-benchmark" || juce::String(argv[1])=="--cpu-heavy")) {
  const bool heavy=juce::String(argv[1])=="--cpu-heavy";const int bands=heavy ? 48 : 24;
  const std::vector<double> rates=heavy ? std::vector<double>{48000.0,96000.0,192000.0} : std::vector<double>{44100.0,48000.0,96000.0};
  const std::vector<int> sources=heavy ? std::vector<int>{4,1} : std::vector<int>{0,4,1,2};
  for(double rate : rates) for(int source : sources) {
   WaveEmberProcessor processor;set(processor,"sourceMode",float(source));set(processor,"depth",.5f);set(processor,"vocBands",float(bands));set(processor,"sourceBank",1);set(processor,"sourceWave",1);processor.setRateAndBufferSizeDetails(rate,128);processor.prepareToPlay(rate,128);juce::AudioBuffer<float> buffer(2,128);juce::MidiBuffer midi;
   double seconds=0;int measured=0;float peak=0;const int warm=int(rate/128),blocks=int(rate*(heavy ? 3 : 8)/128);
   for(int block=0;block<warm+blocks;++block){midi.clear();if(source==2 && block==0)for(int note : {48,52,55,60,64,67,72,76})midi.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);for(int i=0;i<128;++i){const float x=float(.2*std::sin(6.283185307179586*220*(block*128+i)/rate));buffer.setSample(0,i,x);buffer.setSample(1,i,x);}const auto start=std::chrono::steady_clock::now();processor.processBlock(buffer,midi);const auto stop=std::chrono::steady_clock::now();if(block>=warm){seconds+=std::chrono::duration<double>(stop-start).count();++measured;peak=std::max(peak,buffer.getMagnitude(0,128));}}
   if(!std::isfinite(peak)){std::cerr<<"Nonfinite benchmark output\n";return 240;}
   std::cout<<(source==0 ? "Evolution" : source==4 ? "Direct" : source==1 ? "Auto Soft Saw" : "MIDI Soft Saw 8 voices")<<" "<<rate<<" Hz: "<<100*seconds/(measured*128.0/rate)<<"% of one real-time core; 128-frame stereo, "<<bands<<" bands, depth .5; peak "<<peak<<"\n";
  }return 0;
 }
 {
  WaveEmberProcessor fresh;
  auto* freeze=fresh.parameters().getParameter("vocFreeze");if(!freeze)return 246;
  for(float value : {0.0f,.2f,.5f,.59784f,.8f,1.0f}) {
   freeze->setValueNotifyingHost(value);const float before=freeze->getValue();
   juce::MemoryBlock saved;fresh.getStateInformation(saved);WaveEmberProcessor reopened;reopened.setStateInformation(saved.getData(),int(saved.getSize()));
   const float after=reopened.parameters().getParameter("vocFreeze")->getValue();
   std::cout<<"Freeze fractional automation "<<value<<": "<<before<<" -> "<<after<<"\n";
   if(before!=(value>=.5f ? 1.0f : 0.0f) || before!=after){std::cerr<<"Freeze parameter changes value across state restore\n";return 246;}
  }
 }
 {
  WaveEmberProcessor fresh;
  const auto& state=fresh.parameters();
  if(state.getRawParameterValue("sourceMode")->load()!=4 ||
     state.getRawParameterValue("lowPreserve")->load()!=1 ||
     state.getRawParameterValue("lowCutoff")->load()!=120 ||
     state.getRawParameterValue("lowAuto")->load()!=1 ||
     state.getRawParameterValue("filterOrder")->load()!=3 ||
     state.getRawParameterValue("directDynamics")->load()!=1 ||
     state.getRawParameterValue("directGuard")->load()!=1 ||
     fresh.lowKeepAppliesToSource(1)==true || !fresh.lowKeepAppliesToSource(4)) return 246;
  juce::MemoryBlock newState;fresh.getStateInformation(newState);
  WaveEmberProcessor reopened;reopened.setStateInformation(newState.getData(),int(newState.getSize()));
  if(reopened.lowKeepAppliesToSource(1))return 247;
  set(fresh,"filterOrder",2);
  juce::MemoryBlock savedCoverage;fresh.getStateInformation(savedCoverage);
  WaveEmberProcessor restoredCoverage;restoredCoverage.setStateInformation(savedCoverage.getData(),int(savedCoverage.getSize()));
  if(restoredCoverage.parameters().getRawParameterValue("filterOrder")->load()!=2)return 256;
 }
 // The new choice must reach the actual processor, while the dense bank must
 // remain sample-identical to the saved Detailed choice.
 for(int bands : {12,24}) {
  WaveEmberProcessor detailed,covered;
  for(auto* p : {&detailed,&covered}) {
   set(*p,"sourceMode",4);set(*p,"vocBands",float(bands));
   set(*p,"envelopeMode",1);set(*p,"stabilize",0);set(*p,"lowPreserve",0);
   set(*p,"directDynamics",0);set(*p,"depth",0);
   p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  }
  set(detailed,"filterOrder",1);set(covered,"filterOrder",2);
  double oldPower=0,newPower=0,difference=0;
  juce::MidiBuffer midi;
  for(int start=0;start<48000;start+=128) {
   const int count=std::min(128,48000-start);
   juce::AudioBuffer<float> a(2,count),b(2,count);
   for(int i=0;i<count;++i) {
    const float x=float(.2*std::sin(6.283185307179586*250*(start+i)/48000));
    for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}
   }
   detailed.processBlock(a,midi);covered.processBlock(b,midi);
   if(start>=24000)for(int i=0;i<count;++i){
    const double old=a.getSample(0,i),now=b.getSample(0,i);
    if(!std::isfinite(now))return 252;
    oldPower+=old*old;newPower+=now*now;difference+=std::abs(old-now);
   }
  }
  const double oldRms=std::sqrt(oldPower/24000),newRms=std::sqrt(newPower/24000);
  std::cout<<bands<<"-band Direct: Detailed="<<oldRms<<" Full Coverage="<<newRms<<" difference="<<difference<<"\n";
  if(bands==12 && !(newRms>0.07 && newRms>oldRms*8))return 253;
  if(bands==24 && difference>0.00001)return 254;
 }
 if(!evenCoverage24Test())return 255;
 // Fallback routes must keep the explicitly enabled pass independent of carrier availability.
 for(int source : {0,3}) {
  WaveEmberProcessor plain,detail;
  for(auto* p : {&plain,&detail}) {
   set(*p,"sourceMode",float(source)); set(*p,"stabilize",0); set(*p,"lowPreserve",0);
   p->setRateAndBufferSizeDetails(48000,128); p->prepareToPlay(48000,128);
  }
  set(detail,"modPass",1);
  double difference=0; int measured=0;
  for(int start=0;start<16384;start+=128) {
   juce::AudioBuffer<float> a(2,128),b(2,128);
   for(int i=0;i<128;++i) for(int ch=0;ch<2;++ch) {
    const float input=float(0.3*std::sin(6.283185307179586*8000*(start+i)/48000));
    a.setSample(ch,i,input); b.setSample(ch,i,input);
   }
   juce::MidiBuffer noMidi; plain.processBlock(a,noMidi); detail.processBlock(b,noMidi);
   if(start>=8192) for(int i=0;i<128;++i) {
    const double delta=b.getSample(0,i)-a.getSample(0,i); difference+=delta*delta; ++measured;
   }
  }
  if(std::sqrt(difference/measured)<0.12) {std::cerr<<"MOD PASS absent from fallback route\n";return 29;}
 }
 // Actual host MIDI pitch-wheel routing must affect only the MIDI carrier.
 {
  WaveEmberProcessor center,bent;
  for(auto* p : {&center,&bent}) { set(*p,"sourceMode",2); set(*p,"sourceWave",2); set(*p,"fusionBlend",0); set(*p,"stabilize",0); set(*p,"bendRange",12); p->setRateAndBufferSizeDetails(48000,128); p->prepareToPlay(48000,128); }
  double difference=0;
  for(int start=0;start<12000;start+=128) {
   const int n=std::min(128,12000-start); juce::AudioBuffer<float> a(2,n),b(2,n); a.clear(); b.clear(); juce::MidiBuffer ma,mb;
   if(start==0) {ma.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(100)),0); mb.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(100)),0); mb.addEvent(juce::MidiMessage::pitchWheel(1,16383),16);}
   center.processBlock(a,ma); bent.processBlock(b,mb);
   if(start>=6000) for(int i=0;i<n;++i) {const double d=a.getSample(0,i)-b.getSample(0,i);difference+=d*d;}
  }
  if(difference<10) {std::cerr<<"Host MIDI bend did not reach carrier\n";return 86;}
 }
 // A bend with smoothing disabled takes effect at its host sample offset.
 {
  WaveEmberProcessor center,bent;
  for(auto* p : {&center,&bent}) {set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"bendRange",12);set(*p,"bendSlew",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
  double afterEvent=0;
  for(int block=0;block<60;++block) {
   juce::AudioBuffer<float> a(2,128),b(2,128);a.clear();b.clear();juce::MidiBuffer ma,mb;
   if(block==0) {ma.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(100)),0);mb.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(100)),0);}
   if(block==40) mb.addEvent(juce::MidiMessage::pitchWheel(1,16383),70);
   center.processBlock(a,ma);bent.processBlock(b,mb);
   if(block==40) for(int i=75;i<120;++i) {const double d=a.getSample(0,i)-b.getSample(0,i);afterEvent+=d*d;}
  }
  if(afterEvent<0.001) {std::cerr<<"Bend ignored its sample offset\n";return 89;}
 }
 // Host CC64/CC123 and two-byte channel pressure must reach the MIDI engine.
 {
  auto pedal=std::make_unique<WaveEmberProcessor>(), plain=std::make_unique<WaveEmberProcessor>(), pressure=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {pedal.get(),plain.get(),pressure.get()}) {set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
  set(*pedal,"sustainPedal",1); set(*pressure,"pressureDepth",1);
  double held=0,tail=0,plainEnergy=0,pressureEnergy=0;
  for(int block=0;block<180;++block) {
   juce::AudioBuffer<float> a(2,128),b(2,128),c(2,128);a.clear();b.clear();c.clear();juce::MidiBuffer ma,mb,mc;
   if(block==0) {for(auto* m:{&ma,&mb,&mc}) m->addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);mc.addEvent(juce::MidiMessage::channelPressureChange(1,127),32);}
   if(block==20) ma.addEvent(juce::MidiMessage::controllerEvent(1,64,127),8);
   if(block==25) ma.addEvent(juce::MidiMessage::allNotesOff(1),16);
   if(block==100) ma.addEvent(juce::MidiMessage::controllerEvent(1,64,0),8);
   pedal->processBlock(a,ma);plain->processBlock(b,mb);pressure->processBlock(c,mc);
   for(int i=0;i<128;++i) {if(block>50&&block<95) held+=double(a.getSample(0,i))*a.getSample(0,i);if(block>160) tail+=double(a.getSample(0,i))*a.getSample(0,i);if(block>100) {plainEnergy+=double(b.getSample(0,i))*b.getSample(0,i);pressureEnergy+=double(c.getSample(0,i))*c.getSample(0,i);}}
  }
  if(held<10 || tail>held*0.001 || pressureEnergy<plainEnergy*3.7 || pressureEnergy>plainEnergy*4.3) {std::cerr<<"Host pedal or channel pressure routing failed\n";return 90;}
 }
 // MOD PASS must be a separate input route, including when the MIDI carrier is silent.
 {
  const auto measure=[](double hz) {
   WaveEmberProcessor processor; set(processor,"sourceMode",2); set(processor,"modPass",1); set(processor,"lowPreserve",0);
   set(processor,"modHighpass",4000); set(processor,"stabilize",0);
   processor.setRateAndBufferSizeDetails(48000,128); processor.prepareToPlay(48000,128);
   double energy=0;
   for(int start=0;start<48000;start+=128) {
    const int count=std::min(128,48000-start); juce::AudioBuffer<float> audio(2,count);
    for(int i=0;i<count;++i) for(int ch=0;ch<2;++ch)
     audio.setSample(ch,i,float(0.3*std::sin(6.283185307179586*hz*(start+i)/48000)));
    juce::MidiBuffer noMidi; processor.processBlock(audio,noMidi);
    if(start>=24000) for(int i=0;i<count;++i) energy+=double(audio.getSample(0,i))*audio.getSample(0,i);
   }
   return std::sqrt(energy/24000);
  };
  const double high=measure(8000),low=measure(200);
  std::cout<<"MOD PASS RMS: 8k="<<high<<" 200="<<low<<"\n";
  if(high<0.12 || low>0.003) {std::cerr<<"MOD PASS does not preserve isolated high input without MIDI\n";return 25;}
 }
 {
  WaveEmberProcessor uninterrupted,stopped;
  for(auto* p : {&uninterrupted,&stopped}) {
   set(*p,"sourceMode",2); set(*p,"modPass",1); set(*p,"stabilize",0);
   p->setRateAndBufferSizeDetails(48000,128); p->prepareToPlay(48000,128);
  }
  for(int start=0;start<32768;start+=128) {
   juce::AudioBuffer<float> a(2,128),b(2,128);
   for(int i=0;i<128;++i) for(int ch=0;ch<2;++ch) {
    const float input=float(0.3*std::sin(6.283185307179586*8000*(start+i)/48000));
    a.setSample(ch,i,input); b.setSample(ch,i,input);
   }
   juce::MidiBuffer none,stop;
   if(start==8192) stop.addEvent(juce::MidiMessage::allNotesOff(1),17);
   if(start==16384) stop.addEvent(juce::MidiMessage::allSoundOff(1),17);
   uninterrupted.processBlock(a,none); stopped.processBlock(b,stop);
   for(int i=0;i<128;++i) if(std::abs(a.getSample(0,i)-b.getSample(0,i))>1e-6f) {
    std::cerr<<"MIDI stop resets independent MOD PASS\n";return 28;
   }
  }
 }
 for(double sr : {44100.0,48000.0,96000.0}) for(float mix : {0.5f,1.0f}) {
  WaveEmberProcessor reference,withMidi;for(auto* p : {&reference,&withMidi}){set(*p,"sourceMode",4);set(*p,"mix",mix);set(*p,"sustainPedal",1);set(*p,"bendRange",12);p->setRateAndBufferSizeDetails(sr,128);p->prepareToPlay(sr,128);}
  double energy=0,error=0;
  for(int start=0;start<int(sr);start+=128){const int n=std::min(128,int(sr)-start),block=start/128;juce::AudioBuffer<float>a(2,n),b(2,n);for(int i=0;i<n;++i){const float x=float(.2*std::sin(6.283185307179586*110*(start+i)/sr));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}juce::MidiBuffer none,events;if(block==10){for(int note : {48,52,55})events.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);events.addEvent(juce::MidiMessage::controllerEvent(1,64,127),1);events.addEvent(juce::MidiMessage::pitchWheel(1,16383),2);}if(block==30){for(int note : {48,52,55})events.addEvent(juce::MidiMessage::noteOff(1,note),0);events.addEvent(juce::MidiMessage::controllerEvent(1,64,0),1);}reference.processBlock(a,none);withMidi.processBlock(b,events);for(int i=0;i<n;++i){const double x=a.getSample(0,i),y=b.getSample(0,i);if(!std::isfinite(x)||!std::isfinite(y))return 230;error+=(x-y)*(x-y);energy+=x*x+y*y;}}
  std::cout<<"Direct MIDI isolation "<<sr<<" mix="<<mix<<" error="<<error<<"\n";
  if(energy<1e-6 || error>energy*1e-12){std::cerr<<"MIDI changed Direct audio\n";return 229;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) for(float blend : {0.0f,1.0f}) {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"fusionBlend",blend);set(p,"sourceWave",2);set(p,"stabilize",0);p.setRateAndBufferSizeDetails(sr,128);p.prepareToPlay(sr,128);juce::MidiBuffer events;
  for(int block=0;block<int(sr*.25/128);++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){const float x=blend==0?0.0f:float(.2*std::sin(6.283185307179586*220*(block*128+i)/sr));b.setSample(0,i,x);b.setSample(1,i,x);}events.clear();if(block==0)events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);p.processBlock(b,events);}
  set(p,"sourceMode",2);double held=0,tail=0;const int blocks=int(sr*.7/128);
  for(int block=0;block<blocks;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){const float x=blend==0?0.0f:float(.2*std::sin(6.283185307179586*220*(block*128+i)/sr));b.setSample(0,i,x);b.setSample(1,i,x);}events.clear();if(block==int(sr*.25/128))events.addEvent(juce::MidiMessage::noteOff(1,60),0);p.processBlock(b,events);for(int i=0;i<128;++i){const double x=b.getSample(0,i);if(!std::isfinite(x))return 228;if(block>int(sr*.1/128) && block<int(sr*.2/128))held+=x*x;if(block>int(sr*.6/128))tail+=x*x;}}
  std::cout<<"Direct to MIDI held note "<<sr<<" blend="<<blend<<" held="<<held<<" tail="<<tail<<"\n";
  if(held<(blend==0?1.0:0.01) || tail>1e-4){std::cerr<<"MIDI note failed to carry or release across Direct handoff\n";return 227;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"fusionBlend",0);set(p,"sourceWave",2);set(p,"stabilize",0);p.setRateAndBufferSizeDetails(sr,128);p.prepareToPlay(sr,128);juce::MidiBuffer midi;
  for(int block=0;block<int(sr*.3/128);++block){juce::AudioBuffer<float>b(2,128);b.clear();midi.clear();if(block==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);if(block==int(sr*.1/128))midi.addEvent(juce::MidiMessage::noteOff(1,60),0);p.processBlock(b,midi);}
  set(p,"sourceMode",2);double residual=0;for(int block=0;block<int(sr*.3/128);++block){juce::AudioBuffer<float>b(2,128);b.clear();midi.clear();p.processBlock(b,midi);if(block>int(sr*.1/128))for(int i=0;i<128;++i){const double x=b.getSample(0,i);if(!std::isfinite(x))return 226;residual+=x*x;}}
  std::cout<<"Released Direct note after MIDI handoff "<<sr<<" residual="<<residual<<"\n";
  if(residual>1e-4){std::cerr<<"Released MIDI note revived after Direct handoff\n";return 225;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"fusionBlend",0);set(p,"sourceWave",2);set(p,"sustainPedal",1);set(p,"stabilize",0);p.setRateAndBufferSizeDetails(sr,128);p.prepareToPlay(sr,128);juce::MidiBuffer midi;
  for(int block=0;block<int(sr*.2/128);++block){juce::AudioBuffer<float>b(2,128);b.clear();midi.clear();if(block==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);if(block==1)midi.addEvent(juce::MidiMessage::controllerEvent(1,64,127),0);if(block==2)midi.addEvent(juce::MidiMessage::noteOff(1,60),0);p.processBlock(b,midi);}
  set(p,"sourceMode",2);double held=0,tail=0;for(int block=0;block<int(sr*.7/128);++block){juce::AudioBuffer<float>b(2,128);b.clear();midi.clear();if(block==int(sr*.25/128))midi.addEvent(juce::MidiMessage::controllerEvent(1,64,0),0);p.processBlock(b,midi);for(int i=0;i<128;++i){const double x=b.getSample(0,i);if(!std::isfinite(x))return 224;if(block>int(sr*.1/128) && block<int(sr*.2/128))held+=x*x;if(block>int(sr*.6/128))tail+=x*x;}}
  std::cout<<"Sustain across Direct to MIDI "<<sr<<" held="<<held<<" tail="<<tail<<"\n";
  if(held<1 || tail>1e-4){std::cerr<<"MIDI sustain state failed across Direct handoff\n";return 223;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) for(float mix : {0.5f,1.0f}) {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"mix",mix);p.setRateAndBufferSizeDetails(sr,128);p.prepareToPlay(sr,128);
  double mismatch=0,energy=0;juce::MidiBuffer midi;
  for(int start=0;start<int(sr);start+=128){const int n=std::min(128,int(sr)-start);juce::AudioBuffer<float> b(2,n);for(int i=0;i<n;++i){const double t=(start+i)/sr;const float x=float(.15*std::sin(6.283185307179586*55*t)+.1*std::sin(6.283185307179586*220*t));b.setSample(0,i,x);b.setSample(1,i,-x);}p.processBlock(b,midi);for(int i=0;i<n;++i){const double l=b.getSample(0,i),r=b.getSample(1,i);if(!std::isfinite(l)||!std::isfinite(r))return 237;mismatch+=(l+r)*(l+r);energy+=l*l+r*r;}}
  std::cout<<"Direct anti-phase stereo "<<sr<<" mix="<<mix<<" mismatch="<<mismatch/energy<<"\n";
  if(energy<1e-6 || mismatch>energy*1e-8){std::cerr<<"Direct altered anti-phase stereo symmetry\n";return 236;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) for(float mix : {0.5f,1.0f}) {
  WaveEmberProcessor mono,stereo;auto layout=mono.getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());if(!mono.setBusesLayout(layout))return 235;
  for(auto* p : {&mono,&stereo}){set(*p,"sourceMode",4);set(*p,"mix",mix);p->setRateAndBufferSizeDetails(sr,128);p->prepareToPlay(sr,128);}
  double mismatch=0,energy=0;juce::MidiBuffer midi;
  for(int start=0;start<int(sr);start+=128){const int n=std::min(128,int(sr)-start);juce::AudioBuffer<float> a(1,n),b(2,n);for(int i=0;i<n;++i){const double t=(start+i)/sr;const float x=float(.15*std::sin(6.283185307179586*55*t)+.1*std::sin(6.283185307179586*220*t));a.setSample(0,i,x);b.setSample(0,i,x);b.setSample(1,i,x);}mono.processBlock(a,midi);stereo.processBlock(b,midi);for(int i=0;i<n;++i){const double x=a.getSample(0,i),y=b.getSample(0,i);if(!std::isfinite(x)||!std::isfinite(y))return 234;mismatch+=(x-y)*(x-y);energy+=x*x+y*y;}}
  std::cout<<"Direct mono/centered stereo "<<sr<<" mix="<<mix<<" mismatch="<<mismatch/energy<<"\n";
  if(energy<1e-6 || mismatch>energy*1e-8){std::cerr<<"Direct mono and centered stereo differ\n";return 233;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) for(int blockSize : {64,512}) for(float mix : {0.5f,1.0f}) {
  WaveEmberProcessor p;set(p,"sourceMode",4);set(p,"mix",mix);set(p,"lowAuto",0);p.setRateAndBufferSizeDetails(sr,blockSize);p.prepareToPlay(sr,blockSize);juce::MidiBuffer midi;float previous=0,maxStep=0;
  for(int start=0;start<int(sr);start+=blockSize){const int block=start/blockSize;set(p,"lowPreserve",block%2?1.0f:0.0f);set(p,"lowCutoff",block%2?300.0f:40.0f);set(p,"lowPolarity",block%4>=2?1.0f:0.0f);const int n=std::min(blockSize,int(sr)-start);juce::AudioBuffer<float>b(2,n);for(int i=0;i<n;++i){const double t=(start+i)/sr;const float x=float(.15*std::sin(6.283185307179586*55*t)+.1*std::sin(6.283185307179586*220*t));b.setSample(0,i,x);b.setSample(1,i,x);}p.processBlock(b,midi);for(int i=0;i<n;++i){const float x=b.getSample(0,i);if(!std::isfinite(x))return 232;if(start+i>int(sr*.1))maxStep=std::max(maxStep,std::abs(x-previous));previous=x;}}
  std::cout<<"Direct LOW automation "<<sr<<" block="<<blockSize<<" mix="<<mix<<" max step="<<maxStep<<"\n";
  if(maxStep>.05f){std::cerr<<"Direct LOW automation caused a discontinuity\n";return 231;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) {
  // Direct processing must retain multiple input pitches without MIDI, independently
  // of the unused internal oscillator pitch. DFT checks actual output, not settings.
  for(double hz : {40.0,55.0,110.0,220.0,440.0}) for(float mix : {0.5f,1.0f}) {
   WaveEmberProcessor direct, otherPitch;
   set(direct,"sourcePitch",24); set(otherPitch,"sourcePitch",84);
   for(auto* processor : {&direct,&otherPitch}) {
    set(*processor,"envelopeMode",1); set(*processor,"depth",0); set(*processor,"motion",0);set(*processor,"mix",mix);
    processor->setRateAndBufferSizeDetails(sr,128); processor->prepareToPlay(sr,128);
   }
   double real=0,imag=0,wrongReal=0,wrongImag=0,power=0; int measured=0;
   for(int start=0;start<int(sr);start+=128) {
    const int n=std::min(128,int(sr)-start); juce::AudioBuffer<float> a(2,n), b(2,n);
    for(int i=0;i<n;++i) for(int ch=0;ch<2;++ch) {
     const float x=0.3f*float(std::sin(6.283185307179586*hz*(start+i)/sr)); a.setSample(ch,i,x); b.setSample(ch,i,x);
    }
    juce::MidiBuffer none; direct.processBlock(a,none); otherPitch.processBlock(b,none);
    for(int i=0;i<n;++i) {
     const double x=a.getSample(0,i);
     if(std::abs(x-b.getSample(0,i))>1.0e-7) {std::cerr<<"Direct output depends on oscillator note\n";return 23;}
     if(start+i<sr*0.5) continue;
     const double phase=6.283185307179586*(start+i)/sr;
     real+=x*std::cos(phase*hz); imag+=x*std::sin(phase*hz);
     wrongReal+=x*std::cos(phase*130.81278265); wrongImag+=x*std::sin(phase*130.81278265);
     power+=x*x; ++measured;
    }
   }
   const double amplitude=2*std::hypot(real,imag)/measured;
   if(amplitude<0.0001 || std::hypot(real,imag)<10*std::hypot(wrongReal,wrongImag) || !std::isfinite(power)) {
    std::cerr<<"Direct carrier lost input pitch "<<hz<<" at "<<sr<<" Hz, mix="<<mix<<"\n";return 24;
   }
   std::cout<<"Direct input "<<hz<<" Hz retained, mix "<<mix<<", amplitude "<<amplitude<<"\n";
  }
  // A newly enabled vocoder must not emit the raw oscillator without input.
  WaveEmberProcessor silentVocoder;
  if(silentVocoder.parameters().getRawParameterValue("sourceMode")->load()!=4.0f) { std::cerr<<"default does not preserve input carrier\n"; return 12; }
  set(silentVocoder,"mix",1);
  silentVocoder.setRateAndBufferSizeDetails(sr,128);
  silentVocoder.prepareToPlay(sr,128);
  juce::AudioBuffer<float> silentBuffer(2,128);
  juce::MidiBuffer emptyMidi;
  for(int block=0;block<20;++block) {
   silentBuffer.clear(); silentVocoder.processBlock(silentBuffer,emptyMidi);
   if(silentBuffer.getMagnitude(0,128)>1.0e-5f) { std::cerr<<"vocoder leaks carrier with silent input\n"; return 11; }
  }
  WaveEmberProcessor p;
  set(p,"mix",0.0f); set(p,"output",0.0f);
  p.setRateAndBufferSizeDetails(sr,128); p.prepareToPlay(sr,128);
  if(p.getLatencySamples() > sr*0.05) return 1;
  juce::AudioBuffer<float> audio(2,128);
  juce::MidiBuffer midi;
  set(p,"mix",0.0f); set(p,"output",0.0f);
  for(int n=0;n<128;++n) { float x=0.15f*std::sin(float(n)*0.1f); audio.setSample(0,n,x); audio.setSample(1,n,x); }
  auto before=audio.getSample(0,50);
  p.processBlock(audio,midi);
  if(std::abs(audio.getSample(0,50)-before)>1.0e-5f) { std::cerr<<"dry failed\n"; return 2; }
  set(p,"mix",1); set(p,"sourceMode",1);
  for(int k=0;k<300;++k) {
   for(int n=0;n<128;++n) { float x=0.1f*std::sin(float(n+k*128)*0.07f); audio.setSample(0,n,x); audio.setSample(1,n,x); }
   p.processBlock(audio,midi);
   for(int ch=0;ch<2;++ch) for(int n=0;n<128;++n)
    if(!std::isfinite(audio.getSample(ch,n)) || std::abs(audio.getSample(ch,n))>50) return 3;
  }
  // Enable the optional stereo sidechain and exercise actual routing.
  WaveEmberProcessor routed;
  auto layout=routed.getBusesLayout();
  layout.inputBuses.set(1,juce::AudioChannelSet::stereo());
  if(!routed.setBusesLayout(layout)) return 7;
  set(routed,"sourceMode",3); set(routed,"fusionMode",1); set(routed,"mix",1);
  routed.setRateAndBufferSizeDetails(sr,128); routed.prepareToPlay(sr,128);
  juce::AudioBuffer<float> routedAudio(4,128);
  double routedEnergy=0;
  const auto benchmarkStart=std::chrono::steady_clock::now();
  for(int k=0;k<150;++k) {
   for(int n=0;n<128;++n) {
    const auto i=float(n+k*128);
    float input=0.2f*std::sin(i*0.06f), side=0.2f*std::sin(i*0.1f);
    routedAudio.setSample(0,n,input); routedAudio.setSample(1,n,input);
    routedAudio.setSample(2,n,side); routedAudio.setSample(3,n,side);
   }
   juce::MidiBuffer noMidi;
   routed.processBlock(routedAudio,noMidi);
   if(k>40) for(int n=0;n<128;++n) routedEnergy+=std::abs(routedAudio.getSample(0,n));
  }
  const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-benchmarkStart).count();
  std::cout<<"Sidechain DSP "<<sr<<" Hz: "<<100.0*seconds/(150.0*128.0/sr)<<"% of one real-time core\n";
  if(routedEnergy<0.01) { std::cerr<<"sidechain route failed\n"; return 8; }
  // MIDI note on is delivered at a sample offset; a sustained note produces audio,
  // and a note-off eventually releases it. The input remains a non-silent modulator.
  WaveEmberProcessor keyboard; set(keyboard,"sourceMode",2); set(keyboard,"mix",1);
  set(keyboard,"fusionBlend",1); keyboard.setRateAndBufferSizeDetails(sr,128); keyboard.prepareToPlay(sr,128);
  double voiced=0, released=0;
  for(int k=0;k<160;++k) {
   for(int n=0;n<128;++n) {
    float x=0.2f*std::sin(float(n+k*128)*0.075f);
    audio.setSample(0,n,x); audio.setSample(1,n,x);
   }
   juce::MidiBuffer events;
   if(k==0) events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),64);
   if(k==80) events.addEvent(juce::MidiMessage::noteOff(1,60),32);
   keyboard.processBlock(audio,events);
   for(int n=0;n<128;++n) {
    if(k>25 && k<75) voiced+=std::abs(audio.getSample(0,n));
    if(k>140) released+=std::abs(audio.getSample(0,n));
   }
  }
  if(voiced<0.1 || released>=voiced*0.1) { std::cerr<<"MIDI voice or release failed\n"; return 6; }
  if(sr==48000.0) {
   set(p,"sourceMode",4);set(p,"lowPreserve",0);set(p,"lowAuto",0);set(p,"directDynamics",0);set(p,"directGuard",0);set(p,"directSmooth",0);
   std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
   if(editor==nullptr || editor->getWidth()<100 || editor->getHeight()<100) return 9;
  #if JUCE_MODAL_LOOPS_PERMITTED
   juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
  #endif
   juce::Thread::sleep(40); juce::Timer::callPendingTimersSynchronously();
   std::function<juce::Label*(juce::Component*)> findReleaseLabel=[&](juce::Component* node)->juce::Label* {if(auto* label=dynamic_cast<juce::Label*>(node))if(label->getTooltip().contains("Short Release follows"))return label;for(auto* child:node->getChildren())if(auto* found=findReleaseLabel(child))return found;return nullptr;};
   auto* releaseLabel=findReleaseLabel(editor.get());
   if(!releaseLabel){std::cerr<<"Release label missing\n";return 201;}
   const auto waitForReleaseLabel=[&](const juce::String& expected) {
    const auto deadline=juce::Time::getMillisecondCounter()+1000;
    while(releaseLabel->getText()!=expected && static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0) {
     juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();
    }
    if(releaseLabel->getText()==expected)return true;
    std::cerr<<"Release label expected '"<<expected<<"', got '"<<releaseLabel->getText()<<"'\n";return false;
   };
   if(!waitForReleaseLabel("RELEASE (ms)"))return 201;
   set(p,"sourceMode",1);set(p,"vocRelease",15);
   if(!waitForReleaseLabel("REL+BAL (ms)"))return 202;
   auto shortReleaseImage=editor->createComponentSnapshot(editor->getLocalBounds());auto shortReleaseStream=snapshotStream("ui-short-release.png");
   if(!shortReleaseStream || !juce::PNGImageFormat().writeImageToStream(shortReleaseImage,*shortReleaseStream))return 204;
   set(p,"vocRelease",40);
   if(!waitForReleaseLabel("RELEASE (ms)"))return 203;
   set(p,"sourceMode",4);set(p,"vocRelease",80);juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();
   {
    juce::TooltipWindow* tip=nullptr;for(auto* child:editor->getChildren())if(auto* found=dynamic_cast<juce::TooltipWindow*>(child))tip=found;
    if(!tip || tip->getParentComponent()!=editor.get()) {std::cerr<<"Editor tooltip window missing\n";return 197;}
    std::function<juce::ComboBox*(juce::Component*)> findSource=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()==5 && box->getItemText(4)=="Input / Direct")return box;for(auto* child:node->getChildren())if(auto* found=findSource(child))return found;return nullptr;};
    auto* source=findSource(editor.get());if(!source || !source->getTooltip().contains("no MIDI needed"))return 199;
    std::function<juce::ComboBox*(juce::Component*)> findDetector=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()==2 && box->getItemText(0)=="Peak" && box->getItemText(1)=="RMS")return box;for(auto* child:node->getChildren())if(auto* found=findDetector(child))return found;return nullptr;};
    auto* detector=findDetector(editor.get());if(!detector || !detector->getTooltip().contains("bass bands stay steadier"))return 248;
    tip->displayTip(editor->localPointToGlobal(juce::Point<int>(200,650)),source->getTooltip());if(!tip->isVisible())return 198;
    auto tooltipImage=editor->createComponentSnapshot(editor->getLocalBounds());auto tooltipStream=snapshotStream("ui-tooltip.png");
    if(!tooltipStream || !juce::PNGImageFormat().writeImageToStream(tooltipImage,*tooltipStream))return 200;tip->hideTip();
   }
   auto image=editor->createComponentSnapshot(editor->getLocalBounds());
   auto file=juce::File::getCurrentWorkingDirectory().getChildFile("ui-preview.png");
   auto out=file.createOutputStream();
   if(out==nullptr) return 10;
   out->setPosition(0); out->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(image,*out)) return 10;
   editor->setSize(864,738);
   auto small=editor->createComponentSnapshot(editor->getLocalBounds());
   auto smallStream=snapshotStream("ui-preview-small.png");
   if(!smallStream) return 20;
   smallStream->setPosition(0); smallStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(small,*smallStream)) return 20;
   if(editor->getConstrainer()==nullptr || editor->getConstrainer()->getMaximumWidth()<1440 || editor->getConstrainer()->getMaximumHeight()<1230) {std::cerr<<"Large editor size unavailable\n";return 194;}
   editor->setSize(1440,1230);
   auto large=editor->createComponentSnapshot(editor->getLocalBounds());
   auto largeStream=snapshotStream("ui-preview-large.png");
   if(!largeStream || !juce::PNGImageFormat().writeImageToStream(large,*largeStream)) return 195;
   editor->setVisible(true);
   // The carrier panel's header button is at (265, 620) in the base layout.
   auto* hit=editor->getComponentAt(398,930);
   if(auto* button=dynamic_cast<juce::Button*>(hit); !button || button->getButtonText()!="CARRIER") {std::cerr<<"Large editor hit test failed\n";return 196;}
   editor->setVisible(false);
   editor->setSize(960,820);
   {
    std::function<juce::ComboBox*(juce::Component*)> findView=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()>=3 && box->getItemText(1)=="Input spectrum")return box;for(auto* child:node->getChildren())if(auto* found=findView(child))return found;return nullptr;};
    auto* view=findView(editor.get());if(!view)return 154;view->setSelectedId(2,juce::sendNotificationSync);set(p,"mix",0);p.prepareToPlay(sr,128);juce::MidiBuffer none;
    for(int block=0;block<48;++block){juce::AudioBuffer<float>input(2,128);for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*110*(block*128+i)/sr));input.setSample(0,i,x);input.setSample(1,i,-x);}p.processBlock(input,none);}
    juce::Image spectrum;bool trace=false;const auto firstDeadline=juce::Time::getMillisecondCounter()+1000;
    while(!trace && static_cast<juce::int32>(firstDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();spectrum=editor->createComponentSnapshot(editor->getLocalBounds());for(int y=275;y<301;++y)for(int x=95;x<112;++x){const auto c=spectrum.getPixelAt(x,y);if(c.getGreen()>170 && c.getBlue()>160 && c.getRed()<170)trace=true;}}
    if(!trace){std::cerr<<"Initial spectrum trace did not appear within one second\n";return 155;}auto stream=snapshotStream("ui-spectrum.png");if(!stream)return 156;stream->setPosition(0);stream->truncate();if(!juce::PNGImageFormat().writeImageToStream(spectrum,*stream))return 157;view->setSelectedId(1,juce::sendNotificationSync);
   }
   {
    std::unique_ptr<juce::AudioProcessorEditor> second(p.createEditor());if(!second)return 178;
    std::function<juce::ComboBox*(juce::Component*)> findSpectrumView=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()>=3 && box->getItemText(1)=="Input spectrum")return box;for(auto* child:node->getChildren())if(auto* found=findSpectrumView(child))return found;return nullptr;};
    auto* view=findSpectrumView(second.get());if(!view)return 179;view->setSelectedId(2,juce::sendNotificationSync);
    for(int i=0;i<8;++i){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
    set(p,"mix",0);p.prepareToPlay(sr,128);juce::MidiBuffer none;
    for(int block=0;block<48;++block){juce::AudioBuffer<float>input(2,128);for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*110*(block*128+i)/sr));input.setSample(0,i,x);input.setSample(1,i,x);}p.processBlock(input,none);}
    bool trace=false;const auto deadline=juce::Time::getMillisecondCounter()+1000;
    while(!trace && static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();const auto frame=second->createComponentSnapshot(second->getLocalBounds());for(int y=275;y<301;++y)for(int x=95;x<112;++x){const auto c=frame.getPixelAt(x,y);if(c.getGreen()>170 && c.getBlue()>160 && c.getRed()<170)trace=true;}}
    if(!trace)return 180;
    view->setSelectedId(1,juce::sendNotificationSync);auto* firstView=findSpectrumView(editor.get());if(!firstView)return 181;firstView->setSelectedId(2,juce::sendNotificationSync);
    for(int i=0;i<8;++i){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
    for(int block=0;block<48;++block){juce::AudioBuffer<float>input(2,128);for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*110*(block*128+i)/sr));input.setSample(0,i,x);input.setSample(1,i,x);}p.processBlock(input,none);}
    trace=false;const auto transferDeadline=juce::Time::getMillisecondCounter()+1000;
    while(!trace && static_cast<juce::int32>(transferDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();const auto frame=editor->createComponentSnapshot(editor->getLocalBounds());for(int y=275;y<301;++y)for(int x=95;x<112;++x){const auto c=frame.getPixelAt(x,y);if(c.getGreen()>170 && c.getBlue()>160 && c.getRed()<170)trace=true;}}
    if(!trace)return 182;firstView->setSelectedId(1,juce::sendNotificationSync);
   }
   {
    set(p,"mix",0);set(p,"output",0);p.prepareToPlay(sr,128);juce::AudioBuffer<float>meterAudio(2,128);juce::MidiBuffer none;meterAudio.clear();meterAudio.setSample(0,0,1.2f);p.processBlock(meterAudio,none);
    for(int i=0;i<10;++i){meterAudio.clear();p.processBlock(meterAudio,none);}
    bool sawOver=false; const auto deadline=juce::Time::getMillisecondCounter()+2000;
    while(static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0){
     juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();
     const auto image=editor->createComponentSnapshot(editor->getLocalBounds());const auto color=image.getPixelAt(700,22);
     if(color.getRed()>200 && color.getGreen()<150 && color.getBlue()<150){sawOver=true;break;}
    }
    if(!sawOver)return 152;
    for(int i=0;i<35;++i){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}
    const auto idleImage=editor->createComponentSnapshot(editor->getLocalBounds());if(idleImage.getPixelAt(700,22).getGreen()<150)return 153;
   }
   std::function<juce::ComboBox*(juce::Component*)> findCurve=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* combo=dynamic_cast<juce::ComboBox*>(node))
     if(combo->getNumItems()>=4 && combo->getItemText(3)=="Band Gain") return combo;
    for(auto* child:node->getChildren()) if(auto* found=findCurve(child)) return found;
    return nullptr;
   };
   auto* curve=findCurve(editor.get()); if(!curve) return 32;
   set(p,"directDynamics",0);set(p,"directGuard",0);set(p,"directSmooth",0);
   {
    std::function<juce::TextButton*(juce::Component*)> findStab=[&](juce::Component* node)->juce::TextButton* {if(auto* button=dynamic_cast<juce::TextButton*>(node))if(button->getButtonText()=="STAB+")return button;for(auto* child:node->getChildren())if(auto* found=findStab(child))return found;return nullptr;};
    auto* button=findStab(editor.get());if(!button)return 165;button->setToggleState(true,juce::dontSendNotification);button->onClick();
    std::function<int(juce::Component*)> countStab=[&](juce::Component* node)->int {int count=0;if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && (label->getText()=="MAX BOOST" || label->getText()=="STAB RESPONSE" || label->getText()=="STABILIZE" || label->getText()=="OUTPUT (dB)" || label->getText()=="SOFT CLIP" || label->getText()=="CLIP CEIL dB" || label->getText()=="CLIP MODE"))++count;for(auto* child:node->getChildren())count+=countStab(child);return count;};
    if(countStab(editor.get())!=7)return 166;
    set(p,"sourceMode",4);set(p,"directDynamics",1);set(p,"directGuard",1);p.prepareToPlay(sr,128);juce::MidiBuffer guardMidi;
    for(int block=0;block<200;++block){juce::AudioBuffer<float> audio(2,128);audio.clear();p.processBlock(audio,guardMidi);}for(int block=0;block<5;++block){juce::AudioBuffer<float> audio(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,.8f);p.processBlock(audio,guardMidi);}
    std::function<bool(juce::Component*)> guardCut=[&](juce::Component* node){if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()=="GUARD CUT")return true;for(auto* child:node->getChildren())if(guardCut(child))return true;return false;};
    const auto guardDeadline=juce::Time::getMillisecondCounter()+800;while(!guardCut(editor.get()) && static_cast<juce::int32>(guardDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}if(!guardCut(editor.get()) || p.getGuardReduction()<0.01f)return 235;
    {auto guardImage=editor->createComponentSnapshot(editor->getLocalBounds());auto guardStream=snapshotStream("ui-guard-cut.png");if(!guardStream || !juce::PNGImageFormat().writeImageToStream(guardImage,*guardStream))return 236;}
    set(p,"directGuard",0);
    const auto offDeadline=juce::Time::getMillisecondCounter()+800;while(guardCut(editor.get()) && static_cast<juce::int32>(offDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}if(guardCut(editor.get()))return 237;
    set(p,"directDynamics",0);p.prepareToPlay(sr,128);juce::Timer::callPendingTimersSynchronously();
    auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-stabilizer.png");if(!stream)return 167;stream->setPosition(0);stream->truncate();if(!juce::PNGImageFormat().writeImageToStream(image,*stream))return 168;button->setToggleState(false,juce::dontSendNotification);button->onClick();
   }
   {
    std::function<juce::TextButton*(juce::Component*)> findLow=[&](juce::Component* node)->juce::TextButton* {if(auto* button=dynamic_cast<juce::TextButton*>(node))if(button->getButtonText()=="LOW")return button;for(auto* child:node->getChildren())if(auto* found=findLow(child))return found;return nullptr;};
    auto* button=findLow(editor.get());if(!button)return 183;button->setToggleState(true,juce::dontSendNotification);button->onClick();
    std::function<int(juce::Component*)> countLow=[&](juce::Component* node)->int {int count=0;if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && (label->getText()=="LOW KEEP" || label->getText()=="LOW FREQ (Hz)"))++count;for(auto* child:node->getChildren())count+=countLow(child);return count;};
    if(countLow(editor.get())!=2)return 184;
    std::function<int(juce::Component*)> newLowControls=[&](juce::Component* node)->int {int n=0;if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && (label->getText()=="LOW POLARITY" || label->getText()=="DIRECT DYN"))++n;for(auto* child:node->getChildren())n+=newLowControls(child);return n;};if(newLowControls(editor.get())!=2)return 207;std::function<bool(juce::Component*)> findAutoMode=[&](juce::Component* node){if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()=="AUTO MODE")return label->getBottom()<=800;for(auto* child:node->getChildren())if(findAutoMode(child))return true;return false;};if(!findAutoMode(editor.get()))return 209;auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-low.png");if(!stream)return 185;stream->setPosition(0);stream->truncate();if(!juce::PNGImageFormat().writeImageToStream(image,*stream))return 186;
    std::function<juce::Label*(juce::Component*)> findLowLabel=[&](juce::Component* node)->juce::Label* {if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()=="LOW KEEP")return label;for(auto* child:node->getChildren())if(auto* found=findLowLabel(child))return found;return nullptr;};
    auto* lowLabel=findLowLabel(editor.get());if(!lowLabel)return 187;std::function<juce::Slider*(juce::Component*)> findLowSlider=[&](juce::Component* node)->juce::Slider* {if(auto* slider=dynamic_cast<juce::Slider*>(node))if(slider->isVisible() && slider->getY()==lowLabel->getY() && slider->getX()>lowLabel->getX())return slider;for(auto* child:node->getChildren())if(auto* found=findLowSlider(child))return found;return nullptr;};
    auto* lowSlider=findLowSlider(editor.get());if(!lowSlider)return 188;if(!lowSlider->getTooltip().contains("Phase cancellation") || !lowLabel->getTooltip().contains("LOW FREQ"))return 201;lowSlider->setValue(0.5,juce::sendNotificationSync);if(std::abs(p.parameters().getRawParameterValue("lowPreserve")->load()-0.5f)>0.01f)return 189;set(p,"lowPreserve",0);
    std::function<juce::Label*(juce::Component*)> findMirror=[&](juce::Component* node)->juce::Label* {if(auto* l=dynamic_cast<juce::Label*>(node))if(l->isVisible() && l->getText()=="TRANSIENT")return l;for(auto* child:node->getChildren())if(auto* found=findMirror(child))return found;return nullptr;};
    auto* mirror=findMirror(editor.get());if(!mirror)return 220;
    std::function<juce::Slider*(juce::Component*)> findMirrorSlider=[&](juce::Component* node)->juce::Slider* {if(auto* slider=dynamic_cast<juce::Slider*>(node))if(slider->isVisible() && slider->getY()==mirror->getY() && slider->getX()>mirror->getX())return slider;for(auto* child:node->getChildren())if(auto* found=findMirrorSlider(child))return found;return nullptr;};
    auto* mirrorSlider=findMirrorSlider(editor.get());if(!mirrorSlider)return 221;mirrorSlider->setValue(0.4,juce::sendNotificationSync);if(std::abs(p.parameters().getRawParameterValue("transientMix")->load()-0.4f)>0.01f)return 222;
    std::function<juce::TextButton*(juce::Component*)> findAnalysisMirror=[&](juce::Component* node)->juce::TextButton* {if(auto* b=dynamic_cast<juce::TextButton*>(node))if(b->getButtonText()=="ANALYSIS")return b;for(auto* child:node->getChildren())if(auto* found=findAnalysisMirror(child))return found;return nullptr;};
    auto* analysisMirror=findAnalysisMirror(editor.get());if(!analysisMirror)return 223;analysisMirror->setToggleState(true,juce::dontSendNotification);analysisMirror->onClick();
    auto* mainLabel=findMirror(editor.get());if(!mainLabel || mainLabel==mirror)return 224;
    auto* savedMirror=mirror;mirror=mainLabel;auto* mainSlider=findMirrorSlider(editor.get());mirror=savedMirror;if(!mainSlider || std::abs(mainSlider->getValue()-0.4)>0.01)return 225;
    analysisMirror->setToggleState(false,juce::dontSendNotification);analysisMirror->onClick();set(p,"transientMix",0);
    set(p,"sourceMode",4);set(p,"lowAuto",1);set(p,"lowPreserve",1);p.prepareToPlay(sr,128);juce::MidiBuffer autoMidi;
    for(int block=0;block<300;++block){juce::AudioBuffer<float> audio(2,128);for(int i=0;i<128;++i){const float x=float(.2*std::sin(6.283185307179586*220*(block*128+i)/sr));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,autoMidi);}
    const auto autoDeadline=juce::Time::getMillisecondCounter()+800;std::function<juce::Label*(juce::Component*)> findAuto=[&](juce::Component* node)->juce::Label* {if(auto* l=dynamic_cast<juce::Label*>(node))if(l->isVisible() && (l->getText()=="AUTO: NORMAL" || l->getText()=="AUTO: INVERT"))return l;for(auto* child:node->getChildren())if(auto* found=findAuto(child))return found;return nullptr;};
    while(!findAuto(editor.get()) && static_cast<juce::int32>(autoDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}if(!findAuto(editor.get()))return 228;
    {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-auto-direction.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 229;}
    set(p,"lowPreserve",0);
    std::function<bool(juce::Component*)> autoSet=[&](juce::Component* node){if(auto* l=dynamic_cast<juce::Label*>(node))if(l->isVisible() && l->getText()=="AUTO: SET")return true;for(auto* child:node->getChildren())if(autoSet(child))return true;return false;};
    const auto setDeadline=juce::Time::getMillisecondCounter()+800;while(!autoSet(editor.get()) && static_cast<juce::int32>(setDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}if(!autoSet(editor.get())){std::cerr<<"LOW AUTO should show SET when LOW KEEP is zero\n";return 238;}
    {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-auto-set.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 239;}
    set(p,"lowAuto",0);set(p,"lowPreserve",0);
    button->setToggleState(false,juce::dontSendNotification);button->onClick();
   }
   {
    std::function<juce::Component*(juce::Component*)> findGraph=[&](juce::Component* node)->juce::Component* {if(node->isVisible() && node->getName()=="Envelope edit map")return node;for(auto* child:node->getChildren())if(auto* found=findGraph(child))return found;return nullptr;};
    auto* graph=findGraph(editor.get());if(!graph)return 148;
    const auto source=juce::Desktop::getInstance().getMainMouseSource();const juce::Point<float> point(464,120);const auto now=juce::Time::getCurrentTime();
    const juce::ModifierKeys mods(juce::ModifierKeys::shiftModifier | juce::ModifierKeys::leftButtonModifier);
    const juce::MouseEvent click(source,point,mods,0,0,0,0,0,graph,graph,now,point,now,1,false);
    const float oldDepth=p.parameters().getRawParameterValue("bandDepth1")->load();graph->mouseDown(click);
    const float solo=p.parameters().getRawParameterValue("soloFrequency")->load();
    if(solo<900 || solo>1100 || p.parameters().getRawParameterValue("bandDepth1")->load()!=oldDepth)return 149;
    const juce::Point<float> moved(700,120);const juce::MouseEvent drag(source,moved,mods,0,0,0,0,0,graph,graph,now,point,now,1,true);graph->mouseDrag(drag);graph->mouseUp(drag);
    if(p.parameters().getRawParameterValue("soloFrequency")->load()<3000 || p.parameters().getRawParameterValue("bandDepth1")->load()!=oldDepth)return 151;
    const juce::MouseEvent dbl(source,point,mods,0,0,0,0,0,graph,graph,now,point,now,2,false);graph->mouseDoubleClick(dbl);
    if(p.parameters().getRawParameterValue("soloFrequency")->load()!=0)return 150;
    set(p,"bandDepth1",1.7f);const juce::Point<float> first(48,120);const juce::ModifierKeys plain(juce::ModifierKeys::leftButtonModifier);
    const juce::MouseEvent resetPoint(source,first,plain,0,0,0,0,0,graph,graph,now,first,now,2,false);graph->mouseDoubleClick(resetPoint);
    if(std::abs(p.parameters().getRawParameterValue("bandDepth1")->load()-1.0f)>0.01f)return 158;
    struct GestureListener : juce::AudioProcessorParameter::Listener {int begins=0,ends=0;void parameterValueChanged(int,float) override {} void parameterGestureChanged(int,bool starting) override {if(starting)++begins;else ++ends;}} gesture;
    auto* depthParameter=p.parameters().getParameter("bandDepth1");depthParameter->addListener(&gesture);
    const juce::MouseEvent down(source,first,plain,0,0,0,0,0,graph,graph,now,first,now,1,false);graph->mouseDown(down);
    std::function<juce::ComboBox*(juce::Component*)> findView=[&](juce::Component* node)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))if(box->getNumItems()==4 && box->getItemText(1)=="Input spectrum")return box;for(auto* child:node->getChildren())if(auto* found=findView(child))return found;return nullptr;};
    auto* view=findView(editor.get());if(!view){depthParameter->removeListener(&gesture);return 148;}view->setSelectedId(2,juce::sendNotificationSync);
    const bool gestureClosed=gesture.begins==1 && gesture.ends==1;depthParameter->removeListener(&gesture);view->setSelectedId(1,juce::sendNotificationSync);
    if(!gestureClosed){std::cerr<<"Changing graph view left an automation gesture open\n";return 148;}
    GestureListener soloGesture;auto* soloParameter=p.parameters().getParameter("soloFrequency");soloParameter->addListener(&soloGesture);graph->mouseDown(click);view->setSelectedId(2,juce::sendNotificationSync);
    const bool soloClosed=soloGesture.begins==1 && soloGesture.ends==1;soloParameter->removeListener(&soloGesture);view->setSelectedId(1,juce::sendNotificationSync);set(p,"soloFrequency",0);
    if(!soloClosed){std::cerr<<"Changing graph view left a solo gesture open\n";return 148;}
    std::function<juce::TextButton*(juce::Component*)> findReset=[&](juce::Component* node)->juce::TextButton* {if(auto* button=dynamic_cast<juce::TextButton*>(node))if(button->getButtonText()=="RESET CURVE")return button;for(auto* child:node->getChildren())if(auto* found=findReset(child))return found;return nullptr;};
    auto* reset=findReset(editor.get());if(!reset)return 148;GestureListener resetGesture;depthParameter->addListener(&resetGesture);graph->mouseDown(down);reset->onClick();depthParameter->removeListener(&resetGesture);
    if(resetGesture.begins!=2 || resetGesture.ends!=2){std::cerr<<"Curve reset did not close the active gesture first\n";return 148;}
    curve->setSelectedId(10,juce::sendNotificationSync);set(p,"bandWidth1",3);graph->mouseDoubleClick(resetPoint);
    if(std::abs(p.parameters().getRawParameterValue("bandWidth1")->load()-1.0f)>0.01f)return 159;
    curve->setSelectedId(12,juce::sendNotificationSync);set(p,"bandSaturation1",0.8f);graph->mouseDoubleClick(resetPoint);
    if(std::abs(p.parameters().getRawParameterValue("bandSaturation1")->load())>0.01f)return 160;
    curve->setSelectedId(1,juce::sendNotificationSync);
   }
   std::function<juce::TextButton*(juce::Component*)> findAB=[&](juce::Component* node)->juce::TextButton* {if(auto* button=dynamic_cast<juce::TextButton*>(node))if(button->getButtonText()=="A/B: A")return button;for(auto* child:node->getChildren())if(auto* found=findAB(child))return found;return nullptr;};
   auto* ab=findAB(editor.get());if(!ab)return 144;
   set(p,"output",-3);set(p,"bandEq1",4);set(p,"vocFreeze",1);ab->onClick();if(ab->getButtonText()!="A/B: B")return 145;
   set(p,"output",3);set(p,"bandEq1",-12);set(p,"vocFreeze",0);ab->onClick();if(ab->getButtonText()!="A/B: A" || std::abs(p.parameters().getRawParameterValue("output")->load()+3)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq1")->load()-4)>0.11f || p.parameters().getRawParameterValue("vocFreeze")->load()!=1)return 146;
   ab->onClick();if(ab->getButtonText()!="A/B: B" || std::abs(p.parameters().getRawParameterValue("output")->load()-3)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq1")->load()+12)>0.11f || p.parameters().getRawParameterValue("vocFreeze")->load()!=0)return 147;
   std::function<juce::ComboBox*(juce::Component*)> findPreset=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* combo=dynamic_cast<juce::ComboBox*>(node))if(combo->getNumItems()>=15 && combo->getItemText(0)=="Warm Drift" && combo->getItemText(9)=="Fast Carrier" && combo->getItemText(10)=="Air Coverage" && combo->getItemText(11)=="Air Gentle" && combo->getItemText(12)=="Balanced Carrier" && combo->getItemText(13)=="Chord Carrier" && combo->getItemText(14)=="Noise Veil")return combo;
    for(auto* child:node->getChildren())if(auto* found=findPreset(child))return found;return nullptr;
   };
   auto* preset=findPreset(editor.get());if(!preset)return 126;
   set(p,"bandWidth10",0.5f);set(p,"bandWidth1",2.0f);preset->setSelectedId(11,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || p.parameters().getRawParameterValue("bands")->load()!=12 || p.parameters().getRawParameterValue("filterOrder")->load()!=3 || std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.5f)>0.01f || std::abs(p.parameters().getRawParameterValue("bandWidth1")->load()-1.0f)>0.01f) {std::cerr<<"Air Coverage preset mapping failed\n";return 126;}
   if(preset->getSelectedId()!=0 || preset->getTextWhenNothingSelected()!="Applied: Air Coverage") {std::cerr<<"Applied preset feedback missing\n";return 126;}
   std::function<juce::ComboBox*(juce::Component*,const juce::String&)> findItem=[&](juce::Component* node,const juce::String& item)->juce::ComboBox* {if(auto* box=dynamic_cast<juce::ComboBox*>(node))for(int i=0;i<box->getNumItems();++i)if(box->getItemText(i)==item)return box;for(auto* child:node->getChildren())if(auto* found=findItem(child,item))return found;return nullptr;};
   auto* widthCurve=findItem(editor.get(),"Band Width");auto* graphView=findItem(editor.get(),"Envelope + edit map");
   if(!widthCurve || widthCurve->getSelectedId()!=10 || !graphView || graphView->getSelectedId()!=1){std::cerr<<"Air Coverage width map not shown\n";return 126;}
   set(p,"bandWidth10",0.7f);preset->setSelectedId(11,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.5f)>0.01f) {std::cerr<<"Repeated preset action failed\n";return 126;}
   ab->onClick();if(std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.0f)>0.01f){std::cerr<<"A/B failed to recall pre-preset width\n";return 126;}
   if(preset->getTextWhenNothingSelected()!="Choose a preset..."){std::cerr<<"A/B A retains the other slot's preset label\n";return 126;}
   ab->onClick();if(std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.5f)>0.01f){std::cerr<<"A/B failed to recall Air Coverage width\n";return 126;}
   if(preset->getTextWhenNothingSelected()!="Applied: Air Coverage"){std::cerr<<"A/B B did not restore its preset label\n";return 126;}
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-air-preset.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(restored->parameters().getRawParameterValue("bands")->load()!=12 || std::abs(restored->parameters().getRawParameterValue("bandWidth12")->load()-1.5f)>0.01f){std::cerr<<"Air Coverage preset state restore failed\n";return 126;}}
   preset->setSelectedId(12,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.2f)>0.01f || std::abs(p.parameters().getRawParameterValue("bandWidth1")->load()-1.0f)>0.01f || preset->getTextWhenNothingSelected()!="Applied: Air Gentle" || widthCurve->getSelectedId()!=10){std::cerr<<"Air Gentle preset mapping failed\n";return 126;}
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-air-gentle.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(std::abs(restored->parameters().getRawParameterValue("bandWidth12")->load()-1.2f)>0.01f){std::cerr<<"Air Gentle preset state restore failed\n";return 126;}}
   ab->onClick();ab->onClick();if(std::abs(p.parameters().getRawParameterValue("bandWidth10")->load()-1.2f)>0.01f || preset->getTextWhenNothingSelected()!="Applied: Air Gentle"){std::cerr<<"Air Gentle A/B recall failed\n";return 126;}
   preset->setSelectedId(13,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=1 || std::abs(p.parameters().getRawParameterValue("vocRelease")->load()-30.0f)>.1f || p.parameters().getRawParameterValue("envelopeMode")->load()!=0 || preset->getTextWhenNothingSelected()!="Applied: Balanced Carrier"){std::cerr<<"Balanced Carrier preset mapping failed\n";return 126;}
   juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-balanced-carrier.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(restored->parameters().getRawParameterValue("sourceMode")->load()!=1 || std::abs(restored->parameters().getRawParameterValue("vocRelease")->load()-30.0f)>.1f){std::cerr<<"Balanced Carrier preset state restore failed\n";return 126;}}
   ab->onClick();ab->onClick();if(std::abs(p.parameters().getRawParameterValue("vocRelease")->load()-30.0f)>.1f || preset->getTextWhenNothingSelected()!="Applied: Balanced Carrier"){std::cerr<<"Balanced Carrier A/B recall failed\n";return 126;}
   preset->setSelectedId(14,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=2 || p.parameters().getRawParameterValue("sustainPedal")->load()!=1 || std::abs(p.parameters().getRawParameterValue("vocRelease")->load()-30.0f)>.1f || preset->getTextWhenNothingSelected()!="Applied: Chord Carrier"){std::cerr<<"Chord Carrier preset mapping failed\n";return 126;}
   juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-chord-carrier.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(restored->parameters().getRawParameterValue("sourceMode")->load()!=2 || restored->parameters().getRawParameterValue("sustainPedal")->load()!=1 || std::abs(restored->parameters().getRawParameterValue("vocRelease")->load()-30.0f)>.1f){std::cerr<<"Chord Carrier preset state restore failed\n";return 126;}}
   ab->onClick();ab->onClick();if(p.parameters().getRawParameterValue("sourceMode")->load()!=2 || p.parameters().getRawParameterValue("sustainPedal")->load()!=1 || preset->getTextWhenNothingSelected()!="Applied: Chord Carrier"){std::cerr<<"Chord Carrier A/B recall failed\n";return 126;}
   {p.setRateAndBufferSizeDetails(48000,128);p.prepareToPlay(48000,128);double silence=0;for(int block=0;block<100;++block){juce::AudioBuffer<float> audio(2,128);audio.clear();juce::MidiBuffer midi;if(block==0)midi.addEvent(juce::MidiMessage::noteOn(1,48,juce::uint8(100)),0);p.processBlock(audio,midi);silence+=audio.getMagnitude(0,128);}if(silence>1e-5){std::cerr<<"Chord Carrier leaked a MIDI carrier without modulation input\n";return 126;}}
   {p.prepareToPlay(48000,128);double silence=0;for(int block=0;block<100;++block){juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const float x=float(.2*std::sin(6.283185307179586*220*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,midi);silence+=audio.getMagnitude(0,128);}if(silence>1e-5){std::cerr<<"Chord Carrier sounded with input but no MIDI notes\n";return 126;}}
   {
    p.setRateAndBufferSizeDetails(48000,128);p.prepareToPlay(48000,128);double held=0,tail=0;int heldCount=0,tailCount=0;
    for(int start=0;start<48000;start+=128){const int n=std::min(128,48000-start);juce::AudioBuffer<float> audio(2,n);juce::MidiBuffer midi;
     if(start==0)for(int note : {48,52,55})midi.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);
     if(start<=24000 && start+n>24000)for(int note : {48,52,55})midi.addEvent(juce::MidiMessage::noteOff(1,note),24000-start);
     for(int i=0;i<n;++i){const float x=float(.2*std::sin(6.283185307179586*220*(start+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,midi);
     for(int i=0;i<n;++i){const int t=start+i;const float y=audio.getSample(0,i);if(!std::isfinite(y))return 126;if(t>=12000 && t<22000){held+=double(y)*y;++heldCount;}if(t>=40000){tail+=double(y)*y;++tailCount;}}
    }
    const double heldRms=std::sqrt(held/heldCount),tailRms=std::sqrt(tail/tailCount);std::cout<<"Chord Carrier MIDI held="<<heldRms<<" tail="<<tailRms<<"\n";
    if(heldRms<.001 || tailRms>1e-4){std::cerr<<"Chord Carrier MIDI chord failed to sound or release\n";return 126;}
   }
   {
    p.prepareToPlay(48000,128);double sustained=0,released=0;int sustainedCount=0,releasedCount=0;
    for(int start=0;start<48000;start+=128){const int n=std::min(128,48000-start);juce::AudioBuffer<float> audio(2,n);juce::MidiBuffer midi;
     if(start==0){midi.addEvent(juce::MidiMessage::controllerEvent(1,64,127),0);midi.addEvent(juce::MidiMessage::noteOn(1,48,juce::uint8(100)),0);}
     if(start<=12000 && start+n>12000)midi.addEvent(juce::MidiMessage::noteOff(1,48),12000-start);
     if(start<=28800 && start+n>28800)midi.addEvent(juce::MidiMessage::controllerEvent(1,64,0),28800-start);
     for(int i=0;i<n;++i){const float x=float(.2*std::sin(6.283185307179586*220*(start+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,midi);
     for(int i=0;i<n;++i){const int t=start+i;const float y=audio.getSample(0,i);if(!std::isfinite(y))return 126;if(t>=19200 && t<26400){sustained+=double(y)*y;++sustainedCount;}if(t>=40800){released+=double(y)*y;++releasedCount;}}
    }
    if(std::sqrt(sustained/sustainedCount)<.001 || std::sqrt(released/releasedCount)>1e-4){std::cerr<<"Chord Carrier sustain pedal failed to hold or release\n";return 126;}
   }
   preset->setSelectedId(15,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=1 || p.parameters().getRawParameterValue("sourceBank")->load()!=0 || p.parameters().getRawParameterValue("sourceWave")->load()!=3 || p.parameters().getRawParameterValue("noiseRateComp")->load()!=1 || std::abs(p.parameters().getRawParameterValue("fusionBlend")->load()-1.0f)>.001f || preset->getTextWhenNothingSelected()!="Applied: Noise Veil"){std::cerr<<"Noise Veil preset mapping failed\n";return 126;}
   juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-noise-veil.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(restored->parameters().getRawParameterValue("sourceMode")->load()!=1 || restored->parameters().getRawParameterValue("sourceWave")->load()!=3 || restored->parameters().getRawParameterValue("noiseRateComp")->load()!=1){std::cerr<<"Noise Veil state restore failed\n";return 126;}}
   ab->onClick();ab->onClick();if(p.parameters().getRawParameterValue("sourceWave")->load()!=3 || p.parameters().getRawParameterValue("noiseRateComp")->load()!=1 || preset->getTextWhenNothingSelected()!="Applied: Noise Veil"){std::cerr<<"Noise Veil A/B recall failed\n";return 126;}
   preset->setSelectedId(16,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || std::abs(p.parameters().getRawParameterValue("mix")->load()-.5f)>.001f || p.parameters().getRawParameterValue("lowAuto")->load()!=1 || p.parameters().getRawParameterValue("directGuard")->load()!=1 || preset->getTextWhenNothingSelected()!="Applied: Bass Blend"){std::cerr<<"Bass Blend preset mapping failed\n";return 126;}
   juce::Thread::sleep(50);juce::Timer::callPendingTimersSynchronously();
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-bass-blend.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   editor->setSize(864,738);
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-bass-blend-small.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 126;}
   editor->setSize(960,820);
   {juce::MemoryBlock saved;p.getStateInformation(saved);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));if(std::abs(restored->parameters().getRawParameterValue("mix")->load()-.5f)>.001f || restored->parameters().getRawParameterValue("lowAuto")->load()!=1){std::cerr<<"Bass Blend state restore failed\n";return 126;}}
   ab->onClick();ab->onClick();if(std::abs(p.parameters().getRawParameterValue("mix")->load()-.5f)>.001f || preset->getTextWhenNothingSelected()!="Applied: Bass Blend"){std::cerr<<"Bass Blend A/B recall failed\n";return 126;}
   preset->setSelectedId(5,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || p.parameters().getRawParameterValue("unvoicedMix")->load()<0.4f) return 127;
   preset->setSelectedId(6,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=1 || p.parameters().getRawParameterValue("fusionBlend")->load()!=1 || p.parameters().getRawParameterValue("carrierPass")->load()!=0) return 128;
   preset->setSelectedId(7,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || p.parameters().getRawParameterValue("transientMix")->load()<0.4f) return 129;
   preset->setSelectedId(8,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || p.parameters().getRawParameterValue("wetWidth")->load()<1.2f || p.parameters().getRawParameterValue("envelopeLink")->load()<0.7f || p.parameters().getRawParameterValue("stabilizeRange")->load()!=2) return 130;
   p.prepareToPlay(sr,128);double padPower=0;float padPeak=0;int padSamples=0;const double padNotes[]={220.0,277.1826309769,329.6275569129};
   for(int start=0;start<int(sr*4);start+=128){const int n=std::min(128,int(sr*4)-start);juce::AudioBuffer<float> audio(2,n);juce::MidiBuffer midi;for(int i=0;i<n;++i){const double t=(start+i)/sr,envelope=std::min({1.0,t/0.6,std::max(0.0,(4.0-t)/0.5)});double x=0;for(double hz:padNotes)x+=0.065*std::sin(6.283185307179586*hz*t)+0.023*std::sin(6.283185307179586*2*hz*t);for(int ch=0;ch<2;++ch)audio.setSample(ch,i,float(envelope*x));}p.processBlock(audio,midi);for(int i=0;i<n;++i){const float y=audio.getSample(0,i);if(!std::isfinite(y))return 195;padPower+=double(y)*y;padPeak=std::max(padPeak,std::abs(y));++padSamples;}}
   if(std::sqrt(padPower/padSamples)<0.017 || padPeak>0.2f)return 196;
   preset->setSelectedId(9,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=4 || std::abs(p.parameters().getRawParameterValue("lowPreserve")->load()-0.85f)>0.01f || p.parameters().getRawParameterValue("lowCutoff")->load()!=120)return 190;
   std::function<bool(juce::Component*)> lowOn=[&](juce::Component* node){if(auto* label=dynamic_cast<juce::Label*>(node))if(label->getName()=="LOW status" && label->getText()=="LOW ON")return true;for(auto* child:node->getChildren())if(lowOn(child))return true;return false;};
   const auto lowDeadline=juce::Time::getMillisecondCounter()+1000;while(!lowOn(editor.get()) && static_cast<juce::int32>(lowDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}if(!lowOn(editor.get()))return 192;
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-low-on.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 193;}
   p.prepareToPlay(sr,128);double bassReal=0,bassImag=0;int bassCount=0;for(int start=0;start<int(sr*0.6);start+=128){const int n=std::min(128,int(sr*0.6)-start);juce::AudioBuffer<float> audio(2,n);juce::MidiBuffer midi;for(int i=0;i<n;++i){const float x=float(0.2*std::sin(6.283185307179586*55*(start+i)/sr));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,midi);for(int i=0;i<n;++i)if(start+i>=int(sr*0.3)){const double phase=6.283185307179586*55*(start+i)/sr,y=audio.getSample(0,i);bassReal+=y*std::cos(phase);bassImag+=y*std::sin(phase);++bassCount;}}
   if(2*std::hypot(bassReal,bassImag)/bassCount<0.07)return 191;
   set(p,"lowPreserve",0);const auto lowOffDeadline=juce::Time::getMillisecondCounter()+1000;while(lowOn(editor.get()) && static_cast<juce::int32>(lowOffDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}if(lowOn(editor.get()))return 194;
   preset->setSelectedId(10,juce::sendNotificationSync);
   if(p.parameters().getRawParameterValue("sourceMode")->load()!=1 || p.parameters().getRawParameterValue("envelopeMode")->load()!=0 || p.parameters().getRawParameterValue("vocRelease")->load()!=15 || p.parameters().getRawParameterValue("depth")->load()!=0 || p.parameters().getRawParameterValue("motion")->load()!=0 || p.parameters().getRawParameterValue("stabilize")->load()!=0)return 245;
   const auto releaseDeadline=juce::Time::getMillisecondCounter()+500;
   while(releaseLabel->getText()!="REL+BAL (ms)" && static_cast<juce::int32>(releaseDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
   if(releaseLabel->getText()!="REL+BAL (ms)")return 247;
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-fast-carrier.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 246;}
   {
    auto buttonText=[&](juce::String expected){std::function<bool(juce::Component*)> find=[&](juce::Component* node){if(auto* label=dynamic_cast<juce::Label*>(node)){if(label->getName()=="LOW status" && label->getText()==(expected=="LOW" ? juce::String() : expected) && expected!="STAB+")return true;if(label->getName()=="STAB status" && label->getText()==(expected=="STAB+" ? juce::String() : expected) && expected!="LOW")return true;}for(auto* child:node->getChildren())if(find(child))return true;return false;};const auto deadline=juce::Time::getMillisecondCounter()+800;while(!find(editor.get()) && static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}return find(editor.get());};
    set(p,"sourceMode",4);set(p,"directDynamics",1);if(!buttonText("DYN ON"))return 210;
    set(p,"lowPreserve",0.5);if(!buttonText("LOW+DYN"))return 211;
    set(p,"lowPolarity",1);if(!buttonText("INV+DYN"))return 215;
    set(p,"lowAuto",1);if(!buttonText("AUT+DYN"))return 226;set(p,"lowAuto",0);if(!buttonText("INV+DYN"))return 227;
    {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-inv-dyn.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 217;}
    set(p,"directDynamics",0);if(!buttonText("INV ON"))return 216;
    set(p,"directDynamics",1);set(p,"lowPolarity",0);
    set(p,"sourceMode",1);if(!buttonText("DYN SET"))return 212;
    set(p,"lowPreserve",0);if(!buttonText("DYN SET"))return 213;
    set(p,"directDynamics",0);if(!buttonText("LOW"))return 214;
    set(p,"sourceMode",4);set(p,"directDynamics",1);set(p,"directGuard",1);if(!buttonText("GUARD"))return 232;
    set(p,"directSmooth",1);if(!buttonText("G+SMTH"))return 240;{auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-guard-smooth.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 243;}set(p,"directGuard",0);if(!buttonText("SMTH ON"))return 241;set(p,"directDynamics",0);if(!buttonText("S SET"))return 242;set(p,"directSmooth",0);set(p,"directDynamics",1);set(p,"directGuard",1);
    set(p,"directDynamics",0);if(!buttonText("G SET"))return 233;set(p,"directGuard",0);if(!buttonText("STAB+"))return 234;
   }
   for(int index=5;index<=10;++index) {
    preset->setSelectedId(index,juce::sendNotificationSync);p.prepareToPlay(sr,128);double total=0;float peak=0;unsigned seed=4321;
    for(int block=0;block<220;++block) {
     juce::AudioBuffer<float> input(2,128);juce::MidiBuffer none;
     for(int i=0;i<128;++i){seed=seed*1664525u+1013904223u;const float noise=(float(seed>>8)/8388608.0f-1.0f)*0.04f;const float v=0.1f*std::sin(float(6.283185307179586*220*(block*128+i)/sr))+noise;input.setSample(0,i,v);input.setSample(1,i,v);}
     p.processBlock(input,none);if(block>40)for(int i=0;i<128;++i){const float value=input.getSample(0,i);if(!std::isfinite(value))return 131;peak=std::max(peak,std::abs(value));total+=std::abs(value);}
    }
    std::cout<<"Factory "<<index<<" peak="<<peak<<" average="<<total/(179*128)<<"\n";
    if(total<1 || peak>1) return 132;
   }
   preset->setSelectedId(1,juce::sendNotificationSync);
   std::function<juce::TextButton*(juce::Component*)> findReset=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="RESET CURVE") return button;
    for(auto* child:node->getChildren()) if(auto* found=findReset(child)) return found;
    return nullptr;
   };
   auto* reset=findReset(editor.get()); if(!reset) return 35;
   set(p,"bands",2); set(p,"bandEq1",-12); set(p,"bandEq2",6); set(p,"bandEq3",-9); set(p,"bandDepth1",1.5f);
   curve->setSelectedId(4,juce::sendNotificationSync); reset->onClick();
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load())>0.01f ||
      std::abs(p.parameters().getRawParameterValue("bandEq2")->load())>0.01f ||
      std::abs(p.parameters().getRawParameterValue("bandEq3")->load()+9)>0.01f ||
      std::abs(p.parameters().getRawParameterValue("bandDepth1")->load()-1.5f)>0.01f) return 36;
   std::function<juce::ComboBox*(juce::Component*)> findTools=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* combo=dynamic_cast<juce::ComboBox*>(node)) if(combo->getNumItems()==14 && combo->getItemText(0)=="Smooth active points") return combo;
    for(auto* child:node->getChildren()) if(auto* found=findTools(child)) return found;
    return nullptr;
   };
   auto* tools=findTools(editor.get()); if(!tools) return 45;
   set(p,"bands",3); set(p,"bandEq1",0); set(p,"bandEq2",12); set(p,"bandEq3",0); set(p,"bandEq4",-9);
   tools->setSelectedId(1,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq2")->load()-6)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq4")->load()+9)>0.01f) return 46;
   tools->setSelectedId(2,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq2")->load()+18)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq4")->load()+9)>0.01f) return 47;
   // Copy a 3-point ramp, paste onto 5 points, and verify interpolation.
   set(p,"bandEq1",-24); set(p,"bandEq2",-6); set(p,"bandEq3",12); tools->setSelectedId(3,juce::sendNotificationSync);
   set(p,"bands",5); tools->setSelectedId(4,juce::sendNotificationSync);
   for(int i=1;i<=5;++i) {
    const float value=p.parameters().getRawParameterValue("bandEq"+juce::String(i))->load();
    if(std::abs(value-(-24.0f+9.0f*(i-1)))>0.11f) return 58;
   }
   // Rotate in both directions, preserving points beyond the active range.
   set(p,"bands",3); set(p,"bandEq1",-24); set(p,"bandEq2",-6); set(p,"bandEq3",12); set(p,"bandEq4",-9);
   tools->setSelectedId(5,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load()+6)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()+24)>0.11f) return 59;
   tools->setSelectedId(6,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load()+24)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()-12)>0.11f) return 60;
   // Random and stepped edits stay in range and leave inactive points untouched.
   tools->setSelectedId(7,juce::sendNotificationSync); tools->setSelectedId(8,juce::sendNotificationSync);
   for(int i=1;i<=3;++i) {
    const auto* param=p.parameters().getParameter("bandEq"+juce::String(i)); const float x=param->getValue()*7;
    if(std::abs(x-std::round(x))>0.015f) return 61;
   }
   if(std::abs(p.parameters().getRawParameterValue("bandEq4")->load()+9)>0.01f || std::abs(p.parameters().getRawParameterValue("bandDepth1")->load()-1.5f)>0.01f) return 62;
   // Exercise the new tools through the actual editor and host parameters.
   set(p,"bandEq1",-12); set(p,"bandEq2",0); set(p,"bandEq3",6);
   tools->setSelectedId(9,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load()-6)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()+12)>0.11f) return 80;
   tools->setSelectedId(10,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load()-3)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()+6)>0.11f) return 81;
   tools->setSelectedId(11,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq1")->load()-4.5f)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()+9)>0.11f) return 82;
   tools->setSelectedId(13,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq2")->load()+2.25f)>0.11f) return 83;
   tools->setSelectedId(14,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("bandEq2")->load()-4.5f)>0.11f || std::abs(p.parameters().getRawParameterValue("bandEq3")->load()-4.5f)>0.11f) return 84;
   tools->setSelectedId(12,juce::sendNotificationSync);
   for(int i=1;i<=3;++i) if(std::abs(p.parameters().getRawParameterValue("bandEq"+juce::String(i))->load()-4.5f)>1.9f) return 85;
   if(std::abs(p.parameters().getRawParameterValue("bandEq4")->load()+9)>0.01f || std::abs(p.parameters().getRawParameterValue("bandDepth1")->load()-1.5f)>0.01f) return 86;
   std::function<juce::ComboBox*(juce::Component*)> findPoint=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* combo=dynamic_cast<juce::ComboBox*>(node)) if(combo->getNumItems()==12 && combo->getItemText(0)=="Point 1") return combo;
    for(auto* child:node->getChildren()) if(auto* found=findPoint(child)) return found;
    return nullptr;
   };
   auto* point=findPoint(editor.get()); if(!point) return 87;
   const auto pointDeadline=juce::Time::getMillisecondCounter()+1000;
   while(point->getItemText(3)!="Point 4 (off)" && static_cast<juce::int32>(pointDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
   if(point->getItemText(3)!="Point 4 (off)")return 175;
   point->setSelectedId(4,juce::sendNotificationSync);
   {auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=snapshotStream("ui-inactive-map.png");if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream))return 177;}
   tools->setSelectedId(14,juce::sendNotificationSync);
   for(int i=1;i<=3;++i) if(std::abs(p.parameters().getRawParameterValue("bandEq"+juce::String(i))->load()+9)>0.11f) return 88;
   set(p,"bands",6);
   const auto activeDeadline=juce::Time::getMillisecondCounter()+1000;
   while(point->getItemText(3)!="Point 4" && static_cast<juce::int32>(activeDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
   if(point->getItemText(3)!="Point 4" || point->getSelectedId()!=4)return 176;
   point->setSelectedId(1,juce::sendNotificationSync);
   curve->setSelectedId(4,juce::sendNotificationSync);
   auto eqImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto eqStream=snapshotStream("ui-band-gain.png");
   if(!eqStream) return 33;
   eqStream->setPosition(0); eqStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(eqImage,*eqStream)) return 34;
   set(p,"sourceMode",1); set(p,"sourceBank",1); set(p,"sourceWave",0);
   juce::Thread::sleep(40); juce::Timer::callPendingTimersSynchronously();
   std::function<juce::ComboBox*(juce::Component*)> findWarmWave=[&](juce::Component* node)->juce::ComboBox* {
    if(auto* combo=dynamic_cast<juce::ComboBox*>(node)) if(combo->getNumItems()==4 && combo->getItemText(0)=="Triangle" && combo->getItemText(3)=="Organ") return combo;
    for(auto* child:node->getChildren()) if(auto* found=findWarmWave(child)) return found;
    return nullptr;
   };
   juce::ComboBox* warmWave=nullptr;const auto waveDeadline=juce::Time::getMillisecondCounter()+1000;
   while(static_cast<juce::int32>(waveDeadline-juce::Time::getMillisecondCounter())>0){warmWave=findWarmWave(editor.get());if(warmWave && warmWave->getText()=="Triangle")break;juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
   if(!warmWave || warmWave->getText()!="Triangle") {std::cerr<<"Warm bank waveform labels missing or stale\n";return 65;}
   std::function<juce::TextButton*(juce::Component*)> findSetup=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="CARRIER") return button;
    for(auto* child:node->getChildren()) if(auto* found=findSetup(child)) return found;
    return nullptr;
   };
   auto* setup=findSetup(editor.get()); if(!setup) return 70;
   setup->setToggleState(true,juce::dontSendNotification); setup->onClick();
   std::function<int(juce::Component*)> countCarrierLabels=[&](juce::Component* node)->int {
    int count=0;
    if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && (label->getText()=="OCTAVE" || label->getText()=="FINE (cents)" || label->getText()=="GAIN (dB)" || label->getText()=="HP (Hz)" || label->getText()=="LP (Hz)" || label->getText()=="PHASE (deg)")) ++count;
    for(auto* child:node->getChildren()) count+=countCarrierLabels(child); return count;
   };
   if(countCarrierLabels(editor.get())!=6) return 71;
   auto setupImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto setupStream=snapshotStream("ui-carrier-settings.png");
   if(!setupStream) return 72; setupStream->setPosition(0); setupStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(setupImage,*setupStream)) return 73;
   std::function<juce::TextButton*(juce::Component*)> findTexture=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="TEXTURE") return button;
    for(auto* child:node->getChildren()) if(auto* found=findTexture(child)) return found; return nullptr;
   };
   auto* texture=findTexture(editor.get()); if(!texture || !texture->isVisible()) return 76;
   texture->setToggleState(true,juce::dontSendNotification); texture->onClick();
   std::function<int(juce::Component*)> countTextureLabels=[&](juce::Component* node)->int {
    int count=0; if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && (label->getText()=="UNISON" || label->getText()=="DETUNE (ct)" || label->getText()=="BLEND" || label->getText()=="SPREAD" || label->getText()=="SUB LEVEL" || label->getText()=="SUB OCTAVE")) ++count;
    for(auto* child:node->getChildren()) count+=countTextureLabels(child); return count;
   };
   if(countTextureLabels(editor.get())!=6) return 77;
   auto textureImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto textureStream=snapshotStream("ui-carrier-texture.png");
   if(!textureStream) return 78; textureStream->setPosition(0); textureStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(textureImage,*textureStream)) return 79;
   texture->setToggleState(false,juce::dontSendNotification); texture->onClick();
   std::function<juce::TextButton*(juce::Component*)> findEnvelope=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="ENV") return button;
    for(auto* child:node->getChildren()) if(auto* found=findEnvelope(child)) return found; return nullptr;
   };
   auto* envelopeButton=findEnvelope(editor.get()); if(!envelopeButton || !envelopeButton->isVisible()) return 82;
   set(p,"sourceMode",2); juce::Thread::sleep(40); juce::Timer::callPendingTimersSynchronously();
   envelopeButton->setToggleState(true,juce::dontSendNotification); envelopeButton->onClick();
   std::function<int(juce::Component*)> countEnvelopeLabels=[&](juce::Component* node)->int {
    int count=0; if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && label->getY()>=628 && (label->getText()=="ATTACK (ms)" || label->getText()=="DECAY (ms)" || label->getText()=="SUSTAIN" || label->getText()=="RELEASE (ms)" || label->getText()=="VELOCITY" || label->getText()=="BEND (st)")) ++count;
    for(auto* child:node->getChildren()) count+=countEnvelopeLabels(child); return count;
   };
   if(countEnvelopeLabels(editor.get())!=6) return 83;
   auto envelopeImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto envelopeStream=snapshotStream("ui-midi-envelope.png");
   if(!envelopeStream) return 84; envelopeStream->setPosition(0); envelopeStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(envelopeImage,*envelopeStream)) return 85;
   std::function<juce::TextButton*(juce::Component*)> findMidiMap=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="MIDI MAP") return button;
    for(auto* child:node->getChildren()) if(auto* found=findMidiMap(child)) return found; return nullptr;
   };
   auto* midiMap=findMidiMap(editor.get()); if(!midiMap || !midiMap->isVisible()) return 91;
   midiMap->setToggleState(true,juce::dontSendNotification); midiMap->onClick();
   std::function<int(juce::Component*)> countMapLabels=[&](juce::Component* node)->int {
    int count=0; if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && label->getY()>=628 && (label->getText()=="SUSTAIN CC64" || label->getText()=="SOSTENUTO CC66" || label->getText()=="SOFT CC67" || label->getText()=="WHEEL > UNI" || label->getText()=="PRESSURE" || label->getText()=="BEND SLEW ms")) ++count;
    for(auto* child:node->getChildren()) count+=countMapLabels(child); return count;
   };
   if(countMapLabels(editor.get())!=6 || envelopeButton->getToggleState()) return 92;
   auto midiMapImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto midiMapStream=snapshotStream("ui-midi-map.png");
   if(!midiMapStream) return 93; midiMapStream->setPosition(0); midiMapStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(midiMapImage,*midiMapStream)) return 94;
   std::function<juce::TextButton*(juce::Component*)> findMix=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="CONTOUR / MIX") return button;
    for(auto* child:node->getChildren()) if(auto* found=findMix(child)) return found; return nullptr;
   };
   auto* mix=findMix(editor.get()); if(!mix || !mix->isVisible()) return 97;
   mix->setToggleState(true,juce::dontSendNotification); mix->onClick();
   std::function<int(juce::Component*)> countMixLabels=[&](juce::Component* node)->int {
    int count=0; if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && label->getY()>=628 && (label->getText()=="CARRIER PASS" || label->getText()=="PASS LP (Hz)" || label->getText()=="MOD CONTOUR" || label->getText()=="MOD DEPTH" || label->getText()=="NOISE CONTOUR" || label->getText()=="NOISE HP (Hz)" || label->getText()=="NOISE RATE")) ++count;
    for(auto* child:node->getChildren()) count+=countMixLabels(child); return count;
   };
   if(countMixLabels(editor.get())!=7) return 98;
   auto mixImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto mixStream=snapshotStream("ui-contour-mix.png");
   if(!mixStream) return 99; mixStream->setPosition(0); mixStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(mixImage,*mixStream)) return 100;
   std::function<juce::TextButton*(juce::Component*)> findShape=[&](juce::Component* node)->juce::TextButton* {if(auto* button=dynamic_cast<juce::TextButton*>(node))if(button->getButtonText()=="SHAPE")return button;for(auto* child:node->getChildren())if(auto* found=findShape(child))return found;return nullptr;};
   auto* shape=findShape(editor.get());if(!shape || !shape->isVisible())return 138;shape->setToggleState(true,juce::dontSendNotification);shape->onClick();
   std::function<int(juce::Component*)> countShape=[&](juce::Component* node)->int {int count=0;if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && (label->getText()=="DRIVE" || label->getText()=="FOLD" || label->getText()=="BITCRUSH" || label->getText()=="DOWNSAMPLE" || label->getText()=="RING MIX" || label->getText()=="RING Hz" || label->getText()=="CARR GRID st"))++count;for(auto* child:node->getChildren())count+=countShape(child);return count;};
   if(countShape(editor.get())!=7 || mix->getToggleState())return 139;
   auto shapeImage=editor->createComponentSnapshot(editor->getLocalBounds());auto shapeStream=snapshotStream("ui-shape.png");if(!shapeStream)return 140;shapeStream->setPosition(0);shapeStream->truncate();if(!juce::PNGImageFormat().writeImageToStream(shapeImage,*shapeStream))return 141;
   set(p,"synthesisShift",12);set(p,"soloFrequency",800);auto shiftedImage=editor->createComponentSnapshot(editor->getLocalBounds());auto shiftedStream=snapshotStream("ui-shifted-grid.png");if(!shiftedStream)return 163;shiftedStream->setPosition(0);shiftedStream->truncate();if(!juce::PNGImageFormat().writeImageToStream(shiftedImage,*shiftedStream))return 164;set(p,"synthesisShift",0);set(p,"soloFrequency",0);
   shape->setToggleState(false,juce::dontSendNotification);shape->onClick();
   std::function<juce::TextButton*(juce::Component*)> findAnalysis=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="ANALYSIS") return button;
    for(auto* child:node->getChildren()) if(auto* found=findAnalysis(child)) return found; return nullptr;
   };
   auto* analysisButton=findAnalysis(editor.get()); if(!analysisButton) return 112;
   analysisButton->setToggleState(true,juce::dontSendNotification); analysisButton->onClick();
   std::function<int(juce::Component*)> countAnalysis=[&](juce::Component* node)->int {
    int count=0; if(auto* label=dynamic_cast<juce::Label*>(node)) if(label->isVisible() && (label->getText()=="ANALYSIS dB" || label->getText()=="ANALYSIS HP" || label->getText()=="ANALYSIS LP" || label->getText()=="ANALYSIS DRIVE" || label->getText()=="TRANSIENT" || label->getText()=="WET WIDTH" || label->getText()=="ENV LINK" || label->getText()=="MONITOR")) ++count;
    for(auto* child:node->getChildren()) count+=countAnalysis(child); return count;
   };
   if(countAnalysis(editor.get())!=8) return 113;
   auto analysisImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto analysisStream=snapshotStream("ui-analysis.png");
   if(!analysisStream) return 114; analysisStream->setPosition(0); analysisStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(analysisImage,*analysisStream)) return 114;
   set(p,"monitorMode",2);
   auto monitorImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto monitorStream=snapshotStream("ui-monitor.png");
   if(!monitorStream) return 118; monitorStream->setPosition(0); monitorStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(monitorImage,*monitorStream)) return 119;
   set(p,"monitorMode",0);
   std::function<juce::TextButton*(juce::Component*)> findDetail=[&](juce::Component* node)->juce::TextButton* {
    if(auto* button=dynamic_cast<juce::TextButton*>(node)) if(button->getButtonText()=="DETAIL") return button;
    for(auto* child:node->getChildren()) if(auto* found=findDetail(child)) return found; return nullptr;
   };
   auto* detail=findDetail(editor.get()); if(!detail || !detail->isVisible()) return 120;
   detail->setToggleState(true,juce::dontSendNotification);detail->onClick();
   std::function<int(juce::Component*)> countDetail=[&](juce::Component* node)->int {
    int count=0;if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && (label->getText()=="TRANSIENT" || label->getText()=="UNVOICED" || label->getText()=="UNVOICED HP" || label->getText()=="UV THRESHOLD" || label->getText()=="TRANSIENT HP" || label->getText()=="TRANSIENT ms" || label->getText()=="TRANSIENT SENS" || label->getText()=="SIDE ROLE" || label->getText()=="BAND SOLO"))++count;
    for(auto* child:node->getChildren())count+=countDetail(child);return count;
   };
   if(countDetail(editor.get())!=9) return 121;
   std::function<juce::Label*(juce::Component*)> findTransientSense=[&](juce::Component* node)->juce::Label* {if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()=="TRANSIENT SENS")return label;for(auto* child:node->getChildren())if(auto* found=findTransientSense(child))return found;return nullptr;};
   auto* transientSense=findTransientSense(editor.get());if(!transientSense || !transientSense->getTooltip().contains("peaks"))return 202;
   std::function<juce::Label*(juce::Component*)> findTransientLabel=[&](juce::Component* node)->juce::Label* {if(auto* label=dynamic_cast<juce::Label*>(node))if(label->isVisible() && label->getText()=="TRANSIENT")return label;for(auto* child:node->getChildren())if(auto* found=findTransientLabel(child))return found;return nullptr;};
   auto* transientLabel=findTransientLabel(editor.get());if(!transientLabel)return 203;
   std::function<juce::Slider*(juce::Component*)> findTransientSlider=[&](juce::Component* node)->juce::Slider* {if(auto* slider=dynamic_cast<juce::Slider*>(node))if(slider->isVisible() && slider->getY()==transientLabel->getY() && slider->getX()>transientLabel->getX())return slider;for(auto* child:node->getChildren())if(auto* found=findTransientSlider(child))return found;return nullptr;};
   auto* transientSlider=findTransientSlider(editor.get());if(!transientSlider)return 204;transientSlider->setValue(0.6,juce::sendNotificationSync);
   if(std::abs(p.parameters().getRawParameterValue("transientMix")->load()-0.6f)>0.01f)return 205;
   detail->setToggleState(false,juce::dontSendNotification);detail->onClick();if(!transientSlider->isVisible() || std::abs(transientSlider->getValue()-0.6)>0.01)return 206;
   detail->setToggleState(true,juce::dontSendNotification);detail->onClick();set(p,"transientMix",0);
   auto detailImage=editor->createComponentSnapshot(editor->getLocalBounds());auto detailStream=snapshotStream("ui-detail.png");
   if(!detailStream) return 122;detailStream->setPosition(0);detailStream->truncate();if(!juce::PNGImageFormat().writeImageToStream(detailImage,*detailStream)) return 123;
   set(p,"soloFrequency",440);auto soloImage=editor->createComponentSnapshot(editor->getLocalBounds());auto soloStream=snapshotStream("ui-solo.png");
   if(!soloStream) return 136;soloStream->setPosition(0);soloStream->truncate();if(!juce::PNGImageFormat().writeImageToStream(soloImage,*soloStream)) return 137;set(p,"soloFrequency",0);
   detail->setToggleState(false,juce::dontSendNotification);detail->onClick();
   analysisButton->setToggleState(false,juce::dontSendNotification); analysisButton->onClick();
   mix->setToggleState(false,juce::dontSendNotification); mix->onClick();
   midiMap->setToggleState(false,juce::dontSendNotification); midiMap->onClick();
   envelopeButton->setToggleState(false,juce::dontSendNotification); envelopeButton->onClick();
   set(p,"sourceMode",1); juce::Thread::sleep(40); juce::Timer::callPendingTimersSynchronously();
   setup->setToggleState(false,juce::dontSendNotification); setup->onClick();
   auto warmImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto warmStream=snapshotStream("ui-warm-bank.png");
   if(!warmStream) return 66; warmStream->setPosition(0); warmStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(warmImage,*warmStream)) return 67;
   set(p,"sourceMode",4); set(p,"sourceBank",0);
   curve->setSelectedId(11,juce::sendNotificationSync);
   auto shiftImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto shiftStream=snapshotStream("ui-mod-shift.png");
   if(!shiftStream) return 56; shiftStream->setPosition(0); shiftStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(shiftImage,*shiftStream)) return 57;
   curve->setSelectedId(7,juce::sendNotificationSync);
   auto attackImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto attackStream=snapshotStream("ui-attack-scale.png");
   if(!attackStream) return 52; attackStream->setPosition(0); attackStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(attackImage,*attackStream)) return 53;
   curve->setSelectedId(6,juce::sendNotificationSync);
   auto balanceImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto balanceStream=snapshotStream("ui-balance.png");
   if(!balanceStream) return 48; balanceStream->setPosition(0); balanceStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(balanceImage,*balanceStream)) return 49;
   curve->setSelectedId(5,juce::sendNotificationSync); set(p,"gateDb",-45); set(p,"bandGate1",-6); set(p,"bandGate6",6);
   auto gateImage=editor->createComponentSnapshot(editor->getLocalBounds());
   auto gateStream=snapshotStream("ui-gate-offset.png");
   if(!gateStream) return 41;
   gateStream->setPosition(0); gateStream->truncate();
   if(!juce::PNGImageFormat().writeImageToStream(gateImage,*gateStream)) return 42;
  }
  set(p,"sourceMode",1); set(p,"envelopeMode",1); set(p,"formant",6); set(p,"carrierNoise",0.2f); set(p,"filterOrder",0);
  set(p,"modPass",0.25f); set(p,"modHighpass",3200); set(p,"analysisWidth",1.7f);
  set(p,"carrierPass",0.3f); set(p,"carrierPassLP",3000); set(p,"passContour",1); set(p,"passContourDepth",0.6f); set(p,"noiseContour",2); set(p,"noiseCutoff",4000);
  set(p,"sustainPedal",1); set(p,"sostenutoPedal",1); set(p,"softDepth",0.4f); set(p,"wheelToUnison",0.7f); set(p,"pressureDepth",0.8f); set(p,"bendSlew",75);
  set(p,"voiceAttack",20); set(p,"voiceDecay",300); set(p,"voiceSustain",0.4f); set(p,"voiceRelease",500); set(p,"velocitySensitivity",0.5f); set(p,"bendRange",12);
  set(p,"carrierUnison",1); set(p,"carrierDetune",30); set(p,"carrierBlend",0.8f); set(p,"carrierSpread",1); set(p,"carrierSub",0.7f); set(p,"carrierSubOct",1);
  set(p,"carrierOctave",1); set(p,"carrierFine",50); set(p,"carrierGain",-6); set(p,"carrierHP",500); set(p,"carrierLP",3000); set(p,"carrierPhase",90);
  set(p,"sourceBank",2);
  set(p,"bandWidth1",2); set(p,"bandShift1",6); set(p,"bandSaturation1",0.5f);
  set(p,"bandAttack1",2); set(p,"bandRelease1",3); set(p,"bandHold1",4); set(p,"bandBalance1",-0.5f); set(p,"gateDb",-45); set(p,"bandGate1",-6); set(p,"bandEq1",-12); set(p,"vocFreeze",1);
  set(p,"analysisGain",6); set(p,"analysisHP",800); set(p,"analysisLP",6000); set(p,"analysisDrive",0.3f); set(p,"transientMix",0.4f); set(p,"wetWidth",1.5f); set(p,"envelopeLink",0.75f);
  set(p,"transientCutoff",3000);set(p,"transientRelease",200);set(p,"transientSensitivity",8);set(p,"unvoicedMix",0.6f);set(p,"unvoicedCutoff",5000);set(p,"unvoicedThreshold",0.7f);
  set(p,"sidechainRole",1);
  set(p,"carrierDrive",0.4f);set(p,"carrierFold",0.3f);set(p,"carrierCrush",0.2f);set(p,"carrierRate",0.5f);set(p,"carrierRing",0.6f);set(p,"carrierRingHz",700);
  set(p,"synthesisShift",6);
  set(p,"stabilizeRange",2);set(p,"stabilizeTime",2);
  set(p,"outputClip",0.6f);set(p,"clipCeiling",-6);
  set(p,"clipQuality",1);set(p,"directDynamics",0.75f);set(p,"lowPolarity",1);set(p,"lowAuto",1);set(p,"directGuard",0.65f);set(p,"directSmooth",0.8f);
  juce::MemoryBlock state; p.getStateInformation(state);
  WaveEmberProcessor restored; restored.setStateInformation(state.getData(),int(state.getSize()));
  if(restored.parameters().getRawParameterValue("clipQuality")->load()!=1)return 173;
  if(std::abs(restored.parameters().getRawParameterValue("directDynamics")->load()-0.75f)>0.01f || restored.parameters().getRawParameterValue("lowPolarity")->load()!=1)return 208;
  if(restored.parameters().getRawParameterValue("lowAuto")->load()!=1)return 218;
  if(std::abs(restored.parameters().getRawParameterValue("directGuard")->load()-0.65f)>0.01f)return 230;
  if(std::abs(restored.parameters().getRawParameterValue("directSmooth")->load()-0.8f)>0.01f)return 238;
  if(std::abs(restored.parameters().getRawParameterValue("outputClip")->load()-0.6f)>0.01f || std::abs(restored.parameters().getRawParameterValue("clipCeiling")->load()+6)>0.01f)return 171;
  if(restored.parameters().getRawParameterValue("stabilizeRange")->load()!=2 || restored.parameters().getRawParameterValue("stabilizeTime")->load()!=2)return 169;
  if(std::abs(restored.parameters().getRawParameterValue("synthesisShift")->load()-6)>0.01f)return 161;
  if(std::abs(restored.parameters().getRawParameterValue("carrierDrive")->load()-0.4f)>0.01f || std::abs(restored.parameters().getRawParameterValue("carrierFold")->load()-0.3f)>0.01f || std::abs(restored.parameters().getRawParameterValue("carrierCrush")->load()-0.2f)>0.01f || std::abs(restored.parameters().getRawParameterValue("carrierRate")->load()-0.5f)>0.01f || std::abs(restored.parameters().getRawParameterValue("carrierRing")->load()-0.6f)>0.01f || restored.parameters().getRawParameterValue("carrierRingHz")->load()!=700) return 142;
  if(restored.parameters().getRawParameterValue("sidechainRole")->load()!=1) return 133;
  if(restored.parameters().getRawParameterValue("transientCutoff")->load()!=3000 || restored.parameters().getRawParameterValue("transientRelease")->load()!=200 || std::abs(restored.parameters().getRawParameterValue("transientSensitivity")->load()-8)>0.01f || std::abs(restored.parameters().getRawParameterValue("unvoicedMix")->load()-0.6f)>0.01f || restored.parameters().getRawParameterValue("unvoicedCutoff")->load()!=5000 || std::abs(restored.parameters().getRawParameterValue("unvoicedThreshold")->load()-0.7f)>0.01f) return 124;
  if(std::abs(restored.parameters().getRawParameterValue("envelopeLink")->load()-0.75f)>0.001f) return 115;
  if(restored.parameters().getRawParameterValue("analysisGain")->load()!=6 || restored.parameters().getRawParameterValue("analysisHP")->load()!=800 || restored.parameters().getRawParameterValue("analysisLP")->load()!=6000 || std::abs(restored.parameters().getRawParameterValue("analysisDrive")->load()-0.3f)>0.01f || std::abs(restored.parameters().getRawParameterValue("transientMix")->load()-0.4f)>0.01f || std::abs(restored.parameters().getRawParameterValue("wetWidth")->load()-1.5f)>0.01f) return 110;
  if(std::abs(restored.parameters().getRawParameterValue("sourceMode")->load()-1)>0.01f) return 4;
  if(restored.parameters().getRawParameterValue("vocFreeze")->load()!=1.0f) return 13;
  if(restored.parameters().getRawParameterValue("envelopeMode")->load()!=1.0f ||
     restored.parameters().getRawParameterValue("formant")->load()!=6.0f ||
     std::abs(restored.parameters().getRawParameterValue("carrierNoise")->load()-0.2f)>0.001f) return 16;
  if(std::abs(restored.parameters().getRawParameterValue("modPass")->load()-0.25f)>0.001f ||
     std::abs(restored.parameters().getRawParameterValue("modHighpass")->load()-3200)>1 ||
     std::abs(restored.parameters().getRawParameterValue("analysisWidth")->load()-1.7f)>0.001f) return 26;
  if(std::abs(restored.parameters().getRawParameterValue("carrierPass")->load()-0.3f)>0.01f || restored.parameters().getRawParameterValue("carrierPassLP")->load()!=3000 || restored.parameters().getRawParameterValue("passContour")->load()!=1 || std::abs(restored.parameters().getRawParameterValue("passContourDepth")->load()-0.6f)>0.01f || restored.parameters().getRawParameterValue("noiseContour")->load()!=2 || restored.parameters().getRawParameterValue("noiseCutoff")->load()!=4000) return 95;
  if(restored.parameters().getRawParameterValue("sustainPedal")->load()!=1 || restored.parameters().getRawParameterValue("sostenutoPedal")->load()!=1 || std::abs(restored.parameters().getRawParameterValue("softDepth")->load()-0.4f)>0.01f || std::abs(restored.parameters().getRawParameterValue("wheelToUnison")->load()-0.7f)>0.01f || std::abs(restored.parameters().getRawParameterValue("pressureDepth")->load()-0.8f)>0.01f || std::abs(restored.parameters().getRawParameterValue("bendSlew")->load()-75)>0.11f) return 87;
  if(std::abs(restored.parameters().getRawParameterValue("voiceAttack")->load()-20)>0.11f || std::abs(restored.parameters().getRawParameterValue("voiceDecay")->load()-300)>0.11f || std::abs(restored.parameters().getRawParameterValue("voiceSustain")->load()-0.4f)>0.01f || std::abs(restored.parameters().getRawParameterValue("voiceRelease")->load()-500)>0.11f || std::abs(restored.parameters().getRawParameterValue("velocitySensitivity")->load()-0.5f)>0.01f || restored.parameters().getRawParameterValue("bendRange")->load()!=12) return 80;
  if(restored.parameters().getRawParameterValue("carrierUnison")->load()!=1 || restored.parameters().getRawParameterValue("carrierDetune")->load()!=30 || std::abs(restored.parameters().getRawParameterValue("carrierBlend")->load()-0.8f)>0.01f || restored.parameters().getRawParameterValue("carrierSpread")->load()!=1 || std::abs(restored.parameters().getRawParameterValue("carrierSub")->load()-0.7f)>0.01f || restored.parameters().getRawParameterValue("carrierSubOct")->load()!=1) return 74;
  if(restored.parameters().getRawParameterValue("carrierOctave")->load()!=1 || restored.parameters().getRawParameterValue("carrierFine")->load()!=50 || restored.parameters().getRawParameterValue("carrierGain")->load()!=-6 || restored.parameters().getRawParameterValue("carrierHP")->load()!=500 || restored.parameters().getRawParameterValue("carrierLP")->load()!=3000 || restored.parameters().getRawParameterValue("carrierPhase")->load()!=90) return 68;
  if(restored.parameters().getRawParameterValue("sourceBank")->load()!=2) return 63;
  if(restored.parameters().getRawParameterValue("bandWidth1")->load()!=2 || restored.parameters().getRawParameterValue("bandShift1")->load()!=6 || std::abs(restored.parameters().getRawParameterValue("bandSaturation1")->load()-0.5f)>0.01f) return 54;
  if(restored.parameters().getRawParameterValue("bandAttack1")->load()!=2 || restored.parameters().getRawParameterValue("bandRelease1")->load()!=3 || restored.parameters().getRawParameterValue("bandHold1")->load()!=4) return 50;
  if(std::abs(restored.parameters().getRawParameterValue("bandBalance1")->load()+0.5f)>0.01f) return 43;
  if(std::abs(restored.parameters().getRawParameterValue("bandGate1")->load()+6)>0.01f) return 39;
  if(std::abs(restored.parameters().getRawParameterValue("gateDb")->load()+45)>0.01f) return 37;
  if(std::abs(restored.parameters().getRawParameterValue("bandEq1")->load()+12)>0.01f) return 30;
  auto prior=p.parameters().copyState(); prior.setProperty("schemaVersion",1,nullptr);
  for(const auto* id : {"analysisGain","analysisHP","analysisLP","analysisDrive","transientMix","wetWidth"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","envelopeLink"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","monitorMode"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","sidechainRole"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","soloFrequency"),nullptr);
  for(const auto* id : {"carrierDrive","carrierFold","carrierCrush","carrierRate","carrierRing","carrierRingHz"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","synthesisShift"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","stabilizeRange"),nullptr);prior.removeChild(prior.getChildWithProperty("id","stabilizeTime"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","outputClip"),nullptr);prior.removeChild(prior.getChildWithProperty("id","clipCeiling"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","clipQuality"),nullptr);
  for(const auto* id : {"transientCutoff","transientRelease","transientSensitivity","unvoicedMix","unvoicedCutoff","unvoicedThreshold"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  for(const auto* id : {"carrierPass","carrierPassLP","passContour","passContourDepth","noiseContour","noiseCutoff"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  for(const auto* id : {"sustainPedal","sostenutoPedal","softDepth","wheelToUnison","pressureDepth","bendSlew"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  for(const auto* id : {"voiceAttack","voiceDecay","voiceSustain","voiceRelease","velocitySensitivity","bendRange"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  for(const auto* id : {"carrierUnison","carrierDetune","carrierBlend","carrierSpread","carrierSub","carrierSubOct"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  for(const auto* id : {"carrierOctave","carrierFine","carrierGain","carrierHP","carrierLP","carrierPhase"}) prior.removeChild(prior.getChildWithProperty("id",id),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","sourceBank"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","noiseRateComp"),nullptr);
  prior.removeChild(prior.getChildWithProperty("id","gateDb"),nullptr);
  for(int i=1;i<=12;++i) for(const auto* name : {"bandWidth","bandShift","bandSaturation"}) prior.removeChild(prior.getChildWithProperty("id",juce::String(name)+juce::String(i)),nullptr);
  for(int i=1;i<=12;++i) for(const auto* name : {"bandAttack","bandRelease","bandHold"}) prior.removeChild(prior.getChildWithProperty("id",juce::String(name)+juce::String(i)),nullptr);
  for(int i=1;i<=12;++i) prior.removeChild(prior.getChildWithProperty("id","bandBalance"+juce::String(i)),nullptr);
  for(int i=1;i<=12;++i) prior.removeChild(prior.getChildWithProperty("id","bandGate"+juce::String(i)),nullptr);
  for(int i=1;i<=12;++i) prior.removeChild(prior.getChildWithProperty("id","bandEq"+juce::String(i)),nullptr);
  juce::MemoryBlock priorData; juce::AudioProcessor::copyXmlToBinary(*prior.createXml(),priorData);
  set(restored,"noiseRateComp",1);restored.setStateInformation(priorData.getData(),int(priorData.getSize()));
  if(restored.parameters().getRawParameterValue("noiseRateComp")->load()!=0){std::cerr<<"legacy state did not disable noise rate compensation\n";return 246;}
  if(restored.parameters().getRawParameterValue("envelopeLink")->load()!=0) return 116;
  if(restored.parameters().getRawParameterValue("monitorMode")->load()!=0) return 117;
  if(restored.parameters().getRawParameterValue("sidechainRole")->load()!=0) return 134;
  if(restored.parameters().getRawParameterValue("soloFrequency")->load()!=0) return 135;
  for(const auto* id : {"carrierDrive","carrierFold","carrierCrush","carrierRate","carrierRing","carrierRingHz"}) if(std::abs(restored.parameters().getRawParameterValue(id)->load()-(juce::String(id)=="carrierRingHz" ? 80.0f : 0.0f))>0.01f) return 143;
  if(std::abs(restored.parameters().getRawParameterValue("synthesisShift")->load())>0.001f)return 162;
  if(restored.parameters().getRawParameterValue("stabilizeRange")->load()!=0 || restored.parameters().getRawParameterValue("stabilizeTime")->load()!=1)return 170;
  if(restored.parameters().getRawParameterValue("outputClip")->load()!=0 || restored.parameters().getRawParameterValue("clipCeiling")->load()!=0)return 172;
  if(restored.parameters().getRawParameterValue("clipQuality")->load()!=0)return 174;
  if(std::abs(restored.parameters().getRawParameterValue("transientCutoff")->load()-2000)>0.01f || std::abs(restored.parameters().getRawParameterValue("transientRelease")->load()-80)>0.01f || std::abs(restored.parameters().getRawParameterValue("transientSensitivity")->load()-6)>0.001f || restored.parameters().getRawParameterValue("unvoicedMix")->load()!=0 || std::abs(restored.parameters().getRawParameterValue("unvoicedCutoff")->load()-4000)>0.01f || std::abs(restored.parameters().getRawParameterValue("unvoicedThreshold")->load()-0.5f)>0.001f) {
   for(const auto* id : {"transientCutoff","transientRelease","transientSensitivity","unvoicedMix","unvoicedCutoff","unvoicedThreshold"}) std::cerr<<id<<"="<<restored.parameters().getRawParameterValue(id)->load()<<"\n";
   return 125;
  }
  for(const auto* id : {"analysisGain","analysisHP","analysisLP","analysisDrive","transientMix","wetWidth"}) if(restored.parameters().getRawParameterValue(id)->load()!=(juce::String(id)=="wetWidth" ? 1.0f : 0.0f)) return 111;
  if(restored.parameters().getRawParameterValue("carrierPass")->load()!=0 || restored.parameters().getRawParameterValue("carrierPassLP")->load()!=0 || restored.parameters().getRawParameterValue("passContour")->load()!=0 || restored.parameters().getRawParameterValue("passContourDepth")->load()!=0 || restored.parameters().getRawParameterValue("noiseContour")->load()!=0 || restored.parameters().getRawParameterValue("noiseCutoff")->load()!=2500) return 96;
  if(restored.parameters().getRawParameterValue("sustainPedal")->load()!=0 || restored.parameters().getRawParameterValue("sostenutoPedal")->load()!=0 || restored.parameters().getRawParameterValue("softDepth")->load()!=0 || restored.parameters().getRawParameterValue("wheelToUnison")->load()!=0 || restored.parameters().getRawParameterValue("pressureDepth")->load()!=0 || restored.parameters().getRawParameterValue("bendSlew")->load()!=5) return 88;
  if(restored.parameters().getRawParameterValue("voiceAttack")->load()!=5 || restored.parameters().getRawParameterValue("voiceDecay")->load()!=100 || restored.parameters().getRawParameterValue("voiceSustain")->load()!=1 || restored.parameters().getRawParameterValue("voiceRelease")->load()!=15 || restored.parameters().getRawParameterValue("velocitySensitivity")->load()!=1 || restored.parameters().getRawParameterValue("bendRange")->load()!=0) return 81;
  if(restored.parameters().getRawParameterValue("carrierUnison")->load()!=0 || restored.parameters().getRawParameterValue("carrierDetune")->load()!=10 || restored.parameters().getRawParameterValue("carrierBlend")->load()!=0.5f || restored.parameters().getRawParameterValue("carrierSpread")->load()!=0.5f || restored.parameters().getRawParameterValue("carrierSub")->load()!=0 || restored.parameters().getRawParameterValue("carrierSubOct")->load()!=0) return 75;
  for(const auto* id : {"carrierOctave","carrierFine","carrierGain","carrierHP","carrierLP","carrierPhase"}) if(restored.parameters().getRawParameterValue(id)->load()!=0) return 69;
  if(restored.parameters().getRawParameterValue("sourceBank")->load()!=0) return 64;
  if(restored.parameters().getRawParameterValue("bandWidth1")->load()!=1 || restored.parameters().getRawParameterValue("bandShift1")->load()!=0 || restored.parameters().getRawParameterValue("bandSaturation1")->load()!=0) return 55;
  if(restored.parameters().getRawParameterValue("bandAttack1")->load()!=1 || restored.parameters().getRawParameterValue("bandRelease1")->load()!=1 || restored.parameters().getRawParameterValue("bandHold1")->load()!=1) return 51;
  if(restored.parameters().getRawParameterValue("bandBalance1")->load()!=0) return 44;
  if(restored.parameters().getRawParameterValue("bandGate1")->load()!=0) return 40;
  if(restored.parameters().getRawParameterValue("gateDb")->load()!=-90) return 38;
  if(restored.parameters().getRawParameterValue("bandEq1")->load()!=0) return 31;
  // Re-loading 0.6 data into an edited instance must reset missing additions.
  auto previous=p.parameters().copyState(); previous.setProperty("schemaVersion",1,nullptr);
  for(const auto* id : {"modPass","modHighpass","analysisWidth"})
   previous.removeChild(previous.getChildWithProperty("id",id),nullptr);
  juce::MemoryBlock previousData;
  juce::AudioProcessor::copyXmlToBinary(*previous.createXml(),previousData);
  restored.setStateInformation(previousData.getData(),int(previousData.getSize()));
  if(restored.parameters().getRawParameterValue("modPass")->load()!=0 ||
     restored.parameters().getRawParameterValue("modHighpass")->load()!=4000 ||
     restored.parameters().getRawParameterValue("analysisWidth")->load()!=1) return 27;
  // A legacy 0.2.0 state has no schema property or the new processing parameters.
  auto old=p.parameters().copyState();
  old.removeProperty("schemaVersion",nullptr); old.removeProperty("legacyEngine",nullptr);
  for(int i=old.getNumChildren()-1;i>=0;--i) {
   auto child=old.getChild(i); auto id=child.getProperty("id").toString();
   if(id=="lowPreserve"||id=="lowCutoff"||id=="directSmooth"||id=="directGuard"||id=="lowAuto"||id=="directDynamics"||id=="lowPolarity"||id=="envelopeMode"||id=="formant"||id=="carrierNoise"||id=="filterOrder"||id=="vocFreeze"||id=="stabilize"||id=="sourceMode"||id=="output"||id=="color"||id=="evolveStyle")
    old.removeChild(i,nullptr);
  }
  juce::MemoryBlock oldState; auto xml=old.createXml();
  juce::AudioProcessor::copyXmlToBinary(*xml,oldState);
  restored.setStateInformation(oldState.getData(),int(oldState.getSize()));
  if(!restored.lowKeepAppliesToSource(1))return 248;
  if(restored.parameters().getRawParameterValue("vocFreeze")->load()!=0.0f) return 14;
  if(restored.parameters().getRawParameterValue("directDynamics")->load()!=0 || restored.parameters().getRawParameterValue("lowPolarity")->load()!=0)return 209;
  if(restored.parameters().getRawParameterValue("lowAuto")->load()!=0)return 219;
  if(restored.parameters().getRawParameterValue("lowPreserve")->load()!=0 || restored.parameters().getRawParameterValue("lowCutoff")->load()!=120)return 245;
  if(restored.parameters().getRawParameterValue("directGuard")->load()!=0)return 231;
  if(restored.parameters().getRawParameterValue("directSmooth")->load()!=0)return 239;
  for(const auto* id:{"envelopeMode","formant","carrierNoise","filterOrder"})
   if(restored.parameters().getRawParameterValue(id)->load()!=0.0f) return 17;
  if(restored.parameters().getRawParameterValue("sourceMode")->load()!=0.0f
     || restored.parameters().getRawParameterValue("stabilize")->load()!=0.0f) return 5;
 }
 {
  const auto render=[](int blockSize,int source=1,int sideRole=-1) {
   WaveEmberProcessor processor;
   if(sideRole>=0) {auto layout=processor.getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());if(!processor.setBusesLayout(layout))std::abort();set(processor,"sidechainRole",float(sideRole));}
   set(processor,"sourceMode",float(source));
   set(processor,"depth",1); set(processor,"motion",1); set(processor,"rate",1); set(processor,"envelopeLink",0.8f); set(processor,"wetWidth",1.2f);
   processor.setRateAndBufferSizeDetails(48000,blockSize);
   processor.prepareToPlay(48000,blockSize);
   std::vector<float> output;
   for(int start=0;start<12000;start+=blockSize) {
    const int n=std::min(blockSize,12000-start);
    juce::AudioBuffer<float> audio(sideRole>=0 ? 4 : 2,n);
    for(int i=0;i<n;++i) for(int ch=0;ch<2;++ch) audio.setSample(ch,i,0.2f*std::sin(float(start+i)*(ch==0 ? 0.08f : 0.055f)));
    if(sideRole>=0)for(int i=0;i<n;++i)for(int ch=2;ch<4;++ch)audio.setSample(ch,i,0.15f*std::sin(float(start+i)*(ch==2 ? 0.03f : 0.045f)));
    juce::MidiBuffer midi;
    if(source==2 && start==0) midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
    if(source==2 && start<=5000 && start+n>5000) midi.addEvent(juce::MidiMessage::noteOff(1,60),5000-start);
    processor.processBlock(audio,midi);
    for(int i=0;i<n;++i) for(int ch=0;ch<2;++ch) output.push_back(audio.getSample(ch,i));
   }
   return output;
  };
  const auto directEvolution=render(64,0), missingSidechain=render(64,3);
  for(size_t i=0;i<directEvolution.size();++i)
   if(std::abs(directEvolution[i]-missingSidechain[i])>1.0e-6f) {std::cerr<<"disabled sidechain bypasses evolution fallback\n";return 21;}
  for(int source : {0,1,2,4}) {
   const auto reference=render(64,source), alternate=render(127,source);float error=0;
   for(size_t i=0;i<reference.size();++i) error=std::max(error,std::abs(reference[i]-alternate[i]));
   std::cout<<"Block-size difference for source "<<source<<" = "<<error<<"\n";
   if(error>1.0e-6f) {std::cerr<<"block size changes the vocoder output\n";return 15;}
  }
  for(int role : {0,1}) {
   const auto reference=render(64,3,role), alternate=render(127,3,role);float error=0;
   for(size_t i=0;i<reference.size();++i) error=std::max(error,std::abs(reference[i]-alternate[i]));
   std::cout<<"Block-size difference for sidechain role "<<role<<" = "<<error<<"\n";
   if(error>1.0e-6f) {std::cerr<<"block size changes sidechain output\n";return 15;}
  }
 }
 {
  const auto switched=[](int blockSize,int initialSource,double rate,float mix) {
   WaveEmberProcessor p;set(p,"sourceMode",float(initialSource));set(p,"depth",0);set(p,"motion",0);set(p,"mix",mix);
   p.setRateAndBufferSizeDetails(rate,blockSize);p.prepareToPlay(rate,blockSize);
   std::vector<float> out;juce::MidiBuffer midi;
   for(int start=0;start<20480;start+=blockSize){if(start==4096 || start==12288)set(p,"sourceMode",4);if(start==8192)set(p,"sourceMode",float(initialSource));const int n=std::min(blockSize,20480-start);juce::AudioBuffer<float> audio(2,n);
    for(int i=0;i<n;++i){const float x=float(.2*std::sin(6.283185307179586*110*(start+i)/rate));audio.setSample(0,i,x);audio.setSample(1,i,x);}p.processBlock(audio,midi);for(int i=0;i<n;++i)out.push_back(audio.getSample(0,i));}
   return out;
  };
  for(double rate : {44100.0,48000.0,96000.0}) for(int source : {0,1}) for(float mix : {.5f,.75f,1.0f}) {const auto a=switched(64,source,rate,mix);for(int size : {512,2048}){const auto b=switched(size,source,rate,mix);float maxError=0;for(size_t i=0;i<a.size();++i)maxError=std::max(maxError,std::abs(a[i]-b[i]));
   std::cout<<"Direct source switch "<<source<<" rate "<<rate<<" mix "<<mix<<" block "<<size<<" difference="<<maxError<<"\n";
   if(maxError>1e-4f){std::cerr<<"Direct source switch depends on audio block size\n";return 245;}}}
 }
 {
  // Offline synthetic vowel fixture, not a recording or listening acceptance test.
  constexpr int length=144000, block=128;
  juce::AudioBuffer<float> original(1,length), result(1,length);
  const double formants[3][3]={{700,1100,2500},{500,1700,2500},{300,2300,3000}};
  for(int i=0;i<length;++i) {
   const int vowel=i/48000; const double time=double(i)/48000.0;
   double value=0;
   for(int harmonic=1;harmonic<=90;++harmonic) {
    const double hz=110.0*harmonic;
    double envelope=0.015;
    for(int band=0;band<3;++band) envelope+=std::exp(-0.5*std::pow((hz-formants[vowel][band])/(90.0+band*70.0),2));
    value+=envelope*std::sin(6.283185307179586*hz*time)/std::sqrt(double(harmonic));
   }
   const double gate=std::min(1.0,std::min(std::fmod(time,1.0)/0.04,(1.0-std::fmod(time,1.0))/0.08));
   original.setSample(0,i,float(value*0.12*gate));
  }
  WaveEmberProcessor demo;
  set(demo,"sourceMode",2); set(demo,"fusionBlend",1); set(demo,"envelopeMode",1);
  set(demo,"carrierNoise",0.12f); set(demo,"depth",0.1f);
  demo.setRateAndBufferSizeDetails(48000,block); demo.prepareToPlay(48000,block);
  for(int start=0;start<length;start+=block) {
   int n=std::min(block,length-start); juce::AudioBuffer<float> audio(2,n);
   for(int ch=0;ch<2;++ch) audio.copyFrom(ch,0,original,0,start,n);
   juce::MidiBuffer midi;
   if(start==0) for(int note:{60,64,67}) midi.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(100)),0);
   demo.processBlock(audio,midi); result.copyFrom(0,start,audio,0,0,n);
  }
  auto directory=juce::File::getCurrentWorkingDirectory().getChildFile("demos");
  if(!directory.createDirectory()) return 18;
  const auto write=[&](const juce::String& name,juce::AudioBuffer<float>& buffer) {
   const float peak=buffer.getMagnitude(0,buffer.getNumSamples());
   if(peak>0) buffer.applyGain(0.7f/peak); // Level-match only the exported listening fixtures.
   std::unique_ptr<juce::OutputStream> stream=directory.getChildFile(name).createOutputStream();
   if(!stream) return false;
   stream->setPosition(0); if(auto* file=dynamic_cast<juce::FileOutputStream*>(stream.get())) file->truncate();
   auto writer=juce::WavAudioFormat().createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(48000).withNumChannels(1).withBitsPerSample(16));
   return writer && writer->writeFromAudioSampleBuffer(buffer,0,buffer.getNumSamples());
  };
  if(!write("synthetic-modulator.wav",original) || !write("internal-chord-vocoder.wav",result)) return 19;
 }
 std::cout<<"Processor integration tests passed\n";
}























































