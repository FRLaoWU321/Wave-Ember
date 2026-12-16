#include "../Source/VoiceFusion.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <algorithm>
static float randomSample(std::uint32_t& s) { s^=s<<13;s^=s>>17;s^=s<<5; return float(double(s)/2147483648.0-1); }
int main() {
 using S=VoiceFusion::Settings;
 std::array<double,3> levels{};
 const int counts[]={8,24,48};
 for(int k=0;k<3;++k) {
  VoiceFusion v; v.prepare(48000); S s;
  s.source=S::Source::Sidechain; s.sidechainPresent=true; s.bandCount=counts[k];
  std::uint32_t a=123,b=987;
  for(int i=0;i<96000;++i) {
   float y=v.process(0.3f*randomSample(a),0.3f*randomSample(b),0,s);
   if(!std::isfinite(y)) return 1;
   if(i>=48000) levels[k]+=double(y)*y;
  }
  levels[k]=std::sqrt(levels[k]/48000);
  std::cout<<counts[k]<<" bands RMS "<<levels[k]<<"\n";
 }
 const auto bounds=std::minmax_element(levels.begin(),levels.end());
 if(*bounds.first<1.0e-7 || *bounds.second / *bounds.first > 2.0) {
  std::cerr<<"FAIL: band count causes more than 6 dB of level change\n"; return 2;
 }
 {
  VoiceFusion normal,shifted;S a,b;a.source=b.source=S::Source::Sidechain;a.sidechainPresent=b.sidechainPresent=true;b.synthesisSemitones=12;
  double base=0,moved=0;for(int i=0;i<48000;++i){float mod=float(0.3*std::sin(6.283185307179586*400*i/48000)),carrier=float(0.3*std::sin(6.283185307179586*800*i/48000));float x=normal.process(mod,carrier,0,a),y=shifted.process(mod,carrier,0,b);if(i>24000){base+=x*x;moved+=y*y;}}
  std::cout<<"Synthesis shift energy "<<base<<" / "<<moved<<"\n";if(moved<base*4){std::cerr<<"FAIL: synthesis frequency shift does not select upper carrier band\n";return 40;}
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  VoiceFusion v;v.prepare(rate);S s;s.source=S::Source::Sidechain;s.sidechainPresent=true;s.bandCount=32;s.rmsDetection=true;float last=0,maxStep=0;
  for(int i=0;i<int(rate);++i){if(i==int(rate*0.3))s.synthesisSemitones=12;if(i==int(rate*0.6))s.synthesisSemitones=-12;const float mod=float(0.2*std::sin(6.283185307179586*400*i/rate)),carrier=float(0.2*std::sin(6.283185307179586*800*i/rate));const float y=v.process(mod,carrier,0,s);if(!std::isfinite(y))return 41;if((i>rate*0.3 && i<rate*0.35)||(i>rate*0.6 && i<rate*0.65))maxStep=std::max(maxStep,std::abs(y-last));last=y;}
  std::cout<<"Synthesis shift "<<rate<<" Hz max step="<<maxStep<<"\n";if(maxStep>0.08f)return 42;
 }
 {
  VoiceFusion unchanged,shifted;
  S normal,up; normal.source=up.source=S::Source::Sidechain;
  normal.sidechainPresent=up.sidechainPresent=true; up.formantSemitones=12;
  double base=0,moved=0;
  for(int i=0;i<48000;++i) {
   const float input=0.3f*std::sin(float(i)*6.28318530718f*400/48000);
   const float carrier=0.3f*std::sin(float(i)*6.28318530718f*800/48000);
   const float a=unchanged.process(input,carrier,0,normal), b=shifted.process(input,carrier,0,up);
   if(i>6000) {base+=a*a;moved+=b*b;}
  }
  if(moved<base*4) {std::cerr<<"FAIL: positive formant shift does not move spectral energy upward\n"; return 3;}
 }
 {
  VoiceFusion peak,rms;
  S a,b; a.attackMs=b.attackMs=0.2f; a.releaseMs=b.releaseMs=5; b.rmsDetection=true;
  double sum[2]={},squares[2]={}; float envelopes[48]={}; int samples=0;
  for(int i=0;i<48000;++i) {
   const float x=0.3f*std::sin(float(i)*6.28318530718f*400/48000);
   peak.process(x,0,0,a); rms.process(x,0,0,b);
   if(i>24000) {
    peak.copyEnvelopes(envelopes); const float p=envelopes[7];
    rms.copyEnvelopes(envelopes); const float r=envelopes[7];
    sum[0]+=p;sum[1]+=r;squares[0]+=p*p;squares[1]+=r*r;++samples;
   }
  }
  const double cvPeak=std::sqrt(std::max(0.0,squares[0]/samples-std::pow(sum[0]/samples,2)))/(sum[0]/samples);
  const double cvRms=std::sqrt(std::max(0.0,squares[1]/samples-std::pow(sum[1]/samples,2)))/(sum[1]/samples);
  std::cout<<"Envelope ripple: peak "<<cvPeak<<", RMS "<<cvRms<<"\n";
  if(cvRms>=cvPeak*0.5) {std::cerr<<"FAIL: RMS mode does not reduce steady-tone envelope ripple\n";return 4;}
 }
 {
  VoiceFusion clean,hiss,silent;
  S dry,noisy; dry.waveform=noisy.waveform=S::Waveform::Sine; noisy.noiseMix=0.8f;
  double cleanEnergy=0,noiseEnergy=0;
  for(int i=0;i<48000;++i) {
   const float mod=0.2f*std::sin(float(i)*6.28318530718f*8000/48000);
   const float a=clean.process(mod,0,0,dry), b=hiss.process(mod,0,0,noisy);
   if(i>6000) {cleanEnergy+=a*a;noiseEnergy+=b*b;}
   if(silent.process(0,0,0,noisy)!=0) return 5;
  }
  if(noiseEnergy<=cleanEnergy*4) {std::cerr<<"FAIL: carrier noise does not restore high-band modulation\n";return 6;}
 }
 {
  VoiceFusion loud,soft; S s; s.source=S::Source::InternalMidi; s.waveform=S::Waveform::Sine; s.noiseMix=1;
  loud.noteOn(60,1); soft.noteOn(60,0.1f);
  double high=0,low=0;
  for(int i=0;i<48000;++i) {
   const float mod=0.2f*std::sin(float(i)*6.28318530718f*8000/48000);
   const float a=loud.process(mod,0,0,s), b=soft.process(mod,0,0,s);
   if(i>10000) {high+=a*a;low+=b*b;}
  }
  if(low>high*0.1) {std::cerr<<"FAIL: MIDI velocity does not control carrier noise\n";return 7;}
 }
 {
  VoiceFusion transition;
  S s; s.source=S::Source::Sidechain; s.sidechainPresent=true; s.filterStages=1;
  float last=0,maxStep=0,lastRef=0,maxRef=0,startStep=0;
  for(int i=0;i<36000;++i) {
   if(i==12345) s.filterStages=2;
   if(i==24345) s.filterStages=1;
   const float input=0.15f*std::sin(float(i)*6.28318530718f*200/48000);
   const float y=transition.process(input,input,0,s);
   if((i>=12345 && i<12825)||(i>=24345 && i<24825)) maxStep=std::max(maxStep,std::abs(y-last));
   last=y;
  }
  if(maxStep>0.03f) {std::cerr<<"FAIL: filter detail switch causes abrupt step "<<maxStep<<"\n";return 8;}
 }
 {
  VoiceFusion narrow,broad; S a,b;
  a.source=b.source=S::Source::Sidechain; a.sidechainPresent=b.sidechainPresent=true;
  a.rmsDetection=b.rmsDetection=true; a.bandwidth=b.bandwidth=0.5f;
  a.analysisBandwidth=0.25f; b.analysisBandwidth=4;
  const double center=80*std::pow(150.0,12.0/23.0);
  double low=0,high=0;
  for(int i=0;i<48000;++i) {
   const float input=float(0.3*std::sin(6.283185307179586*center*1.2*i/48000));
   const float carrier=float(0.3*std::sin(6.283185307179586*center*i/48000));
   const float x=narrow.process(input,carrier,0,a),y=broad.process(input,carrier,0,b);
   if(i>=24000) {low+=double(x)*x;high+=double(y)*y;}
  }
  std::cout<<"Analysis width off-center RMS narrow="<<std::sqrt(low/24000)<<" broad="<<std::sqrt(high/24000)<<"\n";
  if(high<9*low || high<1e-8) {std::cerr<<"FAIL: analysis bandwidth has no independent detection effect\n";return 9;}
 }
 for(double sr : {44100.0,48000.0,96000.0}) {
  VoiceFusion v; v.prepare(sr); S s; s.source=S::Source::Input;
  float last=0,maxStep=0,lastRef=0,maxRef=0,startStep=0;
  for(int i=0;i<int(sr);++i) {
   if(i%4096==0) {
    const bool alternate=(i/4096)%2!=0;
    s.modPass=alternate ? 1.0f : 0.0f; s.modHighpass=alternate ? 100 : 12000;
    s.analysisBandwidth=alternate ? 0.25f : 4.0f;
   }
   const float input=float(0.2*std::sin(6.283185307179586*200*i/sr));
   const float y=v.process(input,0,0,s);
   if(!std::isfinite(y) || std::abs(y)>4) return 10;
   maxStep=std::max(maxStep,std::abs(y-last)); last=y;
  }
  std::cout<<"Input-detail automation at "<<sr<<" Hz max step="<<maxStep<<"\n";
  if(maxStep>0.05) {std::cerr<<"FAIL: detail automation creates discontinuity\n";return 11;}
 }
 {
  VoiceFusion neutral,cut; S a,b; a.source=b.source=S::Source::Input;
  b.bandEqDb.fill(-12.0f); double ea=0,eb=0;
  for(int i=0;i<48000;++i) {
   const float x=float(0.2*std::sin(6.283185307179586*440*i/48000));
   const float y=neutral.process(x,0,0,a), z=cut.process(x,0,0,b);
   if(i>=24000) {ea+=double(y)*y; eb+=double(z)*z;}
  }
  const double ratio=std::sqrt(eb/ea);
  std::cout<<"Band gain -12 dB output amplitude ratio "<<ratio<<"\n";
  if(!std::isfinite(ratio) || ratio<0.24 || ratio>0.27) return 12;
 }
 {
  auto render=[](float level,float threshold) {
   VoiceFusion v; S s; s.source=S::Source::Sidechain; s.sidechainPresent=true; s.gateDb=threshold; s.rmsDetection=true;
   double energy=0;
   for(int i=0;i<48000;++i) {
    const float input=level*std::sin(float(i)*6.28318530718f*1000/48000);
    const float carrier=0.3f*std::sin(float(i)*6.28318530718f*1000/48000);
    const float y=v.process(input,carrier,0,s); if(i>=24000) energy+=double(y)*y;
   }
   return std::sqrt(energy/24000);
  };
  const auto quiet=render(0.001f,-45), quietOpen=render(0.001f,-90), loud=render(0.3f,-45);
  std::cout<<"Gate: quiet="<<quiet<<" open="<<quietOpen<<" loud="<<loud<<"\n";
  if(quietOpen<1e-7 || quiet>quietOpen*0.01 || loud<0.001) return 13;
 }
 {
  VoiceFusion low,high; S a,b; a.source=b.source=S::Source::Sidechain;
  a.sidechainPresent=b.sidechainPresent=true; a.rmsDetection=b.rmsDetection=true;
  a.gateDb=b.gateDb=-45; a.bandGateDb.fill(-12); b.bandGateDb.fill(12);
  double xEnergy=0,yEnergy=0;
  for(int i=0;i<48000;++i) {
   const float input=0.01f*std::sin(float(i)*6.28318530718f*1000/48000);
   const float carrier=0.3f*std::sin(float(i)*6.28318530718f*1000/48000);
   const float x=low.process(input,carrier,0,a), y=high.process(input,carrier,0,b);
   if(i>=24000) {xEnergy+=double(x)*x; yEnergy+=double(y)*y;}
  }
  std::cout<<"Gate offset energy low="<<xEnergy<<" high="<<yEnergy<<"\n";
  if(xEnergy<1e-6 || yEnergy>xEnergy*0.001) return 14;
 }
 {
  VoiceFusion stereo,mono,reference; S s,m,r; s.source=m.source=r.source=S::Source::Input;
  s.stereoOutput=true; s.bandBalance.fill(1); m.bandBalance.fill(1);
  double left=0,right=0;
  for(int i=0;i<48000;++i) {
   const float input=float(0.2*std::sin(6.283185307179586*440*i/48000));
   const float l=stereo.process(input,0,0,s), rr=stereo.process(input,0,1,s);
   const float x=mono.process(input,0,0,m), y=reference.process(input,0,0,r);
   if(std::abs(x-y)>1e-7f) {std::cerr<<"Balance changes mono output\n";return 15;}
   if(i>=24000) {left+=double(l)*l;right+=double(rr)*rr;}
  }
  std::cout<<"Full right balance left energy="<<left<<" right="<<right<<"\n";
  if(right<1e-5 || left>right*1e-6) return 16;
 }
 {
  const auto measure=[](int feature,float scale) {
   VoiceFusion v; S s; s.source=S::Source::Input;
   s.attackMs=20; s.releaseMs=50; s.holdMs=0;
   if(feature==0) s.attackScale.fill(scale);
   if(feature==1) s.releaseScale.fill(scale);
   if(feature==2 || feature==3) {s.holdScale.fill(scale); s.holdMs=100; s.releaseMs=5;}
   if(feature==3) s.rmsDetection=true;
   const int onSamples=feature==0 ? 480 : feature==3 ? 2400 : 24000;
   const int offSamples=feature==1 ? 960 : feature==2 ? 4800 : 0;
   for(int i=0;i<onSamples+offSamples;++i) {
    const float x=i<onSamples ? float(0.3*std::sin(6.283185307179586*1000*i/48000)) : 0.0f;
    v.process(x,0,0,s);
   }
   float envelope[48]{}; const int n=v.copyEnvelopes(envelope); double sum=0;
   for(int i=0;i<n;++i) sum+=envelope[i]; return sum;
  };
  const double fastAttack=measure(0,0.25f), slowAttack=measure(0,4);
  const double fastRelease=measure(1,0.25f), slowRelease=measure(1,4);
  const double shortHold=measure(2,0.25f), longHold=measure(2,4);
  const double shortRms=measure(3,0.25f), longRms=measure(3,4);
  std::cout<<"Envelope maps attack "<<fastAttack<<"/"<<slowAttack<<" release "<<fastRelease<<"/"<<slowRelease<<" hold "<<shortHold<<"/"<<longHold<<" RMS "<<shortRms<<"/"<<longRms<<"\n";
  if(fastAttack<=slowAttack*1.5 || slowRelease<=fastRelease*1.5 || longHold<=shortHold*2 || shortRms<=longRms*1.3) return 17;
 }
 {
  VoiceFusion narrow,wide,normal,shifted,clean,saturated;
  S a,b,c,d,e,f; for(auto* t:{&a,&b,&c,&d,&e,&f}) {t->source=S::Source::Sidechain; t->sidechainPresent=true;}
  a.bandWidth.fill(0.25f); b.bandWidth.fill(4); d.bandShift.fill(12); f.bandSaturation.fill(1);
  const double center=80*std::pow(150.0,12.0/23.0);
  double base=0,moved=0,plain=0,compressed=0;
  for(int i=0;i<48000;++i) {
   const float widthInput=float(0.3*std::sin(6.283185307179586*center*1.2*i/48000));
   narrow.process(widthInput,0,0,a); wide.process(widthInput,0,0,b);
   const float in=0.7f*std::sin(float(i)*6.28318530718f*400/48000);
   const float carrier=0.5f*std::sin(float(i)*6.28318530718f*800/48000);
   const float x=normal.process(in,carrier,0,c),y=shifted.process(in,carrier,0,d);
   const float p=clean.process(in,carrier,0,e),q=saturated.process(in,carrier,0,f);
   if(i>=24000) {base+=double(x)*x; moved+=double(y)*y; plain+=double(p)*p; compressed+=double(q)*q;}
  }
  float envN[48]{},envW[48]{}; narrow.copyEnvelopes(envN); wide.copyEnvelopes(envW);
  std::cout<<"Band width envelopes narrow="<<envN[12]<<" wide="<<envW[12]<<" shift energy="<<base<<"/"<<moved<<" saturation="<<plain<<"/"<<compressed<<"\n";
  if(envW[12]<envN[12]*3 || moved<base*4 || compressed>=plain*0.9 || compressed<=0) return 18;
 }
 {
  const S::Waveform waves[]={S::Waveform::Triangle,S::Waveform::SoftSaw,S::Waveform::SoftSquare,S::Waveform::Organ,S::Waveform::Pulse25,S::Waveform::Fifth};
  for(auto wave:waves) {
   VoiceFusion v, silent, midi; S s; s.waveform=wave; s.blend=0;
   S quiet=s; quiet.blend=1;
   S keys=s; keys.source=S::Source::InternalMidi; midi.noteOn(60,0.8f);
   double energy=0,played=0,released=0;
   for(int i=0;i<12000;++i) {
    const float x=v.process(0,0,0,s), z=silent.process(0,0,0,quiet);
    if(i==4000) midi.noteOff(60);
    const float m=midi.process(0,0,0,keys);
    if(!std::isfinite(x) || !std::isfinite(m) || std::abs(x)>2 || std::abs(z)>1e-7f) return 19;
    if(i>=2000) energy+=double(x)*x;
    if(i>1000 && i<3800) played+=double(m)*m;
    if(i>10500) released+=double(m)*m;
   }
   if(energy<1 || played<1 || released>played*0.001) return 20;
  }
  VoiceFusion transition, reference; S s, r; s.blend=r.blend=0; s.waveform=S::Waveform::Sine; r.waveform=S::Waveform::Pulse25;
  float last=0,maxStep=0,lastRef=0,maxRef=0,startStep=0;
  for(int i=0;i<12000;++i) {
   if(i==6001) s.waveform=S::Waveform::Pulse25;
   const float x=transition.process(0,0,0,s);
   const float raw=reference.process(0,0,0,r);
   if(i==6001) startStep=std::abs(x-last);
   if(i>=6001 && i<6241) {maxStep=std::max(maxStep,std::abs(x-last)); maxRef=std::max(maxRef,std::abs(raw-lastRef));}
   last=x; lastRef=raw;
  }
  std::cout<<"Carrier transition first step="<<startStep<<" max="<<maxStep<<" pulse reference="<<maxRef<<"\n";
  if(startStep>0.05f || maxStep>maxRef+0.08f) return 21;
 }
 {
  const auto sample=[](int feature,double frequency) {
   VoiceFusion v; S s; s.blend=0; s.waveform=S::Waveform::Sine; s.autoMidiNote=69;
   if(feature==1) s.carrierOctave=1;
   if(feature==2) s.carrierFine=100;
   if(feature==3) s.carrierGainDb=-6;
   if(feature==4) s.carrierHP=4000;
   if(feature==5) s.carrierLP=100;
   double real=0,imag=0;
   for(int i=0;i<48000;++i) {
    const float y=v.process(0,0,0,s);
    if(i>=24000) {const double p=6.283185307179586*frequency*i/48000; real+=y*std::cos(p); imag+=y*std::sin(p);}
   }
   return std::hypot(real,imag);
  };
  const double base=sample(0,440), octave=sample(1,880), fine=sample(2,440*std::pow(2.0,1.0/12)), gain=sample(3,440), hp=sample(4,440), lp=sample(5,440);
  std::cout<<"Carrier controls base="<<base<<" octave="<<octave<<" fine="<<fine<<" gain="<<gain<<" HP="<<hp<<" LP="<<lp<<"\n";
  if(octave<base*0.9 || fine<base*0.9 || gain<base*0.48 || gain>base*0.53 || hp>base*0.25 || lp>base*0.3) return 22;
  VoiceFusion stereo,mono,reference; S a,b,c; a.waveform=b.waveform=c.waveform=S::Waveform::Sine; a.blend=b.blend=c.blend=0;
  a.stereoOutput=true; a.carrierPhase=90; b.carrierPhase=90;
  double corr=0, energy=0;
  for(int i=0;i<48000;++i) {
   const float l=stereo.process(0,0,0,a),r=stereo.process(0,0,1,a);
   const float x=mono.process(0,0,0,b),y=reference.process(0,0,0,c);
   if(std::abs(x-y)>1e-7f) return 23;
   if(i>=24000) {corr+=double(l)*r; energy+=double(l)*l;}
  }
  if(std::abs(corr/energy)>0.03) return 24;
  VoiceFusion directA,directB; S normal, altered; normal.source=altered.source=S::Source::Input;
  altered.unison=true; altered.detune=50; altered.unisonBlend=1; altered.stereoSpread=1; altered.subLevel=1; altered.subOctaves=2; altered.carrierOctave=2; altered.carrierFine=100; altered.carrierGainDb=12; altered.carrierHP=1000; altered.carrierLP=3000; altered.carrierPhase=180;
  for(int i=0;i<6000;++i) {
   const float x=0.2f*std::sin(float(i)*0.08f);
   if(std::abs(directA.process(x,0,0,normal)-directB.process(x,0,0,altered))>1e-7f) return 25;
  }
 }
 {
  const auto spectral=[](int octaves,double hz) {
   VoiceFusion v; S s; s.blend=0; s.waveform=S::Waveform::Sine; s.autoMidiNote=69; s.subLevel=1; s.subOctaves=octaves;
   double re=0,im=0;
   for(int i=0;i<48000;++i) {const float y=v.process(0,0,0,s); if(i>=24000) {const double p=6.283185307179586*hz*i/48000;re+=y*std::cos(p);im+=y*std::sin(p);}}
   return std::hypot(re,im);
  };
  const double sub1=spectral(1,220),sub2=spectral(2,110);
  if(sub1<3000 || sub2<3000) {std::cerr<<"Sub oscillator/octave missing\n";return 26;}
  VoiceFusion unchanged,zeroBlend,unison,slow,stereo; S a,b,c,d,e;
  for(auto* x:{&a,&b,&c,&d,&e}) {x->blend=0;x->waveform=S::Waveform::Sine;x->autoMidiNote=69;}
  b.unison=true; b.unisonBlend=0; c.unison=d.unison=e.unison=true;
  c.unisonBlend=d.unisonBlend=e.unisonBlend=1; c.detune=40; d.detune=0;
  e.detune=40; e.stereoOutput=true; e.stereoSpread=1;
  double effect=0,detuneEffect=0,stereoDifference=0;
  for(int i=0;i<48000;++i) {
   const float x=unchanged.process(0,0,0,a), z=zeroBlend.process(0,0,0,b);
   const float u=unison.process(0,0,0,c), v=slow.process(0,0,0,d);
   const float l=stereo.process(0,0,0,e),r=stereo.process(0,0,1,e);
   if(std::abs(x-z)>1e-7f) return 27;
   if(i>=24000) {effect+=double(u-x)*(u-x); detuneEffect+=double(u-v)*(u-v); stereoDifference+=double(l-r)*(l-r);}
  }
  std::cout<<"Unison effect="<<effect<<" detune="<<detuneEffect<<" spread="<<stereoDifference<<" sub="<<sub1<<"/"<<sub2<<"\n";
  if(effect<1 || detuneEffect<1 || stereoDifference<1) return 28;
  VoiceFusion keyboard; S keys; keys.source=S::Source::InternalMidi; keys.blend=0; keys.unison=true; keys.subLevel=1; keyboard.noteOn(60,0.8f);
  double held=0,tail=0;
  for(int i=0;i<18000;++i) {if(i==4000) keyboard.noteOff(60); const float y=keyboard.process(0,0,0,keys); if(!std::isfinite(y)) return 29; if(i>1000&&i<3800) held+=double(y)*y; if(i>16500) tail+=double(y)*y;}
  if(held<1 || tail>held*0.001) return 30;
 }
 {
  const auto energy=[](S s,float velocity,int on,int off) {
   VoiceFusion v; s.source=S::Source::InternalMidi; s.waveform=S::Waveform::Sine; s.blend=0; v.noteOn(69,velocity);
   double sum=0; const int total=on+off, start=std::max(0,total-480);
   for(int i=0;i<total;++i) {if(i==on) v.noteOff(69); const float y=v.process(0,0,0,s); if(i>=start) sum+=double(y)*y;}
   return sum;
  };
  S fast,slow; fast.voiceAttackMs=2; slow.voiceAttackMs=200;
  const double fastAttack=energy(fast,1,960,0),slowAttack=energy(slow,1,960,0);
  S quickDecay,longDecay; quickDecay.voiceAttackMs=longDecay.voiceAttackMs=2; quickDecay.voiceSustain=longDecay.voiceSustain=0.2f; quickDecay.voiceDecayMs=5; longDecay.voiceDecayMs=500;
  const double decayed=energy(quickDecay,1,9600,0),lingering=energy(longDecay,1,9600,0);
  S sustainLow,sustainFull; sustainLow.voiceAttackMs=sustainFull.voiceAttackMs=2; sustainLow.voiceDecayMs=sustainFull.voiceDecayMs=5; sustainLow.voiceSustain=0.25f;
  const double low=energy(sustainLow,1,24000,0),full=energy(sustainFull,1,24000,0);
  S shortRelease,longRelease; shortRelease.voiceReleaseMs=2; longRelease.voiceReleaseMs=200;
  const double shortTail=energy(shortRelease,1,12000,4800),longTail=energy(longRelease,1,12000,4800);
  S fixed,velocity; fixed.velocitySensitivity=0; velocity.velocitySensitivity=1;
  const double fixedEnergy=energy(fixed,0.2f,24000,0),velocityEnergy=energy(velocity,0.2f,24000,0);
  std::cout<<"MIDI envelope attack="<<fastAttack<<"/"<<slowAttack<<" decay="<<decayed<<"/"<<lingering<<" sustain="<<low<<"/"<<full<<" release="<<shortTail<<"/"<<longTail<<" velocity="<<fixedEnergy<<"/"<<velocityEnergy<<"\n";
  if(fastAttack<slowAttack*5 || lingering<decayed*3 || low>full*0.09 || low<full*0.04 || longTail<shortTail*100 || fixedEnergy<velocityEnergy*20) return 31;
  VoiceFusion bent; S bend; bend.source=S::Source::InternalMidi; bend.waveform=S::Waveform::Sine; bend.blend=0; bend.bendRange=12; bent.noteOn(69,1); bent.setPitchWheel(16383,12);
  double re=0,im=0,baseRe=0,baseIm=0; const double target=440*std::pow(2.0,8191.0/8192.0);
  for(int i=0;i<48000;++i) {const double y=bent.process(0,0,0,bend); if(i>=24000) {const double t=6.283185307179586*i/48000; re+=y*std::cos(target*t); im+=y*std::sin(target*t);baseRe+=y*std::cos(440*t);baseIm+=y*std::sin(440*t);}}
  if(std::hypot(re,im)<std::hypot(baseRe,baseIm)*10) return 32;
 }
 {
  const auto render=[](VoiceFusion& v,const S& s,int samples) {double e=0; for(int i=0;i<samples;++i){const float y=v.process(0,0,0,s); if(i>=samples/2)e+=double(y)*y;}return e;};
  S settings; settings.source=S::Source::InternalMidi; settings.waveform=S::Waveform::Sine; settings.blend=0; settings.sustainPedal=true; settings.sostenutoPedal=true;
  VoiceFusion pedal; pedal.noteOn(60,1); render(pedal,settings,6000); pedal.controller(64,127,settings); pedal.noteOff(60);
  const double held=render(pedal,settings,12000); pedal.controller(64,0,settings); const double released=render(pedal,settings,16000);
  if(held<100 || released>held*0.001) {std::cerr<<"Sustain pedal stuck or released early\n";return 33;}
  VoiceFusion selected,reference; selected.noteOn(60,1); reference.noteOn(60,1); render(selected,settings,6000); render(reference,settings,6000);
  selected.controller(66,127,settings); reference.controller(66,127,settings); selected.noteOff(60); reference.noteOff(60);
  selected.noteOn(67,1); render(selected,settings,6000); render(reference,settings,6000); selected.noteOff(67);
  double difference=0,refEnergy=0;
  for(int i=0;i<24000;++i) {const float a=selected.process(0,0,0,settings),b=reference.process(0,0,0,settings); if(i>18000){difference+=double(a-b)*(a-b);refEnergy+=double(b)*b;}}
  if(refEnergy<10 || difference>refEnergy*0.001) {std::cerr<<"Sostenuto captured later note\n";return 34;}
  selected.controller(121,0,settings); if(render(selected,settings,16000)>0.01) {std::cerr<<"Reset controllers left pedal note held\n";return 35;}
  VoiceFusion plain,soft,press; S expr=settings; expr.softDepth=1; expr.pressureDepth=1;
  plain.noteOn(60,1); soft.controller(67,127,expr); soft.noteOn(60,1); press.setChannelPressure(127); press.noteOn(60,1);
  const double base=render(plain,expr,16000),softEnergy=render(soft,expr,16000),pressureEnergy=render(press,expr,16000);
  if(softEnergy>base*0.3 || softEnergy<base*0.2 || pressureEnergy<base*3.8 || pressureEnergy>base*4.2) return 36;
  VoiceFusion fixed,wheel; S mod=settings; mod.unison=true; mod.unisonBlend=0; mod.wheelToUnison=1; mod.detune=40;
  fixed.noteOn(60,1); wheel.noteOn(60,1); wheel.controller(1,127,mod); double changed=0;
  for(int i=0;i<24000;++i) {const double a=fixed.process(0,0,0,mod),b=wheel.process(0,0,0,mod); if(i>12000) changed+=(a-b)*(a-b);}
  if(changed<10) return 37;
  VoiceFusion instant,slow,neutral; S fast=settings,slowSettings=settings,baseSettings=settings; fast.bendRange=slowSettings.bendRange=baseSettings.bendRange=12; fast.bendSlewMs=0; slowSettings.bendSlewMs=200;
  for(auto* v:{&instant,&slow,&neutral}) v->noteOn(69,1);
  for(int i=0;i<6000;++i) {instant.process(0,0,0,fast);slow.process(0,0,0,slowSettings);neutral.process(0,0,0,baseSettings);}
  instant.setPitchWheel(16383,12); slow.setPitchWheel(16383,12); double fastDiff=0,slowDiff=0;
  for(int i=0;i<1000;++i) {const double a=instant.process(0,0,0,fast),b=slow.process(0,0,0,slowSettings),c=neutral.process(0,0,0,baseSettings);fastDiff+=(a-c)*(a-c);slowDiff+=(b-c)*(b-c);}
  std::cout<<"Pedal held="<<held<<" released="<<released<<" soft="<<softEnergy/base<<" pressure="<<pressureEnergy/base<<" wheel="<<changed<<" bend="<<fastDiff<<"/"<<slowDiff<<"\n";
  if(fastDiff<10 || slowDiff>fastDiff*0.7) return 38;
  VoiceFusion disabled; S noPedal=settings; noPedal.sustainPedal=false; disabled.noteOn(60,1); render(disabled,noPedal,6000); disabled.controller(64,127,noPedal); disabled.noteOff(60);
  if(render(disabled,noPedal,16000)>0.01) return 39;
 }
 {
  S s; s.source=S::Source::InternalMidi; s.waveform=S::Waveform::Sine; s.blend=0; s.sustainPedal=true;
  const auto run=[](VoiceFusion& v,const S& settings,int n) {double e=0;for(int i=0;i<n;++i){const float y=v.process(0,0,0,settings);if(i>n/2)e+=double(y)*y;}return e;};
  VoiceFusion retrigger,quiet;
  retrigger.noteOn(60,1); run(retrigger,s,6000); retrigger.noteOff(60); run(retrigger,s,100);
  retrigger.controller(64,127,s); retrigger.noteOn(60,0.1f); retrigger.noteOff(60);
  quiet.controller(64,127,s); quiet.noteOn(60,0.1f); quiet.noteOff(60);
  const double actual=run(retrigger,s,48000), expected=run(quiet,s,48000);
  if(actual>expected*1.5) {std::cerr<<"Pedal revived a released voice\n";return 40;}
  VoiceFusion all; all.noteOn(60,1); run(all,s,6000); all.controller(64,127,s); all.allNotesOff(false);
  if(run(all,s,8000)<100) {std::cerr<<"All Notes Off bypassed sustain\n";return 41;}
  all.controller(64,0,s); if(run(all,s,16000)>0.01) return 42;
 }
 {
  const auto carrierPass=[](float pass,float lp) {
   VoiceFusion v; S s; s.waveform=S::Waveform::Sine; s.autoMidiNote=84; s.blend=1; s.carrierPass=pass; s.carrierPassLP=lp;
   double e=0; for(int i=0;i<48000;++i) {const float y=v.process(0,0,0,s);if(i>=24000)e+=double(y)*y;} return e;
  };
  const double silent=carrierPass(0,0), raw=carrierPass(1,0), low=carrierPass(1,100);
  if(silent>1e-8 || raw<100 || low>raw*0.1) {std::cerr<<"Carrier pass or lowpass failed\n";return 41;}
  const auto modRatio=[](double frequency,int mode,bool carrierPresent) {
   VoiceFusion v; S s; s.source=S::Source::Sidechain; s.sidechainPresent=true; s.modPass=1; s.modHighpass=100; s.blend=1; s.passContour=mode; s.passContourDepth=1;
   double re=0,im=0; for(int i=0;i<48000;++i) {const double t=6.283185307179586*frequency*i/48000;const float y=v.process(float(0.1*std::sin(t)),carrierPresent?0.8f:0.0f,0,s);if(i>=24000){re+=y*std::cos(t);im+=y*std::sin(t);}}return std::hypot(re,im);
  };
  const double highRatio=modRatio(8000,1,false)/modRatio(8000,0,false),lowRatio=modRatio(200,1,false)/modRatio(200,0,false);
  const double carrierOff=modRatio(8000,2,false),carrierOn=modRatio(8000,2,true);
  if(highRatio<lowRatio*2 || carrierOn<carrierOff*10+1) {std::cerr<<"Pass contour routing failed\n";return 42;}
  const auto noiseEnergy=[](int contour,double inputHz,float carrier) {
   VoiceFusion v; S s; s.source=S::Source::Sidechain; s.sidechainPresent=true; s.blend=0; s.noiseMix=1; s.noiseContour=contour;
   double sum=0,squares=0;int count=0;for(int i=0;i<48000;++i){const float x=inputHz>0 ? float(0.2*std::sin(6.283185307179586*inputHz*i/48000)) : 0;const float y=v.process(x,carrier,0,s);if(i>=24000){sum+=y;squares+=double(y)*y;++count;}}return squares-sum*sum/count;
  };
  const double highNoise=noiseEnergy(1,8000,0),lowNoise=noiseEnergy(1,200,0);
  const double silentCarrier=noiseEnergy(2,0,0),activeCarrier=noiseEnergy(2,0,0.8f);
  if(highNoise<lowNoise*4 || activeCarrier<silentCarrier*10+1) {std::cerr<<"Noise contour routing failed\n";return 43;}
  const auto noiseBin=[](float cutoff) {
   VoiceFusion v; S s; s.source=S::Source::Sidechain; s.sidechainPresent=true; s.blend=0; s.noiseMix=1; s.noiseCutoff=cutoff;
   double re=0,im=0;for(int i=0;i<96000;++i){const float y=v.process(0,0,0,s);if(i>=48000){const double t=6.283185307179586*1000*i/48000;re+=y*std::cos(t);im+=y*std::sin(t);}}return std::hypot(re,im);
  };
  const double lowCut=noiseBin(500),highCut=noiseBin(8000);
  std::cout<<"Carrier pass="<<raw<<" LP="<<low<<" mod ratios="<<highRatio<<"/"<<lowRatio<<" noise="<<highNoise<<"/"<<lowNoise<<" HP="<<lowCut<<"/"<<highCut<<"\n";
  if(lowCut<highCut*3) {std::cerr<<"Noise cutoff has insufficient effect\n";return 44;}
 }
 {
  VoiceFusion pass,noise; S a,b; a.source=b.source=S::Source::Sidechain; a.sidechainPresent=b.sidechainPresent=true;
  a.modPass=1; a.modHighpass=100; a.passContour=2; a.passContourDepth=1; a.blend=1;
  b.noiseMix=1; b.noiseContour=2; b.blend=0;
  for(int i=0;i<1200;++i) {
   const float input=0.2f*std::sin(float(i)*6.28318530718f*8000/48000);
   if(std::abs(pass.process(input,0,0,a))>1e-7f || std::abs(noise.process(0,0,0,b))>1e-7f) {
    std::cerr<<"Carrier contour leaked on startup\n";return 45;
   }
  }
 }
 std::cout<<"Quality tests passed\n";
}

























