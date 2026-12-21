// Beat data: 8 lanes x 16 steps, patterns A and B, per-lane nudge / groove /
// accent, groove templates and the accentuator. Pure data + small helpers.
#pragma once
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace engine
{
constexpr int numSlots = 8, numSteps = 16, numPatterns = 8;

struct Step { float vel = 0.0f; int roll = 0; float prob = 1.0f; };   // vel 0 = off, roll 0 / 2 / 3 / 4, prob = chance the step plays

struct LaneSettings
{
    float nudge = 0.0f;          // -0.5 .. +0.5 step
    bool individualGroove = false;
    int grooveType = 0;
    float grooveAmount = 0.5f;   // 0..1
    bool accent = true;          // follows the accentuator
    int length = numSteps;       // steps before the lane loops (1..16): polymeter
};

struct SeqData
{
    std::array<std::array<std::array<Step, numSteps>, numSlots>, numPatterns> pat {};   // [pattern][lane][step]
    std::array<LaneSettings, numSlots> lane {};

    // pattern strings: '.' off, 'g' ghost .35, 'o' .55, 'x' .8, 'X' 1, '2'/'3'/'4' .8 with a roll
    static std::string toString (const std::array<Step, numSteps>&);
    static std::array<Step, numSteps> fromString (const std::string&);
};

struct Groove { const char* name; float timing[16]; float vel[16]; };
const std::vector<Groove>& grooves();

// Accentuator: four bipolar amounts on cycles of 8, 4, 3 and 2 steps (half bar,
// beat, dotted eighth, eighth). Returns a gain in dB for the given step.
inline float accentDb (const std::array<float, 4>& a, int step)
{
    static const float periods[4] = { 8.0f, 4.0f, 3.0f, 2.0f };
    float db = 0;
    for (int k = 0; k < 4; ++k) db += a[(size_t) k] * 6.0f * std::cos (6.2831853f * (float) step / periods[k]);
    return std::fmax (-15.0f, std::fmin (9.0f, db));
}

// chain: 0 = off (play `selected`), 1 = AB, 2 = AAAB, 3 = ABCD, 4 = A..H (one bar each)
inline int patternForBar (long long bar, int chain, int selected)
{
    if (chain == 1) return (int) (((bar % 2) + 2) % 2);
    if (chain == 2) return (((bar % 4) + 4) % 4) == 3 ? 1 : 0;
    if (chain == 3) return (int) (((bar % 4) + 4) % 4);
    if (chain == 4) return (int) (((bar % 8) + 8) % 8);
    return selected;
}
inline int chainBars (int chain) { return chain == 0 ? 1 : chain == 1 ? 2 : chain == 2 ? 4 : chain == 3 ? 4 : 8; }

// Deterministic "dice" for step probability and frozen region picks: same step, same answer,
// so a bounced loop equals what you heard.
inline float hash01 (unsigned a, unsigned b)
{
    unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (float) (h & 0xFFFFFFu) / 16777216.0f;
}
} // namespace engine
