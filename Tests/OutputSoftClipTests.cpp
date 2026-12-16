#include "../Source/OutputSoftClip.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
static void check(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
 OutputSoftClip clip;
 clip.setLayoutChannels(2);clip.observe(-1,1);
 clip.setLayoutChannels(1);clip.observe(1,0);
 clip.setLayoutChannels(2);
 const float left=clip.process(.75f,0,.5f,1),right=clip.process(.75f,1,.5f,1);
 check(left==right && left>.4f,"AA clip must inherit the last mono sample on stereo return");
 for(double rate : {44100.0,48000.0,96000.0}) {
  const double frequency=rate==44100 ? 9000 : rate==48000 ? 10000 : 20000, alias=std::abs(3*frequency-rate);
  OutputSoftClip standard,antialias;double sf=0,sc=0,af=0,ac=0,sv=0,ss=0,av=0,as=0;const int length=int(rate);
  for(int i=0;i<length;++i){const float x=float(2*std::sin(6.283185307179586*frequency*i/rate));const float a=standard.process(x,0,0.5f,0),b=antialias.process(x,0,0.5f,1);check(std::isfinite(a)&&std::isfinite(b)&&std::abs(a)<=0.50001f&&std::abs(b)<=0.50001f,"clip samples remain finite and bounded");if(i>1000){const double f=6.283185307179586*frequency*i/rate,g=6.283185307179586*alias*i/rate;sf+=a*std::sin(f);sc+=a*std::cos(f);af+=b*std::sin(f);ac+=b*std::cos(f);sv+=a*std::sin(g);ss+=a*std::cos(g);av+=b*std::sin(g);as+=b*std::cos(g);}}
  const double normal=std::hypot(sv,ss)/std::hypot(sf,sc),reduced=std::hypot(av,as)/std::hypot(af,ac);std::cout<<rate<<" alias ratios "<<normal<<" / "<<reduced<<"\n";check(reduced<normal*0.65,"antialias mode reduces aliased third harmonic relative to fundamental");
  for(int i=0;i<1000;++i)check(std::abs(antialias.process(0.3f,0,0.5f,1)-0.5f*std::tanh(0.6f))<1e-5f || i==0,"DC converges to soft clip");
  check(std::isfinite(antialias.process(std::numeric_limits<float>::quiet_NaN(),0,0.5f,1)),"nonfinite input contained");
 }
 std::cout<<"Output soft clip tests passed\n";
}
