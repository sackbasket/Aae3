// Shared look for all plug-ins: colours, knobs, buttons, combo boxes, meters.
// Change `col::accent` per plug-in to give each one its own identity.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace ui
{
namespace col
{
    const juce::Colour bg      { 0xff0f1216 };
    const juce::Colour panel   { 0xff161a21 };
    const juce::Colour panelHi { 0xff1d222b };
    const juce::Colour line    { 0xff262c36 };
    const juce::Colour text    { 0xffc8d0da };
    const juce::Colour dim     { 0xff6d7685 };
    const juce::Colour bright  { 0xfff1f3f6 };
    const juce::Colour accent  { 0xff8f7bff };   // per-plug-in identity colour (Aae3: violet)
    const juce::Colour accent2 { 0xffff8a4a };
    const juce::Colour warn    { 0xffff4a4a };
}

juce::Font font (float height, bool bold = false);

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
