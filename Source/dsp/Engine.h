// Aae3 audio engine: step sequencer (host-synced), 8 sample slots with
// per-slot sound shaping, choke groups, two send effects and the master chain.
// No allocation or locking in process().
#pragma once
#include "Fx.h"
#include "Library.h"
#include "Sequencer.h"
#include <atomic>
#include <memory>

namespace engine
{
struct SlotParams
{
    float volDb = 0, pan = 0, haas = 0, pitch = 0, spread = 0, tone = 0, cut = 0;
    float transient = 0, hold = 1, decayMs = 2000, start = 0, end = 1, fadeIn = 0, fadeOut = 0;
    float velSens = 1, velStart = 0, sendA = 0, sendB = 0;
    bool mute = false, solo = false, reverse = false, phase = false;
    int stereo = 0, mono = 0, group = 0, output = 0;
};

struct GlobalParams
{
    float kitDb = 0, kitPitch = 0;
    int fxType[2] { 0, 10 };
    float fxLength[2] { 0.5f, 0.5f }, fxTone[2] { 0, 0 }, fxLevel[2] { 0.5f, 0.5f };
    int crunchType = 0; float crunch = 0;
    float hpHz = 20, lpHz = 20000; bool steep = false, clip = true;
    float masterDb = 0;
    int groove = 0; float grooveAmount = 0.5f;
    std::array<float, 4> accent { 0, 0, 0, 0 };
    int pattern = 0, chain = 0;
    bool play = false;
};

struct Transport { bool hostPlaying = false; double ppq = 0; double bpm = 120; };

struct NoteEvent { int offset; int slot; float vel; };

// Region step-picking: a lane plays a different sound from this set on every hit.
struct Region
{
    std::vector<std::shared_ptr<const SampleData>> items;   // nearest to the centre first
    int mode = 0;                                           // 0 random, 1 cycle, 2 near centre, 3 frozen
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int maxBlock);
    void setSlotSample (int slot, std::shared_ptr<const SampleData>);
    std::shared_ptr<const SampleData> getSlotSample (int slot) const;
    void setRegion (int slot, std::shared_ptr<const Region>);   // nullptr = off
    void setSeq (const SeqData& d) { seq = d; }
    SlotParams slot[numSlots];
    GlobalParams global;

    // out[0..1] = main L/R; aux[s] = optional stereo pair for slot s (nullptr = mix into main)
    void process (const Transport&, const NoteEvent* external, int numExternal,
                  float* mainL, float* mainR, float* const* auxL, float* const* auxR, int n);
    void allNotesOff();

    // read by the UI
    std::atomic<float> playPos { -1.0f };      // position in steps within the current chain cycle, -1 = stopped
    std::atomic<int> playPattern { 0 };
    std::atomic<float> slotLevel[numSlots];
    std::atomic<int> hitCounter[numSlots];
    std::atomic<float> outPeak { 0 };

    // offline helpers (tests, WAV export): renders `bars` bars from bar 0 at bpm
    void renderBars (int bars, double bpm, juce::AudioBuffer<float>& out, double sr);

private:
    struct Voice
    {
        bool active = false;
        int slot = 0;
        std::shared_ptr<const SampleData> data;
        double posL = 0, posR = 0, incL = 1, incR = 1;
        int rStart = 0, rEnd = 0;       // region (sample frames)
        bool reverse = false;
        float gain = 1, decayCoef = 1, envDecay = 1, transient = 0;
        int age = 0, holdSamples = 0, fadeInS = 0, fadeOutS = 0;
        int stopCount = -1;            // >= 0 while fading out after a choke
        int stereo = 0; bool phase = false;
        unsigned order = 0;
    };
    void trigger (int slot, float vel, float extraGainDb, int key);
    std::shared_ptr<const SampleData> pickSample (int slot, int key);
    void stopSlotVoices (int slot, bool exceptNewest);
    void renderVoices (int from, int to);
    void collectSequencerEvents (const Transport&, int n);

    double sr = 44100;
    int maxBlock = 512;
    SeqData seq;
    std::shared_ptr<const SampleData> samples[numSlots];
    std::shared_ptr<const Region> regions[numSlots];
    int regionCursor[numSlots] {}; int regionCounter = 0;
    std::atomic<int> sampleVersion { 0 };
    static constexpr int maxVoices = 48;
    Voice voices[maxVoices];
    unsigned voiceOrder = 0;

    juce::AudioBuffer<float> slotBuf;     // 2 * numSlots channels
    juce::AudioBuffer<float> sendBuf, fxOut;
    Svf cutF[numSlots][2];
    Shelf lowS[numSlots][2], highS[numSlots][2];
    std::vector<float> haasBuf[numSlots][2];
    int haasPos[numSlots] {};
    float slotGainSm[numSlots] {};
    SendFx sends[2];
    Crunch crunch;
    Svf hp[2][2], lp[2][2];
    float masterSm = 1, kitSm = 1;

    struct SeqEvent { int offset; int slot; float vel; float accDb; int key; };
    SeqEvent seqEvents[512];
    int numSeqEvents = 0;
    bool wasRunning = false, internalWas = false;
    double internalPos = 0;
    float lastAccent[numSlots] {};
};

// Spin-free handoff of a SeqData snapshot from the message thread to the audio thread.
} // namespace engine
