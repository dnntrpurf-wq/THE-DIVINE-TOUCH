#pragma once
#include "Effects.h"

namespace tdt {
struct SlotSettings { int type = Empty; bool on = true; float mix = 1.f; float p[kParams] = {}; };
struct Region { double start = 0, end = 0; int slot = 0; };
struct CurvePoint { float x, y; };
using CurveTable = std::array<float, kCurve>;

inline SlotSettings makeSlot(int type, float mix = 1.f) {
    SlotSettings s; s.type = type; s.mix = mix;
    const auto& d = paramsFor(type);
    for (size_t i = 0; i < d.size(); ++i) s.p[i] = toNorm(d[i], d[i].def);
    return s;
}
inline std::vector<CurvePoint> defaultCurve() { return { {0,0}, {.25f,.65f}, {.6f,1}, {1,1} }; }
// points must be sorted by x; bend 0 = linear, 1 = fully eased
inline CurveTable makeTable(const std::vector<CurvePoint>& pts, float bend) {
    CurveTable t; t.fill(1.f);
    for (int i = 0; i < kCurve; ++i) {
        const float x = (float) i / (kCurve - 1);
        if (pts.empty()) continue;
        float y = x <= pts.front().x ? pts.front().y : pts.back().y;
        for (size_t k = 1; k < pts.size(); ++k)
            if (x >= pts[k - 1].x && x <= pts[k].x && pts[k].x > pts[k - 1].x) {
                float f = (x - pts[k - 1].x) / (pts[k].x - pts[k - 1].x);
                f += bend * (f * f * (3 - 2 * f) - f);
                y = pts[k - 1].y + f * (pts[k].y - pts[k - 1].y);
            }
        t[(size_t) i] = y;
    }
    return t;
}
// 1 inside regions of the slot, 10 ms ramps. Returns false if the slot has no regions.
inline bool fillMask(float* m, int num, double startSec, double sr, const std::vector<Region>& regions, int slot) {
    bool any = false;
    for (auto& g : regions) if (g.slot == slot) any = true;
    if (! any) return false;
    for (int i = 0; i < num; ++i) {
        const double t = startSec + i / sr; float v = 0;
        for (auto& g : regions)
            if (g.slot == slot && t >= g.start && t < g.end)
                v = juce::jmax(v, (float) juce::jlimit(0.0, 1.0, juce::jmin(t - g.start, g.end - t) / 0.01));
        m[i] = v;
    }
    return true;
}

class Chain {
public:
    void prepare(double sampleRate, int maxBlock) {
        sr = sampleRate;
        for (auto& s : slots) s.prepare(sr);
        mask.assign((size_t) maxBlock, 1.f);
    }
    void reset() { for (auto& s : slots) s.reset(); }
    static int latency(const std::array<SlotSettings, kSlots>& s) {
        int n = 0;
        for (auto& x : s) if (x.on) n += Slot::latencyFor(x.type);
        return n;
    }
    // num must be <= maxBlock. timeSec < 0 means live input (regions ignored).
    void process(float* L, float* R, int num, const std::array<SlotSettings, kSlots>& s,
                 const std::array<CurveTable, kSlots>& curves, const std::vector<Region>* regions,
                 double timeSec, Context cx) {
        int delaySoFar = 0;
        for (int i = 0; i < kSlots; ++i) {
            const auto& st = s[(size_t) i];
            if (! st.on) { slots[(size_t) i].process(Empty, 0, st.p, L, R, nullptr, num, cx); continue; }
            const bool masked = regions != nullptr && timeSec >= 0
                && fillMask(mask.data(), num, timeSec - delaySoFar / sr, sr, *regions, i);
            cx.curve = curves[(size_t) i].data();
            slots[(size_t) i].process(st.type, st.mix, st.p, L, R, masked ? mask.data() : nullptr, num, cx);
            delaySoFar += Slot::latencyFor(st.type);
        }
    }
private:
    double sr = 44100;
    std::array<Slot, kSlots> slots;
    std::vector<float> mask;
};

struct Project {
    std::array<SlotSettings, kSlots> slots;
    std::array<CurveTable, kSlots> curves;
    std::vector<Region> regions;
    double bpm = 120;
    Project() { for (auto& c : curves) c = makeTable(defaultCurve(), .9f); }
};

enum class StemMode { Dry, Solo, WetOnly, Chain, Full };

// Offline render. Uses its own effect instances, so it never touches the audio thread.
// slotMask selects the slots for Solo / WetOnly / Chain. Returns false if cancelled.
inline bool renderStem(const juce::AudioBuffer<float>& in, double sr, const Project& pr, StemMode mode,
                       unsigned slotMask, const juce::AudioBuffer<float>* sidechain,
                       juce::AudioBuffer<float>& result, const std::function<bool()>& shouldStop = {}) {
    auto s = pr.slots;
    for (int i = 0; i < kSlots; ++i) {
        auto& x = s[(size_t) i];
        if (mode == StemMode::Dry) x.on = false;
        else if (mode != StemMode::Full) x.on = ((slotMask >> i) & 1u) != 0 && x.type != Empty;
    }
    const int n = in.getNumSamples(), lat = Chain::latency(s), block = 512;
    bool tails = false;
    for (auto& x : s) if (x.on && (x.type == Delay || x.type == Reverb)) tails = true;
    const int tail = tails ? (int) (sr * 10) : 0, total = n + lat + tail;
    juce::AudioBuffer<float> work(2, total), key(2, block);
    work.clear();
    for (int c = 0; c < 2; ++c) work.copyFrom(c, 0, in, juce::jmin(c, in.getNumChannels() - 1), 0, n);
    auto chain = std::make_unique<Chain>();
    chain->prepare(sr, block);
    for (int pos = 0; pos < total; pos += block) {
        if (shouldStop && shouldStop()) return false;
        const int len = juce::jmin(block, total - pos);
        Context cx; cx.bpm = pr.bpm; cx.ppq = pos / sr * pr.bpm / 60.0;
        if (sidechain != nullptr) {
            key.clear();
            const int avail = juce::jlimit(0, len, sidechain->getNumSamples() - pos);
            for (int c = 0; c < 2 && avail > 0; ++c)
                key.copyFrom(c, 0, *sidechain, juce::jmin(c, sidechain->getNumChannels() - 1), pos, avail);
            cx.scL = key.getReadPointer(0); cx.scR = key.getReadPointer(1);
        }
        chain->process(work.getWritePointer(0, pos), work.getWritePointer(1, pos), len, s, pr.curves,
                       &pr.regions, pos / sr, cx);
    }
    int end = total;
    while (end > n + lat && std::abs(work.getSample(0, end - 1)) < 1.0e-4f && std::abs(work.getSample(1, end - 1)) < 1.0e-4f) --end;
    result.setSize(2, end - lat);
    for (int c = 0; c < 2; ++c) result.copyFrom(c, 0, work, c, lat, end - lat);
    if (mode == StemMode::WetOnly) { // result minus the original signal = what the effect added or changed
        for (int c = 0; c < 2; ++c) result.addFrom(c, 0, in, juce::jmin(c, in.getNumChannels() - 1), 0, juce::jmin(n, end - lat), -1.f);
    }
    return true;
}

inline juce::AudioBuffer<float> resample(const juce::AudioBuffer<float>& in, double from, double to) {
    if (juce::approximatelyEqual(from, to)) return in;
    const double ratio = from / to;
    const int n = (int) std::floor(in.getNumSamples() / ratio);
    juce::AudioBuffer<float> out(in.getNumChannels(), n);
    for (int c = 0; c < in.getNumChannels(); ++c) {
        juce::WindowedSincInterpolator interp;
        const int lag = juce::roundToInt(interp.getBaseLatency() / ratio);
        std::vector<float> src(in.getReadPointer(c), in.getReadPointer(c) + in.getNumSamples());
        src.resize(src.size() + 1024, 0.f);
        std::vector<float> tmp((size_t) (n + lag), 0.f);
        interp.process(ratio, src.data(), tmp.data(), n + lag);
        out.copyFrom(c, 0, tmp.data() + lag, n);
    }
    return out;
}

inline juce::Result writeWav(const juce::File& file, const juce::AudioBuffer<float>& b, double sr, int bits) {
    juce::TemporaryFile temp(file);
    {
        auto stream = temp.getFile().createOutputStream();
        if (stream == nullptr) return juce::Result::fail("Cannot write to " + file.getParentDirectory().getFullPathName());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), sr, (unsigned) b.getNumChannels(), bits, {}, 0));
        if (w == nullptr) return juce::Result::fail("Unsupported WAV format");
        stream.release();
        if (! w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples())) return juce::Result::fail("Write failed: " + file.getFileName());
    }
    return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok()
                                                   : juce::Result::fail("Could not save " + file.getFileName());
}
} // namespace tdt
