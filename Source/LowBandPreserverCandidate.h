#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Audio-thread-owned complementary low-band blend. Calls are interleaved:
// channel 0 updates the shared smoothing once, followed by channel 1.
class LowBandPreserverCandidate {
public:
 void prepare(double sampleRate) noexcept {
  rate=std::isfinite(sampleRate) && sampleRate>=8000 && sampleRate<=384000 ? sampleRate : 48000.0;
  smoothing=float(1.0-std::exp(-1.0/(0.02*rate)));
  rapidPolaritySmoothing=float(1.0-std::exp(-1.0/(0.008*rate)));
  mixSpeedRelease=float(1.0-std::exp(-1.0/(0.055*rate)));
  correlationSmoothing=float(1.0-std::exp(-1.0/(0.12*rate)));protectionSmoothing=float(1.0-std::exp(-1.0/(0.02*rate)));subCoefficient=targetSubCoefficient=coefficientFor(70.0f);
  amount=targetAmount=0;polarity=targetPolarity=1;coefficient=targetCoefficient=coefficientFor(120.0f);dryLow={};wetLow={};baseLow={};decisionDryLow={};correlation={};dryPower={};basePower={};automatic=false;decisionAvailable=false;channelCount=1;pendingPolarity=0;pendingSamples=0;quietSamples=0;signalActive={}; lastMix=1; mixSpeed=0; mixInitialized=false; safeNormal={};safeInverse={};safeNormalFilter={};safeInverseFilter={};safeDryFilter2={};safeNormalFilter2={};safeInverseFilter2={};safeDryPower={};safeNormalCross={};safeInverseCross={}; subDry={};dryComponent={};wetComponent={};dryEvidence={};wetEvidence={};dryComponentPower={};wetComponentPower={};crossPower={};
 }
 void set(float requestedAmount,float cutoffHz,bool inverted=false,bool autoSelect=false,int channels=1) noexcept {
  if(autoSelect && !automatic) {decisionAvailable=false;pendingPolarity=0;pendingSamples=0;quietSamples=0;}
  const int nextChannels=channels>1 ? 2 : 1;
  if(nextChannels!=channelCount) {
   // A new right channel inherits the mono filter history, but never the
   // dormant right channel's old polarity evidence.
   if(nextChannels==2) {subDry[1]=subDry[0];dryComponent[1]=dryComponent[0];wetComponent[1]=wetComponent[0];dryLow[1]=dryLow[0];wetLow[1]=wetLow[0];baseLow[1]=baseLow[0];decisionDryLow[1]=decisionDryLow[0];}
   else {subDry[1]=0.0f;dryComponent[1]=wetComponent[1]=0.0f;dryLow[1]=0.0f;wetLow[1]=0.0f;baseLow[1]=0.0f;decisionDryLow[1]=0.0f;}
   safeNormalFilter[1]=safeNormalFilter[0];safeInverseFilter[1]=safeInverseFilter[0];safeDryFilter2[1]=safeDryFilter2[0];safeNormalFilter2[1]=safeNormalFilter2[0];safeInverseFilter2[1]=safeInverseFilter2[0];safeNormal[1]=safeInverse[1]=safeDryPower[1]=safeNormalCross[1]=safeInverseCross[1]=0;correlation[1]=dryPower[1]=basePower[1]=0.0f;signalActive[1]=false;dryEvidence[1]=wetEvidence[1]=dryComponentPower[1]=wetComponentPower[1]=crossPower[1]=0;
  }
  automatic=autoSelect;channelCount=nextChannels;manualPolarity=inverted ? -1.0f : 1.0f;
  if(!automatic) targetPolarity=manualPolarity;
  targetAmount=std::clamp(std::isfinite(requestedAmount)?requestedAmount:0.0f,0.0f,1.0f);
  if(targetAmount==0.0f) {decisionAvailable=false;pendingPolarity=0;pendingSamples=0;quietSamples=0;}
  const float cutoff=std::clamp(std::isfinite(cutoffHz)?cutoffHz:120.0f,40.0f,300.0f);
  targetCoefficient=coefficientFor(cutoff);targetSubCoefficient=coefficientFor(std::min(70.0f,cutoff*(70.0f/120.0f)));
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
    const auto energy=[&](int ch,bool inv){const auto j=std::size_t(ch);const float mix=lastMix;const float dry=1-mix;return std::max(0.0f,dry*dry*safeDryPower[j]+mix*mix*(inv?safeInverse[j]:safeNormal[j])+2*dry*mix*(inv?safeInverseCross[j]:safeNormalCross[j]));};
    const float n0=energy(0,false),i0=energy(0,true);
    const float n1=channelCount>1?energy(1,false):0.0f,i1=channelCount>1?energy(1,true):0.0f;
    const float normal=n0+n1,inverse=i0+i1;
    bool protect=normal>1.0e-12f && inverse<normal*0.25f;
    // Apply the activity floor to the recoverable energy. The quieter
    // candidate can be a true null, which is exactly what we need to catch.
    const auto losesBass=[](float quieter,float louder,float ratio=0.25f) noexcept {
     return louder>1.0e-12f && quieter<louder*ratio;
    };
    // Keep the linked blend through small changes around the entry threshold.
    // Clear it when either channel no longer has a meaningful polarity loss.
    const float conflictRatio=decisionAvailable && targetPolarity==0.0f ? 0.35f : 0.25f;
    const bool conflict=channelCount>1 &&
      ((losesBass(i0,n0,conflictRatio) && losesBass(n1,i1,conflictRatio)) ||
       (losesBass(i1,n1,conflictRatio) && losesBass(n0,i0,conflictRatio)));
    if(channelCount>1) {
     const bool unsafe=losesBass(i0,n0)||losesBass(i1,n1);
     const bool safe=n0>=i0*0.25f && n1>=i1*0.25f;
     protect=protect || (unsafe && safe);
    }
    const bool confident=std::abs(evidence)>1.0e-12f && evidence*evidence>0.0025f*dPower*hPower;
    // A previous stereo compromise must not remain latched after the
    // conflict disappears and correlation happens to sit in the deadband.
    const bool leaveCompromise=targetPolarity==0.0f && !conflict && normal+inverse>1.0e-12f;
    if(active && (confident || conflict || (protect && targetPolarity<0.0f) || leaveCompromise)) {
     int candidate=conflict ? 0 : protect ? 1 : leaveCompromise ? (normal>=inverse*0.5f ? 1 : -1) : (evidence>0 ? 1 : -1);
     if(candidate!=pendingPolarity){pendingPolarity=candidate;pendingSamples=0;}
     // Give an inversion more time to complete within very fast MIX sweeps.
     // Returning to normal and entering or leaving a stereo blend keep the
     // standard confirmation window.
     const float veryFastMix=candidate==-1 && targetPolarity>0.0f
       ? std::clamp((mixSpeed-6.0f)/4.0f,0.0f,1.0f) : 0.0f;
     const int confirmation=int(rate*(.03-.014*veryFastMix));
     if(pendingSamples<int(rate*.03))++pendingSamples;
     if(pendingSamples>=confirmation){targetPolarity=float(candidate);decisionAvailable=true;}
    } else if(active) {pendingPolarity=0;pendingSamples=0;}}
   // At fast MIX speeds, reduce the time spent between confirmed polarities.
   // Leave the decision window and the static-MIX transition time intact.
   const float rapidMix=automatic ? rapidMixWeight() : 0.0f;
   const float polaritySmoothing=smoothing+rapidMix*(rapidPolaritySmoothing-smoothing);
   polarity+=polaritySmoothing*(targetPolarity-polarity);amount+=smoothing*(targetAmount-amount);coefficient+=smoothing*(targetCoefficient-coefficient);subCoefficient+=smoothing*(targetSubCoefficient-subCoefficient);if(targetAmount==0 && amount<1e-6f)amount=0;}
  auto& d=dryLow[std::size_t(channel)];auto& w=wetLow[std::size_t(channel)];
  d+=coefficient*(safeDry-d);auto& sub=subDry[std::size_t(channel)];sub+=subCoefficient*(d-sub);
  // A different carrier must not overwrite Direct history while preservation
  // is disabled. Fade that history away so old carrier noise cannot revive.
  if(targetAmount>0.0f) w+=coefficient*(safeWet-w);
  else {w+=smoothing*(0.0f-w);if(std::abs(w)<1.0e-7f)w=0.0f;}
  const auto index=std::size_t(channel);const float high=safeWet-amount*w;
  const float mix=std::clamp(std::isfinite(wetMix)?wetMix:1.0f,0.0f,1.0f);
  const float gain=std::clamp(std::isfinite(wetGain)?wetGain:1.0f,0.0f,16.0f);
  // Choose the low-band sign for the signal the listener will actually hear.
  // The dry contribution can reverse the optimal polarity at partial wet mix.
  auto& c=correlation[index];
  if(channel==0) {
   // Measure the speed of the smoothed MIX in full-range sweeps per second.
   // Ignore the initial value and cap single-sample jumps in the estimate.
   const float speed=mixInitialized ? std::min(std::abs(mix-lastMix)*float(rate),20.0f) : 0.0f;
   // Ease out of fast-MIX protection as curved automation slows at its ends.
   mixSpeed+=(speed>mixSpeed ? smoothing : mixSpeedRelease)*(speed-mixSpeed);
   lastMix=mix;
   mixInitialized=true;
  }
  const float normalWet=gain*(high+amount*d), inverseWet=gain*(high+amount*(d-2*sub));
  auto& normalLow=safeNormalFilter[index];auto& inverseLow=safeInverseFilter[index];
  normalLow+=coefficient*(normalWet-normalLow);inverseLow+=coefficient*(inverseWet-inverseLow);
  auto& dryLow2=safeDryFilter2[index];auto& normalLow2=safeNormalFilter2[index];auto& inverseLow2=safeInverseFilter2[index];
  dryLow2+=coefficient*(d-dryLow2);normalLow2+=coefficient*(normalLow-normalLow2);inverseLow2+=coefficient*(inverseLow-inverseLow2);
  safeDryPower[index]+=protectionSmoothing*(dryLow2*dryLow2-safeDryPower[index]);
  safeNormal[index]+=protectionSmoothing*(normalLow2*normalLow2-safeNormal[index]);
  safeInverse[index]+=protectionSmoothing*(inverseLow2*inverseLow2-safeInverse[index]);
  safeNormalCross[index]+=protectionSmoothing*(dryLow2*normalLow2-safeNormalCross[index]);
  safeInverseCross[index]+=protectionSmoothing*(dryLow2*inverseLow2-safeInverseCross[index]);
  if(targetAmount>0.0f) {
   // Compare the preserved low band with the low-frequency audible mix.
   auto& dryPart=dryComponent[index];auto& wetPart=wetComponent[index];dryPart+=coefficient*(safeDry-dryPart);wetPart+=coefficient*(gain*high-wetPart);
   auto& lowDry=decisionDryLow[index];lowDry+=coefficient*(d-lowDry);
   // Approach the full-wet polarity decision before the end of a MIX sweep.
   // The cancellation safeguard above still evaluates the actual dry/wet mix.
   const float rapidMix=rapidMixWeight();
   // Extremely fast sweeps can reach the wet end before the first polarity
   // change settles. Start weighting the wet evidence sooner in that case.
   const float veryFastMix=std::clamp((mixSpeed-7.0f)/3.0f,0.0f,1.0f);
   const float wetTransitionStart=.40f-.18f*rapidMix-.22f*veryFastMix;
   const float wetApproach=std::clamp((mix-wetTransitionStart)/.28f,0.0f,1.0f);
   const float decisionMix=mix+(1.0f-mix)*wetApproach;
   const float matching=0.25f+0.5f*std::clamp(4.0f*(1.0f-decisionMix),0.0f,1.0f);
   const float decisionDry=d+matching*(lowDry-d);
   auto& ceD=dryEvidence[index];auto& ceW=wetEvidence[index];
   auto& pD=dryComponentPower[index];auto& pW=wetComponentPower[index];auto& pX=crossPower[index];
   ceD+=correlationSmoothing*(decisionDry*dryPart-ceD);ceW+=correlationSmoothing*(decisionDry*wetPart-ceW);
   pD+=correlationSmoothing*(dryPart*dryPart-pD);pW+=correlationSmoothing*(wetPart*wetPart-pW);pX+=correlationSmoothing*(dryPart*wetPart-pX);
   c=(1-decisionMix)*ceD+decisionMix*ceW;
   dryPower[index]+=correlationSmoothing*(decisionDry*decisionDry-dryPower[index]);
   basePower[index]=std::max(0.0f,(1-decisionMix)*(1-decisionMix)*pD+decisionMix*decisionMix*pW+2*decisionMix*(1-decisionMix)*pX);
  } else {
   // Another carrier can have a different phase relationship. Keep the last
   // audible decision, but discard evidence gathered while LOW KEEP is off.
   c=dryPower[index]=basePower[index]=baseLow[index]=decisionDryLow[index]=0.0f;dryComponent[index]=wetComponent[index]=dryEvidence[index]=wetEvidence[index]=dryComponentPower[index]=wetComponentPower[index]=crossPower[index]=0.0f;
  }
  if(amount==0.0f)return std::isfinite(wet)?wet:0.0f;
  const float result=(std::isfinite(wet)?wet:0.0f)+amount*(d+(polarity-1.0f)*sub-w);
  return std::isfinite(result)?result:0.0f;
 }
 // 0: waiting/off, 1: normal, 2: inverted, 3: transitioning, 4: linked compromise. Audio thread only.
 float fastMixLowKeepWeight() const noexcept {return amount*rapidMixWeight();}
 int autoPolarityStatus() const noexcept {if(!automatic || amount<0.005f || !decisionAvailable)return 0;if(std::abs(polarity-targetPolarity)>0.05f)return 3;return targetPolarity==0 ? 4 : targetPolarity>0 ? 1 : 2;}
private:
 float rapidMixWeight() const noexcept {return std::clamp((mixSpeed-2.0f)/3.0f,0.0f,1.0f);}
 float coefficientFor(float hz) const noexcept {return float(1.0-std::exp(-6.283185307179586*double(hz)/rate));}
 double rate=48000.0;float smoothing=0,amount=0,targetAmount=0,coefficient=0,targetCoefficient=0,polarity=1,targetPolarity=1;
 float correlationSmoothing=0,protectionSmoothing=0,manualPolarity=1,subCoefficient=0,targetSubCoefficient=0;bool automatic=false,decisionAvailable=false;int channelCount=1,pendingPolarity=0,pendingSamples=0,quietSamples=0;
 std::array<bool,2> signalActive{};
 float lastMix=1,mixSpeed=0,rapidPolaritySmoothing=0,mixSpeedRelease=0;
 bool mixInitialized=false;
 std::array<float,2> safeNormal{},safeInverse{},safeNormalFilter{},safeInverseFilter{},safeDryFilter2{},safeNormalFilter2{},safeInverseFilter2{},safeDryPower{},safeNormalCross{},safeInverseCross{};
 std::array<float,2> subDry{};
 std::array<float,2> dryComponent{},wetComponent{},dryEvidence{},wetEvidence{},dryComponentPower{},wetComponentPower{},crossPower{};
 std::array<float,2> dryLow{},wetLow{},baseLow{},decisionDryLow{},correlation{},dryPower{},basePower{};
};
