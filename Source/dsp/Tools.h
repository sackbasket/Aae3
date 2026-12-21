// Aae3 audio tools used by the message thread (never the audio thread):
// onset detection + slicing for loops and beatbox recordings, and sound morphing.
#pragma once
#include "Library.h"
#include <memory>
#include <vector>

namespace engine
{
namespace tools
{
    // Hit positions (sample frames) found in a recording. sensitivity 0..1 (higher finds more hits).
    std::vector<int> detectOnsets (const juce::AudioBuffer<float>& audio, double sampleRate, float sensitivity);

    // Cuts [start, end) out of a sample (short fade at the tail so hits don't click).
    std::shared_ptr<SampleData> cut (const SampleData& src, int start, int end, float fadeMs = 4.0f);

    // Slice boundaries: at detected hits, or an even grid (divisions per bar at 4/4; bpm gives the bar length).
    std::vector<int> sliceByHits (const SampleData& src, float sensitivity);
    std::vector<int> sliceByGrid (const SampleData& src, double bpm, int divisionsPerBar, int bars);

    // Blend up to three sounds. mode 0 = time (equal-power mix), 1 = spectral (magnitudes blended, phase of the strongest).
    std::shared_ptr<SampleData> morph (const std::vector<std::shared_ptr<const SampleData>>& parts, const std::vector<float>& weights, int mode);

    // Resample a sample to a new rate (linear + hermite quality is plenty for drum hits).
    std::shared_ptr<SampleData> resampled (const SampleData& src, double newRate);
}
}
