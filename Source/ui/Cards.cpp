#include "Cards.h"

using namespace engine;
using namespace ui::col;

namespace ui
{
void GradientButton::paintButton (juce::Graphics& g, bool hl, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    // glow
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (juce::Colour (0xffb388ff).withAlpha (0.05f * (float) (4 - i) * (hl ? 1.6f : 1.0f)));
        g.fillRect (r.expanded ((float) i * 2.0f));
    }
    g.setGradientFill (juce::ColourGradient (pink, r.getX(), r.getY(), accent2, r.getRight(), r.getBottom(), false));
    g.fillRect (down ? r.reduced (0.5f) : r);
    g.setColour (juce::Colour (0xff12040b));
    g.setFont (condensed (13.0f, true));
    g.drawText (getButtonText().toUpperCase(), getLocalBounds(), juce::Justification::centred);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (panel.withAlpha (0.93f)); g.fillRect (r);
    g.setColour (line); g.drawRect (r, 1.0f);
}

void drawLabel (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c); g.setFont (condensed (11.5f, true));
    g.drawText (t.toUpperCase(), r, juce::Justification::centredLeft);
}
}

static void computePeaks (const SampleData& d, int cols, std::vector<float>& out)
{
    out.assign ((size_t) cols * 2, 0.0f);
    const int n = d.audio.getNumSamples();
    if (n < 1 || cols < 1) return;
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) ((long long) c * n / cols), b = std::max (a + 1, (int) ((long long) (c + 1) * n / cols));
        float lo = 0, hi = 0;
        for (int ch = 0; ch < d.audio.getNumChannels(); ++ch)
        {
            const float* x = d.audio.getReadPointer (ch);
            const int step = std::max (1, (b - a) / 64);
            for (int i = a; i < b; i += step) { lo = std::min (lo, x[i]); hi = std::max (hi, x[i]); }
        }
        out[(size_t) c * 2] = lo; out[(size_t) c * 2 + 1] = hi;
    }
}

// ============================================================================
SelectedCard::SelectedCard (PluginProcessor& p) : proc (p)
{
    for (auto* c : { &prev, &next, &fav, &edit }) addAndMakeVisible (c);
    for (auto* s : { &sBright, &sPunch, &sLonger }) addAndMakeVisible (s);
    sBright.label = "Brighter"; sPunch.label = "Punchier"; sLonger.label = "Longer"; sBright.bipolar = true; sPunch.bipolar = true;
    sBright.setTooltip ("Tilt the tone: darker ... brighter"); sPunch.setTooltip ("Soften or sharpen the attack"); sLonger.setTooltip ("Shorten or lengthen the tail");
    prev.setTooltip ("Previous similar sound"); next.setTooltip ("Next similar sound");
    prev.onClick = [this] { proc.stepSimilar (proc.selectedSlot, -1, proc.filter); proc.audition (proc.selectedSlot); };
    next.onClick = [this] { proc.stepSimilar (proc.selectedSlot, 1, proc.filter); proc.audition (proc.selectedSlot); };
    fav.setClickingTogglesState (true);
    fav.onClick = [this] { const int i = proc.getSlotSample (proc.selectedSlot); if (i >= 0) proc.library->setFavourite (i, fav.getToggleState()); };
    edit.onClick = [this] { if (onOpenEditor) onOpenEditor(); };
    edit.setTooltip ("All the sound settings: volume, pan, pitch, envelope, sends...");
    refresh();
}

void SelectedCard::attach()
{
    const int s = proc.selectedSlot;
    if (s == attachedSlot) return;
    attachedSlot = s;
    brightAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, slotId (s, "tone"), sBright);
    punchAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, slotId (s, "trans"), sPunch);
    longerAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, slotId (s, "decay"), sLonger);
}

void SelectedCard::resized()
{
    auto r = getLocalBounds().reduced (14, 12);
    auto top = r.removeFromTop (22);
    edit.setBounds (top.removeFromRight (92));
    r.removeFromTop (46);
    wave = r.removeFromTop (58);
    r.removeFromTop (8);
    auto row = r.removeFromTop (22);
    fav.setBounds (row.removeFromRight (40)); row.removeFromRight (4);
    next.setBounds (row.removeFromRight (26)); row.removeFromRight (4);
    prev.setBounds (row.removeFromRight (26));
    r.removeFromTop (6);
    for (auto* s : { &sBright, &sPunch, &sLonger }) { s->setBounds (r.removeFromTop (20)); r.removeFromTop (5); }
}

void SelectedCard::refresh()
{
    attach();
    const int idx = proc.getSlotSample (proc.selectedSlot);
    fav.setToggleState (idx >= 0 && proc.library->isFavourite (idx), juce::dontSendNotification);
    const bool locked = proc.laneLocked (proc.selectedSlot);
    prev.setEnabled (! locked); next.setEnabled (! locked);
    const auto c = idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim;
    for (auto* s : { &sBright, &sPunch, &sLonger }) s->setColour (juce::Slider::trackColourId, c);
    repaint();
}

void SelectedCard::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (juce::File (f).existsAsFile() && proc.setSlotSampleFromFile (proc.selectedSlot, juce::File (f))) break;
    repaint();
}

void SelectedCard::paint (juce::Graphics& g)
{
    ui::drawPanel (g, getLocalBounds().toFloat());
    const int s = proc.selectedSlot;
    const int idx = proc.getSlotSample (s);
    const auto c = idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim;
    ui::drawLabel (g, "Selected  /  lane " + juce::String (s + 1), juce::Rectangle<float> (14, 12, 170, 22));
    g.setColour (c); g.fillRect (14.0f, 42.0f, 4.0f, 32.0f);
    g.setColour (bright); g.setFont (ui::font (19.0f, true));
    g.drawText (proc.getSlotSampleName (s), juce::Rectangle<float> (26, 38, (float) getWidth() - 40, 22), juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (ui::condensed (12.0f));
    if (idx >= 0)
    {
        const auto& si = proc.library->info (idx);
        g.drawText (juce::String (typeLabel (si.type)).toUpperCase() + "   " + (si.user ? "YOUR SAMPLE" : "FACTORY") + "   " + juce::String (si.length, 2) + " S", juce::Rectangle<float> (26, 60, (float) getWidth() - 40, 14), juce::Justification::centredLeft);
    }
    // waveform
    auto w = wave.toFloat();
    g.setColour (panelHi); g.fillRect (w);
    auto d = proc.engine.getSlotSample (s);
    if (d != nullptr)
    {
        if (d.get() != peaksFor || (int) peaks.size() != wave.getWidth() * 2) { peaksFor = d.get(); computePeaks (*d, wave.getWidth(), peaks); }
        const float mid = w.getCentreY(), hh = w.getHeight() * 0.5f - 3.0f;
        for (int x = 0; x < wave.getWidth(); ++x)
        {
            const float lo = peaks[(size_t) x * 2], hi = peaks[(size_t) x * 2 + 1];
            g.setColour (c.withAlpha (0.22f)); g.fillRect (w.getX() + x, mid - hi * hh * 1.0f - 1.0f, 1.0f, (hi - lo) * hh + 3.0f);
            g.setColour (c.withAlpha (0.9f)); g.fillRect (w.getX() + x, mid - hi * hh, 1.0f, std::max (1.0f, (hi - lo) * hh));
        }
    }
    else { g.setColour (dim); g.setFont (ui::font (12.0f)); g.drawText ("drop a sound file here", wave, juce::Justification::centred); }
    g.setColour (line); g.drawRect (w, 1.0f);
    if (proc.laneLocked (s)) { g.setColour (accent); g.setFont (ui::condensed (11.0f, true)); g.drawText ("LOCKED", wave.reduced (6, 4), juce::Justification::topRight); }
}

// ============================================================================
ContextCard::ContextCard (PluginProcessor& p) : proc (p)
{
    const char* names[] = { "Region", "Beatbox", "Morph", "Slice" };
    for (int i = 0; i < 4; ++i)
    {
        auto c = std::make_unique<ui::Chip> (names[i]);
        c->setRadioGroupId (41); c->setClickingTogglesState (true); c->fontSize = 12.0f;
        c->onClick = [this, i] { if (tabChips[(size_t) i]->getToggleState()) showTab (i); };
        addAndMakeVisible (*c);
        tabChips.push_back (std::move (c));
    }
    const char* mn[] = { "Random", "Cycle", "Near", "Frozen" };
    const char* tips[] = { "A different sound from the region on every hit", "Walk through the region in order", "Mostly sounds near the middle of the region", "Same picks every bar (a pattern you can learn)" };
    for (int i = 0; i < 4; ++i)
    {
        auto c = std::make_unique<ui::Chip> (mn[i]);
        c->setRadioGroupId (42); c->setClickingTogglesState (true); c->setTooltip (tips[i]);
        c->onClick = [this, i] { if (modeChips[(size_t) i]->getToggleState()) proc.setRegionMode (proc.selectedSlot, i); };
        addChildComponent (*c);
        modeChips.push_back (std::move (c));
    }
    for (auto* c : { &clearRegion, &buildKit, &buildBeat, &fitTempo, &byHits, &byGrid, &grid8, &grid16, &shuffle, &mTime, &mSpec, &steerMap, &mOff })
        addChildComponent (c);
    addChildComponent (apply); addChildComponent (sens);
    for (auto* c : { &buildKit, &buildBeat, &fitTempo, &shuffle, &steerMap }) c->setClickingTogglesState (true);
    buildKit.setToggleState (true, juce::dontSendNotification); buildBeat.setToggleState (true, juce::dontSendNotification); fitTempo.setToggleState (true, juce::dontSendNotification);
    for (auto* c : { &byHits, &byGrid }) { c->setRadioGroupId (43); c->setClickingTogglesState (true); }
    for (auto* c : { &grid8, &grid16 }) { c->setRadioGroupId (44); c->setClickingTogglesState (true); }
    for (auto* c : { &mTime, &mSpec }) { c->setRadioGroupId (45); c->setClickingTogglesState (true); }
    byHits.setToggleState (true, juce::dontSendNotification); grid8.setToggleState (true, juce::dontSendNotification); mTime.setToggleState (true, juce::dontSendNotification);
    clearRegion.onClick = [this] { proc.clearRegion (proc.selectedSlot); };
    sens.setRange (0.0, 1.0, 0.01); sens.setValue (0.55, juce::dontSendNotification); sens.label = "Sensitivity";
    sens.setTooltip ("How many hits to find: more sensitive finds quieter hits");
    sens.onValueChange = [this] { proc.resliceRecording ((float) sens.getValue(), gridMode, gridDiv); repaint(); };
    byHits.onClick = [this] { gridMode = false; proc.resliceRecording ((float) sens.getValue(), false, gridDiv); repaint(); };
    byGrid.onClick = [this] { gridMode = true; proc.resliceRecording ((float) sens.getValue(), true, gridDiv); repaint(); };
    grid8.onClick = [this] { gridDiv = 8; if (gridMode) proc.resliceRecording ((float) sens.getValue(), true, 8); repaint(); };
    grid16.onClick = [this] { gridDiv = 16; if (gridMode) proc.resliceRecording ((float) sens.getValue(), true, 16); repaint(); };
    buildKit.setTooltip ("Give the lanes the sounds found in the recording"); buildBeat.setTooltip ("Write the recording's rhythm into the current pattern");
    fitTempo.setTooltip ("Squeeze the recording's bars to the host tempo and the 16-step grid");
    shuffle.setTooltip ("Nudge slices around by a step: a loose remix of the loop");
    apply.onClick = [this]
    {
        const bool loop = tab == slice;
        status = proc.applyRecording (loop ? true : buildKit.getToggleState(), loop ? true : buildBeat.getToggleState(), loop, fitTempo.getToggleState(), shuffle.getToggleState());
        repaint();
    };
    mTime.onClick = [this] { for (int s = 0; s < numSlots; ++s) if (proc.morphState[(size_t) s].on) proc.setMorph (s, proc.morphState[(size_t) s].id, proc.morphState[(size_t) s].w, 0); };
    mSpec.onClick = [this] { for (int s = 0; s < numSlots; ++s) if (proc.morphState[(size_t) s].on) proc.setMorph (s, proc.morphState[(size_t) s].id, proc.morphState[(size_t) s].w, 1); };
    mOff.onClick = [this] { proc.clearMorph (proc.selectedSlot); repaint(); };
    mOff.setTooltip ("Back to the lane's own sound");
    steerMap.setTooltip ("Drag on the map to steer the blend");
    steerMap.onClick = [this] { if (onTabChanged) onTabChanged (tab); };
    for (int k = 0; k < 3; ++k)
    {
        auto c = std::make_unique<ui::Chip> (juce::String::charToString ((juce::juce_wchar) ('A' + k)), accent2);
        c->setClickingTogglesState (true);
        c->setTooltip ("Click, then click a dot on the map to choose this corner");
        c->onClick = [this, k]
        {
            for (int j = 0; j < 3; ++j) if (j != k) anchorChips[(size_t) j]->setToggleState (false, juce::dontSendNotification);
            anchorTarget = anchorChips[(size_t) k]->getToggleState() ? k : -1;
            if (onTabChanged) onTabChanged (tab);
        };
        addChildComponent (*c);
        anchorChips[(size_t) k] = std::move (c);
    }
    tabChips[0]->setToggleState (true, juce::dontSendNotification);
    layoutTab();
}

void ContextCard::showTab (int t)
{
    tab = t;
    for (int i = 0; i < 4; ++i) tabChips[(size_t) i]->setToggleState (i == t, juce::dontSendNotification);
    if (t == morph) ensureMorph();
    layoutTab();
    if (onTabChanged) onTabChanged (tab);
    repaint();
}

void ContextCard::resized() { layoutTab(); }

void ContextCard::layoutTab()
{
    auto r = getLocalBounds().reduced (14, 12);
    auto tabs = r.removeFromTop (24);
    const int tw = (tabs.getWidth() - 9) / 4;
    for (auto& c : tabChips) { c->setBounds (tabs.removeFromLeft (tw)); tabs.removeFromLeft (3); }
    r.removeFromTop (10);
    for (auto* c : std::initializer_list<juce::Component*> { &clearRegion, &buildKit, &buildBeat, &fitTempo, &byHits, &byGrid, &grid8, &grid16, &shuffle, &mTime, &mSpec, &steerMap, &mOff, &apply, &sens })
        c->setVisible (false);
    for (auto& c : modeChips) c->setVisible (false);
    for (auto& c : anchorChips) c->setVisible (false);
    const int H = r.getHeight();
    if (tab == region)
    {
        r.removeFromTop (84);
        auto row = r.removeFromTop (24);
        const int w = (row.getWidth() - 9) / 4;
        for (auto& c : modeChips) { c->setBounds (row.removeFromLeft (w)); c->setVisible (true); row.removeFromLeft (3); }
        r.removeFromTop (10);
        clearRegion.setBounds (r.removeFromTop (24).removeFromLeft (110)); clearRegion.setVisible (true);
    }
    else if (tab == beatbox || tab == slice)
    {
        recRect = r.removeFromTop (110).toFloat();
        r.removeFromTop (8);
        if (tab == slice)
        {
            auto row = r.removeFromTop (22);
            byHits.setBounds (row.removeFromLeft (52)); row.removeFromLeft (3); byGrid.setBounds (row.removeFromLeft (52)); row.removeFromLeft (10);
            grid8.setBounds (row.removeFromLeft (44)); row.removeFromLeft (3); grid16.setBounds (row.removeFromLeft (44));
            for (auto* c : { &byHits, &byGrid, &grid8, &grid16 }) c->setVisible (true);
            r.removeFromTop (6);
        }
        sens.setBounds (r.removeFromTop (20)); sens.setVisible (true);
        r.removeFromTop (6);
        if (tab == beatbox)
        {
            auto row = r.removeFromTop (22);
            buildKit.setBounds (row.removeFromLeft (84)); row.removeFromLeft (4); buildBeat.setBounds (row.removeFromLeft (84));
            buildKit.setVisible (true); buildBeat.setVisible (true);
            r.removeFromTop (6);
            fitTempo.setBounds (r.removeFromTop (22).removeFromLeft (150)); fitTempo.setVisible (true);
        }
        else
        {
            auto row = r.removeFromTop (22);
            fitTempo.setBounds (row.removeFromLeft (150)); row.removeFromLeft (6); shuffle.setBounds (row.removeFromLeft (70));
            fitTempo.setVisible (true); shuffle.setVisible (true);
        }
        r.removeFromTop (10);
        apply.setButtonText (tab == beatbox ? "Build from recording" : "Spread slices to lanes");
        apply.setBounds (r.removeFromTop (32)); apply.setVisible (true);
    }
    else
    {
        auto tri = r.removeFromTop (214);
        (void) tri;
        r.removeFromTop (6);
        auto row = r.removeFromTop (22);
        mTime.setBounds (row.removeFromLeft (58)); row.removeFromLeft (3); mSpec.setBounds (row.removeFromLeft (70)); row.removeFromLeft (10);
        mOff.setBounds (row.removeFromRight (44));
        mTime.setVisible (true); mSpec.setVisible (true); mOff.setVisible (true);
        r.removeFromTop (8);
        auto row2 = r.removeFromTop (22);
        for (auto& c : anchorChips) { c->setBounds (row2.removeFromLeft (26)); c->setVisible (true); row2.removeFromLeft (3); }
        row2.removeFromLeft (8); steerMap.setBounds (row2.removeFromLeft (110)); steerMap.setVisible (true);
    }
    (void) H;
}

juce::Rectangle<float> ContextCard::triangleRect() const { return { 44.0f, 60.0f, (float) getWidth() - 88.0f, 190.0f }; }

juce::Point<float> ContextCard::vertex (int k) const
{
    auto t = triangleRect();
    if (k == 0) return { t.getCentreX(), t.getY() + 34 };
    if (k == 1) return { t.getX() + 6, t.getBottom() - 44 };
    return { t.getRight() - 6, t.getBottom() - 44 };
}

void ContextCard::ensureMorph()
{
    const int s = proc.selectedSlot;
    auto& lib = *proc.library;
    const int cur = proc.getSlotSample (s);
    if (cur < 0) return;
    if (anchors[0] < 0 || ! proc.morphState[(size_t) s].on)
    {
        const auto sim = lib.similar (cur, Filter(), 12);
        anchors[0] = cur;
        anchors[1] = sim.size() > 4 ? sim[4] : (sim.size() > 1 ? sim[1] : cur);
        anchors[2] = sim.size() > 9 ? sim[9] : (sim.size() > 2 ? sim[2] : cur);
    }
    if (onAnchorsChanged) onAnchorsChanged (anchors);
}

void ContextCard::setWeights (float a, float b, float c)
{
    const float sum = std::max (1.0e-4f, a + b + c);
    a /= sum; b /= sum; c /= sum;
    proc.setParam ("morph_a", a * 100.0f); proc.setParam ("morph_b", b * 100.0f); proc.setParam ("morph_c", c * 100.0f);
    const int s = proc.selectedSlot;
    if (! proc.morphState[(size_t) s].on)
    {
        std::array<juce::String, 3> ids;
        for (int k = 0; k < 3; ++k) ids[(size_t) k] = anchors[(size_t) k] >= 0 ? proc.library->info (anchors[(size_t) k]).id : juce::String();
        proc.setMorph (s, ids, { a, b, c }, mSpec.getToggleState() ? 1 : 0);
    }
}

void ContextCard::steerFromTriangle (juce::Point<float> p)
{
    // barycentric weights of p in the triangle
    const auto A = vertex (0), B = vertex (1), C = vertex (2);
    const float d = (B.y - C.y) * (A.x - C.x) + (C.x - B.x) * (A.y - C.y);
    float wa = ((B.y - C.y) * (p.x - C.x) + (C.x - B.x) * (p.y - C.y)) / d;
    float wb = ((C.y - A.y) * (p.x - C.x) + (A.x - C.x) * (p.y - C.y)) / d;
    float wc = 1.0f - wa - wb;
    wa = std::max (0.0f, wa); wb = std::max (0.0f, wb); wc = std::max (0.0f, wc);
    setWeights (wa, wb, wc);
    repaint();
}

void ContextCard::onMapSteer (juce::Point<float> world)
{
    auto& lib = *proc.library;
    float w[3] {};
    for (int k = 0; k < 3; ++k)
    {
        if (anchors[(size_t) k] < 0) continue;
        const auto& si = lib.info (anchors[(size_t) k]);
        const float d2 = juce::square (si.x - world.x) + juce::square (si.y - world.y);
        w[k] = 1.0f / (d2 + 0.0008f);
    }
    setWeights (w[0], w[1], w[2]);
    repaint();
}

void ContextCard::onMapPick (int idx)
{
    if (anchorTarget >= 0)
    {
        anchors[(size_t) anchorTarget] = idx;
        anchorChips[(size_t) anchorTarget]->setToggleState (false, juce::dontSendNotification);
        anchorTarget = -1;
        // re-bake with the new corner
        const int s = proc.selectedSlot;
        std::array<juce::String, 3> ids;
        for (int k = 0; k < 3; ++k) ids[(size_t) k] = anchors[(size_t) k] >= 0 ? proc.library->info (anchors[(size_t) k]).id : juce::String();
        proc.setMorph (s, ids, { proc.value ("morph_a") / 100.0f, proc.value ("morph_b") / 100.0f, proc.value ("morph_c") / 100.0f }, mSpec.getToggleState() ? 1 : 0);
        if (onAnchorsChanged) onAnchorsChanged (anchors);
        if (onTabChanged) onTabChanged (tab);
        repaint();
    }
}

void ContextCard::mouseDown (const juce::MouseEvent& e)
{
    if (tab == morph && triangleRect().expanded (6.0f).contains (e.position)) { steering = true; steerFromTriangle (e.position); }
}
void ContextCard::mouseDrag (const juce::MouseEvent& e) { if (steering) steerFromTriangle (e.position); }
void ContextCard::mouseUp (const juce::MouseEvent&) { steering = false; }

void ContextCard::onLasso (const std::vector<int>& items)
{
    proc.setRegion (proc.selectedSlot, items, proc.region[(size_t) proc.selectedSlot].on ? proc.region[(size_t) proc.selectedSlot].mode : 0);
    showTab (region);
}

void ContextCard::loadRecordingFile (const juce::File& f, bool asLoop)
{
    status.clear();
    if (proc.loadRecording (f, asLoop))
    {
        sens.setValue (proc.recording.sensitivity, juce::dontSendNotification);
        gridMode = false; byHits.setToggleState (true, juce::dontSendNotification);
        showTab (asLoop ? slice : beatbox);
    }
    else status = "Could not read that file";
    repaint();
}

void ContextCard::filesDropped (const juce::StringArray& files, int, int)
{
    dropHover = false;
    for (auto& f : files) if (juce::File (f).existsAsFile()) { loadRecordingFile (juce::File (f), tab == slice); break; }
}

void ContextCard::refresh()
{
    const auto& rg = proc.region[(size_t) proc.selectedSlot];
    if (rg.on) for (int i = 0; i < 4; ++i) modeChips[(size_t) i]->setToggleState (i == rg.mode, juce::dontSendNotification);
    const auto& ms = proc.morphState[(size_t) proc.selectedSlot];
    if (ms.on) { mTime.setToggleState (ms.mode == 0, juce::dontSendNotification); mSpec.setToggleState (ms.mode == 1, juce::dontSendNotification); }
    repaint();
}

void ContextCard::tick() { if (tab == region || tab == morph) repaint(); }

void ContextCard::paintRecording (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (panelHi); g.fillRect (r);
    const auto& rec = proc.recording;
    if (rec.data == nullptr)
    {
        g.setColour (dropHover ? accent : dim);
        g.setFont (ui::font (13.0f));
        const juce::String t1 = tab == beatbox ? "Drop a beatbox recording here" : "Drop a loop here";
        g.drawText (t1, r.withTrimmedBottom (14), juce::Justification::centred);
        g.setFont (ui::font (11.0f)); g.setColour (dim);
        g.drawText (tab == beatbox ? "kick, snare and hat sounds become a kit and a beat" : "cut by hits or a grid, then spread over the lanes", r.withTrimmedTop (26), juce::Justification::centred);
        g.setColour (dropHover ? accent : line); g.drawRect (r, 1.0f);
        return;
    }
    const int cols = (int) r.getWidth();
    if (rec.data.get() != peaksFor || (int) peaks.size() != cols * 2) { peaksFor = rec.data.get(); computePeaks (*rec.data, cols, peaks); }
    const float mid = r.getCentreY(), hh = r.getHeight() * 0.5f - 14.0f;
    const double total = (double) rec.data->audio.getNumSamples();
    g.setColour (juce::Colour (0xff8a909c).withAlpha (0.7f));
    for (int x = 0; x < cols; ++x)
    {
        const float lo = peaks[(size_t) x * 2], hi = peaks[(size_t) x * 2 + 1];
        g.fillRect (r.getX() + x, mid - hi * hh, 1.0f, std::max (1.0f, (hi - lo) * hh));
    }
    for (size_t i = 0; i + 1 < rec.bounds.size(); ++i)
    {
        const float x = r.getX() + (float) (rec.bounds[i] / total) * r.getWidth();
        const auto col = i < proc.recordingMatches.size() && ! proc.recordingMatches[i].nearest.empty() ? ui::typeColour (proc.recordingMatches[i].type) : dim;
        g.setColour (col); g.fillRect (x, r.getY() + 14.0f, 1.5f, r.getHeight() - 14.0f);
        g.setFont (ui::condensed (10.5f, true));
        if (i < proc.recordingMatches.size())
            g.drawText (juce::String (typeLabel (proc.recordingMatches[i].type)).substring (0, 2).toUpperCase(), juce::Rectangle<float> (x + 2, r.getY() + 1, 24, 12), juce::Justification::centredLeft);
    }
    g.setColour (line); g.drawRect (r, 1.0f);
    g.setColour (dim); g.setFont (ui::condensed (10.5f));
    g.drawText (rec.name.toUpperCase() + "   " + juce::String (total / rec.data->sampleRate, 1) + " S   " + juce::String ((int) rec.bounds.size() - 1) + " HITS",
                r.reduced (4, 0).withTrimmedTop (r.getHeight() - 13), juce::Justification::centredRight);
}

void ContextCard::paintMorph (juce::Graphics& g)
{
    const auto A = vertex (0), B = vertex (1), C = vertex (2);
    juce::Path tri; tri.addTriangle (A, B, C);
    g.setColour (panelHi); g.fillPath (tri);
    g.setColour (line); g.strokePath (tri, juce::PathStrokeType (1.0f));
    const float wa = proc.value ("morph_a") / 100.0f, wb = proc.value ("morph_b") / 100.0f, wc = proc.value ("morph_c") / 100.0f;
    const float sum = std::max (1.0e-4f, wa + wb + wc);
    const juce::Point<float> p ((A.x * wa + B.x * wb + C.x * wc) / sum, (A.y * wa + B.y * wb + C.y * wc) / sum);
    for (auto* v : { &A, &B, &C }) { g.setColour (accent2.withAlpha (0.4f)); g.drawLine (juce::Line<float> (*v, p), 1.0f); }
    const juce::String nm[] = { "A", "B", "C" };
    const juce::Point<float> vs[] = { A, B, C };
    const float ws[] = { wa / sum, wb / sum, wc / sum };
    for (int k = 0; k < 3; ++k)
    {
        g.setColour (accent2); g.fillEllipse (vs[k].x - 6, vs[k].y - 6, 12, 12);
        g.setColour (juce::Colour (0xff12040b)); g.setFont (ui::condensed (11.0f, true)); g.drawText (nm[k], juce::Rectangle<float> (vs[k].x - 6, vs[k].y - 6, 12, 12), juce::Justification::centred);
        const juce::String an = anchors[(size_t) k] >= 0 ? proc.library->info (anchors[(size_t) k]).name : "-";
        g.setColour (text); g.setFont (ui::font (11.0f));
        auto lab = juce::Rectangle<float> (vs[k].x - 70, vs[k].y + (k == 0 ? -34.0f : 9.0f), 140, 14);
        g.drawText (an, lab, juce::Justification::centred);
        g.setColour (accent); g.setFont (ui::mono (12.0f));
        g.drawText (juce::String ((int) std::round (ws[k] * 100)) + "%", lab.translated (0, k == 0 ? 20.0f : 14.0f).withX (k == 0 ? vs[k].x + 12 : lab.getX()).withWidth (k == 0 ? 40.0f : 140.0f), k == 0 ? juce::Justification::centredLeft : juce::Justification::centred);
    }
    g.setColour (accent.withAlpha (0.25f)); g.fillEllipse (p.x - 10, p.y - 10, 20, 20);
    g.setColour (accent); g.drawEllipse (p.x - 5, p.y - 5, 10, 10, 1.6f);
    if (! proc.morphState[(size_t) proc.selectedSlot].on)
    { g.setColour (dim); g.setFont (ui::font (11.0f)); g.drawText ("drag inside the triangle", triangleRect().withTrimmedTop (triangleRect().getHeight() - 20), juce::Justification::centred); }
}

void ContextCard::paint (juce::Graphics& g)
{
    ui::drawPanel (g, getLocalBounds().toFloat());
    const int s = proc.selectedSlot;
    g.setFont (ui::font (12.0f));
    if (tab == region)
    {
        const auto& rg = proc.region[(size_t) s];
        auto r = juce::Rectangle<float> (14, 56, (float) getWidth() - 28, 80);
        g.setColour (text); g.setFont (ui::font (14.0f, true));
        g.drawText ("Region step-picking", r.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (dim); g.setFont (ui::font (12.0f));
        g.drawFittedText (rg.on ? "Lane " + juce::String (s + 1) + " plays a different sound from " + juce::String ((int) rg.items.size()) + " in the region on every hit."
                                : "Hold Shift and drag on the map to lasso an area. The selected lane then picks a sound from it each time it plays.",
                          r.toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
    }
    else if (tab == beatbox || tab == slice)
    {
        paintRecording (g, recRect);
        g.setColour (text); g.setFont (ui::font (12.0f));
        if (status.isNotEmpty())
            g.drawFittedText (status, juce::Rectangle<int> (14, getHeight() - 44, getWidth() - 28, 34), juce::Justification::topLeft, 2, 1.0f);
        else if (proc.recording.data != nullptr)
        {
            g.setColour (dim);
            g.drawFittedText (tab == beatbox ? "Locked lanes are skipped. Hits are matched to the nearest sounds in the library."
                                             : "Slices become sounds on the map. Slices of one kind share a lane and are picked per hit. Locked lanes are skipped.",
                              juce::Rectangle<int> (14, getHeight() - 44, getWidth() - 28, 34), juce::Justification::topLeft, 3, 1.0f);
        }
    }
    else paintMorph (g);
    if (dropHover && (tab == beatbox || tab == slice)) { g.setColour (accent.withAlpha (0.12f)); g.fillRect (getLocalBounds()); g.setColour (accent); g.drawRect (getLocalBounds().toFloat().reduced (1.0f), 2.0f); }
}
