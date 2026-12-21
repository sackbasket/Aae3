#include "Fx.h"
#include <algorithm>

namespace engine
{
static const char* const sendNames[numSendTypes] = {
    "Room", "Studio", "Chamber", "Hall", "Plate", "Spring", "Gated", "Cave", "Wash",
    "Echo 1/4", "Ping Pong", "Dotted 1/8", "Triplet 1/8", "Tape Echo", "Slap"
};
const char* sendTypeName (int t) { return sendNames[std::clamp (t, 0, numSendTypes - 1)]; }

static const char* const crunchNames[numCrunchTypes] = { "Warm", "Tape", "Drive", "Fuzz", "Fold", "Crush", "Decimate", "Rectify" };
const char* crunchTypeName (int t) { return crunchNames[std::clamp (t, 0, numCrunchTypes - 1)]; }

static constexpr float pi = 3.14159265358979f;

void Svf::set (float hz, float q, float sr)
{
    hz = std::clamp (hz, 10.0f, sr * 0.49f);
    g = std::tan (pi * hz / sr);
    k = 1.0f / std::max (q, 0.1f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void Shelf::set (bool high, float hz, float db, float sr)
{
    const float A = std::pow (10.0f, db / 40.0f);
    const float w = 2 * pi * std::clamp (hz, 10.0f, sr * 0.45f) / sr;
    const float cw = std::cos (w), sw = std::sin (w);
    const float alpha = sw / 2 * std::sqrt (2.0f);   // S = 1
    const float sA = 2 * std::sqrt (A) * alpha;
    float B0, B1, B2, A0, A1, A2;
    if (high)
    {
        B0 = A * ((A + 1) + (A - 1) * cw + sA); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sA);
        A0 = (A + 1) - (A - 1) * cw + sA; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sA;
    }
    else
    {
        B0 = A * ((A + 1) - (A - 1) * cw + sA); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sA);
        A0 = (A + 1) + (A - 1) * cw + sA; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sA;
    }
    b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
}

// ============================================================================
struct RevType { float size, rtMin, rtMax, preMs, dampHz, diffusion, mod; };
static const RevType revTypes[9] = {
    { 0.32f, 0.2f, 1.2f, 2.0f,  7000, 0.55f, 0.1f },   // Room
    { 0.48f, 0.3f, 1.8f, 6.0f,  9000, 0.6f,  0.1f },   // Studio
    { 0.70f, 0.5f, 2.6f, 10.0f, 6500, 0.65f, 0.2f },   // Chamber
    { 1.00f, 1.0f, 5.0f, 18.0f, 6000, 0.7f,  0.4f },   // Hall
    { 0.62f, 0.6f, 4.0f, 4.0f, 12000, 0.75f, 0.3f },   // Plate
    { 0.42f, 0.5f, 3.0f, 0.0f,  5000, 0.5f,  0.2f },   // Spring
    { 0.85f, 1.6f, 1.6f, 0.0f,  9000, 0.7f,  0.1f },   // Gated
    { 1.60f, 2.0f, 9.0f, 30.0f, 3500, 0.7f,  0.5f },   // Cave
    { 2.00f, 4.0f, 14.0f, 40.0f, 9000, 0.75f, 0.8f },  // Wash
};
static const float baseMs[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
static const float apMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };

void SendFx::prepare (double s)
{
    sr = s;
    for (int i = 0; i < L; ++i) lines[(size_t) i].assign ((size_t) (sr * 0.32) + 8, 0.0f);   // up to 2.0 x 73 ms + mod
    for (int i = 0; i < 8; ++i) { apLen[(size_t) i] = std::max (1, (int) (apMs[i % 4] * 1.0f * (i < 4 ? 1.0f : 1.13f) * sr / 1000.0)); ap[(size_t) i].assign ((size_t) apLen[(size_t) i], 0.0f); }
    for (auto& p : pre) p.assign ((size_t) (sr * 0.06) + 2, 0.0f);
    for (auto& d : dl) d.assign ((size_t) (sr * 4.0) + 8, 0.0f);
    reset();
}

void SendFx::reset()
{
    for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
    for (auto& a : ap) std::fill (a.begin(), a.end(), 0.0f);
    for (auto& p : pre) std::fill (p.begin(), p.end(), 0.0f);
    for (auto& d : dl) std::fill (d.begin(), d.end(), 0.0f);
    lpState.fill (0); springZ.fill (0); wpos.fill (0); apPos.fill (0);
    gateEnv = gateGain = 0; gateHold = 0; dpos = 0; prePos = 0;
    dlp[0] = dlp[1] = dhp[0] = dhp[1] = 0;
    dcL = dcR = dcxL = dcxR = 0;
    smoothTime[0] = smoothTime[1] = 0;
}

void SendFx::set (int t, float len01, float toneBi, double b)
{
    if (t != type) { type = std::clamp (t, 0, numSendTypes - 1); reset(); }
    length = std::clamp (len01, 0.0f, 1.0f);
    tone = std::clamp (toneBi, -1.0f, 1.0f);
    bpm = b > 20 ? b : 120;
    if (type < 9)
    {
        const auto& rt = revTypes[type];
        const float rt60 = rt.rtMin * std::pow (rt.rtMax / rt.rtMin, length);
        for (int i = 0; i < L; ++i)
        {
            len[(size_t) i] = std::min ((int) lines[(size_t) i].size() - 4, std::max (8, (int) (baseMs[i] * rt.size * sr / 1000.0)));
            fb[(size_t) i] = std::pow (10.0f, -3.0f * (float) len[(size_t) i] / (rt60 * (float) sr));
        }
        const float dampHz = rt.dampHz * std::pow (2.0f, tone * 2.0f);
        const float c = std::exp (-2 * pi * std::min (dampHz, (float) sr * 0.45f) / (float) sr);
        damp.fill (c);
        preLen = std::clamp ((int) (rt.preMs * sr / 1000.0), 1, (int) pre[0].size() - 1);
    }
}

void SendFx::process (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    if (type < 9) processReverb (inL, inR, outL, outR, n);
    else processDelay (inL, inR, outL, outR, n);
}

void SendFx::processReverb (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    const auto& rt = revTypes[type];
    const float g = rt.diffusion;
    const float modDepth = rt.mod * (float) sr * 0.0004f;
    const float modInc = 2 * pi * 0.37f / (float) sr;
    const int gateLen = (int) ((0.08 + 0.5 * length) * sr);
    for (int i = 0; i < n; ++i)
    {
        float xl = inL[i], xr = inR[i];
        // pre-delay
        pre[0][(size_t) prePos] = xl; pre[1][(size_t) prePos] = xr;
        int rp = prePos - preLen; if (rp < 0) rp += (int) pre[0].size();
        xl = pre[0][(size_t) rp]; xr = pre[1][(size_t) rp];
        if (++prePos >= (int) pre[0].size()) prePos = 0;

        if (type == 5)   // spring: dispersive allpass chain for the "boing"
        {
            for (int k = 0; k < 12; ++k)
            {
                const float a = 0.62f;
                const float yl = -a * xl + springZ[(size_t) k]; springZ[(size_t) k] = xl + a * yl; xl = yl;
                const float yr = -a * xr + springZ[(size_t) (k + 12)]; springZ[(size_t) (k + 12)] = xr + a * yr; xr = yr;
            }
        }
        // input diffusion
        for (int k = 0; k < 4; ++k)
        {
            auto& bl = ap[(size_t) k]; auto& br = ap[(size_t) (k + 4)];
            int& pl = apPos[(size_t) k]; int& pr = apPos[(size_t) (k + 4)];
            const float dl0 = bl[(size_t) pl], dr0 = br[(size_t) pr];
            const float vl = xl + g * dl0, vr = xr + g * dr0;
            bl[(size_t) pl] = vl; br[(size_t) pr] = vr;
            xl = dl0 - g * vl; xr = dr0 - g * vr;
            if (++pl >= apLen[(size_t) k]) pl = 0;
            if (++pr >= apLen[(size_t) (k + 4)]) pr = 0;
        }
        // read lines (two of them modulated)
        float o[L];
        modPhase += modInc; if (modPhase > 2 * pi) modPhase -= 2 * pi;
        for (int k = 0; k < L; ++k)
        {
            const auto& line = lines[(size_t) k];
            const int sz = (int) line.size();
            float d = (float) len[(size_t) k];
            if (k == 1) d += modDepth * std::sin (modPhase);
            if (k == 6) d += modDepth * std::cos (modPhase * 1.3f);
            float rpos = (float) wpos[(size_t) k] - d;
            while (rpos < 0) rpos += (float) sz;
            const int i0 = (int) rpos; const float fr = rpos - (float) i0;
            const float a = line[(size_t) i0], b = line[(size_t) ((i0 + 1) % sz)];
            float v = a + (b - a) * fr;
            lpState[(size_t) k] = v * (1 - damp[(size_t) k]) + lpState[(size_t) k] * damp[(size_t) k];
            o[k] = lpState[(size_t) k] * fb[(size_t) k];
        }
        // Hadamard 8 mixing
        float h[L];
        for (int k = 0; k < L; ++k) h[k] = o[k];
        for (int step = 1; step < L; step <<= 1)
            for (int a = 0; a < L; a += step * 2)
                for (int b = a; b < a + step; ++b) { const float u = h[b], v = h[b + step]; h[b] = u + v; h[b + step] = u - v; }
        const float norm = 0.35355339f;
        for (int k = 0; k < L; ++k)
        {
            auto& line = lines[(size_t) k];
            line[(size_t) wpos[(size_t) k]] = h[k] * norm + (k < 4 ? xl : xr) * ((k & 1) ? -0.5f : 0.5f);
            if (++wpos[(size_t) k] >= (int) line.size()) wpos[(size_t) k] = 0;
        }
        float yl = (o[0] - o[2] + o[4] - o[6]) * 0.6f + (o[1] * 0.3f);
        float yr = (o[1] - o[3] + o[5] - o[7]) * 0.6f + (o[0] * 0.3f);

        if (type == 6)   // gated
        {
            const float inLev = std::abs (inL[i]) + std::abs (inR[i]);
            if (inLev > 0.02f) gateHold = gateLen;
            const float target = gateHold > 0 ? 1.0f : 0.0f;
            if (gateHold > 0) --gateHold;
            const float coef = target > gateGain ? 0.02f : 0.004f;
            gateGain += (target - gateGain) * coef;
            yl *= gateGain * 1.6f; yr *= gateGain * 1.6f;
        }
        if (type == 5) { yl *= 1.4f; yr *= 1.4f; }
        // DC block
        const float ol = yl - dcxL + 0.995f * dcL; dcxL = yl; dcL = ol;
        const float orr = yr - dcxR + 0.995f * dcR; dcxR = yr; dcR = orr;
        outL[i] += ol; outR[i] += orr;
    }
}

void SendFx::processDelay (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    const double beat = 60.0 / bpm;
    double tL = beat, tR = beat;
    float feedback = 0.85f * length;
    bool ping = false, tape = false;
    switch (type)
    {
        case 9:  tL = beat; tR = beat * 1.0; break;                         // Echo 1/4 (slightly offset R for width)
        case 10: tL = tR = beat * 0.5; ping = true; break;                 // Ping pong 1/8
        case 11: tL = tR = beat * 0.75; break;                             // dotted 1/8
        case 12: tL = tR = beat / 3.0; break;                              // triplet 1/8
        case 13: tL = beat; tR = beat * 1.01; tape = true; break;          // tape echo
        default: tL = 0.04 + 0.12 * length; tR = tL * 1.07; feedback = 0.15f; break;   // slap
    }
    if (type == 9) tR = beat * 1.004;
    const int maxD = (int) dl[0].size() - 4;
    const float targetL = (float) std::min ((double) maxD, tL * sr), targetR = (float) std::min ((double) maxD, tR * sr);
    if (smoothTime[0] <= 0) { smoothTime[0] = targetL; smoothTime[1] = targetR; }
    const float lpC = std::exp (-2 * pi * (tape ? 3500.0f : 7000.0f) * std::pow (2.0f, tone * 1.5f) / (float) sr);
    const float hpC = std::exp (-2 * pi * (tone > 0 ? 80.0f + tone * 400.0f : 60.0f) / (float) sr);
    const int sz = (int) dl[0].size();
    for (int i = 0; i < n; ++i)
    {
        smoothTime[0] += (targetL - smoothTime[0]) * 0.0005f;
        smoothTime[1] += (targetR - smoothTime[1]) * 0.0005f;
        float mod = 0;
        if (tape) { wowPhase += 2 * pi * 0.8f / (float) sr; if (wowPhase > 2 * pi) wowPhase -= 2 * pi; mod = std::sin (wowPhase) * (float) sr * 0.0012f; }
        float wet[2];
        for (int c = 0; c < 2; ++c)
        {
            float rp = (float) dpos - (smoothTime[c] + mod);
            while (rp < 0) rp += (float) sz;
            const int i0 = (int) rp; const float fr = rp - (float) i0;
            const float a = dl[c][(size_t) i0], b = dl[c][(size_t) ((i0 + 1) % sz)];
            wet[c] = a + (b - a) * fr;
        }
        float fbS[2];
        for (int c = 0; c < 2; ++c)
        {
            dlp[c] = wet[c] * (1 - lpC) + dlp[c] * lpC;
            dhp[c] = dlp[c] * (1 - hpC) + dhp[c] * hpC;
            fbS[c] = (dlp[c] - dhp[c]) * feedback;
            if (tape) fbS[c] = std::tanh (fbS[c] * 1.3f) / 1.1f;
        }
        const float xl = inL[i], xr = inR[i];
        if (ping)
        {
            dl[0][(size_t) dpos] = (xl + xr) * 0.7f + fbS[1];
            dl[1][(size_t) dpos] = fbS[0];
        }
        else
        {
            dl[0][(size_t) dpos] = xl + fbS[0];
            dl[1][(size_t) dpos] = xr + fbS[1];
        }
        if (++dpos >= sz) dpos = 0;
        outL[i] += dlp[0] - dhp[0];
        outR[i] += dlp[1] - dhp[1];
    }
}

// ============================================================================
void Crunch::process (float* l, float* r, int n, int type, float amt, double sr)
{
    if (amt <= 0.0005f) return;
    float* ch[2] = { l, r };
    const float k = 1.0f + amt * amt * 30.0f;
    switch (type)
    {
        case 0: // Warm: asymmetric tube-style curve (softer on the negative side -> even harmonics)
        {
            const float np = std::tanh (k), nn = std::tanh (0.6f * k);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    const float y = x >= 0 ? std::tanh (k * x) / np : 0.85f * std::tanh (0.6f * k * x) / nn;
                    const float o = y - dcx[c] + 0.995f * dc[c]; dcx[c] = y; dc[c] = o;
                    ch[c][i] = o;
                }
            break;
        }
        case 1: // Tape: soft saturation + gentle top roll-off
        {
            const float cLp = std::exp (-2 * pi * (16000.0f - amt * 9000.0f) / (float) sr);
            const float norm = k / (1 + k);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = k * ch[c][i];
                    float y = x / (1 + std::abs (x)) / norm;
                    tapeLp[c] = y * (1 - cLp) + tapeLp[c] * cLp;
                    ch[c][i] = tapeLp[c];
                }
            break;
        }
        case 2: // Drive
        {
            const float norm = std::tanh (k);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch[c][i] = std::tanh (k * ch[c][i]) / norm;
            break;
        }
        case 3: // Fuzz
        {
            const float kk = k * 3.0f, norm = 1 - std::exp (-kk);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i] + 0.05f * amt;
                    float y = (x >= 0 ? 1 - std::exp (-kk * x) : -(1 - std::exp (kk * x))) / norm;
                    y = std::clamp (y, -0.9f, 0.9f) / 0.9f;
                    const float o = y - dcx[c] + 0.995f * dc[c]; dcx[c] = y; dc[c] = o;
                    ch[c][i] = o;
                }
            break;
        }
        case 4: // Fold
        {
            const float kk = 1.0f + amt * 5.0f;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch[c][i] = std::sin (kk * ch[c][i] * pi * 0.5f);
            break;
        }
        case 5: // Crush: bit depth 16 -> 3
        {
            const float bits = 16.0f - amt * 13.0f, q = std::pow (2.0f, bits - 1);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch[c][i] = std::round (ch[c][i] * q) / q;
            break;
        }
        case 6: // Decimate: sample-and-hold down to ~1.5 kHz
        {
            const float target = (float) sr * std::pow (1500.0f / (float) sr, amt);
            const float inc = target / (float) sr;
            for (int i = 0; i < n; ++i)
            {
                phase += inc;
                if (phase >= 1.0f) { phase -= 1.0f; hold[0] = l[i]; hold[1] = r[i]; }
                l[i] = hold[0]; r[i] = hold[1];
            }
            break;
        }
        default: // Rectify: blend towards full-wave rectified (octave-up grit)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    const float y = x * (1 - amt) + amt * (std::abs (x) * 1.6f);
                    const float o = y - dcx[c] + 0.995f * dc[c]; dcx[c] = y; dc[c] = o;
                    ch[c][i] = o;
                }
            break;
        }
    }
}
} // namespace engine
