#include "PluginEditor.h"

using namespace ui::col;

void DragOut::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool hov = isMouseOver();
    g.setColour (hov ? ui::col::accent.withAlpha (0.25f) : panelHi);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (hov ? ui::col::accent : line.brighter (0.25f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (hov ? bright : ui::col::text);
    g.setFont (ui::font (11.0f, true));
    g.drawText (text + " " + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x93")), getLocalBounds(), juce::Justification::centred);
}

void DragOut::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 5) return;
    started = true;
    const auto f = maker();
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

// ============================================================================
PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p), proc (p), seq (p), space (p), edit (p), playground (p),
      midiOut ("MIDI", [&p] { return p.writeMidiFile(); }),
      wavOut ("WAV", [&p] { const int c = (int) p.value ("chain"); return p.writeWavFile (engine::chainBars (c)); })
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.addAndMakeVisible (seq);
    content.addChildComponent (space);
    content.addChildComponent (edit);
    content.addChildComponent (playground);
    for (juce::Component* c : { (juce::Component*) &presetPrev, (juce::Component*) &presetNext, (juce::Component*) &presetName, (juce::Component*) &dice,
                                (juce::Component*) &play, (juce::Component*) &patA, (juce::Component*) &patB, (juce::Component*) &chain,
                                (juce::Component*) &tabSpace, (juce::Component*) &tabEdit, (juce::Component*) &tabPlay,
                                (juce::Component*) &menuBtn, (juce::Component*) &midiOut, (juce::Component*) &wavOut })
        content.addAndMakeVisible (c);

    presetName.fontSize = 13.0f;
    presetName.setTooltip ("Beat presets: a beat plus a kit");
    presetName.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 0; i < (int) proc.presets.size(); ++i) m.addItem (i + 1, proc.presets[(size_t) i].name, true, i == proc.currentPreset);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetName), [this] (int r) { if (r > 0) proc.loadPreset (r - 1); });
    };
    presetPrev.onClick = [this] { const int n = (int) proc.presets.size(); if (n) proc.loadPreset ((proc.currentPreset - 1 + n) % n); };
    presetNext.onClick = [this] { const int n = (int) proc.presets.size(); if (n) proc.loadPreset ((proc.currentPreset + 1) % n); };
    dice.setTooltip ("Random preset (locked sounds and lanes stay)");
    dice.onClick = [this] { proc.randomPreset(); };

    play.setClickingTogglesState (true);
    play.setTooltip ("Play the beat on its own when the DAW is stopped (follows the DAW tempo). When the DAW plays, Aae3 always follows it.");
    playAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "play", play);
    for (auto* b : { &patA, &patB }) { b->setRadioGroupId (11); b->setClickingTogglesState (true); }
    patA.onClick = [this] { if (patA.getToggleState()) proc.setParam ("pattern", 0); seq.grid.repaint(); };
    patB.onClick = [this] { if (patB.getToggleState()) proc.setParam ("pattern", 1); seq.grid.repaint(); };
    patA.setTooltip ("Edit / play pattern A"); patB.setTooltip ("Edit / play pattern B");
    chain.addItemList ({ "Chain off", "AB", "AAAB", "ABCD", "A-H" }, 1);
    chain.setTooltip ("Chain: play A and B in turn (AB) or three bars of A then B (AAAB)");
    chainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "chain", chain);

    for (auto* t : { &tabSpace, &tabEdit, &tabPlay }) { t->setRadioGroupId (22); t->setClickingTogglesState (true); t->fontSize = 12.5f; }
    tabSpace.onClick = [this] { if (tabSpace.getToggleState()) showPage (0); };
    tabEdit.onClick = [this] { if (tabEdit.getToggleState()) showPage (1); };
    tabPlay.onClick = [this] { if (tabPlay.getToggleState()) showPage (2); };
    midiOut.setTooltip ("Drag the beat into Ableton as a MIDI clip (notes C1-G1 = slots 1-8)");
    wavOut.setTooltip ("Drag the beat into Ableton as audio (renders the chain length)");

    menuBtn.setTooltip ("Window size and info");
    menuBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const float scales[] = { 0.7f, 0.85f, 1.0f, 1.15f, 1.3f };
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, "Size " + juce::String ((int) (scales[i] * 100)) + " %", true, std::abs (proc.uiScale.load() - scales[i]) < 0.01f);
        m.addSeparator();
        m.addItem (10, "Aae3 " + juce::String (JucePlugin_VersionString) + "  -  MIDI notes C1-G1 play slots 1-8", false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn), [this, scales] (int r) { if (r >= 1 && r <= 5) applyScale (scales[r - 1]); });
    };

    setWantsKeyboardFocus (true);
    applyScale (proc.uiScale.load());
    showPage (juce::jlimit (0, 2, proc.page));
    refreshAll();
    startTimerHz (30);
}

PluginEditor::~PluginEditor() { setLookAndFeel (nullptr); }

void PluginEditor::applyScale (float s)
{
    proc.uiScale.store (s);
    content.setTransform (juce::AffineTransform::scale (s));
    setSize ((int) std::round (baseW * s), (int) std::round (baseH * s));
}

void PluginEditor::showPage (int pg)
{
    proc.page = pg;
    space.setVisible (pg == 0);
    edit.setVisible (pg == 1);
    playground.setVisible (pg == 2);
    tabSpace.setToggleState (pg == 0, juce::dontSendNotification);
    tabEdit.setToggleState (pg == 1, juce::dontSendNotification);
    tabPlay.setToggleState (pg == 2, juce::dontSendNotification);
    if (pg != 2 && proc.playgroundSnap.valid) proc.playgroundSnap.valid = false;   // leaving keeps the changes
    if (pg == 2) playground.enter();
    if (pg == 1) edit.refresh();
}

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.addTransform (juce::AffineTransform::scale (proc.uiScale.load()));
    g.setColour (panel);
    g.fillRect (header);
    g.setColour (line);
    g.drawHorizontalLine (header.getBottom(), 0.0f, (float) baseW);
    // logo: two overlapping rings + wordmark
    const float cy = (float) header.getCentreY();
    g.setColour (juce::Colour (0xffff5a5f)); g.drawEllipse (16, cy - 8, 16, 16, 2.2f);
    g.setColour (juce::Colour (0xff4ea8ff)); g.drawEllipse (25, cy - 8, 16, 16, 2.2f);
    g.setColour (bright);
    g.setFont (ui::font (20.0f, true));
    g.drawText ("AAE3", juce::Rectangle<int> (48, header.getY(), 70, header.getHeight()), juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (ui::font (10.5f));
    g.drawText ("drum space", juce::Rectangle<int> (110, header.getY(), 70, header.getHeight()), juce::Justification::centredLeft);
    g.setFont (ui::font (11.0f, true));
    const juce::String bpm = juce::String (proc.lastBpm, proc.lastBpm == std::floor (proc.lastBpm) ? 0 : 1) + " BPM";
    g.drawText (bpm, juce::Rectangle<int> (play.getRight() + 6, header.getY(), 64, header.getHeight()), juce::Justification::centredLeft);
}

void PluginEditor::resized()
{
    content.setBounds (0, 0, baseW, baseH);
    auto r = juce::Rectangle<int> (0, 0, baseW, baseH);
    header = r.removeFromTop (48);
    auto h = header.reduced (12, 11);
    h.removeFromLeft (180);
    presetPrev.setBounds (h.removeFromLeft (24)); h.removeFromLeft (3);
    presetName.setBounds (h.removeFromLeft (170)); h.removeFromLeft (3);
    presetNext.setBounds (h.removeFromLeft (24)); h.removeFromLeft (6);
    dice.setBounds (h.removeFromLeft (44)); h.removeFromLeft (12);
    play.setBounds (h.removeFromLeft (56)); h.removeFromLeft (74);
    patA.setBounds (h.removeFromLeft (28)); h.removeFromLeft (3);
    patB.setBounds (h.removeFromLeft (28)); h.removeFromLeft (6);
    chain.setBounds (h.removeFromLeft (92)); h.removeFromLeft (10);
    menuBtn.setBounds (h.removeFromRight (34)); h.removeFromRight (8);
    wavOut.setBounds (h.removeFromRight (58)); h.removeFromRight (4);
    midiOut.setBounds (h.removeFromRight (60)); h.removeFromRight (16);
    tabPlay.setBounds (h.removeFromRight (104)); h.removeFromRight (4);
    tabEdit.setBounds (h.removeFromRight (70)); h.removeFromRight (4);
    tabSpace.setBounds (h.removeFromRight (74));

    auto pages = r.removeFromTop (404);
    for (juce::Component* c : { (juce::Component*) &space, (juce::Component*) &edit, (juce::Component*) &playground }) c->setBounds (pages);
    seq.setBounds (r);
}

void PluginEditor::refreshAll()
{
    presetName.setButtonText (proc.presetName);
    const int pat = (int) proc.value ("pattern");
    patA.setToggleState (pat == 0, juce::dontSendNotification);
    patB.setToggleState (pat == 1, juce::dontSendNotification);
    seq.refresh();
    if (space.isVisible()) space.refresh();
    if (edit.isVisible()) edit.refresh();
    if (playground.isVisible()) playground.refresh();
}

void PluginEditor::timerCallback()
{
    const int mv = proc.modelVersion.load();
    if (mv != seenModel) { seenModel = mv; refreshAll(); }
    const int lc = proc.library->changeCount();
    if (lc != seenLib) { seenLib = lc; space.refresh(); }
    const int pat = (int) proc.value ("pattern");
    if (patA.getToggleState() != (pat == 0)) { patA.setToggleState (pat == 0, juce::dontSendNotification); patB.setToggleState (pat == 1, juce::dontSendNotification); seq.grid.repaint(); }
    seq.tick();
    if (space.isVisible()) space.tick();
    if (edit.isVisible()) edit.tick();
    static double lastBpmShown = 0;
    if (proc.lastBpm != lastBpmShown) { lastBpmShown = proc.lastBpm; repaint (header.transformedBy (juce::AffineTransform::scale (proc.uiScale.load()))); }
}

bool PluginEditor::keyPressed (const juce::KeyPress& k)
{
    const int s = proc.selectedSlot;
    const int step = k.getModifiers().isShiftDown() ? 5 : 1;
    if (k.isKeyCode (juce::KeyPress::rightKey)) { proc.stepSimilar (s, step, proc.filter); proc.audition (s); return true; }
    if (k.isKeyCode (juce::KeyPress::leftKey)) { proc.stepSimilar (s, -step, proc.filter); proc.audition (s); return true; }
    if (k.isKeyCode (juce::KeyPress::upKey)) { proc.selectedSlot = std::min (engine::numSlots - 1, s + 1); ++proc.modelVersion; return true; }
    if (k.isKeyCode (juce::KeyPress::downKey)) { proc.selectedSlot = std::max (0, s - 1); ++proc.modelVersion; return true; }
    return false;
}
