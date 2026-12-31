#include "../Source/Engine.h"
#include <cstdio>
using namespace tdt;

static int failures = 0;
static void check(bool ok, const juce::String& what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8()); if (! ok) ++failures; }
static float diff(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) {
    float d = 0;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < juce::jmin(a.getNumSamples(), b.getNumSamples()); ++i)
        d = juce::jmax(d, std::abs(a.getSample(c, i) - b.getSample(c, i)));
    return d;
}
static bool finite(const juce::AudioBuffer<float>& a) {
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i)
        if (! std::isfinite(a.getSample(c, i)) || std::abs(a.getSample(c, i)) > 8.f) return false;
    return true;
}
static double zeroCrossHz(const juce::AudioBuffer<float>& a, double sr) {
    const int from = a.getNumSamples() / 4, to = 3 * a.getNumSamples() / 4; int n = 0;
    for (int i = from + 1; i < to; ++i) if (a.getSample(0, i - 1) < 0 && a.getSample(0, i) >= 0) ++n;
    return n * sr / (to - from);
}

int main() {
    for (double sr : { 44100.0, 96000.0 }) {
        juce::AudioBuffer<float> in(2, (int) sr * 2);
        for (int i = 0; i < in.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) in.setSample(c, i, 0.4f * (float) std::sin(juce::MathConstants<double>::twoPi * 220.0 * i / sr));
        juce::AudioBuffer<float> out, dry;
        Project pr;
        renderStem(in, sr, pr, StemMode::Dry, 0, nullptr, dry);
        check(diff(in, dry) == 0.f, "dry stem is bit identical @ " + juce::String(sr));
        for (int t = Demon; t < NumTypes; ++t) {
            pr.slots[0] = makeSlot(t);
            renderStem(in, sr, pr, StemMode::Solo, 1, nullptr, out);
            const bool changes = t == Pitch ? true : diff(in, out) > 0.01f;
            check(finite(out) && changes && out.getMagnitude(0, out.getNumSamples()) > 0.02f,
                  juce::String(typeName(t)) + " processes audio, finite, level " + juce::String(out.getMagnitude(0, out.getNumSamples()), 2));
        }
        pr.slots[0] = makeSlot(Pitch);
        pr.slots[0].p[0] = toNorm(paramsFor(Pitch)[0], 12);
        renderStem(in, sr, pr, StemMode::Solo, 1, nullptr, out);
        check(std::abs(zeroCrossHz(out, sr) - 440.0) < 8.0, "pitch +12 gives " + juce::String(zeroCrossHz(out, sr), 1) + " Hz");
        pr.slots[0] = makeSlot(Pitch);
        renderStem(in, sr, pr, StemMode::Solo, 1, nullptr, out);
        juce::AudioBuffer<float> a(2, (int) sr), b(2, (int) sr);
        for (int c = 0; c < 2; ++c) { a.copyFrom(c, 0, in, c, (int) sr / 2, (int) sr); b.copyFrom(c, 0, out, c, (int) sr / 2, (int) sr); }
        check(diff(a, b) < 0.08f, "pitch 0 st is latency aligned, max error " + juce::String(diff(a, b), 4));

        pr.slots[0] = makeSlot(Phone);
        pr.regions = { { 0.5, 1.0, 0 } };
        renderStem(in, sr, pr, StemMode::Full, 0, nullptr, out);
        float outside = 0, inside = 0;
        for (int i = 0; i < in.getNumSamples(); ++i) {
            const float d = std::abs(out.getSample(0, i) - in.getSample(0, i));
            const double t = i / sr;
            if (t < 0.49 || t > 1.01) outside = juce::jmax(outside, d); else if (t > 0.6 && t < 0.9) inside = juce::jmax(inside, d);
        }
        check(outside < 1.0e-6f && inside > 0.05f, "region limits the effect");
        pr.regions.clear();

        pr.slots[0] = makeSlot(Phone); pr.slots[1] = makeSlot(Delay, .5f);
        juce::AudioBuffer<float> ab, ba, wet;
        renderStem(in, sr, pr, StemMode::Full, 0, nullptr, ab);
        std::swap(pr.slots[0], pr.slots[1]);
        renderStem(in, sr, pr, StemMode::Full, 0, nullptr, ba);
        check(diff(ab, ba) > 0.001f, "effect order changes the output");
        check(ab.getNumSamples() > in.getNumSamples(), "delay tail is kept");
        renderStem(in, sr, pr, StemMode::WetOnly, 1, nullptr, wet);
        check(finite(wet) && diff(wet, ab) > 0.01f, "wet-only stem differs from full");

        pr = Project(); pr.slots[0] = makeSlot(Sidechain);
        pr.slots[0].p[6] = 1.0f; // external
        juce::AudioBuffer<float> key(in);
        renderStem(in, sr, pr, StemMode::Full, 0, &key, out);
        check(out.getMagnitude((int) sr, (int) sr / 2) < 0.2f, "external sidechain ducks");
    }
    auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("tdt_test.wav");
    juce::AudioBuffer<float> x(2, 4800); x.clear(); x.setSample(0, 100, .5f);
    juce::WavAudioFormat wav;
    for (int bits : { 16, 24, 32 }) {
        const bool ok = writeWav(f, x, 48000, bits).wasOk();
        std::unique_ptr<juce::AudioFormatReader> r(wav.createReaderFor(f.createInputStream().release(), true));
        check(ok && r != nullptr && (int) r->bitsPerSample == bits && r->lengthInSamples == 4800
              && r->usesFloatingPointData == (bits == 32), "WAV " + juce::String(bits) + "-bit round trip");
    }
    check(resample(x, 48000, 96000).getNumSamples() == 9600, "resample length");
    check(writeWav(juce::File("/nonexistent_dir_x/y/z.wav"), x, 48000, 24).failed(), "invalid export path reports an error");
    f.deleteFile();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
