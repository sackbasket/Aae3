// Sample library: factory index (Resources/Library/library.json), lazy-loaded
// audio, user folders, feature analysis, similarity search and filters.
// Shared by all plug-in instances (juce::SharedResourcePointer<Library>).
// All public methods are for the message thread unless noted.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <array>
#include <atomic>
#include <vector>

namespace engine
{
enum DrumType { kKick, kSnare, kClap, kHat, kOpenHat, kTom, kPerc, kCymbal, kFx, kNumTypes };
const char* typeKey (int t);       // "kick", ...
const char* typeLabel (int t);     // "Kick", ...
int typeFromKey (const juce::String&);

struct SampleData
{
    juce::AudioBuffer<float> audio;  // 1 or 2 channels
    double sampleRate = 44100.0;
};

struct SampleInfo
{
    juce::String id, name, source, license;
    int type = kPerc;
    juce::File file;
    bool user = false;
    float x = 0.5f, y = 0.5f;          // map position 0..1
    std::vector<float> z;              // standardised + weighted features
    float freq = 1000.0f, length = 0.3f, drum = 0.5f;   // filter scalars (Hz, s, 0..1)
};

// ---- analysis (same code for factory map building and user imports) ----
namespace analysis
{
    constexpr int numFeatures = 45;
    struct Result { std::vector<float> f; float freq = 0, length = 0, drum = 0; bool ok = false; };
    Result analyse (const juce::AudioBuffer<float>& audio, double sampleRate);
}

struct Filter
{
    juce::String text;
    std::array<bool, kNumTypes> types;
    float freqLo = 0.0f, freqHi = 1.0f;      // normalised (log 50 Hz .. 12 kHz)
    float lenLo = 0.0f, lenHi = 1.0f;        // normalised (log 20 ms .. 3 s)
    float drumLo = 0.0f, drumHi = 1.0f;
    bool favouritesOnly = false;
    bool userOnly = false, factoryOnly = false;
    Filter() { types.fill (true); }
    bool isDefault() const;
};

float normFreq (float hz);
float normLength (float s);

class Library
{
public:
    Library();
    ~Library();

    bool isLoaded() const { return ! samples.empty(); }
    juce::File getResourcesDir() const { return resources; }
    int size() const { return (int) samples.size(); }
    const SampleInfo& info (int i) const { return samples[(size_t) i]; }
    int indexOf (const juce::String& id) const;
    int indexOfFile (const juce::File&) const;

    // Loads (and caches) the audio. Message thread. nullptr if unreadable.
    std::shared_ptr<const SampleData> get (int index);
    static std::shared_ptr<const SampleData> loadFile (const juce::File&);

    bool passes (int index, const Filter&) const;
    std::vector<int> similar (int anchor, const Filter&, int k) const;          // nearest first, anchor first
    int randomOfType (int type, const Filter&, juce::Random&) const;            // -1 if none
    float distance (int a, int b) const;
    // Nearest library sounds to an analysed external sound (beatbox, slices); also reports its guessed type and map spot.
    struct Match { std::vector<int> nearest; int type = kPerc; float x = 0.5f, y = 0.5f; };
    Match match (const analysis::Result&, const Filter&, int k) const;

    // favourites + user folders (persisted in ~/Library/Application Support/Aae3/user.xml)
    bool isFavourite (int i) const { return favourites.count (samples[(size_t) i].id) > 0; }
    void setFavourite (int i, bool);
    juce::StringArray getUserFolders() const { return userFolders; }
    void addUserFolder (const juce::File&);
    void removeUserFolder (const juce::String&);
    // Scans user folders on a background thread; new samples appear via callAsync. progress 0..1 or -1 when idle.
    void rescanUserFolders();
    float scanProgress() const { return progress.load(); }
    int changeCount() const { return changes.load(); }   // bumps whenever the sample list changes

    // Set by tests / tools: analyse + place one external file the same way imports do.
    int addUserFile (const juce::File&, const analysis::Result&);

    // stats used to standardise raw features
    std::vector<float> standardise (const std::vector<float>& raw) const;

    static juce::File findResourcesDir();
    static void setResourcesOverride (const juce::File& f);

private:
    bool loadIndex (const juce::File& json);
    void loadUserSettings();
    void saveUserSettings() const;
    void loadUserCache();
    void saveUserCache() const;
    void place (SampleInfo&) const;

    juce::File resources;
    std::vector<SampleInfo> samples;
    std::map<juce::String, int> byId;
    std::map<juce::String, std::shared_ptr<const SampleData>> cache;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::vector<float> mean, stdev, weight;
    std::set<juce::String> favourites;
    juce::StringArray userFolders;
    std::map<juce::String, std::pair<juce::int64, analysis::Result>> userCache;   // path -> (mtime, analysis)
    std::atomic<float> progress { -1.0f };
    std::atomic<int> changes { 0 };

    class Scanner;
    std::unique_ptr<Scanner> scanner;
    JUCE_DECLARE_NON_COPYABLE (Library)
};
} // namespace engine
