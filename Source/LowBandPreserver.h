#pragma once
#include "LowBandPreserverLegacy.h"
#include "LowBandPreserverCandidate.h"
#include <cmath>
// Keep both histories warm, so switching modes can crossfade without a reset.
// Manual polarity always uses the legacy response for project compatibility.
class LowBandPreserver {
public:
 void prepare(double sampleRate) noexcept {legacy.prepare(sampleRate);candidate.prepare(sampleRate);const double safe=std::isfinite(sampleRate)&&sampleRate>=8000&&sampleRate<=384000?sampleRate:48000.;smooth=float(1-std::exp(-1/(.05*safe)));blend=0;target=0;}
 void set(float amount,float cutoff,bool inverted=false,bool automatic=false,int channels=1,bool enhanced=false) noexcept {legacy.set(amount,cutoff,inverted,automatic,channels);candidate.set(amount,cutoff,inverted,automatic,channels);target=enhanced && automatic?1.f:0.f;}
 float process(float dry,float wet,int channel,float mix=1.f,float gain=1.f) noexcept {if(channel==0){blend+=smooth*(target-blend);if(target==0 && blend<1e-7f)blend=0;}const float a=legacy.process(dry,wet,channel,mix,gain),b=candidate.process(dry,wet,channel,mix,gain);return blend==0?a:a+blend*(b-a);}
 float fastMixLowKeepWeight() const noexcept {return blend*candidate.fastMixLowKeepWeight();}
 int autoPolarityStatus() const noexcept {if(blend>0.01f && blend<0.99f)return 3;return blend>.5f?candidate.autoPolarityStatus():legacy.autoPolarityStatus();}
private:
 LowBandPreserverLegacy legacy;LowBandPreserverCandidate candidate;float blend=0,target=0,smooth=0;
};
