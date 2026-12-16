#include "../Source/VoiceFusion.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <utility>

static void check(bool condition, const char* message)
{
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
static void nyquistPartialTest()
{
    using S=VoiceFusion::Settings;
    auto v=std::make_unique<VoiceFusion>();v->prepare(8000);
    S k;k.source=S::Source::InternalAuto;k.waveform=S::Waveform::SoftSaw;k.blend=0;
    for(int note : {69,79}) {
        v->reset();k.autoMidiNote=note;k.carrierFine=note==79 ? 30 : 0;
        const double hz=440.0*std::pow(2.0,(note-69.0)/12.0+k.carrierFine/1200.0);
        double re=0,im=0;int count=0;
        for(int i=0;i<32000;++i){const double x=v->process(0,0,0,k);if(i>=8000){const double phase=6.283185307179586*5*hz*i/8000;re+=x*std::cos(phase);im+=x*std::sin(phase);++count;}}
        const double partial=2*std::hypot(re,im)/count;
        std::cout<<"carrier fifth partial note "<<note<<"="<<partial<<"\n";
        check(note==79 ? partial<0.03 : partial>0.09 && partial<0.11,"additive carrier partial fades only near Nyquist");
    }
    v->prepare(44100);k.autoMidiNote=84;k.carrierOctave=2;k.carrierFine=60;
    const double hz=440.0*std::pow(2.0,(84.0-69.0)/12.0+2.0+60.0/1200.0);
    double re=0,im=0;int count=0;
    for(int i=0;i<88200;++i){const double x=v->process(0,0,0,k);if(i>=22050){const double phase=6.283185307179586*5*hz*i/44100;re+=x*std::cos(phase);im+=x*std::sin(phase);++count;}}
    const double partial=2*std::hypot(re,im)/count;
    std::cout<<"44.1 kHz near-Nyquist carrier partial="<<partial<<"\n";
    check(partial<0.03,"high internal carrier partial fades near Nyquist at 44.1 kHz");
}
static void noiseRateCompTest()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) for(auto wave : {S::Waveform::Noise,S::Waveform::Sine}) {
  auto plain=std::make_unique<VoiceFusion>(),compensated=std::make_unique<VoiceFusion>();plain->prepare(rate);compensated->prepare(rate);
  S a,b;a.source=b.source=S::Source::InternalAuto;a.waveform=b.waveform=wave;a.blend=b.blend=0;b.noiseRateComp=1;
  double before=0,after=0;for(int i=0;i<int(rate);++i){const float x=plain->process(0,0,0,a),y=compensated->process(0,0,0,b);if(i>=int(rate*.5)){before+=double(x)*x;after+=double(y)*y;}}
  const double ratio=std::sqrt(after/before),expected=wave==S::Waveform::Noise ? std::sqrt(rate/48000.0) : 1.0;
  std::cout<<"Noise rate compensation "<<rate<<" waveform="<<int(wave)<<" ratio="<<ratio<<"\n";
  check(std::abs(ratio-expected)<.01,"noise rate compensation must scale only the noise oscillator");
 }
 auto plain=std::make_unique<VoiceFusion>(),automated=std::make_unique<VoiceFusion>();
 plain->prepare(96000);automated->prepare(96000);
 S a,b;a.source=b.source=S::Source::InternalAuto;a.waveform=b.waveform=S::Waveform::Noise;a.blend=b.blend=0;
 for(int i=0;i<9600;++i){plain->process(0,0,0,a);automated->process(0,0,0,b);}
 b.noiseRateComp=1;float previous=1;int compared=0;
 for(int i=0;i<9600;++i){float x=0,y=0;plain->process(0,0,0,a,0,&x);automated->process(0,0,0,b,0,&y);if(std::abs(x)>1e-4f){const float ratio=y/x;check(std::abs(ratio-previous)<.01f,"noise rate automation must ramp smoothly");previous=ratio;++compared;}}
 check(compared>1000 && std::abs(previous-std::sqrt(2.0f))<.01f,"noise rate automation must reach its target");
 for(auto wave : {S::Waveform::Sine,S::Waveform::Saw}) {
  auto off=std::make_unique<VoiceFusion>(),on=std::make_unique<VoiceFusion>();off->prepare(96000);on->prepare(96000);
  S x,y;x.source=y.source=S::Source::InternalAuto;x.waveform=y.waveform=wave;x.blend=y.blend=0;x.noiseMix=y.noiseMix=.7f;x.subLevel=y.subLevel=1;y.noiseRateComp=1;
  for(int i=0;i<48000;++i)check(off->process(0,0,0,x)==on->process(0,0,0,y),"noise rate compensation must not change pitched, sub, or added noise components");
 }
}
static void ultrasonicCarrierTest()
{
    using S=VoiceFusion::Settings;
    for(double rate : {44100.0,48000.0,96000.0}) for(auto wave : {S::Waveform::Sine,S::Waveform::Saw,S::Waveform::Square,S::Waveform::Pulse25,S::Waveform::SoftSaw}) {
        auto v=std::make_unique<VoiceFusion>();v->prepare(rate);
        S s;s.source=S::Source::InternalMidi;s.waveform=wave;s.blend=0;s.carrierOctave=2;
        v->noteOn(127,1.0f);
        double energy=0;int count=0;
        for(int i=0;i<int(rate);++i){const float x=v->process(0,0,0,s);if(i>=int(rate*.5)){energy+=double(x)*x;++count;}}
        const double rms=std::sqrt(energy/count);
        std::cout<<"Ultrasonic MIDI carrier "<<rate<<" RMS="<<rms<<"\n";
        check(rms<1e-4,"unrepresentable MIDI pitch must not become a near-Nyquist tone");
    }
    auto noise=std::make_unique<VoiceFusion>();noise->prepare(44100);
    S settings;settings.source=S::Source::InternalMidi;settings.waveform=S::Waveform::Noise;settings.blend=0;settings.carrierOctave=2;
    noise->noteOn(127,1.0f);double energy=0;
    for(int i=0;i<22050;++i){const float x=noise->process(0,0,0,settings);if(i>=11025)energy+=double(x)*x;}
    check(energy>100,"noise carrier remains available at high MIDI notes");
    auto sub=std::make_unique<VoiceFusion>();sub->prepare(44100);
    settings.waveform=S::Waveform::Sine;settings.subLevel=1;settings.subOctaves=2;
    sub->noteOn(127,1.0f);energy=0;
    for(int i=0;i<44100;++i){const float x=sub->process(0,0,0,settings);if(i>=22050)energy+=double(x)*x;}
    check(energy>100,"audible sub oscillator survives an ultrasonic main oscillator");
}
static void wideCoveragePeakTest()
{
    for (int count : {8,12}) {
        auto vocoder=std::make_unique<VoiceFusion>();vocoder->prepare(48000.0);
        VoiceFusion::Settings settings;settings.source=VoiceFusion::Settings::Source::InternalAuto;settings.blend=1.0f;
        settings.filterStages=2;settings.bandCount=count;settings.bandwidth=2.0f;
        settings.adaptiveSparseOverlap=true;
        double peak=0,energy=0;
        for(int i=0;i<24000;++i) {
            const float input=float(.2*std::sin(6.283185307179586*180*i/48000));
            const float wet=vocoder->process(input,0,0,settings);
            if(i>=12000){peak=std::max(peak,double(std::abs(wet)));energy+=wet*wet;}
        }
        std::cout<<count<<"-band wide Auto peak="<<peak<<" RMS="<<std::sqrt(energy/12000)<<"\n";
        check(peak<1.0 && energy/12000>0.01,"wide Full Coverage internal carrier controls overlap gain");
    }
}
static void evenCoverageDetectorTest()
{
    auto detailed=std::make_unique<VoiceFusion>(),even=std::make_unique<VoiceFusion>();
    detailed->prepare(48000.0);even->prepare(48000.0);
    VoiceFusion::Settings old,wide;
    old.source=wide.source=VoiceFusion::Settings::Source::Input;
    old.bandCount=wide.bandCount=24;old.filterStages=wide.filterStages=2;
    old.releaseMs=wide.releaseMs=15.0f;wide.evenCoverage=true;
    double difference=0;
    for(int i=0;i<24000;++i){
        const float amp=i%3600<2400 ? 0.2f : 0.0f;
        const float x=amp*float(std::sin(6.283185307179586*220*i/48000));
        detailed->process(x,0,0,old);even->process(x,0,0,wide);
        if(i%512==0){float a[48]{},b[48]{};detailed->copyEnvelopes(a);even->copyEnvelopes(b);
            for(int band=0;band<24;++band)difference+=std::abs(double(a[band])-double(b[band]));}
    }
    std::cout<<"Even Coverage analysis envelope difference="<<difference<<"\n";
    check(difference<1e-4,"Even Coverage keeps short-release detector selectivity");
}
static void evenCoverageInternalTrackingTest()
{
    auto detailed=std::make_unique<VoiceFusion>(),even=std::make_unique<VoiceFusion>();
    detailed->prepare(48000.0);even->prepare(48000.0);
    VoiceFusion::Settings old,wide;
    old.source=wide.source=VoiceFusion::Settings::Source::InternalAuto;
    old.bandCount=wide.bandCount=24;old.filterStages=wide.filterStages=2;
    old.releaseMs=wide.releaseMs=15.0f;wide.evenCoverage=true;
    double difference=0,energy=0;
    for(int i=0;i<24000;++i){
        const float amp=i%3600<2400 ? 0.2f : 0.0f;
        const float x=amp*float(std::sin(6.283185307179586*220*i/48000));
        const float a=detailed->process(x,0,0,old),b=even->process(x,0,0,wide);
        difference+=std::abs(double(a)-double(b));energy+=double(a)*a;
    }
    std::cout<<"Even Coverage Auto short-release output difference="<<difference<<"\n";
    check(energy>1.0 && difference<1e-3,"internal carrier keeps narrow short-release spectral transfer");
}
static void evenCoverageRateTest()
{
    for(double rate : {44100.0,48000.0,96000.0}){
        const auto render=[&](bool evenCoverage){
            auto vocoder=std::make_unique<VoiceFusion>();vocoder->prepare(rate);
            VoiceFusion::Settings settings;settings.source=VoiceFusion::Settings::Source::Input;
            settings.bandCount=24;settings.filterStages=2;settings.evenCoverage=evenCoverage;
            double power=0,peak=0;
            const int length=int(rate);
            for(int i=0;i<length;++i){
                const float x=float(.2*std::sin(6.283185307179586*4500*i/rate));
                const float y=vocoder->process(x,0,0,settings);
                if(i>=length/2){power+=double(y)*y;peak=std::max(peak,double(std::abs(y)));}
            }
            return std::pair<double,double>{std::sqrt(power/double(length-length/2)),peak};
        };
        const auto detailed=render(false),even=render(true);
        std::cout<<"Even Coverage 4.5 kHz "<<rate<<" Hz RMS "<<detailed.first<<" -> "<<even.first<<" peak="<<even.second<<"\n";
        check(std::isfinite(even.first) && even.first>detailed.first*4.0 && even.first>0.04 && even.second<1.0,
              "Even Coverage fills 24-band Direct holes at 44.1, 48 and 96 kHz");
    }
}
static void evenCoverageCountSwitchTest()
{
    for(double rate : {44100.0,48000.0,96000.0})
        for(const auto scenario : {std::pair<int,double>{24,100.0},{8,8000.0}}){
            auto vocoder=std::make_unique<VoiceFusion>();vocoder->prepare(rate);
            VoiceFusion::Settings settings;settings.source=VoiceFusion::Settings::Source::Input;
            settings.evenCoverage=true;settings.filterStages=2;settings.bandCount=scenario.first;
            const int change=int(rate*0.3),length=int(rate*0.62);
            double before=0,during=0,after=0;int b=0,d=0,a=0;
            for(int i=0;i<length;++i){
                if(i==change)settings.bandCount=48;
                const float input=float(.2*std::sin(6.283185307179586*scenario.second*i/rate));
                const float wet=vocoder->process(input,0,0,settings);
                if(!std::isfinite(wet)){check(false,"Even Coverage band switch output stays finite");}
                if(i>=change-int(rate*.02) && i<change){before+=double(wet)*wet;++b;}
                if(i>=change+int(rate*.005) && i<change+int(rate*.015)){during+=double(wet)*wet;++d;}
                if(i>=change+int(rate*.08) && i<change+int(rate*.1)){after+=double(wet)*wet;++a;}
            }
            before=std::sqrt(before/b);during=std::sqrt(during/d);after=std::sqrt(after/a);
            std::cout<<"Even Coverage count "<<scenario.first<<"->48 "<<rate<<" Hz tone "<<scenario.second
                     <<" RMS="<<before<<"/"<<during<<"/"<<after<<"\n";
            check(before>0.01 && after>0.01 && during>std::min(before,after)*0.65
                  && during<std::max(before,after)*1.3,
                  "Even Coverage band count automation keeps audible level through the crossfade");
        }
}
static float signal(int i, float step = 0.071f) { return 0.5f * std::sin(i * step); }

static void holdSwitchTests();
static void detectorSwitchTests();
static void voiceStealTests();
static void stereoLinkSymmetryTests();
static void upperBandBoundaryTests();
static void nonfiniteControlTests();
static void colorAutomationTests();
static void stealContinuityTests();
static void overlappingSameNoteTests();
static void stolenOverlapTests();
static void invalidNoteOffTests();
static void inactiveStolenOverlapTests();

int main()
{
    noiseRateCompTest();
    using S = VoiceFusion::Settings;
    auto aStorage=std::make_unique<VoiceFusion>(), bStorage=std::make_unique<VoiceFusion>();
    VoiceFusion& a=*aStorage; VoiceFusion& b=*bStorage;
    a.prepare(48000); b.prepare(48000);
    S s;
    s.source = S::Source::InternalMidi;
    s.blend = 1.0f;
    for (int i = 0; i < 4096; ++i)
        check(a.process(signal(i), 0, 0, s) == 0, "MIDI without notes is silent");
    a.noteOn(60, 1);
    double energy = 0;
    for (int i = 0; i < 24000; ++i) energy += std::abs(a.process(signal(i), 0, 0, s));
    check(energy > 10, "modulator and MIDI carrier produce vocoded output");
    a.noteOff(60);
    for (int i = 0; i < 16000; ++i) (void)a.process(signal(i), 0, 0, s);
    check(a.process(signal(1), 0, 0, s) == 0, "MIDI release eventually reaches silence");

    a.reset(); b.reset();
    s.source = S::Source::InternalAuto;
    s.waveform = S::Waveform::Noise;
    for (int i = 0; i < 16000; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) {
            float x = a.process(signal(i), 0, ch, s);
            float y = b.process(signal(i), 0, ch, s);
            check(std::isfinite(x) && x == y, "noise is finite and deterministic");
        }
    }
    a.reset(); b.reset();
    s.waveform = S::Waveform::Saw;
    for (int i = 0; i < 12000; ++i) {
        float x = a.process(signal(i), 0, 0, s);
        (void)a.process(0, 0, 1, s);
        float y = b.process(signal(i), 0, 0, s);
        check(x == y, "other channel does not advance or contaminate channel 0");
    }
    a.reset();
    s.source = S::Source::Sidechain;
    s.sidechainPresent = false;
    s.blend = 0;
    for (int i = 0; i < 1000; ++i)
        check(a.process(signal(i), 0.7f, 0, s) == 0, "absent sidechain silences carrier");
    s.sidechainPresent = true;
    check(std::abs(a.process(0.2f, 0.7f, 0, s) - 0.7f) < 1e-6f, "vocode blend zero is carrier");
    s.mode = S::Mode::Fusion;
    s.blend = 1;
    check(std::abs(a.process(0.2f, 0.7f, 0, s) - 0.14f) > 1e-3f, "fusion is spectral transfer, not ring modulation");
    s.blend = 0;
    energy = 0;
    for (int i = 0; i < 24000; ++i)
        energy += std::abs(a.process(signal(i), signal(i, 0.037f), 0, s));
    check(energy > 1, "sidechain vocoder responds");
    a.reset(); s.source = S::Source::InternalMidi; s.mode = S::Mode::Vocode; s.blend = 0;
    a.noteOn(60, 1); a.noteOn(72, 1); a.noteOff(72);
    energy = 0;
    for (int i = 0; i < 1024; ++i) energy += std::abs(a.process(0, 0, 0, s));
    check(energy > 1, "releasing last played note restores held note");
    a.noteOff(60);
    for (int i = 0; i < 16000; ++i) (void)a.process(1, 1, 0, s);
    check(a.process(1, 1, 0, s) == 0, "all notes released after envelope tail");
    a.reset(); s.source = S::Source::Sidechain; s.sidechainPresent = true; s.blend = 1;
    for (int i = 0; i < 1000; ++i)
        check(std::isfinite(a.process(std::numeric_limits<float>::quiet_NaN(),
                                    std::numeric_limits<float>::infinity(), 0, s)),
              "invalid inputs do not poison state");
    // Matching analysis and carrier bands should transmit more energy than
    // a distant modulator band for the same carrier.
    a.reset(); b.reset(); s = S{}; s.source = S::Source::Sidechain;
    s.sidechainPresent = true; s.blend = 1;
    double matched = 0, mismatched = 0;
    for (int i = 0; i < 48000; ++i) {
        const float carrier = 0.5f * std::sin(float(i) * 0.052359878f);
        const float near = carrier;
        const float far = 0.5f * std::sin(float(i) * 0.392699082f);
        const float x = a.process(near, carrier, 0, s);
        const float y = b.process(far, carrier, 0, s);
        if (i > 6000) { matched += std::abs(x); mismatched += std::abs(y); }
    }
    check(matched > mismatched * 2, "filterbank follows modulator spectrum");
    // Reversing the two signals and transfer direction must preserve the result.
    a.reset(); b.reset(); s = S{}; s.source = S::Source::Sidechain;
    s.sidechainPresent = true; s.mode = S::Mode::Fusion; s.blend = 0;
    S reverse = s; reverse.blend = 1;
    VoiceFusion midpoint; midpoint.prepare(48000);
    S middle = s; middle.blend = 0.5f;
    double reverseEnergy = 0, midpointError = 0;
    for (int i = 0; i < 16000; ++i) {
        const float x = signal(i, 0.052f) + signal(i, 0.19f) * 0.3f;
        const float y = signal(i, 0.13f);
        const float forward = a.process(x, y, 0, s);
        const float reversed = b.process(y, x, 0, reverse);
        const float mid = midpoint.process(x, y, 0, middle);
        // Symmetry compares swapped signals; separately compare midpoint below.
        check(std::abs(forward - reversed) < 1e-6f, "reverse transfer swaps envelope and synthesis");
        reverseEnergy += std::abs(reversed);
        (void)mid;
    }
    check(reverseEnergy > 1, "reverse spectral transfer responds");
    a.reset(); b.reset(); midpoint.reset();
    for (int i = 0; i < 16000; ++i) {
        const float x = signal(i, 0.052f), y = signal(i, 0.13f);
        float f = a.process(x, y, 0, s);
        float r = b.process(x, y, 0, reverse);
        float m = midpoint.process(x, y, 0, middle);
        midpointError += std::abs(m - (f + r) * 0.5f);
    }
    check(midpointError < 0.001, "fusion blend crossfades both spectral directions");
    check(S{}.color == 0.0f, "color defaults to neutral");
    a.reset(); s = S{}; s.source = S::Source::InternalMidi;
    s.waveform = S::Waveform::Square; s.blend = 0;
    a.noteOn(60, 1);
    const float firstAttack = a.process(0, 0, 0, s);
    check(std::abs(firstAttack) < 0.02f, "MIDI attack starts smoothly");
    for (int i = 0; i < 4000; ++i) (void)a.process(0, 0, 0, s);
    a.noteOff(60);
    double releaseEnergy = 0;
    for (int i = 0; i < 1000; ++i) releaseEnergy += std::abs(a.process(0, 0, 0, s));
    check(releaseEnergy > 1, "MIDI release has a tail");
    for (int i = 0; i < 20000; ++i) (void)a.process(0, 0, 0, s);
    check(a.process(0, 0, 0, s) == 0, "MIDI release reaches exact silence");
    for (auto wave : { S::Waveform::Saw, S::Waveform::Square }) {
        a.reset(); s = S{}; s.blend = 0; s.autoMidiNote = 84; s.waveform = wave;
        float last = a.process(0, 0, 0, s), maxJump = 0;
        for (int i = 0; i < 12000; ++i) {
            float now = a.process(0, 0, 0, s);
            maxJump = std::max(maxJump, std::abs(now - last));
            last = now;
        }
        check(maxJump < 1.5f, "oscillator transition is band-limited");
    }
    // At 48 kHz the 55th harmonic of 440 Hz aliases to 23.8 kHz.
    // Compare that coherent DFT bin against equivalent naive oscillators.
    for (auto wave : { S::Waveform::Saw, S::Waveform::Square }) {
        a.reset(); s = S{}; s.blend = 0; s.autoMidiNote = 69; s.waveform = wave;
        double realBlep = 0, imagBlep = 0, realNaive = 0, imagNaive = 0;
        constexpr double pi = 3.14159265358979323846;
        for (int i = 0; i < 48000; ++i) {
            const double phase = double((i * 11) % 1200) / 1200.0;
            const double naive = wave == S::Waveform::Saw ? 2.0 * phase - 1.0
                                                          : (phase < 0.5 ? 1.0 : -1.0);
            const double corrected = a.process(0, 0, 0, s);
            const double angle = 2.0 * pi * 23800.0 * double(i) / 48000.0;
            const double cs = std::cos(angle), sn = std::sin(angle);
            realBlep += corrected * cs; imagBlep += corrected * sn;
            realNaive += naive * cs; imagNaive += naive * sn;
        }
        const double correctedPower = realBlep * realBlep + imagBlep * imagBlep;
        const double naivePower = realNaive * realNaive + imagNaive * imagNaive;
        check(naivePower > 1.0 && correctedPower < naivePower * 0.25,
              "polyBLEP reduces measured alias energy");
    }
    // Automatic pitch is observable directly at blend zero.
    nyquistPartialTest();
    ultrasonicCarrierTest();
    a.reset(); s = S{}; s.blend = 0; s.waveform = S::Waveform::Sine;
    s.autoMidiNote = 48;
    int crossings = 0; float previous = 0;
    for (int i = 0; i < 48000; ++i) {
        const float y = a.process(0, 0, 0, s);
        if (previous <= 0 && y > 0) ++crossings;
        previous = y;
    }
    check(crossings >= 130 && crossings <= 132, "auto MIDI note 48 is approximately 130.8 Hz");
    a.reset(); b.reset();
    s.autoMidiNote = -100;
    S clamped = s; clamped.autoMidiNote = 24;
    for (int i = 0; i < 2000; ++i)
        check(a.process(0, 0, 0, s) == b.process(0, 0, 0, clamped), "auto pitch lower clamp");
    a.reset(); b.reset();
    s.autoMidiNote = 999; clamped.autoMidiNote = 84;
    for (int i = 0; i < 2000; ++i)
        check(a.process(0, 0, 0, s) == b.process(0, 0, 0, clamped), "auto pitch upper clamp");
    a.reset(); s = S{}; s.blend = 1;
    for (int i = 0; i < 4000; ++i)
        check(a.process(0, 0, 0, s) == 0, "silent modulator yields silent vocoder");
    a.reset(); b.reset();
    S dark = s, bright = s; dark.color = 0; bright.color = 1;
    double colorDifference = 0;
    for (int i = 0; i < 12000; ++i)
        colorDifference += std::abs(a.process(signal(i), 0, 0, dark) -
                                    b.process(signal(i), 0, 0, bright));
    check(colorDifference > 1, "color changes band balance");
    for (auto waveform : { S::Waveform::Saw, S::Waveform::Square,
                           S::Waveform::Sine, S::Waveform::Noise, S::Waveform::Triangle, S::Waveform::SoftSaw, S::Waveform::SoftSquare, S::Waveform::Organ, S::Waveform::Pulse25, S::Waveform::Fifth }) {
        a.reset(); s.waveform = waveform; s.blend = 0;
        double waveEnergy = 0;
        for (int i = 0; i < 1024; ++i) waveEnergy += std::abs(a.process(0, 0, 0, s));
        check(waveEnergy > 1, "each internal waveform produces a carrier");
    }
    // The actual synthesis bank responds to band count and envelope controls.
    {
        const auto render=[](bool fullCoverage) {
            VoiceFusion vocoder;vocoder.prepare(48000.0);
            S settings;settings.source=S::Source::Input;settings.blend=1.0f;
            settings.filterStages=2;settings.bandCount=12;
            settings.adaptiveSparseOverlap=fullCoverage;
            double power=0;
            for(int i=0;i<48000;++i) {
                const float input=float(.2*std::sin(6.283185307179586*250*i/48000));
                const float wet=vocoder.process(input,0,0,settings);
                if(i>=24000) power+=wet*wet;
            }
            return std::sqrt(power/24000);
        };
        const double classic=render(false),full=render(true);
        std::cout<<"Sparse 12-band 250 Hz Direct RMS classic="<<classic<<" full="<<full<<"\n";
        check(full>0.08 && full>classic*10,"full coverage fills the 12-band Direct spectral hole");
    }
    {
        const auto render=[](bool evenCoverage) {
            auto vocoder=std::make_unique<VoiceFusion>();vocoder->prepare(48000.0);
            S settings;settings.source=S::Source::Input;settings.blend=1.0f;
            settings.filterStages=2;settings.bandCount=24;
            settings.bandwidth=evenCoverage ? 2.0f : 1.0f;
            double power=0;
            for(int i=0;i<24000;++i) {
                const float input=float(.2*std::sin(6.283185307179586*4500*i/48000));
                const float wet=vocoder->process(input,0,0,settings);
                if(i>=12000)power+=wet*wet;
            }
            return std::sqrt(power/12000);
        };
        const double narrow=render(false),wide=render(true);
        std::cout<<"24-band 4.5 kHz Direct RMS narrow="<<narrow<<" even-width reference="<<wide<<"\n";
        check(wide>0.07 && wide>narrow*8,"even-width bank covers the 24-band tonal hole");
    }
    // Wide sparse banks must not turn a modest modulator into a clipped
    // internal-carrier output merely because the overlap multiplies BANDWIDTH.
    wideCoveragePeakTest();
    evenCoverageDetectorTest();
    evenCoverageInternalTrackingTest();
    evenCoverageRateTest();
    evenCoverageCountSwitchTest();
    {
        VoiceFusion coarse, fine, fast, slow;
        S c, f, quick, lazy;
        c.bandCount=8; f.bandCount=48;
        quick.attackMs=0.2f; lazy.attackMs=200.0f;
        double bankDifference=0, fastEnergy=0, slowEnergy=0;
        for(int i=0;i<4800;++i) {
            const float input=signal(i,0.13f)+signal(i,0.41f)*0.3f;
            bankDifference+=std::abs(coarse.process(input,0,0,c)-fine.process(input,0,0,f));
            if(i<480) { fastEnergy+=std::abs(fast.process(input,0,0,quick)); slowEnergy+=std::abs(slow.process(input,0,0,lazy)); }
        }
        check(bankDifference>1.0,"vocoder count changes actual spectral synthesis");
        check(fastEnergy>slowEnergy*2.0,"attack changes actual vocoder onset");
    }
    {
        VoiceFusion chord;
        S keys; keys.source=S::Source::InternalMidi; keys.waveform=S::Waveform::Sine; keys.blend=0;
        chord.noteOn(60,1); chord.noteOn(64,1); chord.noteOn(67,1);
        double real[3]={}, imaginary[3]={};
        const int notes[3]={60,64,67};
        for(int i=0;i<48000;++i) {
            const float y=chord.process(0,0,0,keys);
            if(i>4800) for(int n=0;n<3;++n) {
                const double hz=440.0*std::pow(2.0,(notes[n]-69)/12.0);
                const double angle=6.283185307179586*hz*i/48000;
                real[n]+=y*std::cos(angle); imaginary[n]+=y*std::sin(angle);
            }
        }
        for(int n=0;n<3;++n) check(std::hypot(real[n],imaginary[n])>1000,"MIDI chord retains every note");
        chord.noteOff(60); chord.noteOff(64); chord.noteOff(67);
        for(int i=0;i<20000;++i) chord.process(0,0,0,keys);
        check(chord.process(0,0,0,keys)==0,"polyphonic release reaches silence");
    }
    {
        VoiceFusion frozen;
        S freeze;
        for(int i=0;i<48000;++i) frozen.process(signal(i),0,0,freeze);
        freeze.freeze=true;
        double heldEnergy=0, releasedEnergy=0;
        for(int i=0;i<24000;++i) heldEnergy+=std::abs(frozen.process(0,0,0,freeze));
        freeze.freeze=false;
        for(int i=0;i<48000;++i) {
            const float y=frozen.process(0,0,0,freeze);
            if(i>36000) releasedEnergy+=std::abs(y);
        }
        check(heldEnergy>1,"freeze retains the modulator envelope after input stops");
        check(releasedEnergy<heldEnergy*0.01,"unfreeze resumes envelope release");
    }
    {
        VoiceFusion many;
        S keys; keys.source=S::Source::InternalMidi; keys.blend=0;
        for(int note=0;note<128;++note) {
            many.noteOn(note,0.8f);
            for(int i=0;i<20;++i) {
                const float left=many.process(0,0,0,keys), right=many.process(0,0,1,keys);
                check(std::isfinite(left) && std::abs(left)<8,"bounded voice stealing");
                check(left==right,"MIDI carrier stereo consistency");
            }
        }
        for(int note=0;note<128;++note) many.noteOff(note);
        for(int i=0;i<30000;++i) {
            many.process(0,0,0,keys); many.process(0,0,1,keys);
        }
        check(many.process(0,0,0,keys)==0 && many.process(0,0,1,keys)==0,"stolen notes do not remain stuck");
    }
    {
        VoiceFusion v;
        S k; k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0;
        v.noteOn(1,60,1); v.noteOn(2,60,1);
        for(int i=0;i<4000;++i) v.process(0,0,0,k);
        v.allNotesOff(1,true);
        double remaining=0;
        for(int i=0;i<4000;++i) remaining+=std::abs(v.process(0,0,0,k));
        check(remaining>100,"channel all-notes-off leaves other channel sounding");
        v.noteOff(2,60);
        for(int i=0;i<20000;++i) v.advanceInactiveMidi(k,1);
        check(v.process(0,0,0,k)==0,"inactive MIDI release reaches silence");
    }
    {
        VoiceFusion legacy, explicitChannel;
        S k; k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0;
        legacy.noteOn(60,0.8f); explicitChannel.noteOn(1,60,0.8f);
        legacy.setPitchWheel(9000,2); explicitChannel.setPitchWheel(1,9000,2);
        legacy.setChannelPressure(80); explicitChannel.setChannelPressure(1,80);
        legacy.controller(1,70,k); explicitChannel.controller(1,1,70,k);
        for(int i=0;i<4000;++i)
            check(legacy.process(0,0,0,k)==explicitChannel.process(0,0,0,k),"legacy MIDI APIs match channel 1");
        legacy.noteOff(60); explicitChannel.noteOff(1,60);
        for(int i=0;i<4000;++i)
            check(legacy.process(0,0,0,k)==explicitChannel.process(0,0,0,k),"legacy note off matches channel 1");
    }
    {
        VoiceFusion v; S k; k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0; k.sustainPedal=true;
        v.noteOn(1,60,1); v.noteOn(2,67,1); v.controller(1,64,127,k);
        for(int i=0;i<4000;++i) v.process(0,0,0,k);
        v.noteOff(1,60); v.noteOff(2,67);
        for(int i=0;i<30000;++i) v.advanceInactiveMidi(k,2);
        double held=0; for(int i=0;i<4000;++i) held+=std::abs(v.process(0,0,0,k));
        check(held>100,"sustain retains only its channel while inactive");
        v.controller(1,64,0,k);
        for(int i=0;i<30000;++i) v.advanceInactiveMidi(k,2);
        check(v.process(0,0,0,k)==0 && v.process(0,0,1,k)==0,"pedal release decays both stored audio channels");
    }
    {
        VoiceFusion changed, reference;
        S k; k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0;
        k.unison=true; k.wheelToUnison=1; k.pressureDepth=1; k.softDepth=1;
        changed.noteOn(2,60,1); reference.noteOn(2,60,1);
        changed.setPitchWheel(1,16383,2); changed.setChannelPressure(1,127);
        changed.controller(1,1,127,k); changed.controller(1,67,127,k);
        for(int i=0;i<8000;++i)
            check(changed.process(0,0,0,k)==reference.process(0,0,0,k),"channel 1 controllers do not alter channel 2 voice");
    }
    {
        VoiceFusion v; S k; float envelopes[48]{};
        k.hostSync=true; k.controlTick=true; k.bandCount=8;
        v.process(0,0,0,k);
        check(v.copyEnvelopes(envelopes)==8,"host tick configures immediately");
        k.controlTick=false; k.bandCount=48;
        for(int i=0;i<70;++i) v.process(0,0,0,k);
        check(v.copyEnvelopes(envelopes)==8,"host sync waits for control tick");
        k.controlTick=true; v.process(0,0,0,k);
        check(v.copyEnvelopes(envelopes)==48,"short or irregular host intervals configure at tick");
        k.controlTick=false; k.bandCount=8; v.process(0,0,0,k);
        k.controlTick=true; v.process(0,0,0,k);
        check(v.copyEnvelopes(envelopes)==48,"nearby tick preserves the in-progress transition");
        for(int i=0;i<1100;++i) { k.controlTick=(i%63)==0; v.process(0,0,0,k); }
        check(v.copyEnvelopes(envelopes)==8,"latest band count starts on a tick after the transition");
        k.hostSync=false; k.controlTick=false; k.bandCount=48;
        for(int i=0;i<1100;++i) v.process(0,0,0,k);
        check(v.copyEnvelopes(envelopes)==48,"fallback cadence resumes after host sync");
    }
    {
        VoiceFusion v; S k; k.hostSync=true; k.controlTick=true;
        k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0;
        v.noteOn(2,60,1);
        for(int i=0;i<4000;++i) { k.controlTick=(i%64)==0; v.process(0,0,0,k); v.process(0,0,1,k); }
        v.noteOff(2,60); k.source=S::Source::Input;
        for(int i=0;i<20000;++i) {
            k.controlTick=(i%63)==0;
            if(i==63) k.bandCount=8;
            if(i==126) k.bandCount=48;
            v.advanceInactiveMidi(k,2);
            v.process(0,0,0,k); v.process(0,0,1,k);
        }
        k.source=S::Source::InternalMidi; k.controlTick=false;
        check(v.process(0,0,0,k)==0 && v.process(0,0,1,k)==0,"inactive MIDI decays through irregular ticks and band transitions");
    }
    for(double rate : {44100.0,48000.0,96000.0}) {
        VoiceFusion v; v.prepare(rate); S k; k.bandCount=8; k.source=S::Source::Sidechain; k.sidechainPresent=true; k.blend=1;
        float last[2]={};
        for(int i=0;i<int(rate*0.4);++i) for(int ch=0;ch<2;++ch)
            last[ch]=v.process(signal(i,0.13f),signal(i,0.08f),ch,k);
        k.bandCount=48;
        for(int i=0;i<4096;++i) for(int ch=0;ch<2;++ch) {
            const int sample=int(rate*0.4)+i;
            const float y=v.process(signal(sample,0.13f),signal(sample,0.08f),ch,k);
            check(std::isfinite(y),"band count transition remains finite");
            if(i<128) check(std::abs(y-last[ch])<0.2f,"band count switch has bounded initial discontinuity");
            last[ch]=y;
        }
    }
    {
        VoiceFusion v; S k; k.source=S::Source::InternalMidi; k.blend=0; k.sustainPedal=true; k.sostenutoPedal=true;
        v.noteOn(1,60,1); v.noteOn(2,64,1);
        for(int i=0;i<4000;++i) v.process(0,0,0,k);
        v.controller(1,64,127,k); v.controller(2,66,127,k);
        v.noteOff(1,60); v.noteOff(2,64);
        k.sustainPedal=false; k.sostenutoPedal=false;
        for(int i=0;i<30000;++i) v.advanceInactiveMidi(k,1);
        check(v.process(0,0,0,k)==0,"inactive advance reconciles disabled pedals on all channels");
        v.noteOn(1,60,1); v.noteOn(16,64,1);
        for(int i=0;i<4000;++i) v.process(0,0,0,k);
        v.allNotesOff(true);
        check(v.process(0,0,0,k)==0,"global immediate all notes off clears all MIDI channels");
    }
    {
        VoiceFusion loud, loudDry, quiet, quietDry;
        S k; k.source=S::Source::InternalMidi; k.waveform=S::Waveform::Sine; k.blend=0; k.pressureDepth=1; k.noiseMix=1;
        S dry=k; dry.noiseMix=0;
        loud.noteOn(2,60,1); loudDry.noteOn(2,60,1); quiet.noteOn(2,60,1); quietDry.noteOn(2,60,1);
        loud.setChannelPressure(2,127); loudDry.setChannelPressure(2,127);
        quiet.setChannelPressure(1,127); quietDry.setChannelPressure(1,127);
        double high=0, low=0;
        for(int i=0;i<12000;++i) {
            float a=loud.process(0,0,0,k)-loudDry.process(0,0,0,dry);
            float b=quiet.process(0,0,0,k)-quietDry.process(0,0,0,dry);
            if(i>4000) {high+=a*a; low+=b*b;}
        }
        check(high>low*3.5 && high<low*4.5,"noise follows its voice channel pressure only");
    }
    for(double rate : {44100.0,48000.0,96000.0}) {
        VoiceFusion v, reference, fine; v.prepare(rate); reference.prepare(rate); fine.prepare(rate);
        S k; k.source=S::Source::Sidechain; k.sidechainPresent=true; k.bandCount=8;
        const int warm=int(rate*0.4), duration=int(rate*0.02);
        double dc=0, ac=0, ref=0, fineEnergy=0, firstError=0, firstReference=0;
        for(int i=0;i<warm+duration;++i) {
            float tone=0.5f*std::sin(float(i*6.283185307179586*1000.0/rate));
            if(i==warm) k.bandCount=48;
            const float y=v.process(tone,tone,0,k);
            S old=k; old.bandCount=8;
            const float x=reference.process(tone,tone,0,old);
            S dense=k; dense.bandCount=48;
            const float z=fine.process(tone,tone,0,dense);
            if(i>=warm) {
                dc+=y; ac+=y*y; ref+=x*x; fineEnergy+=z*z;
                if(i<warm+128) { firstError+=(y-x)*(y-x); firstReference+=x*x; }
            }
        }
        check(std::abs(dc/duration)<0.025,"band transition avoids DC bias");
        check(ac>ref*0.15,"band transition preserves tone energy");
        check(firstError<firstReference*0.5,"old waveform continues during early transition");
        check(ac<4*std::max(ref,fineEnergy),"band transition avoids excessive transient energy");
    }
    {
        // Linking applies the same averaged modulator envelope to both channels.
        VoiceFusion independent,linked; independent.prepare(48000); linked.prepare(48000);
        VoiceFusion::Settings a; a.source=VoiceFusion::Settings::Source::InternalAuto; a.stereoOutput=true; a.blend=1; a.stereoLink=0;
        auto b=a; b.stereoLink=1; double independentRight=0,linkedLeft=0,linkedRight=0;
        for(int i=0;i<48000;++i) {
            const float input=0.25f*std::sin(float(6.283185307179586*440*i/48000));
            independent.process(input,0,0,a); const float ir=independent.process(0,0,1,a);
            const float ll=linked.process(input,0,0,b), lr=linked.process(0,0,1,b);
            if(i>24000) { independentRight+=std::abs(ir); linkedLeft+=std::abs(ll); linkedRight+=std::abs(lr); }
        }
        check(independentRight<1e-5,"independent envelope keeps silent channel silent");
        check(linkedRight>10 && std::abs(linkedLeft-linkedRight)<linkedLeft*0.05,"linked envelopes transfer equal energy");
    }
    {
        VoiceFusion near,far;near.prepare(48000);far.prepare(48000);
        VoiceFusion::Settings a;a.source=VoiceFusion::Settings::Source::Input;a.bandCount=48;a.blend=1;a.soloPosition=float(std::log(440.0/80.0)/std::log(12000.0/80.0));
        auto b=a;b.soloPosition=1;double nearEnergy=0,farEnergy=0;
        for(int i=0;i<48000;++i){const float input=0.25f*std::sin(float(6.283185307179586*440*i/48000));float n=0,f=0;near.process(input,0,0,a,input,nullptr,&n);far.process(input,0,0,b,input,nullptr,&f);if(i>24000){nearEnergy+=std::abs(n);farEnergy+=std::abs(f);}}
        check(nearEnergy>1 && nearEnergy>farEnergy*20,"band audition isolates nearby energy");
    }
    for(double rate : {44100.0,48000.0,96000.0}) for(bool midi : {false,true}) {
        VoiceFusion changed,reference;changed.prepare(rate);reference.prepare(rate);
        S a;a.source=midi ? S::Source::InternalMidi : S::Source::InternalAuto;a.waveform=S::Waveform::Sine;a.blend=0;a.autoMidiNote=69;
        auto b=a;if(midi){changed.noteOn(69,1);reference.noteOn(69,1);}
        for(int i=0;i<int(rate*0.5);++i){changed.process(0,0,0,a);reference.process(0,0,0,b);}
        a.waveform=S::Waveform::Square;double error=0,energy=0;
        for(int i=0;i<int(rate*0.001);++i){const float x=changed.process(0,0,0,a),y=reference.process(0,0,0,b);error+=(x-y)*(x-y);energy+=y*y;}
        check(energy>1 && error<energy*0.12,"waveform transition continues old oscillator instead of holding a sample");
    }
    {
        VoiceFusion a,b;a.prepare(48000);b.prepare(48000);S x;x.source=S::Source::InternalMidi;x.stereoOutput=true;x.blend=0;x.unison=true;x.subLevel=0.4f;
        a.noteOn(1,60,0.8f);a.noteOn(2,67,0.7f);b.noteOn(1,60,0.8f);b.noteOn(2,67,0.7f);
        const S::Waveform waves[]={S::Waveform::Sine,S::Waveform::Noise,S::Waveform::Triangle,S::Waveform::Saw};
        for(int i=0;i<16000;++i){x.waveform=waves[(i/97)%4];for(int ch=0;ch<2;++ch){const float y=a.process(0,0,ch,x),z=b.process(0,0,ch,x);check(std::isfinite(y) && y==z && std::abs(y)<8,"rapid polyphonic waveform changes remain finite and deterministic");}}
    }
    for(double rate : {44100.0,48000.0,96000.0}) {
        VoiceFusion v;v.prepare(rate);S k;k.source=S::Source::Input;k.blend=0;k.noiseMix=0;
        for(int i=0;i<int(rate*0.1);++i)check(v.process(0,0,0,k)==0,"zero noise amount remains silent");
        k.noiseMix=1;const float first=v.process(0,0,0,k);check(std::abs(first)<0.005f,"enabling carrier noise ramps in");
        for(int i=0;i<int(rate*0.1);++i)v.process(0,0,0,k);
        k.noiseMix=0;double releaseEnergy=0;for(int i=0;i<int(rate*0.002);++i)releaseEnergy+=std::abs(v.process(0,0,0,k));
        check(releaseEnergy>1,"disabling carrier noise ramps out instead of cutting immediately");
        for(int i=0;i<int(rate*0.2);++i)v.advanceInactiveNoise();
        check(v.process(0,0,0,k)==0 && v.process(0,0,1,k)==0,"inactive fallback cannot revive stale carrier noise");
    }
    holdSwitchTests();
    detectorSwitchTests();
    voiceStealTests();
    stereoLinkSymmetryTests();
    upperBandBoundaryTests();
    nonfiniteControlTests();
    colorAutomationTests();
    stealContinuityTests();
    overlappingSameNoteTests();
    {
        auto v=std::make_unique<VoiceFusion>();v->prepare(48000);VoiceFusion::Settings s;
        s.source=VoiceFusion::Settings::Source::InternalMidi;s.waveform=VoiceFusion::Settings::Waveform::Sine;
        s.blend=0;s.bendRange=12;s.bendSlewMs=200;
        v->setPitchWheel(1,16383,12);v->noteOn(1,69,1);
        for(int i=0;i<48000;++i)v->process(0,0,0,s);
        v->allNotesOff(1,true);v->noteOn(2,69,1);
        int crossings=0;float last=0;
        for(int i=0;i<4800;++i){float y=v->process(0,0,0,s);if(i>=960 && last<=0 && y>0)++crossings;last=y;}
        std::cout<<"Neutral channel A4 after bent channel: "<<crossings<<" cycles in 80 ms\n";
        check(crossings>=34 && crossings<=36,"idle voice starts at its new channel pitch even with long bend slew");
    }
    {
        auto changed=std::make_unique<VoiceFusion>(),reference=std::make_unique<VoiceFusion>();
        VoiceFusion::Settings s;s.source=VoiceFusion::Settings::Source::InternalMidi;
        s.waveform=VoiceFusion::Settings::Waveform::Sine;s.blend=0;s.unison=true;s.unisonBlend=0;s.wheelToUnison=1;s.detune=40;
        changed->controller(1,1,127,s);
        for(auto* v:{changed.get(),reference.get()}) {
            v->noteOn(1,60,1);
            for(int i=0;i<12000;++i)v->process(0,0,0,s);
            v->allNotesOff(1,true);v->noteOn(2,69,1);
        }
        float error=0;
        for(int i=0;i<960;++i)error=std::max(error,std::abs(changed->process(0,0,0,s)-reference->process(0,0,0,s)));
        std::cout<<"New-channel wheel carryover peak difference="<<error<<"\n";
        check(error<1e-6f,"idle voice must not inherit another channel's wheel-driven unison mix");
    }
    stolenOverlapTests();
    invalidNoteOffTests();
    inactiveStolenOverlapTests();
    std::cout << "VoiceFusion tests passed\n";
}









static void holdSwitchTests()
{
    using S=VoiceFusion::Settings;
    for(double rate : {44100.0,48000.0,96000.0}) for(bool useRms : {false,true}) {
        auto v=std::make_unique<VoiceFusion>();v->prepare(rate);S k;k.source=S::Source::Input;k.holdMs=500;k.releaseMs=5;k.attackMs=1;
        for(int i=0;i<int(rate*0.3);++i) v->process(float(0.8*std::sin(6.283185307179586*1000*i/rate)),0,0,k);
        float before[48]{},after[48]{}; const int count=v->copyEnvelopes(before);
        k.holdMs=0;k.rmsDetection=useRms;
        for(int i=0;i<int(rate*0.15);++i) v->process(0,0,0,k);
        v->copyEnvelopes(after);float peakBefore=0,peakAfter=0;
        for(int i=0;i<count;++i){peakBefore=std::max(peakBefore,before[i]);peakAfter=std::max(peakAfter,after[i]);}
        check(peakBefore>0.01f && peakAfter<peakBefore*0.15f,"shortening hold releases existing held envelopes in peak and RMS modes");
    }
    {
        auto v=std::make_unique<VoiceFusion>();v->prepare(48000);S k;k.source=S::Source::Input;k.holdMs=500;k.releaseMs=5;k.attackMs=1;
        for(int i=0;i<14400;++i)v->process(float(0.8*std::sin(6.283185307179586*1000*i/48000)),0,0,k);
        float before[48]{},after[48]{};const int count=v->copyEnvelopes(before);k.rmsDetection=true;
        for(int i=0;i<9600;++i)v->process(0,0,0,k);
        v->copyEnvelopes(after);float a=0,b=0;for(int i=0;i<count;++i){a=std::max(a,before[i]);b=std::max(b,after[i]);}
        check(a>0.01f && b<a*0.95f,"switching to RMS does not retain the old peak hold counter");
    }
}

static void detectorSwitchTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) for(bool reverse : {false,true}) {
  auto changed=std::make_unique<VoiceFusion>(),reference=std::make_unique<VoiceFusion>();changed->prepare(rate);reference->prepare(rate);
  S a;a.source=S::Source::Input;a.attackMs=0.2f;a.releaseMs=5;a.bandCount=24;a.rmsDetection=reverse;auto b=a;
  for(int i=0;i<int(rate*0.3);++i){const float x=float(0.7*std::sin(6.283185307179586*1000*i/rate));changed->process(x,0,0,a);reference->process(x,0,0,b);}
  a.rmsDetection=!reverse;double error=0,energy=0;
  for(int i=int(rate*0.3);i<int(rate*0.301);++i){const float x=float(0.7*std::sin(6.283185307179586*1000*i/rate));const float y=changed->process(x,0,0,a),z=reference->process(x,0,0,b);error+=(y-z)*(y-z);energy+=z*z;}
  std::cout << "detector switch " << rate << " reverse=" << reverse << " error ratio " << error/energy << "\n";
  check(energy>1e-6 && error<energy*0.001,"detector switches begin smoothly");
 }
}

static void voiceStealTests()
{
 for(int pedal : {0,64,66}) {
 using S=VoiceFusion::Settings;auto v=std::make_unique<VoiceFusion>();v->prepare(48000);
 S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::Sine;s.blend=0;s.voiceReleaseMs=500;
 for(int note=60;note<68;++note)v->noteOn(note,0.8f);
 for(int i=0;i<12000;++i)v->process(0,0,0,s);
 s.sustainPedal=s.sostenutoPedal=true;if(pedal)v->controller(1,pedal,127,s);
 v->noteOff(67);v->noteOn(84,0.8f);
 double sine=0,cosine=0;constexpr int n=19200;const double f=261.6255653005986;
 for(int i=0;i<n;++i){const float y=v->process(0,0,0,s);const double phase=6.283185307179586*f*i/48000;sine+=y*std::sin(phase);cosine+=y*std::cos(phase);}
 const double amplitude=2*std::hypot(sine,cosine)/n;std::cout << "held C4 amplitude after stealing=" << amplitude << "\n";
 check(amplitude>0.1,"new note reuses a released voice before stealing a held note");
 }
}

static void stereoLinkSymmetryTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto v=std::make_unique<VoiceFusion>();v->prepare(rate);
  S s;s.source=S::Source::Input;s.stereoOutput=true;s.stereoLink=1;s.attackMs=0.2f;s.releaseMs=5;
  double difference=0,energy=0;
  for(int i=0;i<int(rate*0.25);++i){if(i==int(rate*0.1))s.bandCount=48;const float input=i%720<120 ? float(0.8*std::sin(6.283185307179586*1500*i/rate)) : 0;const float l=v->process(input,0,0,s),r=v->process(input,0,1,s);difference+=(l-r)*(l-r);energy+=l*l+r*r;}
  std::cout << "linked stereo " << rate << " asymmetry=" << difference/energy << "\n";
  check(energy>1e-6 && difference<energy*1e-9,"identical stereo input remains symmetric with linked envelopes and band transitions");
  auto normal=std::make_unique<VoiceFusion>(),swapped=std::make_unique<VoiceFusion>();normal->prepare(rate);swapped->prepare(rate);s.bandCount=24;s.stereoLink=0.7f;
  double swapError=0,swapEnergy=0;
  for(int i=0;i<int(rate*0.2);++i){if(i==int(rate*0.1))s.bandCount=48;const float l=float(0.5*std::sin(6.283185307179586*440*i/rate)),r=i%300<120 ? float(0.25*std::sin(6.283185307179586*1200*i/rate)) : 0;const float nl=normal->process(l,0,0,s),nr=normal->process(r,0,1,s),sl=swapped->process(r,0,0,s),sr=swapped->process(l,0,1,s);swapError+=(nl-sr)*(nl-sr)+(nr-sl)*(nr-sl);swapEnergy+=nl*nl+nr*nr;}
  check(swapEnergy>1e-6 && swapError<swapEnergy*1e-9,"swapping stereo inputs swaps linked outputs even across band transitions");
 }
}

static void upperBandBoundaryTests()
{
 using S=VoiceFusion::Settings;double levels[2]{};int index=0;
 for(double rate : {48000.0,96000.0}){
  auto v=std::make_unique<VoiceFusion>();v->prepare(rate);S s;s.source=S::Source::Sidechain;s.sidechainPresent=true;s.synthesisSemitones=12;s.bandCount=48;s.attackMs=1;s.releaseMs=20;
  double power=0;int n=0;for(int i=0;i<int(rate);++i){const float mod=float(0.3*std::sin(6.283185307179586*12000*i/rate)),carrier=float(0.3*std::sin(6.283185307179586*21600*i/rate));const float y=v->process(mod,carrier,0,s);if(i>=int(rate*0.5)){power+=y*y;++n;}}levels[index++]=std::sqrt(power/n);
 }
 std::cout << "upper shifted band 48/96 kHz RMS=" << levels[0] << "/" << levels[1] << "\n";
 check(levels[1]>0.001 && levels[0]<levels[1]*4,"shifted upper bands do not accumulate at the sample-rate limit");
}

static void nonfiniteControlTests()
{
 using S=VoiceFusion::Settings;
 for(float bad : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) for(int which=0;which<6;++which){
  auto v=std::make_unique<VoiceFusion>();v->prepare(48000);S s;s.source=S::Source::Input;s.useEvolution=true;
  if(which==0)s.attackMs=bad;if(which==1)s.releaseMs=bad;if(which==2)s.holdMs=bad;if(which==3)s.formantSemitones=bad;if(which==4)s.evolutionGain.fill(bad);if(which==5)s.mappingShift.fill(bad);
  for(int i=0;i<2048;++i){const float x=signal(i);check(std::isfinite(v->process(x,0,0,s)),"nonfinite controls cannot produce nonfinite vocoder output");}
  s=S{};s.source=S::Source::Input;s.useEvolution=true;double energy=0;
  for(int i=0;i<12000;++i){const float y=v->process(signal(i),0,0,s);check(std::isfinite(y),"vocoder recovers after bad control values");if(i>6000)energy+=std::abs(y);}
  check(energy>1,"vocoder remains audible after bad control values");
 }
}

static void colorAutomationTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) for(bool reverse : {false,true}) {
  auto changed=std::make_unique<VoiceFusion>(),baseline=std::make_unique<VoiceFusion>(),target=std::make_unique<VoiceFusion>();
  changed->prepare(rate);baseline->prepare(rate);target->prepare(rate);
  S a;a.source=S::Source::Input;a.bandCount=24;a.color=reverse ? 1.0f : 0.0f;auto b=a;auto c=a;c.color=reverse ? 0.0f : 1.0f;
  const int warm=int(rate*0.2)+2;
  auto input=[&](int i){return float(0.3*std::sin(6.283185307179586*6000*i/rate));};
  for(int i=0;i<warm;++i){const float x=input(i);changed->process(x,0,0,a);baseline->process(x,0,0,b);target->process(x,0,0,c);}
  a.color=c.color;const float x=input(warm),y=changed->process(x,0,0,a),z=baseline->process(x,0,0,b);target->process(x,0,0,c);
  std::cout<<"Color automation first difference "<<rate<<" reverse="<<reverse<<" = "<<std::abs(y-z)<<"\n";check(std::abs(y-z)<0.005f,"color automation begins smoothly");
  float error=0;for(int i=warm+1;i<warm+int(rate*0.15);++i){const float sample=input(i);const float actual=changed->process(sample,0,0,a),expected=target->process(sample,0,0,c);if(i>warm+int(rate*0.14))error=std::max(error,std::abs(actual-expected));}
  check(error<1.0e-5f,"color automation reaches the target without changing steady-state sound");
 }
}

static void stealContinuityTests()
{
 using S=VoiceFusion::Settings;
 for (double rate : {44100.0,48000.0,96000.0}) {
  auto changed=std::make_unique<VoiceFusion>(),reference=std::make_unique<VoiceFusion>();changed->prepare(rate);reference->prepare(rate);S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::SoftSaw;
  for(int c=1;c<=8;++c){changed->noteOn(c,48,1);reference->noteOn(c,48,1);}
  float x=0,y=0; for(int i=0;i<int(rate*0.5)+13;++i){changed->process(0.3f,0,0,s,NAN,&x);reference->process(0.3f,0,0,s,NAN,&y);}
  changed->noteOn(9,127,1);changed->process(0.3f,0,0,s,NAN,&x);reference->process(0.3f,0,0,s,NAN,&y);
  std::cout<<"voice stealing carrier first difference "<<rate<<"="<<std::abs(x-y)<<"\n";check(std::abs(x-y)<0.005f,"voice stealing starts without a carrier discontinuity");
  const double hz=440.0*std::pow(2.0,(127.0-69.0)/12.0);double sine=0,cosine=0;int count=0;
  for(int i=0;i<int(rate*0.25);++i){changed->process(0.3f,0,0,s,NAN,&x);if(i>=int(rate*0.15)){sine+=x*std::sin(6.283185307179586*hz*i/rate);cosine+=x*std::cos(6.283185307179586*hz*i/rate);++count;}}
  const double amplitude=2*std::hypot(sine,cosine)/count;std::cout<<"replacement note amplitude "<<rate<<"="<<amplitude<<"\n";check(amplitude>0.08,"replacement voice reaches the requested note");
 }
}

static void overlappingSameNoteTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto v=std::make_unique<VoiceFusion>();v->prepare(rate);S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::Sine;s.blend=0;
  v->noteOn(1,60,1);for(int i=0;i<int(rate*.1);++i)v->process(0,0,0,s);v->noteOn(1,60,.8f);
  for(int i=0;i<int(rate*.1);++i)v->process(0,0,0,s);v->noteOff(1,60);double held=0;
  for(int i=0;i<int(rate*.2);++i){const float y=v->process(0,0,0,s);if(i>int(rate*.1))held+=std::abs(y);}
  std::cout<<"overlapping note after first off "<<rate<<" energy="<<held<<"\n";check(held>10,"first note-off must not end an overlapping note");
  v->noteOff(1,60);double tail=0;for(int i=0;i<int(rate*.5);++i){const float y=v->process(0,0,0,s);if(i>int(rate*.4))tail+=std::abs(y);}check(tail<.01,"last overlapping note-off releases the voice");
  s.sustainPedal=true;v->controller(1,64,127,s);v->noteOn(1,60,1);v->noteOn(1,60,1);v->noteOff(1,60);v->noteOff(1,60);double pedal=0;for(int i=0;i<int(rate*.2);++i)pedal+=std::abs(v->process(0,0,0,s));check(pedal>10,"sustain retains an overlapping note after both releases");
  v->controller(1,64,0,s);for(int i=0;i<int(rate*.5);++i)v->process(0,0,0,s);
  v->noteOn(1,60,1);v->noteOn(1,60,1);v->noteOn(2,60,1);v->noteOff(1,60);v->noteOff(2,60);double channelHeld=0;for(int i=0;i<int(rate*.2);++i)channelHeld+=std::abs(v->process(0,0,0,s));check(channelHeld>10,"overlap counts remain independent between MIDI channels");v->noteOff(1,60);for(int i=0;i<int(rate*.5);++i)v->process(0,0,0,s);
  v->noteOn(1,60,1);v->noteOn(1,60,1);v->allNotesOff(1,true);v->noteOn(1,60,1);v->noteOff(1,60);tail=0;for(int i=0;i<int(rate*.5);++i){const float y=v->process(0,0,0,s);if(i>int(rate*.4))tail+=std::abs(y);}check(tail<.01,"all-sounds-off clears overlap count before a new note");
 }
}

static void stolenOverlapTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto v=std::make_unique<VoiceFusion>();v->prepare(rate);S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::Sine;s.blend=0;
  v->noteOn(1,60,1);for(int note : {24,36,48,72,84,96,108})v->noteOn(1,note,1);v->noteOn(1,120,1);v->noteOn(1,60,1);v->noteOff(1,60);
  double re=0,im=0;int count=0;const double hz=440*std::pow(2.0,(60.0-69)/12);for(int i=0;i<int(rate);++i){const float y=v->process(0,0,0,s);if(i>=int(rate*.5)){re+=y*std::cos(6.283185307179586*hz*i/rate);im+=y*std::sin(6.283185307179586*hz*i/rate);++count;}}
  const double amp=2*std::hypot(re,im)/count;std::cout<<"Replayed note after stolen-note release "<<rate<<" amplitude="<<amp<<"\n";check(amp>.1,"a stolen note's late note-off must not stop its newer overlapping note");
  v->noteOff(1,60);re=im=0;count=0;for(int i=0;i<int(rate);++i){const float y=v->process(0,0,0,s);if(i>=int(rate*.5)){re+=y*std::cos(6.283185307179586*hz*i/rate);im+=y*std::sin(6.283185307179586*hz*i/rate);++count;}}check(2*std::hypot(re,im)/count<.02,"newer note releases after its own note-off");
 }
}

static void invalidNoteOffTests()
{
 using S=VoiceFusion::Settings;
 auto v=std::make_unique<VoiceFusion>();v->prepare(48000);S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::Sine;s.blend=0;
 v->noteOn(2,0,1);for(int i=0;i<4800;++i)v->process(0,0,0,s);
 v->noteOff(1,128);v->noteOff(2,0);double tail=0;
 for(int i=0;i<24000;++i){float y=v->process(0,0,0,s);if(i>19200)tail+=std::abs(y);}
 check(tail<.01,"out-of-range note-off must not corrupt a different channel's note count");
 v->noteOff(1,-1);v->noteOff(16,128);
}

static void inactiveStolenOverlapTests()
{
 using S=VoiceFusion::Settings;
 for(double rate : {44100.0,48000.0,96000.0}) {
  auto v=std::make_unique<VoiceFusion>();v->prepare(rate);S s;s.source=S::Source::InternalMidi;s.waveform=S::Waveform::Sine;s.blend=0;s.sustainPedal=true;
  v->noteOn(1,60,1);for(int note : {24,36,48,72,84,96,108})v->noteOn(1,note,1);v->noteOn(1,120,1);v->noteOn(1,60,1);
  s.source=S::Source::Input;v->controller(1,64,127,s);v->noteOff(1,60);for(int i=0;i<int(rate*.1);++i)v->advanceInactiveMidi(s,1);v->controller(1,64,0,s);
  s.source=S::Source::InternalMidi;double re=0,im=0;int n=0;const double hz=440*std::pow(2.0,(60.0-69)/12);
  for(int i=0;i<int(rate);++i){float y=v->process(0,0,0,s);if(i>=int(rate*.5)){re+=y*std::cos(6.283185307179586*hz*i/rate);im+=y*std::sin(6.283185307179586*hz*i/rate);++n;}}
  check(2*std::hypot(re,im)/n>.1,"replayed stolen note survives inactive-source old release and pedal cycle");
  v->noteOff(1,60);re=im=0;n=0;for(int i=0;i<int(rate);++i){float y=v->process(0,0,0,s);if(i>=int(rate*.5)){re+=y*std::cos(6.283185307179586*hz*i/rate);im+=y*std::sin(6.283185307179586*hz*i/rate);++n;}}
  check(2*std::hypot(re,im)/n<.02,"replayed note releases normally after inactive-source pedal cycle");
 }
}
