// "Edit" page: sound shaping for the selected slot (waveform with start / end /
// fade handles, envelope, pitch, filters, sends...) and the kit / FX / master section.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class WaveView : public juce::Component
{
public:
    explicit WaveView (PluginProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
private:
    int handleAt (juce::Point<float>) const;
    float xOf (float frac) const { return 6.0f + frac * ((float) getWidth() - 12.0f); }
    PluginProcessor& proc;
    const engine::SampleData* cached = nullptr;
    std::vector<std::pair<float, float>> peaks;
    int dragging = -1, hoverHandle = -1;
    juce::String dragId;
};

class EditPage : public juce::Component
{
public:
    explicit EditPage (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick() { wave.repaint(); }
private:
    void rebuildSlotControls();
    PluginProcessor& proc;
    int builtFor = -1;
    std::array<std::unique_ptr<ui::Chip>, engine::numSlots> slotBtns;
    WaveView wave;
    std::vector<std::unique_ptr<ui::Knob>> slotKnobs, globalKnobs;
    ui::Chip rev { "Reverse" }, phase { "Phase" };
    juce::ComboBox stereo, voice, group, output;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> slotBtnAtts, globalBtnAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> slotBoxAtts, globalBoxAtts;
    juce::ComboBox fxaType, fxbType, crunchType;
    ui::Chip steep { "Steep" }, clip { "Soft Clip" };
    ui::Chip resetSlot { "Reset" };
    juce::Rectangle<int> left, right, fxaArea, fxbArea, kitArea, masterArea;
};
