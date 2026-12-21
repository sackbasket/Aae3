#include "SeqPanel.h"

using namespace engine;
using ui::col::bg; using ui::col::panel; using ui::col::panelHi; using ui::col::line; using ui::col::text; using ui::col::dim; using ui::col::bright;

static int rowOfSlot (int s) { return numSlots - 1 - s; }
static int slotOfRow (int r) { return numSlots - 1 - r; }

static juce::Colour slotColour (PluginProcessor& p, int s)
{
    const int i = p.getSlotSample (s);
    return i >= 0 ? ui::typeColour (p.library->info (i).type) : dim;
}

// ============================================================================
LaneHeader::LaneHeader (PluginProcessor& p, int s) : proc (p), slot (s)
{
    for (auto* b : { &prev, &next, &lock, &gen, &mute, &solo }) addAndMakeVisible (b);
    addAndMakeVisible (vol);
    lock.drawLock = true; lock.setClickingTogglesState (true);
    lock.setTooltip ("Lock this sound: similarity steps, randomize and presets leave it alone");
    prev.setTooltip ("Previous similar sound"); next.setTooltip ("Next similar sound");
    mute.setClickingTogglesState (true); solo.setClickingTogglesState (true);
    muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, slotId (s, "mute"), mute);
    soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, slotId (s, "solo"), solo);
    volAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, slotId (s, "vol"), vol);
    vol.setTooltip ("Volume");
    prev.onClick = [this] { proc.stepSimilar (slot, -1, proc.filter); proc.selectedSlot = slot; proc.audition (slot); };
    next.onClick = [this] { proc.stepSimilar (slot, 1, proc.filter); proc.selectedSlot = slot; proc.audition (slot); };
    gen.setTooltip ("New pattern for this lane only (ignored while locked). Shift-click: new sound too");
    gen.onClick = [this] { proc.generateLane (slot, juce::ModifierKeys::currentModifiers.isShiftDown()); };
    lock.onClick = [this] { proc.setLaneLock (slot, lock.getToggleState()); };
    setTooltip ("Click: select + play. Alt-drag: drag the sample out. Drop an audio file here to load it.");
    refresh();
}

void LaneHeader::refresh()
{
    lock.setToggleState (proc.laneLocked (slot), juce::dontSendNotification);
    vol.setColour (juce::Slider::trackColourId, slotColour (proc, slot));
    repaint();
}

void LaneHeader::resized()
{
    auto r = getLocalBounds().reduced (4, 6);
    r.removeFromLeft (8);
    vol.setBounds (r.removeFromRight (54).reduced (0, 3)); r.removeFromRight (4);
    solo.setBounds (r.removeFromRight (20)); r.removeFromRight (2);
    mute.setBounds (r.removeFromRight (20)); r.removeFromRight (6);
    lock.setBounds (r.removeFromRight (20)); r.removeFromRight (2);
    gen.setBounds (r.removeFromRight (20)); r.removeFromRight (2);
    next.setBounds (r.removeFromRight (18)); r.removeFromRight (1);
    prev.setBounds (r.removeFromRight (18));
}

void LaneHeader::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f, 1.5f);
    const bool sel = proc.selectedSlot == slot;
    const auto c = slotColour (proc, slot);
    g.setColour (sel ? panelHi.brighter (0.06f) : panel);
    g.fillRoundedRectangle (r, 5.0f);
    if (sel) { g.setColour (c.withAlpha (0.6f)); g.drawRoundedRectangle (r, 5.0f, 1.0f); }
    if (dropHover) { g.setColour (ui::col::accent); g.drawRoundedRectangle (r, 5.0f, 2.0f); }
    g.setColour (c.withAlpha (0.35f + 0.65f * std::min (1.0f, flash)));
    g.fillRoundedRectangle (r.getX() + 3, r.getY() + 4, 4.0f, r.getHeight() - 8, 2.0f);
    const int idx = proc.getSlotSample (slot);
    auto t = getLocalBounds().reduced (16, 2).withRight (prev.getX() - 6);
    g.setFont (ui::font (10.0f, true));
    g.setColour (c);
    const juce::String type = idx >= 0 ? juce::String (typeLabel (proc.library->info (idx).type)).toUpperCase() : "EMPTY";
    g.drawText (juce::String (slot + 1) + "  " + type, t.removeFromTop (t.getHeight() / 2).withTrimmedTop (3), juce::Justification::bottomLeft);
    g.setColour (proc.getSlotSample (slot) >= 0 ? bright : dim);
    g.setFont (ui::font (12.0f, sel));
    g.drawFittedText (proc.getSlotSampleName (slot), t.withTrimmedBottom (2), juce::Justification::topLeft, 1, 0.8f);
}

void LaneHeader::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    if (e.mods.isAltDown()) return;
    proc.selectedSlot = slot;
    ++proc.modelVersion;
    proc.audition (slot, 0.85f);
}

void LaneHeader::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 6) return;
    const int idx = proc.getSlotSample (slot);
    if (idx < 0) return;
    dragStarted = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ proc.library->info (idx).file.getFullPathName() }, false, this);
}

void LaneHeader::filesDropped (const juce::StringArray& files, int, int)
{
    dropHover = false;
    for (auto& f : files)
        if (proc.setSlotSampleFromFile (slot, juce::File (f))) { proc.selectedSlot = slot; break; }
    repaint();
}

// ============================================================================
StepGrid::StepGrid (PluginProcessor& p) : proc (p)
{
    setTooltip ("Click: add/remove. Drag up/down: velocity. Drag sideways: paint. Bottom strip: rolls. Right-click: more");
}

int StepGrid::shownPattern() const
{
    if (follow && proc.engine.playPos.load() >= 0) return proc.engine.playPattern.load();
    return (int) proc.value ("pattern");
}

void StepGrid::paint (juce::Graphics& g)
{
    const int rh = rowHeight();
    const float cw = cellWidth();
    const int pat = shownPattern();
    const auto& seq = proc.getSeq();
    const float pp = proc.engine.playPos.load();
    const int playStep = pp >= 0 && proc.engine.playPattern.load() == pat ? ((int) std::floor (pp)) % numSteps : -1;
    for (int r = 0; r < numSlots; ++r)
    {
        const int s = slotOfRow (r);
        const auto c = slotColour (proc, s);
        for (int st = 0; st < numSteps; ++st)
        {
            auto cell = juce::Rectangle<float> (st * cw, (float) (r * rh), cw, (float) rh).reduced (2.0f, 2.5f);
            const bool beatCol = (st / 4) % 2 == 0;
            g.setColour (beatCol ? panelHi : panelHi.darker (0.25f));
            if (st == playStep) g.setColour (panelHi.brighter (0.18f));
            g.fillRoundedRectangle (cell, 3.0f);
            const auto& stp = seq.pat[(size_t) pat][(size_t) s][(size_t) st];
            auto note = cell.withTrimmedBottom (8.0f);
            auto rollR = cell.removeFromBottom (6.0f).reduced (3.0f, 1.0f);
            if (stp.vel > 0)
            {
                const float h = note.getHeight() * (0.25f + 0.75f * stp.vel);
                g.setColour (c.withAlpha (0.18f));
                g.fillRoundedRectangle (note, 3.0f);
                g.setColour (c.withAlpha (st == playStep ? 1.0f : 0.85f));
                g.fillRoundedRectangle (note.withTop (note.getBottom() - h), 3.0f);
                if (stp.roll >= 2)
                {
                    const float dw = rollR.getWidth() / (float) stp.roll;
                    for (int k = 0; k < stp.roll; ++k)
                        g.fillEllipse (juce::Rectangle<float> (rollR.getX() + k * dw + dw * 0.5f - 2.0f, rollR.getCentreY() - 2.0f, 4.0f, 4.0f));
                }
                else
                {
                    g.setColour (line.brighter (0.2f));
                    g.fillRect (rollR.withSizeKeepingCentre (rollR.getWidth() * 0.5f, 1.0f));
                }
            }
        }
    }
}

void StepGrid::setStep (int s, int st, float vel, int roll)
{
    const int pat = shownPattern();
    proc.editSeq ([&] (SeqData& d)
    {
        auto& x = d.pat[(size_t) pat][(size_t) s][(size_t) st];
        x.vel = vel;
        if (roll >= 0) x.roll = roll;
        if (vel <= 0) x.roll = 0;
    });
    repaint();
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const int r = juce::jlimit (0, numSlots - 1, e.y / std::max (1, rowHeight()));
    const int st = juce::jlimit (0, numSteps - 1, (int) (e.x / cellWidth()));
    const int s = slotOfRow (r);
    downSlot = s; downStep = st;
    if (e.mods.isPopupMenu()) { showMenu (s, st); mode = none; return; }
    const auto& x = proc.getSeq().pat[(size_t) shownPattern()][(size_t) s][(size_t) st];
    const bool inRoll = e.y > (r + 1) * rowHeight() - 10;
    if (inRoll && x.vel > 0)
    {
        const int next = x.roll == 0 ? 2 : (x.roll >= 4 ? 0 : x.roll + 1);
        setStep (s, st, x.vel, next);
        mode = rolling;
        return;
    }
    downVel = x.vel;
    if (x.vel > 0) mode = existingPending;
    else
    {
        setStep (s, st, lastVel);
        downVel = lastVel;
        mode = addedPending;
        proc.audition (s, lastVel);
    }
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == none || mode == rolling) return;
    const int st = juce::jlimit (0, numSteps - 1, (int) (e.x / cellWidth()));
    const int dy = e.getDistanceFromDragStartY();
    if (mode == addedPending || mode == existingPending)
    {
        if (st != downStep) { paintAdd = mode == addedPending; mode = painting; }
        else if (std::abs (dy) > 3) mode = velocity;
    }
    if (mode == velocity)
    {
        const float sens = e.mods.isShiftDown() ? 600.0f : 120.0f;
        const float v = juce::jlimit (0.05f, 1.0f, downVel - (float) dy / sens);
        lastVel = v;
        setStep (downSlot, downStep, v);
    }
    else if (mode == painting)
    {
        const auto& x = proc.getSeq().pat[(size_t) shownPattern()][(size_t) downSlot][(size_t) st];
        if (paintAdd && x.vel <= 0) setStep (downSlot, st, lastVel);
        if (! paintAdd)
        {
            if (downStep >= 0) { setStep (downSlot, downStep, 0.0f); downStep = -1; }
            if (x.vel > 0) setStep (downSlot, st, 0.0f);
        }
    }
}

void StepGrid::mouseUp (const juce::MouseEvent&)
{
    if (mode == existingPending) setStep (downSlot, downStep, 0.0f);
    mode = none;
}

void StepGrid::showMenu (int s, int st)
{
    juce::PopupMenu m, vel, roll, fill;
    const int pat = shownPattern();
    const auto x = proc.getSeq().pat[(size_t) pat][(size_t) s][(size_t) st];
    const float vels[] = { 0.35f, 0.55f, 0.8f, 1.0f };
    const char* vn[] = { "Ghost", "Soft", "Normal", "Accent" };
    for (int i = 0; i < 4; ++i) vel.addItem (10 + i, vn[i], true, x.vel > 0 && std::abs (x.vel - vels[i]) < 0.01f);
    roll.addItem (20, "No roll", true, x.roll == 0);
    for (int i = 2; i <= 4; ++i) roll.addItem (20 + i, "Roll x" + juce::String (i), x.vel > 0, x.roll == i);
    for (int i : { 1, 2, 4, 8 }) fill.addItem (30 + i, "Every " + juce::String (i) + (i == 1 ? " step" : " steps"));
    m.addSubMenu ("Velocity", vel);
    m.addSubMenu ("Roll", roll);
    m.addSeparator();
    m.addSubMenu ("Fill lane", fill);
    m.addItem (40, "Shift lane left");
    m.addItem (41, "Shift lane right");
    m.addItem (42, "Random lane");
    m.addItem (43, "Clear lane");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, s, st, pat, vels] (int r)
    {
        if (r == 0) return;
        proc.editSeq ([&] (SeqData& d)
        {
            auto& lane = d.pat[(size_t) pat][(size_t) s];
            if (r >= 10 && r < 14) { lane[(size_t) st].vel = vels[r - 10]; lastVel = vels[r - 10]; }
            else if (r >= 20 && r <= 24) { if (lane[(size_t) st].vel > 0) lane[(size_t) st].roll = r == 20 ? 0 : r - 20; }
            else if (r > 30 && r <= 38) { for (int i = 0; i < numSteps; ++i) lane[(size_t) i] = (i % (r - 30) == 0) ? Step { lastVel, 0 } : Step {}; }
            else if (r == 40) std::rotate (lane.begin(), lane.begin() + 1, lane.end());
            else if (r == 41) std::rotate (lane.rbegin(), lane.rbegin() + 1, lane.rend());
            else if (r == 42)
            {
                auto& rnd = juce::Random::getSystemRandom();
                const float density = 0.15f + rnd.nextFloat() * 0.35f;
                for (int i = 0; i < numSteps; ++i)
                    lane[(size_t) i] = rnd.nextFloat() < density + (i % 4 == 0 ? 0.2f : 0.0f) ? Step { 0.35f + 0.65f * rnd.nextFloat(), rnd.nextFloat() < 0.06f ? 2 + rnd.nextInt (3) : 0 } : Step {};
            }
            else if (r == 43) lane = {};
        });
        repaint();
    });
}

// ============================================================================
LaneControls::LaneControls (PluginProcessor& p, int s) : proc (p), slot (s)
{
    addAndMakeVisible (nudge); addAndMakeVisible (groove); addAndMakeVisible (accent);
    nudge.bipolar = true;
    nudge.setRange (-50.0, 50.0, 1.0);
    nudge.setDoubleClickReturnValue (true, 0.0);
    nudge.label = "Nudge";
    nudge.textFromValueFunction = [] (double v) { return std::abs (v) < 0.5 ? juce::String ("0") : (v > 0 ? "+" : "") + juce::String ((int) v) + "%"; };
    nudge.setTooltip ("Move the whole lane in time, up to half a step early or late");
    nudge.onValueChange = [this] { proc.editSeq ([this] (SeqData& d) { d.lane[(size_t) slot].nudge = (float) nudge.getValue() / 100.0f; }); };
    accent.setClickingTogglesState (true);
    accent.setTooltip ("This lane follows the accentuator");
    accent.onClick = [this] { proc.editSeq ([this] (SeqData& d) { d.lane[(size_t) slot].accent = accent.getToggleState(); }); };
    groove.setTooltip ("Groove for this lane: global, or its own type and amount");
    groove.onClick = [this]
    {
        juce::PopupMenu m, amt;
        const auto ls = proc.getSeq().lane[(size_t) slot];
        m.addItem (1, "Follow global groove", true, ! ls.individualGroove);
        m.addSeparator();
        const auto names = grooveNames();
        for (int i = 0; i < names.size(); ++i) m.addItem (100 + i, names[i], true, ls.individualGroove && ls.grooveType == i);
        for (int a : { 25, 50, 75, 100 }) amt.addItem (200 + a, juce::String (a) + " %", true, std::abs (ls.grooveAmount * 100 - (float) a) < 1);
        m.addSeparator();
        m.addSubMenu ("Own amount", amt, ls.individualGroove);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&groove), [this] (int r)
        {
            if (r == 0) return;
            proc.editSeq ([r, this] (SeqData& d)
            {
                auto& l = d.lane[(size_t) slot];
                if (r == 1) l.individualGroove = false;
                else if (r >= 100 && r < 200) { l.individualGroove = true; l.grooveType = r - 100; }
                else if (r >= 200) l.grooveAmount = (float) (r - 200) / 100.0f;
            });
            refresh();
        });
    };
    refresh();
}

void LaneControls::refresh()
{
    const auto ls = proc.getSeq().lane[(size_t) slot];
    nudge.setValue (ls.nudge * 100.0, juce::dontSendNotification);
    accent.setToggleState (ls.accent, juce::dontSendNotification);
    groove.setButtonText (ls.individualGroove ? grooveNames()[ls.grooveType] + " " + juce::String ((int) std::round (ls.grooveAmount * 100)) : juce::String ("Global"));
    groove.setToggleState (ls.individualGroove, juce::dontSendNotification);
}

void LaneControls::resized()
{
    auto r = getLocalBounds().reduced (2, 7);
    accent.setBounds (r.removeFromRight (38)); r.removeFromRight (4);
    groove.setBounds (r.removeFromRight (82)); r.removeFromRight (4);
    nudge.setBounds (r);
}

// ============================================================================
SeqPanel::SeqPanel (PluginProcessor& p) : grid (p), proc (p)
{
    addAndMakeVisible (grid);
    for (int s = 0; s < numSlots; ++s)
    {
        headers.push_back (std::make_unique<LaneHeader> (p, s)); addAndMakeVisible (*headers.back());
        settings.push_back (std::make_unique<LaneControls> (p, s)); addAndMakeVisible (*settings.back());
    }
    for (auto* b : { &copyAB, &copyBA, &clear, &followBtn, &accDice, &accReset }) addAndMakeVisible (b);
    followBtn.setClickingTogglesState (true);
    followBtn.setToggleState (true, juce::dontSendNotification);
    followBtn.setTooltip ("While playing, show the pattern that is playing (A or B)");
    followBtn.onClick = [this] { grid.follow = followBtn.getToggleState(); grid.repaint(); };
    copyAB.onClick = [this] { proc.editSeq ([] (SeqData& d) { d.pat[1] = d.pat[0]; }); };
    copyBA.onClick = [this] { proc.editSeq ([] (SeqData& d) { d.pat[0] = d.pat[1]; }); };
    clear.setTooltip ("Clear the pattern being shown");
    clear.onClick = [this] { const int pat = grid.shownPattern(); proc.editSeq ([pat] (SeqData& d) { d.pat[(size_t) pat] = {}; }); };

    addAndMakeVisible (grooveBox);
    grooveBox.addItemList (grooveNames(), 1);
    grooveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "groove", grooveBox);
    auto attach = [this] (ui::MiniSlider& s, const juce::String& id, const juce::String& label, bool bip)
    {
        addAndMakeVisible (s);
        s.label = label; s.bipolar = bip;
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s));
        if (auto* prm = proc.apvts.getParameter (id)) s.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    };
    attach (grooveAmt, "groove_amt", "Amount", false);
    attach (master, "master", "Master", false);
    const char* al[] = { "1/2", "1/4", "3/16", "1/8" };
    for (int i = 0; i < 4; ++i) { attach (acc[(size_t) i], "acc" + juce::String (i + 1), al[i], true); acc[(size_t) i].setColour (juce::Slider::trackColourId, juce::Colour (0xffffb347)); }
    accDice.onClick = [this]
    {
        auto& r = juce::Random::getSystemRandom();
        for (int i = 0; i < 4; ++i) proc.setParam ("acc" + juce::String (i + 1), r.nextFloat() < 0.35f ? 0.0f : (r.nextFloat() * 2 - 1) * 70.0f);
    };
    accReset.onClick = [this] { for (int i = 0; i < 4; ++i) proc.setParam ("acc" + juce::String (i + 1), 0.0f); };
    accDice.setTooltip ("Random accent shape"); accReset.setTooltip ("Accents to zero");
}

void SeqPanel::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (24);
    footer = r.removeFromBottom (36);
    const int headerW = 300, settingsW = 224;
    auto hdr = r.removeFromLeft (headerW);
    auto set = r.removeFromRight (settingsW);
    r.removeFromLeft (4); r.removeFromRight (4);
    gridArea = r;
    grid.setBounds (r);
    const int rh = r.getHeight() / numSlots;
    for (int s = 0; s < numSlots; ++s)
    {
        const int row = rowOfSlot (s);
        headers[(size_t) s]->setBounds (hdr.getX(), r.getY() + row * rh, hdr.getWidth(), rh);
        settings[(size_t) s]->setBounds (set.getX(), r.getY() + row * rh, set.getWidth(), rh);
    }
    auto tb = topBar.reduced (0, 2);
    tb.removeFromLeft (headerW + 4);
    auto rightTb = tb.removeFromRight (settingsW);
    followBtn.setBounds (rightTb.removeFromRight (60));
    rightTb.removeFromRight (4);
    clear.setBounds (rightTb.removeFromRight (48)); rightTb.removeFromRight (4);
    copyBA.setBounds (rightTb.removeFromRight (50)); rightTb.removeFromRight (4);
    copyAB.setBounds (rightTb.removeFromRight (50));

    auto f = footer.reduced (0, 6);
    f.removeFromLeft (64);
    grooveBox.setBounds (f.removeFromLeft (120)); f.removeFromLeft (6);
    grooveAmt.setBounds (f.removeFromLeft (150)); f.removeFromLeft (34);
    f.removeFromLeft (64);
    for (auto& a : acc) { a.setBounds (f.removeFromLeft (112)); f.removeFromLeft (5); }
    accDice.setBounds (f.removeFromLeft (44)); f.removeFromLeft (4);
    accReset.setBounds (f.removeFromLeft (48));
    master.setBounds (f.removeFromRight (190));
}

void SeqPanel::paint (juce::Graphics& g)
{
    g.setColour (bg.brighter (0.02f));
    g.fillRect (getLocalBounds());
    g.setFont (ui::font (11.0f, true));
    g.setColour (dim);
    auto tb = topBar;
    const int pat = grid.shownPattern();
    g.drawText ("BEAT", tb.removeFromLeft (60).withTrimmedLeft (8), juce::Justification::centredLeft);
    g.setColour (ui::col::accent);
    g.drawText (juce::String ("PATTERN ") + (pat == 0 ? "A" : "B"), tb.removeFromLeft (180), juce::Justification::centredLeft);
    const float cw = (float) gridArea.getWidth() / numSteps;
    const float pp = proc.engine.playPos.load();
    const int playStep = pp >= 0 ? ((int) std::floor (pp)) % numSteps : -1;
    for (int i = 0; i < numSteps; ++i)
    {
        g.setColour (i == playStep ? bright : (i % 4 == 0 ? text : dim.darker (0.2f)));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (gridArea.getX() + i * cw, (float) topBar.getY(), cw, (float) topBar.getHeight()), juce::Justification::centred);
    }
    g.setColour (line);
    g.drawHorizontalLine (footer.getY(), 0.0f, (float) getWidth());
    g.setColour (dim);
    g.setFont (ui::font (11.0f, true));
    g.drawText ("GROOVE", footer.withWidth (64).withTrimmedLeft (8), juce::Justification::centredLeft);
    g.drawText ("ACCENT", juce::Rectangle<int> (grooveAmt.getRight() + 34, footer.getY(), 64, footer.getHeight()), juce::Justification::centredLeft);
}

void SeqPanel::refresh()
{
    for (auto& h : headers) h->refresh();
    for (auto& s : settings) s->refresh();
    grid.repaint();
    repaint (topBar);
}

void SeqPanel::tick()
{
    const float pp = proc.engine.playPos.load();
    if (std::floor (pp) != std::floor (lastPlay)) { grid.repaint(); repaint (topBar); }
    lastPlay = pp;
    for (int s = 0; s < numSlots; ++s)
    {
        auto& h = *headers[(size_t) s];
        const int hits = proc.engine.hitCounter[s].load();
        if (hits != h.lastHits) { h.lastHits = hits; h.flash = 1.0f; h.repaint(); }
        else if (h.flash > 0) { h.flash = std::max (0.0f, h.flash - 0.12f); h.repaint(); }
    }
}
