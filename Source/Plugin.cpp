#include "Plugin.h"
using namespace tdt;

juce::StringArray tdt::factoryPresetNames() {
    return { "DIVINE VOCAL", "DARK ANGEL", "DEMON VOICE", "CELESTIAL SPACE", "TELEPHONE SOUL",
             "WIDE VOCALS", "DEEP EMOTION", "VOCAL PUMP", "ERR3 SIGNATURE" };
}

juce::AudioProcessorValueTreeState::ParameterLayout DivineProcessor::layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    juce::StringArray types;
    for (int t = 0; t < NumTypes; ++t) types.add(typeName(t));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "bypass", 1 }, "Master Bypass", false));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "auto", 1 }, "Auto Gain Match", false));
    for (int i = 0; i < kSlots; ++i) {
        const auto n = "Slot " + juce::String(i + 1) + " ";
        const int def = i < 8 ? i + 1 : 0;
        const auto s = makeSlot(def);
        l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { pid("type", i), 1 }, n + "Effect", types, def));
        l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { pid("on", i), 1 }, n + "On", false));
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { pid("mix", i), 1 }, n + "Mix", 0.f, 1.f, 1.f));
        for (int p = 0; p < kParams; ++p)
            l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { pid(i, p), 1 }, n + "Param " + juce::String(p + 1), 0.f, 1.f, s.p[p]));
    }
    return l;
}

DivineProcessor::DivineProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                                      .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, &undo, "STATE", layout()) {
    formats.registerBasicFormats();
    for (int i = 0; i < kSlots; ++i) {
        pType[(size_t) i] = apvts.getRawParameterValue(pid("type", i));
        pOn[(size_t) i] = apvts.getRawParameterValue(pid("on", i));
        pMix[(size_t) i] = apvts.getRawParameterValue(pid("mix", i));
        for (int p = 0; p < kParams; ++p) pVal[(size_t) i][(size_t) p] = apvts.getRawParameterValue(pid(i, p));
    }
    for (int t = 0; t < kTracks; ++t) { trackGain[(size_t) t] = 1.f; trackMute[(size_t) t] = false; trackSolo[(size_t) t] = false; }
    apvts.state.addListener(this);
    rtRegions.reserve(256);
    refreshShared();
    startTimerHz(20);
}
DivineProcessor::~DivineProcessor() { stopTimer(); apvts.state.removeListener(this); }

bool DivineProcessor::isBusesLayoutSupported(const BusesLayout& b) const {
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != out && in != juce::AudioChannelSet::mono()) return false;
    const auto sc = b.getChannelSet(true, 1);
    return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
}

void DivineProcessor::prepareToPlay(double sampleRate, int block) {
    sr = sampleRate; maxBlock = juce::jmax(16, block);
    chain.prepare(sr, maxBlock);
    work.setSize(2, maxBlock); key.setSize(2, maxBlock);
    bypassDelay.setSize(2, kSlots * Shifter::latency + 1); bypassDelay.clear(); bypassPos = 0;
    autoGain = 1; inPow = outPow = 0;
    for (auto* slotData : { &audio, &side })
        if (*slotData != nullptr) {
            auto copy = std::make_shared<SourceAudio>(**slotData);
            copy->engine = resample(copy->original, copy->sr, sr);
            const juce::SpinLock::ScopedLockType sl(lock);
            std::swap(*slotData, copy);
        }
    { const juce::SpinLock::ScopedLockType sl(lock); preview.reset(); previewMode = false; }
    timerCallback();
}

void DivineProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer(buffer, false, 0);
    auto input = getBusBuffer(buffer, true, 0);
    juce::AudioBuffer<float> sc;
    if (getBusCount(true) > 1 && getChannelCountOfBus(true, 1) > 0) sc = getBusBuffer(buffer, true, 1);

    double blockBpm = 120, blockPpq = freeBeats;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition()) {
            blockBpm = pos->getBpm().orFallback(120.0);
            if (pos->getIsPlaying()) blockPpq = pos->getPpqPosition().orFallback(freeBeats);
        }
    bpm = blockBpm;

    const juce::SpinLock::ScopedTryLockType tl(lock);
    const bool locked = tl.isLocked();
    if (locked) { rtCurves = curves; if (regions.size() <= rtRegions.capacity()) rtRegions.assign(regions.begin(), regions.end()); }

    std::array<SlotSettings, kSlots> s;
    for (size_t i = 0; i < kSlots; ++i) {
        s[i].type = (int) pType[i]->load(); s[i].on = pOn[i]->load() > 0.5f; s[i].mix = pMix[i]->load();
        for (size_t p = 0; p < kParams; ++p) s[i].p[p] = pVal[i][p]->load();
    }
    const bool bypass = value("bypass") > 0.5f, autoOn = value("auto") > 0.5f;
    const int latency = Chain::latency(s), total = main.getNumSamples();

    for (int start = 0; start < total; start += maxBlock) {
        const int n = juce::jmin(maxBlock, total - start);
        double timeSec = -1;
        if (fileMode.load()) {
            work.clear();
            float* L = work.getWritePointer(0); float* R = work.getWritePointer(1); // after clear(): marks the buffer as used
            const bool stems = previewMode.load();
            double pos = playPos.load();
            if (locked && playing.load() && audio != nullptr) {
                const int len = audio->engine.getNumSamples();
                const double ls = loopStart.load(), le = loopEnd.load() > ls ? loopEnd.load() : len / sr;
                juce::int64 idx = juce::roundToInt(pos * sr);
                timeSec = pos;
                bool anySolo = false;
                for (auto& x : trackSolo) anySolo = anySolo || x.load();
                for (int i = 0; i < n; ++i, ++idx) {
                    if (looping.load() && idx >= (juce::int64) (le * sr)) idx = (juce::int64) (ls * sr);
                    if (stems && preview != nullptr) {
                        for (int t = 0; t < preview->count; ++t) {
                            const auto& b = preview->buf[(size_t) t];
                            if (idx >= b.getNumSamples() || trackMute[(size_t) t].load() || (anySolo && ! trackSolo[(size_t) t].load())) continue;
                            L[i] += b.getSample(0, (int) idx) * trackGain[(size_t) t].load();
                            R[i] += b.getSample(1, (int) idx) * trackGain[(size_t) t].load();
                        }
                    } else if (idx < len) {
                        L[i] = audio->engine.getSample(0, (int) idx);
                        R[i] = audio->engine.getSample(audio->engine.getNumChannels() > 1 ? 1 : 0, (int) idx);
                    }
                }
                if (! looping.load() && idx >= len) { playing = false; idx = 0; }
                playPos = (double) idx / sr;
            }
            if (stems) { // stems are already rendered: no further processing
                for (int c = 0; c < main.getNumChannels(); ++c) main.copyFrom(c, start, work, c, 0, n);
                continue;
            }
        } else {
            for (int c = 0; c < 2; ++c) {
                if (input.getNumChannels() > 0) work.copyFrom(c, 0, input, juce::jmin(c, input.getNumChannels() - 1), start, n);
                else work.clear(c, 0, n);
            }
        }

        float* L = work.getWritePointer(0); float* R = work.getWritePointer(1);
        Context cx; cx.bpm = blockBpm; cx.ppq = blockPpq + start * blockBpm / (60.0 * sr);
        if (fileMode.load() && timeSec >= 0) cx.ppq = timeSec * blockBpm / 60.0;
        if (locked && fileMode.load() && side != nullptr && timeSec >= 0) {
            key.clear();
            const int at = juce::roundToInt(timeSec * sr), avail = juce::jlimit(0, n, side->engine.getNumSamples() - at);
            for (int c = 0; c < 2 && avail > 0; ++c) key.copyFrom(c, 0, side->engine, juce::jmin(c, side->engine.getNumChannels() - 1), at, avail);
            cx.scL = key.getReadPointer(0); cx.scR = key.getReadPointer(1);
        } else if (! fileMode.load() && sc.getNumChannels() > 0) {
            for (int c = 0; c < 2; ++c) key.copyFrom(c, 0, sc, juce::jmin(c, sc.getNumChannels() - 1), start, n);
            cx.scL = key.getReadPointer(0); cx.scR = key.getReadPointer(1);
        }

        // latency-aligned dry signal for master bypass
        const int size = bypassDelay.getNumSamples();
        const int writeStart = bypassPos;
        for (int i = 0; i < n; ++i) {
            bypassDelay.setSample(0, bypassPos, L[i]); bypassDelay.setSample(1, bypassPos, R[i]);
            bypassPos = (bypassPos + 1) % size;
        }
        float in = 0;
        for (int i = 0; i < n; ++i) in += L[i] * L[i] + R[i] * R[i];
        chain.process(L, R, n, s, rtCurves, fileMode.load() ? &rtRegions : nullptr, timeSec, cx);

        if (bypass) {
            for (int i = 0; i < n; ++i) {
                const int at = (writeStart + i - latency + size) % size;
                L[i] = bypassDelay.getSample(0, at); R[i] = bypassDelay.getSample(1, at);
            }
        } else {
            float out = 0;
            for (int i = 0; i < n; ++i) out += L[i] * L[i] + R[i] * R[i];
            const float k = 1.f - std::exp(-(float) n / (0.4f * (float) sr));
            inPow += k * (in / (2 * n) - inPow); outPow += k * (out / (2 * n) - outPow);
            const float target = autoOn && inPow > 1.0e-6f && outPow > 1.0e-6f ? juce::jlimit(0.25f, 4.f, std::sqrt(inPow / outPow)) : 1.f;
            const float next = autoGain + k * (target - autoGain);
            work.applyGainRamp(0, n, autoGain, next);
            autoGain = next;
        }
        if (main.getNumChannels() == 1) {
            main.clear(0, start, n); main.addFrom(0, start, work, 0, 0, n, 0.5f); main.addFrom(0, start, work, 1, 0, n, 0.5f);
        } else for (int c = 0; c < 2; ++c) main.copyFrom(c, start, work, c, 0, n);
    }
    freeBeats += total * blockBpm / (60.0 * sr);
}

void DivineProcessor::timerCallback() {
    for (int i = 0; i < kSlots; ++i) { // SUAVE can be automated: rebuild the curve when it moves
        const float b = pVal[(size_t) i][9]->load();
        if (! juce::approximatelyEqual(b, lastBend[(size_t) i])) { lastBend[(size_t) i] = b; dirty = true; }
    }
    if (dirty.exchange(false)) refreshShared();
    int n = 0;
    for (int i = 0; i < kSlots; ++i)
        if (pOn[(size_t) i]->load() > 0.5f) n += Slot::latencyFor((int) pType[(size_t) i]->load());
    if (n != getLatencySamples()) setLatencySamples(n);
}
void DivineProcessor::refreshShared() {
    std::array<CurveTable, kSlots> t;
    for (int i = 0; i < kSlots; ++i)
        t[(size_t) i] = makeTable(curvePoints(i), toReal(paramsFor(Sidechain)[9], value(pid(i, 9))));
    auto r = getRegions();
    const juce::SpinLock::ScopedLockType sl(lock);
    curves = t; regions.swap(r);
}

void DivineProcessor::set(const juce::String& id, float v) {
    if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v));
}
SlotSettings DivineProcessor::slot(int i) const {
    SlotSettings s;
    s.type = (int) value(pid("type", i)); s.on = value(pid("on", i)) > 0.5f; s.mix = value(pid("mix", i));
    for (int p = 0; p < kParams; ++p) s.p[p] = value(pid(i, p));
    return s;
}
void DivineProcessor::setSlot(int i, const SlotSettings& s) {
    set(pid("type", i), (float) s.type); set(pid("on", i), s.on ? 1.f : 0.f); set(pid("mix", i), s.mix);
    for (int p = 0; p < kParams; ++p) set(pid(i, p), s.p[p]);
    dirty = true;
}
std::vector<CurvePoint> DivineProcessor::curvePoints(int i) const {
    auto text = apvts.state.getProperty("curve" + juce::String(i)).toString();
    auto tok = juce::StringArray::fromTokens(text, " ", "");
    std::vector<CurvePoint> pts;
    for (int k = 0; k + 1 < tok.size(); k += 2)
        pts.push_back({ juce::jlimit(0.f, 1.f, tok[k].getFloatValue()), juce::jlimit(0.f, 1.f, tok[k + 1].getFloatValue()) });
    if (pts.size() < 2) return defaultCurve();
    std::stable_sort(pts.begin(), pts.end(), [](auto a, auto b) { return a.x < b.x; });
    return pts;
}
void DivineProcessor::setCurvePoints(int i, const std::vector<CurvePoint>& pts) {
    juce::String t;
    for (auto& p : pts) t << p.x << " " << p.y << " ";
    apvts.state.setProperty("curve" + juce::String(i), t.trim(), &undo);
    refreshShared();
}
std::vector<Region> DivineProcessor::getRegions() const {
    auto tok = juce::StringArray::fromTokens(apvts.state.getProperty("regions").toString(), " ", "");
    std::vector<Region> r;
    for (int k = 0; k + 2 < tok.size() && r.size() < 256; k += 3) {
        Region g { tok[k].getDoubleValue(), tok[k + 1].getDoubleValue(), tok[k + 2].getIntValue() };
        if (g.end > g.start && g.slot >= 0 && g.slot < kSlots) r.push_back(g);
    }
    return r;
}
void DivineProcessor::setRegions(const std::vector<Region>& r) {
    juce::String t;
    for (auto& g : r) t << juce::String(g.start, 4) << " " << juce::String(g.end, 4) << " " << g.slot << " ";
    apvts.state.setProperty("regions", t.trim(), &undo);
    refreshShared();
}

void DivineProcessor::addEffect(int type) {
    for (int i = 0; i < kSlots; ++i)
        if ((int) value(pid("type", i)) == Empty) { setSlot(i, makeSlot(type)); setCurvePoints(i, defaultCurve()); return; }
}
void DivineProcessor::swapSlots(int a, int b) {
    if (a == b || a < 0 || b < 0 || a >= kSlots || b >= kSlots) return;
    const auto sa = slot(a), sb = slot(b);
    const auto ca = curvePoints(a), cb = curvePoints(b);
    auto r = getRegions();
    for (auto& g : r) g.slot = g.slot == a ? b : g.slot == b ? a : g.slot;
    setSlot(a, sb); setSlot(b, sa); setCurvePoints(a, cb); setCurvePoints(b, ca); setRegions(r);
}
void DivineProcessor::removeSlot(int i) {
    auto r = getRegions();
    r.erase(std::remove_if(r.begin(), r.end(), [i](auto& g) { return g.slot == i; }), r.end());
    setRegions(r);
    auto empty = makeSlot(Empty); empty.on = false;
    setSlot(i, empty);
    for (int k = i; k + 1 < kSlots; ++k) swapSlots(k, k + 1); // close the gap
}
void DivineProcessor::duplicateSlot(int i) {
    int last = -1;
    for (int k = 0; k < kSlots; ++k) if (slot(k).type != Empty) last = k;
    if (last + 1 >= kSlots || slot(i).type == Empty) return;
    setSlot(last + 1, slot(i)); setCurvePoints(last + 1, curvePoints(i));
    for (int k = last + 1; k > i + 1; --k) swapSlots(k, k - 1);
}
Project DivineProcessor::snapshot() const {
    Project pr;
    for (int i = 0; i < kSlots; ++i) {
        pr.slots[(size_t) i] = slot(i);
        pr.curves[(size_t) i] = makeTable(curvePoints(i), toReal(paramsFor(Sidechain)[9], value(pid(i, 9))));
    }
    pr.regions = getRegions(); pr.bpm = bpm.load();
    return pr;
}

void DivineProcessor::applyFactory(int index) {
    if (index < 0 || index >= factoryPresetNames().size()) return;
    struct Fx { int type; float mix; std::vector<std::pair<int, float>> v; };
        const std::vector<std::vector<Fx>> presets = {
        { { Doubler, .25f, {} }, { Delay, .15f, {} }, { tdt::Reverb, .2f, {} } },
        { { Pitch, .35f, { { 0, -12.f } } }, { Doubler, .4f, {} }, { tdt::Reverb, .35f, { { 1, 4.f }, { 3, .7f } } } },
        { { Demon, 1.f, {} }, { tdt::Reverb, .15f, { { 1, 1.2f } } } },
        { { Delay, .3f, { { 6, 3.f }, { 1, .55f } } }, { tdt::Reverb, .5f, { { 0, .9f }, { 1, 6.f }, { 2, 60.f } } } },
        { { Phone, 1.f, {} }, { Delay, .18f, {} } },
        { { Doubler, .8f, { { 0, 18.f }, { 2, 1.f } } }, { tdt::Reverb, .12f, {} } },
        { { Pitch, .2f, { { 0, -12.f }, { 2, -2.f } } }, { Delay, .25f, { { 6, 3.f } } }, { tdt::Reverb, .35f, { { 1, 3.5f } } } },
        { { Sidechain, 1.f, {} }, { tdt::Reverb, .2f, {} } },
        { { Pitch, 1.f, { { 2, -1.5f } } }, { Doubler, .3f, {} }, { Delay, .2f, { { 6, 5.f } } }, { tdt::Reverb, .22f, {} } }
    };
    undo.beginNewTransaction("Preset");
    setRegions({});
    for (int i = 0; i < kSlots; ++i) {
        auto s = makeSlot(Empty); s.on = false;
        const auto& fx = presets[(size_t) index];
        if (i < (int) fx.size()) {
            s = makeSlot(fx[(size_t) i].type, fx[(size_t) i].mix);
            for (auto& v : fx[(size_t) i].v) s.p[v.first] = toNorm(paramsFor(s.type)[(size_t) v.first], v.second);
        }
        setSlot(i, s); setCurvePoints(i, defaultCurve());
    }
    currentPreset = factoryPresetNames()[index];
}
bool DivineProcessor::applyState(const juce::XmlElement& xml) {
    if (! xml.hasTagName(apvts.state.getType())) return false;
    apvts.replaceState(juce::ValueTree::fromXml(xml));
    currentPreset = apvts.state.getProperty("preset", "INIT").toString();
    refreshShared();
    return true;
}
void DivineProcessor::getStateInformation(juce::MemoryBlock& data) {
    auto st = apvts.copyState();
    st.setProperty("preset", currentPreset, nullptr);
    st.setProperty("file", audio != nullptr ? audio->file.getFullPathName() : juce::String(), nullptr);
    st.setProperty("fileMode", fileMode.load(), nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary(*xml, data);
}
void DivineProcessor::setStateInformation(const void* data, int size) {
    auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || ! applyState(*xml)) { restoreError = "Saved plugin state could not be read."; return; }
    const juce::File f(xml->getStringAttribute("file"));
    if (xml->getStringAttribute("file").isNotEmpty()) restoreError = loadAudio(f, false);
    fileMode = xml->getBoolAttribute("fileMode") && audio != nullptr;
    undo.clearUndoHistory();
}

juce::String DivineProcessor::loadAudio(const juce::File& f, bool sidechain) {
    if (! f.existsAsFile()) return "File not found: " + f.getFullPathName();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(f));
    if (reader == nullptr) return "Unsupported audio file: " + f.getFileName();
    if (reader->sampleRate < 8000 || reader->sampleRate > 384000) return "Invalid sample rate.";
    if (reader->lengthInSamples < 1 || reader->lengthInSamples > (juce::int64) (reader->sampleRate * 1200)) return "The file must be between 1 sample and 20 minutes long.";
    auto d = std::make_shared<SourceAudio>();
    d->original.setSize(juce::jmin(2, (int) reader->numChannels), (int) reader->lengthInSamples);
    if (! reader->read(&d->original, 0, d->original.getNumSamples(), 0, true, true)) return "Could not read " + f.getFileName();
    d->sr = reader->sampleRate; d->bits = (int) reader->bitsPerSample; d->file = f;
    d->engine = resample(d->original, d->sr, sr);
    const juce::SpinLock::ScopedLockType sl(lock);
    std::swap(sidechain ? side : audio, d);
    if (! sidechain) { playPos = 0; loopStart = 0; loopEnd = 0; previewMode = false; preview.reset(); }
    return {};
}
void DivineProcessor::setPreview(std::shared_ptr<Preview> p) {
    const juce::SpinLock::ScopedLockType sl(lock);
    std::swap(preview, p);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DivineProcessor(); }
