// Renders the editor (all three pages) to PNGs while the beat plays, so the UI
// can be checked without a DAW:  xvfb-run ./Snapshot out.png  -> out.png, out-edit.png, out-playground.png
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    engine::Library::setResourcesOverride (juce::File (AAE3_RESOURCES));
    std::printf ("%s", "");
    if (argc > 1 && juce::String (argv[1]) == "--selftest")
    {
        int fails = 0;
        auto check = [&] (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok:  " : "FAIL:", what); if (! ok) ++fails; };
        PluginProcessor a;
        a.setPlayConfigDetails (0, 2, 48000.0, 512);
        a.prepareToPlay (48000.0, 512);
        a.loadPreset (2);
        a.setParam ("s3_pitch", -5.0f);
        a.editSeq ([] (engine::SeqData& d) { d.pat[1][6][3] = { 0.42f, 3 }; d.lane[6].nudge = -0.25f; d.lane[6].individualGroove = true; d.lane[6].grooveType = 7; });
        a.sampleLock[4] = true;
        juce::MemoryBlock mb; a.getStateInformation (mb);
        PluginProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (int s = 0; s < 8; ++s) same &= a.getSlotSampleName (s) == b.getSlotSampleName (s);
        check (same, "kit restored");
        const auto& st = b.getSeq().pat[1][6][3];
        check (std::abs (st.vel - 0.42f) < 0.01f && st.roll == 3, "step velocity + roll restored");
        check (std::abs (b.getSeq().lane[6].nudge + 0.25f) < 0.001f && b.getSeq().lane[6].individualGroove && b.getSeq().lane[6].grooveType == 7, "lane settings restored");
        check (std::abs (b.value ("s3_pitch") + 5.0f) < 0.01f, "parameters restored");
        check (b.sampleLock[4], "locks restored");
        check (b.presetName == a.presetName, "preset name restored");
        // MIDI note in -> slot plays
        b.setPlayConfigDetails (0, 2, 48000.0, 512); b.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (18, 512); juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 10);
        const int before = b.engine.hitCounter[1].load();
        b.processBlock (buf, midi);
        float pk = 0; for (int i = 0; i < 4; ++i) b.processBlock (buf, midi), pk = std::max (pk, buf.getMagnitude (0, 0, 512));
        check (b.engine.hitCounter[1].load() == before + 1 && pk > 0.01f, "MIDI note 37 (C#1) plays slot 2");
        auto mf = b.writeMidiFile();
        check (mf.getSize() > 100, "MIDI drag-out file written");
        juce::FileInputStream mis (mf); juce::MidiFile m; m.readFrom (mis);
        int notes = 0; for (auto* e : *m.getTrack (0)) if (e->message.isNoteOn()) ++notes;
        check (notes > 20, "MIDI file has the beat's notes");
        auto wf = b.writeWavFile (1);
        check (wf.getSize() > 100000, "WAV drag-out file written");
        std::printf ("%s\n", fails == 0 ? "SELFTEST PASSED" : "SELFTEST FAILED");
        return fails;
    }
    PluginProcessor proc;
    proc.setPlayConfigDetails (0, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    proc.setParam ("play", 1.0f);
    proc.selectedSlot = 1;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* pe = dynamic_cast<PluginEditor*> (ed.get());
    juce::AudioBuffer<float> buf (18, 512); juce::MidiBuffer midi;
    const juce::String base (argc > 1 ? argv[1] : "/tmp/snapshot.png");
    const char* suffix[] = { "", "-edit", "-playground" };
    for (int page = 0; page < 3; ++page)
    {
        if (pe) pe->showPage (page);
        for (int b = 0; b < 140; ++b)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            if (pe) pe->tick();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (base.replace (".png", juce::String (suffix[page]) + ".png"));
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    return 0;
}
