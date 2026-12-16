#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

class Evolution
{
public:
    static constexpr int maxBands = 12;
    static constexpr double pi = 3.14159265358979323846;
    struct Settings {
        int bands = 6;
        float depth = 0.35f;
        float rate = 0.12f;
        float motion = 0.25f;
        float link = 0.0f;
        int variation = 1;
        bool loop = false;
        bool hostSync = false, controlTick = false;
        double loopBeats = 4.0;
        double beatPosition = 0.0;
        std::array<float,maxBands> bandDepth, bandMotion, bandRate;
        int style = 0; // slow, rhythmic, occasional mutation
        bool legacy = false;
        Settings() noexcept { bandDepth.fill(1); bandMotion.fill(1); bandRate.fill(1); }
    };
    static double phaseAt(const Settings& s, int band, double position, bool beatPosition) noexcept {
        // Preserve the original calculation for the 0.2.0 processing path.
        if (s.legacy) {
            const double offset = band*2.3999632297*(1.0-s.link) + double(s.variation)*0.7234;
            const double bandSpeed = s.bandRate[static_cast<size_t>(band)];
            if (s.loop && beatPosition) {
                const double beats = std::max(0.25,s.loopBeats);
                const double cycle = std::fmod(position,beats)/beats;
                const int cycles = std::clamp(int(std::round(bandSpeed)),1,4);
                return 2*pi*cycle*cycles + offset;
            }
            return 2*pi*double(s.rate)*bandSpeed*(1.0+0.045*band*(1.0-s.link))*position + offset;
        }
        band = std::clamp(band, 0, maxBands - 1);
        const double link = bounded(s.link, 0.0, 1.0, 0.0);
        const double offset = band*2.3999632297*(1.0-link) + double(s.variation)*0.7234;
        const double speed = bounded(s.bandRate[static_cast<size_t>(band)], 0.0, 4.0, 1.0);
        position = std::isfinite(position) ? position : 0.0;
        if (s.loop && beatPosition) {
            const double beats = bounded(s.loopBeats, 0.25, 1024.0, 4.0);
            const int cycles = std::clamp(int(std::round(speed)),1,4);
            return 2*pi*(std::fmod(position,beats)/beats)*cycles + offset;
        }
        return 2*pi*bounded(s.rate,0.0,1.0,0.12)*speed*(1.0+0.045*band*(1.0-link))*position + offset;
    }
    static double modulationAt(const Settings& s,int band,double position,bool beats) noexcept {
        const double p = phaseAt(s,band,position,beats);
        if (s.legacy || s.style <= 0 || s.style > 2) return std::sin(p);
        if (s.style == 1) return 0.65*std::sin(p) + 0.35*std::sin(2.0*p);
        if (!(s.loop && beats)) {
            // Hash each cycle independently. The window is zero with zero slope at
            // both boundaries, so changing event decisions never creates a jump.
            if (!std::isfinite(p)) return 0.0;
            const double cycles=p/(2.0*pi);
            const double whole=std::floor(cycles);
            double wrapped=std::fmod(whole,4294967296.0);
            if (wrapped<0.0) wrapped+=4294967296.0;
            std::uint32_t h=static_cast<std::uint32_t>(wrapped) ^ static_cast<std::uint32_t>(s.variation);
            h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
            const double window=std::sin(pi*(cycles-whole));
            const double amplitude=(h & 1u ? 1.0 : -1.0)*(0.5+0.5*double((h >> 8) & 0xffffu)/65535.0);
            const double event=(h >> 30)==0 ? amplitude*window*window : 0.0;
            return 0.2*std::sin(p)+0.8*event;
        }
        // In loop mode, mutation repeats exactly with the host beat loop.
        const double pulse = (1.0 + std::sin(p))*0.5;
        return 0.3*std::sin(p) + 0.7*(2.0*pulse*pulse*pulse*pulse - 1.0);
    }
    void prepare(double sr) noexcept {
        sampleRate = sr > 0.0 && std::isfinite(sr) ? sr : 48000.0;
        frame = 0; layoutChannels=0;
        snapshotLegacy = false;
        snapshotBands = 0;
        for (auto& channel : states) for (auto& st : channel) st = {};
        for (auto& c : coeffs) c = {};
        for (auto& c : modernCoeffs) c = {};
        for (auto& c : targets) c = {};
        for (auto& channel : modernStates) for (auto& st : channel) st = {};
        smooth = 1.0 - std::exp(-1.0/(0.02*sampleRate));
    }
    void setLayoutChannels(int count) noexcept {
        const int next=count>1 ? 2 : 1;
        if(layoutChannels==1 && next==2) {states[1]=states[0];modernStates[1]=modernStates[0];}
        layoutChannels=next;
    }
    float process(float x, int channel, const Settings& s) noexcept {
        if (!s.legacy && (channel < 0 || channel > 1)) return x;
        // Prevent extreme finite samples and NaNs from permanently poisoning
        // either filter bank. Ordinary program levels are unchanged.
        x=std::isfinite(x) ? std::clamp(x,-16.0f,16.0f) : 0.0f;
        snapshotLegacy = s.legacy;
        snapshotBands = std::clamp(s.bands, 2, maxBands);
        if (channel == 0) {
            if (s.hostSync ? s.controlTick : ((frame & 63) == 0)) {
                if (s.legacy) updateLegacy(s); else update(s);
            }
            if (!s.legacy) {
                for (int i=0; i<maxBands; ++i) {
                    auto& c=modernCoeffs[static_cast<size_t>(i)];
                    const auto& t=targets[static_cast<size_t>(i)];
                    c.b0 += smooth*(t.b0-c.b0); c.b1 += smooth*(t.b1-c.b1);
                    c.b2 += smooth*(t.b2-c.b2); c.a1 += smooth*(t.a1-c.a1);
                    c.a2 += smooth*(t.a2-c.a2);
                }
            }
            ++frame;
        }
        const int ch = std::clamp(channel, 0, 1);
        if (!s.legacy) {
            double value=x;
            for (int i=0; i<maxBands; ++i) {
                auto& st=modernStates[ch][i]; const auto& c=modernCoeffs[i];
                const double y=c.b0*value+st.z1;
                st.z1=c.b1*value-c.a1*y+st.z2;
                st.z2=c.b2*value-c.a2*y; value=y;
            }
            return float(value);
        }
        const int n = std::clamp(s.bands, 2, maxBands);
        for (int i=0; i<n; ++i) {
            auto& st = states[ch][i]; const auto& c = coeffs[i];
            const float y = c.b0*x + st.z1;
            st.z1 = c.b1*x - c.a1*y + st.z2;
            st.z2 = c.b2*x - c.a2*y;
            x = y;
        }
        return x;
    }
    // Call on the processing thread; publish the resulting floats separately.
    // Fading-out modern bands remain present until they reach identity.
    void copyCoefficients(std::array<float,maxBands*5>& dest) const noexcept {
        for (int i=0; i<maxBands; ++i) {
            const auto index=static_cast<size_t>(i);
            const auto out=index*5;
            if (snapshotLegacy && i<snapshotBands) {
                const auto& c=coeffs[index];
                dest[out]=c.b0; dest[out+1]=c.b1; dest[out+2]=c.b2;
                dest[out+3]=c.a1; dest[out+4]=c.a2;
            } else if (!snapshotLegacy) {
                const auto& c=modernCoeffs[index];
                dest[out]=float(c.b0); dest[out+1]=float(c.b1); dest[out+2]=float(c.b2);
                dest[out+3]=float(c.a1); dest[out+4]=float(c.a2);
            } else {
                dest[out]=1; dest[out+1]=0; dest[out+2]=0; dest[out+3]=0; dest[out+4]=0;
            }
        }
    }
private:
    struct State { float z1=0, z2=0; };
    struct Coeff { float b0=1, b1=0, b2=0, a1=0, a2=0; };
    struct ModernState { double z1=0, z2=0; };
    struct ModernCoeff { double b0=1, b1=0, b2=0, a1=0, a2=0; };
    std::array<std::array<State,maxBands>,2> states{};
    std::array<Coeff,maxBands> coeffs{};
    std::array<std::array<ModernState,maxBands>,2> modernStates{};
    std::array<ModernCoeff,maxBands> modernCoeffs{}, targets{};
    bool snapshotLegacy = false;
    int snapshotBands = 0;
    double sampleRate = 48000;
    double smooth = 0.001;
    unsigned long long frame = 0;
    int layoutChannels=0;
    static double bounded(double x,double lo,double hi,double fallback) noexcept {
        return std::isfinite(x) ? std::clamp(x,lo,hi) : fallback;
    }
    void update(const Settings& s) noexcept {
        const int n = std::clamp(s.bands,2,maxBands);
        const double upper = std::max(45.1,std::min(16000.0, sampleRate*0.42));
        const double t = s.loop ? s.beatPosition : double(frame)/sampleRate;
        const double depth = bounded(s.depth,0,1,0);
        const double motion = bounded(s.motion,0,1,0);
        for (int i=0;i<maxBands;++i) {
            const auto index=static_cast<size_t>(i);
            if (i>=n) { targets[index] = {}; continue; }
            const double p=phaseAt(s,i,t,s.loop);
            const double modulation=modulationAt(s,i,t,s.loop);
            const double shift=std::sin(p+1.3)*motion*bounded(s.bandMotion[index],0,2,1)*0.45;
            const double base=45.0*std::pow(upper/45.0,double(i)/double(n-1));
            const double freq=std::clamp(base*std::pow(2.0,shift),std::min(20.0,sampleRate*0.45),sampleRate*0.45);
            const double gainDb=7.0*depth*bounded(s.bandDepth[index],0,2,1)*modulation;
            const double A=std::pow(10.0,gainDb/40.0);
            const double w=2*pi*freq/sampleRate;
            const double alpha=std::sin(w)/(2.0*1.1);
            const double a0=1.0+alpha/A;
            targets[index]={(1.0+alpha*A)/a0,(-2.0*std::cos(w)/a0),
                            (1.0-alpha*A)/a0,(-2.0*std::cos(w)/a0),
                            (1.0-alpha/A)/a0};
        }
    }
    void updateLegacy(const Settings& s) noexcept {
        const int n = std::clamp(s.bands,2,maxBands);
        const double upper = std::max(45.1,std::min(16000.0, sampleRate*0.42));
        const double t = s.loop ? s.beatPosition : double(frame)/sampleRate;
        for (int i=0;i<n;++i) {
            const auto index = static_cast<size_t>(i);
            const double p = phaseAt(s,i,t,s.loop);
            const double modulation = std::sin(p);
            const double shift = std::sin(p+1.3)*double(s.motion)*s.bandMotion[index]*0.45;
            const double base = 45.0*std::pow(upper/45.0, double(i)/double(n-1));
            const double freq = std::clamp(base*std::pow(2.0,shift), 20.0, sampleRate*0.45);
            const double gainDb = 7.0*double(s.depth)*s.bandDepth[index]*modulation;
            const double A = std::pow(10.0,gainDb/40.0);
            const double w = 2*pi*freq/sampleRate;
            const double alpha = std::sin(w)/(2.0*1.1);
            const double a0 = 1.0+alpha/A;
            coeffs[index] = {float((1.0+alpha*A)/a0),float(-2.0*std::cos(w)/a0),
                         float((1.0-alpha*A)/a0),float(-2.0*std::cos(w)/a0),
                         float((1.0-alpha/A)/a0)};
        }
    }
};




