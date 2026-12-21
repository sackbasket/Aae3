#include "PluginEditor.h"

using namespace ui::col;

void DragOut::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool hov = isMouseOver();
    if (gradient)
    {
        for (int i = 3; i >= 1; --i) { g.setColour (juce::Colour (0xffb388ff).withAlpha (0.05f * (float) (4 - i) * (hov ? 1.6f : 1.0f))); g.fillRect (r.expanded ((float) i * 2.0f, (float) i)); }
        g.setGradientFill (juce::ColourGradient (pink, r.getX(), r.getY(), accent2, r.getRight(), r.getBottom(), false));
        g.fillRect (r);
        g.setColour (juce::Colour (0xff12040b)); g.setFont (ui::condensed (13.0f, true));
        g.drawText (text.toUpperCase() + "  " + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x93")), getLocalBounds(), juce::Justification::centred);
        return;
    }
    g.setColour (hov ? accent.withAlpha (0.2f) : panelHi); g.fillRect (r);
    g.setColour (hov ? accent : line.brighter (0.25f)); g.drawRect (r, 1.0f);
    g.setColour (hov ? bright : ui::col::text);
    g.setFont (ui::condensed (12.5f, true));
    g.drawText (text.toUpperCase() + "  " + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x93")), getLocalBounds(), juce::Justification::centred);
}

void DragOut::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 5) return;
    started = true;
    const auto f = maker();
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void TopBar::paint (juce::Graphics& g)
{
    g.setColour (bg.withAlpha (0.82f)); g.fillRect (0, 0, getWidth(), 44);
    g.setColour (line); g.drawHorizontalLine (43, 0.0f, (float) getWidth());
    // logo: a lime dot on a ring, then the wordmark
    g.setColour (accent); g.drawEllipse (14.0f, 13.0f, 18.0f, 18.0f, 1.4f); g.fillEllipse (20.0f, 19.0f, 6.0f, 6.0f);
    g.setColour (bright); g.setFont (ui::condensed (24.0f, true));
    g.drawText ("AAE3", juce::Rectangle<int> (40, 0, 70, 44), juce::Justification::centredLeft);
    // tempo + host sync
    const double bpm = proc.lastBpm;
    const juce::String t = juce::String (bpm, bpm == std::floor (bpm) ? 0 : 1);
    const int x = bpmArea.getX();
    g.setColour (bright); g.setFont (ui::mono (15.0f));
    g.drawText (t, juce::Rectangle<int> (x, 0, 48, 44), juce::Justification::centredRight);
    g.setColour (dim); g.setFont (ui::condensed (11.0f, true));
    g.drawText ("BPM", juce::Rectangle<int> (x + 52, 0, 30, 44), juce::Justification::centredLeft);
    const bool sync = proc.hostSync.load();
    auto badge = juce::Rectangle<float> ((float) x + 88.0f, 13.0f, 82.0f, 18.0f);
    g.setColour (sync ? accent.withAlpha (0.15f) : panelHi); g.fillRect (badge);
    g.setColour (sync ? accent : line); g.drawRect (badge, 1.0f);
    g.setColour (sync ? accent : dim); g.setFont (ui::condensed (11.5f, true));
    g.drawText (sync ? "HOST SYNC" : "MANUAL", badge, juce::Justification::centred);
}

// ============================================================================
PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p), proc (p), map (p), bar (p), deck (p), selected (p), ctx (p), edit (p),
      midiOut ("Export", [&p] { return p.writeMidiFile(); }, true),
      wavOut ("WAV", [&p] { return p.writeWavFile (engine::chainBars ((int) p.value ("chain"))); })
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.addAndMakeVisible (map);
    content.addAndMakeVisible (bar);
    content.addAndMakeVisible (deck);
    content.addAndMakeVisible (selected);
    content.addAndMakeVisible (ctx);
    content.addChildComponent (edit);
    for (juce::Component* c : { (juce::Component*) &kitPrev, (juce::Component*) &kitNext, (juce::Component*) &kitName, (juce::Component*) &folders, (juce::Component*) &dice,
                                (juce::Component*) &zoomIn, (juce::Component*) &zoomOut, (juce::Component*) &fitBtn, (juce::Component*) &menuBtn,
                                (juce::Component*) &search, (juce::Component*) &closeEdit, (juce::Component*) &midiOut, (juce::Component*) &wavOut })
        content.addAndMakeVisible (c);

    kitName.fontSize = 13.0f;
    kitName.setTooltip ("Kits and beats: pick a preset (locked lanes keep their sound and pattern)");
    kitName.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 0; i < (int) proc.presets.size(); ++i) m.addItem (i + 1, proc.presets[(size_t) i].name, true, i == proc.currentPreset);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&kitName), [this] (int r) { if (r > 0) proc.loadPreset (r - 1); });
    };
    kitPrev.setTooltip ("Previous kit"); kitNext.setTooltip ("Next kit");
    kitPrev.onClick = [this] { const int n = (int) proc.presets.size(); if (n) proc.loadPreset ((proc.currentPreset - 1 + n) % n); };
    kitNext.onClick = [this] { const int n = (int) proc.presets.size(); if (n) proc.loadPreset ((proc.currentPreset + 1) % n); };
    dice.setTooltip ("New kit and beat. Locked lanes stay as they are, muted lanes stay muted.");
    dice.onClick = [this] { proc.generateAll(); };

    search.setTextToShowWhenEmpty ("search name, kit, folder...  e.g. 808", dim);
    search.setFont (ui::font (13.0f));
    search.setColour (juce::TextEditor::outlineColourId, line);
    search.setColour (juce::TextEditor::focusedOutlineColourId, accent);
    search.setColour (juce::TextEditor::backgroundColourId, panel);
    search.onTextChange = [this] { proc.filter.text = search.getText(); map.repaint(); };
    search.onEscapeKey = [this] { search.clear(); proc.filter.text.clear(); map.repaint(); };
    for (int t = 0; t < engine::kNumTypes - 1; ++t)
    {
        auto c = std::make_unique<ui::Chip> ("", ui::typeColour (t));
        c->setClickingTogglesState (true);
        c->setToggleState (true, juce::dontSendNotification);
        c->setTooltip ("Show " + juce::String (engine::typeLabel (t)) + " sounds. Alt-click: only this type");
        c->onClick = [this, t]
        {
            if (juce::ModifierKeys::currentModifiers.isAltDown())
                for (int k = 0; k < engine::kNumTypes; ++k) proc.filter.types[(size_t) k] = k == t;
            else proc.filter.types[(size_t) t] = typeDots[(size_t) t]->getToggleState();
            for (int k = 0; k < (int) typeDots.size(); ++k) typeDots[(size_t) k]->setToggleState (proc.filter.types[(size_t) k], juce::dontSendNotification);
            map.repaint();
        };
        content.addAndMakeVisible (*c);
        typeDots.push_back (std::move (c));
    }
    folders.setTooltip ("Your own sample folders");
    folders.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "Add a folder...");
        m.addItem (2, "Rescan folders");
        m.addSeparator();
        int id = 100;
        for (auto& f : proc.library->getUserFolders()) m.addItem (id++, "Remove  " + juce::File (f).getFileName());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&folders), [this] (int r)
        {
            if (r == 1)
            {
                chooser = std::make_unique<juce::FileChooser> ("Add a sample folder", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
                { if (fc.getResult().isDirectory()) proc.library->addUserFolder (fc.getResult()); });
            }
            else if (r == 2) proc.library->rescanUserFolders();
            else if (r >= 100) { auto fl = proc.library->getUserFolders(); if (r - 100 < fl.size()) proc.library->removeUserFolder (fl[r - 100]); }
        });
    };
    zoomIn.onClick = [this] { map.zoomBy (1.5f); };
    zoomOut.onClick = [this] { map.zoomBy (1.0f / 1.5f); };
    fitBtn.onClick = [this] { map.fit(); };
    midiOut.setTooltip ("Drag the beat into Ableton as a MIDI clip (notes C1-G1 = lanes 1-8)");
    wavOut.setTooltip ("Drag the beat into Ableton as audio (renders the chain length)");
    menuBtn.setTooltip ("Window size and info");
    menuBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const float scales[] = { 0.7f, 0.85f, 1.0f, 1.15f, 1.3f };
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, "Size " + juce::String ((int) (scales[i] * 100)) + " %", true, std::abs (proc.uiScale.load() - scales[i]) < 0.01f);
        m.addSeparator();
        m.addItem (10, "Aae3 " + juce::String (JucePlugin_VersionString) + "  -  MIDI notes C1-G1 play lanes 1-8", false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn), [this, scales] (int r) { if (r >= 1 && r <= 5) applyScale (scales[r - 1]); });
    };

    // map <-> cards
    map.onLasso = [this] (const std::vector<int>& items) { ctx.onLasso (items); };
    map.onSteer = [this] (juce::Point<float> w) { ctx.onMapSteer (w); };
    map.onPickForMorph = [this] (int i) { ctx.onMapPick (i); };
    map.onAudioFile = [this] (const juce::File& f) { ctx.loadRecordingFile (f, ctx.getTab() == ContextCard::slice); };
    ctx.onTabChanged = [this] (int t) { onTabChanged (t); };
    ctx.onAnchorsChanged = [this] (std::array<int, 3> a) { map.morphAnchors = a; map.repaint(); };
    closeEdit.setVisible (false);
    closeEdit.onClick = [this] { showSoundEditor (false); };
    selected.onOpenEditor = [this] { showSoundEditor (! editorOpen); };

    setWantsKeyboardFocus (true);
    applyScale (proc.uiScale.load());
    refreshAll();
    startTimerHz (30);
}

PluginEditor::~PluginEditor() { setLookAndFeel (nullptr); }

void PluginEditor::onTabChanged (int tab)
{
    map.steerMode = tab == ContextCard::morph;
    map.pickMode = false;
    if (tab == ContextCard::morph) map.pickMode = false;
    map.repaint();
}

void PluginEditor::showSoundEditor (bool on)
{
    editorOpen = on;
    edit.setVisible (on);
    closeEdit.setVisible (on);
    if (on) { edit.toBack(); edit.toFront (false); edit.refresh(); }
    resized();
}

void PluginEditor::applyScale (float s)
{
    proc.uiScale.store (s);
    content.setTransform (juce::AffineTransform::scale (s));
    setSize ((int) std::round (baseW * s), (int) std::round (baseH * s));
}

void PluginEditor::paint (juce::Graphics& g) { g.fillAll (bg); }

void PluginEditor::resized()
{
    content.setBounds (0, 0, baseW, baseH);
    map.setBounds (0, 0, baseW, baseH);
    bar.setBounds (0, 0, baseW, 44);
    // top bar
    auto h = topBar.reduced (12, 8);
    h.removeFromLeft (118);
    kitPrev.setBounds (h.removeFromLeft (24)); h.removeFromLeft (3);
    kitName.setBounds (h.removeFromLeft (130)); h.removeFromLeft (3);
    kitNext.setBounds (h.removeFromLeft (24)); h.removeFromLeft (12);
    search.setBounds (h.removeFromLeft (190)); h.removeFromLeft (10);
    for (auto& d : typeDots) { d->setBounds (h.removeFromLeft (14).withHeight (14).translated (0, 7)); h.removeFromLeft (4); }
    h.removeFromLeft (10);
    bar.bpmArea = { h.getX(), 0, 180, 44 };
    menuBtn.setBounds (h.removeFromRight (30)); h.removeFromRight (8);
    midiOut.setBounds (h.removeFromRight (92)); h.removeFromRight (6);
    wavOut.setBounds (h.removeFromRight (58)); h.removeFromRight (10);
    dice.setBounds (h.removeFromRight (46)); h.removeFromRight (4);
    folders.setBounds (h.removeFromRight (64));
    // floating panels
    deck.setBounds (12, baseH - 12 - Deck::height, Deck::width, Deck::height);
    selected.setBounds (baseW - 12 - 320, 56, 320, 262);
    ctx.setBounds (baseW - 12 - 320, 330, 320, baseH - 12 - 330);
    // map helper buttons (free area above the deck)
    const int fy = deck.getY() - 30;
    zoomIn.setBounds (14, fy, 26, 22); zoomOut.setBounds (44, fy, 26, 22); fitBtn.setBounds (74, fy, 40, 22);
    map.freeArea = { 20, 54, baseW - 12 - 320 - 12 - 20, deck.getY() - 54 + 30 };
    closeEdit.setBounds (folders.getX() - 4 - 150, 8, 150, 28);
    edit.setBounds (0, 44, baseW, 404);
}

void PluginEditor::refreshAll()
{
    kitName.setButtonText (proc.presetName);
    deck.refresh();
    selected.refresh();
    ctx.refresh();
    if (edit.isVisible()) edit.refresh();
    map.repaint();
}

void PluginEditor::timerCallback()
{
    const int mv = proc.modelVersion.load();
    if (mv != seenModel) { seenModel = mv; refreshAll(); }
    const int lc = proc.library->changeCount();
    if (lc != seenLib) { seenLib = lc; map.repaint(); }
    deck.tick();
    map.tick();
    ctx.tick();
    if (edit.isVisible()) edit.tick();
    if (proc.lastBpm != lastBpmShown || proc.hostSync.load() != lastSync) { lastBpmShown = proc.lastBpm; lastSync = proc.hostSync.load(); bar.repaint(); }
}

bool PluginEditor::keyPressed (const juce::KeyPress& k)
{
    const int s = proc.selectedSlot;
    const int step = k.getModifiers().isShiftDown() ? 5 : 1;
    if (k.isKeyCode (juce::KeyPress::escapeKey) && editorOpen) { showSoundEditor (false); return true; }
    if (k.isKeyCode (juce::KeyPress::rightKey)) { proc.stepSimilar (s, step, proc.filter); proc.audition (s); return true; }
    if (k.isKeyCode (juce::KeyPress::leftKey)) { proc.stepSimilar (s, -step, proc.filter); proc.audition (s); return true; }
    if (k.isKeyCode (juce::KeyPress::upKey)) { proc.selectedSlot = std::min (engine::numSlots - 1, s + 1); ++proc.modelVersion; return true; }
    if (k.isKeyCode (juce::KeyPress::downKey)) { proc.selectedSlot = std::max (0, s - 1); ++proc.modelVersion; return true; }
    return false;
}
