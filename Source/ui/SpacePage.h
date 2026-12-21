// "Space" page: the zoomable map of every sample (similar sounds sit close
// together, colour = drum type), filters, the selected slot's similarity list,
// kit similarity and user sample folders.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class SpaceMap : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    explicit SpaceMap (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { zoom = 1.0f; cx = cy = 0.5f; repaint(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void tick();
    void focusOn (int sampleIndex);
private:
    juce::Point<float> toScreen (float x, float y) const;
    juce::Point<float> toWorld (juce::Point<float>) const;
    int nearest (juce::Point<float>, float maxDist, bool onlyPassing) const;
    void pick (int idx);
    void zoomAround (juce::Point<float>, float factor);
    PluginProcessor& proc;
    float zoom = 1.0f, cx = 0.5f, cy = 0.5f;
    int hover = -1, lastPick = -1;
    bool panning = false;
    juce::Point<float> panStart; float panCx = 0, panCy = 0;
    std::vector<int> history;
    std::array<float, engine::numSlots> pulse {};
    std::array<int, engine::numSlots> lastHits {};
    juce::uint32 lastScrubMs = 0;
    int libChanges = -1;
    std::vector<char> passCache;
    juce::String passKey;
};

class SimilarList : public juce::Component
{
public:
    explicit SimilarList (PluginProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    PluginProcessor& proc;
    juce::Rectangle<int> itemRect (int i) const;
};

class SpacePage : public juce::Component
{
public:
    explicit SpacePage (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick();
    void filterChanged();
    SpaceMap map;
private:
    void syncFilterControls();
    void chooseFolder();
    float lastProg = -2.0f;
    PluginProcessor& proc;
    juce::TextEditor search;
    std::vector<std::unique_ptr<ui::Chip>> typeChips;
    juce::Slider freqRange { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox },
                 lenRange { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox },
                 drumRange { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox };
    ui::Chip favOnly { "Favourites" }, userOnly { "My samples" }, resetFilter { "Reset" }, live { "Live", juce::Colour (0xffff7ad9) };
    ui::Chip fav { "Fav", juce::Colour (0xffff5a7a) }, refreshBtn { "Refresh" };
    ui::Chip kitPrev { "<" }, kitNext { ">" };
    ui::Chip addFolder { "+ Folder" }, rescan { "Rescan" };
    SimilarList similar;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> panel, filterArea, slotArea, kitArea, userArea;
};
