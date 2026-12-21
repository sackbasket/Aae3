#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace engine;

static juce::AudioParameterFloatAttributes floatAttrs (const FloatSpec& s)
{
    const juce::String unit (s.unit);
    const int dec = s.decimals;
    const float mn = s.min;
    const juce::String id (s.id);
    return juce::AudioParameterFloatAttributes()
        .withLabel (unit)
        .withStringFromValueFunction ([unit, dec, mn, id] (float v, int)
        {
            if (unit == "dB" && v <= mn + 0.05f && mn <= -59.0f) return juce::String ("-inf dB");
            if (unit == "Hz" && v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
            if (id == "pan") return std::abs (v) < 0.5f ? juce::String ("C") : juce::String (std::abs (v), 0) + (v < 0 ? " L" : " R");
            if (id == "cut") return std::abs (v) < 0.5f ? juce::String ("Off") : (v < 0 ? "LP " : "HP ") + juce::String (std::abs (v), 0);
            if (id == "decay" && v >= 1999.0f) return juce::String ("Off");
            return juce::String (v, dec) + (unit.isEmpty() ? "" : " " + unit);
        });
}

juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addFloat = [&] (const juce::String& id, const juce::String& name, const FloatSpec& s)
    {
        juce::NormalisableRange<float> range (s.min, s.max);
        if (s.skewCentre > s.min && s.skewCentre < s.max) range.setSkewForCentre (s.skewCentre);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, s.def, floatAttrs (s)));
    };
    for (int sl = 0; sl < numSlots; ++sl)
    {
        const juce::String pre = "Slot " + juce::String (sl + 1) + " ";
        for (auto& s : slotFloatSpecs()) addFloat (slotId (sl, s.id), pre + s.name, s);
        for (auto& s : slotChoiceSpecs())
        {
            const int def = (juce::String (s.id) == "group" && (sl == 3 || sl == 4)) ? 1 : s.def;
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { slotId (sl, s.id), 1 }, pre + s.name, s.items, def));
        }
        for (auto& s : slotBoolSpecs())
            layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { slotId (sl, s.id), 1 }, pre + s.name, s.def));
    }
    for (auto& s : globalFloatSpecs()) addFloat (s.id, s.name, s);
    for (auto& s : globalChoiceSpecs())
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { s.id, 1 }, s.name, s.items, s.def));
    for (auto& s : globalBoolSpecs())
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { s.id, 1 }, s.name, s.def));
    return layout;
}

juce::AudioProcessor::BusesProperties PluginProcessor::makeBuses()
{
    auto b = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < numSlots; ++i) b = b.withOutput ("Slot " + juce::String (i + 1), juce::AudioChannelSet::stereo(), false);
    return b;
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (makeBuses()), apvts (*this, nullptr, "State", createLayout())
{
    for (int s = 0; s < numSlots; ++s)
    {
        for (size_t k = 0; k < slotFloatSpecs().size(); ++k) pc[(size_t) s].f[k] = apvts.getRawParameterValue (slotId (s, slotFloatSpecs()[k].id));
        for (size_t k = 0; k < slotChoiceSpecs().size(); ++k) pc[(size_t) s].c[k] = apvts.getRawParameterValue (slotId (s, slotChoiceSpecs()[k].id));
        for (size_t k = 0; k < slotBoolSpecs().size(); ++k) pc[(size_t) s].b[k] = apvts.getRawParameterValue (slotId (s, slotBoolSpecs()[k].id));
    }
    blockEvents.reserve (256);
    startTimer (60);
    loadPresets();
    if (! presets.empty()) loadPreset (0);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
    {
        const auto& s = l.outputBuses.getReference (i);
        if (! s.isDisabled() && s != juce::AudioChannelSet::stereo()) return false;
    }
    return l.inputBuses.isEmpty() || l.getMainInputChannelSet().isDisabled();
}

void PluginProcessor::prepareToPlay (double sr, int bs)
{
    engine.prepare (sr, bs);
    audioSeqVersion = 0;
}

void PluginProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void PluginProcessor::resetSlotParams (int s, bool keepMute)
{
    for (auto& f : slotFloatSpecs())
        if (auto* p = apvts.getParameter (slotId (s, f.id))) p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& c : slotChoiceSpecs())
        if (auto* p = apvts.getParameter (slotId (s, c.id))) p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& b : slotBoolSpecs())
    {
        if (keepMute && juce::String (b.id) == "mute") continue;
        if (auto* p = apvts.getParameter (slotId (s, b.id))) p->setValueNotifyingHost (p->getDefaultValue());
    }
}

void PluginProcessor::pushParamsToEngine (Engine& e) const
{
    for (int s = 0; s < numSlots; ++s)
    {
        const auto& c = pc[(size_t) s];
        auto& p = e.slot[s];
        p.volDb = c.f[0]->load(); p.pan = c.f[1]->load() / 100.0f; p.haas = c.f[2]->load() / 100.0f;
        p.pitch = c.f[3]->load(); p.spread = c.f[4]->load(); p.tone = c.f[5]->load() / 100.0f; p.cut = c.f[6]->load() / 100.0f;
        p.transient = c.f[7]->load() / 100.0f; p.hold = c.f[8]->load() / 100.0f; p.decayMs = c.f[9]->load() >= 1999.0f ? 1.0e7f : c.f[9]->load();
        p.start = c.f[10]->load() / 100.0f; p.end = c.f[11]->load() / 100.0f;
        p.fadeIn = c.f[12]->load() / 100.0f; p.fadeOut = c.f[13]->load() / 100.0f;
        p.velSens = c.f[14]->load() / 100.0f; p.velStart = c.f[15]->load() / 100.0f;
        p.sendA = c.f[16]->load() / 100.0f; p.sendB = c.f[17]->load() / 100.0f;
        p.stereo = (int) c.c[0]->load(); p.mono = (int) c.c[1]->load(); p.group = (int) c.c[2]->load(); p.output = (int) c.c[3]->load();
        p.mute = c.b[0]->load() > 0.5f; p.solo = c.b[1]->load() > 0.5f; p.reverse = c.b[2]->load() > 0.5f; p.phase = c.b[3]->load() > 0.5f;
    }
    auto& g = e.global;
    g.kitDb = value ("kit_level"); g.kitPitch = value ("kit_pitch");
    g.fxType[0] = (int) value ("fxa_type"); g.fxType[1] = (int) value ("fxb_type");
    g.fxLength[0] = value ("fxa_len") / 100.0f; g.fxLength[1] = value ("fxb_len") / 100.0f;
    g.fxTone[0] = value ("fxa_tone") / 100.0f; g.fxTone[1] = value ("fxb_tone") / 100.0f;
    g.fxLevel[0] = value ("fxa_level") / 100.0f; g.fxLevel[1] = value ("fxb_level") / 100.0f;
    g.crunchType = (int) value ("crunch_type"); g.crunch = value ("crunch") / 100.0f;
    g.hpHz = value ("hp"); g.lpHz = value ("lp"); g.steep = value ("steep") > 0.5f; g.clip = value ("softclip") > 0.5f;
    g.masterDb = value ("master");
    g.groove = (int) value ("groove"); g.grooveAmount = value ("groove_amt") / 100.0f;
    g.accent = { value ("acc1") / 100.0f, value ("acc2") / 100.0f, value ("acc3") / 100.0f, value ("acc4") / 100.0f };
    g.pattern = (int) value ("pattern"); g.chain = (int) value ("chain");
    g.play = value ("play") > 0.5f;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    if (seqVersion.load() != audioSeqVersion)
    {
        const juce::SpinLock::ScopedTryLockType lock (seqLock);
        if (lock.isLocked()) { engine.setSeq (seqModel); audioSeqVersion = seqVersion.load(); }
    }
    pushParamsToEngine (engine);

    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm()) { t.bpm = *b; hostSync.store (true); }
            if (auto q = pos->getPpqPosition()) t.ppq = *q; else t.hostPlaying = false;
        }
    lastBpm = t.bpm;

    blockEvents.clear();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const int s = note - 36;
            if (s >= 0 && s < numSlots) blockEvents.push_back ({ m.samplePosition, s, msg.getFloatVelocity() });
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.allNotesOff();
    }
    midi.clear();
    {
        const auto scope = uiFifo.read (uiFifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) blockEvents.push_back (uiEvents[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) blockEvents.push_back (uiEvents[(size_t) (scope.startIndex2 + i)]);
    }

    auto main = getBusBuffer (buffer, false, 0);
    float* auxL[numSlots] {}; float* auxR[numSlots] {};
    bool anyAux = false;
    for (int s = 0; s < numSlots; ++s)
        if (auto* bus = getBus (false, s + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2)
        {
            auto ab = getBusBuffer (buffer, false, s + 1);
            auxL[s] = ab.getWritePointer (0); auxR[s] = ab.getWritePointer (1);
            anyAux = true;
        }
    engine.process (t, blockEvents.data(), (int) blockEvents.size(), main.getWritePointer (0), main.getWritePointer (1),
                    anyAux ? auxL : nullptr, anyAux ? auxR : nullptr, n);
}

// ---------------------------------------------------------------------------
void PluginProcessor::editSeq (const std::function<void (SeqData&)>& fn)
{
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        fn (seqModel);
    }
    ++seqVersion;
    ++modelVersion;
}

juce::String PluginProcessor::getSlotSampleName (int s) const
{
    const int i = getSlotSample (s);
    if (i < 0) return slotSampleId[(size_t) s].isEmpty() ? juce::String ("empty") : juce::String ("missing");
    return library->info (i).name;
}

bool PluginProcessor::setSlotSample (int s, int idx, bool aud)
{
    if (s < 0 || s >= numSlots) return false;
    auto d = library->get (idx);
    if (d == nullptr) return false;
    if (region[(size_t) s].on) clearRegion (s);
    morphState[(size_t) s] = {};
    engine.setSlotSample (s, d);
    slotSampleId[(size_t) s] = library->info (idx).id;
    ++modelVersion;
    if (aud) audition (s);
    return true;
}

bool PluginProcessor::setSlotSampleFromFile (int s, const juce::File& f)
{
    int idx = library->indexOfFile (f);
    if (idx < 0)
    {
        auto d = Library::loadFile (f);
        if (d == nullptr) return false;
        idx = library->addUserFile (f, analysis::analyse (d->audio, d->sampleRate));
    }
    if (idx < 0 || ! setSlotSample (s, idx, true)) return false;
    refreshSimilar (s, Filter());
    return true;
}

void PluginProcessor::refreshSimilar (int s, const Filter& f)
{
    similarList[(size_t) s] = library->similar (getSlotSample (s), f, 15);
    similarPos[(size_t) s] = 0;
    ++modelVersion;
}

void PluginProcessor::stepSimilar (int s, int delta, const Filter& f)
{
    if (sampleLock[(size_t) s]) return;
    auto& l = similarList[(size_t) s];
    if (l.size() < 2 || (getSlotSample (s) != l[(size_t) similarPos[(size_t) s]])) refreshSimilar (s, f);
    if (l.size() < 2) return;
    const int m = (int) l.size();
    similarPos[(size_t) s] = ((similarPos[(size_t) s] + delta) % m + m) % m;
    setSlotSample (s, l[(size_t) similarPos[(size_t) s]], false);
}

void PluginProcessor::stepKitSimilar (int delta, const Filter& f)
{
    for (int s = 0; s < numSlots; ++s) stepSimilar (s, delta, f);
}

void PluginProcessor::takeSnapshot()
{
    playgroundSnap.seq = seqModel;
    playgroundSnap.kit = slotSampleId;
    playgroundSnap.valid = true;
}

void PluginProcessor::restoreSnapshot()
{
    if (! playgroundSnap.valid) return;
    editSeq ([&] (SeqData& d) { d = playgroundSnap.seq; });
    for (int s = 0; s < numSlots; ++s)
    {
        const int idx = library->indexOf (playgroundSnap.kit[(size_t) s]);
        if (idx >= 0) setSlotSample (s, idx);
    }
    playgroundSnap.valid = false;
    ++modelVersion;
}

void PluginProcessor::audition (int s, float vel)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiEvents[(size_t) scope.startIndex1] = { 0, s, vel };
    else if (scope.blockSize2 > 0) uiEvents[(size_t) scope.startIndex2] = { 0, s, vel };
}

// ---------------------------------------------------------------------------
void PluginProcessor::loadPresets()
{
    auto f = library->getResourcesDir().getChildFile ("presets.json");
    auto v = juce::JSON::parse (f);
    auto* arr = v["presets"].getArray();
    if (arr == nullptr) return;
    const auto gn = grooveNames();
    for (auto& p : *arr)
    {
        Preset pr;
        pr.name = p["name"].toString();
        pr.bpm = (double) p["bpm"];
        pr.groove = std::max (0, gn.indexOf (p["groove"].toString()));
        pr.grooveAmount = (float) (double) p["grooveAmount"];
        if (auto* a = p["accent"].getArray()) for (int i = 0; i < 4 && i < a->size(); ++i) pr.accent[(size_t) i] = (float) (double) (*a)[i];
        if (auto* k = p["kit"].getArray()) for (int i = 0; i < numSlots && i < k->size(); ++i) pr.kit[(size_t) i] = (*k)[i].toString();
        if (auto* l = p["lanes"].getArray())
            for (int i = 0; i < numSlots && i < l->size(); ++i)
            {
                pr.seq.pat[0][(size_t) i] = SeqData::fromString ((*l)[i]["A"].toString().toStdString());
                pr.seq.pat[1][(size_t) i] = SeqData::fromString ((*l)[i]["B"].toString().toStdString());
            }
        if (auto* o = p["params"].getDynamicObject()) pr.params = o->getProperties();
        presets.push_back (std::move (pr));
    }
}

void PluginProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    // Mute survives everything; a locked lane keeps sound, pattern and its settings.
    for (int s = 0; s < numSlots; ++s)
        if (! laneLocked (s)) resetSlotParams (s, true);
    for (auto& f : globalFloatSpecs())
        if (juce::String (f.id) != "master")
            if (auto* p = apvts.getParameter (f.id)) p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& c : globalChoiceSpecs())
        if (auto* p = apvts.getParameter (c.id)) p->setValueNotifyingHost (p->getDefaultValue());
    setParam ("steep", 0); setParam ("softclip", 1);
    setParam ("groove", (float) pr.groove);
    setParam ("groove_amt", pr.grooveAmount * 100.0f);
    for (int i = 0; i < 4; ++i) setParam ("acc" + juce::String (i + 1), pr.accent[(size_t) i] * 100.0f);
    setParam ("chain", 2.0f);
    for (auto& kv : pr.params)
    {
        const auto key = kv.name.toString();
        if (key.length() > 2 && key[0] == 's' && juce::CharacterFunctions::isDigit (key[1]))
        {
            const int sl = key.substring (1).getIntValue() - 1;
            if (sl >= 0 && sl < numSlots && (laneLocked (sl) || key.endsWith ("_mute"))) continue;
        }
        setParam (key, (float) (double) kv.value);
    }

    editSeq ([&] (SeqData& d)
    {
        for (int s = 0; s < numSlots; ++s)
        {
            if (laneLocked (s) || beatLock[(size_t) s]) continue;
            d.pat[0][(size_t) s] = pr.seq.pat[0][(size_t) s];
            d.pat[1][(size_t) s] = pr.seq.pat[1][(size_t) s];
            d.lane[(size_t) s] = LaneSettings();
        }
    });
    for (int s = 0; s < numSlots; ++s)
        if (! sampleLock[(size_t) s] && ! laneLocked (s))
        {
            const int idx = library->indexOf (pr.kit[(size_t) s]);
            if (idx >= 0) setSlotSample (s, idx);
            refreshSimilar (s, Filter());
        }
    currentPreset = index;
    presetName = pr.name;
    ++modelVersion;
}

void PluginProcessor::generateLane (int s, bool newSound)
{
    if (s < 0 || s >= numSlots || laneLocked (s)) return;
    auto& rnd = juce::Random::getSystemRandom();
    const int idx = getSlotSample (s);
    const int type = idx >= 0 ? (int) library->info (idx).type : 0;
    // rough density per drum family; kick/snare sparse and on the beat, hats busy
    float density = 0.28f; bool backbeat = false;
    switch (type) { case 0: density = 0.22f; break;
                    case 1: case 2: density = 0.16f; backbeat = true; break;
                    case 3: density = 0.6f; break; case 4: density = 0.14f; break;
                    case 5: density = 0.12f; break; default: break; }
    const int pat = (int) value ("pattern");
    editSeq ([&] (SeqData& d)
    {
        auto& lane = d.pat[(size_t) juce::jlimit (0, numPatterns - 1, pat)][(size_t) s];
        for (int i = 0; i < numSteps; ++i)
        {
            float p = density + (i % 4 == 0 ? 0.25f : (i % 2 == 0 ? 0.08f : -0.05f));
            if (backbeat) p = (i == 4 || i == 12) ? 0.9f : density * 0.5f;
            lane[(size_t) i] = rnd.nextFloat() < p ? Step { 0.4f + 0.6f * rnd.nextFloat(), rnd.nextFloat() < 0.05f ? 2 + rnd.nextInt (3) : 0 } : Step {};
        }
    });
    if (newSound) { stepSimilar (s, rnd.nextBool() ? 1 : -1, filter); audition (s); }
}

void PluginProcessor::generateAll()
{
    randomPreset();   // keeps locked lanes and mute states (see loadPreset)
}

void PluginProcessor::randomPreset()
{
    if (presets.size() < 2) return;
    int i;
    do i = juce::Random::getSystemRandom().nextInt ((int) presets.size()); while (i == currentPreset);
    loadPreset (i);
}

// ---------------------------------------------------------------------------
juce::File PluginProcessor::writeMidiFile() const
{
    const int chain = (int) value ("chain");
    const int bars = chainBars (chain);
    const int sel = (int) value ("pattern");
    const int tpq = 960;
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / std::max (20.0, lastBpm))), 0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    const auto& gl = grooves();
    const int gGlobal = (int) value ("groove");
    const float aGlobal = value ("groove_amt") / 100.0f;
    const std::array<float, 4> acc { value ("acc1") / 100.0f, value ("acc2") / 100.0f, value ("acc3") / 100.0f, value ("acc4") / 100.0f };
    for (int bar = 0; bar < bars; ++bar)
    {
        const int p = patternForBar (bar, chain, sel);
        for (int l = 0; l < numSlots; ++l)
        {
            const auto& ls = seqModel.lane[(size_t) l];
            const int gt = ls.individualGroove ? ls.grooveType : gGlobal;
            const float ga = ls.individualGroove ? ls.grooveAmount : aGlobal;
            const int len = std::clamp (ls.length, 1, numSteps);
            for (int gs = 0; gs < numSteps; ++gs)
            {
                const int st = len >= numSteps ? gs : (bar * 16 + gs) % len;
                const auto& step = seqModel.pat[(size_t) p][(size_t) l][(size_t) st];
                if (step.vel <= 0) continue;
                if (step.prob < 0.999f && hash01 ((unsigned) l * 7919u + (unsigned) (bar * 16 + gs), 17u) >= step.prob) continue;
                const int hits = step.roll >= 2 ? step.roll : 1;
                const double t0 = bar * 16 + gs + ls.nudge + ga * gl[(size_t) gt].timing[gs];
                float vel = std::clamp (step.vel * (1.0f + ga * (gl[(size_t) gt].vel[gs] - 1.0f)), 0.0f, 1.0f);
                if (ls.accent) vel = std::clamp (vel * std::pow (10.0f, accentDb (acc, gs) / 20.0f), 0.0f, 1.0f);
                for (int h = 0; h < hits; ++h)
                {
                    const double tt = std::max (0.0, t0 + (double) h / hits);
                    const double tick = tt * tpq / 4.0;
                    const auto v = (juce::uint8) std::clamp ((int) std::round (vel * 127.0f), 1, 127);
                    track.addEvent (juce::MidiMessage::noteOn (10, 36 + l, v), tick);
                    track.addEvent (juce::MidiMessage::noteOff (10, 36 + l), tick + tpq / 4.0 / hits * 0.9);
                }
            }
        }
    }
    track.updateMatchedPairs();
    track.sort();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (track);
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Aae3").getChildFile (presetName.replaceCharacters ("/\\:", "---") + " beat.mid");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::FileOutputStream os (f);
    mf.writeTo (os);
    return f;
}

juce::File PluginProcessor::writeWavFile (int bars)
{
    auto e = std::make_unique<Engine>();
    pushParamsToEngine (*e);
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        e->setSeq (seqModel);
    }
    for (int s = 0; s < numSlots; ++s) e->setSlotSample (s, engine.getSlotSample (s));
    const double rate = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    juce::AudioBuffer<float> out;
    e->renderBars (bars, std::max (20.0, lastBpm), out, rate);
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Aae3").getChildFile (presetName.replaceCharacters ("/\\:", "---") + " beat.wav");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (f));
    if (auto* w = wav.createWriterFor (os.get(), rate, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }
    return f;
}

// ---------------------------------------------------------------------------
static juce::String laneToString (const std::array<Step, numSteps>& st)
{
    juce::StringArray a;
    for (auto& s : st) a.add (juce::String (s.vel, 3) + (s.roll >= 2 ? "r" + juce::String (s.roll) : juce::String()) + (s.prob < 0.999f ? "p" + juce::String (s.prob, 2) : juce::String()));
    return a.joinIntoString (",");
}

static std::array<Step, numSteps> laneFromString (const juce::String& str)
{
    std::array<Step, numSteps> st {};
    auto toks = juce::StringArray::fromTokens (str, ",", "");
    for (int i = 0; i < numSteps && i < toks.size(); ++i)
    {
        st[(size_t) i].vel = juce::jlimit (0.0f, 1.0f, toks[i].upToFirstOccurrenceOf ("r", false, false).upToFirstOccurrenceOf ("p", false, false).getFloatValue());
        if (toks[i].contains ("r")) st[(size_t) i].roll = toks[i].fromFirstOccurrenceOf ("r", false, false).upToFirstOccurrenceOf ("p", false, false).getIntValue();
        if (toks[i].contains ("p")) st[(size_t) i].prob = juce::jlimit (0.0f, 1.0f, toks[i].fromFirstOccurrenceOf ("p", false, false).getFloatValue());
    }
    return st;
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiScale", uiScale.load(), nullptr);
    state.removeChild (state.getChildWithName ("Model"), nullptr);
    juce::ValueTree m ("Model");
    m.setProperty ("preset", presetName, nullptr);
    m.setProperty ("presetIndex", currentPreset, nullptr);
    m.setProperty ("selected", selectedSlot, nullptr);
    m.setProperty ("page", page, nullptr);
    for (int s = 0; s < numSlots; ++s)
    {
        juce::ValueTree l ("Lane");
        l.setProperty ("sample", slotSampleId[(size_t) s], nullptr);
        l.setProperty ("sampleLock", sampleLock[(size_t) s], nullptr);
        l.setProperty ("beatLock", beatLock[(size_t) s], nullptr);
        const auto& ls = seqModel.lane[(size_t) s];
        for (int p = 0; p < numPatterns; ++p) l.setProperty (juce::String::charToString ((juce::juce_wchar) ('A' + p)), laneToString (seqModel.pat[(size_t) p][(size_t) s]), nullptr);
        l.setProperty ("length", ls.length, nullptr);
        if (region[(size_t) s].on)
        {
            juce::StringArray ids;
            for (int i : region[(size_t) s].items) ids.add (library->info (i).id);
            l.setProperty ("region", ids.joinIntoString ("|"), nullptr);
            l.setProperty ("regionMode", region[(size_t) s].mode, nullptr);
        }
        if (morphState[(size_t) s].on)
        {
            const auto& ms = morphState[(size_t) s];
            l.setProperty ("morph", ms.id[0] + "|" + ms.id[1] + "|" + ms.id[2], nullptr);
            l.setProperty ("morphW", juce::String (ms.w[0]) + "," + juce::String (ms.w[1]) + "," + juce::String (ms.w[2]), nullptr);
            l.setProperty ("morphMode", ms.mode, nullptr);
        }
        l.setProperty ("nudge", ls.nudge, nullptr);
        l.setProperty ("indiv", ls.individualGroove, nullptr);
        l.setProperty ("gtype", ls.grooveType, nullptr);
        l.setProperty ("gamt", ls.grooveAmount, nullptr);
        l.setProperty ("accent", ls.accent, nullptr);
        m.appendChild (l, nullptr);
    }
    state.appendChild (m, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void PluginProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto vt = juce::ValueTree::fromXml (*xml);
    uiScale.store ((float) (double) vt.getProperty ("uiScale", 1.0));
    auto m = vt.getChildWithName ("Model");
    vt.removeChild (m, nullptr);
    apvts.replaceState (vt);
    if (! m.isValid()) return;
    presetName = m.getProperty ("preset", "Init").toString();
    currentPreset = (int) m.getProperty ("presetIndex", -1);
    selectedSlot = juce::jlimit (0, numSlots - 1, (int) m.getProperty ("selected", 0));
    page = (int) m.getProperty ("page", 0);
    editSeq ([&] (SeqData& d)
    {
        for (int s = 0; s < numSlots && s < m.getNumChildren(); ++s)
        {
            auto l = m.getChild (s);
            for (int p = 0; p < numPatterns; ++p) d.pat[(size_t) p][(size_t) s] = laneFromString (l.getProperty (juce::String::charToString ((juce::juce_wchar) ('A' + p))).toString());
            auto& ls = d.lane[(size_t) s];
            ls.nudge = (float) l.getProperty ("nudge", 0.0f);
            ls.individualGroove = (bool) l.getProperty ("indiv", false);
            ls.grooveType = (int) l.getProperty ("gtype", 0);
            ls.grooveAmount = (float) l.getProperty ("gamt", 0.5f);
            ls.accent = (bool) l.getProperty ("accent", true);
            ls.length = juce::jlimit (1, numSteps, (int) l.getProperty ("length", numSteps));
        }
    });
    for (int s = 0; s < numSlots && s < m.getNumChildren(); ++s)
    {
        auto l = m.getChild (s);
        sampleLock[(size_t) s] = (bool) l.getProperty ("sampleLock", false);
        beatLock[(size_t) s] = (bool) l.getProperty ("beatLock", false);
        const auto id = l.getProperty ("sample").toString();
        int idx = library->indexOf (id);
        if (idx < 0 && id.startsWith ("user:"))
        {
            const juce::File f (id.fromFirstOccurrenceOf ("user:", false, false));
            if (auto d = Library::loadFile (f)) idx = library->addUserFile (f, analysis::analyse (d->audio, d->sampleRate));
        }
        if (idx >= 0) setSlotSample (s, idx);
        else { slotSampleId[(size_t) s] = id; engine.setSlotSample (s, nullptr); }
        refreshSimilar (s, Filter());
        if (const auto rg = l.getProperty ("region").toString(); rg.isNotEmpty())
        {
            std::vector<int> items;
            for (auto& id : juce::StringArray::fromTokens (rg, "|", ""))
            {
                int i = library->indexOf (id);
                if (i < 0 && id.startsWith ("user:")) { const juce::File f (id.fromFirstOccurrenceOf ("user:", false, false)); if (auto d = Library::loadFile (f)) i = library->addUserFile (f, analysis::analyse (d->audio, d->sampleRate)); }
                if (i >= 0) items.push_back (i);
            }
            if (! items.empty()) setRegion (s, items, (int) l.getProperty ("regionMode", 0));
        }
        if (const auto mo = l.getProperty ("morph").toString(); mo.isNotEmpty())
        {
            auto ids = juce::StringArray::fromTokens (mo, "|", "");
            auto ws = juce::StringArray::fromTokens (l.getProperty ("morphW").toString(), ",", "");
            std::array<juce::String, 3> id3; std::array<float, 3> w3 { 1, 0, 0 };
            for (int k = 0; k < 3; ++k) { if (k < ids.size()) id3[(size_t) k] = ids[k]; if (k < ws.size()) w3[(size_t) k] = ws[k].getFloatValue(); }
            setMorph (s, id3, w3, (int) l.getProperty ("morphMode", 0));
        }
    }
    ++modelVersion;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() { return new PluginEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }

// ===========================================================================
// Region step-picking
void PluginProcessor::setRegion (int s, const std::vector<int>& idx, int mode)
{
    if (s < 0 || s >= numSlots) return;
    auto r = std::make_shared<engine::Region>();
    r->mode = mode;
    for (int i : idx) if (auto d = library->get (i)) r->items.push_back (d);
    region[(size_t) s].items = idx;
    region[(size_t) s].mode = mode;
    region[(size_t) s].on = ! r->items.empty();
    engine.setRegion (s, r->items.empty() ? nullptr : std::shared_ptr<const engine::Region> (r));
    ++modelVersion;
}

void PluginProcessor::setRegionMode (int s, int mode) { if (region[(size_t) s].on) setRegion (s, region[(size_t) s].items, mode); }

void PluginProcessor::clearRegion (int s)
{
    region[(size_t) s] = {};
    engine.setRegion (s, nullptr);
    ++modelVersion;
}

// Morph
void PluginProcessor::setMorph (int s, const std::array<juce::String, 3>& ids, const std::array<float, 3>& w, int mode)
{
    std::vector<std::shared_ptr<const engine::SampleData>> parts;
    std::vector<float> ws;
    for (size_t i = 0; i < 3; ++i)
    {
        const int idx = library->indexOf (ids[i]);
        parts.push_back (idx >= 0 ? library->get (idx) : nullptr);
        ws.push_back (w[i]);
    }
    auto baked = engine::tools::morph (parts, ws, mode);
    if (baked == nullptr) return;
    morphState[(size_t) s] = { ids, w, mode, true };
    engine.setSlotSample (s, baked);
    ++modelVersion;
}

void PluginProcessor::morphFromParams()
{
    const std::array<float, 3> w { value ("morph_a") / 100.0f, value ("morph_b") / 100.0f, value ("morph_c") / 100.0f };
    for (int s = 0; s < numSlots; ++s)
    {
        auto& m = morphState[(size_t) s];
        if (! m.on) continue;
        if (std::abs (m.w[0] - w[0]) + std::abs (m.w[1] - w[1]) + std::abs (m.w[2] - w[2]) < 0.004f) continue;
        setMorph (s, m.id, w, m.mode);
    }
}

void PluginProcessor::clearMorph (int s)
{
    morphState[(size_t) s] = {};
    if (auto d = library->get (getSlotSample (s))) engine.setSlotSample (s, d);
    ++modelVersion;
}

// ---------------------------------------------------------------------------
// Loops and beatbox
bool PluginProcessor::loadRecording (const juce::File& f, bool asLoop)
{
    auto d = Library::loadFile (f);
    if (d == nullptr || d->audio.getNumSamples() < 512) return false;
    recording = {};
    recording.name = f.getFileNameWithoutExtension();
    recording.data = std::make_shared<engine::SampleData> (*d);
    recording.isLoop = asLoop;
    recording.sensitivity = asLoop ? 0.55f : 0.6f;
    resliceRecording (recording.sensitivity, false, 8);
    ++modelVersion;
    return true;
}

void PluginProcessor::resliceRecording (float sens, bool byGrid, int div)
{
    if (recording.data == nullptr) return;
    recording.sensitivity = sens;
    const double bpm = std::max (20.0, lastBpm);
    const double barLen = 4.0 * 60.0 / bpm * recording.data->sampleRate;
    const int bars = std::max (1, (int) std::round (recording.data->audio.getNumSamples() / barLen));
    recording.bounds = byGrid ? engine::tools::sliceByGrid (*recording.data, bpm, div, bars) : engine::tools::sliceByHits (*recording.data, sens);
    // analyse every slice once: its type tells us which lane it belongs to
    recordingMatches.clear();
    for (size_t i = 0; i + 1 < recording.bounds.size(); ++i)
    {
        auto sl = engine::tools::cut (*recording.data, recording.bounds[i], std::min (recording.bounds[i + 1], recording.bounds[i] + (int) (recording.data->sampleRate * 1.5)));
        auto r = analysis::analyse (sl->audio, sl->sampleRate);
        recordingMatches.push_back (r.ok ? library->match (r, Filter(), 12) : Library::Match());
    }
    ++modelVersion;
}

juce::String PluginProcessor::applyRecording (bool buildKit, bool buildBeat, bool useSlices, bool fitToHost, bool shuffle)
{
    if (recording.data == nullptr || recording.bounds.size() < 2) return "Nothing to slice";
    const int n = (int) recording.bounds.size() - 1;
    const double sr = recording.data->sampleRate;
    const double total = (double) recording.data->audio.getNumSamples();
    auto& rnd = juce::Random::getSystemRandom();
    // which lane takes which slice: lanes already holding that drum type, else a free unlocked lane
    std::array<int, kNumTypes> laneOfType; laneOfType.fill (-1);
    std::array<bool, numSlots> used {};
    for (int l = 0; l < numSlots; ++l)
    {
        const int idx = getSlotSample (l);
        if (idx >= 0 && ! laneLocked (l) && laneOfType[(size_t) library->info (idx).type] < 0) laneOfType[(size_t) library->info (idx).type] = l;
    }
    std::vector<int> laneForSlice ((size_t) n, -1);
    int counts[kNumTypes] = {};
    for (int i = 0; i < n; ++i)
    {
        const int t = recordingMatches[(size_t) i].type;
        ++counts[t];
        int l = laneOfType[(size_t) t];
        if (l < 0)
            for (int c = 0; c < numSlots; ++c) if (! laneLocked (c) && ! used[(size_t) c] && std::none_of (laneOfType.begin(), laneOfType.end(), [c] (int v) { return v == c; })) { l = c; laneOfType[(size_t) t] = c; break; }
        if (l >= 0) { laneForSlice[(size_t) i] = l; used[(size_t) l] = true; }
    }
    const double bpm = std::max (20.0, lastBpm);
    const double barLen = 4.0 * 60.0 / bpm * sr;
    const int bars = fitToHost ? std::max (1, (int) std::round (total / barLen)) : 1;
    const double stepLen = (fitToHost ? barLen : total) / 16.0 * (fitToHost ? 1.0 : 1.0);
    const int pat = juce::jlimit (0, numPatterns - 1, (int) value ("pattern"));
    std::array<std::vector<int>, numSlots> laneSlices;
    for (int i = 0; i < n; ++i) if (laneForSlice[(size_t) i] >= 0) laneSlices[(size_t) laneForSlice[(size_t) i]].push_back (i);

    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Aae3").getChildFile ("Slices");
    dir.createDirectory();
    for (int l = 0; l < numSlots; ++l)
    {
        if (laneLocked (l) || laneSlices[(size_t) l].empty()) continue;
        if (buildKit)
        {
            if (useSlices)
            {
                // slices become real user samples (so they show up on the map and survive a reload)
                std::vector<int> items;
                for (int si : laneSlices[(size_t) l])
                {
                    auto sl = engine::tools::cut (*recording.data, recording.bounds[(size_t) si], std::min (recording.bounds[(size_t) si + 1], recording.bounds[(size_t) si] + (int) (sr * 1.5)));
                    auto file = dir.getChildFile (recording.name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-") + "_" + juce::String (si + 1).paddedLeft ('0', 2) + ".wav");
                    file.deleteFile();
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (file));
                    if (auto* w = wav.createWriterFor (os.get(), sl->sampleRate, (unsigned) sl->audio.getNumChannels(), 24, {}, 0))
                    {
                        os.release();
                        std::unique_ptr<juce::AudioFormatWriter> writer (w);
                        writer->writeFromAudioSampleBuffer (sl->audio, 0, sl->audio.getNumSamples());
                    }
                    int idx = library->indexOfFile (file);
                    if (idx < 0) idx = library->addUserFile (file, analysis::analyse (sl->audio, sl->sampleRate));
                    if (idx >= 0) items.push_back (idx);
                }
                if (! items.empty())
                {
                    setSlotSample (l, items.front(), false);
                    if (items.size() > 1) setRegion (l, items, 3); else clearRegion (l);
                }
            }
            else
            {
                const auto& m = recordingMatches[(size_t) laneSlices[(size_t) l].front()];
                if (! m.nearest.empty())
                {
                    setSlotSample (l, m.nearest.front(), false);
                    if (laneSlices[(size_t) l].size() > 1) clearRegion (l);
                }
            }
            refreshSimilar (l, Filter());
        }
        if (buildBeat)
        {
            editSeq ([&] (SeqData& d)
            {
                d.pat[(size_t) pat][(size_t) l] = {};
                for (int si : laneSlices[(size_t) l])
                {
                    double pos = recording.bounds[(size_t) si] / stepLen;
                    int st = (int) std::lround (pos) % 16;
                    if (shuffle) st = (st + rnd.nextInt (3) - 1 + 16) % 16;
                    // velocity from the slice's loudness
                    float peak = 0;
                    const int a = recording.bounds[(size_t) si], b = std::min (recording.bounds[(size_t) si + 1], a + (int) (sr * 0.08));
                    for (int c = 0; c < recording.data->audio.getNumChannels(); ++c) peak = std::max (peak, recording.data->audio.getMagnitude (c, a, std::max (1, b - a)));
                    auto& stp = d.pat[(size_t) pat][(size_t) l][(size_t) st];
                    stp.vel = juce::jlimit (0.3f, 1.0f, 0.25f + peak * 1.4f);
                }
            });
        }
    }
    (void) bars;
    juce::StringArray parts;
    for (int t = 0; t < kNumTypes; ++t) if (counts[t] > 0) parts.add (juce::String (counts[t]) + " " + juce::String (typeLabel (t)).toLowerCase());
    ++modelVersion;
    return juce::String (n) + " hits: " + parts.joinIntoString (", ");
}
