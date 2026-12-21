#include "PlaygroundPage.h"

using namespace engine;
using namespace ui::col;

static constexpr int rowHeaderW = 150, colHeaderH = 22;
static int slotOfRow (int r) { return numSlots - 1 - r; }

PlaygroundPage::PlaygroundPage (PluginProcessor& p) : proc (p)
{
    for (auto* c : { &beatMode, &sampleMode, &random, &accept, &cancel, &prevPage, &nextPage }) addAndMakeVisible (c);
    beatMode.setRadioGroupId (77); sampleMode.setRadioGroupId (77);
    beatMode.setClickingTogglesState (true); sampleMode.setClickingTogglesState (true);
    beatMode.setToggleState (true, juce::dontSendNotification);
    beatMode.onClick = [this] { mode = 0; firstCol = 0; refresh(); };
    sampleMode.onClick = [this] { mode = 1; firstCol = 0; for (int s = 0; s < numSlots; ++s) proc.refreshSimilar (s, proc.filter); refresh(); };
    random.setTooltip ("Randomize every unlocked lane");
    random.onClick = [this] { randomize(); };
    accept.setTooltip ("Keep the changes");
    cancel.setTooltip ("Go back to exactly how things were when you opened the Playground");
    accept.onClick = [this] { proc.playgroundSnap.valid = false; proc.takeSnapshot(); repaint(); };
    cancel.onClick = [this] { proc.restoreSnapshot(); proc.takeSnapshot(); refresh(); };
    prevPage.onClick = [this] { firstCol = std::max (0, firstCol - visibleColumns()); repaint(); };
    nextPage.onClick = [this] { firstCol = std::min (std::max (0, numColumns() - visibleColumns()), firstCol + visibleColumns()); repaint(); };
    for (int s = 0; s < numSlots; ++s)
    {
        locks[(size_t) s] = std::make_unique<ui::Chip> ("");
        locks[(size_t) s]->drawLock = true;
        locks[(size_t) s]->setClickingTogglesState (true);
        locks[(size_t) s]->onClick = [this, s]
        {
            (mode == 0 ? proc.beatLock : proc.sampleLock)[(size_t) s] = locks[(size_t) s]->getToggleState();
            ++proc.modelVersion;
        };
        addAndMakeVisible (*locks[(size_t) s]);
    }
}

void PlaygroundPage::enter()
{
    if (! proc.playgroundSnap.valid) proc.takeSnapshot();
    if (mode == 1) for (int s = 0; s < numSlots; ++s) proc.refreshSimilar (s, proc.filter);
    refresh();
}

int PlaygroundPage::numColumns() const { return mode == 0 ? (int) proc.presets.size() : 15; }
int PlaygroundPage::visibleColumns() const { return mode == 0 ? 10 : 8; }

juce::Rectangle<int> PlaygroundPage::cellRect (int row, int vc) const
{
    const int cw = (grid.getWidth() - rowHeaderW) / visibleColumns();
    const int rh = (grid.getHeight() - colHeaderH) / numSlots;
    return { grid.getX() + rowHeaderW + vc * cw, grid.getY() + colHeaderH + row * rh, cw, rh };
}

juce::Rectangle<int> PlaygroundPage::colHeaderRect (int vc) const
{
    auto c = cellRect (0, vc);
    return { c.getX(), grid.getY(), c.getWidth(), colHeaderH };
}

void PlaygroundPage::resized()
{
    auto r = getLocalBounds().reduced (8, 8);
    topBar = r.removeFromTop (26);
    r.removeFromTop (6);
    grid = r;
    auto t = topBar;
    beatMode.setBounds (t.removeFromLeft (120)); t.removeFromLeft (4);
    sampleMode.setBounds (t.removeFromLeft (130)); t.removeFromLeft (16);
    random.setBounds (t.removeFromLeft (80));
    nextPage.setBounds (t.removeFromRight (28)); t.removeFromRight (3);
    prevPage.setBounds (t.removeFromRight (28)); t.removeFromRight (16);
    cancel.setBounds (t.removeFromRight (80)); t.removeFromRight (4);
    accept.setBounds (t.removeFromRight (80));
    const int rh = (grid.getHeight() - colHeaderH) / numSlots;
    for (int row = 0; row < numSlots; ++row)
        locks[(size_t) slotOfRow (row)]->setBounds (grid.getX() + rowHeaderW - 30, grid.getY() + colHeaderH + row * rh + (rh - 20) / 2, 22, 20);
}

bool PlaygroundPage::laneMatches (int s, int pi) const
{
    const auto& pr = proc.presets[(size_t) pi].seq;
    const auto& cur = proc.getSeq();
    for (int p = 0; p < 2; ++p)
        for (int st = 0; st < numSteps; ++st)
        {
            const auto& a = pr.pat[(size_t) p][(size_t) s][(size_t) st];
            const auto& b = cur.pat[(size_t) p][(size_t) s][(size_t) st];
            if ((a.vel > 0) != (b.vel > 0) || a.roll != b.roll) return false;
        }
    return true;
}

void PlaygroundPage::paint (juce::Graphics& g)
{
    g.setColour (ui::col::panel);
    g.fillRoundedRectangle (grid.toFloat().expanded (4), 6.0f);
    g.setFont (ui::font (11.0f));
    g.setColour (proc.playgroundSnap.valid ? dim : dim.darker (0.3f));
    auto info = topBar.withX (random.getRight() + 14).withRight (accept.getX() - 96);
    g.drawFittedText (mode == 0 ? "Click a pattern to swap it into that lane. Arrow above a column: use it for every unlocked lane."
                                : "Click a sound to swap it in (from each slot's similar list, follows the Space filter). Arrow: whole column.",
                      info, juce::Justification::centredLeft, 2, 0.8f);
    const int vis = visibleColumns(), total = numColumns();
    // column headers
    for (int vc = 0; vc < vis && firstCol + vc < total; ++vc)
    {
        auto h = colHeaderRect (vc).reduced (2, 2);
        const bool hov = hoverCell.y == -2 && hoverCell.x == vc;
        g.setColour (hov ? panelHi.brighter (0.15f) : panelHi);
        g.fillRoundedRectangle (h.toFloat(), 3.0f);
        g.setColour (hov ? bright : text);
        g.setFont (ui::font (10.5f, true));
        const juce::String name = mode == 0 ? proc.presets[(size_t) (firstCol + vc)].name : "Similar " + juce::String (firstCol + vc + 1);
        juce::Path tri;
        const float tx = (float) h.getX() + 9.0f, ty = (float) h.getCentreY();
        tri.addTriangle (tx - 4, ty - 2.5f, tx + 4, ty - 2.5f, tx, ty + 3);
        g.fillPath (tri);
        g.drawFittedText (name, h.withTrimmedLeft (16).reduced (2, 0), juce::Justification::centred, 1, 0.6f);
    }
    const int rh = (grid.getHeight() - colHeaderH) / numSlots;
    for (int row = 0; row < numSlots; ++row)
    {
        const int s = slotOfRow (row);
        const int idx = proc.getSlotSample (s);
        const auto c = idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim;
        auto hdr = juce::Rectangle<int> (grid.getX(), grid.getY() + colHeaderH + row * rh, rowHeaderW - 34, rh).reduced (4, 2);
        g.setColour (c);
        g.setFont (ui::font (10.0f, true));
        g.drawText (juce::String (s + 1) + "  " + (idx >= 0 ? juce::String (typeLabel (proc.library->info (idx).type)).toUpperCase() : "EMPTY"), hdr.withHeight (hdr.getHeight() / 2).withTrimmedTop (2), juce::Justification::bottomLeft);
        g.setColour (text);
        g.setFont (ui::font (11.0f));
        g.drawFittedText (proc.getSlotSampleName (s), hdr.withTrimmedTop (hdr.getHeight() / 2), juce::Justification::topLeft, 1, 0.7f);
        for (int vc = 0; vc < vis && firstCol + vc < total; ++vc)
        {
            const int col = firstCol + vc;
            auto cell = cellRect (row, vc).reduced (2, 2).toFloat();
            const bool hov = hoverCell.x == vc && hoverCell.y == row;
            if (mode == 0)
            {
                const bool cur = laneMatches (s, col);
                g.setColour (cur ? c.withAlpha (0.22f) : (hov ? panelHi.brighter (0.1f) : panelHi.darker (0.15f)));
                g.fillRoundedRectangle (cell, 3.0f);
                if (cur) { g.setColour (c); g.drawRoundedRectangle (cell, 3.0f, 1.0f); }
                const auto& lane = proc.presets[(size_t) col].seq.pat[0][(size_t) s];
                const float w = (cell.getWidth() - 6) / numSteps;
                for (int st = 0; st < numSteps; ++st)
                {
                    const auto& x = lane[(size_t) st];
                    auto b = juce::Rectangle<float> (cell.getX() + 3 + st * w, cell.getY() + 4, w - 1, cell.getHeight() - 8);
                    g.setColour (st % 4 == 0 ? line.brighter (0.15f) : line);
                    g.fillRect (b.withTop (b.getBottom() - 2));
                    if (x.vel > 0)
                    {
                        g.setColour (c.withAlpha (0.5f + 0.5f * x.vel));
                        g.fillRect (b.withTop (b.getBottom() - b.getHeight() * (0.3f + 0.7f * x.vel)));
                    }
                }
            }
            else
            {
                const auto& l = proc.similarList[(size_t) s];
                const int k = col + 1;   // 0 is the anchor
                g.setColour (hov ? panelHi.brighter (0.1f) : panelHi.darker (0.15f));
                if (k < (int) l.size() && proc.getSlotSample (s) == l[(size_t) k]) g.setColour (c.withAlpha (0.22f));
                g.fillRoundedRectangle (cell, 3.0f);
                if (k < (int) l.size())
                {
                    const auto& si = proc.library->info (l[(size_t) k]);
                    g.setColour (ui::typeColour (si.type));
                    g.fillEllipse (cell.getX() + 6, cell.getCentreY() - 4, 8, 8);
                    g.setColour (text);
                    g.setFont (ui::font (10.5f));
                    g.drawFittedText (si.name, cell.withTrimmedLeft (18).reduced (2, 1).toNearestInt(), juce::Justification::centredLeft, 2, 0.7f);
                }
            }
        }
    }
    g.setColour (dim);
    g.setFont (ui::font (10.5f));
    g.drawText (juce::String (firstCol + 1) + "-" + juce::String (std::min (total, firstCol + vis)) + " of " + juce::String (total),
                juce::Rectangle<int> (accept.getX() - 90, topBar.getY(), 84, topBar.getHeight()), juce::Justification::centredRight);
}

void PlaygroundPage::mouseMove (const juce::MouseEvent& e)
{
    juce::Point<int> h { -1, -1 };
    for (int vc = 0; vc < visibleColumns(); ++vc)
    {
        if (colHeaderRect (vc).contains (e.getPosition())) h = { vc, -2 };
        for (int row = 0; row < numSlots; ++row) if (cellRect (row, vc).contains (e.getPosition())) h = { vc, row };
    }
    if (h != hoverCell) { hoverCell = h; repaint(); }
}

void PlaygroundPage::mouseDown (const juce::MouseEvent& e)
{
    if (! proc.playgroundSnap.valid) proc.takeSnapshot();
    for (int vc = 0; vc < visibleColumns() && firstCol + vc < numColumns(); ++vc)
    {
        if (colHeaderRect (vc).contains (e.getPosition())) { applyColumn (firstCol + vc); return; }
        for (int row = 0; row < numSlots; ++row)
            if (cellRect (row, vc).contains (e.getPosition())) { applyCell (slotOfRow (row), firstCol + vc); proc.selectedSlot = slotOfRow (row); return; }
    }
}

void PlaygroundPage::applyCell (int s, int col)
{
    if (mode == 0)
    {
        const auto& pr = proc.presets[(size_t) col].seq;
        proc.editSeq ([&] (SeqData& d) { d.pat[0][(size_t) s] = pr.pat[0][(size_t) s]; d.pat[1][(size_t) s] = pr.pat[1][(size_t) s]; });
    }
    else
    {
        const auto& l = proc.similarList[(size_t) s];
        if (col + 1 < (int) l.size())
        {
            const auto keep = l;
            proc.setSlotSample (s, l[(size_t) col + 1], true);
            proc.similarList[(size_t) s] = keep;           // keep the column layout stable while auditioning
            proc.similarPos[(size_t) s] = col + 1;
        }
    }
    repaint();
}

void PlaygroundPage::applyColumn (int col)
{
    for (int s = 0; s < numSlots; ++s)
    {
        if ((mode == 0 ? proc.beatLock : proc.sampleLock)[(size_t) s]) continue;
        applyCell (s, col);
    }
}

void PlaygroundPage::randomize()
{
    if (! proc.playgroundSnap.valid) proc.takeSnapshot();
    auto& rnd = juce::Random::getSystemRandom();
    for (int s = 0; s < numSlots; ++s)
    {
        if (mode == 0)
        {
            if (proc.beatLock[(size_t) s] || proc.presets.empty()) continue;
            // prefer presets that actually have something on this lane
            int pick = rnd.nextInt ((int) proc.presets.size());
            for (int tries = 0; tries < 8; ++tries)
            {
                bool any = false;
                for (auto& st : proc.presets[(size_t) pick].seq.pat[0][(size_t) s]) any |= st.vel > 0;
                if (any || rnd.nextFloat() < 0.15f) break;
                pick = rnd.nextInt ((int) proc.presets.size());
            }
            applyCell (s, pick);
        }
        else
        {
            if (proc.sampleLock[(size_t) s]) continue;
            const int cur = proc.getSlotSample (s);
            const int type = cur >= 0 ? proc.library->info (cur).type : kPerc;
            const int idx = proc.library->randomOfType (type, proc.filter, rnd);
            if (idx >= 0) proc.setSlotSample (s, idx);
        }
    }
    if (mode == 1) for (int s = 0; s < numSlots; ++s) proc.refreshSimilar (s, proc.filter);
    repaint();
}

void PlaygroundPage::refresh()
{
    for (int s = 0; s < numSlots; ++s)
        locks[(size_t) s]->setToggleState ((mode == 0 ? proc.beatLock : proc.sampleLock)[(size_t) s], juce::dontSendNotification);
    accept.setEnabled (true);
    repaint();
}
