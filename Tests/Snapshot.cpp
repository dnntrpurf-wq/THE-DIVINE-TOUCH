// Developer check: drives the processor and saves a picture of the editor.
#include "../Source/Editor.h"
#include <cstdio>
#define EXPECT(c) do { if (c) { ++bad; std::printf("FAILED line %d\n", __LINE__); } } while (0)
int main(int, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    DivineProcessor p;
    p.prepareToPlay(48000, 512);
    juce::AudioBuffer<float> src(2, 48000 * 4);
    juce::Random r(3);
    for (int i = 0; i < src.getNumSamples(); ++i) {
        const float env = (float) std::pow(std::abs(std::sin(i / 9000.0)), 3.0);
        for (int c = 0; c < 2; ++c) src.setSample(c, i, env * (0.5f * (float) std::sin(i * 0.02) + 0.2f * (r.nextFloat() - .5f)));
    }
    const auto wav = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("test vocal (synthetic).wav");
    tdt::writeWav(wav, src, 48000, 24);
    int bad = p.loadAudio(wav, false).isNotEmpty();
    EXPECT(p.loadAudio(juce::File("/no/such.wav"), false).isEmpty());
    p.fileMode = true; p.playing = true;
    p.set("on7", 1); p.set("on5", 1); p.set("on6", 1);
    p.setRegions({ { .4, 1.2, 5 }, { 1.6, 2.4, 6 }, { 2.8, 3.7, 7 } });
    juce::MidiBuffer midi; juce::AudioBuffer<float> io(2, 1500); float peak = 0;
    for (int i = 0; i < 100; ++i) { io.clear(); p.processBlock(io, midi); peak = juce::jmax(peak, io.getMagnitude(0, 1500)); if (i == 50) p.set("bypass", 1); }
    p.set("bypass", 0);
    // live mode must pass audio, and master bypass must return the input delayed by the reported latency
    p.fileMode = false; p.set("bypass", 1);
    const int lat = tdt::Chain::latency(p.snapshot().slots);
    juce::AudioBuffer<float> imp(2, 8192); imp.clear(); imp.setSample(0, 10, 1.f); p.processBlock(imp, midi);
    imp.clear(); p.processBlock(imp, midi); imp.clear(); imp.setSample(0, 10, 1.f); p.processBlock(imp, midi);
    EXPECT(std::abs(imp.getSample(0, 10 + lat) - 1.f) > 1.0e-6f);
    p.set("bypass", 0); p.fileMode = true;
    EXPECT(peak < 0.05f);
    juce::MemoryBlock state; p.getStateInformation(state);
    DivineProcessor q; q.prepareToPlay(48000, 512); q.setStateInformation(state.getData(), (int) state.getSize());
    EXPECT(q.getRegions().size() != 3 || q.value("on7") < .5f || q.getAudio() == nullptr);
    for (int i = 0; i < tdt::factoryPresetNames().size(); ++i) { q.applyFactory(i); io.clear(); q.fileMode = false; io.setSample(0, 0, .5f); q.processBlock(io, midi); EXPECT(! std::isfinite(io.getMagnitude(0, 1500))); }
    p.duplicateSlot(7); EXPECT(p.slot(8).type != tdt::Sidechain);
    p.removeSlot(8); EXPECT(p.slot(8).type != tdt::Empty);
    p.swapSlots(0, 1); EXPECT(p.slot(0).type != tdt::Doubler); p.swapSlots(0, 1);
    p.playing = false; p.playPos = 2.0;
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
    auto* view = ed->getChildComponent(0);
    for (auto* c : view->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(c)) if (b->getButtonText().startsWith("RENDER")) b->onClick();
    // select the sidechain module
    int n = 0;
    for (auto* c : view->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(c)) { juce::ignoreUnused(b); ++n; }
    juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
    for (auto* c : view->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*>(c)) if (b->getButtonText().startsWith("SIDECHAIN\n")) b->onClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
    auto img = ed->createComponentSnapshot(ed->getLocalBounds());
    juce::File out(argv[1]); out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("processor checks failed: %d\n", bad);
    return bad;
}
