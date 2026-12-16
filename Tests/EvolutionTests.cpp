#include "../Source/Evolution.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

static void check(bool condition, const char* message)
{
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}

// Independent copy of the 0.2.0 algorithm: protects existing session sound.
class LegacyReference {
    struct State { float z1=0, z2=0; };
    struct Coeff { float b0=1,b1=0,b2=0,a1=0,a2=0; };
    State states[2][12]{};
    Coeff coeffs[12]{};
    double sr;
    unsigned long long frame=0;
public:
    explicit LegacyReference(double rate):sr(rate) {}
    float process(float x,int ch,const Evolution::Settings& s) {
        if (ch==0) {
            if ((frame & 63)==0) {
                const int n=std::clamp(s.bands,2,12);
                const double upper=std::max(45.1,std::min(16000.0,sr*0.42));
                const double t=s.loop?s.beatPosition:double(frame)/sr;
                for (int i=0;i<n;++i) {
                    const double offset=i*2.3999632297*(1.0-s.link)+double(s.variation)*0.7234;
                    const double speed=s.bandRate[static_cast<size_t>(i)];
                    double p;
                    if (s.loop) p=2*Evolution::pi*(std::fmod(t,std::max(0.25,s.loopBeats))/std::max(0.25,s.loopBeats))*std::clamp(int(std::round(speed)),1,4)+offset;
                    else p=2*Evolution::pi*double(s.rate)*speed*(1.0+0.045*i*(1.0-s.link))*t+offset;
                    const double shift=std::sin(p+1.3)*double(s.motion)*s.bandMotion[static_cast<size_t>(i)]*0.45;
                    const double base=45.0*std::pow(upper/45.0,double(i)/double(n-1));
                    const double freq=std::clamp(base*std::pow(2.0,shift),20.0,sr*0.45);
                    const double gain=7.0*double(s.depth)*s.bandDepth[static_cast<size_t>(i)]*std::sin(p);
                    const double A=std::pow(10.0,gain/40.0);
                    const double w=2*Evolution::pi*freq/sr;
                    const double alpha=std::sin(w)/(2.0*1.1), a0=1.0+alpha/A;
                    coeffs[i]={float((1.0+alpha*A)/a0),float(-2.0*std::cos(w)/a0),float((1.0-alpha*A)/a0),float(-2.0*std::cos(w)/a0),float((1.0-alpha/A)/a0)};
                }
            }
            ++frame;
        }
        ch=std::clamp(ch,0,1);
        for(int i=0;i<std::clamp(s.bands,2,12);++i) {
            auto& st=states[ch][i]; const auto& c=coeffs[i];
            const float y=c.b0*x+st.z1;
            st.z1=c.b1*x-c.a1*y+st.z2; st.z2=c.b2*x-c.a2*y; x=y;
        }
        return x;
    }
};

int main()
{
    Evolution::Settings defaults;
    check(defaults.style==0 && !defaults.legacy,"new settings defaults");
    for (double sr : {44100.0,48000.0,96000.0}) {
        for (int channels : {1,2}) {
            for (int style=0;style<3;++style) {
                Evolution a,b; a.prepare(sr); b.prepare(sr);
                Evolution::Settings s; s.style=style; s.depth=1; s.motion=1; s.rate=1; s.bands=12;
                s.bandDepth.fill(2); s.bandMotion.fill(2); s.bandRate.fill(4);
                double difference=0;
                for (int i=0;i<int(sr);++i) {
                    if (i==int(sr/3)) { s.bands=2; s.link=1; s.variation=1000; }
                    if (i==int(sr*2/3)) { s.bands=12; s.link=0; s.variation=1; }
                    for (int ch=0;ch<channels;++ch) {
                        const float x=0.1f*std::sin(float(i)*0.13f+ch);
                        const float y=a.process(x,ch,s), z=b.process(x,ch,s);
                        check(std::isfinite(y) && std::abs(y)<10,"bounded extreme processing");
                        check(y==z,"deterministic rendering");
                        difference+=std::abs(y-x);
                    }
                }
                check(difference>1,"effect produces motion");
            }
        }
        Evolution bypass; bypass.prepare(sr); Evolution::Settings zero; zero.depth=0;
        for(int i=0;i<int(sr/2);++i) {
            float x=0.25f*std::sin(float(i)*0.07f);
            check(std::abs(bypass.process(x,0,zero)-x)<1.0e-5f,"zero depth transparent");
        }
        for (bool loop : {false,true}) {
            Evolution old; old.prepare(sr); LegacyReference reference(sr);
            Evolution::Settings s; s.legacy=true; s.loop=loop; s.depth=0.8f; s.motion=0.9f;
            for(int i=0;i<12000;++i) {
                s.beatPosition=double(i)*2/sr;
                if(i==3000) { s.bands=2; s.variation=12; }
                if(i==7000) { s.bands=12; s.bandRate[4]=3.0f; }
                for(int ch=0;ch<2;++ch) {
                    float x=0.2f*std::sin(float(i)*0.11f+ch);
                    check(old.process(x,ch,s)==reference.process(x,ch,s),"0.2.0 legacy compatibility");
                }
            }
        }
    }
    for(int style=0;style<3;++style) {
        Evolution::Settings s; s.loop=true; s.loopBeats=4; s.link=0.2f; s.variation=17; s.style=style;
        for(int band=0;band<12;++band) for(int i=0;i<100;++i) {
            const double pos=i*0.04;
            const double a=Evolution::modulationAt(s,band,pos,true);
            const double b=Evolution::modulationAt(s,band,pos+4,true);
            check(std::abs(a)<=1.000001 && std::abs(a-b)<1e-9,"bounded periodic loop motion");
        }
    }
    {
        Evolution::Settings shapes; shapes.variation=1;
        const double slow=Evolution::modulationAt(shapes,0,0.4,false);
        shapes.style=1; const double rhythmic=Evolution::modulationAt(shapes,0,0.4,false);
        shapes.style=2; const double mutation=Evolution::modulationAt(shapes,0,0.4,false);
        check(std::abs(slow-rhythmic)>0.01 && std::abs(slow-mutation)>0.01,"styles have distinct motion");
        for (int style=0;style<3;++style) {
            Evolution e; e.prepare(48000); Evolution::Settings loop; loop.loop=true; loop.style=style;
            constexpr int period=96000; double difference=0;
            std::vector<float> previousCycle(period);
            for (int i=0;i<period*4;++i) {
                loop.beatPosition=double(i%period)*4.0/period;
                const float y=e.process(0.2f,0,loop);
                if (i>=period*2 && i<period*3) previousCycle[static_cast<size_t>(i%period)]=y;
                if (i>=period*3) {
                    difference+=std::abs(y-0.2f);
                    check(std::abs(y-previousCycle[static_cast<size_t>(i%period)])<1e-5f,"loop render repeats after settling");
                }
                check(std::isfinite(y) && std::abs(y)<10,"loop render bounded");
            }
            check(difference>0.001,"loop render evolves");
        }
    }
    {
        Evolution::Settings mutation; mutation.style=2; mutation.rate=0.25f; mutation.variation=7;
        auto sampleCycle = [](const Evolution::Settings& v, int cycle, double fraction) {
            const double offset=double(v.variation)*0.7234;
            const double position=(double(cycle)+fraction-offset/(2*Evolution::pi))/double(v.rate);
            return Evolution::modulationAt(v,0,position,false);
        };
        int events=0, quiet=0; double first=sampleCycle(mutation,0,0.25); bool differs=false;
        for (int cycle=0;cycle<128;++cycle) {
            const double value=sampleCycle(mutation,cycle,0.25);
            for (int step=0;step<16;++step) {
                const double point=sampleCycle(mutation,cycle,double(step)/16.0);
                check(std::isfinite(point) && std::abs(point)<=1.0,"free mutation is bounded");
            }
            check(value==sampleCycle(mutation,cycle,0.25),"free mutation is deterministic");
            if (std::abs(value-0.2)>0.01) ++events; else ++quiet;
            if (std::abs(value-first)>0.01) differs=true;
            const double before=sampleCycle(mutation,cycle,1.0-1e-6);
            const double after=sampleCycle(mutation,cycle+1,1e-6);
            check(std::abs(before-after)<1e-4,"mutation event boundaries are continuous");
        }
        check(differs && events>=3 && quiet>=64,"free mutation is sparse and differs across cycles");
        Evolution::Settings other=mutation; other.variation=8; bool seedChanges=false;
        for(int cycle=0;cycle<64;++cycle)
            if(std::abs(sampleCycle(mutation,cycle,0.25)-sampleCycle(other,cycle,0.25))>0.01) seedChanges=true;
        check(seedChanges,"variation changes free mutation events");
    }
    Evolution::Settings s; s.depth=1; s.motion=1; s.bands=12;
    Evolution safe, control; safe.prepare(48000); control.prepare(48000);
    for(int i=0;i<3000;++i) {
        const float x=0.2f*std::sin(i*0.1f);
        check(safe.process(x,0,s)==control.process(x,0,s),"matching initial state");
    }
    check(safe.process(0.25f,-1,s)==0.25f && safe.process(0.25f,2,s)==0.25f,"invalid channels bypass");
    check(safe.process(0.1f,0,s)==control.process(0.1f,0,s),"invalid channels do not change state");
    Evolution stereo; stereo.prepare(48000);
    for(int i=0;i<10000;++i) {
        stereo.process(0.5f*std::sin(i*0.1f),0,s);
        check(stereo.process(0,1,s)==0,"stereo state independence");
    }
    for(double sr : {44100.0,48000.0,96000.0}) {
        Evolution e; e.prepare(sr); Evolution::Settings v; v.depth=1; v.motion=1; v.bands=12;
        float previous=0; double maxStep=0;
        for(int i=0;i<int(sr);++i) {
            if (i==int(sr/2)) { v.bands=2; v.depth=0; v.variation=999; v.link=1; }
            float y=e.process(0.2f,0,v);
            if (i>int(sr/2)-128 && i<int(sr/2)+512) maxStep=std::max(maxStep,double(std::abs(y-previous)));
            previous=y;
        }
        check(maxStep<0.01,"smooth settings and band count transition");
    }
    Evolution extreme; extreme.prepare(48000); Evolution::Settings v;
    v.depth=std::numeric_limits<float>::infinity(); v.motion=std::numeric_limits<float>::quiet_NaN();
    v.bandRate.fill(std::numeric_limits<float>::infinity()); v.bands=1000;
    for(int i=0;i<10000;++i) check(std::isfinite(extreme.process(0.1f,0,v)),"nonfinite settings contained");
    for(bool legacy : {false,true}) {
        Evolution e;e.prepare(48000);Evolution::Settings settings;settings.legacy=legacy;settings.bands=12;settings.depth=1;settings.motion=1;settings.bandDepth.fill(2);
        for(int i=0;i<4000;++i)e.process(0.2f*std::sin(i*0.1f),0,settings);
        check(std::isfinite(e.process(std::numeric_limits<float>::max(),0,settings)),"extreme finite input must not poison evolution");
        for(float x : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()})check(std::isfinite(e.process(x,0,settings)),"nonfinite input must not poison evolution");
        for(int i=0;i<48000;++i)check(std::isfinite(e.process(0,0,settings)),"evolution recovers after extreme finite input");
        for(int i=0;i<1000;++i)check(std::isfinite(e.process(0.2f*std::sin(i*0.1f),0,settings)),"evolution remains usable after extreme input");
    }
    {
        for (bool legacy : {false,true}) {
            Evolution e; e.prepare(48000); Evolution::Settings settings;
            settings.legacy=legacy; settings.bands=12; settings.depth=1;
            std::array<float,Evolution::maxBands*5> snapshot{};
            e.copyCoefficients(snapshot);
            for (int band=0; band<Evolution::maxBands; ++band) {
                check(snapshot[band*5]==1 && snapshot[band*5+1]==0 && snapshot[band*5+2]==0 && snapshot[band*5+3]==0 && snapshot[band*5+4]==0,"initial response identity");
            }
            const float first=e.process(1,0,settings);
            e.copyCoefficients(snapshot);
            double expected=1;
            for (int band=0; band<Evolution::maxBands; ++band) expected*=snapshot[band*5];
            check(std::abs(first-expected)<1e-5,"snapshot matches first impulse sample");
            for (int i=0;i<8000;++i) e.process(0,0,settings);
            e.copyCoefficients(snapshot);
            auto before=snapshot;
            settings.bands=2;
            e.process(0,0,settings);
            e.copyCoefficients(snapshot);
            if (legacy) {
                for (int band=2;band<Evolution::maxBands;++band)
                    check(snapshot[band*5]==1 && snapshot[band*5+1]==0 && snapshot[band*5+2]==0 && snapshot[band*5+3]==0 && snapshot[band*5+4]==0,"legacy inactive response identity");
            } else {
                check(snapshot[11*5+1]!=0 && snapshot[11*5+1]!=before[11*5+1],"snapshot includes fading band");
            }
            e.prepare(48000); e.copyCoefficients(snapshot);
            check(snapshot[0]==1 && snapshot[1]==0 && snapshot[59]==0,"prepare resets response");
        }
    }
    // A one-beat loop at 44.1 kHz / 120 BPM has 22050 samples, not a
    // multiple of the 64-sample control interval. After settling, identical
    // loop positions must produce identical evolution output.
    {
        Evolution e; e.prepare(44100); Evolution::Settings s;
        s.loop=true; s.loopBeats=1; s.hostSync=true; s.depth=0.8f; s.motion=0.8f;
        constexpr int period=22050; int previousBucket=-1;
        std::vector<float> reference(period); float error=0;
        for(int i=0;i<period*7;++i) {
            const int phase=i%period, bucket=phase/64;
            s.beatPosition=double(phase)/period; s.controlTick=bucket!=previousBucket; previousBucket=bucket;
            const float x=float(0.2*std::sin(2.0*Evolution::pi*110.0*phase/period));
            const float y=e.process(x,0,s);
            if(i/period==5) reference[size_t(phase)]=y;
            if(i/period==6) error=std::max(error,std::abs(y-reference[size_t(phase)]));
        }
        std::cout << "Nonaligned loop error=" << error << '\n';
        check(error<1e-5f,"host-synced evolution repeats nonaligned loop");
    }
    for(double rate : {44100.0,48000.0,96000.0}) for(bool legacy : {false,true}) {
        Evolution e;e.prepare(rate);e.setLayoutChannels(1);Evolution::Settings s;s.depth=1;s.legacy=legacy;
        auto signal=[rate](int i){return float(.2*std::sin(2*Evolution::pi*220*i/rate));};
        for(int i=0;i<int(rate);++i)e.process(signal(i),0,s);e.setLayoutChannels(2);double error=0,energy=0;
        for(int i=int(rate);i<int(rate*1.1);++i){float x=signal(i),l=e.process(x,0,s),r=e.process(x,1,s);error+=(l-r)*(l-r);energy+=l*l+r*r;}
        check(energy>1 && error<1e-8,"mono-to-stereo evolution preserves centered audio in both processing paths");
    }
    std::cout << "Evolution tests passed\n";
}








