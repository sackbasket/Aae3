#pragma once
#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/DeepMap.h"
#include "ui/Deck.h"
#include "ui/Cards.h"
#include "ui/EditPage.h"

// Small label you drag out of the plug-in to drop the beat (MIDI or audio) into Ableton.
class DragOut : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragOut (juce::String t, std::function<juce::File()> make, bool gradientStyle = false) : text (std::move (t)), maker (std::move (make)), gradient (gradientStyle) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { started = false; }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    juce::String text;
    std::function<juce::File()> maker;
    bool gradient = false, started = false;
};

// Logo, tempo and HOST SYNC badge; the buttons sit on top of it.
class TopBar : public juce::Component
{
public:
    explicit TopBar (PluginProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> bpmArea;
private:
    PluginProcessor& proc;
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
    void showTab (int t) { ctx.showTab (t); }
    void showSoundEditor (bool on);
    ContextCard& context() { return ctx; }
    DeepMap& mapView() { return map; }

    static constexpr int baseW = 1200, baseH = 760;

private:
    void timerCallback() override;
    void applyScale (float);
    void refreshAll();
    void onTabChanged (int tab);

    PluginProcessor& proc;
    ui::LookAndFeel lnf;
    juce::Component content;
    DeepMap map;
    TopBar bar;
    Deck deck;
    SelectedCard selected;
    ContextCard ctx;
    EditPage edit;
    ui::Chip kitPrev { "<" }, kitNext { ">" }, kitName { "" }, folders { "Folders" }, dice { "Dice" }, zoomIn { "+" }, zoomOut { "-" }, fitBtn { "Fit" }, closeEdit { "Close sound editor", ui::col::accent }, menuBtn { "..." };
    std::vector<std::unique_ptr<ui::Chip>> typeDots;
    juce::TextEditor search;
    DragOut midiOut, wavOut;
    juce::TooltipWindow tooltips { this, 700 };
    std::unique_ptr<juce::FileChooser> chooser;
    int seenModel = -1, seenLib = -1;
    bool editorOpen = false;
    double lastBpmShown = 0; bool lastSync = false;
    juce::Rectangle<int> topBar { 0, 0, baseW, 44 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
