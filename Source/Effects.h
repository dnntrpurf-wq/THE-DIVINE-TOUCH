#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace tdt {
constexpr int kSlots = 10, kParams = 11, kCurve = 256;
enum Type { Empty, Demon, Doubler, Phone, Delay, Reverb, Pitch, Chop, Sidechain, NumTypes };
inline const char* typeName(int t) {
    static const char* n[] = { "EMPTY","DEMON","DOUBLER","PHONE","DELAY","REVERB","PITCH","CHOP","SIDECHAIN" };
    return n[juce::jlimit(0, (int) NumTypes - 1, t)];
}

struct ParamDesc { const char* name; float lo, hi, def; const char* choices; };
inline const std::vector<ParamDesc>& paramsFor(int t) {
    static const std::vector<ParamDesc> d[NumTypes] = {
        {},
        {{"Pitch",-12,0,-5,nullptr},{"Formant",-8,8,-3,nullptr},{"Distortion",0,1,.3f,nullptr},{"Saturation",0,1,.4f,nullptr},{"Character",0,1,.4f,nullptr},{"Drive",0,24,8,nullptr}},
        {{"Detune ct",0,40,12,nullptr},{"Offset ms",5,50,18,nullptr},{"Width",0,1,.8f,nullptr},{"Left",0,1,.8f,nullptr},{"Right",0,1,.8f,nullptr},{"Position",-1,1,0,nullptr}},
        {{"High-pass",100,1500,400,nullptr},{"Low-pass",1500,8000,3200,nullptr},{"Mid dB",0,15,7,nullptr},{"Saturation",0,1,.35f,nullptr},{"Noise",0,1,.08f,nullptr}},
        {{"Time ms",20,2000,350,nullptr},{"Feedback",0,.92f,.35f,nullptr},{"Ping-pong",0,1,1,"Off|On"},{"Width",0,1,1,nullptr},{"High-pass",20,2000,150,nullptr},{"Low-pass",1000,18000,7000,nullptr},{"Sync",0,9,2,"Free|1/8|1/4|1/2|1/1|1/8 D|1/4 D|1/2 D|1/8 T|1/4 T"}},
        {{"Room",0,1,.55f,nullptr},{"Decay s",.2f,10,2.2f,nullptr},{"Pre-delay ms",0,200,25,nullptr},{"Damping",0,1,.45f,nullptr},{"Diffusion",0,1,.7f,nullptr},{"Width",0,1,1,nullptr}},
        {{"Semitone",-12,12,0,nullptr},{"Fine ct",-100,100,0,nullptr},{"Formant",-12,12,0,nullptr},{"Range",1,12,12,nullptr}},
        {{"Rate",.5f,20,8,nullptr},{"Gate",.05f,1,.6f,nullptr},{"Stutter",0,1,0,nullptr},{"Pattern",0,3,0,"Straight|Offbeat|Trap|Gallop"},{"Grid",0,3,1,"1/8|1/16|1/32|1/8 T"},{"Sync",0,1,1,"Off|On"}},
        {{"Threshold dB",-60,0,-30,nullptr},{"Attack ms",.5f,100,5,nullptr},{"Release ms",10,800,150,nullptr},{"Ratio",1,20,6,nullptr},{"Knee dB",0,24,6,nullptr},{"Depth",0,1,1,nullptr},{"Source",0,2,0,"Curve|Envelope|External"},{"Division",0,3,1,"1/8|1/4|1/2|1/1"},{"LARGO",.1f,1,1,nullptr},{"SUAVE",0,1,.9f,nullptr},{"BOMBEO",0,1,.8f,nullptr}}
    };
    return d[juce::jlimit(0, (int) NumTypes - 1, t)];
}
inline float toReal(const ParamDesc& d, float n) {
    float v = d.lo + juce::jlimit(0.f, 1.f, n) * (d.hi - d.lo);
    return d.choices != nullptr ? std::round(v) : v;
}
inline float toNorm(const ParamDesc& d, float v) { return (v - d.lo) / (d.hi - d.lo); }

struct Ring {
    std::vector<float> b; int w = 0;
    void prepare(int n) { b.assign((size_t) n, 0.f); w = 0; }
    void clear() { std::fill(b.begin(), b.end(), 0.f); }
    void push(float x) { b[(size_t) w] = x; if (++w >= (int) b.size()) w = 0; }
    float read(float d) const { // d=0 returns the most recently pushed sample
        const int n = (int) b.size();
        float p = (float) w - 1.f - juce::jlimit(0.f, (float) n - 2.f, d);
        while (p < 0) p += (float) n;
        int i = (int) p; float f = p - (float) i;
        if (i >= n) i -= n;
        return b[(size_t) i] + f * (b[(size_t) ((i + 1) % n)] - b[(size_t) i]);
    }
};

// Phase-vocoder pitch shifter with independent spectral-envelope (formant) shift.
class Shifter {
public:
    static constexpr int N = 2048, Hop = 512, latency = N;
    void reset() { in.fill(0); out.fill(0); lastPh.fill(0); sumPh.fill(0); pos = 0; count = 0; }
    float process(float x, float ratio, float formant) {
        const float y = out[(size_t) pos];
        out[(size_t) pos] = 0;
        in[(size_t) pos] = x;
        pos = (pos + 1) % N;
        if (++count == Hop) { count = 0; frame(ratio, formant); }
        return y;
    }
private:
    static float win(int i) { return 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) i / (float) N); }
    void frame(float ratio, float formant) {
        constexpr int H = N / 2 + 1;
        const float twoPi = juce::MathConstants<float>::twoPi, expct = twoPi * (float) Hop / (float) N;
        for (int i = 0; i < N; ++i) buf[(size_t) i] = in[(size_t) ((pos + i) % N)] * win(i);
        std::fill(buf.begin() + N, buf.end(), 0.f);
        fft.performRealOnlyForwardTransform(buf.data(), true);
        for (int k = 0; k < H; ++k) {
            const float re = buf[(size_t) (2 * k)], im = buf[(size_t) (2 * k + 1)];
            mag[(size_t) k] = std::sqrt(re * re + im * im);
            const float ph = std::atan2(im, re);
            float d = ph - lastPh[(size_t) k] - (float) k * expct;
            lastPh[(size_t) k] = ph;
            d -= twoPi * std::round(d / twoPi);
            freq[(size_t) k] = (float) k + d / expct; // true frequency in bins
        }
        prefix[0] = 0;
        for (int k = 0; k < H; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + mag[(size_t) k];
        constexpr int R = 12;
        for (int k = 0; k < H; ++k) {
            const int a = juce::jmax(0, k - R), b = juce::jmin(H, k + R + 1);
            env[(size_t) k] = (float) ((prefix[(size_t) b] - prefix[(size_t) a]) / (double) (b - a)) + 1.0e-9f;
        }
        sMag.fill(0); sFreq.fill(0);
        for (int k = 0; k < H; ++k) {
            const int j = juce::roundToInt((float) k * ratio);
            if (j >= 0 && j < H) { sMag[(size_t) j] += mag[(size_t) k] / env[(size_t) k]; sFreq[(size_t) j] = freq[(size_t) k] * ratio; }
        }
        std::fill(buf.begin(), buf.end(), 0.f);
        for (int k = 0; k < H; ++k) {
            const float src = juce::jlimit(0.f, (float) (H - 1), (float) k / formant);
            const int i = (int) src; const float f = src - (float) i;
            const float e = env[(size_t) i] + f * (env[(size_t) juce::jmin(i + 1, H - 1)] - env[(size_t) i]);
            const float m = sMag[(size_t) k] * e;
            float& p = sumPh[(size_t) k];
            p += expct * sFreq[(size_t) k];
            p -= twoPi * std::round(p / twoPi);
            buf[(size_t) (2 * k)] = m * std::cos(p);
            buf[(size_t) (2 * k + 1)] = m * std::sin(p);
        }
        fft.performRealOnlyInverseTransform(buf.data());
        for (int i = 0; i < N; ++i) out[(size_t) ((pos + i) % N)] += buf[(size_t) i] * win(i) * (2.f / 3.f);
    }
    juce::dsp::FFT fft { 11 };
    std::array<float, N> in {}, out {};
    std::array<float, 2 * N> buf {};
    std::array<float, N / 2 + 1> mag {}, freq {}, env {}, sMag {}, sFreq {}, lastPh {}, sumPh {};
    std::array<double, N / 2 + 2> prefix {};
    int pos = 0, count = 0;
};

struct Context { double bpm = 120, ppq = 0; const float* curve = nullptr; const float* scL = nullptr; const float* scR = nullptr; };

// One effect slot. All memory is allocated in prepare().
class Slot {
public:
    void prepare(double sampleRate) {
        sr = sampleRate;
        for (auto& r : dly) r.prepare((int) (sr * 8.2) + 4);
        for (auto& r : dry) r.prepare(Shifter::latency + 4);
        mdl.prepare(Shifter::latency + 4);
        for (auto& r : pre) r.prepare((int) (sr * 0.25) + 4);
        for (int i = 0; i < 8; ++i) fdn[(size_t) i].prepare((int) (sr * 0.12) + 4);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) ap[c][i].prepare((int) (sr * 0.02) + 4);
        for (int i = 0; i < 4; ++i) setFilter(i, Co::makeHighPass(sr, 100.f)); // size filter state here, not on the audio thread
        reset();
    }
    void reset() {
        for (auto& r : dly) r.clear(); for (auto& r : dry) r.clear(); mdl.clear();
        for (auto& r : pre) r.clear(); for (auto& r : fdn) r.clear();
        for (auto& c : ap) for (auto& r : c) r.clear();
        for (auto& s : shift) s.reset();
        for (auto& c : filt) for (auto& f : c) f.reset();
        for (auto& v : lp) v = 0;
        phase = 0; envl = 0; gainS = 1; clock = 0;
    }
    static int latencyFor(int type) { return type == Demon || type == Pitch ? Shifter::latency : 0; }

    // mask (may be null) limits the effect to selected regions; tails keep ringing.
    void process(int type, float mix, const float* n, float* L, float* R, const float* mask, int num, const Context& cx) {
        if (type != current) { reset(); current = type; }
        if (type == Empty) return;
        const auto& d = paramsFor(type);
        float p[kParams] = {};
        for (size_t i = 0; i < d.size(); ++i) p[i] = toReal(d[i], n[i]);
        configure(type, p);
        const int lat = latencyFor(type);
        for (int i = 0; i < num; ++i) {
            const float m = mask != nullptr ? mask[i] : 1.f;
            const float xl = L[i], xr = R[i];
            float wl = xl * m, wr = xr * m;
            tick(type, p, wl, wr, m, i, cx);
            dry[0].push(xl); dry[1].push(xr); mdl.push(m);
            const float g = mix * mdl.read((float) lat);
            L[i] = dry[0].read((float) lat) * (1 - g) + wl * mix;
            R[i] = dry[1].read((float) lat) * (1 - g) + wr * mix;
            clock += 1;
        }
    }
private:
    using Co = juce::dsp::IIR::ArrayCoefficients<float>;
    void setFilter(int i, const std::array<float, 6>& c) {
        for (int ch = 0; ch < 2; ++ch) *filt[ch][i].coefficients = c;
    }
    void configure(int type, const float* p) {
        const float top = (float) sr * 0.45f;
        if (type == Phone) {
            setFilter(0, Co::makeHighPass(sr, p[0])); setFilter(1, Co::makeLowPass(sr, juce::jmin(p[1], top)));
            setFilter(2, Co::makePeakFilter(sr, 1600.f, 0.9f, juce::Decibels::decibelsToGain(p[2])));
            setFilter(3, Co::makeHighPass(sr, p[0]));
        } else if (type == Delay) {
            setFilter(0, Co::makeHighPass(sr, p[4])); setFilter(1, Co::makeLowPass(sr, juce::jmin(p[5], top)));
        }
    }
    float filter(int ch, int i, float x) { return filt[ch][i].processSample(x); }

    void tick(int type, const float* p, float& l, float& r, float m, int i, const Context& cx) {
        const float twoPi = juce::MathConstants<float>::twoPi, fs = (float) sr;
        switch (type) {
            case Demon: {
                const float ratio = std::pow(2.f, p[0] / 12.f), form = std::pow(2.f, p[1] / 12.f);
                float* ch[] = { &l, &r };
                phase += 55.0 / sr; phase -= std::floor(phase);
                const float ring = std::sin(twoPi * (float) phase);
                const float drive = juce::Decibels::decibelsToGain(p[5]);
                for (int c = 0; c < 2; ++c) {
                    float v = shift[c].process(*ch[c], ratio, form);
                    v *= 1.f - p[4] * 0.6f * (0.5f + 0.5f * ring);
                    const float sat = std::tanh(v * drive) / std::sqrt(drive);
                    v += p[3] * (sat - v);
                    const float clip = juce::jlimit(-0.35f, 0.35f, v * (1.f + 6.f * p[2]));
                    *ch[c] = v + p[2] * (clip - v);
                }
                break;
            }
            case Pitch: {
                const float st = juce::jlimit(-p[3], p[3], p[0] + p[1] / 100.f);
                const float ratio = std::pow(2.f, st / 12.f), form = std::pow(2.f, p[2] / 12.f);
                l = shift[0].process(l, ratio, form); r = shift[1].process(r, ratio, form);
                break;
            }
            case Doubler: {
                const float mono = 0.5f * (l + r);
                dly[0].push(mono);
                const float base = p[1] * 0.001f * fs, depth = 0.003f * fs;
                const float lfoHz = (std::pow(2.f, p[0] / 1200.f) - 1.f) * fs / (twoPi * depth);
                phase += lfoHz / sr; phase -= std::floor(phase);
                const float a = dly[0].read(base + depth * std::sin(twoPi * (float) phase)) * p[3];
                const float b = dly[0].read(base * 1.3f + depth * std::sin(twoPi * (float) phase + 2.1f)) * p[4];
                const float mid = 0.5f * (a + b), side = 0.5f * (a - b) * p[2];
                l = (mid + side + 0.5f * l) * juce::jmin(1.f, 1.f - p[5]);
                r = (mid - side + 0.5f * r) * juce::jmin(1.f, 1.f + p[5]);
                break;
            }
            case Phone: {
                float* ch[] = { &l, &r };
                const float noise = (rng.nextFloat() * 2 - 1) * p[4] * 0.05f * m;
                for (int c = 0; c < 2; ++c) {
                    float v = filter(c, 2, filter(c, 1, filter(c, 0, *ch[c])));
                    v += p[3] * (std::tanh(4 * v) * 0.5f - v);
                    *ch[c] = filter(c, 3, v + noise);
                }
                break;
            }
            case Delay: {
                static const float beats[] = { 0, .5f, 1, 2, 4, .75f, 1.5f, 3, 1.f / 3, 2.f / 3 };
                const int s = (int) p[6];
                const float secs = s == 0 ? p[0] * 0.001f : beats[s] * 60.f / (float) juce::jmax(30.0, cx.bpm);
                const float D = secs * fs - 1.f;
                float a = dly[0].read(D), b = dly[1].read(D);
                a = filter(0, 1, filter(0, 0, a)); b = filter(1, 1, filter(1, 0, b));
                if (p[2] > 0.5f) { dly[0].push(0.5f * (l + r) + b * p[1]); dly[1].push(a * p[1]); }
                else { dly[0].push(l + a * p[1]); dly[1].push(r + b * p[1]); }
                const float mid = 0.5f * (a + b), side = 0.5f * (a - b) * p[3];
                l = mid + side; r = mid - side;
                break;
            }
            case Reverb: reverb(p, l, r); break;
            case Chop: {
                const double beat = cx.ppq + i * cx.bpm / (60.0 * sr);
                static const double grid[] = { .5, .25, .125, 1.0 / 3 };
                const bool sync = p[5] > 0.5f;
                const double pos = sync ? beat / grid[(int) p[4]] : clock * p[0] / sr;
                const double cell = std::floor(pos); const float f = (float) (pos - cell);
                static const unsigned pat[] = { 0xffff, 0xaaaa, 0xb6db, 0xdddd };
                const bool on = (pat[(int) p[3]] >> (int) std::fmod(cell, 16.0)) & 1u;
                const float cellLen = (float) (sync ? grid[(int) p[4]] * 60.0 / cx.bpm : 1.0 / p[0]) * fs;
                dly[0].push(l); dly[1].push(r);
                if (p[2] > 0 && std::fmod(cell, 4.0) >= 2.0) { // repeat the previous cell
                    const float back = cellLen * (float) (std::fmod(cell, 4.0) - 1.0);
                    l += p[2] * (dly[0].read(back) - l); r += p[2] * (dly[1].read(back) - r);
                }
                const float edge = juce::jmin(1.f, f * cellLen / (0.003f * fs), (p[1] - f) * cellLen / (0.003f * fs));
                const float g = on ? juce::jmax(0.f, edge) : 0.f;
                l *= g; r *= g;
                break;
            }
            case Sidechain: {
                const int src = (int) p[6];
                float g = 1;
                if (src == 0 && cx.curve != nullptr) {
                    static const double len[] = { .5, 1, 2, 4 };
                    double pos = (cx.ppq + i * cx.bpm / (60.0 * sr)) / len[(int) p[7]];
                    pos -= std::floor(pos);
                    const float x = (float) pos / p[8];
                    const float c = x >= 1 ? 1.f : cx.curve[(int) (juce::jmax(0.f, x) * (kCurve - 1))];
                    g = 1.f - p[10] * p[5] * (1.f - c);
                    const float k = 1.f - std::exp(-1.f / (0.0005f + 0.008f * p[9]) / fs);
                    gainS += k * (g - gainS); g = gainS;
                } else {
                    float key = juce::jmax(std::abs(l), std::abs(r));
                    if (src == 2) key = cx.scL != nullptr ? juce::jmax(std::abs(cx.scL[i]), std::abs(cx.scR[i])) : 0.f;
                    const float tc = key > envl ? p[1] : p[2];
                    envl += (1.f - std::exp(-1.f / (tc * 0.001f * fs))) * (key - envl);
                    const float over = juce::Decibels::gainToDecibels(envl, -100.f) - p[0], knee = p[4];
                    float eff = over <= -knee / 2 ? 0.f : over;
                    if (knee > 0 && std::abs(over) < knee / 2) eff = (over + knee / 2) * (over + knee / 2) / (2 * knee);
                    g = juce::Decibels::decibelsToGain(-eff * (1.f - 1.f / p[3]) * p[5]);
                }
                l *= g; r *= g;
                break;
            }
            default: break;
        }
    }

    void reverb(const float* p, float& l, float& r) { // diffuser + 8-line feedback delay network
        const float fs = (float) sr;
        pre[0].push(l); pre[1].push(r);
        float v[2] = { pre[0].read(p[2] * 0.001f * fs), pre[1].read(p[2] * 0.001f * fs) };
        static const float apMs[] = { 4.7f, 3.6f, 12.7f, 9.3f };
        const float g = 0.75f * p[4];
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i) {
                const float d = ap[c][i].read(apMs[i] * (c ? 1.07f : 1.f) * 0.001f * fs - 1);
                const float w = v[c] + g * d;
                ap[c][i].push(w);
                v[c] = d - g * w;
            }
        static const float ms[] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.7f, 71.9f, 79.3f };
        float o[8], sum = 0;
        for (int i = 0; i < 8; ++i) {
            const float len = ms[i] * (0.4f + p[0]) * 0.001f * fs;
            const float s = fdn[(size_t) i].read(len - 1);
            lp[i] += (1.f - 0.8f * p[3]) * (s - lp[i]);
            o[i] = lp[i] * std::pow(10.f, -3.f * len / (p[1] * fs));
            sum += o[i];
        }
        for (int i = 0; i < 8; ++i) fdn[(size_t) i].push(o[i] - 0.25f * sum + 0.5f * v[i & 1]);
        const float a = 0.5f * (o[0] - o[2] + o[4] - o[6]), b = 0.5f * (o[1] - o[3] + o[5] - o[7]);
        const float mid = 0.5f * (a + b), side = 0.5f * (a - b) * p[5];
        l = mid + side; r = mid - side;
    }

    double sr = 44100, phase = 0, clock = 0;
    int current = Empty;
    float envl = 0, gainS = 1, lp[8] = {};
    Ring dly[2], dry[2], mdl, pre[2], ap[2][4];
    std::array<Ring, 8> fdn;
    Shifter shift[2];
    juce::dsp::IIR::Filter<float> filt[2][4];
    juce::Random rng { 1234 };
};
} // namespace tdt
