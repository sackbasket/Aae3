// Offline checks for the Aae3 engine and sample library (no DAW needed).
#include "../Source/dsp/Engine.h"
#include "../Source/dsp/Library.h"
#include "../Source/dsp/Tools.h"
#include <chrono>
#include <juce_events/juce_events.h>
#include <cstdio>

using namespace engine;
static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } else { std::printf ("ok:   " __VA_ARGS__); std::printf ("\n"); } } while (0)

static std::shared_ptr<SampleData> click (double sr = 44100, int len = 2000)
{
    auto d = std::make_shared<SampleData>();
    d->sampleRate = sr;
    d->audio.setSize (1, len);
    d->audio.clear();
    for (int i = 0; i < 40; ++i) d->audio.setSample (0, i, 0.8f * (1.0f - i / 40.0f));
    return d;
}

static int firstOnset (const juce::AudioBuffer<float>& b, int from = 0)
{
    for (int i = from; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 0.05f) return i;
    return -1;
}

static std::vector<int> onsets (const juce::AudioBuffer<float>& b)
{
    std::vector<int> r;
    int quiet = 1000;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const bool loud = std::abs (b.getSample (0, i)) > 0.05f;
        if (loud && quiet > 30) r.push_back (i);
        quiet = loud ? 0 : quiet + 1;
    }
    return r;
}

static bool finiteAndBounded (const juce::AudioBuffer<float>& b, float lim)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v) || std::abs (v) > lim) return false;
        }
    return true;
}

int main()
{
    juce::MessageManager::getInstance();
    Library::setResourcesOverride (juce::File (AAE3_RESOURCES));
    Library lib;

    // ---- library ----
    CHECK (lib.size() >= 300, "library loaded %d samples", lib.size());
    int withFeat = 0; for (int i = 0; i < lib.size(); ++i) if ((int) lib.info (i).z.size() == analysis::numFeatures) ++withFeat;
    CHECK (withFeat == lib.size(), "all samples have features (%d)", withFeat);
    {
        int kicks = 0, total = 0, anchor = -1;
        for (int i = 0; i < lib.size(); ++i) if (lib.info (i).type == kKick) { anchor = i; break; }
        auto sim = lib.similar (anchor, Filter(), 15);
        for (size_t k = 1; k < sim.size(); ++k) { ++total; if (lib.info (sim[k]).type == kKick) ++kicks; }
        CHECK (kicks >= 10, "similar to a kick: %d of %d are kicks", kicks, total);
        int hatAnchor = -1; for (int i = 0; i < lib.size(); ++i) if (lib.info (i).type == kHat) { hatAnchor = i; break; }
        auto simH = lib.similar (hatAnchor, Filter(), 15);
        int hats = 0; for (size_t k = 1; k < simH.size(); ++k) if (lib.info (simH[k]).type == kHat || lib.info (simH[k]).type == kOpenHat) ++hats;
        CHECK (hats >= 9, "similar to a hat: %d of 15 are hats", hats);
        // re-analysis matches stored features
        auto d = lib.get (anchor);
        auto r = analysis::analyse (d->audio, d->sampleRate);
        auto z = lib.standardise (r.f);
        float dist = 0; for (size_t k = 0; k < z.size(); ++k) dist += juce::square (z[k] - lib.info (anchor).z[k]);
        CHECK (dist < 0.05f, "re-analysis matches the stored map features (d=%.4f)", dist);
        Filter f; f.text = "808"; int n808 = 0; for (int i = 0; i < lib.size(); ++i) if (lib.passes (i, f)) ++n808;
        CHECK (n808 >= 3, "text filter '808' finds %d", n808);
    }
    // user import placement: a synthetic kick should be classified as a kick
    {
        auto d = std::make_shared<SampleData>();
        d->sampleRate = 48000; d->audio.setSize (1, 24000);
        double ph = 0;
        for (int i = 0; i < 24000; ++i)
        {
            const double t = i / 48000.0, f = 48 + 160 * std::exp (-t / 0.03);
            ph += 2 * M_PI * f / 48000.0;
            d->audio.setSample (0, i, (float) (0.9 * std::sin (ph) * std::exp (-t / 0.25)));
        }
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("aae3_test_import.wav");
        f.deleteFile();
        { juce::WavAudioFormat w; std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (f));
          if (auto* wr = w.createWriterFor (os.get(), 48000, 1, 24, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> ww (wr); ww->writeFromAudioSampleBuffer (d->audio, 0, 24000); } }
        auto loaded = Library::loadFile (f);
        const int idx = lib.addUserFile (f, analysis::analyse (loaded->audio, loaded->sampleRate));
        CHECK (idx >= 0 && lib.info (idx).type == kKick, "imported sine kick placed as '%s' at (%.2f, %.2f)", idx >= 0 ? typeLabel (lib.info (idx).type) : "?", idx >= 0 ? lib.info (idx).x : 0, idx >= 0 ? lib.info (idx).y : 0);
        f.deleteFile();
    }

    const double sr = 48000, bpm = 120;
    const double sps = sr * 60.0 / bpm / 4.0;   // samples per step = 6000

    // ---- timing: step, nudge, groove, roll ----
    {
        Engine e; e.prepare (sr, 512);
        e.setSlotSample (0, click (sr));
        SeqData d; d.pat[0][0][4].vel = 1.0f;
        e.setSeq (d);
        juce::AudioBuffer<float> out; e.renderBars (1, bpm, out, sr);
        const int on = firstOnset (out);
        CHECK (std::abs (on - (int) (4 * sps)) <= 2, "step 5 starts at %d (expected %d)", on, (int) (4 * sps));

        d.lane[0].nudge = 0.5f; e.setSeq (d); e.renderBars (1, bpm, out, sr);
        CHECK (std::abs (firstOnset (out) - (int) (4.5 * sps)) <= 2, "nudge +0.5 step moves the hit to %d", firstOnset (out));
        d.lane[0].nudge = 0;
        d.pat[0][0][4].vel = 0; d.pat[0][0][5].vel = 1.0f;
        e.global.groove = 2; e.global.grooveAmount = 1.0f; e.setSeq (d); e.renderBars (1, bpm, out, sr);
        CHECK (std::abs (firstOnset (out) - (int) (5.333 * sps)) <= 3, "Swing 16 at 100%% delays step 6 by a third (%d)", firstOnset (out));
        e.global.groove = 0;
        d.pat[0][0][5].vel = 0; d.pat[0][0][8] = { 1.0f, 3 }; e.setSeq (d); e.renderBars (1, bpm, out, sr);
        auto ons = onsets (out);
        CHECK (ons.size() == 3, "roll of 3 gives %d hits", (int) ons.size());
        if (ons.size() == 3) CHECK (std::abs ((ons[1] - ons[0]) - (int) (sps / 3)) <= 2, "roll spacing %d (expected %d)", ons[1] - ons[0], (int) (sps / 3));
    }
    // ---- new in Aae3: lane length, step chance, patterns A-H, region picking, slicing, morph ----
    {
        // polymeter: lane of length 12 repeats every 12 steps across the bar line
        Engine e; e.prepare (sr, 512);
        e.setSlotSample (0, click (sr));
        SeqData d; d.pat[0][0][1].vel = 1.0f; d.lane[0].length = 12;   // step 2 (the gain smoothers need a moment at t=0)
        e.setSeq (d);
        juce::AudioBuffer<float> out; e.renderBars (3, bpm, out, sr);
        auto ons = onsets (out);
        CHECK (ons.size() == 4 && std::abs ((ons[1] - ons[0]) - (int) (12 * sps)) <= 3, "length 12: %d hits, spacing %d (expected %d)", (int) ons.size(), ons.size() > 1 ? ons[1] - ons[0] : 0, (int) (12 * sps));
        // step chance
        d.lane[0].length = 16; d.pat[0][0][1].prob = 0.0f; e.setSeq (d); e.renderBars (4, bpm, out, sr);
        CHECK (onsets (out).empty(), "chance 0 never plays");
        d.pat[0][0][1].prob = 0.5f; for (int st = 1; st < 16; ++st) d.pat[0][0][st] = { 1.0f, 0, 0.5f }; d.pat[0][0][0] = { 1.0f, 0, 0.5f };
        e.setSeq (d); e.renderBars (16, bpm, out, sr);
        const int n1 = (int) onsets (out).size(); e.renderBars (16, bpm, out, sr);
        const int n2 = (int) onsets (out).size();
        CHECK (n1 > 90 && n1 < 166 && n1 == n2, "chance 50%% plays %d of 256 steps, same on a second pass (%d)", n1, n2);
    }
    {
        // patterns C and D in an ABCD chain
        Engine e; e.prepare (sr, 512);
        e.setSlotSample (0, click (sr)); e.setSlotSample (1, click (sr));
        SeqData d; d.pat[2][0][0].vel = 1.0f; d.pat[3][1][0].vel = 1.0f;
        e.setSeq (d); e.global.chain = 3;
        juce::AudioBuffer<float> out; e.renderBars (4, bpm, out, sr);
        CHECK (e.hitCounter[0].load() == 1 && e.hitCounter[1].load() == 1, "ABCD chain reaches C and D (%d, %d)", e.hitCounter[0].load(), e.hitCounter[1].load());
        // selecting pattern H directly
        Engine f; f.prepare (sr, 512); f.setSlotSample (2, click (sr));
        SeqData h; h.pat[7][2][0].vel = 1.0f; f.setSeq (h); f.global.pattern = 7;
        f.renderBars (1, bpm, out, sr);
        CHECK (f.hitCounter[2].load() == 1, "pattern H plays");
    }
    {
        // region picking: 2 sounds of different loudness, cycle alternates, frozen repeats
        auto quiet = click (sr); quiet->audio.applyGain (0.25f);
        auto loud = click (sr);
        auto reg = std::make_shared<Region>(); reg->items = { quiet, loud }; reg->mode = 1;
        Engine e; e.prepare (sr, 512); e.setSlotSample (0, click (sr));
        SeqData d; for (int st = 1; st < 16; st += 4) d.pat[0][0][(size_t) st].vel = 1.0f;
        e.setSeq (d); e.setRegion (0, reg);
        juce::AudioBuffer<float> out; e.renderBars (1, bpm, out, sr);
        auto ons = onsets (out);
        std::vector<float> pk;
        for (int o : ons) { float m = 0; for (int i = o; i < o + 60 && i < out.getNumSamples(); ++i) m = std::max (m, std::abs (out.getSample (0, i))); pk.push_back (m); }
        CHECK (pk.size() == 4 && pk[0] < pk[1] * 0.6f && pk[2] < pk[3] * 0.6f && pk[1] > pk[2] * 1.5f, "region cycle alternates quiet / loud (%.2f %.2f %.2f %.2f)", pk.size() > 0 ? pk[0] : 0, pk.size() > 1 ? pk[1] : 0, pk.size() > 2 ? pk[2] : 0, pk.size() > 3 ? pk[3] : 0);
        reg = std::make_shared<Region>(); reg->items = { quiet, loud, click (sr) }; reg->mode = 3;
        e.setRegion (0, reg); e.renderBars (1, bpm, out, sr); auto a = onsets (out);
        std::vector<float> p1; for (int o : a) { float m = 0; for (int i = o; i < o + 60; ++i) m = std::max (m, std::abs (out.getSample (0, i))); p1.push_back (m); }
        e.renderBars (1, bpm, out, sr); auto b = onsets (out);
        std::vector<float> p2; for (int o : b) { float m = 0; for (int i = o; i < o + 60; ++i) m = std::max (m, std::abs (out.getSample (0, i))); p2.push_back (m); }
        CHECK (p1 == p2, "frozen region gives the same picks on every pass");
    }
    {
        // slicing: 4 clicks 0.25 s apart -> 4 hits (plus the end marker)
        SampleData loop; loop.sampleRate = sr; loop.audio.setSize (1, (int) sr); loop.audio.clear();
        for (int k = 0; k < 4; ++k) for (int i = 0; i < 400; ++i) loop.audio.setSample (0, (int) (k * 0.25 * sr) + 2000 + i, 0.9f * std::exp (-i * 0.01f) * std::sin (i * 0.4f));
        auto on = tools::detectOnsets (loop.audio, sr, 0.6f);
        bool good = on.size() == 4;
        for (size_t k = 0; good && k < on.size(); ++k) good = std::abs (on[k] - ((int) (k * 0.25 * sr) + 2000)) < (int) (0.012 * sr);
        CHECK (good, "onset detection finds %d of 4 hits at the right places", (int) on.size());
        auto grid = tools::sliceByGrid (loop, 240.0, 8, 1);   // 1 bar = 1 s at 240 bpm
        CHECK (grid.size() == 9, "grid slicing 1/8 gives %d marks", (int) grid.size());
        auto sl = tools::cut (loop, 2000, 4000);
        CHECK (sl->audio.getNumSamples() == 2000 && std::abs (sl->audio.getSample (0, 1999)) < 1.0e-3f, "slice is cut and faded");
    }
    {
        // morph: time blend at 50/50 sits between its parents, spectral 100/0 is near the first parent
        auto a = std::make_shared<SampleData>(); a->sampleRate = sr; a->audio.setSize (1, 9600);
        auto b = std::make_shared<SampleData>(); b->sampleRate = sr; b->audio.setSize (1, 4800);
        for (int i = 0; i < 9600; ++i) a->audio.setSample (0, i, 0.5f * std::sin (i * 0.05f) * std::exp (-i * 0.0004f));
        for (int i = 0; i < 4800; ++i) b->audio.setSample (0, i, 0.5f * std::sin (i * 0.4f) * std::exp (-i * 0.001f));
        auto t = tools::morph ({ a, b }, { 0.5f, 0.5f }, 0);
        CHECK (t != nullptr && t->audio.getNumSamples() == 9600 && std::isfinite (t->audio.getRMSLevel (0, 0, 9600)), "time morph keeps the longer length (%d)", t ? t->audio.getNumSamples() : 0);
        auto sp = tools::morph ({ a, b }, { 1.0f, 0.0f }, 1);
        auto sp2 = tools::morph ({ a, b }, { 0.5f, 0.5f }, 1);
        const float ra = a->audio.getRMSLevel (0, 0, 9600), rs = sp ? sp->audio.getRMSLevel (0, 0, 9600) : 0, rm = sp2 ? sp2->audio.getRMSLevel (0, 0, 9600) : 0;
        CHECK (sp && std::abs (rs - ra) < ra * 0.25f && std::isfinite (rm) && rm > 0.0f, "spectral morph 100/0 matches the first sound (rms %.3f vs %.3f), 50/50 rms %.3f", rs, ra, rm);
    }
    // ---- chain AAAB ----
    {
        Engine e; e.prepare (sr, 512);
        e.setSlotSample (0, click (sr)); e.setSlotSample (1, click (sr));
        SeqData d; d.pat[0][0][0].vel = 1.0f; d.pat[1][1][0].vel = 1.0f;
        e.setSeq (d); e.global.chain = 2;
        juce::AudioBuffer<float> out; e.renderBars (4, bpm, out, sr);
        CHECK (e.hitCounter[0].load() == 3 && e.hitCounter[1].load() == 1, "AAAB chain plays A x3, B x1 (%d, %d)", e.hitCounter[0].load(), e.hitCounter[1].load());
    }
    // ---- choke group: closed hat cuts the open hat ----
    {
        Engine e; e.prepare (sr, 512);
        auto longS = std::make_shared<SampleData>(); longS->sampleRate = sr; longS->audio.setSize (1, (int) sr);
        for (int i = 0; i < (int) sr; ++i) longS->audio.setSample (0, i, 0.5f * std::sin (i * 0.05f));
        e.setSlotSample (4, longS); e.setSlotSample (3, click (sr));
        SeqData d; d.pat[0][4][0].vel = 1; d.pat[0][3][2].vel = 1;
        e.setSeq (d);
        juce::AudioBuffer<float> out; e.renderBars (1, bpm, out, sr);
        float tail = 0; for (int i = (int) (2 * sps) + 2000; i < (int) (3 * sps); ++i) tail = std::max (tail, std::abs (out.getSample (0, i)));
        CHECK (tail < 0.001f, "open hat choked by closed hat (residual %.5f)", tail);
    }
    // ---- full kits from the factory presets ----
    {
        auto pj = juce::JSON::parse (juce::File (AAE3_RESOURCES).getChildFile ("presets.json"));
        auto* arr = pj["presets"].getArray();
        CHECK (arr != nullptr && arr->size() >= 20, "factory presets: %d", arr ? arr->size() : 0);
        int good = 0; double worstCpu = 0;
        for (int pi = 0; arr && pi < arr->size(); ++pi)
        {
            auto p = (*arr)[pi];
            Engine e; SeqData d;
            for (int l = 0; l < numSlots; ++l)
            {
                d.pat[0][(size_t) l] = SeqData::fromString (p["lanes"][l]["A"].toString().toStdString());
                d.pat[1][(size_t) l] = SeqData::fromString (p["lanes"][l]["B"].toString().toStdString());
                e.setSlotSample (l, lib.get (lib.indexOf (p["kit"][l].toString())));
                e.slot[l].sendA = 0.3f; e.slot[l].sendB = 0.2f;
            }
            e.setSeq (d); e.global.chain = 2;
            e.global.fxType[0] = pi % 9; e.global.fxType[1] = 9 + pi % 6;
            e.global.crunch = (pi % 3) * 0.3f; e.global.crunchType = pi % 8;
            juce::AudioBuffer<float> out;
            const auto t0 = std::chrono::steady_clock::now();
            e.renderBars (4, (double) p["bpm"], out, sr);
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            worstCpu = std::max (worstCpu, secs / (out.getNumSamples() / sr));
            const float rms = out.getRMSLevel (0, 0, out.getNumSamples());
            const bool ok = finiteAndBounded (out, 1.0001f) && (rms > 0.01f || p["name"].toString() == "Empty Canvas");
            if (ok) ++good; else std::printf ("   preset '%s' rms %.4f\n", p["name"].toString().toRawUTF8(), rms);
        }
        CHECK (arr && good == arr->size(), "%d presets render finite, under 0 dBFS and audible", good);
        CHECK (worstCpu < 0.1, "CPU: worst preset uses %.2f %% of one core", worstCpu * 100.0);
    }
    // ---- send effects: every type decays and stays finite ----
    for (int t = 0; t < numSendTypes; ++t)
    {
        SendFx fx; fx.prepare (sr); fx.set (t, 0.6f, 0.0f, 120.0);
        const int n = (int) (sr * 6);
        std::vector<float> inL (n, 0.0f), inR (n, 0.0f), oL (n, 0.0f), oR (n, 0.0f);
        inL[0] = inR[0] = 1.0f;
        for (int p = 0; p < n; p += 512) fx.process (inL.data() + p, inR.data() + p, oL.data() + p, oR.data() + p, std::min (512, n - p));
        double e1 = 0, e2 = 0; bool fin = true;
        for (int i = 0; i < n; ++i) { fin &= std::isfinite (oL[i]); (i < sr ? e1 : e2) += oL[i] * oL[i]; }
        double eAll = e1 + e2;
        double eLast = 0; for (int i = n - (int) sr; i < n; ++i) eLast += oL[i] * oL[i];
        CHECK (fin && eAll > 1e-4 && eLast < eAll * 0.02, "send '%s': energy %.3f, last second %.5f", sendTypeName (t), eAll, eLast);
    }
    // ---- crunch types bounded ----
    for (int t = 0; t < numCrunchTypes; ++t)
    {
        Crunch c; std::vector<float> l (4800), r (4800);
        for (int i = 0; i < 4800; ++i) l[(size_t) i] = r[(size_t) i] = 0.9f * std::sin (i * 0.02f);
        c.process (l.data(), r.data(), 4800, t, 1.0f, sr);
        float pk = 0; bool fin = true;
        for (float v : l) { pk = std::max (pk, std::abs (v)); fin &= std::isfinite (v); }
        CHECK (fin && pk < 4.0f && pk > 0.05f, "crunch '%s' peak %.2f", crunchTypeName (t), pk);
    }
    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
