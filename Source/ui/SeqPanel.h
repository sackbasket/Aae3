// Bottom panel: 8 lanes (slot strip + 16-step grid + lane settings) and the
// groove / accentuator / master footer. Kick (slot 1) is the bottom lane.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class SeqPanel;

class LaneHeader : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    LaneHeader (PluginProcessor&, int slot);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void refresh();
    float flash = 0;
    int lastHits = 0;
private:
    PluginProcessor& proc;
    const int slot;
    ui::Chip prev { "<" }, next { ">" }, lock { "" }, gen { "R" }, mute { "M", juce::Colour (0xffff6b6b) }, solo { "S", juce::Colour (0xfff4e04d) };
    ui::MiniSlider vol;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt, soloAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAtt;
    bool dropHover = false, dragStarted = false;
};

class StepGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepGrid (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int shownPattern() const;
    int rowHeight() const { return getHeight() / engine::numSlots; }
    float cellWidth() const { return (float) getWidth() / engine::numSteps; }
    bool follow = true;
private:
    enum Mode { none, addedPending, existingPending, velocity, painting, rolling };
    void showMenu (int slot, int step);
    void setStep (int slot, int step, float vel, int roll = -1);
    PluginProcessor& proc;
    Mode mode = none;
    int downSlot = -1, downStep = -1;
    float downVel = 0, lastVel = 0.8f;
    bool paintAdd = true;
};

class LaneControls : public juce::Component
{
public:
    LaneControls (PluginProcessor&, int slot);
    void resized() override;
    void refresh();
private:
    PluginProcessor& proc;
    const int slot;
    ui::MiniSlider nudge;
    ui::Chip groove { "G" }, accent { "ACC", juce::Colour (0xffffb347) };
};

class SeqPanel : public juce::Component
{
public:
    explicit SeqPanel (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();          // model changed
    void tick();             // 30 Hz
    StepGrid grid;
private:
    PluginProcessor& proc;
    std::vector<std::unique_ptr<LaneHeader>> headers;
    std::vector<std::unique_ptr<LaneControls>> settings;
    ui::Chip copyAB { "A > B" }, copyBA { "B > A" }, clear { "Clear" }, followBtn { "Follow" };
    juce::ComboBox grooveBox;
    ui::MiniSlider grooveAmt, master;
    std::array<ui::MiniSlider, 4> acc;
    ui::Chip accDice { "Dice" }, accReset { "Reset" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> grooveAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtts;
    juce::Rectangle<int> topBar, footer, gridArea;
    float lastPlay = -2.0f;
};
