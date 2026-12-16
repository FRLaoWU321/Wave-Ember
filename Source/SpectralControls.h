#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Preallocated analysis conditioning and wet-signal controls, owned by audio thread.
class SpectralControls {
public:
 struct Settings { float gainDb=0,highpass=0,lowpass=0,drive=0,transient=0,width=1; float transientCutoff=2000,transientRelease=80,transientSensitivity=6,unvoicedMix=0,unvoicedCutoff=4000,unvoicedThreshold=0.5f; };
 void prepare(double sr) noexcept {
  rate=(std::isfinite(sr) && sr>=8000 && sr<=384000) ? sr : 48000;
  smooth=float(1-std::exp(-1/(0.02*rate))); fast=float(1-std::exp(-1/(0.002*rate))); slow=float(1-std::exp(-1/(0.080*rate)));
  transientAlpha=alpha(2000); unvoicedAlpha=alpha(4000); detailEnv=float(1-std::exp(-1/(0.01*rate))); detailAttack=float(1-std::exp(-1/(0.005*rate))); detailRelease=float(1-std::exp(-1/(0.08*rate)));
  hpAlpha=alpha(30); lpAlpha=alpha(18000); states={}; firstAnalysis=firstOutput=true; outputChannels=analysisChannels=0; gain=1; hpMix=lpMix=drive=transient=unvoiced=0; sensitivity=6; threshold=0.5f; width=1; set({});
 }
 void set(const Settings& s) noexcept {
  const auto bounded=[](float x,float lo,float hi,float fallback) {return std::clamp(std::isfinite(x)?x:fallback,lo,hi);};
  targetGain=std::pow(10.0f,bounded(s.gainDb,-24,24,0)/20.0f);
  const float hp=bounded(s.highpass,0,12000,0), lp=bounded(s.lowpass,0,20000,0);
  targetHp=hp>0 ? 1.0f : 0.0f; targetLp=lp>0 ? 1.0f : 0.0f;
  targetHpAlpha=alpha(hp>0 ? hp : 30); targetLpAlpha=alpha(lp>0 ? lp : 18000);
  targetDrive=bounded(s.drive,0,1,0); targetTransient=bounded(s.transient,0,1,0); targetWidth=bounded(s.width,0,2,1);
  targetTransientAlpha=alpha(bounded(s.transientCutoff,500,10000,2000));
  targetSlow=float(1-std::exp(-1/(0.001*bounded(s.transientRelease,20,400,80)*rate)));
  targetSensitivity=bounded(s.transientSensitivity,1,12,6); targetUnvoiced=bounded(s.unvoicedMix,0,1,0);
  targetUnvoicedAlpha=alpha(bounded(s.unvoicedCutoff,1000,12000,4000)); targetThreshold=bounded(s.unvoicedThreshold,0.1f,1.0f,0.5f);
 }
 // Call on the audio thread before analysis when the main layout changes.
 void setAnalysisChannels(int channels) noexcept {
  if(analysisChannels==1 && channels>1) {states[1].hp=states[0].hp;states[1].lp=states[0].lp;}
  analysisChannels=std::clamp(channels,0,2);
 }
 float analysis(float input,int ch) noexcept {
  if(ch<0 || ch>1) return 0;
  input=std::isfinite(input)?std::clamp(input,-16.0f,16.0f):0;
  if(firstAnalysis) {
   gain=targetGain;hpMix=targetHp;lpMix=targetLp;drive=targetDrive;
   hpAlpha=targetHpAlpha;lpAlpha=targetLpAlpha;firstAnalysis=false;
  }
  if(ch==0) { gain+=smooth*(targetGain-gain); hpMix+=smooth*(targetHp-hpMix); lpMix+=smooth*(targetLp-lpMix); drive+=smooth*(targetDrive-drive); hpAlpha+=smooth*(targetHpAlpha-hpAlpha); lpAlpha+=smooth*(targetLpAlpha-lpAlpha); }
  auto& c=states[std::size_t(ch)];
  c.hp+=hpAlpha*(input-c.hp); float x=input-hpMix*c.hp;
  c.lp+=lpAlpha*(x-c.lp); x+=lpMix*(c.lp-x); x*=gain;
  if(drive>0) x+=drive*(std::tanh(2*x)*0.5f-x);
  return std::isfinite(x)?x:0;
 }
 void output(float dryL,float dryR,float& wetL,float& wetR,int channels) noexcept {
  if(outputChannels==1 && channels>1) {
   // The former mono stream becomes the starting history for the new right
   // channel. Do not copy analysis filters or link normal stereo processing.
   auto& l=states[0];auto& r=states[1];
   r.transientLow=l.transientLow;r.envFast=l.envFast;r.envSlow=l.envSlow;
   r.unvoicedLow=l.unvoicedLow;r.fullEnv=l.fullEnv;r.detailEnv=l.detailEnv;r.detailGate=l.detailGate;
  }
  outputChannels=std::clamp(channels,0,2);
  // Start from the recalled output settings; smooth only subsequent edits.
  if(firstOutput){width=targetWidth;unvoiced=targetUnvoiced;unvoicedAlpha=targetUnvoicedAlpha;threshold=targetThreshold;
   transient=targetTransient;transientAlpha=targetTransientAlpha;slow=targetSlow;sensitivity=targetSensitivity;firstOutput=false;}
  transient+=smooth*(targetTransient-transient); width+=smooth*(targetWidth-width);
  transientAlpha+=smooth*(targetTransientAlpha-transientAlpha); slow+=smooth*(targetSlow-slow); sensitivity+=smooth*(targetSensitivity-sensitivity);
  unvoiced+=smooth*(targetUnvoiced-unvoiced); unvoicedAlpha+=smooth*(targetUnvoicedAlpha-unvoicedAlpha); threshold+=smooth*(targetThreshold-threshold);
  const float inputs[2]={std::isfinite(dryL)?std::clamp(dryL,-16.0f,16.0f):0,std::isfinite(dryR)?std::clamp(dryR,-16.0f,16.0f):0};
  float add[2]{};
  for(int ch=0;ch<channels && ch<2;++ch) {
   auto& c=states[std::size_t(ch)]; c.transientLow+=transientAlpha*(inputs[ch]-c.transientLow);
   const float high=inputs[ch]-c.transientLow, magnitude=std::abs(high);
   c.envFast+=fast*(magnitude-c.envFast); c.envSlow+=slow*(magnitude-c.envSlow);
   add[ch]=high*transient*std::clamp(sensitivity*(c.envFast-c.envSlow),0.0f,1.0f);
   // Broadband ratio detector: a tunable approximation for noisy high-frequency
   // input, not phoneme classification. Filters stay warm when amount is zero.
   c.unvoicedLow+=unvoicedAlpha*(inputs[ch]-c.unvoicedLow);
   const float detail=inputs[ch]-c.unvoicedLow;
   c.fullEnv+=detailEnv*(std::abs(inputs[ch])-c.fullEnv); c.detailEnv+=detailEnv*(std::abs(detail)-c.detailEnv);
   const float ratio=c.detailEnv/(c.fullEnv+1.0e-6f);
   const float gate=std::clamp((ratio-threshold)*4.0f,0.0f,1.0f);
   c.detailGate+=(gate>c.detailGate ? detailAttack : detailRelease)*(gate-c.detailGate);
   add[ch]+=detail*unvoiced*c.detailGate;
  }
  wetL+=add[0]; if(channels>1) { wetR+=add[1]; if(width!=1.0f) {const float mid=0.5f*(wetL+wetR), side=0.5f*(wetL-wetR)*width; wetL=mid+side; wetR=mid-side;} }
 }
private:
 struct Channel {float hp=0,lp=0,transientLow=0,envFast=0,envSlow=0,unvoicedLow=0,fullEnv=0,detailEnv=0,detailGate=0;};
 float alpha(float frequency) const noexcept {return float(1-std::exp(-6.283185307179586*std::min(double(frequency),rate*0.45)/rate));}
 double rate=48000; std::array<Channel,2> states{}; bool firstAnalysis=true,firstOutput=true; int outputChannels=0,analysisChannels=0;
 float smooth=0,fast=0,slow=0,transientAlpha=0,hpAlpha=0,lpAlpha=0;
 float targetHpAlpha=0,targetLpAlpha=0;
 float targetTransientAlpha=0,targetSlow=0,sensitivity=6,targetSensitivity=6;
 float unvoiced=0,targetUnvoiced=0,unvoicedAlpha=0,targetUnvoicedAlpha=0,threshold=0.5f,targetThreshold=0.5f;
 float detailEnv=0,detailAttack=0,detailRelease=0;
 float gain=1,hpMix=0,lpMix=0,drive=0,transient=0,width=1;
 float targetGain=1,targetHp=0,targetLp=0,targetDrive=0,targetTransient=0,targetWidth=1;
};
