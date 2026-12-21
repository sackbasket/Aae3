// Shared look for all plug-ins: colours, knobs, buttons, combo boxes, meters.
// Change `col::accent` per plug-in to give each one its own identity.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace ui
{
namespace col
{
    // "Deep space": near-black, hairline panels, one lime accent, glow only where it matters
    const juce::Colour bg      { 0xff07080a };
    const juce::Colour panel   { 0xff0c0d10 };
    const juce::Colour panelHi { 0xff14161a };
    const juce::Colour line    { 0xff2a2c31 };
    const juce::Colour text    { 0xffc9ced6 };
    const juce::Colour dim     { 0xff6c727d };
    const juce::Colour bright  { 0xfff2f4f7 };
    const juce::Colour accent  { 0xffd4ff3a };   // lime
    const juce::Colour accent2 { 0xffb388ff };   // purple end of the export gradient
    const juce::Colour pink    { 0xffff4d6d };   // pink start of the export gradient
    const juce::Colour warn    { 0xffff5a5a };
}

juce::Font font (float height, bool bold = false);      // Barlow (thin body text)
juce::Font condensed (float height, bool bold = false); // Barlow Condensed (labels, numbers)
juce::Font mono (float height);                         // DM Mono (values)

// colour per drum type (engine::DrumType order)
juce::Colour typeColour (int type);

// Small flat text button with an optional "on" colour (used everywhere in Aae3).
class Chip : public juce::Button
{
public:
    Chip (const juce::String& text, juce::Colour on = col::accent) : juce::Button (text), onColour (on) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    juce::Colour onColour;
    float fontSize = 11.5f;
    bool drawLock = false;     // draw a padlock instead of the text
};

// Compact horizontal slider (value bar), attached to a parameter or free.
class MiniSlider : public juce::Slider
{
public:
    MiniSlider() { setSliderStyle (juce::Slider::LinearBar); setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); setColour (juce::Slider::trackColourId, col::accent); }
    void paint (juce::Graphics&) override;
    bool bipolar = false;
    juce::String label;
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.0f, true); }
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

// Labelled rotary knob attached to an APVTS parameter.
class Knob : public juce::Component
{
public:
    float labelHeight = 18.0f;
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label,
          juce::Colour colour, bool bipolar);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Horizontal peak meter with hold (click to reset).
class PeakMeter : public juce::Component
{
public:
    PeakMeter (std::atomic<float>& src, juce::String text) : source (src), label (std::move (text)) {}
    void update();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { hold = -100.0f; }
private:
    std::atomic<float>& source;
    juce::String label;
    float db = -100.0f, hold = -100.0f;
};
} // namespace ui
