#pragma once
#include <algorithm>
#include <cmath>

// Stereo-linked input-level compensation, before LOW KEEP and wet/dry mix.
class DirectDynamics {
public:
 void prepare(double sr) noexcept {rate=std::isfinite(sr)&&sr>=8000&&sr<=384000?sr:48000; detector=float(1-std::exp(-1/(0.02*rate))); smooth=float(1-std::exp(-1/(0.01*rate))); power=0; slowPower=0; contourAmount=0;contourTarget=0;gain=1; amount=0; target=0; reduction=0; peak=0; guardGain=4;standbyGain=1;standbyPresence=0;standbySilence=0;standbyHold=0;guardAmount=0;guardTarget=0;peakAttack=float(1-std::exp(-1/(0.001*rate)));peakRelease=float(1-std::exp(-1/(0.04*rate)));guardAttack=float(1-std::exp(-1/(0.003*rate)));guardRelease=float(1-std::exp(-1/(0.04*rate)));}
 void set(float value,float guard=0,float extraSmoothing=0) noexcept {target=std::clamp(std::isfinite(value)?value:0.0f,0.0f,1.0f);guardTarget=std::clamp(std::isfinite(guard)?guard:0.0f,0.0f,1.0f);contourTarget=std::clamp(std::isfinite(extraSmoothing)?extraSmoothing:0.0f,0.0f,1.0f);}
 float process(float left,float right,int channels) noexcept {
  left=std::isfinite(left)?std::clamp(left,-16.0f,16.0f):0;right=std::isfinite(right)?std::clamp(right,-16.0f,16.0f):0;
  const float measured=channels>1?0.5f*(left*left+right*right):left*left;
  power+=detector*(measured-power);slowPower+=detector*(power-slowPower);contourAmount+=smooth*(contourTarget-contourAmount);if(contourTarget==0 && contourAmount<1.0e-6f)contourAmount=0;amount+=smooth*(target-amount);
  if(target==0 && amount<1.0e-6f)amount=0;
  const float effectivePower=contourAmount==0 ? power : power+contourAmount*(slowPower-power);
  const float desired=std::clamp(0.1f/std::sqrt(std::max(effectivePower,0.000625f)),0.25f,4.0f);
  gain+=smooth*(desired-gain);
  const float magnitude=channels>1 ? std::max(std::abs(left),std::abs(right)) : std::abs(left);
  const float previousPeak=peak;
  peak+=(magnitude>peak ? peakAttack : peakRelease)*(magnitude-peak);
  const float ceiling=std::clamp(0.4f/std::max(peak,0.1f),0.25f,4.0f);
  guardGain+=(ceiling<guardGain ? guardAttack : guardRelease)*(ceiling-guardGain);
  guardAmount+=smooth*(guardTarget-guardAmount);if(guardTarget==0 && guardAmount<1.0e-6f)guardAmount=0;
  // During silence the normaliser otherwise charges to 4x. Limit the guard's
  // standby gain until sustained input energy has built up, so a sudden first
  // sample does not receive the stale silence boost.
  // Sustained quiet signals also need their normal boost; use slow signal
  // presence alongside level, while exact silence returns to standby.
  const float present=magnitude>1.0e-8f ? 1.0f : 0.0f;
  standbyPresence+=(present>standbyPresence ? guardRelease : smooth)*(present-standbyPresence);
  if(present>0)standbySilence=0;else if(standbySilence<int(rate*.002))++standbySilence;
  const float levelActivity=std::clamp(std::sqrt(std::max(slowPower,0.0f))/0.005f,0.0f,1.0f);
  // Ignore isolated zero crossings; only a sustained gap resets standby.
  const float standbyActivity=standbySilence<int(rate*.002) ? std::max(standbyPresence,levelActivity) : std::min(standbyPresence,levelActivity);
  const float standbyCeiling=1.0f+3.0f*standbyActivity;
  if(standbyHold>0)--standbyHold;
  if(standbyCeiling<standbyGain || standbyHold==0)
   standbyGain+=(standbyCeiling>standbyGain ? guardAttack : smooth)*(standbyCeiling-standbyGain);
  // Low-level noise can keep standby open indefinitely. Detect an abrupt
  // onset against the previous peak and shed stale boost immediately. The
  // knee bounds the transition near zero while preserving quiet signals.
  if(guardAmount>0.0f && magnitude>0.005f && magnitude>8.0f*std::max(previousPeak,1.0e-8f)) {
   standbyGain=std::min(standbyGain,std::max(1.0f,0.02f/magnitude));
   standbyHold=int(rate*.01);
  }
  const float guarded=gain+guardAmount*(std::min({gain,guardGain,standbyGain})-gain);
  const float result=amount==0 ? 1.0f : 1.0f+amount*(guarded-1.0f);
  const float unguarded=amount==0 ? 1.0f : 1.0f+amount*(gain-1.0f);
  reduction=guardAmount>0 && peak>1.0e-6f && unguarded>1.0e-6f ? std::clamp((unguarded-result)/unguarded,0.0f,1.0f) : 0.0f;
  return result;
 }
 float guardReduction() const noexcept {return reduction;}
private: double rate=48000;float detector=0,smooth=0,power=0,slowPower=0,contourAmount=0,contourTarget=0,gain=1,amount=0,target=0,reduction=0;float peak=0,guardGain=4,standbyGain=1,standbyPresence=0,guardAmount=0,guardTarget=0,peakAttack=0,peakRelease=0,guardAttack=0,guardRelease=0;int standbySilence=0,standbyHold=0;
};
