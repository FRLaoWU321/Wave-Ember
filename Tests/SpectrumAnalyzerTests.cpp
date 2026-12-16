#include "../Source/SpectrumAnalyzer.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
static void check(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
 for(double rate : {44100.0,48000.0,96000.0})for(double frequency : {110.0,220.0}){
  SpectrumAnalyzer a;check(!a.transform(),"partial frame must not be reported");
  for(int i=0;i<SpectrumAnalyzer::size;++i)a.push(float(0.2*std::sin(6.283185307179586*frequency*i/rate)));
  check(a.transform(),"complete FFT frame");const auto& levels=a.levels();int best=1;
  for(int bin=2;bin<SpectrumAnalyzer::size/2;++bin)if(levels[size_t(bin)]>levels[size_t(best)])best=bin;
  const double measured=double(best)*rate/SpectrumAnalyzer::size;
  check(std::abs(measured-frequency)<rate/SpectrumAnalyzer::size,"bass frequency resolves to nearest bin");
  check(levels[size_t(best)]>-16.0f && levels[size_t(best)]<-13.0f,"sine level calibration");
  a.reset();check(!a.transform(),"reset clears analysis frame");for(int i=0;i<SpectrumAnalyzer::size;++i)a.push(i==0?std::numeric_limits<float>::quiet_NaN():0.0f);check(a.transform(),"silent frame");for(float db:a.levels())check(std::isfinite(db) && db<=-89.9f,"silence and nonfinite input remain finite");
 }
 std::cout<<"Spectrum analyzer tests passed\n";
}
