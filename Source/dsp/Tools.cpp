#include "Tools.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>

namespace engine
{
namespace tools
{
static std::vector<float> mono (const juce::AudioBuffer<float>& a)
{
    std::vector<float> m ((size_t) a.getNumSamples(), 0.0f);
    const int nc = a.getNumChannels();
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < a.getNumSamples(); ++i) m[(size_t) i] += a.getSample (c, i) / (float) nc;
    return m;
}

std::vector<int> detectOnsets (const juce::AudioBuffer<float>& audio, double sr, float sensitivity)
{
    std::vector<int> out;
    const auto x = mono (audio);
    const int n = (int) x.size();
    const int hop = std::max (32, (int) (sr * 0.004));
    const int frames = n / hop;
    if (frames < 4) return out;
    // energy of the signal and of its first difference (the difference favours hats / clicks)
    std::vector<float> env ((size_t) frames);
    for (int f = 0; f < frames; ++f)
    {
        double e = 0, d = 0;
        for (int i = 0; i < hop; ++i)
        {
            const float v = x[(size_t) (f * hop + i)];
            const float p = f * hop + i > 0 ? x[(size_t) (f * hop + i - 1)] : 0.0f;
            e += v * v; d += (v - p) * (v - p);
        }
        env[(size_t) f] = 10.0f * std::log10 ((float) (e / hop) + 0.7f * (float) (d / hop) + 1.0e-9f);
    }
    float peak = -200;
    for (float v : env) peak = std::max (peak, v);
    std::vector<float> flux ((size_t) frames, 0.0f);
    for (int f = 2; f < frames; ++f)
        flux[(size_t) f] = std::max (0.0f, env[(size_t) f] - std::min (env[(size_t) f - 1], env[(size_t) f - 2]));
    const float thr = 3.0f + (1.0f - juce::jlimit (0.0f, 1.0f, sensitivity)) * 12.0f;   // dB jump needed
    const int minGap = std::max (2, (int) (0.045 * sr / hop));
    int last = -minGap;
    for (int f = 2; f < frames - 1; ++f)
    {
        const bool localMax = flux[(size_t) f] >= flux[(size_t) f - 1] && flux[(size_t) f] > flux[(size_t) f + 1];
        if (localMax && flux[(size_t) f] > thr && env[(size_t) f] > peak - 45.0f && f - last >= minGap)
        {
            // walk back to the foot of the attack
            int s = f;
            while (s > 1 && env[(size_t) s - 1] < env[(size_t) s] - 0.5f && f - s < 4) --s;
            out.push_back (std::max (0, s * hop - hop / 2));
            last = f;
        }
    }
    return out;
}

std::shared_ptr<SampleData> cut (const SampleData& src, int start, int end, float fadeMs)
{
    const int n = src.audio.getNumSamples();
    start = juce::jlimit (0, n - 1, start); end = juce::jlimit (start + 1, n, end);
    auto d = std::make_shared<SampleData>();
    d->sampleRate = src.sampleRate;
    d->audio.setSize (src.audio.getNumChannels(), end - start);
    for (int c = 0; c < d->audio.getNumChannels(); ++c) d->audio.copyFrom (c, 0, src.audio, c, start, end - start);
    const int fade = std::min (end - start, (int) (fadeMs * 0.001 * src.sampleRate));
    d->audio.applyGainRamp (end - start - fade, fade, 1.0f, 0.0f);
    return d;
}

std::vector<int> sliceByHits (const SampleData& src, float sensitivity)
{
    auto on = detectOnsets (src.audio, src.sampleRate, sensitivity);
    if (on.empty() || on.front() > 0) on.insert (on.begin(), 0);
    on.push_back (src.audio.getNumSamples());
    return on;
}

std::vector<int> sliceByGrid (const SampleData& src, double bpm, int divisions, int bars)
{
    std::vector<int> b;
    const double barLen = 4.0 * 60.0 / std::max (20.0, bpm) * src.sampleRate;
    const int total = src.audio.getNumSamples();
    const int count = std::max (1, divisions * std::max (1, bars));
    for (int i = 0; i <= count; ++i) b.push_back (std::min (total, (int) std::round (i * barLen / divisions)));
    b.back() = std::min (total, b.back());
    b.erase (std::unique (b.begin(), b.end()), b.end());
    if (b.size() < 2) { b.clear(); b.push_back (0); b.push_back (total); }
    return b;
}

std::shared_ptr<SampleData> resampled (const SampleData& src, double newRate)
{
    auto d = std::make_shared<SampleData>();
    d->sampleRate = newRate;
    const double ratio = src.sampleRate / newRate;
    const int n = std::max (1, (int) (src.audio.getNumSamples() / ratio));
    d->audio.setSize (src.audio.getNumChannels(), n);
    for (int c = 0; c < d->audio.getNumChannels(); ++c)
    {
        const float* in = src.audio.getReadPointer (c);
        float* o = d->audio.getWritePointer (c);
        const int m = src.audio.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const double p = i * ratio; const int k = (int) p; const float f = (float) (p - k);
            auto at = [&] (int j) { return in[std::clamp (j, 0, m - 1)]; };
            const float a = at (k - 1), b = at (k), cc = at (k + 1), dd = at (k + 2);
            o[i] = ((0.5f * (dd - a) + 1.5f * (b - cc)) * f + (a - 2.5f * b + 2.0f * cc - 0.5f * dd)) * f * f + 0.5f * (cc - a) * f + b;
        }
    }
    return d;
}

// ---------------------------------------------------------------------------
static void stft (const std::vector<float>& x, int N, int hop, std::vector<std::vector<std::complex<float>>>& frames, int count)
{
    juce::dsp::FFT fft (std::round (std::log2 ((double) N)) > 0 ? (int) std::round (std::log2 ((double) N)) : 10);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
    frames.assign ((size_t) count, std::vector<std::complex<float>> ((size_t) N));
    std::vector<std::complex<float>> in ((size_t) N);
    for (int f = 0; f < count; ++f)
    {
        for (int i = 0; i < N; ++i)
        {
            const int p = f * hop + i - N / 2;
            in[(size_t) i] = { p >= 0 && p < (int) x.size() ? x[(size_t) p] * win[(size_t) i] : 0.0f, 0.0f };
        }
        fft.perform (reinterpret_cast<const juce::dsp::Complex<float>*> (in.data()), reinterpret_cast<juce::dsp::Complex<float>*> (frames[(size_t) f].data()), false);
    }
}

std::shared_ptr<SampleData> morph (const std::vector<std::shared_ptr<const SampleData>>& parts, const std::vector<float>& weights, int mode)
{
    std::vector<std::shared_ptr<const SampleData>> p; std::vector<float> w;
    float wsum = 0;
    for (size_t i = 0; i < parts.size() && i < weights.size(); ++i)
        if (parts[i] != nullptr && weights[i] > 0.0001f) { p.push_back (parts[i]); w.push_back (weights[i]); wsum += weights[i]; }
    if (p.empty()) return nullptr;
    for (auto& v : w) v /= wsum;
    const double rate = p[0]->sampleRate;
    int len = 0; int chans = 1;
    std::vector<std::shared_ptr<SampleData>> rs;
    for (auto& s : p)
    {
        auto r = std::abs (s->sampleRate - rate) < 1.0 ? std::make_shared<SampleData> (*s) : resampled (*s, rate);
        len = std::max (len, r->audio.getNumSamples()); chans = std::max (chans, r->audio.getNumChannels());
        rs.push_back (r);
    }
    auto out = std::make_shared<SampleData>();
    out->sampleRate = rate;
    out->audio.setSize (chans, len);
    out->audio.clear();
    // equal-power-ish gains so a half/half mix is not louder than either source
    float norm = 0; for (float v : w) norm += v * v;
    const float gnorm = 1.0f / std::sqrt (std::max (norm, 1.0e-6f));
    if (mode == 0 || p.size() == 1)
    {
        for (size_t k = 0; k < rs.size(); ++k)
            for (int c = 0; c < chans; ++c)
                out->audio.addFrom (c, 0, rs[k]->audio, std::min (c, rs[k]->audio.getNumChannels() - 1), 0, rs[k]->audio.getNumSamples(), w[k] * gnorm * std::sqrt (norm));
        return out;
    }
    const int N = 1024, hop = 256;
    const int count = len / hop + 4;
    juce::dsp::FFT fft (10);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
    for (int c = 0; c < chans; ++c)
    {
        std::vector<std::vector<std::vector<std::complex<float>>>> spec (rs.size());
        for (size_t k = 0; k < rs.size(); ++k)
        {
            std::vector<float> x ((size_t) rs[k]->audio.getNumSamples());
            const float* src = rs[k]->audio.getReadPointer (std::min (c, rs[k]->audio.getNumChannels() - 1));
            std::copy (src, src + x.size(), x.begin());
            stft (x, N, hop, spec[k], count);
        }
        const size_t dom = (size_t) (std::max_element (w.begin(), w.end()) - w.begin());
        std::vector<float> acc ((size_t) len + N, 0.0f), wacc ((size_t) len + N, 0.0f);
        std::vector<std::complex<float>> mix ((size_t) N), time ((size_t) N);
        for (int f = 0; f < count; ++f)
        {
            for (int b = 0; b < N; ++b)
            {
                float mag = 0;
                for (size_t k = 0; k < rs.size(); ++k) mag += w[k] * std::abs (spec[k][(size_t) f][(size_t) b]);
                const float ph = std::arg (spec[dom][(size_t) f][(size_t) b]);
                mix[(size_t) b] = std::polar (mag, ph);
            }
            fft.perform (reinterpret_cast<const juce::dsp::Complex<float>*> (mix.data()), reinterpret_cast<juce::dsp::Complex<float>*> (time.data()), true);
            for (int i = 0; i < N; ++i)
            {
                const int pos = f * hop + i - N / 2;
                if (pos < 0 || pos >= len) continue;
                acc[(size_t) pos] += time[(size_t) i].real() * win[(size_t) i];
                wacc[(size_t) pos] += win[(size_t) i] * win[(size_t) i];
            }
        }
        float* o = out->audio.getWritePointer (c);
        for (int i = 0; i < len; ++i) o[i] = wacc[(size_t) i] > 1.0e-4f ? acc[(size_t) i] / wacc[(size_t) i] : 0.0f;
    }
    return out;
}
} // namespace tools
} // namespace engine
