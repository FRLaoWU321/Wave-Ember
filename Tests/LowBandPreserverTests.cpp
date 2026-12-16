#include <complex>
#include "../Source/LowBandPreserver.h"
#include "../Source/DirectDynamics.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
static void check(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
static double amplitude(double rate,double frequency,float amount){LowBandPreserver p;p.prepare(rate);p.set(amount,120);double sine=0,cosine=0;int count=0;for(int i=0;i<int(rate);++i){const float x=float(0.2*std::sin(6.283185307179586*frequency*i/rate));const float y=p.process(x,0,0);if(i>=int(rate*0.5)){const double phase=6.283185307179586*frequency*i/rate;sine+=y*std::sin(phase);cosine+=y*std::cos(phase);++count;}}return 2*std::hypot(sine,cosine)/count;}
static void stereoNullStillCountsAsConflict() {
 for (double rate : {44100.0, 48000.0, 96000.0}) {
  constexpr double pi = 3.141592653589793;
  const double omega = 2*pi*120/rate;
  // Choose the wet tone that cancels the preserved dry tone at normal polarity.
  const double coefficient = 1-std::exp(-omega);
  const auto low = coefficient/(1.0-(1.0-coefficient)*std::polar(1.0,-omega));
  const auto cancellingWet = -0.02*low/(1.0-low);
  for (bool swap : {false, true}) {
   LowBandPreserverCandidate preserver;
   preserver.prepare(rate);
   preserver.set(1,120,false,true,2);
   double power[2]{};
   for (int i=0; i<int(rate*2); ++i) {
    const double phase = omega*i;
    const float dry = float(.2*std::sin(phase));
    const float wet[] = {float(std::imag(cancellingWet*std::polar(1.0,phase))),
                         float(.2*std::sin(phase+150*pi/180))};
    for (int channel=0; channel<2; ++channel) {
     const float y = preserver.process((swap ? 1-channel : channel)==0 ? dry*.1f : dry,
                                       wet[swap ? 1-channel : channel],channel);
     if (i>=int(rate*1.5)) power[channel]+=y*y;
    }
   }
   const double left=std::sqrt(power[0]/(rate*.5)), right=std::sqrt(power[1]/(rate*.5));
   std::cout<<"Stereo null "<<rate<<" swapped="<<swap<<" RMS "<<left<<" / "<<right
            <<" status="<<preserver.autoPolarityStatus()<<std::endl;
   check(left>(swap ? .035 : .0035) && right>(swap ? .0035 : .035)
         && preserver.autoPolarityStatus()==4,
         "exact cancellation still qualifies for linked stereo protection");
  }
 }
}
static void stereoCompromiseSurvivesBorderlinePhase() {
 for (const double rate : {44100.0, 48000.0, 96000.0}) for (const bool swap : {false, true}) {
  LowBandPreserverCandidate preserver;
  preserver.prepare(rate);
  preserver.set(1, 120, false, true, 2);
  constexpr double pi = 3.141592653589793;
  int changes = 0;
  int previous = 4;
  for (int i = 0; i < int(rate * 3.5); ++i) {
   const double seconds = i / rate;
   const double phase = 2 * pi * 120 * seconds;
   // First establish a conflict, then let the weaker polarity move slightly
   // above and below the engagement threshold before the conflict clears.
   const double rightDegrees = seconds < .6 ? 90 :
                               seconds < 3.0 ? 110 + 2 * std::sin(4*pi*seconds) : 150;
   const float dry = float(.2 * std::sin(phase));
   const float leftWet = float(.2 * std::sin(phase + 150*pi/180));
   const float rightWet = float(.2 * std::sin(phase + rightDegrees*pi/180));
   preserver.process(dry, swap ? rightWet : leftWet, 0);
   preserver.process(dry, swap ? leftWet : rightWet, 1);
   if (i == int(rate * .6) - 1)
    check(preserver.autoPolarityStatus() == 4, "stereo compromise engaged before the phase drift");
   if (seconds >= .6 && seconds < 3.0) {
    const int status = preserver.autoPolarityStatus();
    if (status != previous) {
     ++changes;
     previous = status;
    }
   }
  }
  std::cout << "Stereo compromise phase drift " << rate << " swap=" << swap
            << " transitions=" << changes << " final=" << preserver.autoPolarityStatus() << std::endl;
  check(changes == 0, "stereo compromise must not toggle near its engagement threshold");
  check(preserver.autoPolarityStatus() == 1, "stereo compromise clears for matching polarity");
 }
}
int main(){stereoNullStillCountsAsConflict();stereoCompromiseSurvivesBorderlinePhase();for(double rate:{44100.0,48000.0,96000.0}){LowBandPreserver p;p.prepare(rate);p.set(0,120);for(int i=0;i<5000;++i){const float dry=float(0.3*std::sin(i*0.031)),wet=float(0.2*std::sin(i*0.047));check(p.process(dry,wet,0)==wet,"zero amount is bit-transparent");}check(amplitude(rate,55,1)>0.16,"low band recovers bass");check(amplitude(rate,1000,1)<0.03,"low band leaves high frequencies mostly unaffected");p.prepare(rate);p.set(0,120);for(int i=0;i<int(rate*0.1);++i)p.process(0.5f,0,0);p.set(1,120);check(p.process(0.5f,0,0)<0.01f,"enabling low preservation ramps in");for(int i=0;i<int(rate*0.15);++i)p.process(0.5f,0,0);p.set(0,120);check(p.process(0.5f,0,0)>0.4f,"disabling low preservation ramps out");p.prepare(rate);p.set(1,120);for(int i=0;i<5000;++i){const float x=float(0.2*std::sin(6.283185307179586*55*i/rate));const float l=p.process(x,0,0),r=p.process(-x,0,1);check(std::abs(l+r)<1e-7f,"low preservation keeps opposite stereo channels symmetric");}p.prepare(rate);p.set(1,120);for(int i=0;i<1000;++i){const float bad=i==0?std::numeric_limits<float>::quiet_NaN():0.0f;check(std::isfinite(p.process(bad,0,0)),"invalid input does not contaminate filter state");}}{LowBandPreserver normal,inverted;normal.prepare(48000);inverted.prepare(48000);normal.set(1,120,false);inverted.set(1,120,true);double a=0,b=0;for(int i=0;i<48000;++i){const float dry=float(0.2*std::sin(6.283185307179586*220*i/48000)),wet=float(0.1*std::cos(6.283185307179586*220*i/48000));const float x=normal.process(dry,wet,0),y=inverted.process(dry,wet,0);if(i>24000){a+=x*x;b+=y*y;}}check(b>a*2,"inverting low input can reduce cancellation");}
 {DirectDynamics d;d.prepare(48000);d.set(0);for(int i=0;i<20000;++i)check(d.process(0.2f,-0.2f,2)==1.0f,"disabled Direct dynamics must be transparent");d.set(1);for(int i=0;i<20000;++i){const float g=d.process(0,0,2);check(std::isfinite(g)&&g>=0.25f&&g<=4.0f,"Direct dynamics remains bounded during silence");}}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1);float last=1;for(int i=0;i<int(rate*0.5);++i){const float x=i<int(rate*0.25) ? 0.0f : float(0.2*std::sin(6.283185307179586*220*i/rate));const float gain=d.process(x,-x,2);check(std::isfinite(gain)&&gain>=0.25f&&gain<=4.0f,"bounded gain at all sample rates");check(std::abs(gain-last)<0.02f,"gain transition is smooth");last=gain;}d.set(0);for(int i=0;i<int(rate*0.5);++i)last=d.process(0.1f,0.1f,2);check(last==1,"disabled gain returns to exact unity");}
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver normal,automatic;normal.prepare(rate);automatic.prepare(rate);normal.set(1,120,false);automatic.set(1,120,false,true);double a=0,b=0;
  for(int i=0;i<int(rate*2);++i){const float dry=float(.2*std::sin(6.283185307179586*220*i/rate)),wet=float(.1*std::cos(6.283185307179586*220*i/rate));const float x=normal.process(dry,wet,0),y=automatic.process(dry,wet,0);if(i>int(rate)){a+=x*x;b+=y*y;}}
  std::cout<<"Auto low phase "<<rate<<" energy ratio="<<b/a<<"\n";check(b>a*2,"automatic phase reduces cancellation");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver automatic,normal,inverted;for(auto* p:{&automatic,&normal,&inverted})p->prepare(rate);
  automatic.set(1,120,false,true);normal.set(1,120);inverted.set(1,120,true);
  double power[3]={},low[3]={};const double coefficient=1-std::exp(-6.283185307179586*120/rate);
  for(int i=0;i<int(rate*1.5);++i){const float dry=float(.2*std::sin(6.283185307179586*120*i/rate)),wet=-2*dry;
   const float outputs[]={automatic.process(dry,wet,0,.5f),normal.process(dry,wet,0,.5f),inverted.process(dry,wet,0,.5f)};
   for(int j=0;j<3;++j){const double mixed=.5*dry+.5*outputs[j];low[j]+=coefficient*(mixed-low[j]);if(i>=int(rate))power[j]+=low[j]*low[j];}
  }
  const double ratio=std::sqrt(power[0]/std::max(power[1],power[2]));std::cout<<"Auto low half-wet opposing phase "<<rate<<" ratio="<<ratio<<"\n";
  check(ratio>.9,"automatic polarity must avoid low-frequency cancellation near the crossover");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver automatic,normal,inverted;for(auto* p:{&automatic,&normal,&inverted})p->prepare(rate);
  automatic.set(1,120,false,true);normal.set(1,120);inverted.set(1,120,true);
  double power[3]={},low[3]={};const double coefficient=1-std::exp(-6.283185307179586*120/rate);
  for(int i=0;i<int(rate*1.5);++i){const double phase=6.283185307179586*220*i/rate;const float dry=float(.2*std::sin(phase)),wet=float(.4*std::sin(phase+195*3.141592653589793/180));
   const float outputs[]={automatic.process(dry,wet,0,.5f),normal.process(dry,wet,0,.5f),inverted.process(dry,wet,0,.5f)};
   for(int j=0;j<3;++j){const double mixed=.5*dry+.5*outputs[j];low[j]+=coefficient*(mixed-low[j]);if(i>=int(rate))power[j]+=low[j]*low[j];}
  }
  const double ratio=std::sqrt(power[0]/std::max(power[1],power[2]));std::cout<<"Auto low upper crossover comparison "<<rate<<" ratio="<<ratio<<"\n";
  check(ratio>.9,"automatic polarity must reduce upper crossover cancellation at half wet");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver automatic,normal,inverted;for(auto* p:{&automatic,&normal,&inverted})p->prepare(rate);
  automatic.set(1,120,false,true);normal.set(1,120);inverted.set(1,120,true);
  double power[3]={},low[3]={};const double coefficient=1-std::exp(-6.283185307179586*120/rate);
  for(int i=0;i<int(rate*1.5);++i){const double phase=6.283185307179586*120*i/rate;const float dry=float(.2*std::sin(phase)),wet=float(.4*std::sin(phase+195*3.141592653589793/180));
   const float outputs[]={automatic.process(dry,wet,0,.75f),normal.process(dry,wet,0,.75f),inverted.process(dry,wet,0,.75f)};
   for(int j=0;j<3;++j){const double mixed=.25*dry+.75*outputs[j];low[j]+=coefficient*(mixed-low[j]);if(i>=int(rate))power[j]+=low[j]*low[j];}
  }
  const double ratio=std::sqrt(power[0]/std::max(power[1],power[2]));std::cout<<"Auto low 75% wet crossover "<<rate<<" ratio="<<ratio<<"\n";
  check(ratio>.9,"automatic polarity must reduce crossover cancellation at 75% wet");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);
  float previous=0,maxStep=0;
  for(int i=0;i<int(rate*3);++i){const double phase=6.283185307179586*110*i/rate;const float dry=float(.2*std::sin(phase)),wet=float(.3*std::sin(phase+2.2));
   const float mix=i<int(rate) ? .5f : i<int(rate*2) ? .5f+.5f*float(i-rate)/float(rate) : 1.0f;
   const float output=(1-mix)*dry+mix*p.process(dry,wet,0,mix);
   check(std::isfinite(output),"LOW AUTO mix automation stays finite");if(i>=int(rate))maxStep=std::max(maxStep,std::abs(output-previous));previous=output;
  }
  std::cout<<"Low auto mix sweep "<<rate<<" max sample step="<<maxStep<<"\n";
  check(maxStep<.03f,"LOW AUTO remains continuous during a smooth wet-mix sweep");
 }
 {LowBandPreserver p;p.prepare(48000);p.set(1,120,false,true,2);for(int i=0;i<96000;++i){const float dry=float(.2*std::sin(6.283185307179586*220*i/48000)),wet=float(.1*std::cos(6.283185307179586*220*i/48000));const float left=p.process(dry,wet,0),right=p.process(-dry,-wet,1);check(std::isfinite(left)&&std::isfinite(right)&&std::abs(left+right)<1e-6f,"automatic polarity keeps antiphase stereo symmetric");}}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);double input=0,output=0;for(int i=0;i<int(rate*2);++i){const float dry=float(.2*std::sin(6.283185307179586*55*i/rate)),wet=-.4f*dry;const float shaped=p.process(dry,wet,0,.5f),mixed=.5f*dry+.5f*shaped;if(i>int(rate)){input+=dry*dry;output+=mixed*mixed;}}const double ratio=std::sqrt(output/input);std::cout<<"Auto low half-wet "<<rate<<" ratio="<<ratio<<"\n";check(ratio>.65,"automatic polarity must include the dry contribution at partial wet mix");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserver automatic,normal,inverted;for(auto* p:{&automatic,&normal,&inverted})p->prepare(rate);automatic.set(1,120,false,true);normal.set(1,120);inverted.set(1,120,true);double autoPower=0,normalPower=0,invertedPower=0;for(int i=0;i<int(rate*.75);++i){const double angle=6.283185307179586*110*i/rate;const float dry=float(.2*std::sin(angle)),wet=float(.6*std::sin(angle+2.094395102393195));const float a=automatic.process(dry,wet,0,.25f,2.0f),n=normal.process(dry,wet,0,.25f,2.0f),v=inverted.process(dry,wet,0,.25f,2.0f);if(i>int(rate*.5)){autoPower+=std::pow(.75*dry+.5*a,2);normalPower+=std::pow(.75*dry+.5*n,2);invertedPower+=std::pow(.75*dry+.5*v,2);}}const double ratio=std::sqrt(autoPower/std::max(normalPower,invertedPower));std::cout<<"Auto low post-gain comparison "<<rate<<" ratio="<<ratio<<"\n";check(ratio>.35,"automatic polarity must consider downstream wet gain at partial mix");}
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);
  for(int i=0;i<int(rate);++i){const float dry=float(.2*std::sin(6.283185307179586*55*i/rate));p.process(dry,0,0,.5f);}
  p.set(0,120,false,true);
  for(int i=int(rate);i<int(2*rate);++i){const float dry=float(.2*std::sin(6.283185307179586*55*i/rate));p.process(dry,-4*dry,0,.5f);}
  p.set(1,120,false,true);
  double input=0,output=0;
  for(int i=0;i<int(rate*.15);++i){const float dry=float(.2*std::sin(6.283185307179586*55*i/rate));const float shaped=p.process(dry,0,0,.5f);if(i>int(rate*.04) && i<int(rate*.08)){input+=dry*dry;const float mixed=.5f*dry+.5f*shaped;output+=mixed*mixed;}}
  const double ratio=std::sqrt(output/input);
  std::cout<<"Auto low Direct return "<<rate<<" level ratio="<<ratio<<"\n";
  check(ratio>.5,"inactive carrier must not teach LOW AUTO the wrong polarity for Direct return");
 }
 {LowBandPreserver p;p.prepare(48000);p.set(1,120,false,true);for(int i=0;i<48000;++i){const float dry=float(.2*std::sin(6.283185307179586*220*i/48000)),wet=float(.1*std::cos(6.283185307179586*220*i/48000));p.process(dry,wet,0);}check(p.autoPolarityStatus()==2,"automatic status reports chosen inverted direction");p.set(1,120,false,false);check(p.autoPolarityStatus()==0,"manual mode clears automatic status");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);double in=0,out=0;int moving=0;for(int i=0;i<int(rate*2);++i){const float x=float(.2*std::sin(6.283185307179586*220*i/rate));const float y=p.process(x,x,0);if(i>int(rate)){in+=x*x;out+=y*y;if(p.autoPolarityStatus()==3)++moving;}}std::cout<<"Auto identical-signal "<<rate<<" output ratio="<<std::sqrt(out/in)<<" moving="<<moving<<"\n";check(std::sqrt(out/in)>0.95,"automatic polarity must not suppress identical dry and wet signals");}
 for(int degree=-10;degree<=10;++degree) {LowBandPreserver p;p.prepare(48000);p.set(1,120,false,true);int moving=0;float energy=0;for(int i=0;i<96000;++i){const double angle=6.283185307179586*220*i/48000;const float y=p.process(float(.2*std::sin(angle)),float(.1*std::sin(angle+degree*3.141592653589793/1800)),0);if(i>=48000){energy+=y*y;if(p.autoPolarityStatus()==3)++moving;}}std::cout<<"Near-quadrature "<<degree<<" moving="<<moving<<" RMS="<<std::sqrt(energy/48000)<<"\n";check(moving<2400 && std::sqrt(energy/48000)>0.085,"near-ambiguous phase must not chatter or suppress the signal");}
 for(double rate : {44100.0,48000.0,96000.0}) for(double frequency : {20.0,40.0,80.0}) for(int degree=-10;degree<=10;++degree) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);int moving=0;for(int i=0;i<int(rate*2);++i){const double a=6.283185307179586*frequency*i/rate;p.process(float(.2*std::sin(a)),float(.1*std::sin(a+degree*3.141592653589793/1800)),0);if(i>=int(rate) && p.autoPolarityStatus()==3)++moving;}if(moving>=int(rate*.05))std::cerr<<"Low phase chatter at "<<frequency<<" Hz, rate "<<rate<<", offset "<<degree<<", frames "<<moving<<"\n";check(moving<int(rate*.05),"automatic polarity remains stable at low frequencies");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);for(int i=0;i<int(rate*2);++i){const double a=6.283185307179586*220*i/rate;const float dry=float(.2*std::sin(a)),wet=float((i<int(rate) ? .1 : -.1)*std::cos(a));p.process(dry,wet,0);if(i==int(rate)-1)check(p.autoPolarityStatus()==2,"auto phase finds inverted direction");}check(p.autoPolarityStatus()==1,"auto phase can return to normal after a real change");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,1);for(int i=0;i<int(rate);++i)d.process(0,0,2);const float first=d.process(.8f,.8f,2);std::cout<<"Guard after silence "<<rate<<" first gain="<<first<<"\n";check(first<1.2f,"guard must not apply stale silence boost to a sudden first sample");for(int i=0;i<int(rate*3);++i)d.process(.02f,.02f,2);check(d.process(.02f,.02f,2)>1.5f,"guard allows sustained quiet material to receive gain");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,1);for(int i=0;i<int(rate);++i)d.process(0,0,2);float gain=0;for(int i=0;i<int(rate*3);++i){const float x=float(.0001*std::sin(6.283185307179586*110*i/rate));gain=d.process(x,x,2);}std::cout<<"Guard quiet sustained "<<rate<<" gain="<<gain<<"\n";check(gain>3.5f,"guard must allow sustained very quiet signals to regain normal boost");for(int i=0;i<int(rate);++i)d.process(0,0,2);check(d.process(.8f,.8f,2)<1.2f,"guard returns to standby after a quiet signal ends");}
 for(double rate : {44100.0,48000.0,96000.0}) for(bool rightOnly : {false,true}) {DirectDynamics d;d.prepare(rate);d.set(1,1);for(int i=0;i<int(rate);++i)d.process(0,0,2);const float first=d.process(rightOnly ? 0.0f : .8f,rightOnly ? .8f : 0.0f,2);check(first<1.2f,"guard protects a first transient on either stereo channel");for(int i=0;i<int(rate*2);++i){const float x=float(.0001*std::sin(6.283185307179586*110*i/rate));d.process(rightOnly ? 0.0f : x,rightOnly ? x : 0.0f,2);}const float quiet=d.process(rightOnly ? 0.0f : .0001f,rightOnly ? .0001f : 0.0f,2);check(quiet>3.5f,"guard releases standby for a quiet signal on either stereo channel");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,1);for(int i=0;i<int(rate);++i)d.process(0,0,2);for(int i=0;i<int(rate*.5);++i){const float x=float(.01*std::sin(6.283185307179586*110*i/rate));d.process(x,x,2);}for(int i=0;i<int(rate*.05);++i)d.process(0,0,2);const float first=d.process(.8f,.8f,2);std::cout<<"Guard 50ms gap "<<rate<<" first gain="<<first<<"\n";check(first<1.3f,"guard must return toward standby during a short silent gap");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,1);float low=4,high=0;for(int i=0;i<int(rate*2);++i){const float x=float(.0001*std::sin(6.283185307179586*20*i/rate));const float gain=d.process(x,x,2);if(i>=int(rate)){low=std::min(low,gain);high=std::max(high,gain);}}const double ripple=20*std::log10(high/low);std::cout<<"Guard quiet 20Hz ripple "<<rate<<"="<<ripple<<" dB\n";check(ripple<.05,"guard must not reset standby at low-frequency zero crossings");}
 {DirectDynamics d;d.prepare(48000);d.set(1);for(int i=0;i<96000;++i)d.process(0,0,1);float first=0,at5=0,at20=0;for(int i=0;i<2400;++i){const float g=d.process(.8f,.8f,1);if(i==0)first=g;if(i==240)at5=g;if(i==960)at20=g;}std::cout<<"Dynamics burst gain start="<<first<<" 5ms="<<at5<<" 20ms="<<at20<<"\n";}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics plain,guard;plain.prepare(rate);guard.prepare(rate);plain.set(1,0);guard.set(1,1);for(int i=0;i<int(rate);++i){plain.process(0,0,2);guard.process(0,0,2);}float a=0,b=0,last=guard.process(0,0,2);for(int i=0;i<int(rate*.02);++i){a=plain.process(.8f,-.8f,2);b=guard.process(.8f,-.8f,2);check(std::isfinite(b) && std::abs(b-last)<0.04f,"guard gain remains smooth");last=b;if(i==int(rate*.005)){std::cout<<"Burst gain "<<rate<<" plain="<<a<<" guarded="<<b<<"\n";check(b<a*.75f,"guard reduces gain during a sudden loud onset");}}}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true,2);for(int i=0;i<int(rate);++i){const double a=6.283185307179586*220*i/rate;p.process(0,0,0);p.process(float(.2*std::sin(a)),float(.1*std::cos(a)),1);}p.set(1,120,false,false,1);for(int i=0;i<int(rate);++i)p.process(0,0,0);p.set(1,120,false,true,1);for(int i=0;i<int(rate*.1);++i)p.process(0,0,0);p.set(1,120,false,true,2);for(int i=0;i<int(rate);++i){p.process(0,0,0);p.process(0,0,1);}std::cout<<"Stereo layout return silent status "<<rate<<"="<<p.autoPolarityStatus()<<"\n";check(p.autoPolarityStatus()==0,"inactive channel history must not trigger a silent automatic decision");}
 {DirectDynamics d;d.prepare(48000);d.set(1,1);for(int i=0;i<48000;++i)d.process(0,0,2);for(int i=0;i<480;++i)d.process(.8f,-.8f,2);check(d.guardReduction()>0.1f,"guard activity reflects a strong onset");d.set(1,0);for(int i=0;i<48000;++i)d.process(.1f,.1f,2);check(d.guardReduction()==0,"guard activity clears when disabled");}
 for(double hz : {20.0,40.0,55.0,110.0}) {DirectDynamics d;d.prepare(48000);d.set(1,0);float lo=4,hi=0;for(int i=0;i<96000;++i){const float x=float(.2*std::sin(6.283185307179586*hz*i/48000));const float g=d.process(x,x,2);if(i>=48000){lo=std::min(lo,g);hi=std::max(hi,g);}}std::cout<<"Direct dynamics "<<hz<<" Hz gain min="<<lo<<" max="<<hi<<" ripple dB="<<20*std::log10(hi/lo)<<"\n";}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,0,1);float lo=4,hi=0;for(int i=0;i<int(rate*2);++i){const float x=float(.2*std::sin(6.283185307179586*20*i/rate));const float g=d.process(x,x,2);if(i>=int(rate)){lo=std::min(lo,g);hi=std::max(hi,g);}}const double ripple=20*std::log10(hi/lo);std::cout<<"Smoothed 20 Hz gain ripple "<<rate<<"="<<ripple<<" dB\n";check(ripple<0.2,"optional smoothing reduces sub-bass gain ripple");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,1,1);for(int i=0;i<int(rate);++i)d.process(0,0,2);float at5=0;for(int i=0;i<int(rate*.02);++i){const float g=d.process(.8f,-.8f,2);check(std::isfinite(g)&&g>=.25f&&g<=4,"guard and smoothing remain bounded");if(i==int(rate*.005))at5=g;}check(at5<1.95f,"guard controls onset gain with smoothing enabled");}
 for(double rate : {44100.0,48000.0,96000.0}) {DirectDynamics d;d.prepare(rate);d.set(1,0,0);float last=1,maxStep=0;for(int i=0;i<int(rate*3);++i){if(i==int(rate))d.set(1,0,1);if(i==int(rate*2))d.set(1,0,0);const float x=float(.2*std::sin(6.283185307179586*20*i/rate));const float gain=d.process(x,x,2);if(i>int(rate*.8))maxStep=std::max(maxStep,std::abs(gain-last));last=gain;}std::cout<<"Smoothing automation "<<rate<<" max gain step="<<maxStep<<"\n";check(maxStep<.002f,"smoothing automation remains continuous");}
 for(float bad : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) {DirectDynamics d;d.prepare(48000);d.set(1,1,bad);for(int i=0;i<2000;++i){const float value=i==0?bad:0.1f;const float gain=d.process(value,-value,2);check(std::isfinite(gain)&&gain>=.25f&&gain<=4,"nonfinite input or smoothing must not poison dynamics");}d.set(1,0,1);for(int i=0;i<24000;++i)check(std::isfinite(d.process(.1f,.1f,2)),"dynamics recovers after nonfinite input");}
 for(double rate : {44100.0,48000.0,96000.0}) for(float amplitude : {.05f,.2f,.8f}) {LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);double inputEnergy=0,outputEnergy=0;int moving=0;for(int i=0;i<int(rate*2);++i){const double a=6.283185307179586*20*i/rate;const float dry=float(amplitude*std::sin(a)),wet=float(.5*amplitude*std::sin(a+.0007));const float y=p.process(dry,wet,0);if(i>=int(rate)){inputEnergy+=dry*dry;outputEnergy+=y*y;if(p.autoPolarityStatus()==3)++moving;}}const double ratio=std::sqrt(outputEnergy/inputEnergy);std::cout<<"Low auto level "<<rate<<" "<<amplitude<<" ratio="<<ratio<<" moving="<<moving<<"\n";check(moving<int(rate*.05) && ratio>.6,"automatic phase remains stable across signal levels");}
 for(double rate : {44100.0,48000.0,96000.0}) for(bool automatic : {false,true}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,automatic,1);
  auto sample=[rate](int i,double frequency){return float(.2*std::sin(6.283185307179586*frequency*i/rate));};
  for(int i=0;i<int(rate);++i)p.process(sample(i,55),sample(i,110),0);
  p.set(1,120,false,automatic,2);double error=0,energy=0;for(int i=int(rate);i<int(rate*1.05);++i){const float dry=sample(i,55),wet=sample(i,110);const float l=p.process(dry,wet,0),r=p.process(dry,wet,1);error+=(l-r)*(l-r);energy+=l*l+r*r;}
  std::cout<<"Low preserve mono/stereo "<<rate<<" automatic="<<automatic<<" mismatch="<<error<<" energy="<<energy<<"\n";check(energy>.01 && error<1e-7,"centered low preservation remains centered on mono to stereo transition");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(float amplitude : {.2f,.0002f}) {LowBandPreserver p,normal;p.prepare(rate);normal.prepare(rate);p.set(1,120,false,true);normal.set(1,120);double autoEnergy=0,normalEnergy=0;for(int i=0;i<int(2*rate);++i){const double a=6.283185307179586*220*i/rate;const float dry=float(amplitude*std::sin(a)),wet=float(.5*amplitude*std::cos(a));const float x=p.process(dry,wet,0),y=normal.process(dry,wet,0);if(i>=int(rate)){autoEnergy+=double(x)*x;normalEnergy+=double(y)*y;}}std::cout<<"Low level polarity "<<rate<<" "<<amplitude<<" status="<<p.autoPolarityStatus()<<" ratio="<<autoEnergy/normalEnergy<<"\n";check(p.autoPolarityStatus()==2 && autoEnergy>2*normalEnergy,"automatic polarity must reduce cancellation at low level");}
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);
  for(int i=0;i<int(rate*.015);++i){const double a=6.283185307179586*220*i/rate;p.process(float(.2*std::sin(a)),float(.1*std::cos(a)),0);}
  check(p.autoPolarityStatus()==0,"automatic polarity waits for sustained evidence at startup");
  for(int i=int(rate*.015);i<int(rate*.3);++i){const double a=6.283185307179586*220*i/rate;p.process(float(.2*std::sin(a)),float(.1*std::cos(a)),0);}
  check(p.autoPolarityStatus()==2,"automatic polarity still resolves sustained cancellation promptly");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(bool rightOnly : {false,true}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true,rightOnly ? 2 : 1);
  for(int i=0;i<int(rate*.01);++i){const double a=6.283185307179586*220*i/rate;const float dry=float(.2*std::sin(a)),wet=float(.1*std::cos(a));p.process(rightOnly ? 0 : dry,rightOnly ? 0 : wet,0);if(rightOnly)p.process(dry,wet,1);}
  for(int i=0;i<int(rate*.25);++i){p.process(0,0,0);if(rightOnly)p.process(0,0,1);}
  std::cout<<"Short burst then silence "<<rate<<" rightOnly="<<rightOnly<<" status="<<p.autoPolarityStatus()<<"\n";
  check(p.autoPolarityStatus()==0,"a short burst must not complete an automatic decision during silence");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);
  for(int i=0;i<int(rate*.01);++i){const double a=6.283185307179586*220*i/rate;p.process(float(.2*std::sin(a)),float(.1*std::cos(a)),0);}
  for(int i=int(rate*.01);i<int(rate*.26);++i){const double a=6.283185307179586*220*i/rate;p.process(0,float(.1*std::cos(a)),0);}
  std::cout<<"Short input with wet tail "<<rate<<" status="<<p.autoPolarityStatus()<<"\n";
  check(p.autoPolarityStatus()==0,"wet tail must not confirm a stale dry input polarity");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(double gap : {0.0,.05}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true);
  for(int i=0;i<int(rate);++i){const double a=6.283185307179586*220*i/rate;p.process(float(.2*std::sin(a)),float(.1*std::cos(a)),0);}
  check(p.autoPolarityStatus()==2,"first low-band polarity settles");
  for(int i=0;i<int(rate*gap);++i)p.process(0,0,0);
  int settled=-1;
  for(int i=0;i<int(rate*.3);++i){const double a=6.283185307179586*220*i/rate;const float out=p.process(float(.2*std::sin(a)),float(-.1*std::cos(a)),0);check(std::isfinite(out),"polarity reversal after a gap remains finite");if(settled<0 && p.autoPolarityStatus()==1)settled=i;}
  std::cout<<"Low auto phase reversal gap="<<gap<<" rate="<<rate<<" settle ms="<<1000.0*settled/rate<<"\n";
  check(settled>=0 && settled<int(rate*.25),"automatic polarity settles after a signal phase reversal");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(float floor : {1.0e-7f,1.0e-5f,1.0e-4f}) for(float guard : {0.0f,1.0f}) for(int layout : {0,1,2,3}) {
  DirectDynamics d;d.prepare(rate);d.set(1,guard);
  const int channels=layout==3?1:2;
  float quietGain=0;for(int i=0;i<int(rate);++i){const float x=float(floor*std::sin(6.283185307179586*117*i/rate));quietGain=d.process(layout==2?0:x,layout==1?0:x,channels);}
  const float onsetGain=d.process(layout==2?0:.8f,layout==1?0:.8f,channels);
  std::cout<<"Direct guard noise floor="<<floor<<" rate="<<rate<<" guard="<<guard<<" layout="<<layout<<" quiet="<<quietGain<<" onset="<<onsetGain<<"\n";
  check(quietGain>3.0f,"sustained quiet audio keeps its normal boost");
  check(guard>0 ? onsetGain<1.2f : onsetGain>3.4f,"guard protects sudden onsets after a noise floor without altering unguarded mode");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  DirectDynamics d;d.prepare(rate);d.set(1,1);
  for(int i=0;i<int(rate);++i){const float x=float(1e-5*std::sin(6.283185307179586*117*i/rate));d.process(x,x,2);}
  float previous=0,maxStep=0,peak=0;
  for(int i=0;i<int(rate*.02);++i){const float x=float(.8*std::min(1.0,i/(rate*.005))*std::sin(6.283185307179586*440*i/rate));const float y=x*d.process(x,x,2);maxStep=std::max(maxStep,std::abs(y-previous));peak=std::max(peak,std::abs(y));previous=y;}
  std::cout<<"Guard rising tone "<<rate<<" max step="<<maxStep<<" peak="<<peak<<"\n";
  check(maxStep<.12f && peak<1.2f,"guard keeps a rising transient continuous after a noise floor");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true,2);
  for(int i=0;i<int(rate);++i){const double a=6.283185307179586*220*i/rate;const float dry=float(.2*std::sin(a)),wet=float(.1*std::cos(a));const float l=p.process(dry,wet,0),r=p.process(dry,-wet,1);check(std::isfinite(l)&&std::isfinite(r),"conflicting stereo polarity stays finite");}
  check(p.autoPolarityStatus()==0,"opposite stereo evidence must remain undecided instead of selecting an arbitrary side");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(float floor : {1e-6f,1e-4f}) {
  DirectDynamics d;d.prepare(rate);d.set(1,1);std::uint32_t rng=0x12345678u;float gain=0;
  for(int i=0;i<int(rate);++i){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;const float x=floor*(float(rng>>8)/8388608.0f-1.0f);gain=d.process(x,x,2);}
  check(gain>3.0f,"guard preserves sustained low noise");
  check(d.process(.8f,.8f,2)<1.2f,"guard protects abrupt onset after randomized noise");
  for(int i=0;i<int(rate);++i){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;const float x=floor*(float(rng>>8)/8388608.0f-1.0f);gain=d.process(x,x,2);}
  check(gain>3.0f,"guard releases after the loud onset ends");
  check(d.process(.8f,.8f,2)<1.2f,"guard protects repeated onsets after low noise");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,false);float previous=0,maxStep=0;
  for(int i=0;i<int(rate*2);++i){if(i%128==0){const int block=i/128;p.set(block%2?1.0f:0.0f,block%2?300.0f:40.0f,block%4>=2,false);}const double t=i/rate;const float d=float(.2*std::sin(6.283185307179586*110*t)),w=float(.1*std::cos(6.283185307179586*220*t));const float y=p.process(d,w,0);check(std::isfinite(y),"rapid low controls remain finite");if(i>int(rate*.1))maxStep=std::max(maxStep,std::abs(y-previous));previous=y;}
  std::cout<<"Rapid LOW KEEP automation "<<rate<<" max step="<<maxStep<<"\n";
  check(maxStep<.03f,"rapid low amount, cutoff and polarity changes remain continuous");
 }
 for(double rate : {44100.0,48000.0,96000.0}) for(bool enhanced : {false,true}) {
  LowBandPreserver p;p.prepare(rate);p.set(1,120,false,true,2,enhanced);float previous=0,maxStep=0;
  for(int i=0;i<int(rate*2);++i){const int block=i/128;if(i%128==0)p.set(block%4==0?0.0f:1.0f,block%2?300.0f:40.0f,block%8>=4,block%6!=0,2,enhanced);const float mix=block%3==0?0.0f:block%3==1?0.5f:1.0f;const double t=i/rate;const float d=float(.16*std::sin(6.283185307179586*55*t)+.04*std::sin(6.283185307179586*220*t)),w=float(.1*std::cos(6.283185307179586*110*t));const float left=p.process(d,w,0,mix),right=p.process(d,w,1,mix);check(std::isfinite(left)&&std::isfinite(right),"rapid auto low controls remain finite");check(std::abs(left-right)<1e-6f,"rapid auto low controls preserve stereo centering");if(i>int(rate*.1))maxStep=std::max(maxStep,std::abs(left-previous));previous=left;}
  std::cout<<"Rapid LOW AUTO automation "<<rate<<" focus="<<enhanced<<" max step="<<maxStep<<"\n";check(maxStep<.04f,"rapid auto low controls remain continuous");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {
  LowBandPreserver oldPath,newPath;oldPath.prepare(rate);newPath.prepare(rate);oldPath.set(1,120,true,false,1);newPath.set(1,120,true,false,1,true);
  for(int i=0;i<int(rate*.5);++i){const double t=i/rate;const float dry=float(.2*std::sin(6.283185307179586*80*t)),wet=float(.1*std::cos(6.283185307179586*160*t));const float a=oldPath.process(dry,wet,0,.8f),b=newPath.process(dry,wet,0,.8f);check(a==b,"experimental mode preserves manual polarity exactly");}
  newPath.set(1,120,false,true,1,true);float previous=0,maxStep=0;for(int i=0;i<int(rate*.5);++i){const double t=(i+rate*.5)/rate;const float dry=float(.2*std::sin(6.283185307179586*80*t)),wet=float(.1*std::cos(6.283185307179586*160*t));const float y=newPath.process(dry,wet,0,.8f);if(i>0)maxStep=std::max(maxStep,std::abs(y-previous));previous=y;check(std::isfinite(y),"experimental mode finite");}check(maxStep<.03f,"experimental selection fades smoothly");
 }
 {LowBandPreserverCandidate p;p.prepare(48000);p.set(1,120,false,true);double energy=0;for(int i=0;i<96000;++i){const double t=6.283185307179586*120*i/48000;const float y=p.process(float(.2*std::sin(t)),float(.2*std::sin(t+150*3.141592653589793/180)),0);if(i>=72000)energy+=y*y;}check(std::sqrt(energy/24000)>.05,"Low Focus avoids destructive inverse polarity");}
 {LowBandPreserver p;p.prepare(48000);p.set(1,120,false,true,1,false);for(int i=0;i<48000;++i)p.process(.1f,.1f,0);p.set(1,120,false,true,1,true);for(int i=0;i<1000;++i)p.process(.1f,.1f,0);check(p.autoPolarityStatus()==3,"mode crossfade reports moving");}
 for(double rate : {44100.0,48000.0,96000.0}) for(float initial : {0.0f,0.5f}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true);double sum=0;int count=0;for(int i=0;i<int(rate*1.4);++i){const double t=6.283185307179586*120*i/rate;const float mix=i<int(rate)?initial:1.0f;const float y=p.process(float(.2*std::sin(t)),float(.2*std::sin(t+150*3.141592653589793/180)),0,mix);if(i>=int(rate*1.12)&&i<int(rate*1.36)){sum+=y*y;++count;}}check(count>0 && std::sqrt(sum/count)>.05,"MIX change does not leave inverse cancellation unprotected");}
 for(double rate : {44100.0,48000.0,96000.0}) for(double high : {.05,.8}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true);double a=0,b=0;for(int i=0;i<int(rate*2);++i){const double t=6.283185307179586*120*i/rate,h=6.283185307179586*2000*i/rate;const float y=p.process(float(.2*std::sin(t)),float(.2*std::sin(t+150*3.141592653589793/180)+high*std::sin(h)),0);if(i>=int(rate*1.5)){a+=y*std::sin(t);b+=y*std::cos(t);}}check(2*std::hypot(a,b)/(rate*.5)>.05,"high frequencies must not hide low-band cancellation");}
 for(double rate : {44100.0,48000.0,96000.0}) for(float initial : {0.0f,0.5f}) for(float high : {.05f,.8f}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true);const int window=int(rate*.04);double a=0,b=0;for(int i=0;i<int(rate*1.4);++i){const double t=6.283185307179586*120*i/rate,h=6.283185307179586*2000*i/rate;const float mix=i<int(rate)?initial:1.0f;const float y=p.process(float(.2*std::sin(t)),float(.2*std::sin(t+150*3.141592653589793/180)+high*std::sin(h)),0,mix);if(i>=int(rate)){a+=y*std::sin(t);b+=y*std::cos(t);const int k=i-int(rate)+1;if(k%window==0){if(k>int(rate*.12)&&k<=int(rate*.36))check(2*std::hypot(a,b)/window>.05,"MIX handoff preserves low tone despite strong high frequency");a=b=0;}}}}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true,2);double left=0,right=0;for(int i=0;i<int(rate*2);++i){const double t=6.283185307179586*120*i/rate;const float d=float(.2*std::sin(t));const float a=p.process(d,float(.2*std::sin(t+150*3.141592653589793/180)),0);const float b=p.process(d,float(.2*std::sin(t-150*3.141592653589793/180)),1);if(i>=int(rate*1.5)){left+=a*a;right+=b*b;}}check(std::sqrt(left/(rate*.5))>.05 && std::sqrt(right/(rate*.5))>.05,"stereo safety prevents severe cancellation in one side");}
 for(double rate : {44100.0,48000.0,96000.0}) for(bool swap : {false,true}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true,2);double left=0,right=0;int count=0;for(int i=0;i<int(rate*2);++i){const double t=6.283185307179586*120*i/rate;const float d=float(.2*std::sin(t)),a=float(.2*std::sin(t+150*3.141592653589793/180)),b=float(.2*std::sin(t+90*3.141592653589793/180));const float l=p.process(d,swap?b:a,0),r=p.process(d,swap?a:b,1);if(i>=int(rate*1.5)){left+=l*l;right+=r*r;++count;}}check(count>0 && std::sqrt(left/count)>.035 && std::sqrt(right/count)>.035 && p.autoPolarityStatus()==4,"conflicting stereo channels use linked compromise");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,true,false);double sum=0;int count=0;for(int i=0;i<int(rate*2);++i){if(i==int(rate))p.set(1,120,false,true);const double t=6.283185307179586*55*i/rate;const float y=p.process(float(.2*std::sin(t)),float(.4*std::sin(t-160*3.141592653589793/180)),0);if(i>=int(rate*1.5)){sum+=y*y;++count;}}check(count>0 && std::sqrt(sum/count)>.05,"AUTO protects low band even in detector deadband");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate automatic,normal;for(auto* p:{&automatic,&normal}){p->prepare(rate);p->set(1,120,true,false);}double a=0,b=0;for(int i=0;i<int(rate*2);++i){if(i==int(rate)){automatic.set(1,120,false,true);normal.set(1,120,false,false);}double t=6.283185307179586*80*i/rate;float d=float(.2*std::sin(t)),w=float(.2*std::sin(t-170*3.141592653589793/180));float x=automatic.process(d,w,0),y=normal.process(d,w,0);if(i>=int(rate*1.5)){a+=x*x;b+=y*y;}}check(b>1e-9 && std::sqrt(a/b)>.45,"AUTO avoids a near ten decibel low-frequency loss");}
 for(double rate : {44100.0,48000.0,96000.0}) for(double hz : {40.0,80.0,120.0,220.0}) for(int degrees : {-180,-120,-60,0,60,120}) for(float wetAmplitude : {.1f,.4f}) {
  LowBandPreserverCandidate p[3];for(int k=0;k<3;++k){p[k].prepare(rate);p[k].set(1,120,k==2,k==0);}
  double energy[3]{};for(int i=0;i<int(rate*1.5);++i){const double phase=6.283185307179586*hz*i/rate;const float dry=float(.2*std::sin(phase)),wet=float(wetAmplitude*std::sin(phase+degrees*3.141592653589793/180));for(int k=0;k<3;++k){const float y=p[k].process(dry,wet,0);if(i>=int(rate))energy[k]+=y*y;}}
  const double best=std::max(energy[1],energy[2]);check(best>1e-9 && energy[0]>best*.1444,"LOW AUTO avoids excessive steady cancellation across phases");
 }
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true);double sum=0;int count=0;for(int i=0;i<int(rate*1.4);++i){double t=6.283185307179586*120*i/rate;float d=float(.2*std::sin(t)),w=float(.2*std::sin(t+(i<int(rate)?0:-3.141592653589793)));float y=p.process(d,w,0);if(i>=int(rate*1.18)&&i<int(rate*1.32)){sum+=y*y;++count;}}check(count>0 && std::sqrt(sum/count)>.08,"LOW AUTO protection responds to a phase change");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true);const int window=int(rate*.04);double a=0,b=0;for(int i=0;i<int(rate*4);++i){const double t=6.283185307179586*120*i/rate,h=6.283185307179586*2000*i/rate;const float dry=float(.2*std::sin(t)),wet=float(.2*std::sin(t+150*3.141592653589793/180)+.8*std::sin(h)),mix=float(.5+.5*std::sin(6.283185307179586*i/(rate*2)));const float y=(1-mix)*dry+mix*p.process(dry,wet,0,mix);if(i>=int(rate)){a+=y*std::sin(t);b+=y*std::cos(t);if((i-int(rate)+1)%window==0){check(2*std::hypot(a,b)/window>.04,"slow MIX automation avoids severe low-band loss");a=b=0;}}}}
 {LowBandPreserver p;p.prepare(48000);p.set(1,120,false,true,2,true);for(int i=0;i<96000;++i){const double t=6.283185307179586*120*i/48000;const float d=float(.2*std::sin(t));p.process(d,float(.2*std::sin(t+150*3.141592653589793/180)),0);p.process(d,float(.2*std::sin(t+90*3.141592653589793/180)),1);}check(p.autoPolarityStatus()==4,"LOW AUTO exposes the stereo compromise status");}
 for(double rate : {44100.0,48000.0,96000.0}) for(bool swap : {false,true}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true,2);for(int i=0;i<int(rate*2);++i){double t=6.283185307179586*120*i/rate;const bool both=i<int(rate);float d=float(.2*std::sin(t)),a=float(.2*std::sin(t+(both?150:-160)*3.141592653589793/180)),b=both?float(.2*std::sin(t+90*3.141592653589793/180)):0;p.process(swap?(both?d:0):d,swap?b:a,0);p.process(swap?d:(both?d:0),swap?a:b,1);if(i==int(rate)-1)check(p.autoPolarityStatus()==4,"stereo conflict entered compromise");}check(p.autoPolarityStatus()!=4,"stereo compromise ends when one side is silent");}
 for(double rate : {44100.0,48000.0,96000.0}) {LowBandPreserverCandidate p;p.prepare(rate);p.set(1,120,false,true,2);float prev[2]{},maxStep=0;for(int i=0;i<int(rate*2);++i){const double t=6.283185307179586*120*i/rate,progress=std::clamp((i/rate-1.0)/.02,0.0,1.0);const float dry=float(.2*std::sin(t)),left=float(.2*std::sin(t+150*3.141592653589793/180)),right=float(.2*((1-progress)*std::sin(t+90*3.141592653589793/180)+progress*std::sin(t-150*3.141592653589793/180)));const float out[2]={p.process(dry,left,0),p.process(dry,right,1)};for(int c=0;c<2;++c){check(std::isfinite(out[c]),"stereo conflict transition finite");if(i>int(rate*.9))maxStep=std::max(maxStep,std::abs(out[c]-prev[c]));prev[c]=out[c];}}check(maxStep<.03f && p.autoPolarityStatus()!=4,"stereo conflict transition is smooth and clears");}
 std::cout<<"Low band preserver tests passed\n";}
