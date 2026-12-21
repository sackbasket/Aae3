#include "Library.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_events/juce_events.h>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace engine
{
static const char* const keys[]   = { "kick", "snare", "clap", "hat", "openhat", "tom", "perc", "cymbal", "fx" };
static const char* const labels[] = { "Kick", "Snare", "Clap", "Hat", "Open Hat", "Tom", "Perc", "Cymbal", "FX" };
const char* typeKey (int t)   { return keys[juce::jlimit (0, kNumTypes - 1, t)]; }
const char* typeLabel (int t) { return labels[juce::jlimit (0, kNumTypes - 1, t)]; }
int typeFromKey (const juce::String& k)
{
    for (int i = 0; i < kNumTypes; ++i) if (k == keys[i]) return i;
    return kPerc;
}

float normFreq (float hz)  { return juce::jlimit (0.0f, 1.0f, std::log (std::max (hz, 1.0f) / 50.0f) / std::log (12000.0f / 50.0f)); }
float normLength (float s) { return juce::jlimit (0.0f, 1.0f, std::log (std::max (s, 0.001f) / 0.02f) / std::log (3.0f / 0.02f)); }

bool Filter::isDefault() const
{
    for (bool b : types) if (! b) return false;
    return text.isEmpty() && freqLo <= 0 && freqHi >= 1 && lenLo <= 0 && lenHi >= 1 && drumLo <= 0 && drumHi >= 1
        && ! favouritesOnly && ! userOnly && ! factoryOnly;
}

// ============================================================================
namespace analysis
{
Result analyse (const juce::AudioBuffer<float>& audio, double sr)
{
    Result res;
    const int nch = audio.getNumChannels();
    const int total = audio.getNumSamples();
    if (nch == 0 || total < 32 || sr < 8000) return res;

    std::vector<float> mono ((size_t) total);
    for (int i = 0; i < total; ++i)
    {
        float s = 0;
        for (int c = 0; c < nch; ++c) s += audio.getSample (c, i);
        mono[(size_t) i] = s / (float) nch;
    }
    float peak = 0;
    for (float v : mono) peak = std::max (peak, std::abs (v));
    if (peak < 1.0e-6f) return res;

    // trim leading silence (-50 dB) so imports compare fairly with the trimmed factory set
    int start = 0;
    const float thr = peak * 0.00316f;
    while (start < total - 1 && std::abs (mono[(size_t) start]) < thr) ++start;
    start = std::max (0, start - 16);
    mono.erase (mono.begin(), mono.begin() + start);
    const int n = (int) mono.size();

    // RMS envelope, 5 ms frames
    const int hop = std::max (1, (int) std::round (sr * 0.005));
    std::vector<float> env;
    for (int i = 0; i < n; i += hop)
    {
        double e = 0; const int m = std::min (hop, n - i);
        for (int j = 0; j < m; ++j) e += (double) mono[(size_t) (i + j)] * mono[(size_t) (i + j)];
        env.push_back ((float) (10.0 * std::log10 (e / m + 1e-14)));
    }
    const int pk = (int) (std::max_element (env.begin(), env.end()) - env.begin());
    const float pdb = env[(size_t) pk];
    auto timeBelow = [&] (float dbDown)
    {
        for (int i = pk; i < (int) env.size(); ++i) if (env[(size_t) i] < pdb - dbDown) return (float) (i * hop / sr);
        return (float) (n / sr);
    };
    const float attack = (float) (pk * hop / sr);
    const float d20 = timeBelow (20.0f) - attack, d40 = timeBelow (40.0f) - attack;

    // spectra of three segments: 0-30 ms, 30-150 ms, 150-500 ms
    constexpr int order = 11, N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win (N), buf (2 * N);
    const int bins = N / 2;
    auto segSpectrum = [&] (int s0, int s1, std::vector<double>& out)
    {
        out.assign ((size_t) bins, 0.0);
        s1 = std::min (s1, n);
        if (s1 - s0 < 8) return 0;
        const int len = s1 - s0;
        int frames = 0;
        const int fl = std::min (len, N);
        for (int f0 = s0; f0 + fl <= s1 || frames == 0; f0 += N / 2)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < fl && f0 + i < n; ++i)
            {
                const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (fl - 1));
                buf[(size_t) i] = mono[(size_t) (f0 + i)] * w;
            }
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int b = 0; b < bins; ++b) out[(size_t) b] += (double) buf[(size_t) b] * buf[(size_t) b] / (double) fl;
            ++frames;
            if (f0 + N / 2 + fl > s1) break;
        }
        for (auto& v : out) v /= frames;
        return frames;
    };
    const int segB[4] = { 0, (int) (0.03 * sr), (int) (0.15 * sr), (int) (0.5 * sr) };
    std::vector<double> spec[3];
    for (int s = 0; s < 3; ++s) segSpectrum (segB[s], segB[s + 1], spec[s]);

    auto binHz = [&] (int b) { return (double) b * sr / N; };
    double edges[13];
    for (int k = 0; k <= 12; ++k) edges[k] = 40.0 * std::pow (400.0, k / 12.0);

    std::vector<float> f;
    double segDb[3];
    for (int s = 0; s < 3; ++s)
    {
        double bands[12] = {};
        for (int b = 1; b < bins; ++b)
        {
            const double hz = binHz (b);
            for (int k = 0; k < 12; ++k) if (hz >= edges[k] && hz < edges[k + 1]) { bands[k] += spec[s][(size_t) b]; break; }
        }
        double tot = 0; for (double v : bands) tot += v;
        segDb[s] = 10.0 * std::log10 (tot + 1e-14);
        for (double v : bands) f.push_back ((float) juce::jlimit (-60.0, 0.0, 10.0 * std::log10 (v + 1e-14) - segDb[s]));
    }
    f.push_back ((float) juce::jlimit (-80.0, 20.0, segDb[1] - segDb[0]));
    f.push_back ((float) juce::jlimit (-80.0, 20.0, segDb[2] - segDb[0]));

    // whole-head spectrum: centroid, flatness, low pitch
    double num = 0, den = 0, logSum = 0; int cnt = 0;
    for (int b = 1; b < bins; ++b)
    {
        const double hz = binHz (b);
        if (hz < 20 || hz > 16000) continue;
        const double p = spec[0][(size_t) b] * 0.06 + spec[1][(size_t) b] * 0.24 + spec[2][(size_t) b] * 0.7 + 1e-14;
        num += hz * p; den += p; logSum += std::log (p); ++cnt;
    }
    const double centroid = num / std::max (den, 1e-14);
    const double flat = std::exp (logSum / std::max (cnt, 1)) / (den / std::max (cnt, 1));
    int zc = 0; const int zn = std::min (n, (int) (0.3 * sr));
    for (int i = 1; i < zn; ++i) if ((mono[(size_t) i - 1] < 0) != (mono[(size_t) i] < 0)) ++zc;
    const double zcr = zc / (zn / sr);
    const auto& ps = segDb[1] > -120 ? spec[1] : spec[0];
    int pb = 1; double pv = 0;
    for (int b = 1; b < bins; ++b) { const double hz = binHz (b); if (hz < 30 || hz > 1000) continue; if (ps[(size_t) b] > pv) { pv = ps[(size_t) b]; pb = b; } }

    f.push_back ((float) std::log2 (std::max (centroid, 20.0)));
    f.push_back ((float) std::log10 (flat + 1e-6));
    f.push_back ((float) std::log10 (zcr + 10.0));
    f.push_back ((float) std::log10 (d20 + 0.005));
    f.push_back ((float) std::log10 (d40 + 0.005));
    f.push_back ((float) std::log10 (attack + 0.001));
    f.push_back ((float) std::log2 (binHz (pb)));
    jassert ((int) f.size() == numFeatures);

    double eHead = 0, eAll = 0;
    const int lim = std::min (n, (int) (1.5 * sr)), headN = (int) (0.15 * sr);
    for (int i = 0; i < lim; ++i) { const double e = (double) mono[(size_t) i] * mono[(size_t) i]; eAll += e; if (i < headN) eHead += e; }
    res.f = std::move (f);
    res.freq = (float) centroid;
    res.length = attack + d40;
    res.drum = (float) juce::jlimit (0.0, 1.0, std::pow (eHead / std::max (eAll, 1e-14), 1.5));
    res.ok = true;
    return res;
}
} // namespace analysis

// ============================================================================
static juce::File& resourcesOverride() { static juce::File f; return f; }
void Library::setResourcesOverride (const juce::File& f) { resourcesOverride() = f; }

juce::File Library::findResourcesDir()
{
    auto ok = [] (const juce::File& d) { return d.getChildFile ("Library/library.json").existsAsFile(); };
    if (ok (resourcesOverride())) return resourcesOverride();
    const auto env = juce::SystemStats::getEnvironmentVariable ("AAE3_RESOURCES", {});
    if (env.isNotEmpty() && ok (juce::File (env))) return juce::File (env);
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (auto d : { exe.getParentDirectory().getSiblingFile ("Resources"),
                    juce::File::getSpecialLocation (juce::File::currentApplicationFile).getChildFile ("Contents/Resources"),
                    juce::File ("/Library/Application Support/Aae3") })
        if (ok (d)) return d;
    return {};
}

static juce::File userDir()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/Aae3");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Aae3");
   #endif
}

// ---------------------------------------------------------------------------
class Library::Scanner : public juce::Thread
{
public:
    explicit Scanner (Library& l) : juce::Thread ("Aae3 scan"), lib (l) {}
    juce::StringArray folders;
    std::map<juce::String, std::pair<juce::int64, analysis::Result>> known;

    void run() override
    {
        juce::Array<juce::File> files;
        for (auto& p : folders)
        {
            juce::File d (p);
            if (! d.isDirectory()) continue;
            for (const auto& e : juce::RangedDirectoryIterator (d, true, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3", juce::File::findFiles))
            {
                files.add (e.getFile());
                if (files.size() >= 5000 || threadShouldExit()) break;
            }
        }
        auto results = std::make_shared<std::vector<std::pair<juce::File, std::pair<juce::int64, analysis::Result>>>>();
        for (int i = 0; i < files.size() && ! threadShouldExit(); ++i)
        {
            lib.progress.store ((float) i / (float) std::max (1, files.size()));
            const auto& f = files.getReference (i);
            const auto mt = f.getLastModificationTime().toMilliseconds();
            auto it = known.find (f.getFullPathName());
            if (it != known.end() && it->second.first == mt && it->second.second.ok) { results->push_back ({ f, it->second }); continue; }
            if (f.getSize() > 50 * 1024 * 1024) continue;
            if (auto d = Library::loadFile (f))
            {
                if (d->audio.getNumSamples() > (int) (d->sampleRate * 20.0)) continue;   // skip loops / long files
                auto r = analysis::analyse (d->audio, d->sampleRate);
                if (r.ok) results->push_back ({ f, { mt, r } });
            }
        }
        if (threadShouldExit()) return;
        juce::MessageManager::callAsync ([lib = &lib, results, alive = lib.alive]
        {
            if (! alive->load()) return;
            for (int i = (int) lib->samples.size() - 1; i >= 0; --i) if (lib->samples[(size_t) i].user) lib->samples.erase (lib->samples.begin() + i);
            lib->userCache.clear();
            for (auto& r : *results) { lib->userCache[r.first.getFullPathName()] = r.second; lib->addUserFile (r.first, r.second.second); }
            lib->byId.clear();
            for (int i = 0; i < (int) lib->samples.size(); ++i) lib->byId[lib->samples[(size_t) i].id] = i;
            lib->saveUserCache();
            lib->progress.store (-1.0f);
            ++lib->changes;
        });
    }
    Library& lib;
};

Library::Library()
{
    resources = findResourcesDir();
    if (resources.isDirectory()) loadIndex (resources.getChildFile ("Library/library.json"));
    loadUserSettings();
    loadUserCache();
    for (auto& [path, entry] : userCache)
        if (juce::File (path).existsAsFile() && entry.second.ok) addUserFile (juce::File (path), entry.second);
}

Library::~Library()
{
    alive->store (false);
    if (scanner) scanner->stopThread (4000);
}

bool Library::loadIndex (const juce::File& json)
{
    auto v = juce::JSON::parse (json);
    auto* arr = v["samples"].getArray();
    if (arr == nullptr) return false;
    auto toVec = [] (const juce::var& a)
    {
        std::vector<float> r;
        if (auto* x = a.getArray()) for (auto& e : *x) r.push_back ((float) (double) e);
        return r;
    };
    mean = toVec (v["featMean"]); stdev = toVec (v["featStd"]); weight = toVec (v["featWeight"]);
    const auto dir = json.getParentDirectory();
    for (auto& s : *arr)
    {
        SampleInfo si;
        si.id = s["id"].toString();
        si.name = s["name"].toString();
        si.source = s["source"].toString();
        si.license = s["license"].toString();
        si.type = typeFromKey (s["type"].toString());
        si.file = dir.getChildFile (s["file"].toString());
        si.x = s.hasProperty ("x") ? (float) (double) s["x"] : 0.5f;
        si.y = s.hasProperty ("y") ? (float) (double) s["y"] : 0.5f;
        si.freq = s.hasProperty ("freq") ? (float) (double) s["freq"] : 1000.0f;
        si.length = s.hasProperty ("len") ? (float) (double) s["len"] : (float) (double) s["seconds"];
        si.drum = s.hasProperty ("drum") ? (float) (double) s["drum"] : 0.5f;
        si.z = standardise (toVec (s["feat"]));
        byId[si.id] = (int) samples.size();
        samples.push_back (std::move (si));
    }
    ++changes;
    return true;
}

std::vector<float> Library::standardise (const std::vector<float>& raw) const
{
    std::vector<float> z (raw.size());
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const float m = i < mean.size() ? mean[i] : 0.0f;
        const float s = i < stdev.size() && stdev[i] > 1e-6f ? stdev[i] : 1.0f;
        const float w = i < weight.size() ? weight[i] : 1.0f;
        z[i] = (raw[i] - m) / s * w;
    }
    return z;
}

int Library::indexOf (const juce::String& id) const
{
    auto it = byId.find (id);
    return it == byId.end() ? -1 : it->second;
}

int Library::indexOfFile (const juce::File& f) const { return indexOf ("user:" + f.getFullPathName()); }

std::shared_ptr<const SampleData> Library::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate <= 0) return nullptr;
    auto d = std::make_shared<SampleData>();
    const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30.0));
    const int ch = std::min (2, (int) r->numChannels);
    d->audio.setSize (ch, len);
    r->read (&d->audio, 0, len, 0, true, ch > 1);
    d->sampleRate = r->sampleRate;
    return d;
}

std::shared_ptr<const SampleData> Library::get (int index)
{
    if (index < 0 || index >= size()) return nullptr;
    const auto& id = samples[(size_t) index].id;
    const auto& key = id;
    auto it = cache.find (key);
    if (it != cache.end()) return it->second;
    auto d = loadFile (samples[(size_t) index].file);
    if (d) cache[key] = d;
    return d;
}

bool Library::passes (int i, const Filter& f) const
{
    const auto& s = samples[(size_t) i];
    if (! f.types[(size_t) s.type]) return false;
    if (f.favouritesOnly && ! isFavourite (i)) return false;
    if (f.userOnly && ! s.user) return false;
    if (f.factoryOnly && s.user) return false;
    const float nf = normFreq (s.freq), nl = normLength (s.length);
    if (nf < f.freqLo - 1e-4f || nf > f.freqHi + 1e-4f) return false;
    if (nl < f.lenLo - 1e-4f || nl > f.lenHi + 1e-4f) return false;
    if (s.drum < f.drumLo - 1e-4f || s.drum > f.drumHi + 1e-4f) return false;
    if (f.text.isNotEmpty())
    {
        const auto hay = (s.name + " " + s.source + " " + typeLabel (s.type) + " " + (s.user ? s.file.getParentDirectory().getFileName() : juce::String())).toLowerCase();
        for (auto& tok : juce::StringArray::fromTokens (f.text.toLowerCase(), " ", ""))
            if (tok.isNotEmpty() && ! hay.contains (tok)) return false;
    }
    return true;
}

float Library::distance (int a, int b) const
{
    const auto& za = samples[(size_t) a].z; const auto& zb = samples[(size_t) b].z;
    if (za.size() != zb.size() || za.empty())
        return juce::square (samples[(size_t) a].x - samples[(size_t) b].x) + juce::square (samples[(size_t) a].y - samples[(size_t) b].y);
    float d = 0;
    for (size_t i = 0; i < za.size(); ++i) d += juce::square (za[i] - zb[i]);
    return d;
}

std::vector<int> Library::similar (int anchor, const Filter& f, int k) const
{
    std::vector<int> out;
    if (anchor < 0 || anchor >= size()) return out;
    std::vector<std::pair<float, int>> d;
    for (int i = 0; i < size(); ++i)
        if (i != anchor && passes (i, f)) d.push_back ({ distance (anchor, i), i });
    const int m = std::min (k, (int) d.size());
    std::partial_sort (d.begin(), d.begin() + m, d.end());
    out.push_back (anchor);
    for (int i = 0; i < m; ++i) out.push_back (d[(size_t) i].second);
    return out;
}

int Library::randomOfType (int type, const Filter& f, juce::Random& rnd) const
{
    std::vector<int> c;
    for (int i = 0; i < size(); ++i) if (samples[(size_t) i].type == type && passes (i, f)) c.push_back (i);
    if (c.empty())   // fall back to any passing sample, then to the type alone
        for (int i = 0; i < size(); ++i) if (passes (i, f)) c.push_back (i);
    if (c.empty())
        for (int i = 0; i < size(); ++i) if (samples[(size_t) i].type == type) c.push_back (i);
    return c.empty() ? -1 : c[(size_t) rnd.nextInt ((int) c.size())];
}

Library::Match Library::match (const analysis::Result& r, const Filter& f, int k) const
{
    Match m;
    SampleInfo tmp;
    tmp.z = standardise (r.f);
    std::vector<std::pair<float, int>> d;
    for (int i = 0; i < size(); ++i)
        if (samples[(size_t) i].z.size() == tmp.z.size())
        {
            float s = 0;
            for (size_t j = 0; j < tmp.z.size(); ++j) s += juce::square (tmp.z[j] - samples[(size_t) i].z[j]);
            d.push_back ({ s, i });
        }
    if (d.empty()) return m;
    std::sort (d.begin(), d.end());
    float votes[kNumTypes] = {};
    float wx = 0, wy = 0, ws = 0;
    for (int j = 0; j < std::min (5, (int) d.size()); ++j)
    {
        const auto& o = samples[(size_t) d[(size_t) j].second];
        const float w = 1.0f / (std::sqrt (d[(size_t) j].first) + 0.5f);
        votes[o.type] += w;
        if (j < 3) { wx += o.x * w; wy += o.y * w; ws += w; }
    }
    m.type = (int) (std::max_element (votes, votes + kNumTypes) - votes);
    m.x = wx / ws; m.y = wy / ws;
    for (auto& e : d)
    {
        if ((int) m.nearest.size() >= k) break;
        if (passes (e.second, f)) m.nearest.push_back (e.second);
    }
    return m;
}

// ---------------------------------------------------------------------------
static int typeFromName (const juce::String& path)
{
    const auto n = path.toLowerCase();
    auto has = [&] (std::initializer_list<const char*> ws) { for (auto* w : ws) if (n.contains (w)) return true; return false; };
    if (has ({ "openhat", "open hat", "open_hat", "ohat", "hihat open", "hat_open", "hh_open", "openhh", " oh " })) return kOpenHat;
    if (has ({ "kick", "bassdrum", "bass drum", "bd_", "_bd", " bd" })) return kKick;
    if (has ({ "snare", "sd_", "_sd", "rimshot" })) return kSnare;
    if (has ({ "clap", "snap" })) return kClap;
    if (has ({ "hihat", "hi-hat", "hi hat", "hat", "hh_", "_hh" })) return kHat;
    if (has ({ "tom" })) return kTom;
    if (has ({ "crash", "ride", "cymbal", "splash", "china" })) return kCymbal;
    if (has ({ "fx", "zap", "riser", "sweep", "noise", "impact", "laser" })) return kFx;
    if (has ({ "perc", "conga", "bongo", "rim", "clave", "cowbell", "shaker", "tamb", "wood", "block", "bell" })) return kPerc;
    return -1;
}

void Library::place (SampleInfo& si) const
{
    std::vector<std::pair<float, int>> d;
    for (int i = 0; i < size(); ++i)
        if (! samples[(size_t) i].user && samples[(size_t) i].z.size() == si.z.size())
        {
            float s = 0;
            for (size_t k = 0; k < si.z.size(); ++k) s += juce::square (si.z[k] - samples[(size_t) i].z[k]);
            d.push_back ({ s, i });
        }
    if (d.empty()) return;
    const int m = std::min (5, (int) d.size());
    std::partial_sort (d.begin(), d.begin() + m, d.end());
    float votes[kNumTypes] = {};
    float wx = 0, wy = 0, ws = 0;
    for (int j = 0; j < m; ++j)
    {
        const auto& o = samples[(size_t) d[(size_t) j].second];
        const float w = 1.0f / (std::sqrt (d[(size_t) j].first) + 0.5f);
        votes[o.type] += w;
        if (j < 3) { wx += o.x * w; wy += o.y * w; ws += w; }
    }
    const int byName = typeFromName (si.file.getFullPathName());
    si.type = byName >= 0 ? byName : (int) (std::max_element (votes, votes + kNumTypes) - votes);
    const auto h = (juce::uint32) si.file.getFullPathName().hashCode();
    si.x = juce::jlimit (0.0f, 1.0f, wx / ws + ((float) (h & 0xff) / 255.0f - 0.5f) * 0.03f);
    si.y = juce::jlimit (0.0f, 1.0f, wy / ws + ((float) ((h >> 8) & 0xff) / 255.0f - 0.5f) * 0.03f);
}

int Library::addUserFile (const juce::File& f, const analysis::Result& r)
{
    if (! r.ok) return -1;
    SampleInfo si;
    si.id = "user:" + f.getFullPathName();
    if (auto existing = indexOf (si.id); existing >= 0) return existing;
    si.name = f.getFileNameWithoutExtension();
    si.source = "user";
    si.user = true;
    si.file = f;
    si.z = standardise (r.f);
    si.freq = r.freq; si.length = r.length; si.drum = r.drum;
    place (si);
    byId[si.id] = (int) samples.size();
    samples.push_back (std::move (si));
    ++changes;
    return (int) samples.size() - 1;
}

void Library::setFavourite (int i, bool on)
{
    if (i < 0 || i >= size()) return;
    if (on) favourites.insert (samples[(size_t) i].id); else favourites.erase (samples[(size_t) i].id);
    saveUserSettings();
    ++changes;
}

void Library::addUserFolder (const juce::File& d)
{
    if (! d.isDirectory() || userFolders.contains (d.getFullPathName())) return;
    userFolders.add (d.getFullPathName());
    saveUserSettings();
    rescanUserFolders();
}

void Library::removeUserFolder (const juce::String& p)
{
    userFolders.removeString (p);
    saveUserSettings();
    rescanUserFolders();
}

void Library::rescanUserFolders()
{
    if (scanner) scanner->stopThread (4000);
    scanner = std::make_unique<Scanner> (*this);
    scanner->folders = userFolders;
    scanner->known = userCache;
    progress.store (0.0f);
    scanner->startThread();
}

void Library::loadUserSettings()
{
    auto xml = juce::XmlDocument::parse (userDir().getChildFile ("user.xml"));
    if (xml == nullptr) return;
    for (auto* e : xml->getChildWithTagNameIterator ("folder")) userFolders.addIfNotAlreadyThere (e->getStringAttribute ("path"));
    for (auto* e : xml->getChildWithTagNameIterator ("fav")) favourites.insert (e->getStringAttribute ("id"));
}

void Library::saveUserSettings() const
{
    juce::XmlElement x ("Aae3User");
    for (auto& p : userFolders) x.createNewChildElement ("folder")->setAttribute ("path", p);
    for (auto& id : favourites) x.createNewChildElement ("fav")->setAttribute ("id", id);
    userDir().createDirectory();
    x.writeTo (userDir().getChildFile ("user.xml"));
}

void Library::loadUserCache()
{
    auto xml = juce::XmlDocument::parse (userDir().getChildFile ("usercache.xml"));
    if (xml == nullptr) return;
    for (auto* e : xml->getChildWithTagNameIterator ("s"))
    {
        analysis::Result r;
        for (auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("f"), " ", "")) if (t.isNotEmpty()) r.f.push_back (t.getFloatValue());
        r.freq = (float) e->getDoubleAttribute ("freq"); r.length = (float) e->getDoubleAttribute ("len"); r.drum = (float) e->getDoubleAttribute ("drum");
        r.ok = (int) r.f.size() == analysis::numFeatures;
        bool inFolder = false;
        const juce::File file (e->getStringAttribute ("path"));
        for (auto& p : userFolders) if (file.isAChildOf (juce::File (p))) inFolder = true;
        if (inFolder) userCache[file.getFullPathName()] = { (juce::int64) e->getStringAttribute ("mt").getLargeIntValue(), r };
    }
}

void Library::saveUserCache() const
{
    juce::XmlElement x ("Aae3Cache");
    for (auto& [path, entry] : userCache)
    {
        auto* e = x.createNewChildElement ("s");
        e->setAttribute ("path", path);
        e->setAttribute ("mt", juce::String (entry.first));
        juce::String fs;
        for (float v : entry.second.f) fs << juce::String (v, 4) << " ";
        e->setAttribute ("f", fs.trim());
        e->setAttribute ("freq", entry.second.freq); e->setAttribute ("len", entry.second.length); e->setAttribute ("drum", entry.second.drum);
    }
    userDir().createDirectory();
    x.writeTo (userDir().getChildFile ("usercache.xml"));
}
} // namespace engine
