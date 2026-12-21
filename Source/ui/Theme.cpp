#include "Theme.h"
#include "BinaryData.h"

namespace ui
{
static juce::Typeface::Ptr face (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
}
static juce::Font make (juce::Typeface::Ptr t, float h, bool fallbackBold)
{
    if (t == nullptr) return juce::Font (juce::FontOptions (h, fallbackBold ? juce::Font::bold : juce::Font::plain));
    return juce::Font (juce::FontOptions (t).withHeight (h));
}
juce::Font font (float h, bool bold)
{
    static auto reg = face (BinaryData::BarlowRegular_ttf, BinaryData::BarlowRegular_ttfSize);
    static auto med = face (BinaryData::BarlowMedium_ttf, BinaryData::BarlowMedium_ttfSize);
    return make (bold ? med : reg, h, bold);
}
juce::Font condensed (float h, bool bold)
{
    static auto lt = face (BinaryData::BarlowCondensedLight_ttf, BinaryData::BarlowCondensedLight_ttfSize);
    static auto med = face (BinaryData::BarlowCondensedMedium_ttf, BinaryData::BarlowCondensedMedium_ttfSize);
    return make (bold ? med : lt, h, bold);
}
juce::Font mono (float h)
{
    static auto m = face (BinaryData::DMMonoRegular_ttf, BinaryData::DMMonoRegular_ttfSize);
    return make (m, h, false);
}

juce::Colour typeColour (int t)
{
    // kick, snare, clap, hat, open hat, tom, perc, cymbal, fx
    static const juce::uint32 c[] = { 0xffff5a5a, 0xff4da3ff, 0xffb58cff, 0xffffd23f, 0xffff9a3d, 0xff35d6a0, 0xffff6fc8, 0xff6fe3f5, 0xff9aa3ad };
    return juce::Colour (c[juce::jlimit (0, 8, t)]);
}

void Chip::paintButton (juce::Graphics& g, bool hl, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour (on ? onColour.withAlpha (0.25f) : (hl ? col::line : col::panelHi));
    if (down) g.setColour (onColour.withAlpha (0.4f));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (on ? onColour : col::line.brighter (0.25f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    const auto tc = ! isEnabled() ? col::dim.darker (0.5f) : (on ? onColour.brighter (0.4f) : col::text);
    g.setColour (tc);
    if (drawLock)
    {
        auto b = r.withSizeKeepingCentre (9.0f, 11.0f);
        juce::Path p;
        p.addRoundedRectangle (b.withTrimmedTop (4.5f), 1.5f);
        g.fillPath (p);
        juce::Path shackle;
        shackle.addCentredArc (b.getCentreX(), b.getY() + 4.0f, 2.8f, 3.0f, 0, -juce::MathConstants<float>::halfPi, on ? juce::MathConstants<float>::halfPi : 0.2f, true);
        g.strokePath (shackle, juce::PathStrokeType (1.5f));
        return;
    }
    g.setFont (font (fontSize, true));
    g.drawFittedText (getButtonText(), getLocalBounds().reduced (2, 0), juce::Justification::centred, 1, 0.7f);
}

void MiniSlider::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panelHi);
    g.fillRoundedRectangle (r, 2.0f);
    const float pos = (float) valueToProportionOfLength (getValue());
    const auto c = findColour (juce::Slider::trackColourId);
    g.setColour (c.withAlpha (isEnabled() ? 0.75f : 0.25f));
    if (bipolar)
    {
        const float mid = r.getCentreX(), x = r.getX() + r.getWidth() * pos;
        g.fillRect (juce::Rectangle<float> (std::min (mid, x), r.getY() + 1, std::abs (x - mid) + 1.0f, r.getHeight() - 2));
        g.setColour (col::dim);
        g.fillRect (juce::Rectangle<float> (mid - 0.5f, r.getY(), 1.0f, r.getHeight()));
    }
    else g.fillRoundedRectangle (r.withWidth (std::max (2.0f, r.getWidth() * pos)), 3.0f);
    g.setColour (col::line.brighter (0.2f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    if (label.isNotEmpty())
    {
        g.setColour (col::bright.withAlpha (0.85f));
        g.setFont (font (10.5f, true));
        g.drawText (label, r.reduced (4, 0), juce::Justification::centredLeft);
        g.drawText (getTextFromValue (getValue()), r.reduced (4, 0), juce::Justification::centredRight);
    }
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, col::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, col::panelHi);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::outlineColourId, col::line);
    setColour (juce::ComboBox::arrowColourId, col::dim);
    setColour (juce::PopupMenu::backgroundColourId, col::panelHi);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::line);
    setColour (juce::PopupMenu::highlightedTextColourId, col::bright);
    setColour (juce::TextButton::buttonColourId, col::panelHi);
    setColour (juce::TextButton::buttonOnColourId, col::accent);
    setColour (juce::TextButton::textColourOffId, col::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::TextEditor::backgroundColourId, col::panelHi);
    setColour (juce::TextEditor::textColourId, col::bright);
    setColour (juce::TooltipWindow::backgroundColourId, col::panelHi);
    setColour (juce::TooltipWindow::textColourId, col::text);
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (13.0f));
    l->setJustificationType (juce::Justification::centred);
    return l;
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const bool bipolar = s.getProperties().getWithDefault ("bipolar", false);
    auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);
    const float track = r * 0.13f;

    g.setGradientFill (juce::ColourGradient (col::panelHi.brighter (0.08f), c.x, c.y - r, col::panel, c.x, c.y + r, false));
    g.fillEllipse (c.x - r * 0.72f, c.y - r * 0.72f, r * 1.44f, r * 1.44f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (c.x - r * 0.72f, c.y - r * 0.72f, r * 1.44f, r * 1.44f, 1.0f);

    juce::Path bgArc;
    bgArc.addCentredArc (c.x, c.y, r - track, r - track, 0, start, end, true);
    g.setColour (col::line);
    g.strokePath (bgArc, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r - track, r - track, 0, std::min (from, ang), std::max (from, ang), true);
    g.setColour (s.isEnabled() ? accent : col::dim);
    g.strokePath (arc, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float p0 = r * 0.25f, p1 = r * 0.62f;
    g.setColour (col::bright);
    g.drawLine (c.x + p0 * std::sin (ang), c.y - p0 * std::cos (ang), c.x + p1 * std::sin (ang), c.y - p1 * std::cos (ang), 2.2f);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hl, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto onCol = b.findColour (juce::ToggleButton::tickColourId);
    g.setColour (on ? onCol.withAlpha (0.22f) : (hl ? col::line : col::panelHi));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (on ? onCol : col::line.brighter (0.2f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    g.setColour (on ? onCol.brighter (0.3f) : col::text);
    g.setFont (font (12.5f, true));
    g.drawText (b.getButtonText().toUpperCase(), r, juce::Justification::centred);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool hl, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto c = base;
    if (down) c = c.brighter (0.15f); else if (hl) c = c.brighter (0.07f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (col::line.brighter (0.2f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
    g.setColour (col::panelHi);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (col::line.brighter (0.2f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    juce::Path p;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    p.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (col::dim);
    g.fillPath (p);
}

Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l, juce::Colour c, bool bipolar)
    : label (l)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* p = s.getParameter (id)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop ((int) labelHeight)); }

void Knob::paint (juce::Graphics& g)
{
    g.setColour (col::dim);
    g.setFont (font (std::min (11.5f, labelHeight * 0.68f), true));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop ((int) labelHeight), juce::Justification::centred);
}

void PeakMeter::update()
{
    const float v = juce::Decibels::gainToDecibels (source.load(), -100.0f);
    db = std::max (v, db - 1.2f);
    if (v > -12.0f) hold = std::max (hold, v);
    repaint();
}

void PeakMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setFont (font (10.5f, true));
    g.setColour (col::dim);
    g.drawText (label, r.removeFromLeft (32), juce::Justification::centredLeft);
    auto txt = r.removeFromRight (48);
    auto m = r.withSizeKeepingCentre (r.getWidth(), 6);
    g.setColour (col::line);
    g.fillRoundedRectangle (m, 3.0f);
    const float t = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    g.setColour (db > -0.1f ? col::warn : (db > -12.0f ? col::accent2 : col::accent));
    g.fillRoundedRectangle (m.withWidth (m.getWidth() * t), 3.0f);
    if (hold > -99.0f)
    {
        const float hx = m.getX() + m.getWidth() * juce::jlimit (0.0f, 1.0f, (hold + 60.0f) / 66.0f);
        g.setColour (col::bright);
        g.fillRect (juce::Rectangle<float> (hx - 1, m.getY() - 2, 2, 10));
    }
    g.setColour (col::text);
    const float shown = hold > -99.0f ? hold : db;
    g.drawText (shown > -99.0f ? juce::String (shown, 1) : juce::String ("-inf"), txt, juce::Justification::centredRight);
}
} // namespace ui
