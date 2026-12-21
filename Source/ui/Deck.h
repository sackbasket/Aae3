// The beat deck: pattern A-H, eight lane rows (name, generate, mute, lock) and the 16-step grid.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class Deck : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    explicit Deck (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverCell = { -1, -1 }; repaint(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int, int y) override { dropRow = rowAt (y); repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropRow = -1; repaint(); }
    void refresh();
    void tick();
    int shownPattern() const;

    static constexpr int width = 640, height = 404, headerH = 44, rowH = 42, nameX = 18, btnX = 112, stepsX = 196;
    float stepW() const { return (float) (width - stepsX - 10) / (float) engine::numSteps; }
    // lane 0 (kick) is the bottom row, like a drum machine
    static int rowOfSlot (int s) { return engine::numSlots - 1 - s; }
    static int slotOfRow (int r) { return engine::numSlots - 1 - r; }

private:
    int rowAt (int y) const { const int r = (y - headerH) / rowH; return y >= headerH && r >= 0 && r < engine::numSlots ? r : -1; }
    juce::Rectangle<float> cellRect (int row, int step) const;
    juce::Rectangle<int> btnRect (int row, int which) const;   // 0 generate, 1 mute, 2 lock
    void setStep (int slot, int step, float vel, int roll = -1);
    void showStepMenu (int slot, int step);
    void showLaneMenu (int slot);

    PluginProcessor& proc;
    enum Mode { none, addedPending, existingPending, velocity, painting, nameDrag } mode = none;
    int downSlot = -1, downStep = -1, dropRow = -1;
    float downVel = 0, lastVel = 0.8f;
    bool paintAdd = true, dragStarted = false;
    juce::Point<int> hoverCell { -1, -1 };

    std::vector<std::unique_ptr<ui::Chip>> patChips;
    ui::Chip genAll { "Generate all", ui::col::accent }, grooveChip { "Straight" }, play { "Play", juce::Colour (0xff35d6a0) };
    juce::ComboBox chain;
    ui::MiniSlider swing;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> chainAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> swingAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> playAtt;
    float lastPlay = -2;
    std::array<int, engine::numSlots> lastHits {};
    std::array<float, engine::numSlots> flash {};
};
