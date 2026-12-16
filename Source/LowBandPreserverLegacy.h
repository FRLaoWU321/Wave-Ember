#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Audio-thread-owned complementary low-band blend. Calls are interleaved:
// channel 0 updates the shared smoothing once, followed by channel 1.
class LowBandPreserverLegacy {
public:
 void prepare(double sampleRate) noexcept {
  rate=std::isfinite(sampleRate) && sampleRate>=8000 && sampleRate<=384000 ? sampleRate : 48000.0;
  smoothing=float(1.0-std::exp(-1.0/(0.02*rate)));
  correlationSmoothing=float(1.0-std::exp(-1.0/(0.12*rate)));
  amount=targetAmount=0;polarity=targetPolarity=1;coefficient=targetCoefficient=coefficientFor(120.0f);dryLow={};wetLow={};baseLow={};decisionDryLow={};correlation={};dryPower={};basePower={};automatic=false;decisionAvailable=false;channelCount=1;pendingPolarity=0;pendingSamples=0;quietSamples=0;signalActive={};
 }
 void set(float requestedAmount,float cutoffHz,bool inverted=false,bool autoSelect=false,int channels=1) noexcept {
  if(autoSelect && !automatic) {decisionAvailable=false;pendingPolarity=0;pendingSamples=0;quietSamples=0;}
  const int nextChannels=channels>1 ? 2 : 1;
  if(nextChannels!=channelCount) {
   // A new right channel inherits the mono filter history, but never the
   // dormant right channel's old polarity evidence.
   if(nextChannels==2) {dryLow[1]=dryLow[0];wetLow[1]=wetLow[0];baseLow[1]=baseLow[0];decisionDryLow[1]=decisionDryLow[0];}
   else {dryLow[1]=0.0f;wetLow[1]=0.0f;baseLow[1]=0.0f;decisionDryLow[1]=0.0f;}
   correlation[1]=dryPower[1]=basePower[1]=0.0f;signalActive[1]=false;
  }
  automatic=autoSelect;channelCount=nextChannels;manualPolarity=inverted ? -1.0f : 1.0f;
  if(!automatic) targetPolarity=manualPolarity;
  targetAmount=std::clamp(std::isfinite(requestedAmount)?requestedAmount:0.0f,0.0f,1.0f);
  if(targetAmount==0.0f) {decisionAvailable=false;pendingPolarity=0;pendingSamples=0;quietSamples=0;}
  const float cutoff=std::clamp(std::isfinite(cutoffHz)?cutoffHz:120.0f,40.0f,300.0f);
  targetCoefficient=coefficientFor(cutoff);
 }
 float process(float dry,float wet,int channel,float wetMix=1.0f,float wetGain=1.0f) noexcept {
  if(channel<0 || channel>=2)return 0;
  const float safeDry=std::isfinite(dry)?std::clamp(dry,-16.0f,16.0f):0.0f;
  const float safeWet=std::isfinite(wet)?std::clamp(wet,-16.0f,16.0f):0.0f;
  // A wet tail can outlive the input; it must not confirm stale evidence
  // about the polarity of the preserved input low band.
  signalActive[std::size_t(channel)]=std::abs(safeDry)>1.0e-9f;
  if(channel==0) {
   const bool active=signalActive[0] || (channelCount>1 && signalActive[1]);
   if(active) quietSamples=0; else if(quietSamples<int(rate*.002)) ++quietSamples;
   if(quietSamples>=int(rate*.002)){pendingPolarity=0;pendingSamples=0;}
   if(automatic && targetAmount>0.0f) {const float evidence=channelCount>1 ? 0.5f*(correlation[0]+correlation[1]) : correlation[0];
    const float dPower=channelCount>1 ? 0.5f*(dryPower[0]+dryPower[1]) : dryPower[0];
    const float hPower=channelCount>1 ? 0.5f*(basePower[0]+basePower[1]) : basePower[0];
    // Hold the last direction in a 5% normalized correlation deadband.
    // It rejects filter ripple when both polarities have almost equal energy.
    // Evidence is a product of two signals, so the absolute floor must allow
    // quiet recordings while still leaving exact silence undecided.
    if(active && std::abs(evidence)>1.0e-12f && evidence*evidence>0.0025f*dPower*hPower) {
     const int candidate=evidence>0 ? 1 : -1;
     if(candidate!=pendingPolarity){pendingPolarity=candidate;pendingSamples=0;}
     if(pendingSamples<int(rate*0.03))++pendingSamples;
     if(pendingSamples>=int(rate*0.03)){targetPolarity=float(candidate);decisionAvailable=true;}
    } else if(active) {pendingPolarity=0;pendingSamples=0;}}
   polarity+=smoothing*(targetPolarity-polarity);amount+=smoothing*(targetAmount-amount);coefficient+=smoothing*(targetCoefficient-coefficient);if(targetAmount==0 && amount<1e-6f)amount=0;}
  auto& d=dryLow[std::size_t(channel)];auto& w=wetLow[std::size_t(channel)];
  d+=coefficient*(safeDry-d);
  // A different carrier must not overwrite Direct history while preservation
  // is disabled. Fade that history away so old carrier noise cannot revive.
  if(targetAmount>0.0f) w+=coefficient*(safeWet-w);
  else {w+=smoothing*(0.0f-w);if(std::abs(w)<1.0e-7f)w=0.0f;}
  const auto index=std::size_t(channel);const float high=safeWet-amount*w;
  const float mix=std::clamp(std::isfinite(wetMix)?wetMix:1.0f,0.0f,1.0f);
  const float gain=std::clamp(std::isfinite(wetGain)?wetGain:1.0f,0.0f,16.0f);
  // Choose the low-band sign for the signal the listener will actually hear.
  // The dry contribution can reverse the optimal polarity at partial wet mix.
  const float base=(1.0f-mix)*safeDry+mix*gain*high;
  auto& c=correlation[index];
  if(targetAmount>0.0f) {
   // Compare the preserved low band with the same low-frequency portion of
   // the audible mix, so unrelated upper transients cannot flip its sign.
   auto& lowBase=baseLow[index];lowBase+=coefficient*(base-lowBase);
   auto& lowDry=decisionDryLow[index];lowDry+=coefficient*(d-lowDry);
   // Partial phase matching reduces half-wet crossover cancellation. At full
   // wet, retain the earlier detector response to avoid excess polarity
   // changes on transient material; interpolate smoothly between the two.
   const float matching=0.25f+0.5f*std::clamp(4.0f*(1.0f-mix),0.0f,1.0f);
   const float decisionDry=d+matching*(lowDry-d);
   c+=correlationSmoothing*(decisionDry*lowBase-c);
   dryPower[index]+=correlationSmoothing*(decisionDry*decisionDry-dryPower[index]);
   basePower[index]+=correlationSmoothing*(lowBase*lowBase-basePower[index]);
  } else {
   // Another carrier can have a different phase relationship. Keep the last
   // audible decision, but discard evidence gathered while LOW KEEP is off.
   c=dryPower[index]=basePower[index]=baseLow[index]=decisionDryLow[index]=0.0f;
  }
  if(amount==0.0f)return std::isfinite(wet)?wet:0.0f;
  const float result=(std::isfinite(wet)?wet:0.0f)+amount*(polarity*d-w);
  return std::isfinite(result)?result:0.0f;
 }
 // 0: waiting/off, 1: normal, 2: inverted, 3: transitioning. Audio thread only.
 int autoPolarityStatus() const noexcept {if(!automatic || amount<0.005f || !decisionAvailable)return 0;if(std::abs(polarity-targetPolarity)>0.05f)return 3;return targetPolarity>0 ? 1 : 2;}
private:
 float coefficientFor(float hz) const noexcept {return float(1.0-std::exp(-6.283185307179586*double(hz)/rate));}
 double rate=48000.0;float smoothing=0,amount=0,targetAmount=0,coefficient=0,targetCoefficient=0,polarity=1,targetPolarity=1;
 float correlationSmoothing=0,manualPolarity=1;bool automatic=false,decisionAvailable=false;int channelCount=1,pendingPolarity=0,pendingSamples=0,quietSamples=0;
 std::array<bool,2> signalActive{};
 std::array<float,2> dryLow{},wetLow{},baseLow{},decisionDryLow{},correlation{},dryPower{},basePower{};
};
