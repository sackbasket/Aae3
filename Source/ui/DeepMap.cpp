#include "DeepMap.h"

using namespace engine;
using namespace ui::col;

static juce::String filterKey (const Filter& f, int changes)
{
    juce::String k = f.text + "|" + juce::String (changes);
    for (bool b : f.types) k << (b ? "1" : "0");
    k << f.freqLo << f.freqHi << f.lenLo << f.lenHi << f.drumLo << f.drumHi << (int) f.favouritesOnly << (int) f.userOnly;
    return k;
}

DeepMap::DeepMap (PluginProcessor& p) : proc (p)
{
    setTooltip ("Click a dot: load it into the selected lane. Drag on a dot: scrub. Drag on empty space: move. "
                "Wheel / pinch: zoom. Shift-drag: lasso a region. Double-click: fit. Drop a folder to add it, or an audio file to slice it.");
}

void DeepMap::updateFilterCache()
{
    auto& lib = *proc.library;
    const auto key = filterKey (proc.filter, lib.changeCount());
    if (key != passKey || (int) passCache.size() != lib.size())
    {
        passKey = key;
        passCache.assign ((size_t) lib.size(), 1);
        for (int i = 0; i < lib.size(); ++i) passCache[(size_t) i] = lib.passes (i, proc.filter) ? 1 : 0;
        rebuildRings();
    }
}

void DeepMap::rebuildRings()
{
    rings.clear();
    auto& lib = *proc.library;
    for (int t = 0; t < kNumTypes; ++t)
    {
        double sx = 0, sy = 0; int n = 0;
        for (int i = 0; i < lib.size(); ++i)
            if (lib.info (i).type == t && ! lib.info (i).user) { sx += lib.info (i).x; sy += lib.info (i).y; ++n; }
        if (n < 6) continue;
        const float mx = (float) (sx / n), my = (float) (sy / n);
        double vx = 0, vy = 0;
        for (int i = 0; i < lib.size(); ++i)
            if (lib.info (i).type == t && ! lib.info (i).user) { vx += juce::square (lib.info (i).x - mx); vy += juce::square (lib.info (i).y - my); }
        rings.push_back ({ t, mx, my, 1.9f * (float) std::sqrt (vx / n), 1.9f * (float) std::sqrt (vy / n), n });
    }
}

void DeepMap::fit()
{
    updateFilterCache();
    auto& lib = *proc.library;
    float x0 = 1, y0 = 1, x1 = 0, y1 = 0; bool any = false;
    for (int i = 0; i < lib.size(); ++i)
        if (passCache[(size_t) i]) { x0 = std::min (x0, lib.info (i).x); y0 = std::min (y0, lib.info (i).y); x1 = std::max (x1, lib.info (i).x); y1 = std::max (y1, lib.info (i).y); any = true; }
    if (! any) { x0 = y0 = 0; x1 = y1 = 1; }
    const float w = std::max (0.05f, x1 - x0), h = std::max (0.05f, y1 - y0);
    auto fa = freeArea.toFloat().reduced (24.0f, 18.0f);
    scale = std::min (fa.getWidth() / w, fa.getHeight() / h);
    ox = fa.getCentreX() - (x0 + w * 0.5f) * scale;
    oy = fa.getCentreY() - (y0 + h * 0.5f) * scale;
    fitted = true;
    repaint();
}

void DeepMap::resized() { if (! fitted || getWidth() > 0) fit(); }

int DeepMap::nearest (juce::Point<float> sp, float maxDist, bool onlyPassing) const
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

void DeepMap::paint (juce::Graphics& g)
{
    updateFilterCache();
    auto& lib = *proc.library;
    const auto b = getLocalBounds().toFloat();
    g.fillAll (bg);
    // faint 40 px grid
    g.setColour (juce::Colour (0xff12141a));
    for (float x = std::fmod (ox, 40.0f); x < b.getWidth(); x += 40.0f) g.drawVerticalLine ((int) x, 0.0f, b.getBottom());
    for (float y = std::fmod (oy, 40.0f); y < b.getHeight(); y += 40.0f) g.drawHorizontalLine ((int) y, 0.0f, b.getRight());
    // cluster washes + dashed rings
    for (auto& r : rings)
    {
        const auto c = ui::typeColour (r.type);
        const auto p = toScreen (r.x, r.y);
        const float rx = r.rx * scale, ry = r.ry * scale;
        if (rx < 4) continue;
        juce::ColourGradient wash (c.withAlpha (0.10f), p.x, p.y, c.withAlpha (0.0f), p.x + rx * 1.3f, p.y, true);
        g.setGradientFill (wash);
        g.fillEllipse (p.x - rx * 1.3f, p.y - ry * 1.3f, rx * 2.6f, ry * 2.6f);
        juce::Path ring; ring.addEllipse (p.x - rx, p.y - ry, rx * 2, ry * 2);
        juce::Path dashed; const float dl[] = { 3.0f, 5.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, ring, dl, 2);
        g.setColour (c.withAlpha (0.28f)); g.fillPath (dashed);
        g.setFont (ui::condensed (10.5f, true));
        g.setColour (c.withAlpha (0.65f));
        g.drawText (juce::String (typeLabel (r.type)).toUpperCase(), juce::Rectangle<float> (p.x - 60, p.y - ry - 14, 120, 12), juce::Justification::centred);
    }
    g.saveState();
    g.reduceClipRegion (getLocalBounds());
    // trail of recent picks
    for (size_t k = 1; k < history.size(); ++k)
    {
        const auto& a = lib.info (history[k - 1]); const auto& c = lib.info (history[k]);
        g.setColour (bright.withAlpha (0.06f + 0.25f * (float) k / (float) history.size()));
        g.drawLine (juce::Line<float> (toScreen (a.x, a.y), toScreen (c.x, c.y)), 1.0f);
    }
    const float rad = 1.7f + std::sqrt (scale / 300.0f) * 0.9f;
    const bool halos = lib.size() < 3000;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < lib.size(); ++i)
        {
            const bool ok = passCache[(size_t) i] != 0;
            if ((pass == 0) == ok) continue;
            const auto& s = lib.info (i);
            const auto p = toScreen (s.x, s.y);
            if (! b.expanded (10).contains (p)) continue;
            const auto c = ui::typeColour (s.type);
            if (ok && halos) { g.setColour (c.withAlpha (0.10f)); g.fillEllipse (p.x - rad * 2.4f, p.y - rad * 2.4f, rad * 4.8f, rad * 4.8f); }
            g.setColour (ok ? c.withAlpha (0.92f) : c.withAlpha (0.10f));
            if (s.user) g.drawEllipse (p.x - rad - 0.5f, p.y - rad - 0.5f, rad * 2 + 1, rad * 2 + 1, 1.2f);
            else g.fillEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2);
            if (ok && proc.library->isFavourite (i)) { g.setColour (pink); g.fillEllipse (p.x + rad, p.y - rad - 2, 3.0f, 3.0f); }
        }
    // region of the selected lane
    const auto& rg = proc.region[(size_t) proc.selectedSlot];
    if (rg.on)
    {
        const auto c = ui::typeColour (lib.info (rg.items.front()).type);
        for (int i : rg.items)
        {
            const auto p = toScreen (lib.info (i).x, lib.info (i).y);
            g.setColour (c.withAlpha (0.8f)); g.drawEllipse (p.x - rad - 3, p.y - rad - 3, (rad + 3) * 2, (rad + 3) * 2, 1.0f);
        }
    }
    // constellation through the eight lanes
    juce::Path star; bool first = true;
    for (int s = 0; s < numSlots; ++s)
    {
        const int idx = proc.getSlotSample (s);
        if (idx < 0) continue;
        const auto p = toScreen (lib.info (idx).x, lib.info (idx).y);
        if (first) { star.startNewSubPath (p); first = false; } else star.lineTo (p);
    }
    { juce::Path dashed; const float dl[] = { 2.0f, 4.0f }; juce::PathStrokeType (1.0f).createDashedStroke (dashed, star, dl, 2); g.setColour (accent.withAlpha (0.30f)); g.fillPath (dashed); }
    // lane markers (squares)
    for (int s = 0; s < numSlots; ++s)
    {
        const int idx = proc.getSlotSample (s);
        if (idx < 0) continue;
        const auto& si = lib.info (idx);
        const auto p = toScreen (si.x, si.y);
        const bool sel = proc.selectedSlot == s;
        const bool muted = proc.value (slotId (s, "mute")) > 0.5f;
        const float hs = sel ? 6.0f : 4.5f;
        const auto c = ui::typeColour (si.type);
        if (pulse[(size_t) s] > 0) { const float pr = hs + 12.0f * (1.0f - pulse[(size_t) s]); g.setColour (c.withAlpha (0.5f * pulse[(size_t) s])); g.drawRect (p.x - pr, p.y - pr, pr * 2, pr * 2, 1.0f); }
        if (sel) { g.setColour (c.withAlpha (0.18f)); g.fillRect (p.x - hs - 4, p.y - hs - 4, (hs + 4) * 2, (hs + 4) * 2); }
        g.setColour (muted ? c.withAlpha (0.35f) : c);
        g.drawRect (p.x - hs, p.y - hs, hs * 2, hs * 2, sel ? 2.0f : 1.4f);
        if (sel) { g.setColour (bright); g.fillRect (p.x - 1.5f, p.y - 1.5f, 3.0f, 3.0f); }
        g.setFont (ui::mono (10.0f));
        g.setColour (muted ? dim : bright);
        g.drawText (juce::String (s + 1), juce::Rectangle<float> (p.x + hs + 3, p.y - hs - 7, 14, 12), juce::Justification::centredLeft);
        if (sel && scale > 220.0f)
        {
            g.setFont (ui::font (11.0f));
            g.setColour (text);
            g.drawText (si.name, juce::Rectangle<float> (p.x + hs + 3, p.y + 2, 160, 14), juce::Justification::centredLeft);
        }
    }
    // morph anchors + steering point
    if (steerMode)
    {
        juce::Point<float> a[3]; bool have[3] {};
        for (int k = 0; k < 3; ++k)
            if (morphAnchors[(size_t) k] >= 0 && morphAnchors[(size_t) k] < lib.size())
            {
                const auto& si = lib.info (morphAnchors[(size_t) k]);
                a[k] = toScreen (si.x, si.y); have[k] = true;
            }
        const auto sp = toScreen (steerPoint.x, steerPoint.y);
        const char* nm[] = { "A", "B", "C" };
        for (int k = 0; k < 3; ++k)
            if (have[k])
            {
                g.setColour (accent2.withAlpha (0.45f)); g.drawLine (juce::Line<float> (a[k], sp), 1.0f);
                g.setColour (accent2); g.fillEllipse (a[k].x - 5, a[k].y - 5, 10, 10);
                g.setColour (juce::Colour (0xff12040b)); g.setFont (ui::condensed (10.0f, true));
                g.drawText (nm[k], juce::Rectangle<float> (a[k].x - 5, a[k].y - 5, 10, 10), juce::Justification::centred);
            }
        g.setColour (accent.withAlpha (0.25f)); g.fillEllipse (sp.x - 11, sp.y - 11, 22, 22);
        g.setColour (accent); g.drawEllipse (sp.x - 6, sp.y - 6, 12, 12, 1.6f);
    }
    // lasso
    if (lassoPts.size() > 1)
    {
        juce::Path pl; pl.startNewSubPath (lassoPts.front());
        for (auto& q : lassoPts) pl.lineTo (q);
        pl.closeSubPath();
        g.setColour (accent.withAlpha (0.07f)); g.fillPath (pl);
        juce::Path dashed; const float dl[] = { 4.0f, 3.0f }; juce::PathStrokeType (1.2f).createDashedStroke (dashed, pl, dl, 2);
        g.setColour (accent); g.fillPath (dashed);
    }
    if (hover >= 0 && hover < lib.size())
    {
        const auto& s = lib.info (hover);
        const auto p = toScreen (s.x, s.y);
        const juce::String txt = s.name + "  /  " + typeLabel (s.type) + (s.user ? "  /  " + s.file.getParentDirectory().getFileName() : juce::String());
        g.setFont (ui::font (12.0f, true));
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (ui::font (12.0f, true), txt) + 14.0f;
        auto box = juce::Rectangle<float> (p.x + 10, p.y - 26, w, 20);
        if (box.getRight() > b.getRight() - 4) box.setX (p.x - 10 - w);
        if (box.getY() < 52) box.setY (p.y + 8);
        g.setColour (panel.withAlpha (0.96f)); g.fillRect (box);
        g.setColour (ui::typeColour (s.type)); g.drawRect (box, 1.0f);
        g.setColour (bright); g.drawText (txt, box, juce::Justification::centred);
    }
    g.restoreState();

    // mini-map
    {
        auto mm = miniMapRect().toFloat();
        g.setColour (panel.withAlpha (0.88f)); g.fillRect (mm);
        g.setColour (line); g.drawRect (mm, 1.0f);
        auto in = mm.reduced (5.0f);
        for (int i = 0; i < lib.size(); ++i)
        {
            if (! passCache[(size_t) i]) continue;
            const auto& s = lib.info (i);
            g.setColour (ui::typeColour (s.type).withAlpha (0.8f));
            g.fillRect (in.getX() + s.x * in.getWidth(), in.getY() + s.y * in.getHeight(), 1.5f, 1.5f);
        }
        const auto w0 = toWorld ({ 0.0f, 0.0f }), w1 = toWorld ({ (float) getWidth(), (float) getHeight() });
        auto vr = juce::Rectangle<float> (in.getX() + w0.x * in.getWidth(), in.getY() + w0.y * in.getHeight(), (w1.x - w0.x) * in.getWidth(), (w1.y - w0.y) * in.getHeight()).getIntersection (mm);
        g.setColour (accent.withAlpha (0.8f)); g.drawRect (vr, 1.0f);
    }
    g.setColour (dim);
    g.setFont (ui::condensed (11.0f));
    g.drawText ("SCROLL = ZOOM    DRAG = MOVE    SHIFT-DRAG = LASSO    "
                    + juce::String (std::count (passCache.begin(), passCache.end(), 1)) + " / " + juce::String (lib.size()) + " SOUNDS",
                juce::Rectangle<int> (130, freeArea.getBottom() - 56, 560, 14), juce::Justification::centredLeft);
    if (dropHover)
    {
        g.setColour (accent.withAlpha (0.08f)); g.fillRect (b);
        g.setColour (accent); g.drawRect (b.reduced (2.0f), 2.0f);
        g.setFont (ui::condensed (22.0f, true));
        g.drawText ("DROP A FOLDER OF SOUNDS, OR A RECORDING TO SLICE", getLocalBounds(), juce::Justification::centred);
    }
    if (lib.size() == 0)
    {
        g.setColour (dim); g.setFont (ui::font (14.0f));
        g.drawText ("Factory library not found - reinstall Aae3", getLocalBounds(), juce::Justification::centred);
    }
}

void DeepMap::pick (int idx)
{
    if (idx < 0) return;
    if (pickMode) { if (onPickForMorph) onPickForMorph (idx); repaint(); return; }
    const int s = proc.selectedSlot;
    if (proc.laneLocked (s) || proc.sampleLock[(size_t) s]) return;
    proc.setSlotSample (s, idx, true);
    if (history.empty() || history.back() != idx) history.push_back (idx);
    if (history.size() > 12) history.erase (history.begin());
    lastPick = idx;
    repaint();
}

void DeepMap::mouseDown (const juce::MouseEvent& e)
{
    dragStart = e.position; panOx = ox; panOy = oy; lassoPts.clear(); lastPick = -1;
    if (miniMapRect().contains (e.getPosition()))
    {
        auto in = miniMapRect().toFloat().reduced (5.0f);
        const float wx = (e.position.x - in.getX()) / in.getWidth(), wy = (e.position.y - in.getY()) / in.getHeight();
        ox = (float) getWidth() * 0.5f - wx * scale; oy = (float) getHeight() * 0.5f - wy * scale;
        drag = none; repaint(); return;
    }
    if (steerMode && ! e.mods.isShiftDown())
    {
        drag = steer;
        steerPoint = toWorld (e.position);
        if (onSteer) onSteer (steerPoint);
        repaint(); return;
    }
    if (e.mods.isShiftDown()) { drag = lasso; lassoPts.push_back (e.position); return; }
    const int n = nearest (e.position, 12.0f, false);
    if (n >= 0) { drag = scrub; pick (n); }
    else drag = pan;
}

void DeepMap::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == pan)
    {
        ox = panOx + (e.position.x - dragStart.x); oy = panOy + (e.position.y - dragStart.y);
        repaint();
    }
    else if (drag == steer)
    {
        steerPoint = toWorld (e.position);
        if (onSteer) onSteer (steerPoint);
        repaint();
    }
    else if (drag == lasso)
    {
        if (lassoPts.empty() || lassoPts.back().getDistanceFrom (e.position) > 3.0f) lassoPts.push_back (e.position);
        repaint();
    }
    else if (drag == scrub)
    {
        const auto now = juce::Time::getMillisecondCounter();
        const int i = nearest (e.position, 10.0f, true);
        hover = i;
        if (i >= 0 && i != lastPick && now - lastScrubMs > 45) { pick (i); lastScrubMs = now; }
        repaint();
    }
}

void DeepMap::mouseUp (const juce::MouseEvent&)
{
    if (drag == scrub && lastPick >= 0 && ! pickMode) proc.refreshSimilar (proc.selectedSlot, proc.filter);
    if (drag == lasso && lassoPts.size() > 3)
    {
        juce::Path pl; pl.startNewSubPath (lassoPts.front());
        for (auto& q : lassoPts) pl.lineTo (q);
        pl.closeSubPath();
        juce::Point<float> cen;
        for (auto& q : lassoPts) cen += q;
        cen = { cen.x / (float) lassoPts.size(), cen.y / (float) lassoPts.size() };
        std::vector<std::pair<float, int>> hit;
        auto& lib = *proc.library;
        for (int i = 0; i < lib.size(); ++i)
        {
            if (! passCache[(size_t) i]) continue;
            const auto p = toScreen (lib.info (i).x, lib.info (i).y);
            if (pl.contains (p)) hit.push_back ({ p.getDistanceSquaredFrom (cen), i });
        }
        std::sort (hit.begin(), hit.end());
        std::vector<int> items;
        for (auto& h : hit) { items.push_back (h.second); if (items.size() >= 64) break; }
        if (onLasso && ! items.empty()) onLasso (items);
    }
    lassoPts.clear();
    drag = none;
    repaint();
}

void DeepMap::mouseMove (const juce::MouseEvent& e)
{
    const int h = nearest (e.position, 10.0f, false);
    if (h != hover) { hover = h; repaint(); }
}

void DeepMap::zoomAround (juce::Point<float> sp, float f)
{
    const auto w = toWorld (sp);
    scale = juce::jlimit (60.0f, 20000.0f, scale * f);
    ox = sp.x - w.x * scale; oy = sp.y - w.y * scale;
    repaint();
}
void DeepMap::zoomBy (float f) { zoomAround (freeArea.toFloat().getCentre(), f); }
void DeepMap::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { zoomAround (e.position, std::pow (1.9f, w.deltaY)); }
void DeepMap::mouseMagnify (const juce::MouseEvent& e, float s) { zoomAround (e.position, s); }

void DeepMap::filesDropped (const juce::StringArray& files, int, int)
{
    dropHover = false;
    for (auto& f : files)
    {
        juce::File file (f);
        if (file.isDirectory()) proc.library->addUserFolder (file);
        else if (onAudioFile) onAudioFile (file);
    }
    repaint();
}

void DeepMap::tick()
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
