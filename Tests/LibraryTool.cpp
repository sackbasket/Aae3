// Analyses every sample in Resources/Library/library.json with the plug-in's own
// feature extractor and writes the raw features to a JSON file for tools/make_map.py.
//   LibraryTool <Resources/Library> <features.json>
#include "../Source/dsp/Library.h"

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("usage: LibraryTool <libraryDir> <out.json>"); return 1; }
    juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    auto idx = juce::JSON::parse (dir.getChildFile ("library.json"));
    auto* arr = idx["samples"].getArray();
    if (arr == nullptr) { std::puts ("no library.json"); return 1; }
    juce::DynamicObject::Ptr out = new juce::DynamicObject();
    int done = 0;
    for (auto& s : *arr)
    {
        auto d = engine::Library::loadFile (dir.getChildFile (s["file"].toString()));
        if (d == nullptr) { std::printf ("cannot read %s\n", s["file"].toString().toRawUTF8()); continue; }
        auto r = engine::analysis::analyse (d->audio, d->sampleRate);
        if (! r.ok) { std::printf ("analysis failed %s\n", s["id"].toString().toRawUTF8()); continue; }
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        juce::Array<juce::var> f;
        for (float v : r.f) f.add (v);
        o->setProperty ("feat", f);
        o->setProperty ("freq", r.freq);
        o->setProperty ("len", r.length);
        o->setProperty ("drum", r.drum);
        out->setProperty (s["id"].toString(), juce::var (o.get()));
        ++done;
    }
    juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).replaceWithText (juce::JSON::toString (juce::var (out.get())));
    std::printf ("analysed %d samples\n", done);
    return 0;
}
