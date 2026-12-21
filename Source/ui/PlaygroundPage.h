// "Playground" page: a safe space to swap lane patterns (Beat Combiner) or
// sounds (Sample Combiner) one by one or a whole column at once, randomize with
// locks, then Accept or Cancel back to exactly where you started.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class PlaygroundPage : public juce::Component
{
public:
    explicit PlaygroundPage (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverCell = { -1, -1 }; repaint(); }
    void refresh();
    void enter();       // called when the page is shown
private:
    int numColumns() const;
    int visibleColumns() const;
    juce::Rectangle<int> cellRect (int row, int visCol) const;
    juce::Rectangle<int> colHeaderRect (int visCol) const;
    void applyCell (int slot, int column);
    void applyColumn (int column);
    void randomize();
    bool laneMatches (int slot, int preset) const;
    PluginProcessor& proc;
    int mode = 0, firstCol = 0;
    juce::Point<int> hoverCell { -1, -1 };
    ui::Chip beatMode { "Beat Combiner" }, sampleMode { "Sample Combiner" }, random { "Random" },
             accept { "Accept", juce::Colour (0xff3fe0b5) }, cancel { "Cancel", juce::Colour (0xffff6b6b) }, prevPage { "<" }, nextPage { ">" };
    std::array<std::unique_ptr<ui::Chip>, engine::numSlots> locks;
    juce::Rectangle<int> topBar, grid;
};
