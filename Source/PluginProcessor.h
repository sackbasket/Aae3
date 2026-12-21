#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "dsp/Library.h"
#include "dsp/Tools.h"
#include "Params.h"

struct Preset
{
    juce::String name;
    double bpm = 120;
    int groove = 0; float grooveAmount = 0;
    std::array<float, 4> accent {};
    std::array<juce::String, engine::numSlots> kit;
    engine::SeqData seq;
    juce::NamedValueSet params;
};

class PluginProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PluginProcessor();
    ~PluginProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return std::max (1, (int) presets.size()); }
    int getCurrentProgram() override { return std::max (0, currentPreset); }
    void setCurrentProgram (int i) override { if (i >= 0 && i < (int) presets.size() && i != currentPreset) loadPreset (i); }
    const juce::String getProgramName (int i) override { return i >= 0 && i < (int) presets.size() ? presets[(size_t) i].name : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    engine::Engine engine;
    juce::SharedResourcePointer<engine::Library> library;
    std::atomic<float> uiScale { 1.0f };

    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float plainValue);
    void resetSlotParams (int slot, bool keepMute = false);
    // A locked lane (Lock button sets both flags) keeps its sound, pattern and settings through
    // presets, dice, kit changes and Generate. Mute is separate and is never touched by generators.
    bool laneLocked (int s) const { return sampleLock[(size_t) s] && beatLock[(size_t) s]; }
    void setLaneLock (int s, bool on) { sampleLock[(size_t) s] = on; beatLock[(size_t) s] = on; ++modelVersion; }
    void generateLane (int s, bool newSound);   // new pattern (and optionally a similar sound) for one lane
    void generateAll();                         // every unlocked lane; muted lanes stay muted

    // ---- model (message thread) ----
    const engine::SeqData& getSeq() const { return seqModel; }
    void editSeq (const std::function<void (engine::SeqData&)>& fn);   // applies + hands to the audio thread
    int getSlotSample (int slot) const { return library->indexOf (slotSampleId[(size_t) slot]); }
    juce::String getSlotSampleName (int slot) const;
    bool setSlotSample (int slot, int libraryIndex, bool audition = false);
    bool setSlotSampleFromFile (int slot, const juce::File&);
    std::array<bool, engine::numSlots> sampleLock {}, beatLock {};
    std::array<std::vector<int>, engine::numSlots> similarList;   // per-slot similarity list (anchor first)
    std::array<int, engine::numSlots> similarPos {};
    void refreshSimilar (int slot, const engine::Filter&);
    void stepSimilar (int slot, int delta, const engine::Filter&);
    void stepKitSimilar (int delta, const engine::Filter&);
    void audition (int slot, float vel = 0.85f);

    // ---- region step-picking: a lane plays a different sound from a lassoed map region on every hit ----
    struct RegionState { std::vector<int> items; int mode = 0; bool frozen = false; bool on = false; };
    std::array<RegionState, engine::numSlots> region;
    void setRegion (int slot, const std::vector<int>& libraryIndices, int mode);   // nearest-to-centre first
    void setRegionMode (int slot, int mode);
    void clearRegion (int slot);

    // ---- morph: blend 2-3 sounds, steered from the map or a triangle ----
    struct MorphState { std::array<juce::String, 3> id; std::array<float, 3> w { 1, 0, 0 }; int mode = 0; bool on = false; };
    std::array<MorphState, engine::numSlots> morphState;
    void setMorph (int slot, const std::array<juce::String, 3>& ids, const std::array<float, 3>& w, int mode);   // bakes a new sound
    void clearMorph (int slot);

    // ---- loops and beatbox: drop a recording, get a kit and/or a beat ----
    struct Recording { juce::String name; std::shared_ptr<engine::SampleData> data; std::vector<int> bounds; float sensitivity = 0.55f; bool isLoop = true; };
    Recording recording;
    bool loadRecording (const juce::File&, bool asLoop);                 // false if unreadable
    void resliceRecording (float sensitivity, bool byGrid, int gridDivisions);
    // returns a short human summary ("6 hits: 2 kick, 1 snare, 3 hat")
    juce::String applyRecording (bool buildKit, bool buildBeat, bool useSlicesAsSounds, bool fitToHostTempo, bool shuffle);
    std::vector<engine::Library::Match> recordingMatches;

    std::vector<Preset> presets;
    int currentPreset = -1;
    juce::String presetName { "Init" };
    void loadPreset (int index);
    void randomPreset();
    std::atomic<int> modelVersion { 0 };   // UI refresh trigger

    // drag-out
    juce::File writeMidiFile() const;
    juce::File writeWavFile (int bars);

    // shared UI state stored with the set
    engine::Filter filter;
    struct Snapshot { engine::SeqData seq; std::array<juce::String, engine::numSlots> kit; bool valid = false; } playgroundSnap;
    void takeSnapshot();
    void restoreSnapshot();
    int selectedSlot = 0;
    int page = 0;
    double lastBpm = 120.0;
    std::atomic<bool> hostSync { false };   // the host gave us a tempo
    void morphFromParams();                 // follows the morph_a/b/c parameters (automation) on the message thread

private:
    void timerCallback() override { morphFromParams(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static BusesProperties makeBuses();
    void loadPresets();
    void pushParamsToEngine (engine::Engine&) const;

    engine::SeqData seqModel;
    juce::SpinLock seqLock;
    std::atomic<int> seqVersion { 1 };
    int audioSeqVersion = 0;
    std::array<juce::String, engine::numSlots> slotSampleId;

    juce::AbstractFifo uiFifo { 64 };
    std::array<engine::NoteEvent, 64> uiEvents {};
    std::vector<engine::NoteEvent> blockEvents;
    struct SlotCache { std::array<std::atomic<float>*, 18> f {}; std::array<std::atomic<float>*, 4> c {}, b {}; };
    std::array<SlotCache, engine::numSlots> pc;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
