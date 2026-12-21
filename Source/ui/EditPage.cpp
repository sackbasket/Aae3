#include "EditPage.h"

using namespace engine;
using namespace ui::col;

// handles: 0 start, 1 end, 2 fade in, 3 fade out
static const char* handleIds[] = { "start", "end", "fadein", "fadeout" };

void WaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d1016));
    g.fillRoundedRectangle (b, 6.0f);
    const int s = proc.selectedSlot;
    auto data = proc.engine.getSlotSample (s);
    const int idx = proc.getSlotSample (s);
    const auto c = idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim;
    if (data == nullptr) { g.setColour (dim); g.drawText ("empty slot - pick a sound in Space", getLocalBounds(), juce::Justification::centred); return; }

    const int W = std::max (1, getWidth() - 12);
    if (data.get() != cached || (int) peaks.size() != W)
    {
        cached = data.get();
        peaks.assign ((size_t) W, { 0.0f, 0.0f });
        const int n = data->audio.getNumSamples();
        for (int x = 0; x < W; ++x)
        {
            const int a = (int) ((juce::int64) x * n / W), e = std::max (a + 1, (int) ((juce::int64) (x + 1) * n / W));
            float mn = 0, mx = 0;
            for (int ch = 0; ch < data->audio.getNumChannels(); ++ch)
                for (int i = a; i < e && i < n; ++i) { const float v = data->audio.getSample (ch, i); mn = std::min (mn, v); mx = std::max (mx, v); }
            peaks[(size_t) x] = { mn, mx };
        }
    }
    float pk = 0.05f; for (auto& p : peaks) pk = std::max (pk, std::max (-p.first, p.second));
    const float mid = b.getCentreY(), hh = b.getHeight() * 0.42f / pk;
    const float st = proc.value (slotId (s, "start")) / 100.0f, en = proc.value (slotId (s, "end")) / 100.0f;
    const float lo = std::min (st, en), hi = std::max (st, en);
    const float fi = proc.value (slotId (s, "fadein")) / 100.0f, fo = proc.value (slotId (s, "fadeout")) / 100.0f;
    const bool rev = proc.value (slotId (s, "rev")) > 0.5f;
    for (int x = 0; x < W; ++x)
    {
        const float frac = (float) x / (float) W;
        const bool in = frac >= lo && frac <= hi;
        g.setColour (in ? c.withAlpha (0.85f) : dim.withAlpha (0.35f));
        const float y0 = mid - peaks[(size_t) x].second * hh, y1 = mid - peaks[(size_t) x].first * hh;
        g.drawVerticalLine (6 + x, y0, std::max (y1, y0 + 1.0f));
    }
    // fades + envelope overlay
    const float xl = xOf (lo), xh = xOf (hi), top = b.getY() + 8, bot = b.getBottom() - 8;
    juce::Path env;
    const float fiX = xl + (xh - xl) * fi, foX = xh - (xh - xl) * fo;
    env.startNewSubPath (xl, fi > 0 ? bot : top);
    env.lineTo (fiX, top);
    // hold + decay
    const float hold = proc.value (slotId (s, "hold")) / 100.0f;
    const float decayMs = proc.value (slotId (s, "decay"));
    const double sr = data->sampleRate;
    const float regionSec = (float) ((hi - lo) * data->audio.getNumSamples() / sr) / std::pow (2.0f, proc.value (slotId (s, "pitch")) / 12.0f);
    if (hold < 0.999f && decayMs < 1999.0f)
    {
        const float hx = xl + (xh - xl) * hold;
        env.lineTo (std::max (hx, fiX), top);
        for (float x = std::max (hx, fiX); x <= xh; x += 2.0f)
        {
            const float tSec = (x - hx) / (xh - xl) * regionSec;
            const float gdb = -60.0f * tSec / (decayMs / 1000.0f);
            const float y = top + (bot - top) * juce::jlimit (0.0f, 1.0f, -gdb / 60.0f);
            env.lineTo (x, y);
        }
    }
    else { env.lineTo (foX, top); env.lineTo (xh, fo > 0 ? bot : top); }
    g.setColour (bright.withAlpha (0.7f));
    g.strokePath (env, juce::PathStrokeType (1.3f));
    // handles
    const float hx[] = { xOf (st), xOf (en), fiX, foX };
    for (int h = 0; h < 4; ++h)
    {
        const bool active = hoverHandle == h || dragging == h;
        g.setColour (h < 2 ? (active ? bright : ui::col::accent) : (active ? bright : juce::Colour (0xffffb347)));
        if (h < 2)
        {
            g.fillRect (juce::Rectangle<float> (hx[h] - 1.0f, b.getY() + 2, 2.0f, b.getHeight() - 4));
            g.fillRoundedRectangle (juce::Rectangle<float> (hx[h] - 5, b.getBottom() - 14, 10, 12), 2.0f);
        }
        else g.fillEllipse (juce::Rectangle<float> (hx[h] - 5, top - 5, 10, 10));
    }
    g.setColour (dim);
    g.setFont (ui::font (10.5f));
    g.drawText (juce::String (data->audio.getNumSamples() / data->sampleRate, 2) + " s" + (rev ? "   REVERSED" : "") + "   click to play",
                getLocalBounds().reduced (10, 4), juce::Justification::topRight);
}

int WaveView::handleAt (juce::Point<float> p) const
{
    const int s = proc.selectedSlot;
    const float st = proc.value (slotId (s, "start")) / 100.0f, en = proc.value (slotId (s, "end")) / 100.0f;
    const float lo = std::min (st, en), hi = std::max (st, en);
    const float fi = proc.value (slotId (s, "fadein")) / 100.0f, fo = proc.value (slotId (s, "fadeout")) / 100.0f;
    const float xl = xOf (lo), xh = xOf (hi);
    const float hx[] = { xOf (st), xOf (en), xl + (xh - xl) * fi, xh - (xh - xl) * fo };
    if (p.y < 20)
    {
        if (std::abs (p.x - hx[2]) < 8) return 2;
        if (std::abs (p.x - hx[3]) < 8) return 3;
    }
    if (std::abs (p.x - hx[0]) < 7) return 0;
    if (std::abs (p.x - hx[1]) < 7) return 1;
    return -1;
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    if (h != hoverHandle) { hoverHandle = h; setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); repaint(); }
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position);
    if (dragging < 0) { proc.audition (proc.selectedSlot, 0.9f); return; }
    dragId = slotId (proc.selectedSlot, handleIds[dragging]);
    if (auto* p = proc.apvts.getParameter (dragId)) p->beginChangeGesture();
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const int s = proc.selectedSlot;
    const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - 6.0f) / ((float) getWidth() - 12.0f));
    float v = frac;
    if (dragging >= 2)
    {
        const float st = proc.value (slotId (s, "start")) / 100.0f, en = proc.value (slotId (s, "end")) / 100.0f;
        const float lo = std::min (st, en), hi = std::max (st, en);
        const float span = std::max (1.0e-4f, hi - lo);
        v = dragging == 2 ? (frac - lo) / span : (hi - frac) / span;
        v = juce::jlimit (0.0f, 1.0f, v);
    }
    if (auto* p = proc.apvts.getParameter (dragId)) p->setValueNotifyingHost (p->convertTo0to1 (v * 100.0f));
    repaint();
}

void WaveView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
        if (auto* p = proc.apvts.getParameter (dragId)) p->endChangeGesture();
    dragging = -1;
}

// ============================================================================
EditPage::EditPage (PluginProcessor& p) : proc (p), wave (p)
{
    for (int s = 0; s < numSlots; ++s)
    {
        slotBtns[(size_t) s] = std::make_unique<ui::Chip> (juce::String (s + 1));
        slotBtns[(size_t) s]->onClick = [this, s] { proc.selectedSlot = s; ++proc.modelVersion; };
        addAndMakeVisible (*slotBtns[(size_t) s]);
    }
    addAndMakeVisible (wave);
    for (auto* c : { &rev, &phase, &steep, &clip, &resetSlot }) addAndMakeVisible (c);
    rev.setClickingTogglesState (true); phase.setClickingTogglesState (true);
    steep.setClickingTogglesState (true); clip.setClickingTogglesState (true);
    resetSlot.setTooltip ("Reset this slot's sound settings");
    resetSlot.onClick = [this] { proc.resetSlotParams (proc.selectedSlot); };
    for (auto* cb : { &stereo, &voice, &group, &output, &fxaType, &fxbType, &crunchType }) addAndMakeVisible (cb);
    stereo.setTooltip ("Stereo / mono / left / right channel");
    voice.setTooltip ("Poly: hits overlap. Mono: a new hit cuts the last one");
    group.setTooltip ("Choke group: slots in the same group cut each other (like open and closed hats)");
    output.setTooltip ("Main mix, or this slot's own output (enable Aae3's extra outputs in your DAW)");

    fxaType.addItemList (sendTypeNames(), 1); fxbType.addItemList (sendTypeNames(), 1); crunchType.addItemList (crunchTypeNames(), 1);
    globalBoxAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "fxa_type", fxaType));
    globalBoxAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "fxb_type", fxbType));
    globalBoxAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "crunch_type", crunchType));
    globalBtnAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "steep", steep));
    globalBtnAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "softclip", clip));
    steep.setTooltip ("24 dB/oct master filters instead of 12");
    clip.setTooltip ("Soft clipper on the output: keeps peaks under 0 dBFS");

    struct G { const char* id; const char* label; juce::Colour c; bool bip; };
    const juce::Colour fxc (0xff4ea8ff), mc (0xffffb347), kc = ui::col::accent;
    const G gk[] = {
        { "fxa_len", "Length", fxc, false }, { "fxa_tone", "Tone", fxc, true }, { "fxa_level", "Level", fxc, false },
        { "fxb_len", "Length", fxc, false }, { "fxb_tone", "Tone", fxc, true }, { "fxb_level", "Level", fxc, false },
        { "kit_level", "Level", kc, false }, { "kit_pitch", "Pitch", kc, true },
        { "crunch", "Crunch", mc, false }, { "hp", "Low Cut", mc, false }, { "lp", "High Cut", mc, false },
    };
    for (auto& k : gk)
    {
        globalKnobs.push_back (std::make_unique<ui::Knob> (p.apvts, k.id, k.label, k.c, k.bip));
        globalKnobs.back()->labelHeight = 15.0f;
        addAndMakeVisible (*globalKnobs.back());
    }
    rebuildSlotControls();
}

void EditPage::rebuildSlotControls()
{
    const int s = proc.selectedSlot;
    builtFor = s;
    slotKnobs.clear(); slotBtnAtts.clear(); slotBoxAtts.clear();
    const int idx = proc.getSlotSample (s);
    const auto c = idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : ui::col::accent;
    struct K { const char* id; const char* label; bool bip; };
    const K ks[] = {
        { "pitch", "Pitch", true }, { "spread", "Spread", false }, { "tone", "Tone", true }, { "cut", "Cut", true },
        { "trans", "Transient", true }, { "hold", "Hold", false }, { "decay", "Decay", false },
        { "pan", "Pan", true }, { "haas", "Haas", true }, { "velsens", "Vel>Level", false }, { "velstart", "Vel>Start", false },
        { "senda", "Send A", false }, { "sendb", "Send B", false }, { "vol", "Volume", false },
    };
    for (auto& k : ks)
    {
        slotKnobs.push_back (std::make_unique<ui::Knob> (proc.apvts, slotId (s, k.id), k.label, c, k.bip));
        slotKnobs.back()->labelHeight = 15.0f;
        addAndMakeVisible (*slotKnobs.back());
    }
    slotBtnAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, slotId (s, "rev"), rev));
    slotBtnAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, slotId (s, "phase"), phase));
    juce::ComboBox* boxes[] = { &stereo, &voice, &group, &output };
    const char* ids[] = { "stereo", "voice", "group", "out" };
    const char* prefixes[] = { "", "", "Choke ", "Out " };
    for (int i = 0; i < 4; ++i)
    {
        boxes[i]->clear (juce::dontSendNotification);
        juce::StringArray items;
        for (auto& it : slotChoiceSpecs()[(size_t) i].items) items.add (prefixes[i] + it);
        boxes[i]->addItemList (items, 1);
        slotBoxAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, slotId (s, ids[i]), *boxes[i]));
    }
    rev.onColour = c; phase.onColour = c;
    for (int i = 0; i < numSlots; ++i)
    {
        const int si = proc.getSlotSample (i);
        slotBtns[(size_t) i]->onColour = si >= 0 ? ui::typeColour (proc.library->info (si).type) : dim;
        slotBtns[(size_t) i]->setToggleState (i == s, juce::dontSendNotification);
    }
    resized();
}

void EditPage::refresh()
{
    if (builtFor != proc.selectedSlot) rebuildSlotControls();
    else
        for (int i = 0; i < numSlots; ++i)
        {
            const int si = proc.getSlotSample (i);
            slotBtns[(size_t) i]->onColour = si >= 0 ? ui::typeColour (proc.library->info (si).type) : dim;
            slotBtns[(size_t) i]->repaint();
        }
    wave.repaint();
    repaint();
}

void EditPage::resized()
{
    auto r = getLocalBounds().reduced (8, 8);
    left = r.removeFromLeft (690);
    r.removeFromLeft (8);
    right = r;

    auto l = left.reduced (10, 8);
    auto top = l.removeFromTop (24);
    top.removeFromLeft (230);
    for (auto& b : slotBtns) { b->setBounds (top.removeFromLeft (28)); top.removeFromLeft (3); }
    resetSlot.setBounds (top.removeFromRight (52));
    l.removeFromTop (6);
    wave.setBounds (l.removeFromTop (112));
    l.removeFromTop (6);
    auto tg = l.removeFromTop (22);
    rev.setBounds (tg.removeFromLeft (70)); tg.removeFromLeft (4);
    phase.setBounds (tg.removeFromLeft (60)); tg.removeFromLeft (10);
    for (auto* cb : { &stereo, &voice, &group, &output }) { cb->setBounds (tg.removeFromLeft (100)); tg.removeFromLeft (6); }
    l.removeFromTop (6);
    const int kw = l.getWidth() / 7;
    auto row1 = l.removeFromTop (l.getHeight() / 2), row2 = l;
    for (size_t i = 0; i < slotKnobs.size(); ++i)
        slotKnobs[i]->setBounds ((i < 7 ? row1 : row2).withX ((i < 7 ? row1 : row2).getX() + (int) (i % 7) * kw).withWidth (kw).reduced (2, 0));

    auto rr = right.reduced (10, 8);
    const int rowH = rr.getHeight() / 3;
    fxaArea = rr.removeFromTop (rowH); fxbArea = rr.removeFromTop (rowH);
    auto bottomRow = rr;
    kitArea = bottomRow.removeFromLeft (150);
    masterArea = bottomRow;
    auto place = [] (juce::Rectangle<int> area, juce::ComboBox* box, std::vector<ui::Knob*> knobs, int boxW)
    {
        area.removeFromTop (16);
        if (box != nullptr) { box->setBounds (area.removeFromLeft (boxW).withSizeKeepingCentre (boxW, 24)); area.removeFromLeft (6); }
        const int w = knobs.empty() ? 0 : area.getWidth() / (int) knobs.size();
        for (auto* k : knobs) k->setBounds (area.removeFromLeft (w).reduced (1, 0));
    };
    auto gk = [this] (int i) { return globalKnobs[(size_t) i].get(); };
    place (fxaArea, &fxaType, { gk (0), gk (1), gk (2) }, 112);
    place (fxbArea, &fxbType, { gk (3), gk (4), gk (5) }, 112);
    place (kitArea, nullptr, { gk (6), gk (7) }, 0);
    auto m = masterArea;
    m.removeFromTop (16);
    auto col = m.removeFromLeft (92);
    crunchType.setBounds (col.removeFromTop (24));
    col.removeFromTop (6);
    steep.setBounds (col.removeFromTop (20)); col.removeFromTop (4);
    clip.setBounds (col.removeFromTop (20));
    m.removeFromLeft (4);
    const int w = m.getWidth() / 3;
    for (int i = 8; i < 11; ++i) gk (i)->setBounds (m.removeFromLeft (w).reduced (1, 0));
}

void EditPage::paint (juce::Graphics& g)
{
    g.fillAll (ui::col::bg);
    g.setColour (ui::col::line); g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    g.setColour (ui::col::panel);
    g.fillRoundedRectangle (left.toFloat(), 6.0f);
    g.fillRoundedRectangle (right.toFloat(), 6.0f);
    const int s = proc.selectedSlot;
    const int idx = proc.getSlotSample (s);
    g.setFont (ui::font (12.0f, true));
    g.setColour (idx >= 0 ? ui::typeColour (proc.library->info (idx).type) : dim);
    g.drawFittedText ("SLOT " + juce::String (s + 1) + "  " + proc.getSlotSampleName (s), left.reduced (10, 8).withHeight (24).withWidth (220), juce::Justification::centredLeft, 1, 0.7f);
    g.setFont (ui::font (11.0f, true));
    g.setColour (dim);
    g.drawText ("SEND FX A", fxaArea.withHeight (14), juce::Justification::centredLeft);
    g.drawText ("SEND FX B", fxbArea.withHeight (14), juce::Justification::centredLeft);
    g.drawText ("KIT", kitArea.withHeight (14), juce::Justification::centredLeft);
    g.drawText ("MASTER", masterArea.withHeight (14), juce::Justification::centredLeft);
    g.setColour (line);
    g.drawHorizontalLine (fxbArea.getY() - 2, (float) right.getX() + 10, (float) right.getRight() - 10);
    g.drawHorizontalLine (kitArea.getY() - 2, (float) right.getX() + 10, (float) right.getRight() - 10);
}
