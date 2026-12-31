#pragma once
#include "Engine.h"

namespace tdt {
constexpr int kTracks = kSlots + 1;
struct SourceAudio { juce::AudioBuffer<float> original, engine; double sr = 44100; int bits = 24; juce::File file; };
struct Preview { std::array<juce::AudioBuffer<float>, kTracks> buf; std::array<juce::String, kTracks> name; std::array<int, kTracks> slot {}; int count = 0; };
inline juce::String pid(const char* what, int slot) { return juce::String(what) + juce::String(slot); }
inline juce::String pid(int slot, int param) { return "s" + juce::String(slot) + "p" + juce::String(param); }
juce::StringArray factoryPresetNames();
}

class DivineProcessor : public juce::AudioProcessor, private juce::Timer, private juce::ValueTree::Listener {
public:
    DivineProcessor();
    ~DivineProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "THE DIVINE TOUCH"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter("bypass"); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // message-thread API
    float value(const juce::String& id) const { return apvts.getRawParameterValue(id)->load(); }
    void set(const juce::String& id, float realValue);
    tdt::SlotSettings slot(int i) const;
    void setSlot(int i, const tdt::SlotSettings&);
    std::vector<tdt::CurvePoint> curvePoints(int i) const;
    void setCurvePoints(int i, const std::vector<tdt::CurvePoint>&);
    std::vector<tdt::Region> getRegions() const;
    void setRegions(const std::vector<tdt::Region>&);
    void addEffect(int type);
    void removeSlot(int i);
    void duplicateSlot(int i);
    void swapSlots(int a, int b);
    tdt::Project snapshot() const;
    void applyFactory(int index);
    bool applyState(const juce::XmlElement&);
    juce::String loadAudio(const juce::File&, bool sidechain);
    std::shared_ptr<const tdt::SourceAudio> getAudio() const { return audio; }
    std::shared_ptr<const tdt::SourceAudio> getSidechain() const { return side; }
    void setPreview(std::shared_ptr<tdt::Preview>);
    std::shared_ptr<tdt::Preview> getPreview() const { return preview; }
    double engineRate() const { return sr; }
    double hostBpm() const { return bpm.load(); }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> fileMode { false }, playing { false }, looping { true }, previewMode { false };
    std::atomic<double> playPos { 0 }, loopStart { 0 }, loopEnd { 0 }; // seconds
    std::array<std::atomic<float>, tdt::kTracks> trackGain;
    std::array<std::atomic<bool>, tdt::kTracks> trackMute, trackSolo;
    juce::String currentPreset { "INIT" }, restoreError;
    juce::AudioFormatManager formats;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;
    void refreshShared();
    void valueTreePropertyChanged(juce::ValueTree&, const juce::Identifier& id) override { if (id.toString().startsWith("curve") || id.toString() == "regions") dirty = true; }
    void valueTreeRedirected(juce::ValueTree&) override { dirty = true; }

    tdt::Chain chain;
    std::array<std::atomic<float>*, tdt::kSlots> pType, pOn, pMix;
    std::array<std::array<std::atomic<float>*, tdt::kParams>, tdt::kSlots> pVal;
    juce::SpinLock lock; // audio thread only ever try-locks
    std::array<tdt::CurveTable, tdt::kSlots> curves, rtCurves;
    std::vector<tdt::Region> regions, rtRegions;
    std::shared_ptr<tdt::SourceAudio> audio, side;
    std::shared_ptr<tdt::Preview> preview;
    juce::AudioBuffer<float> work, key, bypassDelay;
    int bypassPos = 0, maxBlock = 512;
    std::array<float, tdt::kSlots> lastBend {};
    float inPow = 0, outPow = 0, autoGain = 1;
    double sr = 44100, freeBeats = 0;
    std::atomic<double> bpm { 120 };
    std::atomic<bool> dirty { true };
};
