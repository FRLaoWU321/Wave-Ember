#include "../Source/CarrierShaper.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
static void check(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
 for(double sr : {44100.0,48000.0,96000.0}) {
  CarrierShaper c;c.prepare(sr);CarrierShaper::Settings s;c.set(s);
  for(int i=0;i<10000;++i){const float x=0.7f*std::sin(float(6.283185307179586*200*i/sr));check(c.process(x,0)==x,"neutral shaper transparency");}
  check(c.process(20.0f,0)==20.0f,"neutral shaper does not clamp finite carrier");
  c.prepare(sr);s={};s.drive=1;c.set(s);double harmonic=0;
  for(int i=0;i<int(sr);++i){const float x=0.5f*std::sin(float(6.283185307179586*200*i/sr));const float y=c.process(x,0);if(i>sr/2)harmonic+=y*std::sin(6.283185307179586*600*i/sr);}
  check(std::abs(harmonic)>10,"drive adds harmonics");
  c.prepare(sr);s={};s.fold=1;c.set(s);harmonic=0;
  for(int i=0;i<int(sr);++i){const float x=0.8f*std::sin(float(6.283185307179586*200*i/sr));const float y=c.process(x,0);if(i>sr/2)harmonic+=y*std::sin(6.283185307179586*600*i/sr);}
  check(std::abs(harmonic)>10,"fold adds harmonics");
  c.prepare(sr);s={};s.crush=1;c.set(s);float y=0;for(int i=0;i<int(sr/2);++i)y=c.process(0.09f,0);check(std::abs(y-0.09f)>0.005f,"bit reduction changes level");
  c.prepare(sr);s={};s.rate=1;c.set(s);double difference=0;for(int i=0;i<int(sr/2);++i){const float x=0.5f*std::sin(float(6.283185307179586*6000*i/sr));y=c.process(x,0);if(i>sr/4)difference+=std::abs(y-x);}check(difference>100,"sample hold changes waveform");
  c.prepare(sr);s={};s.ring=1;s.ringHz=1000;c.set(s);double sideband=0;for(int i=0;i<int(sr);++i){const float x=0.4f*std::sin(float(6.283185307179586*200*i/sr));y=c.process(x,0);if(i>sr/2)sideband+=y*std::cos(6.283185307179586*1200*i/sr);}check(std::abs(sideband)>100,"ring modulation creates sideband");
  check(std::isfinite(c.process(std::numeric_limits<float>::quiet_NaN(),0)),"non-finite input is contained");
  c.prepare(sr);s={};s.drive=s.fold=s.crush=s.rate=s.ring=1;s.ringHz=2000;c.set(s);
  for(int i=0;i<int(sr/2);++i){const float x=16.0f*std::sin(float(6.283185307179586*900*i/sr));const float l=c.process(x,0),r=c.process(x,1);check(std::isfinite(l) && std::isfinite(r) && std::abs(l-r)<1e-5f && std::abs(l)<20,"combined controls stay bounded and stereo consistent");}
  s={};c.set(s);for(int i=0;i<int(sr);++i){c.process(0.13f,0);c.process(0.13f,1);}check(c.process(0.13f,0)==0.13f,"returning to neutral eventually restores exact transparency");
 }
 std::cout<<"Carrier shaper tests passed\n";
}
