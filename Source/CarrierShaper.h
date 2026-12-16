#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Single audio-thread owner. Stereo calls are interleaved, channel 0 first.
class CarrierShaper {
public:
 struct Settings {float drive=0,fold=0,crush=0,rate=0,ring=0,ringHz=80;};
 void prepare(double sr) noexcept {
  sampleRate=std::isfinite(sr) && sr>=8000 && sr<=384000 ? sr : 48000;
  smoothing=float(1-std::exp(-1/(0.01*sampleRate)));channels={};drive=fold=crush=rate=ring=0;ringHz=80;set({});
 }
 // Called only when a mono stream gains a right channel.
 void copyMonoToRight() noexcept {channels[1]=channels[0];}
 void set(const Settings& s) noexcept {
  const auto unit=[](float x){return std::clamp(std::isfinite(x)?x:0.0f,0.0f,1.0f);};
  targetDrive=unit(s.drive);targetFold=unit(s.fold);targetCrush=unit(s.crush);targetRate=unit(s.rate);targetRing=unit(s.ring);
  targetRingHz=std::clamp(std::isfinite(s.ringHz)?s.ringHz:80.0f,0.0f,float(std::min(2000.0,sampleRate*0.4)));
 }
 float process(float x,int ch) noexcept {
  if(ch<0 || ch>=2)return 0;
  x=std::isfinite(x)?x:0;
  if(ch==0){const auto step=[this](float& value,float target){value+=smoothing*(target-value);if(std::abs(value-target)<1.0e-6f)value=target;};step(drive,targetDrive);step(fold,targetFold);step(crush,targetCrush);step(rate,targetRate);step(ring,targetRing);step(ringHz,targetRingHz);}
  auto& c=channels[std::size_t(ch)];
  if(drive==0 && fold==0 && crush==0 && rate==0 && ring==0) {
   c.held=x;c.count=0;c.phase+=double(ringHz)/sampleRate;if(c.phase>=1.0)c.phase-=1.0;return x;
  }
  x=std::clamp(x,-16.0f,16.0f);
  if(drive>0){const float k=1+7*drive;const float shaped=std::tanh(k*x)/std::tanh(k);x+=drive*(shaped-x);}
  if(fold>0){const float scaled=x*(1+6*fold);float v=std::fmod(scaled+1.0f,4.0f);if(v<0)v+=4;const float shaped=v<=2 ? v-1 : 3-v;x+=fold*(shaped-x);}
  if(crush>0){const float steps=std::exp2(15.0f-12.0f*crush);const float quantized=std::round(x*steps)/steps;x+=crush*(quantized-x);}
  const int period=1+int(std::round(31.0f*rate));
  if(c.count<=0){c.held=x;c.count=period;}--c.count;
  if(rate>0)x+=rate*(c.held-x);
  if(ring>0)x*=1.0f-ring+ring*float(std::sin(c.phase*6.283185307179586));
  c.phase+=double(ringHz)/sampleRate;if(c.phase>=1.0)c.phase-=1.0;
  return std::isfinite(x)?x:0;
 }
private:
 struct Channel {double phase=0;int count=0;float held=0;};
 double sampleRate=48000;std::array<Channel,2> channels{};float smoothing=0;
 float drive=0,fold=0,crush=0,rate=0,ring=0,ringHz=80;
 float targetDrive=0,targetFold=0,targetCrush=0,targetRate=0,targetRing=0,targetRingHz=80;
};
