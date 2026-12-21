// The sound map, full-bleed behind everything. Similar sounds sit close together; the eight lanes
// are marked on it. Scroll to zoom, drag to pan, shift-drag to lasso a region, click a dot to load it.
#pragma once
#include "../PluginProcessor.h"
#include "Theme.h"

class DeepMap : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    explicit DeepMap (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { fit(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void tick();

    void fit();                      // frame every sound that passes the filter inside the free area
    void zoomBy (float factor);
    juce::Rectangle<int> freeArea { 20, 56, 828, 280 };   // part of the map not covered by panels (set by the editor)
    juce::Rectangle<int> miniMapRect() const { return { freeArea.getRight() - 150, freeArea.getY() + 6, 150, 96 }; }

    // callbacks into the editor
    std::function<void (const std::vector<int>& nearestFirst)> onLasso;
    std::function<void (juce::Point<float> world)> onSteer;        // morph steering, world coordinates 0..1
    std::function<void (int libraryIndex)> onPickForMorph;         // while the Morph tab waits for an anchor
    std::function<void (const juce::File&)> onAudioFile;           // a recording was dropped
    bool steerMode = false;          // Morph tab: dragging steers the blend
    bool pickMode = false;           // next click assigns a morph anchor
    juce::Point<float> steerPoint { 0.5f, 0.5f };
    std::array<int, 3> morphAnchors { -1, -1, -1 };

private:
    juce::Point<float> toScreen (float x, float y) const { return { ox + x * scale, oy + y * scale }; }
    juce::Point<float> toWorld (juce::Point<float> s) const { return { (s.x - ox) / scale, (s.y - oy) / scale }; }
    int nearest (juce::Point<float>, float maxDist, bool onlyPassing) const;
    void pick (int idx);
    void zoomAround (juce::Point<float>, float factor);
    void rebuildRings();
    void updateFilterCache();
    PluginProcessor& proc;
    float scale = 300.0f, ox = 0, oy = 0;
    int hover = -1, lastPick = -1;
    enum Drag { none, pan, scrub, lasso, steer } drag = none;
    juce::Point<float> dragStart; float panOx = 0, panOy = 0;
    std::vector<juce::Point<float>> lassoPts;
    std::vector<int> history;
    std::array<float, engine::numSlots> pulse {};
    std::array<int, engine::numSlots> lastHits {};
    juce::uint32 lastScrubMs = 0;
    int libChanges = -1;
    std::vector<char> passCache;
    juce::String passKey;
    struct Ring { int type; float x, y, rx, ry; int count; };
    std::vector<Ring> rings;
    bool dropHover = false, fitted = false;
    float phase = 0;
};
