#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// First-order antiderivative antialiasing for the optional tanh clipper.
// Audio-thread-owned, preallocated and called once per channel per frame.
class OutputSoftClip {
public:
 void reset() noexcept {previous.fill(0);layoutChannels=0;}
 void setLayoutChannels(int count) noexcept {
  if(layoutChannels==1 && count==2)previous[1]=previous[0];
  layoutChannels=count;
 }
 void observe(float input,int channel) noexcept {if(channel>=0 && channel<2)previous[std::size_t(channel)]=std::isfinite(input)?double(input):0.0;}
 float process(float input,int channel,float ceiling,float quality) noexcept {
  if(channel<0 || channel>=2)return 0;
  const double x=std::isfinite(input)?double(input):0.0, old=previous[std::size_t(channel)];previous[std::size_t(channel)]=x;
  const double c=std::clamp(std::isfinite(ceiling)?double(ceiling):1.0,0.01,16.0);
  const float standardFloat=float(c)*std::tanh(float(x)/float(c));
  const double standard=standardFloat, blend=std::clamp(std::isfinite(quality)?double(quality):0.0,0.0,1.0);
  if(blend<=0)return float(standard);
  const double delta=x-old, tolerance=1.0e-5*std::max({1.0,std::abs(x),std::abs(old)});
  double aa=0;
  if(std::abs(delta)<=tolerance) aa=c*std::tanh((x+old)/(2.0*c));
  else {
   const auto logCosh=[](double z) noexcept {const double a=std::abs(z);return a+std::log1p(std::exp(-2.0*a))-0.6931471805599453094;};
   aa=c*c*(logCosh(x/c)-logCosh(old/c))/delta;
  }
  if(!std::isfinite(aa))aa=standard;
  aa=std::clamp(aa,-c,c);
  return float(standard+blend*(aa-standard));
 }
private:
 std::array<double,2> previous{};int layoutChannels=0;
};
