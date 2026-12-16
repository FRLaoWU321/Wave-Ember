#include "../Source/SpectralControls.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
static void check(bool ok,const char* s) { if(!ok) {std::cerr<<s<<'\n';std::exit(1);} }
int main() {
 for(double rate : {44100.0,48000.0,96000.0}) {
  {
   SpectralControls cold,warm;cold.prepare(rate);warm.prepare(rate);
   SpectralControls::Settings k;k.transient=1;k.transientCutoff=500;k.transientRelease=250;k.transientSensitivity=12;k.unvoicedMix=.75f;k.unvoicedCutoff=1400;k.unvoicedThreshold=.2f;cold.set(k);warm.set(k);
   for(int i=0;i<int(rate);++i){float l=0,r=0;warm.output(0,0,l,r,2);}
   double error=0,signal=0;
   for(int i=0;i<int(.02*rate);++i){float x=float(.3*std::sin(6.283185307179586*3000*i/rate)),a=0,b=0,c=0,d=0;cold.output(x,x,a,b,2);warm.output(x,x,c,d,2);error+=(a-c)*(a-c);signal+=c*c;}
   check(signal>1 && error<signal*1e-6,"first attack must use the preset transient settings without silent pre-roll");
  }
  {
   SpectralControls cold,warm;cold.prepare(rate);warm.prepare(rate);SpectralControls::Settings k;
   k.gainDb=12;k.highpass=180;k.lowpass=2400;k.drive=.6f;cold.set(k);warm.set(k);
   for(int i=0;i<int(rate);++i)warm.analysis(0,0);
   float peakError=0;
   for(int i=0;i<int(.02*rate);++i){const float x=float(.3*std::cos(6.283185307179586*700*i/rate));peakError=std::max(peakError,std::abs(cold.analysis(x,0)-warm.analysis(x,0)));}
   check(peakError<1e-5f,"recalled analysis settings must not require silent pre-roll");
  }
  SpectralControls c; c.prepare(rate); SpectralControls::Settings s; c.set(s);
  for(int i=0;i<10000;++i) { float x=0.2f*std::sin(float(i)*0.03f); check(c.analysis(x,0)==x,"neutral analysis must be transparent"); float l=x,r=-x; c.output(x,x,l,r,2); check(l==x && r==-x,"neutral output must be transparent"); }
  s.gainDb=6; c.set(s); float out=0; for(int i=0;i<int(rate);++i) out=c.analysis(0.1f,0); check(out>0.19f && out<0.21f,"analysis gain");
  c.prepare(rate); s={};s.highpass=1000;c.set(s);double low=0;for(int i=0;i<int(rate);++i){float x=0.2f*std::sin(float(6.283185307179586*100*i/rate));float y=c.analysis(x,0);if(i>rate/2) low+=y*y;} check(low<rate*0.00015,"analysis highpass");
  c.prepare(rate);s={};s.lowpass=500;c.set(s);double high=0;for(int i=0;i<int(rate);++i){float x=0.2f*std::sin(float(6.283185307179586*6000*i/rate));float y=c.analysis(x,0);if(i>rate/2) high+=y*y;}check(high<rate*0.0001,"analysis lowpass");
  c.prepare(rate);s={};s.drive=1;c.set(s);for(int i=0;i<int(rate);++i)out=c.analysis(0.8f,0);check(out<0.7f && out>0.2f,"analysis drive");
  {
   SpectralControls field;field.prepare(rate);SpectralControls::Settings preset;preset.width=0;field.set(preset);
   float left=.75f,right=-.25f;field.output(0,0,left,right,2);
   check(left==.25f && right==.25f,"recalled mono width must preserve mid and remove side from sample one");
   preset.width=2;field.set(preset);left=.75f;right=-.25f;field.output(0,0,left,right,2);
   check(left>.25f && left<.26f && right<.25f,"width automation still starts smoothly");
  }
  c.prepare(rate);s={};s.width=0;c.set(s);float l=0,r=0;for(int i=0;i<int(rate);++i){l=1;r=-1;c.output(0,0,l,r,2);}check(std::abs(l)<0.001f && std::abs(r)<0.001f,"mono width");
  c.prepare(rate);s={};s.width=2;c.set(s);for(int i=0;i<int(rate*0.1);++i){const float originalL=0.3f*std::sin(float(6.283185307179586*440*i/rate)),originalR=0.2f*std::sin(float(6.283185307179586*700*i/rate));l=originalL;r=originalR;c.output(0,0,l,r,2);check(std::abs((l+r)-(originalL+originalR))<1e-6f,"width automation preserves the mono sum");}
  c.prepare(rate);s={};s.transient=1;c.set(s);double burst=0,steady=0;for(int i=0;i<int(rate);++i){float x=i<int(rate*0.5)?0:0.5f*std::sin(float(6.283185307179586*3000*i/rate));l=0;r=0;c.output(x,x,l,r,2);if(i>rate*0.5 && i<rate*0.52)burst+=std::abs(l);if(i>rate*0.9 && i<rate*0.92)steady+=std::abs(l);}check(burst>steady*1.5 && burst>1,"transient adds attack rather than sustained tone");
  for(bool detail : {false,true}) {
   SpectralControls changed;changed.prepare(rate);s={};s.transient=detail ? 0 : 1;s.transientCutoff=500;s.transientRelease=250;s.transientSensitivity=12;s.unvoicedMix=detail ? 1 : 0;s.unvoicedCutoff=1000;s.unvoicedThreshold=.1f;changed.set(s);
   // Populate unrelated right-channel history before processing in mono.
   for(int i=0;i<int(rate*.1);++i){float a=0,b=0;changed.output(0,.8f,a,b,2);}
   for(int i=0;i<int(rate);++i){const float x=float(.6*std::sin(6.283185307179586*3000*i/rate));float a=0,b=0;changed.output(x,0,a,b,1);}
   double difference=0,energy=0;for(int i=0;i<int(rate*.06);++i){const float x=float(.6*std::sin(6.283185307179586*3000*i/rate));float a=0,b=0;changed.output(x,x,a,b,2);difference+=(a-b)*(a-b);energy+=a*a+b*b;}
   std::cout<<"Mono to stereo detail="<<detail<<" mismatch "<<rate<<"="<<difference<<" energy="<<energy<<"\n";check(energy>0.01 && difference<1e-8,"mono to stereo must not create a channel mismatch in transient or detail processing");
  }
  {
   SpectralControls noisy,tonal; noisy.prepare(rate);tonal.prepare(rate);s={};s.unvoicedMix=1;s.unvoicedCutoff=3500;s.unvoicedThreshold=0.5f;noisy.set(s);tonal.set(s);
   unsigned random=1234567; double noiseEnergy=0,toneEnergy=0;
   for(int i=0;i<int(rate);++i){random=random*1664525u+1013904223u;const float n=(float(random>>8)/8388608.0f-1.0f)*0.2f;const float t=0.2f*std::sin(float(6.283185307179586*100*i/rate));float nl=0,nr=0,tl=0,tr=0;noisy.output(n,n,nl,nr,2);tonal.output(t,t,tl,tr,2);if(i>rate/2){noiseEnergy+=std::abs(nl);toneEnergy+=std::abs(tl);}}
   check(noiseEnergy>100 && toneEnergy<noiseEnergy*0.05,"unvoiced detail distinguishes high noise from bass tone");
  }
  {
   SpectralControls low,high;low.prepare(rate);high.prepare(rate);s={};s.transient=1;s.transientCutoff=500;s.transientRelease=250;s.transientSensitivity=8;low.set(s);s.transientCutoff=9000;high.set(s);double le=0,he=0;
   for(int i=0;i<int(rate*0.6);++i){const float x=i<int(rate*0.3)?0:0.5f*std::sin(float(6.283185307179586*1200*i/rate));float ll=0,lr=0,hl=0,hr=0;low.output(x,x,ll,lr,2);high.output(x,x,hl,hr,2);if(i>rate*0.3 && i<rate*0.38){le+=std::abs(ll);he+=std::abs(hl);}}
   check(le>he*2 && le>1,"transient cutoff changes detected frequency range");
  }
 }
 std::cout<<"Spectral controls passed\n";
}
