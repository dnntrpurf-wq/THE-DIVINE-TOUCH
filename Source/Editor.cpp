#include "Editor.h"
using namespace tdt;

Look::Look() {
    setColour(juce::TextButton::buttonColourId, col::graphite);
    setColour(juce::TextButton::buttonOnColourId, col::violet);
    setColour(juce::TextButton::textColourOffId, col::silver);
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    setColour(juce::ComboBox::backgroundColourId, col::graphite);
    setColour(juce::ComboBox::outlineColourId, col::violet.withAlpha(.35f));
    setColour(juce::PopupMenu::backgroundColourId, col::graphite);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, col::violet);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
}
void Look::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) {
    const auto b = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4);
    const float r = juce::jmin(b.getWidth(), b.getHeight()) / 2, a = a0 + pos * (a1 - a0);
    const auto c = b.getCentre();
    juce::Path track, val;
    track.addCentredArc(c.x, c.y, r, r, 0, a0, a1, true); val.addCentredArc(c.x, c.y, r, r, 0, a0, a, true);
    g.setColour(col::silver.withAlpha(.15f)); g.strokePath(track, juce::PathStrokeType(3));
    g.setColour(col::cyan); g.strokePath(val, juce::PathStrokeType(3));
    g.setGradientFill({ col::silver, c.x - r, c.y - r, col::graphite, c.x + r * .6f, c.y + r * .6f, false });
    g.fillEllipse(juce::Rectangle<float>(r * 1.45f, r * 1.45f).withCentre(c));
    g.setColour(col::obsidian);
    g.drawLine({ c.getPointOnCircumference(r * .2f, a), c.getPointOnCircumference(r * .65f, a) }, 2.5f);
}
void Look::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(.5f);
    const auto c = over || down ? base.brighter(down ? .3f : .15f) : base;
    g.setGradientFill({ c.brighter(.12f), 0, 0, c.darker(.2f), 0, r.getBottom(), false });
    g.fillRoundedRectangle(r, 6);
    g.setColour((b.getToggleState() ? col::cyan : col::silver).withAlpha(b.getToggleState() ? .8f : .18f));
    g.drawRoundedRectangle(r, 6, 1);
}

double Waveform::length() const {
    auto a = proc.getAudio();
    return a != nullptr ? juce::jmax(0.01, a->original.getNumSamples() / a->sr) : 1.0;
}
void Waveform::zoomBy(double factor, double at) {
    if (at < 0) at = viewStart + span() / 2;
    const double old = span(), len = juce::jlimit(juce::jmin(0.05, length()), length(), old * factor);
    viewStart = juce::jlimit(0.0, length() - len, at - (at - viewStart) * len / old);
    viewLen = len; repaint();
}
void Waveform::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (e.mods.isCtrlDown() || e.mods.isCommandDown()) zoomBy(w.deltaY > 0 ? 0.8 : 1.25, timeAt((float) e.x));
    else { viewStart = juce::jlimit(0.0, juce::jmax(0.0, length() - span()), viewStart - (w.deltaY + w.deltaX) * span() * .25); repaint(); }
}
void Waveform::paint(juce::Graphics& g) {
    g.fillAll(col::obsidian);
    auto a = proc.getAudio();
    if (a == nullptr || ! proc.fileMode.load()) {
        g.setColour(col::silver.withAlpha(.6f));
        g.drawText(proc.fileMode.load() ? "AUDIO FILE MODE: press OPEN AUDIO (or drop a WAV here)" : "LIVE INPUT MODE: processing audio from the host. Switch to AUDIO FILE to edit regions.",
                   getLocalBounds(), juce::Justification::centred);
        return;
    }
    const int top = 20, h = getHeight() - top;
    g.setFont(11);
    double step = 0.01;
    for (int i = 0; span() / step > 12; ++i) step *= i % 3 == 1 ? 2.5 : 2.0;
    for (double t = std::ceil(viewStart / step) * step; t <= viewStart + span(); t += step) {
        g.setColour(col::silver.withAlpha(.12f)); g.drawVerticalLine((int) xAt(t), 0, (float) getHeight());
        g.setColour(col::silver.withAlpha(.6f)); g.drawText(juce::String(t, step < 1 ? 2 : 0) + "s", (int) xAt(t) + 3, 2, 60, 14, juce::Justification::left);
    }
    const auto regions = dragging >= 0 ? edit : proc.getRegions();
    for (auto& r : regions) {
        const auto c = col::slot(r.slot);
        const juce::Rectangle<float> box(xAt(r.start), (float) top, xAt(r.end) - xAt(r.start), (float) h);
        g.setColour(c.withAlpha(r.slot == selected ? .22f : .1f)); g.fillRect(box);
        g.setColour(c); g.fillRect(box.withHeight(3)); g.drawRect(box, r.slot == selected ? 1.5f : .5f);
        g.drawText(typeName(proc.slot(r.slot).type), box.toNearestInt().reduced(4, 6), juce::Justification::topLeft);
    }
    const int chans = a->original.getNumChannels(), n = a->original.getNumSamples();
    for (int x = 0; x < getWidth(); ++x) {
        const double t = timeAt((float) x);
        const int i0 = juce::jlimit(0, n - 1, (int) (t * a->sr));
        const int len = juce::jlimit(1, n - i0, (int) (span() / getWidth() * a->sr));
        juce::Colour c = col::silver.withAlpha(.65f);
        for (auto& r : regions) if (t >= r.start && t < r.end) { c = col::slot(r.slot); break; }
        g.setColour(c);
        for (int ch = 0; ch < chans; ++ch) {
            const auto mm = a->original.findMinMax(ch, i0, len);
            const float mid = top + h * (ch + .5f) / chans, amp = h * .46f / chans;
            g.drawVerticalLine(x, mid - juce::jlimit(-1.f, 1.f, mm.getEnd()) * amp, mid - juce::jlimit(-1.f, 1.f, mm.getStart()) * amp + 1);
        }
    }
    g.setColour(juce::Colours::white); g.drawVerticalLine((int) xAt(proc.playPos.load()), 0, (float) getHeight());
}
void Waveform::mouseDown(const juce::MouseEvent& e) {
    dragging = -1;
    if (proc.getAudio() == nullptr || ! proc.fileMode.load()) return;
    const double t = timeAt((float) e.x);
    if (e.y < 20) { proc.playPos = t; repaint(); return; }
    edit = proc.getRegions();
    proc.undo.beginNewTransaction("Region");
    int hit = -1;
    for (int i = 0; i < (int) edit.size(); ++i)
        if (e.x >= xAt(edit[(size_t) i].start) - 5 && e.x <= xAt(edit[(size_t) i].end) + 5)
            if (hit < 0 || edit[(size_t) i].slot == selected) hit = i;
    if (e.mods.isPopupMenu()) {
        if (hit >= 0) { edit.erase(edit.begin() + hit); proc.setRegions(edit); repaint(); }
        return;
    }
    if (hit >= 0) {
        auto& r = edit[(size_t) hit];
        dragging = hit;
        mode = std::abs(e.x - xAt(r.start)) < 7 ? 2 : std::abs(e.x - xAt(r.end)) < 7 ? 3 : 1;
        grabStart = r.start; grabEnd = r.end; selected = r.slot;
    } else {
        if (proc.slot(selected).type == Empty) return;
        edit.push_back({ t, t, selected });
        dragging = (int) edit.size() - 1; mode = 4;
    }
    anchor = t;
}
void Waveform::mouseDrag(const juce::MouseEvent& e) {
    if (dragging < 0) return;
    const double t = timeAt((float) e.x);
    auto& r = edit[(size_t) dragging];
    if (mode == 1) { const double d = juce::jlimit(-grabStart, length() - grabEnd, t - anchor); r.start = grabStart + d; r.end = grabEnd + d; }
    else if (mode == 2) r.start = juce::jmin(t, r.end - .01);
    else if (mode == 3) r.end = juce::jmax(t, r.start + .01);
    else { r.start = juce::jmin(anchor, t); r.end = juce::jmax(anchor, t); }
    repaint();
}
void Waveform::mouseUp(const juce::MouseEvent&) {
    if (dragging < 0) return;
    const auto r = edit[(size_t) dragging];
    if (r.end - r.start < .02) { // a click: play from here
        edit.erase(edit.begin() + dragging); proc.playPos = anchor; proc.loopStart = 0; proc.loopEnd = 0;
    } else {
        proc.loopStart = r.start; proc.loopEnd = r.end; proc.playPos = r.start;
        proc.set(pid("on", r.slot), 1);
    }
    dragging = -1;
    proc.setRegions(edit); repaint();
}

void CurveEditor::paint(juce::Graphics& g) {
    g.setColour(col::obsidian); g.fillRoundedRectangle(getLocalBounds().toFloat(), 6);
    g.setColour(col::silver.withAlpha(.1f));
    for (int i = 1; i < 4; ++i) g.drawVerticalLine(getWidth() * i / 4, 0, (float) getHeight());
    const float smooth = proc.value(pid(selected, 9));
    const auto table = makeTable(proc.curvePoints(selected), toReal(paramsFor(Sidechain)[9], smooth));
    juce::Path p;
    for (int i = 0; i < kCurve; ++i) {
        const auto q = toPx({ (float) i / (kCurve - 1), table[(size_t) i] });
        if (i == 0) p.startNewSubPath(q); else p.lineTo(q);
    }
    g.setColour(col::ice); g.strokePath(p, juce::PathStrokeType(2.5f));
    g.setColour(juce::Colours::white);
    for (auto& pt : proc.curvePoints(selected)) g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(toPx(pt)));
}
void CurveEditor::mouseDown(const juce::MouseEvent& e) {
    auto pts = proc.curvePoints(selected);
    proc.undo.beginNewTransaction("Curve");
    drag = -1;
    for (int i = 0; i < (int) pts.size(); ++i)
        if (toPx(pts[(size_t) i]).getDistanceFrom(e.position) < 10) drag = i;
    if (e.mods.isPopupMenu()) {
        if (drag >= 0 && pts.size() > 2) { pts.erase(pts.begin() + drag); proc.setCurvePoints(selected, pts); }
        drag = -1;
    } else if (drag < 0 && pts.size() < 32) {
        const auto n = fromPx(e.position);
        auto it = std::find_if(pts.begin(), pts.end(), [&](auto& q) { return q.x > n.x; });
        drag = (int) (it - pts.begin());
        pts.insert(it, n); proc.setCurvePoints(selected, pts);
    }
    repaint();
}
void CurveEditor::mouseDrag(const juce::MouseEvent& e) {
    auto pts = proc.curvePoints(selected);
    if (drag < 0 || drag >= (int) pts.size()) return;
    auto n = fromPx(e.position);
    n.x = juce::jlimit(drag > 0 ? pts[(size_t) drag - 1].x : 0.f, drag + 1 < (int) pts.size() ? pts[(size_t) drag + 1].x : 1.f, n.x);
    pts[(size_t) drag] = n;
    proc.setCurvePoints(selected, pts); repaint();
}
void CurveEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    auto pts = proc.curvePoints(selected);
    for (size_t i = 0; i < pts.size() && pts.size() > 2; ++i)
        if (toPx(pts[i]).getDistanceFrom(e.position) < 10) { pts.erase(pts.begin() + (long) i); proc.setCurvePoints(selected, pts); break; }
    drag = -1; repaint();
}

void Tracks::paint(juce::Graphics& g) {
    g.fillAll(col::obsidian);
    auto p = proc.getPreview();
    if (p == nullptr) {
        g.setColour(col::silver.withAlpha(.5f));
        g.drawText("Audio 1: load a file, then press RENDER TRACKS to see and hear each effect", getLocalBounds(), juce::Justification::centred);
        return;
    }
    const int rh = rowHeight(), x0 = 260;
    int longest = 1;
    for (int t = 0; t < p->count; ++t) longest = juce::jmax(longest, p->buf[(size_t) t].getNumSamples());
    g.setFont(12);
    for (int t = 0; t < p->count; ++t) {
        const int y = t * rh;
        const auto c = t == 0 ? col::silver : col::slot(p->slot[(size_t) t]);
        if (t == selected) { g.setColour(col::violet.withAlpha(.18f)); g.fillRect(0, y, getWidth(), rh); }
        g.setColour(c); g.drawText(p->name[(size_t) t], 6, y, 96, rh, juce::Justification::centredLeft);
        g.setColour(proc.trackMute[(size_t) t] ? col::magenta : col::graphite); g.fillRect(104, y + 2, 22, rh - 4);
        g.setColour(proc.trackSolo[(size_t) t] ? col::cyan : col::graphite); g.fillRect(130, y + 2, 22, rh - 4);
        g.setColour(juce::Colours::white); g.drawText("M", 104, y, 22, rh, juce::Justification::centred); g.drawText("S", 130, y, 22, rh, juce::Justification::centred);
        g.setColour(col::graphite); g.fillRect(162, y + rh / 2 - 2, 88, 4);
        g.setColour(c); g.fillRect(162, y + rh / 2 - 2, (int) (88 * proc.trackGain[(size_t) t] / 1.5f), 4);
        const auto& b = p->buf[(size_t) t];
        const int w = getWidth() - x0, per = juce::jmax(1, longest / juce::jmax(1, w));
        for (int x = 0; x < w; ++x) {
            const int i = x * per;
            if (i >= b.getNumSamples()) break;
            const float m = juce::jmin(1.f, b.getMagnitude(0, i, juce::jmin(per, b.getNumSamples() - i)));
            g.drawVerticalLine(x0 + x, y + rh / 2.f - m * rh * .45f, y + rh / 2.f + m * rh * .45f + 1);
        }
    }
    g.setColour(juce::Colours::white);
    g.drawVerticalLine(x0 + (int) (proc.playPos.load() * proc.engineRate() / longest * (getWidth() - x0)), 0, (float) (p->count * rh));
}
void Tracks::mouseDown(const juce::MouseEvent& e) {
    auto p = proc.getPreview();
    if (p == nullptr) return;
    const int t = e.y / juce::jmax(1, rowHeight());
    if (t >= p->count) return;
    selected = t;
    if (e.x >= 104 && e.x < 126) proc.trackMute[(size_t) t] = ! proc.trackMute[(size_t) t].load();
    else if (e.x >= 130 && e.x < 152) proc.trackSolo[(size_t) t] = ! proc.trackSolo[(size_t) t].load();
    else mouseDrag(e);
    repaint();
}
void Tracks::mouseDrag(const juce::MouseEvent& e) {
    if (e.getMouseDownX() >= 162 && e.getMouseDownX() <= 250) { proc.trackGain[(size_t) selected] = juce::jlimit(0.f, 1.5f, (e.x - 162) / 88.f * 1.5f); repaint(); }
}

MainView::MainView(DivineProcessor& p) : proc(p), wave(p, selected), curve(p, selected), tracks(p) {
    for (auto* c : std::initializer_list<juce::Component*> { &presets, &prev, &next, &save, &load, &manage, &undoB, &redoB, &autoB, &bypass,
            &mode, &open, &play, &loop, &clear, &zoomIn, &zoomOut, &fitB, &exportB, &create, &on, &left, &right, &dup, &reset, &remove,
            &custom, &scFile, &render, &exportTrack, &wave, &curve, &tracks, &bits, &rate })
        addAndMakeVisible(c);
    for (int i = 0; i < kSlots; ++i) { addChildComponent(slotButtons[(size_t) i]); slotButtons[(size_t) i].onClick = [this, i] { select(i); }; }
    const char* divs[] = { "1/8", "1/4", "1/2", "1/1" };
    for (int i = 0; i < 4; ++i) {
        auto& b = divButtons[(size_t) i];
        b.setButtonText(divs[i]); addChildComponent(b);
        b.onClick = [this, i] { proc.undo.beginNewTransaction(); proc.set(pid(selected, 7), i / 3.f); };
    }
    const char* shapeNames[] = { "Duck", "Ramp up", "Ramp down", "Triangle", "Gate", "Late", "Double", "Steps" };
    for (int i = 0; i < 8; ++i) {
        auto& b = shapes[(size_t) i];
        b.setButtonText(shapeNames[i]); addChildComponent(b);
        b.onClick = [this, i] {
            const std::vector<std::vector<CurvePoint>> s = { defaultCurve(), { {0,0},{1,1} }, { {0,1},{1,0} }, { {0,0},{.5f,1},{1,0} },
                { {0,0},{.5f,0},{.5f,1},{1,1} }, { {0,0},{.6f,.1f},{1,1} }, { {0,0},{.4f,1},{.5f,0},{.9f,1},{1,1} },
                { {0,0},{.25f,0},{.25f,.33f},{.5f,.33f},{.5f,.66f},{.75f,.66f},{.75f,1},{1,1} } };
            proc.undo.beginNewTransaction("Shape"); proc.setCurvePoints(selected, s[(size_t) i]); curve.repaint();
        };
    }
    autoB.setClickingTogglesState(true); bypass.setClickingTogglesState(true); on.setClickingTogglesState(true);
    autoB.setTooltip("Auto gain match: keeps the output loudness close to the input (+/-12 dB).");
    bypass.setTooltip("Bypasses the whole chain; settings are kept.");
    mode.setTooltip("LIVE INPUT processes the host signal. AUDIO FILE plays and edits an imported file.");
    exportB.setTooltip("Render WAV files offline from the loaded audio file.");
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, "auto", autoB);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, "bypass", bypass);
    bits.addItemList({ "16-bit", "24-bit", "32-bit float" }, 1); bits.setSelectedId(2);
    rate.addItemList({ "Original rate", "44.1 kHz", "48 kHz", "88.2 kHz", "96 kHz" }, 1); rate.setSelectedId(1);

    prev.onClick = [this] { const int i = factoryPresetNames().indexOf(proc.currentPreset), n = factoryPresetNames().size(); proc.applyFactory(i < 0 ? n - 1 : (i + n - 1) % n); fillPresets(); };
    next.onClick = [this] { const int i = factoryPresetNames().indexOf(proc.currentPreset), n = factoryPresetNames().size(); proc.applyFactory((i + 1) % n); fillPresets(); };
    presets.onChange = [this] { choosePreset(presets.getSelectedId()); };
    save.onClick = [this] { savePreset(); };
    load.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>("Load preset", presetDir(), "*.tdtpreset");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            auto xml = juce::parseXML(f);
            if (xml == nullptr || ! proc.applyState(*xml)) say("Invalid preset file."); else fillPresets();
        });
    };
    manage.onClick = [this] { managePreset(); };
    undoB.onClick = [this] { proc.undo.undo(); };
    redoB.onClick = [this] { proc.undo.redo(); };
    mode.onClick = [this] { proc.fileMode = ! proc.fileMode.load(); proc.playing = false; proc.previewMode = false; wave.fit(); };
    open.onClick = [this] { openFile(false); };
    scFile.onClick = [this] { openFile(true); };
    play.onClick = [this] {
        if (proc.getAudio() == nullptr) { say("Load an audio file first."); return; }
        proc.fileMode = true; proc.playing = ! proc.playing.load();
    };
    loop.setClickingTogglesState(true); loop.setToggleState(proc.looping.load(), juce::dontSendNotification);
    loop.onClick = [this] { proc.looping = loop.getToggleState(); };
    clear.onClick = [this] { proc.undo.beginNewTransaction(); proc.setRegions({}); proc.loopStart = 0; proc.loopEnd = 0; };
    zoomIn.onClick = [this] { wave.zoomBy(.5); };
    zoomOut.onClick = [this] { wave.zoomBy(2); };
    fitB.onClick = [this] { wave.fit(); };
    create.onClick = [this] { createMenu(); };
    left.onClick = [this] { if (selected > 0) { proc.undo.beginNewTransaction(); proc.swapSlots(selected, selected - 1); select(selected - 1); } };
    right.onClick = [this] { if (selected + 1 < kSlots && proc.slot(selected + 1).type != Empty) { proc.undo.beginNewTransaction(); proc.swapSlots(selected, selected + 1); select(selected + 1); } };
    dup.onClick = [this] { proc.undo.beginNewTransaction(); proc.duplicateSlot(selected); };
    reset.onClick = [this] {
        proc.undo.beginNewTransaction();
        auto s = makeSlot(proc.slot(selected).type); s.on = proc.slot(selected).on;
        proc.setSlot(selected, s); proc.setCurvePoints(selected, defaultCurve());
    };
    remove.onClick = [this] { proc.undo.beginNewTransaction(); proc.removeSlot(selected); select(juce::jmax(0, selected - 1)); };
    custom.onClick = [this] { customMask ^= 1u << selected; };
    render.onClick = [this] { renderPreview(); };
    exportB.onClick = [this] { exportMenu(); };
    exportTrack.onClick = [this] {
        auto pv = proc.getPreview();
        if (pv == nullptr || tracks.selected >= pv->count) { say("Render the tracks first."); return; }
        startExport(tracks.selected == 0 ? -1 : pv->slot[(size_t) tracks.selected]);
    };
    fillPresets(); select(0); startTimerHz(30);
    if (proc.restoreError.isNotEmpty()) { say(proc.restoreError); proc.restoreError.clear(); }
}

void MainView::say(const juce::String& t) { message = t; messageUntil = juce::Time::getMillisecondCounter() + 6000; repaint(); }
void MainView::select(int i) { selected = i; shownType = -1; rebuildPanel(); }

void MainView::rebuildPanel() {
    const int type = proc.slot(selected).type;
    if (type == shownType) return;
    shownType = type;
    knobAtt.clear(); comboAtt.clear(); knobs.clear(); combos.clear(); labels.clear(); onAtt.reset();
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, pid("on", selected), on);
    const bool sc = type == Sidechain;
    curve.setVisible(sc); scFile.setVisible(sc);
    for (auto& b : divButtons) b.setVisible(sc);
    for (auto& b : shapes) b.setVisible(sc);
    if (type == Empty) { repaint(); return; }
    const auto desc = paramsFor(type);
    int cell = 0;
    auto place = [&](juce::Component& c, const juce::String& name) {
        const int cols = sc ? 6 : 8, w = sc ? 82 : 100, x = 20 + (cell % cols) * w, y = 442 + (cell / cols) * 88;
        auto* l = labels.add(new juce::Label({}, name));
        l->setJustificationType(juce::Justification::centred); l->setFont(juce::Font(juce::FontOptions(11.f)));
        addAndMakeVisible(l); l->setBounds(x, y, w - 4, 14);
        addAndMakeVisible(c); ++cell;
        return juce::Rectangle<int>(x, y + 14, w - 4, 70);
    };
    auto addKnob = [&](const juce::String& id, const juce::String& name, const ParamDesc& d, bool percent) {
        auto* s = knobs.add(new juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
        s->setBounds(place(*s, name));
        s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 16);
        knobAtt.add(new juce::AudioProcessorValueTreeState::SliderAttachment(proc.apvts, id, *s));
        s->textFromValueFunction = [d, percent](double n) {
            const float v = toReal(d, (float) n);
            if (percent) return juce::String(juce::roundToInt(v * 100)) + "%";
            return juce::String(v, std::abs(d.hi - d.lo) > 50 ? 0 : 2);
        };
        s->valueFromTextFunction = [d, percent](const juce::String& t) { return (double) toNorm(d, percent ? t.getFloatValue() / 100 : t.getFloatValue()); };
        s->updateText();
        s->onDragStart = [this] { proc.undo.beginNewTransaction(); };
    };
    for (int i = 0; i < (int) desc.size(); ++i) {
        const auto& d = desc[(size_t) i];
        if (sc && i == 7) continue; // division uses the buttons
        if (d.choices != nullptr) {
            auto* c = combos.add(new juce::ComboBox());
            c->addItemList(juce::StringArray::fromTokens(d.choices, "|", ""), 1);
            c->setBounds(place(*c, d.name).withHeight(26).translated(0, 14));
            auto* a = comboAtt.add(new juce::ParameterAttachment(*proc.apvts.getParameter(pid(selected, i)),
                [c, d](float n) { c->setSelectedId(1 + (int) std::round(toReal(d, n) - d.lo), juce::dontSendNotification); }, &proc.undo));
            c->onChange = [a, c, d] { a->setValueAsCompleteGesture(toNorm(d, d.lo + (float) (c->getSelectedId() - 1))); };
            a->sendInitialUpdate();
        } else
            addKnob(pid(selected, i), d.name, d, d.lo == 0 && d.hi <= 1.f && d.hi > .9f ? true : juce::String(d.name) == "LARGO");
    }
    addKnob(pid("mix", selected), "Dry / Wet", ParamDesc { "Mix", 0, 1, 1, nullptr }, true);
    repaint();
}

void MainView::resized() {
    presets.setBounds(312, 14, 196, 30); prev.setBounds(282, 14, 28, 30); next.setBounds(510, 14, 28, 30);
    save.setBounds(546, 14, 52, 30); load.setBounds(602, 14, 52, 30); manage.setBounds(658, 14, 30, 30);
    undoB.setBounds(704, 14, 56, 30); redoB.setBounds(764, 14, 56, 30); autoB.setBounds(874, 14, 60, 30); bypass.setBounds(940, 14, 146, 30);
    int x = 14;
    for (auto& [c, w] : std::initializer_list<std::pair<juce::Component*, int>> { { &mode, 100 }, { &open, 100 }, { &play, 70 }, { &loop, 60 },
            { &clear, 120 }, { &zoomOut, 30 }, { &zoomIn, 30 }, { &fitB, 40 } }) { c->setBounds(x, 62, w, 28); x += w + 6; }
    bits.setBounds(720, 62, 100, 28); rate.setBounds(826, 62, 120, 28); exportB.setBounds(952, 62, 134, 28);
    wave.setBounds(14, 96, 1072, 244);
    on.setBounds(204, 402, 48, 26); left.setBounds(258, 402, 30, 26); right.setBounds(292, 402, 30, 26); dup.setBounds(328, 402, 90, 26);
    reset.setBounds(424, 402, 64, 26); remove.setBounds(494, 402, 74, 26); custom.setBounds(574, 402, 130, 26); scFile.setBounds(710, 402, 130, 26);
    curve.setBounds(520, 436, 566, 106);
    for (int i = 0; i < 8; ++i) shapes[(size_t) i].setBounds(520 + i * 71, 546, 68, 22);
    for (int i = 0; i < 4; ++i) divButtons[(size_t) i].setBounds(862 + i * 56, 402, 52, 26);
    render.setBounds(14, 622, 130, 26); exportTrack.setBounds(150, 622, 120, 26);
    tracks.setBounds(14, 654, 1072, 114);
}

void MainView::paint(juce::Graphics& g) {
    g.setGradientFill({ col::graphite, 0, 0, col::obsidian, 0, 800, false }); g.fillAll();
    g.setColour(juce::Colours::white); g.setFont(juce::Font(juce::FontOptions(20.f, juce::Font::bold)));
    g.drawText("THE DIVINE TOUCH", 14, 10, 260, 24, juce::Justification::left);
    g.setColour(col::cyan); g.setFont(10);
    g.drawText("PROD. ERR3ONTHEBEAT", 14, 34, 260, 12, juce::Justification::left);
    g.setColour(proc.value("bypass") > .5f ? col::magenta : col::cyan); g.fillEllipse(850, 24, 10, 10);
    g.setColour(col::violet.withAlpha(.08f)); g.fillRoundedRectangle(8, 394, 1084, 220, 10);
    g.setColour(col::slot(selected)); g.setFont(juce::Font(juce::FontOptions(18.f, juce::Font::bold)));
    g.drawText(juce::String(selected + 1) + ". " + typeName(proc.slot(selected).type), 20, 402, 180, 26, juce::Justification::left);
    g.setColour(col::silver.withAlpha(.5f)); g.setFont(11);
    g.drawText("\"GIVE EVERY VOCAL A DIVINE TOUCH.\"", 700, 624, 386, 22, juce::Justification::right);

    auto a = proc.getAudio();
    juce::String s;
    if (messageUntil > juce::Time::getMillisecondCounter()) s = message;
    else s << (a ? a->file.getFileName() + "  |  " + juce::String(a->sr / 1000, 1) + " kHz file, " + juce::String(a->bits) + "-bit" : juce::String("No file"))
           << "  |  engine " << juce::String(proc.engineRate() / 1000, 1) << " kHz  |  " << juce::String(proc.hostBpm(), 1) << " BPM  |  "
           << (proc.previewMode ? "PLAYING RENDERED TRACKS" : proc.fileMode ? "AUDIO FILE MODE" : "LIVE INPUT MODE") << "  |  v0.1.0";
    g.setColour(col::silver); g.setFont(12);
    g.drawText(s, 14, 776, 900, 18, juce::Justification::left);
    g.drawText("PROD. ERR3ONTHEBEAT", 914, 776, 172, 18, juce::Justification::right);
}

void MainView::timerCallback() {
    rebuildPanel();
    int used = 0;
    for (int i = 0; i < kSlots; ++i) if (proc.slot(i).type != Empty) used = i + 1;
    const int w = used > 0 ? juce::jmin(104, (966 / used) - 4) : 104;
    for (int i = 0; i < kSlots; ++i) {
        auto& b = slotButtons[(size_t) i];
        const auto s = proc.slot(i);
        int zones = 0;
        for (auto& r : proc.getRegions()) if (r.slot == i) ++zones;
        b.setVisible(i < used);
        b.setBounds(14 + i * (w + 4), 346, w, 42);
        b.setButtonText(juce::String(typeName(s.type)) + "\n" + (! s.on ? "OFF" : zones > 0 ? juce::String(zones) + " ZONE" : "ON"));
        b.setColour(juce::TextButton::buttonColourId, s.on ? col::slot(i).withAlpha(.35f) : col::graphite);
        b.setToggleState(i == selected, juce::dontSendNotification);
    }
    create.setBounds(14 + used * (w + 4), 346, 96, 42);
    const int div = juce::roundToInt(proc.value(pid(selected, 7)) * 3);
    for (int i = 0; i < 4; ++i) divButtons[(size_t) i].setToggleState(i == div, juce::dontSendNotification);
    custom.setToggleState(((customMask >> selected) & 1u) != 0, juce::dontSendNotification);
    mode.setButtonText(proc.fileMode ? "AUDIO FILE" : "LIVE INPUT");
    play.setButtonText(proc.playing ? "STOP" : "PLAY");
    wave.refresh(); curve.repaint(); tracks.repaint();
    repaint(0, 772, 1100, 28); repaint(840, 14, 30, 30); repaint(14, 400, 190, 30);
}

void MainView::fillPresets() {
    presets.clear(juce::dontSendNotification);
    presets.addSectionHeading("Factory");
    presets.addItemList(factoryPresetNames(), 1);
    userFiles = presetDir().findChildFiles(juce::File::findFiles, true, "*.tdtpreset");
    userFiles.sort();
    if (! userFiles.isEmpty()) presets.addSectionHeading("User");
    for (int i = 0; i < userFiles.size(); ++i)
        presets.addItem(userFiles[i].getRelativePathFrom(presetDir()).upToLastOccurrenceOf(".", false, false), 100 + i);
    presets.setTextWhenNothingSelected(proc.currentPreset);
    const int f = factoryPresetNames().indexOf(proc.currentPreset);
    if (f >= 0) presets.setSelectedId(f + 1, juce::dontSendNotification);
}
void MainView::choosePreset(int id) {
    if (id >= 100 && id - 100 < userFiles.size()) {
        const auto file = userFiles[id - 100];
        auto xml = juce::parseXML(file);
        if (xml == nullptr || ! proc.applyState(*xml)) say("Could not load preset.");
        else proc.currentPreset = file.getFileNameWithoutExtension();
    } else if (id > 0) proc.applyFactory(id - 1);
}
void MainView::savePreset() {
    presetDir().createDirectory();
    chooser = std::make_unique<juce::FileChooser>("Save preset (subfolders organise presets)", presetDir().getChildFile("My Preset.tdtpreset"), "*.tdtpreset");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc) {
            if (fc.getResult() == juce::File()) return;
            const auto f = fc.getResult().withFileExtension("tdtpreset");
            proc.currentPreset = f.getFileNameWithoutExtension();
            auto st = proc.apvts.copyState(); st.setProperty("preset", proc.currentPreset, nullptr);
            auto xml = st.createXml();
            if (xml == nullptr || ! xml->writeTo(f)) say("Could not save preset."); else { fillPresets(); say("Preset saved."); }
        });
}
void MainView::managePreset() {
    const int id = presets.getSelectedId();
    juce::File file;
    for (auto& f : userFiles) if (f.getFileNameWithoutExtension() == proc.currentPreset) file = f;
    if ((id > 0 && id < 100) || file == juce::File()) { say("Rename and delete apply to user presets. Select one first."); return; }
    dialog = std::make_unique<juce::AlertWindow>("Preset", file.getFileName(), juce::MessageBoxIconType::QuestionIcon, this);
    dialog->addTextEditor("name", file.getFileNameWithoutExtension(), "Name");
    dialog->addButton("Rename", 1); dialog->addButton("Delete", 2); dialog->addButton("Cancel", 0);
    addAndMakeVisible(*dialog); dialog->centreAroundComponent(this, dialog->getWidth(), dialog->getHeight());
    dialog->enterModalState(true, juce::ModalCallbackFunction::create([this, file](int r) {
        const auto name = juce::File::createLegalFileName(dialog->getTextEditorContents("name"));
        dialog->setVisible(false);
        if (r == 1 && name.isNotEmpty()) {
            const auto to = file.getSiblingFile(name + ".tdtpreset");
            if (to.existsAsFile() || ! file.moveFileTo(to)) say("Could not rename (name already in use?)."); else proc.currentPreset = name;
        } else if (r == 2) { if (file.moveToTrash() || file.deleteFile()) proc.currentPreset = "INIT"; else say("Could not delete."); }
        fillPresets();
    }), false);
}

void MainView::openFile(bool sidechain) {
    chooser = std::make_unique<juce::FileChooser>(sidechain ? "Sidechain key file" : "Open audio", juce::File(), proc.formats.getWildcardForAllFormats());
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, sidechain](const juce::FileChooser& fc) {
        if (fc.getResult() == juce::File()) return;
        const auto err = proc.loadAudio(fc.getResult(), sidechain);
        if (err.isNotEmpty()) say(err);
        else if (! sidechain) { proc.fileMode = true; wave.fit(); }
        else say("Sidechain file loaded: " + fc.getResult().getFileName());
    });
}
void MainView::createMenu() {
    juce::PopupMenu m;
    for (int t = Demon; t < NumTypes; ++t) m.addItem(t, juce::String("Add ") + typeName(t));
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(create), [this](int t) {
        if (t == 0) return;
        for (int i = 0; i < kSlots; ++i)
            if (proc.slot(i).type == Empty) { proc.undo.beginNewTransaction(); proc.addEffect(t); select(i); return; }
        say("The chain is full (10 effects).");
    });
}

void MainView::renderPreview() {
    auto a = proc.getAudio();
    if (a == nullptr) { say("Load an audio file first."); return; }
    if (proc.previewMode) { proc.previewMode = false; render.setButtonText("RENDER TRACKS"); proc.setPreview(nullptr); return; }
    const auto pr = proc.snapshot();
    auto side = proc.getSidechain();
    const juce::AudioBuffer<float>* key = side ? &side->engine : nullptr;
    auto pv = std::make_shared<Preview>();
    pv->buf[0].setSize(2, a->engine.getNumSamples());
    for (int c = 0; c < 2; ++c) pv->buf[0].copyFrom(c, 0, a->engine, juce::jmin(c, a->engine.getNumChannels() - 1), 0, a->engine.getNumSamples());
    pv->name[0] = "ORIGINAL"; pv->count = 1;
    for (int i = 0; i < kSlots; ++i) {
        if (! pr.slots[(size_t) i].on || pr.slots[(size_t) i].type == Empty) continue;
        const auto n = (size_t) pv->count++;
        renderStem(a->engine, proc.engineRate(), pr, StemMode::Solo, 1u << i, key, pv->buf[n]);
        pv->name[n] = typeName(pr.slots[(size_t) i].type); pv->slot[n] = i;
    }
    for (int t = 0; t < kTracks; ++t) { proc.trackMute[(size_t) t] = t == 0 && pv->count > 1; proc.trackSolo[(size_t) t] = false; proc.trackGain[(size_t) t] = 1.f; }
    proc.setPreview(pv); proc.previewMode = true; proc.fileMode = true; tracks.selected = 0;
    render.setButtonText("BACK TO LIVE FX");
}

void MainView::exportMenu() {
    juce::PopupMenu m;
    m.addItem(1, "All stems (dry, each effect solo, full, custom chain)");
    m.addItem(2, "All stems, wet-only per effect (processed minus dry)");
    m.addItem(3, "Full processed only"); m.addItem(4, "Dry original only");
    m.addItem(5, "Custom chain only", customMask != 0); m.addItem(6, "Selected effect, solo", proc.slot(selected).type != Empty);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(exportB), [this](int r) {
        if (r == 6) startExport(selected); else if (r > 0) startExport(-r - 1); // -2..-6
    });
}

namespace {
struct Item { juce::String name; StemMode mode; unsigned mask; };
struct ExportJob : juce::ThreadWithProgressWindow {
    ExportJob() : juce::ThreadWithProgressWindow("Exporting stems", true, true) {}
    juce::AudioBuffer<float> source, side; bool hasSide = false;
    double sr = 44100; int bits = 24; Project project; std::vector<Item> items; juce::File dir; juce::String base, error;
    std::function<void(const juce::String&)> done;
    void run() override {
        for (size_t i = 0; i < items.size() && ! threadShouldExit(); ++i) {
            setStatusMessage(items[i].name); setProgress((double) i / items.size());
            juce::AudioBuffer<float> out;
            if (! renderStem(source, sr, project, items[i].mode, items[i].mask, hasSide ? &side : nullptr, out, [this] { return threadShouldExit(); })) return;
            auto file = dir.getNonexistentChildFile(base + "_" + items[i].name, ".wav", false);
            const auto res = writeWav(file, out, sr, bits);
            if (res.failed()) { error = res.getErrorMessage(); return; }
        }
    }
    void threadComplete(bool cancelled) override {
        if (done) done(cancelled ? "Export cancelled." : error.isNotEmpty() ? "Export failed: " + error : "Export complete: " + dir.getFullPathName());
    }
};
}

// what >= 0: that slot solo; -1 dry; -2 all; -3 all wet-only; -4 full; -5 dry; -6 custom
void MainView::startExport(int what) {
    auto a = proc.getAudio();
    if (a == nullptr) { say("Load an audio file first."); return; }
    if (job != nullptr && job->isThreadRunning()) { say("An export is already running."); return; }
    chooser = std::make_unique<juce::FileChooser>("Export folder", a->file.getParentDirectory());
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, what, a](const juce::FileChooser& fc) {
        const auto dir = fc.getResult();
        if (dir == juce::File()) return;
        if (! dir.isDirectory() || ! dir.hasWriteAccess()) { say("Invalid export folder."); return; }
        auto j = std::make_unique<ExportJob>();
        const double rates[] = { a->sr, 44100, 48000, 88200, 96000 };
        j->sr = rates[juce::jlimit(0, 4, rate.getSelectedId() - 1)];
        const int depth[] = { 16, 24, 32 };
        j->bits = depth[juce::jlimit(0, 2, bits.getSelectedId() - 1)];
        j->source = resample(a->original, a->sr, j->sr);
        if (auto s = proc.getSidechain()) { j->side = resample(s->original, s->sr, j->sr); j->hasSide = true; }
        j->project = proc.snapshot(); j->dir = dir; j->base = a->file.getFileNameWithoutExtension();
        for (int i = 0; i < kSlots; ++i) {
            const auto& s = j->project.slots[(size_t) i];
            const bool wanted = what == i || ((what == -2 || what == -3) && s.on && s.type != Empty);
            if (s.on && s.type == Sidechain && (int) toReal(paramsFor(Sidechain)[6], s.p[6]) == 2 && ! j->hasSide)
                { say("This chain uses an external sidechain: load a SIDECHAIN FILE before exporting."); return; }
            if (wanted) j->items.push_back({ juce::String(typeName(s.type)) + "_" + juce::String(i + 1),
                                             what == -3 ? StemMode::WetOnly : StemMode::Solo, 1u << i });
        }
        if (what == -1 || what == -2 || what == -3 || what == -5) j->items.push_back({ "DRY_ORIGINAL", StemMode::Dry, 0 });
        if (what == -2 || what == -3 || what == -4) j->items.push_back({ "FULL_PROCESSED", StemMode::Full, 0 });
        if ((what == -2 || what == -3 || what == -6) && customMask != 0) j->items.push_back({ "CUSTOM_CHAIN", StemMode::Chain, customMask });
        juce::Component::SafePointer<MainView> safe(this);
j->done = [safe](const juce::String& t) { if (safe != nullptr) safe->say(t); };
        auto* raw = j.get(); job = std::move(j); raw->launchThread();
    });
}

DivineEditor::DivineEditor(DivineProcessor& p) : AudioProcessorEditor(p) {
    setLookAndFeel(&look);
    view = std::make_unique<tdt::MainView>(p);
    addAndMakeVisible(*view);
    setResizable(true, true);
    setResizeLimits(825, 600, 1980, 1440);
    getConstrainer()->setFixedAspectRatio(1100.0 / 800.0);
    setSize(1100, 800);
}
void DivineEditor::resized() {
    view->setBounds(0, 0, 1100, 800);
    view->setTransform(juce::AffineTransform::scale((float) getWidth() / 1100.f));
}
juce::AudioProcessorEditor* DivineProcessor::createEditor() { return new DivineEditor(*this); }
