// Effects: two send units (9 reverbs + 6 tempo delays), master crunch (8 types),
// state-variable filters and the soft clipper. Plain C++, no allocation in process().
#pragma once
#include <array>
#include <cmath>
#include <vector>

namespace engine
{
constexpr int numSendTypes = 15;
const char* sendTypeName (int t);
constexpr int numCrunchTypes = 8;
const char* crunchTypeName (int t);

// Topology-preserving state-variable filter (one channel).
struct Svf
{
    float g = 0, k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (float hz, float q, float sr);
    void reset() { ic1 = ic2 = 0; }
    inline void tick (float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

// RBJ shelving biquad (one channel, transposed direct form II).
struct Shelf
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (bool high, float hz, float db, float sr);
    void reset() { z1 = z2 = 0; }
    inline float tick (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

class SendFx
{
public:
    void prepare (double sr);
    void reset();
    void set (int type, float length01, float toneBipolar, double bpm);
    // in: send bus (stereo). out: wet signal added to outL/outR (times level is applied by caller)
    void process (const float* inL, const float* inR, float* outL, float* outR, int n);

private:
    void processReverb (const float* inL, const float* inR, float* outL, float* outR, int n);
    void processDelay (const float* inL, const float* inR, float* outL, float* outR, int n);
    double sr = 44100;
    int type = 0;
    float length = 0.5f, tone = 0.0f;
    double bpm = 120;

    // reverb (8-line feedback delay network)
    static constexpr int L = 8;
    std::array<std::vector<float>, L> lines;
    std::array<int, L> wpos {}, len {};
    std::array<float, L> fb {}, damp {}, lpState {};
    std::array<std::vector<float>, 8> ap;   // input diffusers: 4 per side
    std::array<int, 8> apPos {}, apLen {};
    std::vector<float> pre[2];
    int prePos = 0, preLen = 0;
    std::array<float, 24> springZ {};
    float gateEnv = 0, gateGain = 0; int gateHold = 0;
    float modPhase = 0;
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0;

    // delay
    std::vector<float> dl[2];
    int dpos = 0;
    float dlp[2] {}, dhp[2] {};
    float wowPhase = 0;
    float smoothTime[2] { 0, 0 };
};

class Crunch
{
public:
    void reset() { hold[0] = hold[1] = 0; phase = 0; dc[0] = dc[1] = dcx[0] = dcx[1] = 0; tapeLp[0] = tapeLp[1] = 0; }
    void process (float* l, float* r, int n, int type, float amount01, double sr);
private:
    float hold[2] {}, phase = 0, dc[2] {}, dcx[2] {}, tapeLp[2] {};
};

inline float softClip (float x)
{
    const float t = 0.75f, a = std::abs (x);
    if (a <= t) return x;
    const float y = t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
    return x < 0 ? -y : y;
}
} // namespace engine
