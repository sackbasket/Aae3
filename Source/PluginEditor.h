#pragma once
#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/SeqPanel.h"
#include "ui/SpacePage.h"
#include "ui/EditPage.h"
#include "ui/PlaygroundPage.h"

// Small label you drag out of the plug-in to drop the beat (MIDI or audio) into Ableton.
class DragOut : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragOut (juce::String t, std::function<juce::File()> make) : text (std::move (t)), maker (std::move (make)) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { started = false; }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    juce::String text;
    std::function<juce::File()> maker;
    bool started = false;
};

class PluginEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void tick() { timerCallback(); }   // used by Tests/Snapshot.cpp
    void showPage (int);

    static constexpr int baseW = 1240, baseH = 820;

private:
    void timerCallback() override;
    void applyScale (float);
    void refreshAll();

    PluginProcessor& proc;
    ui::LookAndFeel lnf;
    juce::Component content;
    SeqPanel seq;
    SpacePage space;
    EditPage edit;
    PlaygroundPage playground;
    ui::Chip presetPrev { "<" }, presetNext { ">" }, presetName { "" }, dice { "Dice" };
    ui::Chip play { "Play", juce::Colour (0xff3fe0b5) }, patA { "A" }, patB { "B" };
    juce::ComboBox chain;
    ui::Chip tabSpace { "Space" }, tabEdit { "Edit" }, tabPlay { "Playground", juce::Colour (0xffff7ad9) };
    ui::Chip menuBtn { "..." };
    DragOut midiOut, wavOut;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> playAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> chainAtt;
    juce::TooltipWindow tooltips { this, 700 };
    int seenModel = -1, seenLib = -1;
    juce::Rectangle<int> header;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
