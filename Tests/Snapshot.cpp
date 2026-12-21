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
        a.setLaneLock (4, true);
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
        check (b.laneLocked (4), "locks restored");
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
    // a test recording for the Beatbox / Slice tabs: kick, hat, snare, hat ... as clicks of different colour
    juce::File rec = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("aae3_snapshot_loop.wav");
    {
        const double sr = 44100; juce::AudioBuffer<float> b (1, (int) (sr * 2)); b.clear();
        const double hits[] = { 0.0, 0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75 };
        for (int h = 0; h < 8; ++h)
            for (int i = 0; i < 6000; ++i)
            {
                const int p = (int) (hits[h] * sr) + i;
                float v = h % 4 == 0 ? std::sin (i * (0.06f - i * 0.000006f)) * std::exp (-i * 0.0009f)
                        : h % 4 == 2 ? ((float) ((i * 7919) % 200) / 100.0f - 1.0f) * std::exp (-i * 0.0012f) * 0.7f
                                     : ((float) ((i * 104729) % 100) / 50.0f - 1.0f) * std::exp (-i * 0.006f) * 0.5f;
                b.setSample (0, p, b.getSample (0, p) + v * 0.8f);
            }
        rec.deleteFile(); juce::WavAudioFormat w; std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (rec));
        if (auto* wr = w.createWriterFor (os.get(), sr, 1, 16, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> u (wr); u->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }
    const char* names[] = { "", "-region", "-beatbox", "-morph", "-slice", "-edit" };
    for (int shot = 0; shot < 6; ++shot)
    {
        if (pe)
        {
            if (shot == 1)
            {   // a region around the lane's sound
                proc.selectedSlot = 3; const int cur = proc.getSlotSample (3);
                auto sim = proc.library->similar (cur, engine::Filter(), 14);
                proc.setRegion (3, sim, 1); pe->showTab (0);
            }
            if (shot == 2) { pe->context().loadRecordingFile (rec, false); }
            if (shot == 3) { proc.selectedSlot = 0; pe->showTab (2); pe->context().onMapSteer ({ 0.5f, 0.5f }); }
            if (shot == 4) { pe->context().loadRecordingFile (rec, true); }
            if (shot == 5) { pe->showTab (0); pe->showSoundEditor (true); }
        }
        for (int b = 0; b < 140; ++b)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            if (pe) pe->tick();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (base.replace (".png", juce::String (names[shot]) + ".png"));
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    return 0;
}
