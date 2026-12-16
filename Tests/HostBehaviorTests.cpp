#include "../Source/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

static void set(WaveEmberProcessor& p,const char* id,float value) {
 auto* param=p.parameters().getParameter(id); if(!param){std::cerr<<"Missing "<<id<<"\n";std::exit(1);}
 param->setValueNotifyingHost(param->convertTo0to1(value));
}
static void check(bool ok,const char* message){if(!ok){std::cerr<<"FAIL: "<<message<<"\n";std::exit(1);}}
struct Host final : juce::AudioPlayHead {
 PositionInfo position;
 juce::Optional<PositionInfo> getPosition() const override {return position;}
 void at(double beat,juce::int64 sample,bool playing,bool looping=false) {
  position.setBpm(120.0);position.setPpqPosition(beat);position.setTimeInSamples(sample);position.setIsPlaying(playing);position.setIsLooping(looping);
  if(looping)position.setLoopPoints(LoopPoints{0.0,1.0});else position.setLoopPoints({});
 }
};
static void incompleteLoopInformationTest() {
 for(double rate:{44100.0,48000.0,96000.0}) for(int scenario=0;scenario<5;++scenario) {
  auto p=std::make_unique<WaveEmberProcessor>();Host host;p->setPlayHead(&host);
  set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"voiceRelease",30);
  p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
  const bool ppq=scenario==1, bounds=scenario>=3, backward=scenario==1 || scenario==2 || scenario==3;
  const auto locate=[&](juce::int64 sample){host.at(double(sample)*2/rate,sample,true,true);if(!ppq)host.position.setPpqPosition({});if(!bounds)host.position.setLoopPoints({});};
  const int initial=int(rate*.5)-128;
  locate(initial);audio.clear();midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);p->processBlock(audio,midi);midi.clear();
  // Scenario 3 is a true half-second loop wrap with known boundaries;
  // scenario 4 is a forward seek despite missing PPQ and known boundaries.
  const int next=backward ? 0 : int(rate*2);
  for(int block=0;block<int(rate*.5/128)+1;++block){locate(next+block*128);audio.clear();p->processBlock(audio,midi);}
  const float peak=audio.getMagnitude(0,128);
  std::cout<<"Incomplete loop info "<<rate<<" scenario="<<scenario<<" peak="<<peak<<"\n";
  check(backward ? peak>.01f : peak<1e-5f,"incomplete loop info preserves wraps and releases forward seeks");
 }
}
static void playbackPastLoopEndTest() {
 for (double rate : {44100.0, 48000.0, 96000.0}) for (bool seek : {false, true}) {
  WaveEmberProcessor processor;
  Host host;
  processor.setPlayHead(&host);
  set(processor, "sourceMode", 2);
  set(processor, "sourceWave", 2);
  set(processor, "fusionBlend", 0);
  set(processor, "stabilize", 0);
  set(processor, "voiceRelease", 30);
  constexpr int blockSize = 128;
  processor.setRateAndBufferSizeDetails(rate, blockSize);
  processor.prepareToPlay(rate, blockSize);

  juce::AudioBuffer<float> audio(2, blockSize);
  juce::MidiBuffer midi;
  const int start = int(rate * .6);
  const auto render = [&](int sample) {
   host.at(sample * 2.0 / rate, sample, true, true);
   audio.clear();
   processor.processBlock(audio, midi);
   midi.clear();
  };
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
  render(start);
  check(audio.getMagnitude(0, blockSize) > .01f, "MIDI sounds before playback past the loop test");
  const int next = start + blockSize - (seek ? int(rate * .5) : 0);
  for (int offset = 0; offset < int(rate * .2); offset += blockSize)
   render(next + offset);
  const float peak = audio.getMagnitude(0, blockSize);
  std::cout << "Playback past loop end rate=" << rate << " seek=" << seek << " peak=" << peak << std::endl;
  check(seek ? peak < .002f : peak > .01f,
        seek ? "seek from beyond the loop releases MIDI" : "continuous playback past the loop retains MIDI");
 }
}
static void evenCoverageHostCountSwitchTest(){
 for(double rate:{44100.0,48000.0,96000.0}){
  auto p=std::make_unique<WaveEmberProcessor>();
  set(*p,"sourceMode",4);set(*p,"filterOrder",3);set(*p,"vocBands",24);
  set(*p,"stabilize",0);set(*p,"lowPreserve",0);set(*p,"directDynamics",0);set(*p,"depth",0);
  p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);
  const int change=int(rate*.3/128)*128,length=int(rate*.62);
  double before=0,during=0,after=0;int b=0,d=0,a=0;
  juce::MidiBuffer midi;
  for(int start=0;start<length;start+=128){
   if(start==change)set(*p,"vocBands",48);
   const int count=std::min(128,length-start);juce::AudioBuffer<float> audio(2,count);
   for(int i=0;i<count;++i){const float x=float(.2*std::sin(6.283185307179586*100*(start+i)/rate));audio.setSample(0,i,x);audio.setSample(1,i,x);}
   p->processBlock(audio,midi);
   for(int i=0;i<count;++i){const int frame=start+i;const float y=audio.getSample(0,i);check(std::isfinite(y),"host Even Coverage count switch stays finite");
    if(frame>=change-int(rate*.02) && frame<change){before+=double(y)*y;++b;}
    if(frame>=change+int(rate*.005) && frame<change+int(rate*.015)){during+=double(y)*y;++d;}
    if(frame>=change+int(rate*.08) && frame<change+int(rate*.1)){after+=double(y)*y;++a;}
   }
  }
  before=std::sqrt(before/b);during=std::sqrt(during/d);after=std::sqrt(after/a);
  std::cout<<"Host Even Coverage 24->48 "<<rate<<" Hz RMS="<<before<<"/"<<during<<"/"<<after<<"\n";
  check(before>0.01 && after>0.01 && during>std::min(before,after)*0.65 && during<std::max(before,after)*1.3,
        "host band-count automation holds tonal level through transition");
 }
}
int main(){
 juce::ScopedJuceInitialiser_GUI gui;
 incompleteLoopInformationTest();
 playbackPastLoopEndTest();
 evenCoverageHostCountSwitchTest();
 // Hosts may deliver an all-sounds-off event without audio frames.
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);
  p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer note;
  note.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
  audio.clear();p->processBlock(audio,note);
  for(int i=0;i<20;++i){audio.clear();juce::MidiBuffer empty;p->processBlock(audio,empty);}
  check(audio.getMagnitude(0,128)>0.01f,"MIDI voice sounds before zero-sample all-sounds-off");
  juce::AudioBuffer<float> zero(2,0);juce::MidiBuffer stop;
  stop.addEvent(juce::MidiMessage::allSoundOff(1),0);
  p->processBlock(zero,stop);
  audio.clear();juce::MidiBuffer empty;p->processBlock(audio,empty);
  check(audio.getMagnitude(0,128)<1.0e-5f,"zero-sample MIDI all-sounds-off releases the voice");
  juce::MidiBuffer retrigger;retrigger.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
  audio.clear();p->processBlock(audio,retrigger);
  for(int i=0;i<20;++i){audio.clear();p->processBlock(audio,empty);}
  juce::MidiBuffer noteOff;noteOff.addEvent(juce::MidiMessage::noteOff(1,60),0);
  p->processBlock(zero,noteOff);
  audio.clear();p->processBlock(audio,empty);
  check(audio.getMagnitude(0,128)>1.0e-4f,"zero-sample note-off preserves the release tail");
  for(int i=0;i<240;++i){audio.clear();p->processBlock(audio,empty);}
  check(audio.getMagnitude(0,128)<1.0e-5f,"zero-sample note-off eventually silences the voice");
 }
 // An editor opened after playback stops must not replay old input as live spectrum.
 {
  auto p=std::make_unique<WaveEmberProcessor>();p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::MidiBuffer midi;juce::AudioBuffer<float> b(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)b.setSample(ch,i,.25f);
  p->processBlock(b,midi);std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
  float l[128]{},r[128]{};check(p->readSpectrumSamples(l,r,128)==0,"opening the first editor discards pre-open spectrum history");
  b.clear();p->processBlock(b,midi);check(p->readSpectrumSamples(l,r,128)==128,"samples after editor opening are retained");
 }
 // Linear tempo automation changes PPQ advance within each block without a seek.
 for(bool rising : {false,true}) {
  constexpr int n=1024;
  auto p=std::make_unique<WaveEmberProcessor>();Host host;p->setPlayHead(&host);
  set(*p,"sourceMode",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,n);p->prepareToPlay(48000,n);
  juce::AudioBuffer<float> audio(2,n);double ppq=0;
  for(int block=0;block<64;++block){
   const double bpm=rising ? 80+block : 180-block;
   host.at(ppq,block*n,true);host.position.setBpm(bpm);
   juce::MidiBuffer midi;if(!block)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
   audio.clear();p->processBlock(audio,midi);
   ppq+=n*(bpm+(rising ? .5 : -.5))/(60*48000.);
  }
  check(audio.getMagnitude(0,n)>.01f,"a continuous tempo ramp must not release the held MIDI note");
 }
 // Compare steady Direct dynamics with and without full-range stabilisation.
 {
  auto measure=[](float amplitude,bool stabilised,float dyn=0.0f,float guard=0.0f,float smoothing=0.0f){auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"depth",0);set(*p,"motion",0);set(*p,"envelopeMode",1);set(*p,"directDynamics",dyn);set(*p,"directGuard",guard);set(*p,"directSmooth",smoothing);set(*p,"stabilize",stabilised ? 1.0f : 0.0f);set(*p,"stabilizeRange",2);set(*p,"stabilizeTime",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;double energy=0;int measured=0;
   for(int start=0;start<96000;start+=128){const int n=std::min(128,96000-start);juce::AudioBuffer<float> audio(2,n);for(int i=0;i<n;++i){const float x=amplitude*std::sin(float(6.283185307179586*220*(start+i)/48000));for(int ch=0;ch<2;++ch)audio.setSample(ch,i,x);}p->processBlock(audio,midi);for(int i=0;i<n;++i)if(start+i>=72000){const double x=audio.getSample(0,i);energy+=x*x;++measured;}}return std::sqrt(energy/measured);};
  const double plain=measure(0.2f,false)/measure(0.1f,false),stable=measure(0.2f,true)/measure(0.1f,true);
  std::cout<<"Direct dynamics ratios uncorrected="<<plain<<" stabilized="<<stable<<"\n";
  check(std::isfinite(plain) && stable>1.85 && stable<2.15,"full stabilisation approaches input dynamics after settling");
  const double corrected=measure(0.2f,false,1)/measure(0.1f,false,1);std::cout<<"Direct dynamics corrected ratio="<<corrected<<"\n";check(corrected>1.8 && corrected<2.2,"Direct dynamics keeps steady amplitude proportion without stabilizer");
  const double guarded=measure(0.2f,false,1,1)/measure(0.1f,false,1,1);std::cout<<"Direct guarded dynamics ratio="<<guarded<<"\n";check(guarded>1.8 && guarded<2.2,"guard retains steady dynamics correction");
  const double smoothed=measure(0.2f,false,1,1,1)/measure(0.1f,false,1,1,1);std::cout<<"Direct smoothed dynamics ratio="<<smoothed<<"\n";check(smoothed>1.8 && smoothed<2.2,"extra smoothing retains steady dynamics correction");
 }
 // Continuous input must not be detected as a fresh attack when returning from Evolution.
 for(double rate : {44100.0,48000.0,96000.0}) for(bool attack : {false,true}) {
  std::array<std::unique_ptr<WaveEmberProcessor>,4> p;
  for(int k=0;k<4;++k){p[k]=std::make_unique<WaveEmberProcessor>();set(*p[k],"sourceMode",k<2 ? 0 : 4);set(*p[k],"transientMix",k%2 ? 1 : 0);set(*p[k],"transientCutoff",500);set(*p[k],"transientSensitivity",12);set(*p[k],"transientRelease",250);set(*p[k],"stabilize",0);set(*p[k],"depth",0);p[k]->setRateAndBufferSizeDetails(rate,128);p[k]->prepareToPlay(rate,128);}
  juce::MidiBuffer midi;double energy[2]{};const int switchBlock=int(rate/128);
  for(int block=0;block<switchBlock+int(rate*.12/128)+1;++block){if(block==switchBlock){set(*p[0],"sourceMode",4);set(*p[1],"sourceMode",4);}std::array<juce::AudioBuffer<float>,4> b;for(auto& audio:b){audio.setSize(2,128);for(int i=0;i<128;++i){float x=attack && block<switchBlock ? 0.0f : float(.6*std::sin(6.283185307179586*3000*(block*128+i)/rate));audio.setSample(0,i,x);audio.setSample(1,i,x);}}for(int k=0;k<4;++k)p[k]->processBlock(b[k],midi);for(int i=0;i<128;++i){int since=(block-switchBlock)*128+i;if(since>rate*.02 && since<rate*.06){for(int q=0;q<2;++q){double d=b[q*2+1].getSample(0,i)-b[q*2].getSample(0,i);energy[q]+=d*d;}}}}
  std::cout<<"Transient return "<<rate<<" attack="<<attack<<" switched="<<energy[0]<<" continuous="<<energy[1]<<"\n";check(energy[0]<energy[1]*2+1e-4,"return to Direct matches continuously active transient detection");if(attack)check(energy[0]>20,"genuine onset at return still triggers transient reinforcement");
 }
 // Analysis filters must follow continuous input while Evolution is active.
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto switched=std::make_unique<WaveEmberProcessor>(),reference=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {switched.get(),reference.get()}){set(*p,"monitorMode",1);set(*p,"analysisHP",2000);set(*p,"analysisLP",8000);set(*p,"stabilize",0);set(*p,"depth",0);p->setRateAndBufferSizeDetails(rate,128);}
  set(*switched,"sourceMode",0);set(*reference,"sourceMode",4);switched->prepareToPlay(rate,128);reference->prepareToPlay(rate,128);juce::MidiBuffer midi;const int at=int(rate/128);double error=0,energy=0;
  for(int block=0;block<at+int(rate*.1/128)+1;++block){if(block==at)set(*switched,"sourceMode",4);juce::AudioBuffer<float> a(2,128),b(2,128);for(int i=0;i<128;++i){const float x=float(.3*std::sin(6.283185307179586*100*(block*128+i)/rate)+.2*std::sin(6.283185307179586*3000*(block*128+i)/rate));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}switched->processBlock(a,midi);reference->processBlock(b,midi);for(int i=0;i<128;++i){int since=(block-at)*128+i;if(since>rate*.03 && since<rate*.08){double x=a.getSample(0,i),y=b.getSample(0,i);error+=(x-y)*(x-y);energy+=y*y;}}}
  std::cout<<"Analysis return "<<rate<<" error="<<error<<" energy="<<energy<<"\n";check(energy>1 && error<energy*1e-6,"analysis monitor has no stale filter history after returning from Evolution");
 }
 // Reappearing right-channel analysis should start from the mono history.
 for(double rate : {44100.0,48000.0,96000.0}) for(bool lowpass : {false,true}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"monitorMode",1);set(*p,lowpass ? "analysisLP" : "analysisHP",20);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;
  for(int block=0;block<int(rate*.1/128)+1;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){b.setSample(0,i,.1f);b.setSample(1,i,-.2f);}p->processBlock(b,midi);}
  auto layout=p->getBusesLayout();auto stereo=layout;layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());check(p->setBusesLayout(layout),"analysis mono layout");
  for(int block=0;block<int(rate/128)+1;++block){juce::AudioBuffer<float> b(1,128);for(int i=0;i<128;++i)b.setSample(0,i,.3f);p->processBlock(b,midi);}
  check(p->setBusesLayout(stereo),"analysis stereo return layout");double error=0;
  for(int block=0;block<int(rate*.03/128)+1;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){b.setSample(0,i,.3f);b.setSample(1,i,.3f);}p->processBlock(b,midi);for(int i=0;i<128;++i){double d=b.getSample(0,i)-b.getSample(1,i);error+=d*d;}}
  std::cout<<"Analysis mono/stereo "<<rate<<" lowpass="<<lowpass<<" mismatch="<<error<<"\n";check(error<1e-6,"analysis monitor does not jump to one side on a centered mono to stereo transition");
 }
 // The envelope display must discard a now-inactive right channel.
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"depth",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;
  for(int block=0;block<int(rate*.5/128)+1;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){b.setSample(0,i,0);b.setSample(1,i,float(.7*std::sin(6.283185307179586*1000*(block*128+i)/rate)));}p->processBlock(b,midi);}
  float bands[48]{};int count=p->readVocoderEnvelopes(bands);double before=0;for(int i=0;i<count;++i)before+=bands[i];
  auto layout=p->getBusesLayout();auto stereo=layout;layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());check(p->setBusesLayout(layout),"envelope mono layout");
  for(int block=0;block<int(rate*.5/128)+1;++block){juce::AudioBuffer<float>b(1,128);b.clear();p->processBlock(b,midi);}count=p->readVocoderEnvelopes(bands);double after=0;for(int i=0;i<count;++i)after+=bands[i];
  std::cout<<"Envelope stereo to mono "<<rate<<" before="<<before<<" after="<<after<<"\n";check(before>.01 && after<1e-6,"silent mono display must not include old right-channel envelope");
  check(p->setBusesLayout(stereo),"envelope stereo return layout");for(int block=0;block<int(rate*.5/128)+1;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){b.setSample(0,i,0);b.setSample(1,i,float(.7*std::sin(6.283185307179586*1000*(block*128+i)/rate)));}p->processBlock(b,midi);}count=p->readVocoderEnvelopes(bands);double resumed=0;for(int i=0;i<count;++i)resumed+=bands[i];check(resumed>.01,"stereo display resumes including the right channel");
 }
 // Centered vocoder audio should stay centered when a mono stream becomes stereo.
 for(double rate : {44100.0,48000.0,96000.0}) for(int source : {4,1,2,0}) for(bool shaped : {false,true}) {
  if(source==0 && shaped)continue;
  auto p=std::make_unique<WaveEmberProcessor>();auto stereo=p->getBusesLayout(),mono=stereo;mono.inputBuses.set(0,juce::AudioChannelSet::mono());mono.outputBuses.set(0,juce::AudioChannelSet::mono());check(p->setBusesLayout(mono),"Direct mono layout");set(*p,"sourceMode",float(source));set(*p,"fusionBlend",1);if(shaped){set(*p,"carrierRing",.65f);set(*p,"carrierRate",.3f);}set(*p,"depth",source==0 ? 1.0f : 0.0f);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;int time=0;
  for(int block=0;block<int(rate/128)+1;++block){juce::AudioBuffer<float>b(1,128);for(int i=0;i<128;++i)b.setSample(0,i,float(.2*std::sin(6.283185307179586*220*(time+i)/rate)));if(block==0 && source==2)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);p->processBlock(b,midi);midi.clear();time+=128;}
  check(p->setBusesLayout(stereo),"Direct stereo return layout");double error=0,energy=0;for(int block=0;block<int(rate*.1/128)+1;++block){juce::AudioBuffer<float>b(2,128);for(int i=0;i<128;++i){float x=float(.2*std::sin(6.283185307179586*220*(time+i)/rate));b.setSample(0,i,x);b.setSample(1,i,x);}p->processBlock(b,midi);for(int i=0;i<128;++i){const double l=b.getSample(0,i),r=b.getSample(1,i);error+=(l-r)*(l-r);energy+=l*l+r*r;}time+=128;}
  std::cout<<"Direct mono/stereo "<<rate<<" source="<<source<<" shaped="<<shaped<<" mismatch="<<error<<" energy="<<energy<<"\n";check(energy>1e-4 && error<energy*1e-6,"centered sound remains centered after mono to stereo transition");
 }
 // A mono history copy must not permanently collapse intentional unison width.
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto stereo=p->getBusesLayout(),mono=stereo;mono.inputBuses.set(0,juce::AudioChannelSet::mono());mono.outputBuses.set(0,juce::AudioChannelSet::mono());check(p->setBusesLayout(mono),"unison mono layout");set(*p,"sourceMode",1);set(*p,"fusionBlend",0);set(*p,"carrierUnison",1);set(*p,"carrierBlend",1);set(*p,"carrierSpread",1);set(*p,"carrierDetune",40);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;
  for(int block=0;block<180;++block){juce::AudioBuffer<float>b(1,128);b.clear();p->processBlock(b,midi);}check(p->setBusesLayout(stereo),"unison stereo layout");double side=0,energy=0;for(int block=0;block<240;++block){juce::AudioBuffer<float>b(2,128);b.clear();p->processBlock(b,midi);if(block>60)for(int i=0;i<128;++i){const double l=b.getSample(0,i),r=b.getSample(1,i);side+=(l-r)*(l-r);energy+=l*l+r*r;}}
  std::cout<<"Unison width after mono return side="<<side<<" energy="<<energy<<"\n";check(energy>1 && side>energy*.05,"stereo unison separates naturally after mono history initialization");
 }
 // Direct normalization must stop affecting an internal carrier after handoff.
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto a=std::make_unique<WaveEmberProcessor>(),b=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {a.get(),b.get()}) {set(*p,"sourceMode",4);set(*p,"fusionBlend",0);set(*p,"sourceWave",2);set(*p,"sourcePitch",48);set(*p,"stabilize",0);set(*p,"depth",0);set(*p,"lowPreserve",0);p->setRateAndBufferSizeDetails(rate,128);}set(*a,"directDynamics",0);set(*b,"directDynamics",1);a->prepareToPlay(rate,128);b->prepareToPlay(rate,128);juce::MidiBuffer midi;float lastOutput=0,maxStep=0;
  auto process=[&](int blocks,bool compare){double error=0;for(int block=0;block<blocks;++block){juce::AudioBuffer<float>x(2,128),y(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){x.setSample(ch,i,.05f);y.setSample(ch,i,.05f);}a->processBlock(x,midi);b->processBlock(y,midi);for(int i=0;i<128;++i){const float sample=y.getSample(0,i);if(compare)maxStep=std::max(maxStep,std::abs(sample-lastOutput));lastOutput=sample;}if(compare && block*128>rate*.012)for(int i=0;i<128;++i)error=std::max(error,double(std::abs(x.getSample(0,i)-y.getSample(0,i))));}return error;};
  process(int(rate/128),false);set(*a,"sourceMode",1);set(*b,"sourceMode",1);const double error=process(int(rate*.06/128)+1,true);
  std::cout<<"Direct to auto normalization residual "<<rate<<"="<<error<<"\n";check(error<1e-5,"Direct dynamics does not leak into a new internal carrier");check(maxStep<0.05f,"Direct dynamics handoff remains continuous");
  set(*a,"sourceMode",4);set(*b,"sourceMode",4);double early=0,late=0;
  for(int block=0;block<int(rate*.3/128)+1;++block){juce::AudioBuffer<float>x(2,128),y(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){x.setSample(ch,i,.05f);y.setSample(ch,i,.05f);}a->processBlock(x,midi);b->processBlock(y,midi);for(int i=0;i<128;++i){const double diff=std::abs(x.getSample(0,i)-y.getSample(0,i));if(block*128+i<int(rate*.004))early=std::max(early,diff);if(block*128+i>int(rate*.25))late=std::max(late,diff);}}
  check(early<1e-5,"Direct dynamics waits for its actual source during return");check(late>.02,"Direct dynamics resumes after returning to Direct");
 }
 // Test the same Direct handoff with MIDI and sidechain carriers.
 for(int destination : {2,3}) for(double rate : {44100.0,48000.0,96000.0}) {
  auto a=std::make_unique<WaveEmberProcessor>(),b=std::make_unique<WaveEmberProcessor>();for(auto* p:{a.get(),b.get()}) {if(destination==3){auto l=p->getBusesLayout();l.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(l),"handoff sidechain layout");}set(*p,"sourceMode",4);set(*p,"fusionBlend",0);set(*p,"sourceWave",2);set(*p,"stabilize",0);set(*p,"depth",0);p->setRateAndBufferSizeDetails(rate,128);}set(*b,"directDynamics",1);set(*b,"directGuard",1);a->prepareToPlay(rate,128);b->prepareToPlay(rate,128);
  double error=0,energy=0;int blockCount=int(rate*.35/128)+1;for(int block=0;block<blockCount;++block){if(block==int(rate*.2/128)){set(*a,"sourceMode",float(destination));set(*b,"sourceMode",float(destination));}juce::AudioBuffer<float>x(destination==3?4:2,128),y(destination==3?4:2,128);for(int i=0;i<128;++i){const float main=block==int(rate*.2/128)-1 ? .8f : .05f;for(int ch=0;ch<2;++ch){x.setSample(ch,i,main);y.setSample(ch,i,main);}if(destination==3){const float v=float(.3*std::sin(6.283185307179586*330*(block*128+i)/rate));for(int ch=2;ch<4;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}}juce::MidiBuffer ma,mb;if(block==0 && destination==2){ma.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);mb.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);}a->processBlock(x,ma);b->processBlock(y,mb);if(block*128>rate*.23)for(int i=0;i<128;++i){error=std::max(error,double(std::abs(x.getSample(0,i)-y.getSample(0,i))));energy+=std::abs(x.getSample(0,i));}}
  std::cout<<"Direct handoff to "<<destination<<" at "<<rate<<" residual="<<error<<" energy="<<energy<<"\n";check(error<1e-5 && energy>1,"Direct compensation does not leak into MIDI or sidechain carrier");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",1);set(*p,"directDynamics",1);set(*p,"directGuard",1);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;for(int block=0;block<int(rate/128);++block){juce::AudioBuffer<float> audio(2,128);audio.clear();p->processBlock(audio,midi);}set(*p,"sourceMode",4);for(int block=0;block<int(std::ceil(rate*.013/128));++block){juce::AudioBuffer<float> audio(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,.8f);p->processBlock(audio,midi);}std::cout<<"Guard standby activity "<<rate<<"="<<p->getGuardReduction()<<"\n";check(p->getGuardReduction()>.40f,"guard is ready for the first Direct transient after a source handoff");}
 for(double rate : {44100.0,48000.0,96000.0}) {auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);double held=0,tail=0;
  for(int block=0;block<int(rate*.8/128)+1;++block){juce::AudioBuffer<float> audio(2,128);audio.clear();juce::MidiBuffer midi;if(block==0){midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(90)),32);midi.addEvent(juce::MidiMessage::noteOff(1,60),64);}if(block==int(rate*.3/128))midi.addEvent(juce::MidiMessage::noteOff(1,60),17);p->processBlock(audio,midi);if(block>int(rate*.15/128)&&block<int(rate*.25/128))held+=audio.getMagnitude(0,128);if(block>int(rate*.7/128))tail+=audio.getMagnitude(0,128);}
  check(held>1 && tail<.01,"host MIDI retains overlapping note until final release");}
 // A delayed Note Off from a stolen voice must not release a newer same-note event.
 for(double rate : {44100.0,48000.0,96000.0}) {auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);const int firstNotes[]={60,24,36,48,72,84,96,108,120,60};const double hz=440*std::pow(2.0,(60.0-69)/12);double re[2]{},im[2]{};int n[2]{};
  for(int start=0;start<int(rate);start+=128){const int size=std::min(128,int(rate)-start);juce::AudioBuffer<float> audio(2,size);audio.clear();juce::MidiBuffer midi;if(start==0){for(int i=0;i<10;++i)midi.addEvent(juce::MidiMessage::noteOn(1,firstNotes[i],juce::uint8(100)),i);midi.addEvent(juce::MidiMessage::noteOff(1,60),10);}const int finalOff=int(rate*.5);if(start<=finalOff && start+size>finalOff)midi.addEvent(juce::MidiMessage::noteOff(1,60),finalOff-start);p->processBlock(audio,midi);for(int i=0;i<size;++i){const int t=start+i,k=t>rate*.2&&t<rate*.4 ? 0 : t>rate*.7&&t<rate*.9 ? 1 : -1;if(k>=0){const double phase=6.283185307179586*hz*t/rate,y=audio.getSample(0,i);re[k]+=y*std::cos(phase);im[k]+=y*std::sin(phase);++n[k];}}}
  const double held=2*std::hypot(re[0],im[0])/n[0],released=2*std::hypot(re[1],im[1])/n[1];std::cout<<"Stolen overlap host "<<rate<<" held="<<held<<" released="<<released<<"\n";check(held>.08 && released<.04,"host routes old and new same-note releases correctly after stealing");}
 // A sustained C3 input and a G3 auto carrier must select different pitch sources.
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto direct=std::make_unique<WaveEmberProcessor>(),autocarrier=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {direct.get(),autocarrier.get()}) {set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);set(*p,"fusionBlend",1);set(*p,"envelopeMode",1);p->setRateAndBufferSizeDetails(rate,128);}
  set(*direct,"sourceMode",4);set(*autocarrier,"sourceMode",1);set(*autocarrier,"sourcePitch",55);
  direct->prepareToPlay(rate,128);autocarrier->prepareToPlay(rate,128);
  const double hz[]={130.8127826503,195.9977179909};double real[2][2]{},imag[2][2]{};int measured=0;juce::MidiBuffer midi;
  for(int start=0;start<int(rate);start+=128){const int n=std::min(128,int(rate)-start);juce::AudioBuffer<float>a(2,n),b(2,n);
   for(int i=0;i<n;++i){const double t=double(start+i)/rate;const float x=float(0.25*std::sin(6.283185307179586*hz[0]*t));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}
   direct->processBlock(a,midi);autocarrier->processBlock(b,midi);
   for(int i=0;i<n;++i)if(start+i>=int(rate*0.5)){const double t=double(start+i)/rate;const float values[]={a.getSample(0,i),b.getSample(0,i)};for(int path=0;path<2;++path)for(int f=0;f<2;++f){real[path][f]+=values[path]*std::cos(6.283185307179586*hz[f]*t);imag[path][f]+=values[path]*std::sin(6.283185307179586*hz[f]*t);}++measured;}
  }
  double amp[2][2]{};for(int path=0;path<2;++path)for(int f=0;f<2;++f)amp[path][f]=2*std::hypot(real[path][f],imag[path][f])/measured;
  std::cout<<"Input/carrier pitch components "<<rate<<": Direct "<<amp[0][0]<<"/"<<amp[0][1]<<" Auto "<<amp[1][0]<<"/"<<amp[1][1]<<"\n";
  check(amp[0][0]>0.005 && amp[0][0]>amp[0][1]*4,"Direct preserves the input pitch without MIDI");
  check(amp[1][1]>0.005 && amp[1][1]>amp[1][0]*4,"auto carrier supplies its selected pitch");
 }
 {
  auto plain=std::make_unique<WaveEmberProcessor>(),preserved=std::make_unique<WaveEmberProcessor>();for(auto* p:{plain.get(),preserved.get()}){set(*p,"sourceMode",4);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);}set(*plain,"lowPreserve",0);set(*preserved,"lowPreserve",1);set(*preserved,"lowCutoff",120);plain->prepareToPlay(48000,128);preserved->prepareToPlay(48000,128);
  double ar=0,ai=0,br=0,bi=0;int count=0;for(int start=0;start<48000;start+=128){const int n=std::min(128,48000-start);juce::AudioBuffer<float>a(2,n),b(2,n);juce::MidiBuffer ma,mb;for(int i=0;i<n;++i){const float x=float(0.2*std::sin(6.283185307179586*55*(start+i)/48000));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}plain->processBlock(a,ma);preserved->processBlock(b,mb);for(int i=0;i<n;++i)if(start+i>=24000){const double phase=6.283185307179586*55*(start+i)/48000,x=a.getSample(0,i),y=b.getSample(0,i);check(std::isfinite(y) && y==b.getSample(1,i),"low preservation remains finite and stereo consistent");ar+=x*std::cos(phase);ai+=x*std::sin(phase);br+=y*std::cos(phase);bi+=y*std::sin(phase);++count;}}
  const double raw=2*std::hypot(ar,ai)/count,kept=2*std::hypot(br,bi)/count;std::cout<<"55 Hz direct low preserve "<<raw<<" / "<<kept<<"\n";check(kept>0.14 && kept>raw*10,"low preservation restores bass in actual plugin");
  set(*preserved,"mix",0);preserved->prepareToPlay(48000,128);juce::AudioBuffer<float> dry(2,128);juce::MidiBuffer bypassMidi;for(int i=0;i<128;++i){dry.setSample(0,i,0.1f);dry.setSample(1,i,-0.1f);}preserved->processBlock(dry,bypassMidi);for(int i=0;i<128;++i)check(dry.getSample(0,i)==0.1f && dry.getSample(1,i)==-0.1f,"dry mix remains transparent with low preservation enabled");
  set(*preserved,"lowPreserve",0.75f);set(*preserved,"lowCutoff",90);juce::MemoryBlock state;preserved->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(std::abs(restored->parameters().getRawParameterValue("lowPreserve")->load()-0.75f)<0.001f && restored->parameters().getRawParameterValue("lowCutoff")->load()==90,"low preservation settings restore");
  auto prior=preserved->parameters().copyState();prior.setProperty("schemaVersion",1,nullptr);prior.removeChild(prior.getChildWithProperty("id","lowPreserve"),nullptr);prior.removeChild(prior.getChildWithProperty("id","lowCutoff"),nullptr);juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*prior.createXml(),old);restored->setStateInformation(old.getData(),int(old.getSize()));check(restored->parameters().getRawParameterValue("lowPreserve")->load()==0 && restored->parameters().getRawParameterValue("lowCutoff")->load()==120,"old states default to disabled low preservation");
 }

 {
  auto before=std::make_unique<WaveEmberProcessor>(),after=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {before.get(),after.get()}){set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);}set(*before,"sourceMode",0);before->prepareToPlay(48000,128);after->prepareToPlay(48000,128);set(*after,"sourceMode",0);
  juce::AudioBuffer<float>a(2,128),b(2,128);juce::MidiBuffer ma,mb;for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*440*i/48000));a.setSample(ch,i,x);b.setSample(ch,i,x);}before->processBlock(a,ma);after->processBlock(b,mb);
  for(int i=0;i<128;++i)check(a.getSample(0,i)==b.getSample(0,i),"first processed block respects source restored after prepare");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(int source : {1,4}) for(int monitor : {1,2}) {
  auto plain=std::make_unique<WaveEmberProcessor>(),low=std::make_unique<WaveEmberProcessor>();for(auto* p:{plain.get(),low.get()}){set(*p,"sourceMode",float(source));set(*p,"monitorMode",float(monitor));set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);}set(*plain,"lowPreserve",0);set(*low,"lowPreserve",1);plain->prepareToPlay(rate,128);low->prepareToPlay(rate,128);
  for(int block=0;block<180;++block){juce::AudioBuffer<float>a(2,128),b(2,128);juce::MidiBuffer ma,mb;for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*55*(block*128+i)/rate));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}plain->processBlock(a,ma);low->processBlock(b,mb);for(int i=0;i<128;++i)check(a.getSample(0,i)==b.getSample(0,i),"low preservation does not contaminate analysis or carrier monitoring");}
 }
 // Monitoring should not leave LOW AUTO or dynamics history stale when the
 // user returns to the processed signal.
 for(double rate : {44100.0,48000.0,96000.0}) for(int monitor : {1,2}) for(float mix : {.5f,1.0f}) {
  auto reference=std::make_unique<WaveEmberProcessor>(),switched=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {reference.get(),switched.get()}){set(*p,"sourceMode",4);set(*p,"mix",mix);p->setRateAndBufferSizeDetails(rate,128);}set(*switched,"monitorMode",float(monitor));reference->prepareToPlay(rate,128);switched->prepareToPlay(rate,128);juce::MidiBuffer midi;double error=0,energy=0;float previous=0,maxStep=0;const int at=int(rate/128);
  for(int block=0;block<at+int(rate*.15/128)+1;++block){if(block==at)set(*switched,"monitorMode",0);juce::AudioBuffer<float>a(2,128),b(2,128);for(int i=0;i<128;++i){const double t=(block*128+i)/rate;const float x=float(.15*std::sin(6.283185307179586*55*t)+.1*std::sin(6.283185307179586*220*t));for(int ch=0;ch<2;++ch){a.setSample(ch,i,x);b.setSample(ch,i,x);}}reference->processBlock(a,midi);switched->processBlock(b,midi);for(int i=0;i<128;++i){const float y=b.getSample(0,i);check(std::isfinite(y),"monitor return remains finite");if(block>=at && block<at+int(rate*.05/128)+1)maxStep=std::max(maxStep,std::abs(y-previous));previous=y;const int elapsed=(block-at)*128+i;if(elapsed>rate*.06 && elapsed<rate*.12){const double x=a.getSample(0,i);error+=(x-y)*(x-y);energy+=x*x+y*y;}}}
  std::cout<<"Direct monitor return "<<rate<<" mode="<<monitor<<" mix="<<mix<<" error="<<error<<" energy="<<energy<<" step="<<maxStep<<"\n";
  check(energy>1e-5 && error<energy*1e-8 && maxStep<.05f,"Direct returns smoothly from monitor with current LOW KEEP state");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",0);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;float last=0;
  for(int block=0;block<int(rate*0.5/128);++block){juce::AudioBuffer<float> audio(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);last=audio.getSample(0,127);}
  set(*p,"sourceMode",4);juce::AudioBuffer<float> audio(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);const float forward=std::abs(audio.getSample(0,0)-last);
  for(int block=0;block<int(rate*0.5/128);++block){for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);last=audio.getSample(0,127);}
  set(*p,"sourceMode",0);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);const float reverse=std::abs(audio.getSample(0,0)-last);
  std::cout<<"Source switch "<<rate<<" first steps "<<forward<<" / "<<reverse<<"\n";check(forward<0.02f && reverse<0.02f,"switching evolution and vocoder avoids abrupt output jumps");
 }

 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",0);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;float last=0,maxStep=0;
  for(int block=0;block<300;++block){if(block==100)set(*p,"sourceMode",4);if(block==200)set(*p,"sourceMode",0);juce::AudioBuffer<float> audio(2,128);for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);check(std::isfinite(y),"source switch remains finite");if((block>=100 && block<110)||(block>=200 && block<210))maxStep=std::max(maxStep,std::abs(y-last));last=y;}}
  std::cout<<"Source switch tonal max step="<<maxStep<<"\n";check(maxStep<0.05f,"source switch stays continuous for tonal input");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;float last=0,maxStep=0,autoEnergy=0;
  for(int block=0;block<210;++block){if(block==70)set(*p,"sourceMode",1);if(block==140)set(*p,"sourceMode",4);juce::AudioBuffer<float> audio(2,128);for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);check(std::isfinite(y),"carrier source transition remains finite");if((block>=70 && block<85)||(block>=140 && block<155))maxStep=std::max(maxStep,std::abs(y-last));if(block>=110 && block<130)autoEnergy+=std::abs(y);last=y;}}
  // The 20 ms LOW KEEP ramp begins after carrier fade-in and may still be
  // settling at 96 kHz, where this fixed block count spans less time.
  std::cout<<"Carrier switch "<<rate<<" max step="<<maxStep<<" autoEnergy="<<autoEnergy<<" last="<<last<<" lowStatus="<<p->getLowAutoStatus()<<"\n";
  check(maxStep<0.05f && autoEnergy>10 && std::abs(last-0.2f)<0.0025f && p->getLowAutoStatus()==1,"carrier transitions fade smoothly and settle on requested sources");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);audio.clear();p->processBlock(audio,midi);for(int i=0;i<30;++i){audio.clear();midi.clear();p->processBlock(audio,midi);}
  set(*p,"sourceMode",1);midi.clear();midi.addEvent(juce::MidiMessage::noteOff(1,60),0);audio.clear();p->processBlock(audio,midi);for(int i=0;i<120;++i){audio.clear();midi.clear();p->processBlock(audio,midi);}
  set(*p,"sourceMode",2);for(int i=0;i<60;++i){audio.clear();midi.clear();p->processBlock(audio,midi);}check(audio.getMagnitude(0,128)<1e-5f,"note-off during carrier transition cannot leave a stuck MIDI voice");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"carrier switch sidechain layout");set(*p,"sourceMode",3);set(*p,"sidechainRole",1);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;float last=0;
  for(int block=0;block<100;++block){juce::AudioBuffer<float> audio(4,128);for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);last=audio.getSample(0,127);}
  set(*p,"sourceMode",4);juce::AudioBuffer<float> audio(4,128);for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);const float step=std::abs(audio.getSample(0,0)-last);std::cout<<"Sidechain modulator carrier switch first step="<<step<<"\n";check(step<0.02f,"sidechain role routing follows the fading carrier source");
  for(int block=0;block<60;++block){for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);last=audio.getSample(0,127);}set(*p,"sourceMode",3);float maxStep=0;
  for(int block=0;block<60;++block){for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float x=audio.getSample(0,i);maxStep=std::max(maxStep,std::abs(x-last));last=x;}}
  check(maxStep<0.02f && std::abs(last-0.2f)<0.001f,"returning to sidechain modulator remains smooth and settles");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"rapid switch sidechain layout");set(*p,"sourceMode",4);set(*p,"sourceWave",2);set(*p,"sourcePitch",48);set(*p,"fusionBlend",0);set(*p,"sidechainRole",1);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);
  const int modes[]={0,4,1,2,3};float last=0,maxStep=0;for(int block=0;block<500;++block){if(block%3==0)set(*p,"sourceMode",float(modes[(block/3)%5]));juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;if(block%35==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);if(block%35==18)midi.addEvent(juce::MidiMessage::noteOff(1,60),0);for(int i=0;i<128;++i){const int k=block*128+i;const float a=float(0.1*std::sin(6.283185307179586*220*k/rate)),b=float(0.12*std::sin(6.283185307179586*700*k/rate));audio.setSample(0,i,a);audio.setSample(1,i,a);audio.setSample(2,i,b);audio.setSample(3,i,b);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);check(std::isfinite(y) && std::abs(y)<4,"rapid source changes remain finite and bounded");if(block>5)maxStep=std::max(maxStep,std::abs(y-last));last=y;}}
  std::cout<<"Rapid source changes "<<rate<<" max step="<<maxStep<<"\n";check(maxStep<0.1f,"rapid source changes avoid large sample jumps");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"analysis monitor sidechain layout");set(*p,"sourceMode",3);set(*p,"sidechainRole",1);set(*p,"monitorMode",1);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;float last=0,maxStep=0;
  for(int block=0;block<180;++block){if(block==90)set(*p,"sourceMode",4);juce::AudioBuffer<float>audio(4,128);for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);if(block>=90 && block<100)maxStep=std::max(maxStep,std::abs(y-last));last=y;}}
  std::cout<<"Analysis monitor source switch max step="<<maxStep<<"\n";check(maxStep<0.02f,"analysis monitor source routing transitions smoothly");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"mod pass sidechain layout");set(*p,"sourceMode",3);set(*p,"sidechainRole",1);set(*p,"fusionBlend",1);set(*p,"modPass",1);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::MidiBuffer midi;float last=0,maxStep=0;
  for(int block=0;block<180;++block){if(block==90)set(*p,"sourceMode",4);juce::AudioBuffer<float>audio(4,128);for(int i=0;i<128;++i){audio.setSample(0,i,0.2f);audio.setSample(1,i,0.2f);audio.setSample(2,i,-0.2f);audio.setSample(3,i,-0.2f);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);if(block>=90 && block<105)maxStep=std::max(maxStep,std::abs(y-last));last=y;}}
  std::cout<<"MOD PASS sidechain source switch max step="<<maxStep<<"\n";check(maxStep<0.02f,"modulator pass remains continuous during source routing change");
 }
 {
  auto a=std::make_unique<WaveEmberProcessor>(),b=std::make_unique<WaveEmberProcessor>();for(auto* p:{a.get(),b.get()}){auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"initial side role layout");set(*p,"sourceMode",4);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);}set(*b,"sidechainRole",1);a->prepareToPlay(48000,128);b->prepareToPlay(48000,128);juce::AudioBuffer<float>x(4,128),y(4,128);juce::MidiBuffer ma,mb;for(int i=0;i<128;++i){for(int ch=0;ch<2;++ch){x.setSample(ch,i,0.2f);y.setSample(ch,i,0.2f);}for(int ch=2;ch<4;++ch){x.setSample(ch,i,-0.2f);y.setSample(ch,i,-0.2f);}}a->processBlock(x,ma);b->processBlock(y,mb);for(int i=0;i<128;++i)check(x.getSample(0,i)==y.getSample(0,i),"stored sidechain role does not affect initial direct mode");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(int control : {0,1}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"fusionMode",0);set(*p,"fusionBlend",0);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);juce::MidiBuffer midi;juce::AudioBuffer<float> audio(2,128);float last=0;
  auto process=[&](){for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,0.2f);p->processBlock(audio,midi);};
  for(int block=0;block<int(rate*0.3/128);++block){process();last=audio.getSample(0,127);}
  set(*p,control==0 ? "fusionBlend" : "fusionMode",1);process();const float forward=std::abs(audio.getSample(0,0)-last);
  for(int block=0;block<int(rate*0.15/128);++block){process();last=audio.getSample(0,127);}set(*p,control==0 ? "fusionBlend" : "fusionMode",0);process();const float reverse=std::abs(audio.getSample(0,0)-last);
  for(int block=0;block<int(rate*0.15/128);++block){process();last=audio.getSample(0,127);}std::cout<<"Vocoder blend/mode "<<control<<" at "<<rate<<" first steps="<<forward<<" / "<<reverse<<"\n";
  check(forward<0.02f && reverse<0.02f && std::abs(last-0.2f)<0.001f,"vocoder blend and mode automation transition smoothly in both directions");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"depth",0);set(*p,"motion",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(rate,128);p->prepareToPlay(rate,128);
  const double notes[]={220.0,277.1826309769,329.6275569129};double real[3]{},imag[3]{};int samples=0;juce::MidiBuffer midi;
  for(int start=0;start<int(rate*0.6);start+=128){const int size=std::min(128,int(rate*0.6)-start);juce::AudioBuffer<float> audio(2,size);for(int i=0;i<size;++i){const int k=start+i;double value=0;for(double hz:notes)value+=0.12*std::sin(6.283185307179586*hz*k/rate);for(int ch=0;ch<2;++ch)audio.setSample(ch,i,float(value));}p->processBlock(audio,midi);for(int i=0;i<size;++i)if(start+i>=int(rate*0.3)){const double y=audio.getSample(0,i);check(std::isfinite(y),"direct chord output remains finite");for(int j=0;j<3;++j){const double angle=6.283185307179586*notes[j]*(start+i)/rate;real[j]+=y*std::cos(angle);imag[j]+=y*std::sin(angle);}++samples;}}
  for(int j=0;j<3;++j){const double amplitude=2*std::hypot(real[j],imag[j])/samples;std::cout<<"Direct chord "<<rate<<" Hz note "<<notes[j]<<" amplitude="<<amplitude<<"\n";check(amplitude>0.001,"direct processing preserves each simultaneous input pitch without MIDI");}
 }

 for(bool mono : {false,true}) {
  auto p=std::make_unique<WaveEmberProcessor>();if(mono){auto layout=p->getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());check(p->setBusesLayout(layout),"mono spectrum layout");}
  p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);juce::AudioBuffer<float> audio(mono?1:2,128);juce::MidiBuffer midi;
  for(int i=0;i<128;++i){const float x=float(i)/256;audio.setSample(0,i,x);if(!mono)audio.setSample(1,i,-x);}p->processBlock(audio,midi);
  float l[128]{},r[128]{};check(p->readSpectrumSamples(l,r,128)==128,"stereo spectrum FIFO returns whole frames");
  for(int i=0;i<128;++i){const float x=float(i)/256;check(l[i]==x && r[i]==(mono?x:-x),"spectrum FIFO preserves channels and duplicates mono");}
 }

 {
  auto normal=std::make_unique<WaveEmberProcessor>(),aa=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {normal.get(),aa.get()}){set(*p,"mix",0);set(*p,"outputClip",1);set(*p,"clipCeiling",-6);p->setRateAndBufferSizeDetails(48000,128);}set(*aa,"clipQuality",1);normal->prepareToPlay(48000,128);aa->prepareToPlay(48000,128);
  double ns=0,nc=0,nas=0,nac=0,as=0,ac=0,aas=0,aac=0;for(int block=0;block<400;++block){juce::AudioBuffer<float>x(2,128),y(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;const float v=float(2*std::sin(6.283185307179586*10000*k/48000));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}normal->processBlock(x,midi);aa->processBlock(y,midi);if(block>50)for(int i=0;i<128;++i){const int k=block*128+i;const double fundamental=6.283185307179586*10000*k/48000,alias=6.283185307179586*18000*k/48000;const float n=x.getSample(0,i),a=y.getSample(0,i);ns+=n*std::sin(fundamental);nc+=n*std::cos(fundamental);nas+=n*std::sin(alias);nac+=n*std::cos(alias);as+=a*std::sin(fundamental);ac+=a*std::cos(fundamental);aas+=a*std::sin(alias);aac+=a*std::cos(alias);}}
  const double base=std::hypot(nas,nac)/std::hypot(ns,nc),reduced=std::hypot(aas,aac)/std::hypot(as,ac);check(reduced<base*0.65,"plugin anti-alias mode reduces clipper alias ratio");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"mix",0);set(*p,"output",0);set(*p,"outputClip",1);set(*p,"clipCeiling",-6);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);float peak=0;
  for(int block=0;block<200;++block){juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){float x=float(2.0*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,midi);if(block>50)for(int i=0;i<128;++i){const float x=audio.getSample(0,i);check(std::isfinite(x),"soft clip output finite");peak=std::max(peak,std::abs(x));check(x==audio.getSample(1,i),"soft clip stereo consistent");}}
  check(peak>0.45f && peak<0.502f,"full soft clip respects sample ceiling");
  juce::AudioBuffer<float> bypass(2,128);bypass.clear();bypass.setSample(0,0,2.0f);juce::MidiBuffer midi;p->processBlockBypassed(bypass,midi);check(bypass.getSample(0,0)==2.0f,"host bypass skips output soft clip");
  juce::MemoryBlock state;p->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(restored->parameters().getRawParameterValue("outputClip")->load()==1 && std::abs(restored->parameters().getRawParameterValue("clipCeiling")->load()+6)<0.01f,"soft clip state restores");
  set(*p,"outputClip",0);p->prepareToPlay(48000,128);float previous=0,step=0;for(int block=0;block<140;++block){if(block==100)set(*p,"outputClip",1);juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer events;for(int i=0;i<128;++i){float x=float(0.3*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,events);for(int i=0;i<128;++i){const float x=audio.getSample(0,i);if(block>=100 && block<110)step=std::max(step,std::abs(x-previous));previous=x;}}check(step<0.04f,"soft clip automation transitions smoothly");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"carrierNoise",1);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;double noise=0;for(int block=0;block<100;++block){audio.clear();p->processBlock(audio,midi);if(block>50)noise+=audio.getMagnitude(0,128);}check(noise>1,"carrier noise is audible when enabled");
  check(std::isinf(p->getTailLengthSeconds()),"Direct raw carrier noise must report an infinite tail");
  set(*p,"fusionBlend",1);set(*p,"monitorMode",2);check(std::isinf(p->getTailLengthSeconds()),"Direct carrier monitor noise must report an infinite tail");
  set(*p,"monitorMode",0);set(*p,"fusionMode",1);set(*p,"fusionBlend",0);check(std::isfinite(p->getTailLengthSeconds()),"input-shaped Direct noise retains a finite tail without freeze or pass");
  set(*p,"sourceMode",0);set(*p,"carrierNoise",0);for(int block=0;block<100;++block){audio.clear();p->processBlock(audio,midi);}
  set(*p,"sourceMode",4);double leftover=0;for(int block=0;block<20;++block){audio.clear();p->processBlock(audio,midi);leftover+=audio.getMagnitude(0,128);}check(leftover<1e-5,"noise does not revive after inactive fallback");
 }
 {
  auto limited=std::make_unique<WaveEmberProcessor>(),extended=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {limited.get(),extended.get()}){set(*p,"sourceMode",4);set(*p,"depth",0);set(*p,"motion",0);set(*p,"synthesisShift",-12);set(*p,"stabilize",1);set(*p,"stabilizeTime",0);set(*p,"lowPreserve",0);set(*p,"directDynamics",0);p->setRateAndBufferSizeDetails(48000,128);}
  set(*limited,"stabilizeRange",0);set(*extended,"stabilizeRange",1);limited->prepareToPlay(48000,128);extended->prepareToPlay(48000,128);double a=0,b=0;
  for(int block=0;block<1800;++block){juce::AudioBuffer<float>x(2,128),y(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;const float v=float(0.12*std::sin(6.283185307179586*220*k/48000)+0.05*std::sin(6.283185307179586*440*k/48000));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}limited->processBlock(x,midi);extended->processBlock(y,midi);if(block>1700)for(int i=0;i<128;++i){const float l=x.getSample(0,i),r=y.getSample(0,i);check(std::isfinite(l)&&std::isfinite(r),"stabilization remains finite");a+=l*l;b+=r*r;}}
  check(a>1e-6 && b>a*1.7,"extended stabilization range compensates quiet shifted output");
  check(limited->isStabilizerBoostLimited() && extended->isStabilizerBoostLimited(),"stabilizer reports a limited compensation target");
  set(*extended,"stabilizeRange",2);juce::AudioBuffer<float> probe(2,128);juce::MidiBuffer events;for(int i=0;i<128;++i){const float x=float(0.12*std::sin(6.283185307179586*220*i/48000)+0.05*std::sin(6.283185307179586*440*i/48000));probe.setSample(0,i,x);probe.setSample(1,i,x);}extended->processBlock(probe,events);
  check(!extended->isStabilizerBoostLimited(),"higher boost range clears the limit indication when sufficient");set(*extended,"stabilizeRange",1);
  {
   std::unique_ptr<juce::AudioProcessorEditor> editor(limited->createEditor());
   std::function<bool(juce::Component*,const juce::String&)> hasLabel=[&](juce::Component* node,const juce::String& text){if(auto* label=dynamic_cast<juce::Label*>(node))if(label->getText()==text)return true;for(auto* child:node->getChildren())if(hasLabel(child,text))return true;return false;};
   const auto deadline=juce::Time::getMillisecondCounter()+1000;while(!hasLabel(editor.get(),"STAB MAX") && static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}
   check(hasLabel(editor.get(),"STAB MAX"),"editor shows stabilizer limit");
   set(*limited,"stabilize",0);probe.clear();limited->processBlock(probe,events);const auto clearDeadline=juce::Time::getMillisecondCounter()+1000;while(!hasLabel(editor.get(),"STABILIZE") && static_cast<juce::int32>(clearDeadline-juce::Time::getMillisecondCounter())>0){juce::Thread::sleep(20);juce::Timer::callPendingTimersSynchronously();}check(hasLabel(editor.get(),"STABILIZE"),"editor clears limit indication when stabilization is off");
  }
  juce::MemoryBlock state;extended->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(restored->parameters().getRawParameterValue("stabilizeRange")->load()==1 && restored->parameters().getRawParameterValue("stabilizeTime")->load()==0,"stabilization settings restore");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"synthesis shift sidechain layout");
  set(*p,"sourceMode",3);set(*p,"stabilize",0);set(*p,"depth",0);set(*p,"motion",0);set(*p,"synthesisShift",12);set(*p,"soloFrequency",800);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  auto render=[&](float target){set(*p,"soloFrequency",target);double energy=0;for(int block=0;block<400;++block){juce::AudioBuffer<float>audio(4,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;float mod=float(0.3*std::sin(6.283185307179586*400*k/48000)),carrier=float(0.3*std::sin(6.283185307179586*800*k/48000));audio.setSample(0,i,mod);audio.setSample(1,i,mod);audio.setSample(2,i,carrier);audio.setSample(3,i,carrier);}p->processBlock(audio,midi);if(block>350)for(int i=0;i<128;++i){float x=audio.getSample(0,i);energy+=x*x;}}return energy;};
  const double at800=render(800),at400=render(400);check(at800>1e-5 && at800>at400*4,"solo frequency follows shifted carrier filter bank");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"mix",0);set(*p,"output",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;audio.clear();audio.setSample(0,0,1.2f);p->processBlock(audio,midi);
  const auto inClip=p->getInputOverSequence(),outClip=p->getOutputOverSequence();check(inClip>0 && outClip>0,"over-level event is retained for the interface");
  for(int i=0;i<10;++i){audio.clear();p->processBlock(audio,midi);}check(p->getInputPeak()>1.1f && p->getOutputPeak()>1.1f,"short peaks remain visible across later blocks");
  for(int i=0;i<2000;++i){audio.clear();p->processBlock(audio,midi);}check(p->getInputPeak()<0.01f && p->getOutputPeak()<0.01f,"held peaks decay toward silence");
  check(p->getInputOverSequence()==inClip && p->getOutputOverSequence()==outClip,"over-level event is not erased by later quiet blocks");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"monitorMode",2);set(*p,"carrierDrive",1);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);double harmonic=0;
  for(int block=0;block<400;++block){juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;const float x=float(0.5*std::sin(6.283185307179586*200*k/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,midi);if(block>200)for(int i=0;i<128;++i){const int k=block*128+i;harmonic+=audio.getSample(0,i)*std::sin(6.283185307179586*600*k/48000);}}
  check(std::abs(harmonic)>10,"carrier shaping reaches monitor and adds harmonics");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"voiceRelease",300);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);audio.clear();p->processBlock(audio,midi);
  for(int block=0;block<2000;++block){for(int i=0;i<128;++i){audio.setSample(0,i,0.123f);audio.setSample(1,i,-0.234f);}midi.clear();if(block==0)midi.addEvent(juce::MidiMessage::noteOff(1,60),17);p->processBlockBypassed(audio,midi);for(int i=0;i<128;++i)check(audio.getSample(0,i)==0.123f && audio.getSample(1,i)==-0.234f,"host bypass passes audio exactly");}
  double residual=0;for(int block=0;block<100;++block){audio.clear();midi.clear();p->processBlock(audio,midi);for(int i=0;i<128;++i)residual+=std::abs(audio.getSample(0,i));}check(residual<0.2,"MIDI release continues while host bypassed");
  audio.clear();midi.clear();midi.addEvent(juce::MidiMessage::noteOn(2,64,juce::uint8(100)),0);p->processBlockBypassed(audio,midi);double live=0;for(int block=0;block<20;++block){audio.clear();midi.clear();p->processBlock(audio,midi);live+=audio.getMagnitude(0,128);}check(live>1,"MIDI note-on during bypass is retained");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"stabilize",0);set(*p,"depth",0);set(*p,"motion",0);set(*p,"vocBands",48);set(*p,"soloFrequency",440);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  auto run=[&](float freq){set(*p,"soloFrequency",freq);double sum=0;for(int block=0;block<400;++block){juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const float x=float(0.25*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,midi);if(block>350)for(int i=0;i<128;++i)sum+=std::abs(audio.getSample(0,i));}return sum;};
  const auto near=run(440),far=run(10000);check(near>1 && near>far*20,"plugin band audition follows selected frequency");
  set(*p,"monitorMode",1);const auto priority=run(440);check(std::abs(priority-near)<near*0.1,"band solo takes precedence over analysis monitor");set(*p,"monitorMode",0);
  set(*p,"soloFrequency",440);p->prepareToPlay(48000,128);float last=0,maxStep=0;
  for(int block=0;block<220;++block){if(block==100)set(*p,"soloFrequency",10000);if(block==160)set(*p,"soloFrequency",0);juce::AudioBuffer<float>audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){float x=float(0.25*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(1,i,x);}p->processBlock(audio,midi);for(int i=0;i<128;++i){const float y=audio.getSample(0,i);if((block>=100 && block<110)||(block>=160 && block<170))maxStep=std::max(maxStep,std::abs(y-last));last=y;}}
  check(maxStep<0.05f,"band solo selection and bypass remain continuous");set(*p,"soloFrequency",10000);
  juce::MemoryBlock state;p->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(std::abs(restored->parameters().getRawParameterValue("soloFrequency")->load()-10000)<2,"band audition restores");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"sidechain role layout");
  set(*p,"sourceMode",3);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"sidechainRole",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  {
   juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;audio.clear();audio.setSample(2,0,0.2f);p->processBlock(audio,midi);
   const auto activity=p->getSidechainSignalSequence();check(activity>0,"short sidechain signal records activity");
   for(int i=0;i<20;++i){audio.clear();p->processBlock(audio,midi);}check(p->getSidechainSignalSequence()==activity,"later silent blocks do not erase sidechain activity");
  }
  auto run=[&](int role,int monitor) {set(*p,"sidechainRole",float(role));set(*p,"monitorMode",float(monitor));double errMain=0,errSide=0;int count=0;
   for(int block=0;block<250;++block){juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;const float main=float(0.1*std::sin(6.283185307179586*220*k/48000)),side=float(0.1*std::sin(6.283185307179586*440*k/48000));audio.setSample(0,i,main);audio.setSample(1,i,main);audio.setSample(2,i,side);audio.setSample(3,i,side);}p->processBlock(audio,midi);if(block>220)for(int i=0;i<128;++i){const int k=block*128+i;const float main=float(0.1*std::sin(6.283185307179586*220*k/48000)),side=float(0.1*std::sin(6.283185307179586*440*k/48000)),out=audio.getSample(0,i);errMain+=std::abs(out-main);errSide+=std::abs(out-side);++count;}}
   return std::pair<double,double>{errMain/count,errSide/count};};
  auto sideCarrier=run(0,0);check(sideCarrier.second<1e-4 && sideCarrier.first>0.03,"sidechain as carrier");
  auto mainCarrier=run(1,0);check(mainCarrier.first<1e-4 && mainCarrier.second>0.03,"main input as carrier");
  auto sideMonitor=run(1,1);check(sideMonitor.second<1e-4 && sideMonitor.first>0.03,"analysis monitor follows sidechain modulator");
  set(*p,"monitorMode",0);set(*p,"fusionBlend",1);
  const auto modulated=[&](bool signal){double energy=0;for(int block=0;block<400;++block){juce::AudioBuffer<float>audio(4,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const int k=block*128+i;const float tone=float(0.15*std::sin(6.283185307179586*220*k/48000));audio.setSample(0,i,tone);audio.setSample(1,i,tone);audio.setSample(2,i,signal?tone:0);audio.setSample(3,i,signal?tone:0);}p->processBlock(audio,midi);if(block>350)for(int i=0;i<128;++i)energy+=std::abs(audio.getSample(0,i));}return energy;};
  const double withoutMod=modulated(false),withMod=modulated(true);check(withMod>1 && withMod>withoutMod*10,"sidechain actually modulates main carrier");
  set(*p,"fusionBlend",0);set(*p,"sidechainRole",0);p->prepareToPlay(48000,128);float last=0,largestStep=0;
  for(int block=0;block<120;++block){if(block==100)set(*p,"sidechainRole",1);juce::AudioBuffer<float>audio(4,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){int k=block*128+i;float a=float(0.1*std::sin(6.283185307179586*220*k/48000)),b=float(0.1*std::sin(6.283185307179586*440*k/48000));audio.setSample(0,i,a);audio.setSample(1,i,a);audio.setSample(2,i,b);audio.setSample(3,i,b);}p->processBlock(audio,midi);for(int i=0;i<128;++i){float y=audio.getSample(0,i);if(block>=100 && block<110)largestStep=std::max(largestStep,std::abs(y-last));last=y;}}
  check(largestStep<0.008f,"sidechain role changes crossfade without a sample discontinuity");
  juce::MemoryBlock state;p->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(restored->parameters().getRawParameterValue("sidechainRole")->load()==1,"sidechain role restores");
 }
 {
  auto off=std::make_unique<WaveEmberProcessor>(),on=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {off.get(),on.get()}) {set(*p,"sourceMode",2);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
  set(*on,"unvoicedMix",1);set(*on,"unvoicedThreshold",0.3f);unsigned rng=1234;double a=0,b=0;
  for(int block=0;block<300;++block){juce::AudioBuffer<float>x(2,128),y(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){rng=rng*1664525u+1013904223u;float v=(float(rng>>8)/8388608.0f-1.0f)*0.2f;for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}off->processBlock(x,midi);on->processBlock(y,midi);if(block>200)for(int i=0;i<128;++i){a+=std::abs(x.getSample(0,i));b+=std::abs(y.getSample(0,i));}}
  check(a<1e-4 && b>100,"unvoiced detail passes noisy input without MIDI carrier");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();set(*p,"sourceMode",4);set(*p,"monitorMode",1);set(*p,"analysisGain",6);set(*p,"stabilize",1);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  float error=0;for(int block=0;block<400;++block){juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){float v=float(0.1*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,v);audio.setSample(1,i,v);}p->processBlock(audio,midi);if(block>380)for(int i=0;i<128;++i){float expected=float(0.1*std::sin(6.283185307179586*440*(block*128+i)/48000))*std::pow(10.0f,6.0f/20.0f);error=std::max(error,std::abs(audio.getSample(0,i)-expected));}}
  check(error<0.001f,"analysis monitor outputs conditioned input without loudness compensation");
  set(*p,"monitorMode",2);set(*p,"sourceMode",1);check(std::isinf(p->getTailLengthSeconds()),"auto carrier monitor reports infinite tail");double energy=0;
  for(int block=0;block<250;++block){juce::AudioBuffer<float> audio(2,128);audio.clear();juce::MidiBuffer midi;p->processBlock(audio,midi);if(block>200)for(int i=0;i<128;++i)energy+=std::abs(audio.getSample(0,i));}check(energy>10,"carrier monitor auditions auto carrier without input");
  juce::MemoryBlock state;p->getStateInformation(state);auto restored=std::make_unique<WaveEmberProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));check(restored->parameters().getRawParameterValue("monitorMode")->load()==2,"monitor selection restores");
 }
 {
  auto clean=std::make_unique<WaveEmberProcessor>(),glitch=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {clean.get(),glitch.get()}) {set(*p,"sourceMode",4);set(*p,"stabilize",1);set(*p,"analysisGain",12);set(*p,"depth",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
  double a=0,b=0;
  for(int block=0;block<3200;++block){juce::AudioBuffer<float> x(2,128),y(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const float v=float(0.1*std::sin(6.283185307179586*440*(block*128+i)/48000));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,block==0 && i==0 ? 1e30f : v);}}clean->processBlock(x,midi);glitch->processBlock(y,midi);if(block>3100)for(int i=0;i<128;++i){a+=std::abs(x.getSample(0,i));b+=std::abs(y.getSample(0,i));}}
  check(a>1 && std::abs(a-b)<a*0.05,"loudness tracking recovers from extreme finite input");
 }
 {
  auto base=std::make_unique<WaveEmberProcessor>(), boosted=std::make_unique<WaveEmberProcessor>();
  for(auto* p : {base.get(),boosted.get()}) {set(*p,"sourceMode",4);set(*p,"stabilize",0);set(*p,"depth",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
  set(*boosted,"analysisGain",12); double a=0,b=0;
  for(int block=0;block<500;++block) {juce::AudioBuffer<float> x(2,128),y(2,128);juce::MidiBuffer midi;for(int i=0;i<128;++i){const float v=float(0.1*std::sin(6.283185307179586*440*(block*128+i)/48000));for(int ch=0;ch<2;++ch){x.setSample(ch,i,v);y.setSample(ch,i,v);}}base->processBlock(x,midi);boosted->processBlock(y,midi);if(block>400)for(int i=0;i<128;++i){a+=std::abs(x.getSample(0,i));b+=std::abs(y.getSample(0,i));}}
  check(a>1 && b>a*3 && b<a*5,"analysis gain changes actual vocoder output");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();
  check(p->getTailLengthSeconds()>0,"finite tail reported");
  check(p->getTailLengthSeconds()<10.0,"default Direct tail is bounded by current envelope settings");
  set(*p,"sourceMode",0);check(p->getTailLengthSeconds()<10.0,"Evolution-only tail does not claim 100 seconds");
  set(*p,"sourceMode",4);set(*p,"carrierPass",1);check(std::isfinite(p->getTailLengthSeconds()),"Direct carrier pass has a finite tail");
  set(*p,"carrierNoise",1);check(std::isinf(p->getTailLengthSeconds()),"Direct noise carrier pass sustains without input");
  set(*p,"carrierPass",0);set(*p,"vocFreeze",1);check(std::isinf(p->getTailLengthSeconds()),"frozen Direct envelope can sustain carrier noise");
  set(*p,"carrierNoise",0);check(std::isfinite(p->getTailLengthSeconds()),"frozen Direct without carrier noise remains finite");
  set(*p,"vocFreeze",0);
  set(*p,"carrierPass",0);set(*p,"vocRelease",1000);set(*p,"vocHold",500);set(*p,"bandRelease1",4);set(*p,"bandHold1",4);
  check(p->getTailLengthSeconds()>50.0,"maximum release and hold retain a long finite tail");
  set(*p,"sourceMode",2);check(std::isinf(p->getTailLengthSeconds()),"MIDI infinite tail");
  set(*p,"sourceMode",1);set(*p,"fusionMode",0);set(*p,"fusionBlend",0.5f);check(std::isinf(p->getTailLengthSeconds()),"auto raw carrier infinite tail");
  set(*p,"fusionBlend",1);set(*p,"vocFreeze",1);check(std::isinf(p->getTailLengthSeconds()),"freeze infinite tail");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();auto layout=p->getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::mono());layout.outputBuses.set(0,juce::AudioChannelSet::mono());layout.inputBuses.set(1,juce::AudioChannelSet::stereo());check(p->setBusesLayout(layout),"mono main with stereo sidechain accepted");
  set(*p,"sourceMode",3);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  double e=0;for(int block=0;block<40;++block){juce::AudioBuffer<float> audio(3,128);audio.clear();for(int i=0;i<128;++i){const float x=float(0.2*std::sin(6.283185307179586*440*(block*128+i)/48000));audio.setSample(0,i,x);audio.setSample(2,i,x);}juce::MidiBuffer midi;p->processBlock(audio,midi);if(block>10)for(int i=0;i<128;++i)e+=double(audio.getSample(0,i))*audio.getSample(0,i);}
  check(e>1,"right-only sidechain reaches mono main");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();Host host; p->setPlayHead(&host);set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);set(*p,"sustainPedal",1);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;host.at(0,0,true);midi.addEvent(juce::MidiMessage::controllerEvent(1,64,127),0);midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);audio.clear();p->processBlock(audio,midi);
  for(int block=1;block<30;++block){host.at(double(block*128)/24000.0,block*128,true);audio.clear();midi.clear();if(block==20)midi.addEvent(juce::MidiMessage::noteOff(1,60),0);p->processBlock(audio,midi);}
  host.at(double(30*128)/24000.0,30*128,false);audio.clear();midi.clear();p->processBlock(audio,midi);check(audio.getMagnitude(0,128)>0.01f,"stop allows MIDI release tail");
  for(int block=0;block<100;++block){audio.clear();p->processBlock(audio,midi);}check(audio.getMagnitude(0,128)<1e-5f,"stopped MIDI release eventually ends");
  // Continuously stopped hosts must still allow live MIDI monitoring.
  host.at(0,0,false);audio.clear();midi.clear();midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);p->processBlock(audio,midi);
  double live=0;for(int block=0;block<20;++block){audio.clear();midi.clear();p->processBlock(audio,midi);live+=audio.getMagnitude(0,128);}check(live>1,"live MIDI works while transport stopped");
 }
 {
  auto p=std::make_unique<WaveEmberProcessor>();Host host;p->setPlayHead(&host);set(*p,"sourceMode",2);set(*p,"sourceWave",2);set(*p,"fusionBlend",0);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;host.at(23950.0/24000.0,23950,true,true);midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);audio.clear();p->processBlock(audio,midi);
  host.at(78.0/24000.0,78,true,true);midi.clear();audio.clear();p->processBlock(audio,midi);check(audio.getMagnitude(0,128)>0.01f,"normal loop wrap retains held MIDI");
  host.at(4.0,96000,true,false);midi.clear();audio.clear();p->processBlock(audio,midi);check(audio.getMagnitude(0,128)>0.001f,"seek allows the old voice to release");
  for(int block=1;block<101;++block){host.at(4.0+double(block*128)/24000.0,96000+block*128,true,false);audio.clear();p->processBlock(audio,midi);}check(audio.getMagnitude(0,128)<1e-5f,"seeked MIDI release eventually ends");
 }
 {
  // Host loops do not align with 64-sample control periods. Use block size 127
  // across boundaries and compare settled cycles using a periodic input.
  auto p=std::make_unique<WaveEmberProcessor>();Host host;p->setPlayHead(&host);set(*p,"sourceMode",4);set(*p,"mode",1);set(*p,"loopBeats",0);set(*p,"depth",0.8f);set(*p,"motion",0.8f);set(*p,"stabilize",0);p->setRateAndBufferSizeDetails(44100,127);p->prepareToPlay(44100,127);
  constexpr int period=22050, cycles=10;std::vector<float> reference(period);float error=0;
  for(int start=0;start<period*cycles;start+=127){const int count=std::min(127,period*cycles-start),phase=start%period;host.at(double(phase)/period,phase,true,true);juce::AudioBuffer<float> audio(2,count);for(int i=0;i<count;++i){const int xphase=(start+i)%period;const float x=float(0.2*std::sin(6.283185307179586*110*xphase/period));for(int ch=0;ch<2;++ch)audio.setSample(ch,i,x);}juce::MidiBuffer midi;p->processBlock(audio,midi);for(int i=0;i<count;++i){const int index=start+i,cycle=index/period,offset=index%period;const float y=audio.getSample(0,i);if(cycle==cycles-2)reference[size_t(offset)]=y;if(cycle==cycles-1)error=std::max(error,std::abs(y-reference[size_t(offset)]));}}
  std::cout<<"Host nonaligned loop max error="<<error<<"\n";check(error<2e-4f,"settled host loop repeats");
 }
 std::cout<<"Host behavior tests passed\n";
}
