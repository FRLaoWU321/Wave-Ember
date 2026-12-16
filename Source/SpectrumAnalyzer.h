#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

// GUI-thread-only FFT. Fixed storage; audio arrives through the processor FIFO.
class SpectrumAnalyzer {
public:
 static constexpr int order=12, size=1<<order;
 SpectrumAnalyzer() noexcept {
  constexpr float twoPi=6.2831853071795864769f;
  for(int i=0;i<size;++i) window[std::size_t(i)]=0.5f-0.5f*std::cos(twoPi*float(i)/float(size-1));
  for(int i=0;i<size/2;++i){const float angle=-twoPi*float(i)/float(size);twiddles[std::size_t(i)]={std::cos(angle),std::sin(angle)};}
  reset();
 }
 void reset() noexcept {ring.fill(0);db.fill(-90);write=0;count=0;}
 void push(float input) noexcept {ring[std::size_t(write)]=std::isfinite(input)?std::clamp(input,-16.0f,16.0f):0;write=(write+1)%size;count=std::min(size,count+1);}
 bool transform() noexcept {
  if(count<size)return false;
  for(unsigned int i=0;i<unsigned(size);++i){unsigned int reversed=0,bits=i;for(int bit=0;bit<order;++bit){reversed=(reversed<<1)|(bits&1u);bits>>=1;}fft[reversed]={ring[std::size_t((write+int(i))%size)]*window[i],0};}
  for(int length=2;length<=size;length*=2){const int half=length/2,stride=size/length;for(int start=0;start<size;start+=length)for(int j=0;j<half;++j){const auto even=fft[std::size_t(start+j)],odd=fft[std::size_t(start+j+half)]*twiddles[std::size_t(j*stride)];fft[std::size_t(start+j)]=even+odd;fft[std::size_t(start+j+half)]=even-odd;}}
  for(int i=0;i<=size/2;++i){const float scale=(i==0 || i==size/2 ? 2.0f : 4.0f)/float(size-1);const float amplitude=std::abs(fft[std::size_t(i)])*scale;db[std::size_t(i)]=std::max(-90.0f,20.0f*std::log10(std::max(amplitude,0.0000316227766f)));}
  return true;
 }
 const std::array<float,size/2+1>& levels() const noexcept{return db;}
private:
 std::array<float,size> ring{},window{};std::array<std::complex<float>,size> fft{};std::array<std::complex<float>,size/2> twiddles{};
 std::array<float,size/2+1> db{};int write=0,count=0;
};
