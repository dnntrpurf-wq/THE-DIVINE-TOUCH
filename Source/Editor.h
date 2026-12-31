#pragma once
#include "Plugin.h"

namespace tdt {
namespace col {
const juce::Colour obsidian { 0xff080b12 }, graphite { 0xff111827 }, violet { 0xff8b5cf6 }, cyan { 0xff00e5ff },
    ice { 0xff8ab4ff }, silver { 0xffc5cbd8 }, magenta { 0xffff4fa3 };
inline juce::Colour slot(int i) { const juce::Colour c[] = { magenta, violet, cyan, ice }; return c[i % 4]; }
}

struct Look : juce::LookAndFeel_V4 {
    Look();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

class Waveform : public juce::Component, public juce::SettableTooltipClient {
public:
    Waveform(DivineProcessor& p, int& sel) : proc(p), selected(sel) {
        setTooltip("Drag: new region for the selected effect. Drag region or edges: move/resize. Right-click: delete. "
                   "Ruler: seek. Wheel: scroll. Ctrl+wheel: zoom.");
    }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void zoomBy(double factor, double anchor = -1);
    void fit() { viewStart = 0; viewLen = 0; live = true; repaint(); }
    void refresh() { repaint(); }
private:
    double length() const;
    double span() const { return viewLen > 0 ? viewLen : length(); }
    double timeAt(float x) const { return juce::jlimit(0.0, length(), viewStart + x / (double) getWidth() * span()); }
    float xAt(double t) const { return (float) ((t - viewStart) / span() * getWidth()); }
    DivineProcessor& proc; int& selected;
    double viewStart = 0, viewLen = 0, anchor = 0, grabStart = 0, grabEnd = 0;
    bool live = true;
    int dragging = -1, mode = 0; // 1 move, 2 left edge, 3 right edge, 4 new
    std::vector<Region> edit;
};

class CurveEditor : public juce::Component, public juce::SettableTooltipClient {
public:
    CurveEditor(DivineProcessor& p, int& sel) : proc(p), selected(sel) { setTooltip("Click: add point. Drag: move. Double or right click: delete."); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
private:
    juce::Point<float> toPx(CurvePoint p) const { auto b = getLocalBounds().toFloat().reduced(7); return { b.getX() + p.x * b.getWidth(), b.getBottom() - p.y * b.getHeight() }; }
    CurvePoint fromPx(juce::Point<float> q) const { auto b = getLocalBounds().toFloat().reduced(7); return { juce::jlimit(0.f, 1.f, (q.x - b.getX()) / b.getWidth()), juce::jlimit(0.f, 1.f, (b.getBottom() - q.y) / b.getHeight()) }; }
    DivineProcessor& proc; int& selected; int drag = -1;
};

class Tracks : public juce::Component {
public:
    explicit Tracks(DivineProcessor& p) : proc(p) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    int selected = 0;
private:
    int rowHeight() const { auto p = proc.getPreview(); return juce::jmin(28, getHeight() / juce::jmax(1, p ? p->count : 1)); }
    DivineProcessor& proc;
};

// Fixed 1100 x 800 design surface; the editor scales it to the window.
class MainView : public juce::Component, private juce::Timer {
public:
    explicit MainView(DivineProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void select(int slot);
    void rebuildPanel();
    void fillPresets();
    void choosePreset(int id);
    void savePreset();
    void managePreset();
    void openFile(bool sidechain);
    void createMenu();
    void renderPreview();
    void exportMenu();
    void startExport(int what);
    void say(const juce::String&);
    juce::File presetDir() const { return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("TheDivineTouch/Presets"); }

    DivineProcessor& proc;
    int selected = 0, shownType = -1;
    unsigned customMask = 0;
    juce::ComboBox presets, division;
    juce::TextButton prev { "<" }, next { ">" }, save { "SAVE" }, load { "LOAD" }, manage { "..." }, undoB { "UNDO" }, redoB { "REDO" },
        autoB { "AUTO" }, bypass { "MASTER BYPASS" }, mode { "LIVE INPUT" }, open { "OPEN AUDIO" }, play { "PLAY" }, loop { "LOOP" },
        clear { "CLEAR REGIONS" }, zoomIn { "+" }, zoomOut { "-" }, fitB { "FIT" }, exportB { "EXPORT STEMS" },
        create { "+ CREATE" }, on { "ON" }, left { "<" }, right { ">" }, dup { "DUPLICATE" }, reset { "RESET" }, remove { "REMOVE" },
        custom { "IN CUSTOM CHAIN" }, scFile { "SIDECHAIN FILE" }, render { "RENDER TRACKS" }, exportTrack { "EXPORT TRACK" };
    std::array<juce::TextButton, kSlots> slotButtons;
    std::array<juce::TextButton, 4> divButtons;
    std::array<juce::TextButton, 8> shapes;
    juce::ComboBox bits, rate;
    Waveform wave; CurveEditor curve; Tracks tracks;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> knobAtt;
    juce::OwnedArray<juce::ParameterAttachment> comboAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt, autoAtt, bypassAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> dialog;
    std::unique_ptr<juce::Thread> job;
    juce::Array<juce::File> userFiles;
    juce::String message;
    juce::uint32 messageUntil = 0;
};
}

class DivineEditor : public juce::AudioProcessorEditor {
public:
    explicit DivineEditor(DivineProcessor&);
    ~DivineEditor() override { setLookAndFeel(nullptr); }
    void resized() override;
private:
    tdt::Look look;
    std::unique_ptr<tdt::MainView> view;
    juce::TooltipWindow tips { this, 600 };
};
