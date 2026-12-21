#include "Deck.h"

using namespace engine;
using namespace ui::col;

static juce::Colour laneColour (PluginProcessor& p, int s)
{
    const int i = p.getSlotSample (s);
    return i >= 0 ? ui::typeColour (p.library->info (i).type) : dim;
}

Deck::Deck (PluginProcessor& p) : proc (p)
{
    for (int i = 0; i < numPatterns; ++i)
    {
        auto c = std::make_unique<ui::Chip> (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        c->setRadioGroupId (31); c->setClickingTogglesState (true);
        c->onClick = [this, i] { if (patChips[(size_t) i]->getToggleState()) { proc.setParam ("pattern", (float) i); repaint(); } };
        c->setTooltip ("Pattern " + juce::String::charToString ((juce::juce_wchar) ('A' + i)) + ": edit and play");
        addAndMakeVisible (*c);
        patChips.push_back (std::move (c));
    }
    addAndMakeVisible (genAll); addAndMakeVisible (grooveChip); addAndMakeVisible (play); addAndMakeVisible (chain); addAndMakeVisible (swing);
    genAll.setTooltip ("New patterns for every lane that is not locked. Muted lanes stay muted.");
    genAll.onClick = [this] { proc.generateAll(); };
    play.setClickingTogglesState (true);
    play.setTooltip ("Play on its own while the DAW is stopped. When the DAW plays, Aae3 follows it.");
    playAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "play", play);
    chain.addItemList ({ "Chain off", "A B", "A A A B", "A B C D", "A to H" }, 1);
    chain.setTooltip ("Chain patterns bar by bar");
    chainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "chain", chain);
    swing.label = "Amt";
    swing.setTooltip ("Groove amount (the groove type is in the menu on the left)");
    swingAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "groove_amt", swing);
    grooveChip.setTooltip ("Groove template");
    grooveChip.onClick = [this]
    {
        juce::PopupMenu m; const auto names = grooveNames(); const int cur = (int) proc.value ("groove");
        for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grooveChip), [this] (int r) { if (r > 0) proc.setParam ("groove", (float) (r - 1)); refresh(); });
    };
    setTooltip ("Click a step: add / remove. Drag up or down: velocity. Drag sideways: paint. Right-click: more. Alt-drag a lane name: drag its sound out.");
    refresh();
}

void Deck::resized()
{
    auto r = juce::Rectangle<int> (0, 0, width, headerH).reduced (12, 9);
    for (auto& c : patChips) { c->setBounds (r.removeFromLeft (24)); r.removeFromLeft (2); }
    r.removeFromLeft (8);
    chain.setBounds (r.removeFromLeft (84)); r.removeFromLeft (6);
    grooveChip.setBounds (r.removeFromLeft (80)); r.removeFromLeft (4);
    swing.setBounds (r.removeFromLeft (76)); r.removeFromLeft (6);
    play.setBounds (r.removeFromRight (40)); r.removeFromRight (4);
    genAll.setBounds (r.removeFromRight (r.getWidth()));
}

int Deck::shownPattern() const
{
    if (proc.engine.playPos.load() >= 0 && proc.value ("chain") > 0.5f) return proc.engine.playPattern.load();
    return juce::jlimit (0, numPatterns - 1, (int) proc.value ("pattern"));
}

juce::Rectangle<float> Deck::cellRect (int row, int step) const
{
    return { (float) stepsX + (float) step * stepW() + 1.5f, (float) (headerH + row * rowH) + 5.0f, stepW() - 3.0f, (float) rowH - 10.0f };
}

juce::Rectangle<int> Deck::btnRect (int row, int which) const
{
    return { btnX + which * 24, headerH + row * rowH + (rowH - 22) / 2, 22, 22 };
}

void Deck::refresh()
{
    const int pat = (int) proc.value ("pattern");
    for (int i = 0; i < numPatterns; ++i) patChips[(size_t) i]->setToggleState (i == pat, juce::dontSendNotification);
    grooveChip.setButtonText (grooveNames()[juce::jlimit (0, grooveNames().size() - 1, (int) proc.value ("groove"))]);
    repaint();
}

void Deck::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel.withAlpha (0.93f)); g.fillRect (b);
    g.setColour (line); g.drawRect (b, 1.0f);
    g.setColour (line); g.drawHorizontalLine (headerH - 1, 0.0f, (float) width);
    const int pat = shownPattern();
    const auto& seq = proc.getSeq();
    const float pp = proc.engine.playPos.load();
    const bool playing = pp >= 0 && proc.engine.playPattern.load() == pat;
    const long long absStep = playing ? (long long) std::floor (pp) : -1;
    // step numbers above the grid are not needed; beat marks are in the cell shading
    for (int row = 0; row < numSlots; ++row)
    {
        const int s = slotOfRow (row);
        const auto c = laneColour (proc, s);
        const bool muted = proc.value (slotId (s, "mute")) > 0.5f;
        const bool locked = proc.laneLocked (s);
        const bool sel = proc.selectedSlot == s;
        const float dimA = muted ? 0.35f : 1.0f;
        const float y = (float) (headerH + row * rowH);
        if (sel) { g.setColour (c.withAlpha (0.06f)); g.fillRect (1.0f, y, (float) width - 2, (float) rowH); }
        if (dropRow == row) { g.setColour (accent.withAlpha (0.15f)); g.fillRect (1.0f, y, (float) width - 2, (float) rowH); }
        if (row > 0) { g.setColour (line.withAlpha (0.5f)); g.drawHorizontalLine ((int) y, 1.0f, (float) width - 1); }
        // colour square + name
        g.setColour (c.withAlpha (dimA * (0.55f + 0.45f * flash[(size_t) s])));
        g.fillRect (10.0f, y + 10.0f, 5.0f, (float) rowH - 20.0f);
        const int idx = proc.getSlotSample (s);
        g.setFont (ui::condensed (13.5f, true));
        g.setColour (c.withAlpha (dimA));
        const juce::String type = idx >= 0 ? juce::String (typeLabel (proc.library->info (idx).type)).toUpperCase() : "EMPTY";
        g.drawText (juce::String (s + 1) + "  " + type, juce::Rectangle<float> ((float) nameX, y + 5.0f, 90.0f, 16.0f), juce::Justification::centredLeft);
        g.setFont (ui::font (10.5f));
        g.setColour ((sel ? text : dim).withAlpha (dimA));
        auto nm = proc.getSlotSampleName (s);
        if (proc.region[(size_t) s].on) nm = "region x" + juce::String ((int) proc.region[(size_t) s].items.size());
        else if (proc.morphState[(size_t) s].on) nm = "morph " + juce::String (proc.morphState[(size_t) s].mode == 0 ? "time" : "spectral");
        g.drawFittedText (nm, juce::Rectangle<int> (nameX, (int) y + 21, 92, 14), juce::Justification::centredLeft, 1, 0.8f);
        // buttons: die / M / L
        const char* lab[] = { "", "M", "L" };
        for (int k = 0; k < 3; ++k)
        {
            auto br = btnRect (row, k).toFloat();
            const bool on = (k == 1 && muted) || (k == 2 && locked);
            const auto oc = k == 1 ? warn : (k == 2 ? accent : text);
            g.setColour (on ? oc.withAlpha (0.22f) : panelHi); g.fillRect (br);
            g.setColour (on ? oc : line.brighter (0.2f)); g.drawRect (br, 1.0f);
            g.setColour (on ? oc : (k == 0 ? text : dim));
            if (k == 0)
            {   // a die: square with pips
                auto d = br.withSizeKeepingCentre (11.0f, 11.0f);
                g.drawRect (d, 1.2f);
                for (auto pt : { juce::Point<float> (0.28f, 0.28f), juce::Point<float> (0.72f, 0.72f), juce::Point<float> (0.5f, 0.5f) })
                    g.fillEllipse (d.getX() + pt.x * d.getWidth() - 1.1f, d.getY() + pt.y * d.getHeight() - 1.1f, 2.2f, 2.2f);
            }
            else if (k == 2)
            {
                auto lb = br.withSizeKeepingCentre (8.0f, 10.0f);
                g.fillRect (lb.withTrimmedTop (4.0f));
                juce::Path sh; sh.addCentredArc (lb.getCentreX(), lb.getY() + 4.0f, 2.4f, 2.6f, 0, -juce::MathConstants<float>::halfPi, on ? juce::MathConstants<float>::halfPi : 0.3f, true);
                g.strokePath (sh, juce::PathStrokeType (1.3f));
            }
            else { g.setFont (ui::condensed (12.5f, true)); g.drawText (lab[k], br, juce::Justification::centred); }
        }
        // steps
        const int len = juce::jlimit (1, numSteps, seq.lane[(size_t) s].length);
        for (int st = 0; st < numSteps; ++st)
        {
            auto cell = cellRect (row, st);
            const bool beatCol = (st / 4) % 2 == 0;
            const bool beyond = st >= len;
            const int laneStep = playing ? (int) (absStep % (len >= numSteps ? numSteps : len)) : -1;
            const bool head = st == laneStep;
            g.setColour (beyond ? bg : (beatCol ? panelHi : panelHi.darker (0.35f)));
            g.fillRect (cell);
            if (hoverCell.x == row && hoverCell.y == st && ! beyond) { g.setColour (line.brighter (0.2f)); g.drawRect (cell, 1.0f); }
            const auto& stp = seq.pat[(size_t) pat][(size_t) s][(size_t) st];
            if (stp.vel > 0 && ! beyond)
            {
                const float h = cell.getHeight() * (0.22f + 0.78f * stp.vel);
                auto bar = cell.withTop (cell.getBottom() - h);
                g.setColour (c.withAlpha (0.14f * dimA)); g.fillRect (cell);
                g.setColour (c.withAlpha (0.18f * dimA)); g.fillRect (bar.expanded (2.0f, 2.0f));   // glow
                g.setColour (c.withAlpha ((head ? 1.0f : 0.88f) * dimA)); g.fillRect (bar);
                if (stp.roll >= 2)
                {
                    g.setColour (bg);
                    for (int k = 0; k < stp.roll; ++k) g.fillRect (cell.getX() + 3.0f + k * 4.0f, cell.getY() + 3.0f, 2.0f, 2.0f);
                }
                if (stp.prob < 0.999f)
                {   // chance: a bar along the top edge
                    g.setColour (bright.withAlpha (0.85f * dimA));
                    g.fillRect (cell.getX(), cell.getY(), cell.getWidth() * stp.prob, 2.0f);
                }
            }
            if (head) { g.setColour (accent); g.drawRect (cell.expanded (1.0f), 1.5f); }
        }
        if (len < numSteps)
        {
            g.setColour (dim); g.setFont (ui::mono (9.5f));
            g.drawText (juce::String (len), juce::Rectangle<float> ((float) stepsX + len * stepW() - 18, y + 1, 16, 10), juce::Justification::centredRight);
        }
    }
    g.setColour (dim); g.setFont (ui::condensed (10.5f));
    g.drawText ("CLICK = ADD   DRAG = VELOCITY   RIGHT-CLICK = CHANCE, ROLL, LENGTH", juce::Rectangle<int> (12, height - 18, width - 24, 14), juce::Justification::centredLeft);
}

void Deck::mouseMove (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    juce::Point<int> h { -1, -1 };
    if (row >= 0 && e.x >= stepsX) h = { row, juce::jlimit (0, numSteps - 1, (int) ((e.x - stepsX) / stepW())) };
    if (h != hoverCell) { hoverCell = h; repaint(); }
}

void Deck::setStep (int s, int st, float vel, int roll)
{
    const int pat = shownPattern();
    proc.editSeq ([&] (SeqData& d)
    {
        auto& x = d.pat[(size_t) pat][(size_t) s][(size_t) st];
        x.vel = vel;
        if (roll >= 0) x.roll = roll;
        if (vel <= 0) { x.roll = 0; x.prob = 1.0f; }
    });
    repaint();
}

void Deck::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false; mode = none;
    const int row = rowAt (e.y);
    if (row < 0) return;
    const int s = slotOfRow (row);
    // buttons
    for (int k = 0; k < 3; ++k)
        if (btnRect (row, k).contains (e.getPosition()))
        {
            if (k == 0) proc.generateLane (s, e.mods.isShiftDown());
            else if (k == 1) proc.setParam (slotId (s, "mute"), proc.value (slotId (s, "mute")) > 0.5f ? 0.0f : 1.0f);
            else proc.setLaneLock (s, ! proc.laneLocked (s));
            repaint();
            return;
        }
    if (e.x < btnX)
    {
        if (e.mods.isPopupMenu()) { proc.selectedSlot = s; ++proc.modelVersion; showLaneMenu (s); return; }
        proc.selectedSlot = s; ++proc.modelVersion;
        if (! e.mods.isAltDown()) proc.audition (s, 0.85f);
        mode = nameDrag; downSlot = s;
        return;
    }
    if (e.x < stepsX) return;
    const int st = juce::jlimit (0, numSteps - 1, (int) ((e.x - stepsX) / stepW()));
    if (st >= juce::jlimit (1, numSteps, proc.getSeq().lane[(size_t) s].length)) return;
    downSlot = s; downStep = st;
    proc.selectedSlot = s;
    if (e.mods.isPopupMenu()) { showStepMenu (s, st); return; }
    const auto& x = proc.getSeq().pat[(size_t) shownPattern()][(size_t) s][(size_t) st];
    downVel = x.vel;
    if (x.vel > 0) mode = existingPending;
    else { setStep (s, st, lastVel); downVel = lastVel; mode = addedPending; proc.audition (s, lastVel); }
}

void Deck::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == nameDrag)
    {
        if (dragStarted || ! e.mods.isAltDown() || e.getDistanceFromDragStart() < 6) return;
        const int idx = proc.getSlotSample (downSlot);
        if (idx < 0) return;
        dragStarted = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ proc.library->info (idx).file.getFullPathName() }, false, this);
        return;
    }
    if (mode == none) return;
    const int st = juce::jlimit (0, numSteps - 1, (int) ((e.x - stepsX) / stepW()));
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
        const int len = juce::jlimit (1, numSteps, proc.getSeq().lane[(size_t) downSlot].length);
        if (st >= len) return;
        const auto& x = proc.getSeq().pat[(size_t) shownPattern()][(size_t) downSlot][(size_t) st];
        if (paintAdd && x.vel <= 0) setStep (downSlot, st, lastVel);
        if (! paintAdd)
        {
            if (downStep >= 0) { setStep (downSlot, downStep, 0.0f); downStep = -1; }
            if (x.vel > 0) setStep (downSlot, st, 0.0f);
        }
    }
}

void Deck::mouseUp (const juce::MouseEvent&)
{
    if (mode == existingPending) setStep (downSlot, downStep, 0.0f);
    mode = none;
}

void Deck::showStepMenu (int s, int st)
{
    juce::PopupMenu m, vel, roll, chance;
    const int pat = shownPattern();
    const auto x = proc.getSeq().pat[(size_t) pat][(size_t) s][(size_t) st];
    const float vels[] = { 0.35f, 0.55f, 0.8f, 1.0f };
    const char* vn[] = { "Ghost", "Soft", "Normal", "Accent" };
    for (int i = 0; i < 4; ++i) vel.addItem (10 + i, vn[i], true, x.vel > 0 && std::abs (x.vel - vels[i]) < 0.01f);
    roll.addItem (20, "No roll", true, x.roll == 0);
    for (int i = 2; i <= 4; ++i) roll.addItem (20 + i, "Roll x" + juce::String (i), x.vel > 0, x.roll == i);
    const int ch[] = { 100, 75, 50, 25 };
    for (int i = 0; i < 4; ++i) chance.addItem (50 + i, juce::String (ch[i]) + " % chance", x.vel > 0, std::abs (x.prob * 100 - (float) ch[i]) < 1.0f);
    m.addSubMenu ("Velocity", vel); m.addSubMenu ("Roll", roll); m.addSubMenu ("Chance", chance);
    m.addSeparator();
    m.addItem (60, "Chance 50 % on the whole lane (humanise)");
    m.addItem (61, "Chance 100 % on the whole lane");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, s, st, pat, vels, ch] (int r)
    {
        if (r == 0) return;
        proc.editSeq ([&] (SeqData& d)
        {
            auto& lane = d.pat[(size_t) pat][(size_t) s];
            if (r >= 10 && r < 14) { lane[(size_t) st].vel = vels[r - 10]; lastVel = vels[r - 10]; }
            else if (r >= 20 && r <= 24) { if (lane[(size_t) st].vel > 0) lane[(size_t) st].roll = r == 20 ? 0 : r - 20; }
            else if (r >= 50 && r < 54) lane[(size_t) st].prob = (float) ch[r - 50] / 100.0f;
            else if (r == 60 || r == 61) for (auto& stp : lane) stp.prob = r == 60 ? 0.5f : 1.0f;
        });
        repaint();
    });
}

void Deck::showLaneMenu (int s)
{
    juce::PopupMenu m, len, fill;
    const int cur = proc.getSeq().lane[(size_t) s].length;
    for (int l : { 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3 }) len.addItem (100 + l, juce::String (l) + " steps" + (l == 16 ? " (normal)" : ""), true, l == cur);
    for (int i : { 1, 2, 4, 8 }) fill.addItem (30 + i, "Every " + juce::String (i) + (i == 1 ? " step" : " steps"));
    m.addSubMenu ("Lane length (polymeter)", len);
    m.addSubMenu ("Fill", fill);
    m.addItem (40, "Shift left"); m.addItem (41, "Shift right");
    m.addItem (42, "New pattern for this lane", ! proc.laneLocked (s));
    m.addItem (43, "Clear lane");
    m.addSeparator();
    m.addItem (50, "Solo", true, proc.value (slotId (s, "solo")) > 0.5f);
    m.addItem (51, "Reset this sound's settings", ! proc.laneLocked (s));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, s] (int r)
    {
        if (r == 0) return;
        const int pat = shownPattern();
        if (r == 42) { proc.generateLane (s, false); return; }
        if (r == 50) { proc.setParam (slotId (s, "solo"), proc.value (slotId (s, "solo")) > 0.5f ? 0.0f : 1.0f); return; }
        if (r == 51) { proc.resetSlotParams (s, true); return; }
        proc.editSeq ([&] (SeqData& d)
        {
            auto& lane = d.pat[(size_t) pat][(size_t) s];
            if (r > 100 && r < 120) d.lane[(size_t) s].length = r - 100;
            else if (r > 30 && r <= 38) { for (int i = 0; i < numSteps; ++i) lane[(size_t) i] = (i % (r - 30) == 0) ? Step { lastVel, 0, 1.0f } : Step {}; }
            else if (r == 40) std::rotate (lane.begin(), lane.begin() + 1, lane.end());
            else if (r == 41) std::rotate (lane.rbegin(), lane.rbegin() + 1, lane.rend());
            else if (r == 43) lane = {};
        });
        repaint();
    });
}

void Deck::filesDropped (const juce::StringArray& files, int, int y)
{
    const int row = rowAt (y);
    dropRow = -1;
    if (row < 0) { repaint(); return; }
    const int s = slotOfRow (row);
    for (auto& f : files)
        if (juce::File (f).existsAsFile() && proc.setSlotSampleFromFile (s, juce::File (f))) { proc.selectedSlot = s; break; }
    repaint();
}

void Deck::tick()
{
    const float pp = proc.engine.playPos.load();
    bool dirty = std::floor (pp) != std::floor (lastPlay);
    lastPlay = pp;
    for (int s = 0; s < numSlots; ++s)
    {
        const int h = proc.engine.hitCounter[s].load();
        if (h != lastHits[(size_t) s]) { lastHits[(size_t) s] = h; flash[(size_t) s] = 1.0f; dirty = true; }
        else if (flash[(size_t) s] > 0) { flash[(size_t) s] = std::max (0.0f, flash[(size_t) s] - 0.12f); dirty = true; }
    }
    const int pat = (int) proc.value ("pattern");
    if (! patChips[(size_t) pat]->getToggleState()) { refresh(); return; }
    if (dirty) repaint();
}
