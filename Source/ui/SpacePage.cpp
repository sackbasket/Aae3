#include "SpacePage.h"

using namespace engine;
using namespace ui::col;

static juce::String filterKey (const Filter& f, int changes)
{
    juce::String k = f.text + "|" + juce::String (changes);
    for (bool b : f.types) k << (b ? "1" : "0");
    k << f.freqLo << f.freqHi << f.lenLo << f.lenHi << f.drumLo << f.drumHi << (int) f.favouritesOnly << (int) f.userOnly;
    return k;
}

// ============================================================================
SpaceMap::SpaceMap (PluginProcessor& p) : proc (p)
{
    setTooltip ("Click a dot: load it into the selected slot. Drag: scrub through sounds. Wheel / pinch: zoom. Right-drag: move. Double-click: reset view. Drop a folder here to add it.");
}

juce::Point<float> SpaceMap::toScreen (float x, float y) const
{
    auto r = getLocalBounds().toFloat().reduced (14.0f);
    return { r.getX() + ((x - cx) * zoom + 0.5f) * r.getWidth(), r.getY() + ((y - cy) * zoom + 0.5f) * r.getHeight() };
}

juce::Point<float> SpaceMap::toWorld (juce::Point<float> s) const
{
    auto r = getLocalBounds().toFloat().reduced (14.0f);
    return { (s.x - r.getX()) / r.getWidth() - 0.5f, (s.y - r.getY()) / r.getHeight() - 0.5f };
}

int SpaceMap::nearest (juce::Point<float> sp, float maxDist, bool onlyPassing) const
{
    int best = -1; float bd = maxDist * maxDist;
    auto& lib = *proc.library;
    for (int i = 0; i < lib.size(); ++i)
    {
        if (onlyPassing && i < (int) passCache.size() && ! passCache[(size_t) i]) continue;
        const auto p = toScreen (lib.info (i).x, lib.info (i).y);
        const float d = p.getDistanceSquaredFrom (sp);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

void SpaceMap::paint (juce::Graphics& g)
{
    auto& lib = *proc.library;
    const auto key = filterKey (proc.filter, lib.changeCount());
    if (key != passKey || (int) passCache.size() != lib.size())
    {
        passKey = key;
        passCache.assign ((size_t) lib.size(), 1);
        for (int i = 0; i < lib.size(); ++i) passCache[(size_t) i] = lib.passes (i, proc.filter) ? 1 : 0;
    }
    auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141824), b.getCentreX(), b.getCentreY(), juce::Colour (0xff0b0d12), b.getX(), b.getY(), true));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (line.withAlpha (0.35f));
    for (int i = 1; i < 8; ++i)
    {
        const auto p = toScreen (i / 8.0f, i / 8.0f);
        g.drawVerticalLine ((int) p.x, b.getY(), b.getBottom());
        g.drawHorizontalLine ((int) p.y, b.getX(), b.getRight());
    }
    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (2));
    // trails between recent picks
    for (size_t k = 1; k < history.size(); ++k)
    {
        const auto& a = lib.info (history[k - 1]); const auto& c = lib.info (history[k]);
        g.setColour (bright.withAlpha (0.08f + 0.35f * (float) k / (float) history.size()));
        g.drawLine (juce::Line<float> (toScreen (a.x, a.y), toScreen (c.x, c.y)), 1.2f);
    }
    const float rad = 2.6f + std::sqrt (zoom) * 1.1f;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < lib.size(); ++i)
        {
            const bool ok = passCache[(size_t) i] != 0;
            if ((pass == 0) == ok) continue;   // dim ones first, matching ones on top
            const auto& s = lib.info (i);
            const auto p = toScreen (s.x, s.y);
            if (! b.expanded (10).contains (p)) continue;
            auto c = ui::typeColour (s.type);
            g.setColour (ok ? c.withAlpha (0.88f) : c.withAlpha (0.10f));
            const float rr = s.user ? rad * 0.85f : rad;
            if (s.user) g.drawEllipse (p.x - rr, p.y - rr, rr * 2, rr * 2, 1.4f);
            else g.fillEllipse (p.x - rr, p.y - rr, rr * 2, rr * 2);
            if (ok && proc.library->isFavourite (i)) { g.setColour (juce::Colour (0xffff5a7a)); g.fillEllipse (p.x + rr - 1, p.y - rr - 2, 3.5f, 3.5f); }
        }
    // slots
    for (int s = 0; s < numSlots; ++s)
    {
        const int idx = proc.getSlotSample (s);
        if (idx < 0) continue;
        const auto& si = lib.info (idx);
        const auto p = toScreen (si.x, si.y);
        const bool sel = proc.selectedSlot == s;
        const float r0 = sel ? 10.0f : 7.5f;
        const float pr = r0 + 9.0f * pulse[(size_t) s];
        g.setColour (ui::typeColour (si.type).withAlpha (0.5f * pulse[(size_t) s]));
        g.drawEllipse (p.x - pr, p.y - pr, pr * 2, pr * 2, 2.0f);
        g.setColour (sel ? bright : ui::typeColour (si.type).brighter (0.3f));
        g.drawEllipse (p.x - r0, p.y - r0, r0 * 2, r0 * 2, sel ? 2.0f : 1.3f);
        g.setFont (ui::font (10.0f, true));
        g.drawText (juce::String (s + 1), juce::Rectangle<float> (p.x + r0 - 2, p.y - r0 - 11, 14, 12), juce::Justification::centredLeft);
    }
    if (hover >= 0 && hover < lib.size())
    {
        const auto& s = lib.info (hover);
        const auto p = toScreen (s.x, s.y);
        const juce::String txt = s.name + "  ·  " + typeLabel (s.type) + (s.user ? "  ·  " + s.file.getParentDirectory().getFileName() : juce::String());
        g.setFont (ui::font (12.0f, true));
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (ui::font (12.0f, true), txt) + 14.0f;
        auto box = juce::Rectangle<float> (p.x + 10, p.y - 24, w, 20);
        if (box.getRight() > b.getRight() - 4) box.setX (p.x - 10 - w);
        if (box.getY() < 4) box.setY (p.y + 8);
        g.setColour (panelHi.withAlpha (0.95f)); g.fillRoundedRectangle (box, 4.0f);
        g.setColour (ui::typeColour (s.type)); g.drawRoundedRectangle (box, 4.0f, 1.0f);
        g.setColour (bright); g.drawText (txt, box, juce::Justification::centred);
    }
    g.restoreState();
    if (lib.size() == 0)
    {
        g.setColour (dim); g.setFont (ui::font (14.0f));
        g.drawText ("Factory library not found - reinstall Aae3", getLocalBounds(), juce::Justification::centred);
    }
    g.setColour (dim);
    g.setFont (ui::font (10.5f));
    g.drawText (juce::String (std::count (passCache.begin(), passCache.end(), 1)) + " / " + juce::String (lib.size()) + " sounds"
                    + (zoom > 1.01f ? "   zoom " + juce::String (zoom, 1) + "x" : juce::String()),
                getLocalBounds().reduced (10, 6), juce::Justification::bottomLeft);
}

void SpaceMap::pick (int idx)
{
    if (idx < 0) return;
    const int s = proc.selectedSlot;
    if (proc.sampleLock[(size_t) s]) return;
    proc.setSlotSample (s, idx, true);
    if (history.empty() || history.back() != idx) history.push_back (idx);
    if (history.size() > 12) history.erase (history.begin());
    lastPick = idx;
    repaint();
}

void SpaceMap::mouseDown (const juce::MouseEvent& e)
{
    panning = e.mods.isPopupMenu() || e.mods.isMiddleButtonDown();
    if (panning) { panStart = e.position; panCx = cx; panCy = cy; return; }
    pick (nearest (e.position, 14.0f, false));
    if (lastPick >= 0) proc.refreshSimilar (proc.selectedSlot, proc.filter);
}

void SpaceMap::mouseDrag (const juce::MouseEvent& e)
{
    if (panning)
    {
        auto r = getLocalBounds().toFloat().reduced (14.0f);
        cx = juce::jlimit (0.0f, 1.0f, panCx - (e.position.x - panStart.x) / r.getWidth() / zoom);
        cy = juce::jlimit (0.0f, 1.0f, panCy - (e.position.y - panStart.y) / r.getHeight() / zoom);
        repaint();
        return;
    }
    const auto now = juce::Time::getMillisecondCounter();
    const int i = nearest (e.position, 10.0f, true);
    hover = i;
    if (i >= 0 && i != lastPick && now - lastScrubMs > 45) { pick (i); lastScrubMs = now; }
    repaint();
}

void SpaceMap::mouseUp (const juce::MouseEvent&)
{
    if (! panning && lastPick >= 0) proc.refreshSimilar (proc.selectedSlot, proc.filter);
    panning = false;
}

void SpaceMap::mouseMove (const juce::MouseEvent& e)
{
    const int h = nearest (e.position, 10.0f, false);
    if (h != hover) { hover = h; repaint(); }
}

void SpaceMap::zoomAround (juce::Point<float> sp, float factor)
{
    const auto w = toWorld (sp);
    const float before = zoom;
    zoom = juce::jlimit (1.0f, 12.0f, zoom * factor);
    // keep the world point under the cursor fixed
    const float wx = cx + w.x / before, wy = cy + w.y / before;
    cx = juce::jlimit (0.0f, 1.0f, wx - w.x / zoom);
    cy = juce::jlimit (0.0f, 1.0f, wy - w.y / zoom);
    if (zoom <= 1.0f) cx = cy = 0.5f;
    repaint();
}

void SpaceMap::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    zoomAround (e.position, std::pow (1.0f + 0.9f, w.deltaY));
}

void SpaceMap::mouseMagnify (const juce::MouseEvent& e, float s) { zoomAround (e.position, s); }

void SpaceMap::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
    {
        juce::File file (f);
        if (file.isDirectory()) proc.library->addUserFolder (file);
        else proc.setSlotSampleFromFile (proc.selectedSlot, file);
    }
    repaint();
}

void SpaceMap::focusOn (int idx)
{
    if (idx < 0 || zoom <= 1.01f) return;
    cx = proc.library->info (idx).x; cy = proc.library->info (idx).y;
}

void SpaceMap::tick()
{
    bool any = false;
    for (int s = 0; s < numSlots; ++s)
    {
        const int h = proc.engine.hitCounter[s].load();
        if (h != lastHits[(size_t) s]) { lastHits[(size_t) s] = h; pulse[(size_t) s] = 1.0f; any = true; }
        else if (pulse[(size_t) s] > 0) { pulse[(size_t) s] = std::max (0.0f, pulse[(size_t) s] - 0.09f); any = true; }
    }
    if (proc.library->changeCount() != libChanges) { libChanges = proc.library->changeCount(); any = true; }
    if (any) repaint();
}

// ============================================================================
juce::Rectangle<int> SimilarList::itemRect (int i) const
{
    const int cols = 2, rows = 8;
    const int w = getWidth() / cols, h = getHeight() / rows;
    return { (i / rows) * w, (i % rows) * h, w, h };
}

void SimilarList::paint (juce::Graphics& g)
{
    const int s = proc.selectedSlot;
    const auto& l = proc.similarList[(size_t) s];
    g.setFont (ui::font (11.5f));
    for (int i = 0; i < (int) l.size() && i < 16; ++i)
    {
        auto r = itemRect (i).reduced (1);
        const bool cur = i == proc.similarPos[(size_t) s];
        const auto& si = proc.library->info (l[(size_t) i]);
        g.setColour (cur ? panelHi.brighter (0.1f) : panelHi.darker (0.1f));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        g.setColour (ui::typeColour (si.type));
        g.fillEllipse (juce::Rectangle<float> ((float) r.getX() + 5, r.getCentreY() - 3.0f, 6, 6));
        g.setColour (cur ? bright : text);
        g.drawFittedText ((i == 0 ? juce::String ("now: ") : juce::String (i) + ". ") + si.name, r.withTrimmedLeft (15), juce::Justification::centredLeft, 1, 0.7f);
    }
    if (l.empty()) { g.setColour (dim); g.drawText ("no similar sounds for this filter", getLocalBounds(), juce::Justification::centred); }
}

void SimilarList::mouseDown (const juce::MouseEvent& e)
{
    const int s = proc.selectedSlot;
    const auto& l = proc.similarList[(size_t) s];
    for (int i = 0; i < (int) l.size() && i < 16; ++i)
        if (itemRect (i).contains (e.getPosition()))
        {
            if (proc.sampleLock[(size_t) s]) return;
            proc.similarPos[(size_t) s] = i;
            proc.setSlotSample (s, l[(size_t) i], true);
            repaint();
            return;
        }
}

// ============================================================================
SpacePage::SpacePage (PluginProcessor& p) : map (p), proc (p), similar (p)
{
    addAndMakeVisible (map);
    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty ("search name, kit, folder...  e.g. 808", dim);
    search.setFont (ui::font (13.0f));
    search.setColour (juce::TextEditor::outlineColourId, line.brighter (0.2f));
    search.setColour (juce::TextEditor::focusedOutlineColourId, ui::col::accent);
    search.onTextChange = [this] { proc.filter.text = search.getText(); filterChanged(); };
    search.onEscapeKey = [this] { search.clear(); proc.filter.text.clear(); filterChanged(); };
    for (int t = 0; t < kNumTypes; ++t)
    {
        auto c = std::make_unique<ui::Chip> (typeLabel (t), ui::typeColour (t));
        c->setClickingTogglesState (true);
        c->setToggleState (true, juce::dontSendNotification);
        c->setTooltip ("Show " + juce::String (typeLabel (t)) + " sounds. Alt-click: only this type");
        c->onClick = [this, t]
        {
            if (juce::ModifierKeys::currentModifiers.isAltDown())
                for (int k = 0; k < kNumTypes; ++k) proc.filter.types[(size_t) k] = k == t;
            else proc.filter.types[(size_t) t] = typeChips[(size_t) t]->getToggleState();
            syncFilterControls();
            filterChanged();
        };
        addAndMakeVisible (*c);
        typeChips.push_back (std::move (c));
    }
    for (auto* s : { &freqRange, &lenRange, &drumRange })
    {
        addAndMakeVisible (s);
        s->setRange (0.0, 1.0, 0.001);
        s->setMinAndMaxValues (0.0, 1.0, juce::dontSendNotification);
        s->setColour (juce::Slider::trackColourId, ui::col::accent.withAlpha (0.7f));
        s->setColour (juce::Slider::backgroundColourId, panelHi);
        s->setColour (juce::Slider::thumbColourId, bright);
        s->onValueChange = [this]
        {
            auto& f = proc.filter;
            f.freqLo = (float) freqRange.getMinValue(); f.freqHi = (float) freqRange.getMaxValue();
            f.lenLo = (float) lenRange.getMinValue(); f.lenHi = (float) lenRange.getMaxValue();
            f.drumLo = (float) drumRange.getMinValue(); f.drumHi = (float) drumRange.getMaxValue();
            filterChanged();
        };
    }
    freqRange.setTooltip ("Brightness: dark ... bright");
    lenRange.setTooltip ("Length: short ... long");
    drumRange.setTooltip ("Drumminess: tonal / long ... punchy / percussive");
    for (auto* c : { &favOnly, &userOnly, &live }) { c->setClickingTogglesState (true); addAndMakeVisible (c); }
    favOnly.onClick = [this] { proc.filter.favouritesOnly = favOnly.getToggleState(); filterChanged(); };
    userOnly.onClick = [this] { proc.filter.userOnly = userOnly.getToggleState(); filterChanged(); };
    live.setTooltip ("Live filter: every filter change rebuilds the kit (unlocked slots get a matching sound of the same type)");
    addAndMakeVisible (resetFilter);
    resetFilter.onClick = [this] { proc.filter = Filter(); search.clear(); syncFilterControls(); filterChanged(); };

    for (auto* c : { &fav, &refreshBtn, &kitPrev, &kitNext, &addFolder, &rescan }) addAndMakeVisible (c);
    fav.setClickingTogglesState (true);
    fav.setTooltip ("Mark the selected slot's sound as a favourite");
    fav.onClick = [this] { proc.library->setFavourite (proc.getSlotSample (proc.selectedSlot), fav.getToggleState()); map.repaint(); };
    refreshBtn.setTooltip ("Rebuild this list around the current sound and filters");
    refreshBtn.onClick = [this] { proc.refreshSimilar (proc.selectedSlot, proc.filter); similar.repaint(); };
    kitPrev.setTooltip ("Whole kit: every unlocked slot steps back in its similarity list");
    kitNext.setTooltip ("Whole kit: every unlocked slot steps to its next similar sound");
    kitPrev.onClick = [this] { proc.stepKitSimilar (-1, proc.filter); };
    kitNext.onClick = [this] { proc.stepKitSimilar (1, proc.filter); };
    addAndMakeVisible (similar);
    addFolder.setTooltip ("Add a folder of your own samples. They are analysed and placed on the map. Right-click to remove folders.");
    addFolder.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu() || ! proc.library->getUserFolders().isEmpty())
        {
            juce::PopupMenu m;
            m.addItem (1, "Add folder...");
            m.addSeparator();
            const auto folders = proc.library->getUserFolders();
            for (int i = 0; i < folders.size(); ++i) m.addItem (100 + i, "Remove  " + folders[i]);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addFolder), [this, folders] (int r)
            {
                if (r >= 100) proc.library->removeUserFolder (folders[r - 100]);
                else if (r == 1) chooseFolder();
            });
            return;
        }
        chooseFolder();
    };
    rescan.onClick = [this] { proc.library->rescanUserFolders(); };
    syncFilterControls();
}

void SpacePage::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Add a sample folder", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.isDirectory()) proc.library->addUserFolder (f);
        repaint();
    });
}

void SpacePage::syncFilterControls()
{
    const auto& f = proc.filter;
    for (int t = 0; t < kNumTypes; ++t) typeChips[(size_t) t]->setToggleState (f.types[(size_t) t], juce::dontSendNotification);
    freqRange.setMinAndMaxValues (f.freqLo, f.freqHi, juce::dontSendNotification);
    lenRange.setMinAndMaxValues (f.lenLo, f.lenHi, juce::dontSendNotification);
    drumRange.setMinAndMaxValues (f.drumLo, f.drumHi, juce::dontSendNotification);
    favOnly.setToggleState (f.favouritesOnly, juce::dontSendNotification);
    userOnly.setToggleState (f.userOnly, juce::dontSendNotification);
    if (search.getText() != f.text) search.setText (f.text, false);
}

void SpacePage::filterChanged()
{
    if (live.getToggleState())
    {
        auto& rnd = juce::Random::getSystemRandom();
        for (int s = 0; s < numSlots; ++s)
        {
            if (proc.sampleLock[(size_t) s]) continue;
            const int cur = proc.getSlotSample (s);
            const int type = cur >= 0 ? proc.library->info (cur).type : kPerc;
            const int pickIdx = proc.library->randomOfType (type, proc.filter, rnd);
            if (pickIdx >= 0 && proc.library->passes (pickIdx, proc.filter)) proc.setSlotSample (s, pickIdx);
        }
    }
    for (int s = 0; s < numSlots; ++s) proc.refreshSimilar (s, proc.filter);
    map.repaint();
    similar.repaint();
}

void SpacePage::resized()
{
    auto r = getLocalBounds().reduced (8, 8);
    panel = r.removeFromRight (392);
    r.removeFromRight (8);
    map.setBounds (r);

    auto p = panel.reduced (10, 4);
    filterArea = p.removeFromTop (174);
    auto f = filterArea;
    f.removeFromTop (18);
    search.setBounds (f.removeFromTop (24)); f.removeFromTop (6);
    auto row1 = f.removeFromTop (20); f.removeFromTop (3);
    auto row2 = f.removeFromTop (20); f.removeFromTop (6);
    const int cw1 = (row1.getWidth() - 4 * 3) / 5;
    for (int t = 0; t < 5; ++t) { typeChips[(size_t) t]->setBounds (row1.removeFromLeft (cw1)); row1.removeFromLeft (3); }
    const int cw2 = (row2.getWidth() - 3 * 3) / 4;
    for (int t = 5; t < 9; ++t) { typeChips[(size_t) t]->setBounds (row2.removeFromLeft (cw2)); row2.removeFromLeft (3); }
    for (auto* s : { &freqRange, &lenRange, &drumRange }) { s->setBounds (f.removeFromTop (15).withTrimmedLeft (70)); f.removeFromTop (2); }
    f.removeFromTop (4);
    auto tg = f.removeFromTop (20);
    favOnly.setBounds (tg.removeFromLeft (78)); tg.removeFromLeft (4);
    userOnly.setBounds (tg.removeFromLeft (82)); tg.removeFromLeft (4);
    live.setBounds (tg.removeFromLeft (50));
    resetFilter.setBounds (tg.removeFromRight (54));

    p.removeFromTop (6);
    slotArea = p.removeFromTop (138);
    auto sa = slotArea;
    auto head = sa.removeFromTop (22);
    refreshBtn.setBounds (head.removeFromRight (62).reduced (0, 1)); head.removeFromRight (4);
    fav.setBounds (head.removeFromRight (40).reduced (0, 1));
    sa.removeFromTop (4);
    similar.setBounds (sa);

    p.removeFromTop (4);
    kitArea = p.removeFromTop (22);
    auto ka = kitArea;
    kitNext.setBounds (ka.removeFromRight (26)); ka.removeFromRight (3);
    kitPrev.setBounds (ka.removeFromRight (26));
    p.removeFromTop (4);
    userArea = p.removeFromTop (22);
    auto ua = userArea;
    rescan.setBounds (ua.removeFromRight (60)); ua.removeFromRight (4);
    addFolder.setBounds (ua.removeFromRight (70));
}

void SpacePage::paint (juce::Graphics& g)
{
    g.setColour (panel.isEmpty() ? bg : ui::col::panel);
    g.fillRoundedRectangle (panel.toFloat(), 6.0f);
    g.setFont (ui::font (11.0f, true));
    g.setColour (dim);
    auto p = panel.reduced (10, 6);
    g.drawText ("FILTER", filterArea.withHeight (16), juce::Justification::centredLeft);
    const char* names[] = { "Bright", "Length", "Punch" };
    juce::Slider* sl[] = { &freqRange, &lenRange, &drumRange };
    for (int i = 0; i < 3; ++i) g.drawText (names[i], juce::Rectangle<int> (filterArea.getX(), sl[i]->getY(), 68, sl[i]->getHeight()), juce::Justification::centredLeft);
    const int s = proc.selectedSlot;
    const int idx = proc.getSlotSample (s);
    g.setColour (idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim);
    g.drawText ("SLOT " + juce::String (s + 1) + "  " + proc.getSlotSampleName (s).toUpperCase() + (proc.sampleLock[(size_t) s] ? "  (locked)" : ""),
                slotArea.withHeight (22).withRight (fav.getX() - 4), juce::Justification::centredLeft);
    g.setColour (dim);
    g.drawText ("KIT SIMILARITY", kitArea, juce::Justification::centredLeft);
    const auto prog = proc.library->scanProgress();
    const int nUser = [&] { int n = 0; for (int i = 0; i < proc.library->size(); ++i) if (proc.library->info (i).user) ++n; return n; }();
    g.drawText (prog >= 0 ? "MY SAMPLES  scanning " + juce::String ((int) (prog * 100)) + "%"
                          : "MY SAMPLES  " + juce::String (nUser) + " in " + juce::String (proc.library->getUserFolders().size()) + " folders",
                userArea.withRight (addFolder.getX() - 4), juce::Justification::centredLeft);
    juce::ignoreUnused (p);
}

void SpacePage::refresh()
{
    const int idx = proc.getSlotSample (proc.selectedSlot);
    fav.setToggleState (idx >= 0 && proc.library->isFavourite (idx), juce::dontSendNotification);
    similar.repaint();
    map.repaint();
    repaint();
}

void SpacePage::tick()
{
    map.tick();
    const float pr = proc.library->scanProgress();
    if (pr != lastProg) { lastProg = pr; repaint (userArea); if (pr < 0) filterChanged(); }
}
