#include "Engine.h"
#include <algorithm>
#include <climits>

namespace engine
{
static inline float dbToGain (float db) { return db <= -59.9f ? 0.0f : std::pow (10.0f, db / 20.0f); }

Engine::Engine()
{
    for (auto& l : slotLevel) l.store (0.0f);
    for (auto& h : hitCounter) h.store (0);
    // closed + open hat choke each other by default
    slot[3].group = 1; slot[4].group = 1;
}

void Engine::prepare (double s, int mb)
{
    sr = s; maxBlock = std::max (mb, 16);
    slotBuf.setSize (2 * numSlots, maxBlock);
    sendBuf.setSize (4, maxBlock);
    fxOut.setSize (4, maxBlock);
    for (int i = 0; i < numSlots; ++i)
        for (int c = 0; c < 2; ++c) { haasBuf[i][c].assign ((size_t) (sr * 0.03) + 4, 0.0f); cutF[i][c].reset(); lowS[i][c].reset(); highS[i][c].reset(); }
    for (auto& f : sends) f.prepare (sr);
    crunch.reset();
    for (auto& a : hp) for (auto& f : a) f.reset();
    for (auto& a : lp) for (auto& f : a) f.reset();
    allNotesOff();
}

void Engine::setRegion (int s, std::shared_ptr<const Region> r)
{
    if (s >= 0 && s < numSlots) std::atomic_store (&regions[s], std::move (r));
}

void Engine::setSlotSample (int s, std::shared_ptr<const SampleData> d)
{
    if (s >= 0 && s < numSlots) std::atomic_store (&samples[s], std::move (d));
}

std::shared_ptr<const SampleData> Engine::getSlotSample (int s) const
{
    return (s >= 0 && s < numSlots) ? std::atomic_load (&samples[s]) : nullptr;
}

void Engine::allNotesOff()
{
    for (auto& v : voices) { v.active = false; v.data.reset(); }
}

void Engine::stopSlotVoices (int s, bool)
{
    for (auto& v : voices)
        if (v.active && v.slot == s && v.stopCount < 0) v.stopCount = 96;
}

std::shared_ptr<const SampleData> Engine::pickSample (int s, int key)
{
    auto reg = std::atomic_load (&regions[s]);
    if (reg != nullptr && ! reg->items.empty())
    {
        const int n = (int) reg->items.size();
        int i = 0;
        switch (reg->mode)
        {
            case 1: i = regionCursor[s]++ % n; break;                                   // cycle
            case 2: { const float r = hash01 ((unsigned) ++regionCounter, (unsigned) s); i = std::min (n - 1, (int) (r * r * (float) n)); break; }   // near the centre
            case 3: i = key >= 0 ? (int) (hash01 ((unsigned) key, (unsigned) s * 31u + 5u) * (float) n) % n : 0; break;   // frozen
            default: i = (int) (hash01 ((unsigned) ++regionCounter, (unsigned) s + 99u) * (float) n) % n; break;           // random
        }
        return reg->items[(size_t) i];
    }
    return std::atomic_load (&samples[s]);
}

void Engine::trigger (int s, float vel, float accDb, int key)
{
    auto data = pickSample (s, key);
    if (data == nullptr || data->audio.getNumSamples() < 4) return;
    const auto& p = slot[s];
    if (p.mono) stopSlotVoices (s, false);
    if (p.group > 0)
        for (int o = 0; o < numSlots; ++o)
            if (o != s && slot[o].group == p.group) stopSlotVoices (o, false);

    Voice* v = nullptr;
    for (auto& c : voices) if (! c.active) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices) if (c.order < v->order) v = &c;
    }
    const int frames = data->audio.getNumSamples();
    int st = (int) (std::min (p.start, p.end) * (float) frames);
    int en = (int) (std::max (p.start, p.end) * (float) frames);
    en = std::min (frames, std::max (en, st + 16));
    st = std::min (st, en - 16); st = std::max (0, st);
    const int region = en - st;
    const int off = std::min (region / 2, (int) (p.velStart * (1.0f - vel) * 0.04f * (float) data->sampleRate));
    const double ratio = std::pow (2.0, (p.pitch + global.kitPitch) / 12.0) * data->sampleRate / sr;
    const double sp = std::pow (2.0, p.spread / 2400.0);

    v->active = true;
    v->slot = s;
    v->data = data;
    v->rStart = st; v->rEnd = en;
    v->reverse = p.reverse;
    v->posL = v->posR = p.reverse ? (double) (en - 1 - off) : (double) (st + off);
    v->incL = ratio / sp; v->incR = ratio * sp;
    const float velGain = 1.0f - p.velSens + p.velSens * std::pow (std::clamp (vel, 0.0f, 1.0f), 1.5f);
    v->gain = velGain * std::pow (10.0f, accDb / 20.0f);
    v->transient = p.transient;
    v->holdSamples = p.hold >= 0.999f ? INT_MAX : (int) (p.hold * (float) region / (float) ratio);
    v->envDecay = 1.0f;
    v->decayCoef = std::exp (std::log (0.001f) / (std::max (p.decayMs, 1.0f) * 0.001f * (float) sr));
    v->fadeInS = (int) (p.fadeIn * (float) region);
    v->fadeOutS = (int) (p.fadeOut * (float) region);
    v->age = 0;
    v->stopCount = -1;
    v->stereo = p.stereo;
    v->phase = p.phase;
    v->order = ++voiceOrder;
    hitCounter[s].fetch_add (1);
}

static inline float hermite (const float* d, int frames, double pos)
{
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    auto at = [&] (int k) { return d[std::clamp (k, 0, frames - 1)]; };
    const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

void Engine::renderVoices (int from, int to)
{
    if (to <= from) return;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const auto& a = v.data->audio;
        const int frames = a.getNumSamples();
        const float* c0 = a.getReadPointer (0);
        const float* c1 = a.getNumChannels() > 1 ? a.getReadPointer (1) : c0;
        float* oL = slotBuf.getWritePointer (2 * v.slot);
        float* oR = slotBuf.getWritePointer (2 * v.slot + 1);
        const float trDecay = (float) (1.0 / (0.006 * sr));
        for (int i = from; i < to; ++i)
        {
            const double inRegionL = v.reverse ? (double) v.rEnd - 1 - v.posL : v.posL - v.rStart;
            const double inRegionR = v.reverse ? (double) v.rEnd - 1 - v.posR : v.posR - v.rStart;
            const int region = v.rEnd - v.rStart;
            if (inRegionL >= region - 1 && inRegionR >= region - 1) { v.active = false; break; }

            float g = v.gain;
            if (v.transient > 0) g *= 1.0f + v.transient * 2.0f * std::exp (-(float) v.age * trDecay);
            else if (v.transient < 0) g *= std::min (1.0f, (float) v.age / (-v.transient * 0.04f * (float) sr + 1.0f));
            if (v.age > v.holdSamples)
            {
                v.envDecay *= v.decayCoef;
                if (v.envDecay < 1.0e-4f) { v.active = false; break; }
            }
            g *= v.envDecay;
            const double ip = std::min (inRegionL, inRegionR);
            if (v.fadeInS > 0 && ip < v.fadeInS) g *= (float) (ip / v.fadeInS);
            const double rem = region - ip;
            if (v.fadeOutS > 0 && rem < v.fadeOutS) g *= (float) std::max (0.0, rem / v.fadeOutS);
            if (v.stopCount >= 0)
            {
                g *= (float) v.stopCount / 96.0f;
                if (--v.stopCount < 0) { v.active = false; break; }
            }
            float l, r;
            if (inRegionL < region - 1) l = hermite (c0, frames, v.posL); else l = 0;
            if (inRegionR < region - 1) r = hermite (c1, frames, v.posR); else r = 0;
            if (c1 == c0 && v.incL == v.incR) r = l;
            switch (v.stereo)
            {
                case 1: { const float m = 0.5f * (l + r); l = r = m; break; }
                case 2: { const float m = hermite (c0, frames, v.posL); l = r = (inRegionL < region - 1 ? m : 0.0f); break; }
                case 3: { const float m = hermite (c1, frames, v.posR); l = r = (inRegionR < region - 1 ? m : 0.0f); break; }
                default: break;
            }
            if (v.phase) g = -g;
            oL[i] += l * g; oR[i] += r * g;
            if (v.reverse) { v.posL -= v.incL; v.posR -= v.incR; }
            else { v.posL += v.incL; v.posR += v.incR; }
            ++v.age;
        }
        if (! v.active) v.data.reset();
    }
}

void Engine::collectSequencerEvents (const Transport& t, int n)
{
    numSeqEvents = 0;
    const double bpm = t.bpm > 1 ? t.bpm : 120.0;
    const double samplesPerStep = sr * 60.0 / bpm / 4.0;
    double pos16;
    bool running = false;
    if (t.hostPlaying) { pos16 = t.ppq * 4.0; running = true; internalWas = false; }
    else if (global.play)
    {
        if (! internalWas) internalPos = 0.0;
        internalWas = true;
        pos16 = internalPos;
        internalPos += n / samplesPerStep;
        running = true;
    }
    else { internalWas = false; pos16 = 0; }

    if (! running) { playPos.store (-1.0f); wasRunning = false; return; }
    wasRunning = true;
    const int chainLen = chainBars (global.chain);
    const double cyc = 16.0 * chainLen;
    double pp = std::fmod (pos16, cyc); if (pp < 0) pp += cyc;
    playPos.store ((float) pp);
    playPattern.store (patternForBar ((long long) std::floor (pos16 / 16.0), global.chain, global.pattern));

    const double start = pos16, end = pos16 + n / samplesPerStep;
    const auto& gl = grooves();
    const long long s0 = (long long) std::floor (start) - 3, s1 = (long long) std::ceil (end) + 2;
    for (int lane = 0; lane < numSlots; ++lane)
    {
        const auto& ls = seq.lane[(size_t) lane];
        const int gt = std::clamp (ls.individualGroove ? ls.grooveType : global.groove, 0, (int) gl.size() - 1);
        const float ga = ls.individualGroove ? ls.grooveAmount : global.grooveAmount;
        const int len = std::clamp (ls.length, 1, numSteps);
        for (long long s = s0; s <= s1; ++s)
        {
            const long long bar = (long long) std::floor ((double) s / 16.0);
            const int gs = (int) (s - bar * 16);                       // position in the bar (groove, accents)
            const int st = len >= numSteps ? gs : (int) (((s % len) + len) % len);   // position in the lane
            const int pidx = patternForBar (bar, global.chain, global.pattern);
            const auto& step = seq.pat[(size_t) pidx][(size_t) lane][(size_t) st];
            if (step.vel <= 0.0f) continue;
            if (step.prob < 0.999f && hash01 ((unsigned) lane * 7919u + (unsigned) (s & 0xffffff), 17u) >= step.prob) continue;
            const double t0 = (double) s + ls.nudge + ga * gl[(size_t) gt].timing[gs];
            const float vel = std::clamp (step.vel * (1.0f + ga * (gl[(size_t) gt].vel[gs] - 1.0f)), 0.0f, 1.0f);
            const float acc = ls.accent ? accentDb (global.accent, gs) : 0.0f;
            const int hits = step.roll >= 2 ? step.roll : 1;
            for (int h = 0; h < hits; ++h)
            {
                const double tt = t0 + (double) h / hits;
                if (tt >= start && tt < end && numSeqEvents < 512)
                {
                    const int off = std::clamp ((int) ((tt - start) * samplesPerStep), 0, n - 1);
                    seqEvents[numSeqEvents++] = { off, lane, vel, acc, (int) ((s * 4 + h) & 0x7fffffff) };
                }
            }
        }
    }
}

void Engine::process (const Transport& t, const NoteEvent* ext, int numExt,
                      float* mainL, float* mainR, float* const* auxL, float* const* auxR, int n)
{
    if (n <= 0) return;
    if (n > maxBlock)   // host sent a bigger block than announced: split
    {
        int done = 0;
        Transport tt = t;
        const double ppqPerSample = (t.bpm > 1 ? t.bpm : 120.0) / 60.0 / sr;
        while (done < n)
        {
            const int m = std::min (maxBlock, n - done);
            std::vector<NoteEvent> sub;   // rare path
            for (int i = 0; i < numExt; ++i) if (ext[i].offset >= done && ext[i].offset < done + m) sub.push_back ({ ext[i].offset - done, ext[i].slot, ext[i].vel });
            float* al[numSlots]; float* ar[numSlots];
            for (int s = 0; s < numSlots; ++s) { al[s] = auxL && auxL[s] ? auxL[s] + done : nullptr; ar[s] = auxR && auxR[s] ? auxR[s] + done : nullptr; }
            process (tt, sub.data(), (int) sub.size(), mainL + done, mainR + done, al, ar, m);
            tt.ppq += m * ppqPerSample;
            done += m;
        }
        return;
    }

    collectSequencerEvents (t, n);
    // merge events
    struct Ev { int off; int slot; float vel; float acc; int key; };
    Ev evs[640]; int ne = 0;
    for (int i = 0; i < numSeqEvents && ne < 640; ++i) evs[ne++] = { seqEvents[i].offset, seqEvents[i].slot, seqEvents[i].vel, seqEvents[i].accDb, seqEvents[i].key };
    for (int i = 0; i < numExt && ne < 640; ++i) evs[ne++] = { std::clamp (ext[i].offset, 0, n - 1), ext[i].slot, ext[i].vel, 0.0f, -1 };
    std::stable_sort (evs, evs + ne, [] (const Ev& a, const Ev& b) { return a.off < b.off; });

    slotBuf.clear (0, n);
    int pos = 0;
    for (int i = 0; i < ne; ++i)
    {
        renderVoices (pos, evs[i].off);
        pos = std::max (pos, evs[i].off);
        if (evs[i].slot >= 0 && evs[i].slot < numSlots) trigger (evs[i].slot, evs[i].vel, evs[i].acc, evs[i].key);
    }
    renderVoices (pos, n);

    // ---- slots -> main / aux / sends ----
    sendBuf.clear (0, n);
    bool anySolo = false;
    for (auto& p : slot) anySolo |= p.solo;
    for (int i = 0; i < n; ++i) { mainL[i] = 0; mainR[i] = 0; }
    const float kitTarget = dbToGain (global.kitDb);
    for (int s = 0; s < numSlots; ++s)
    {
        const auto& p = slot[s];
        float* L = slotBuf.getWritePointer (2 * s);
        float* R = slotBuf.getWritePointer (2 * s + 1);
        if (std::abs (p.tone) > 0.001f)
            for (int c = 0; c < 2; ++c)
            {
                lowS[s][c].set (false, 250.0f, -p.tone * 9.0f, (float) sr);
                highS[s][c].set (true, 3500.0f, p.tone * 9.0f, (float) sr);
                float* x = c == 0 ? L : R;
                for (int i = 0; i < n; ++i) x[i] = highS[s][c].tick (lowS[s][c].tick (x[i]));
            }
        if (std::abs (p.cut) > 0.001f)
        {
            const bool isLp = p.cut < 0;
            const float hz = isLp ? std::max (100.0f, 20000.0f * std::pow (0.005f, -p.cut)) : std::min (8000.0f, 20.0f * std::pow (400.0f, p.cut));
            for (int c = 0; c < 2; ++c)
            {
                cutF[s][c].set (hz, 0.8f, (float) sr);
                float* x = c == 0 ? L : R;
                float lo, bp, hi;
                for (int i = 0; i < n; ++i) { cutF[s][c].tick (x[i], lo, bp, hi); x[i] = isLp ? lo : hi; }
            }
        }
        // Haas widening: delay one side by up to 20 ms
        {
            const int sz = (int) haasBuf[s][0].size();
            const int d = std::min (sz - 2, (int) (std::abs (p.haas) * 0.02f * (float) sr));
            const int delayed = p.haas > 0 ? 0 : 1;
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c) haasBuf[s][c][(size_t) haasPos[s]] = (c == 0 ? L : R)[i];
                if (d > 0)
                {
                    int rp = haasPos[s] - d; if (rp < 0) rp += sz;
                    (delayed == 0 ? L : R)[i] = haasBuf[s][delayed][(size_t) rp];
                }
                if (++haasPos[s] >= sz) haasPos[s] = 0;
            }
        }
        const float gl = std::min (1.0f, 1.0f - p.pan), gr = std::min (1.0f, 1.0f + p.pan);
        const bool audible = ! p.mute && (! anySolo || p.solo);
        const float target = audible ? dbToGain (p.volDb) : 0.0f;
        float g = slotGainSm[s];
        const float inc = (target - g) / (float) n;
        const bool toAux = p.output == 1 && auxL != nullptr && auxL[s] != nullptr && auxR[s] != nullptr;
        float* dL = toAux ? auxL[s] : mainL;
        float* dR = toAux ? auxR[s] : mainR;
        float* sa0 = sendBuf.getWritePointer (0); float* sa1 = sendBuf.getWritePointer (1);
        float* sb0 = sendBuf.getWritePointer (2); float* sb1 = sendBuf.getWritePointer (3);
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            g += inc;
            const float l = L[i] * g * gl, r = R[i] * g * gr;
            if (toAux) { dL[i] = l * kitTarget; dR[i] = r * kitTarget; }
            else { dL[i] += l; dR[i] += r; }
            sa0[i] += l * p.sendA; sa1[i] += r * p.sendA;
            sb0[i] += l * p.sendB; sb1[i] += r * p.sendB;
            pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
        }
        slotGainSm[s] = target;
        slotLevel[s].store (std::max (pk, slotLevel[s].load() * 0.8f));
    }
    // clear aux outputs of slots that are not routed there
    if (auxL != nullptr)
        for (int s = 0; s < numSlots; ++s)
            if (auxL[s] != nullptr && auxR[s] != nullptr && slot[s].output != 1)
                for (int i = 0; i < n; ++i) { auxL[s][i] = 0; auxR[s][i] = 0; }

    // ---- send effects ----
    const double bpm = t.bpm > 1 ? t.bpm : 120.0;
    for (int f = 0; f < 2; ++f)
    {
        sends[f].set (global.fxType[f], global.fxLength[f], global.fxTone[f], bpm);
        fxOut.clear (0, n);
        sends[f].process (sendBuf.getReadPointer (2 * f), sendBuf.getReadPointer (2 * f + 1), fxOut.getWritePointer (0), fxOut.getWritePointer (1), n);
        const float lev = global.fxLevel[f] * global.fxLevel[f] * 2.0f;
        const float* wl = fxOut.getReadPointer (0); const float* wr = fxOut.getReadPointer (1);
        for (int i = 0; i < n; ++i) { mainL[i] += wl[i] * lev; mainR[i] += wr[i] * lev; }
    }

    // ---- kit level + master chain ----
    {
        const float inc = (kitTarget - kitSm) / (float) n;
        for (int i = 0; i < n; ++i) { kitSm += inc; mainL[i] *= kitSm; mainR[i] *= kitSm; }
        kitSm = kitTarget;
    }
    crunch.process (mainL, mainR, n, global.crunchType, global.crunch, sr);
    const int stages = global.steep ? 2 : 1;
    if (global.hpHz > 20.5f)
        for (int st = 0; st < stages; ++st)
            for (int c = 0; c < 2; ++c)
            {
                hp[st][c].set (global.hpHz, 0.707f, (float) sr);
                float* x = c == 0 ? mainL : mainR; float lo, bp, hi;
                for (int i = 0; i < n; ++i) { hp[st][c].tick (x[i], lo, bp, hi); x[i] = hi; }
            }
    if (global.lpHz < 19900.0f)
        for (int st = 0; st < stages; ++st)
            for (int c = 0; c < 2; ++c)
            {
                lp[st][c].set (global.lpHz, 0.707f, (float) sr);
                float* x = c == 0 ? mainL : mainR; float lo, bp, hi;
                for (int i = 0; i < n; ++i) { lp[st][c].tick (x[i], lo, bp, hi); x[i] = lo; }
            }
    const float mTarget = dbToGain (global.masterDb);
    const float minc = (mTarget - masterSm) / (float) n;
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        masterSm += minc;
        float l = mainL[i] * masterSm, r = mainR[i] * masterSm;
        if (global.clip) { l = softClip (l); r = softClip (r); }
        mainL[i] = l; mainR[i] = r;
        pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
    }
    masterSm = mTarget;
    outPeak.store (std::max (pk, outPeak.load() * 0.85f));
}

void Engine::renderBars (int bars, double bpm, juce::AudioBuffer<float>& out, double rate)
{
    prepare (rate, 512);
    const int total = (int) std::ceil (bars * 4.0 * 60.0 / bpm * rate);
    out.setSize (2, total);
    out.clear();
    Transport t; t.hostPlaying = true; t.bpm = bpm;
    for (int pos = 0; pos < total; pos += 512)
    {
        const int m = std::min (512, total - pos);
        t.ppq = pos / rate * bpm / 60.0;
        process (t, nullptr, 0, out.getWritePointer (0) + pos, out.getWritePointer (1) + pos, nullptr, nullptr, m);
    }
}
} // namespace engine
