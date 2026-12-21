// The two cards on the right: "Selected" (the lane's sound) and the contextual card
// with four tools: Region step-picking, Beatbox, Morph and Loop slicing.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

namespace ui
{
// Pink -> purple gradient button (the one place with a glow).
class GradientButton : public juce::Button
{
public:
    explicit GradientButton (const juce::String& t) : juce::Button (t) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

void drawPanel (juce::Graphics&, juce::Rectangle<float>);
void drawLabel (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Colour c = col::dim);
}

class SelectedCard : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit SelectedCard (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    std::function<void()> onOpenEditor;
private:
    void attach();
    PluginProcessor& proc;
    ui::Chip prev { "<" }, next { ">" }, fav { "Fav", ui::col::pink }, edit { "Sound editor" };
    ui::MiniSlider sBright, sPunch, sLonger;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> brightAtt, punchAtt, longerAtt;
    int attachedSlot = -1;
    const engine::SampleData* peaksFor = nullptr;
    std::vector<float> peaks;
    juce::Rectangle<int> wave;
};

class ContextCard : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit ContextCard (PluginProcessor&);
    enum Tab { region, beatbox, morph, slice };
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return tab == beatbox || tab == slice; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void showTab (int);
    int getTab() const { return tab; }
    void refresh();
    void tick();
    void loadRecordingFile (const juce::File&, bool asLoop);
    void onLasso (const std::vector<int>&);
    void onMapSteer (juce::Point<float> world);
    void onMapPick (int libraryIndex);

    std::function<void (int tab)> onTabChanged;      // the editor tells the map about steer / pick modes
    std::function<void (std::array<int, 3>)> onAnchorsChanged;
    std::function<void (juce::Point<float>)> onSteerMoved;
private:
    void layoutTab();
    void paintRecording (juce::Graphics&, juce::Rectangle<float>);
    void paintMorph (juce::Graphics&);
    void ensureMorph();
    void steerFromTriangle (juce::Point<float>);
    juce::Rectangle<float> triangleRect() const;
    juce::Point<float> vertex (int k) const;
    void setWeights (float a, float b, float c);

    PluginProcessor& proc;
    int tab = region;
    bool dropHover = false;
    std::vector<std::unique_ptr<ui::Chip>> tabChips;
    // region
    std::vector<std::unique_ptr<ui::Chip>> modeChips;
    ui::Chip clearRegion { "Clear region" };
    // recordings
    ui::MiniSlider sens;
    ui::Chip buildKit { "Build kit", ui::col::accent }, buildBeat { "Build beat", ui::col::accent }, fitTempo { "Fit to host tempo" };
    ui::Chip byHits { "Hits" }, byGrid { "Grid" }, grid8 { "1/8" }, grid16 { "1/16" }, shuffle { "Shuffle" };
    ui::GradientButton apply { "Build" };
    juce::String status;
    bool gridMode = false; int gridDiv = 8;
    // morph
    ui::Chip mTime { "Time" }, mSpec { "Spectral" }, steerMap { "Steer on map", ui::col::accent }, mOff { "Off" };
    std::array<std::unique_ptr<ui::Chip>, 3> anchorChips;
    int anchorTarget = -1;
    std::array<int, 3> anchors { -1, -1, -1 };
    bool steering = false;
    // waveform cache
    const engine::SampleData* peaksFor = nullptr;
    std::vector<float> peaks;
    juce::Rectangle<float> recRect;
};
