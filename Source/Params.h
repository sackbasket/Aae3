// All automatable parameters. Ids must never change once released (they are
// stored in Ableton sets). Per-slot parameters are "s<N>_<suffix>", N = 1..8.
#pragma once
#include <vector>
#include <juce_core/juce_core.h>

struct FloatSpec
{
    const char* id;      // suffix for slot params, full id for globals
    const char* name;
    float min, max, def;
    float skewCentre;    // value at the knob's centre (0 = linear)
    const char* unit;
    int decimals;
    bool bipolar;
};

struct ChoiceSpec { const char* id; const char* name; juce::StringArray items; int def; };
struct BoolSpec { const char* id; const char* name; bool def; };

inline const std::vector<FloatSpec>& slotFloatSpecs()
{
    static const std::vector<FloatSpec> s = {
        { "vol",      "Volume",      -60, 6,    0,    0,   "dB", 1, false },
        { "pan",      "Pan",        -100, 100,  0,    0,   "",   0, true },
        { "haas",     "Haas",       -100, 100,  0,    0,   "%",  0, true },
        { "pitch",    "Pitch",       -12, 12,   0,    0,   "st", 2, true },
        { "spread",   "Spread",        0, 100,  0,    0,   "ct", 0, false },
        { "tone",     "Tone",       -100, 100,  0,    0,   "",   0, true },
        { "cut",      "Cut",        -100, 100,  0,    0,   "",   0, true },
        { "trans",    "Transient",  -100, 100,  0,    0,   "%",  0, true },
        { "hold",     "Hold",          0, 100,  100,  0,   "%",  0, false },
        { "decay",    "Decay",         5, 2000, 2000, 250, "ms", 0, false },
        { "start",    "Start",         0, 100,  0,    0,   "%",  1, false },
        { "end",      "End",           0, 100,  100,  0,   "%",  1, false },
        { "fadein",   "Fade In",       0, 100,  0,    0,   "%",  1, false },
        { "fadeout",  "Fade Out",      0, 100,  0,    0,   "%",  1, false },
        { "velsens",  "Vel > Level",   0, 100,  100,  0,   "%",  0, false },
        { "velstart", "Vel > Start",   0, 100,  0,    0,   "%",  0, false },
        { "senda",    "Send A",        0, 100,  0,    0,   "%",  0, false },
        { "sendb",    "Send B",        0, 100,  0,    0,   "%",  0, false },
    };
    return s;
}

inline const std::vector<ChoiceSpec>& slotChoiceSpecs()
{
    static const std::vector<ChoiceSpec> s = {
        { "stereo", "Stereo", { "Stereo", "Mono", "Left", "Right" }, 0 },
        { "voice",  "Voice",  { "Poly", "Mono" }, 0 },
        { "group",  "Choke",  { "Off", "1", "2", "3", "4" }, 0 },
        { "out",    "Output", { "Main", "Own" }, 0 },
    };
    return s;
}

inline const std::vector<BoolSpec>& slotBoolSpecs()
{
    static const std::vector<BoolSpec> s = {
        { "mute", "Mute", false }, { "solo", "Solo", false }, { "rev", "Reverse", false }, { "phase", "Phase", false },
    };
    return s;
}

inline juce::String slotId (int slot, const char* suffix) { return "s" + juce::String (slot + 1) + "_" + suffix; }

inline juce::StringArray sendTypeNames()
{
    return { "Room", "Studio", "Chamber", "Hall", "Plate", "Spring", "Gated", "Cave", "Wash",
             "Echo 1/4", "Ping Pong", "Dotted 1/8", "Triplet 1/8", "Tape Echo", "Slap" };
}
inline juce::StringArray crunchTypeNames() { return { "Warm", "Tape", "Drive", "Fuzz", "Fold", "Crush", "Decimate", "Rectify" }; }
inline juce::StringArray grooveNames()
{
    return { "Straight", "Swing 8", "Swing 16", "Shuffle", "Lazy", "Rush", "Drag", "Stumble", "Limp", "Bounce",
             "Wonky", "Human", "Gallop", "Half Swing", "Tilt" };
}

inline const std::vector<FloatSpec>& globalFloatSpecs()
{
    static const std::vector<FloatSpec> s = {
        { "kit_level", "Kit Level",   -60, 6,     0,     0,    "dB", 1, false },
        { "kit_pitch", "Kit Pitch",   -12, 12,    0,     0,    "st", 2, true },
        { "fxa_len",   "FX A Length",   0, 100,   45,    0,    "%",  0, false },
        { "fxa_tone",  "FX A Tone",  -100, 100,   0,     0,    "",   0, true },
        { "fxa_level", "FX A Level",    0, 100,   50,    0,    "%",  0, false },
        { "fxb_len",   "FX B Length",   0, 100,   40,    0,    "%",  0, false },
        { "fxb_tone",  "FX B Tone",  -100, 100,   0,     0,    "",   0, true },
        { "fxb_level", "FX B Level",    0, 100,   50,    0,    "%",  0, false },
        { "crunch",    "Crunch",        0, 100,   0,     0,    "%",  0, false },
        { "hp",        "Low Cut",      20, 2000,  20,    150,  "Hz", 0, false },
        { "lp",        "High Cut",    200, 20000, 20000, 2500, "Hz", 0, false },
        { "master",    "Master",      -24, 6,     0,     0,    "dB", 1, false },
        { "groove_amt","Groove",        0, 100,   50,    0,    "%",  0, false },
        { "acc1",      "Accent 1/2",  -100, 100,  0,     0,    "",   0, true },
        { "acc2",      "Accent 1/4",  -100, 100,  0,     0,    "",   0, true },
        { "acc3",      "Accent 3/16", -100, 100,  0,     0,    "",   0, true },
        { "acc4",      "Accent 1/8",  -100, 100,  0,     0,    "",   0, true },
        { "morph_a",   "Morph A",       0, 100,   100,   0,    "%",  0, false },
        { "morph_b",   "Morph B",       0, 100,   0,     0,    "%",  0, false },
        { "morph_c",   "Morph C",       0, 100,   0,     0,    "%",  0, false },
    };
    return s;
}

inline const std::vector<ChoiceSpec>& globalChoiceSpecs()
{
    static const std::vector<ChoiceSpec> s = {
        { "fxa_type",    "FX A Type",   sendTypeNames(), 1 },
        { "fxb_type",    "FX B Type",   sendTypeNames(), 10 },
        { "crunch_type", "Crunch Type", crunchTypeNames(), 0 },
        { "groove",      "Groove Type", grooveNames(), 0 },
        { "pattern",     "Pattern",     { "A", "B", "C", "D", "E", "F", "G", "H" }, 0 },
        { "chain",       "Chain",       { "Off", "AB", "AAAB", "ABCD", "A-H" }, 0 },
    };
    return s;
}

inline const std::vector<BoolSpec>& globalBoolSpecs()
{
    static const std::vector<BoolSpec> s = { { "steep", "Steep Filters", false }, { "softclip", "Soft Clip", true }, { "play", "Play", false } };
    return s;
}
