// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SampleKit.h"
#include "KitData.h"

// ------------------------------------------------------------------ kit
const KitRegion* SampleKit::find (int key, int vel) const
{
    for (auto& r : regions)
        if (key >= r.lokey && key <= r.hikey && vel >= r.lovel && vel <= r.hivel) return &r;
    return nullptr;
}

bool SampleKit::hasKey (int key) const
{
    for (auto& r : regions) if (key >= r.lokey && key <= r.hikey) return true;
    return false;
}

static int noteNumber (const juce::String& v)
{
    if (v.containsOnly ("0123456789")) return v.getIntValue();
    // note names like c4, f#2 (SFZ: c4 = 60)
    static const char* names[] = { "c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b" };
    auto s = v.toLowerCase();
    for (int n = 11; n >= 0; --n)
        if (s.startsWith (names[n]) && (s.length() > (int) strlen (names[n])))
        {
            const auto rest = s.substring ((int) strlen (names[n]));
            if (rest.containsOnly ("-0123456789")) return juce::jlimit (0, 127, (rest.getIntValue() + 1) * 12 + n);
        }
    return -1;
}

std::unique_ptr<SampleKit> SampleKit::fromSfz (const juce::String& text,
                                               const std::function<std::unique_ptr<KitSample> (const juce::String&)>& loadSample)
{
    auto kit = std::make_unique<SampleKit>();
    std::map<juce::String, const KitSample*> cache;
    juce::StringPairArray group, region;
    enum { none, inGroup, inRegion } where = none;

    auto flushRegion = [&]
    {
        if (where != inRegion) return;
        juce::StringPairArray o = group;
        for (auto& k : region.getAllKeys()) o.set (k, region[k]);
        const auto path = o["sample"].replaceCharacter ('\\', '/');
        if (path.isEmpty()) return;
        const KitSample* smp = nullptr;
        if (auto it = cache.find (path); it != cache.end()) smp = it->second;
        else if (auto loaded = loadSample (path)) { smp = loaded.get(); kit->samples.push_back (std::move (loaded)); cache[path] = smp; }
        else cache[path] = nullptr;
        if (smp == nullptr) return;
        KitRegion r;
        r.sample = smp;
        if (o.containsKey ("key")) r.lokey = r.hikey = noteNumber (o["key"]);
        if (o.containsKey ("lokey")) r.lokey = noteNumber (o["lokey"]);
        if (o.containsKey ("hikey")) r.hikey = noteNumber (o["hikey"]);
        if (o.containsKey ("lovel")) r.lovel = o["lovel"].getIntValue();
        if (o.containsKey ("hivel")) r.hivel = o["hivel"].getIntValue();
        r.pan = juce::jlimit (-1.0f, 1.0f, o["pan"].getFloatValue() / 100.0f);
        r.gain = juce::Decibels::decibelsToGain (o["volume"].getFloatValue());
        r.group = o["group"].getIntValue();
        r.offBy = o.containsKey ("off_by") ? o["off_by"].getIntValue() : o["offby"].getIntValue();
        if (r.lokey >= 0 && r.hikey >= 0) kit->regions.push_back (r);
    };

    for (auto line : juce::StringArray::fromLines (text))
    {
        const int c = line.indexOf ("//");
        if (c >= 0) line = line.substring (0, c);
        auto tokens = juce::StringArray::fromTokens (line, " \t", "");
        tokens.removeEmptyStrings();
        for (int i = 0; i < tokens.size(); ++i)
        {
            const auto& t = tokens[i];
            if (t.startsWithChar ('<'))
            {
                flushRegion();
                region.clear();
                if (t == "<group>") { group.clear(); where = inGroup; }
                else if (t == "<region>") where = inRegion;
                else { where = none; group.clear(); }        // <control>, <global> etc.: ignored
                continue;
            }
            const int eq = t.indexOfChar ('=');
            if (eq <= 0) continue;
            auto key = t.substring (0, eq), val = t.substring (eq + 1);
            if (key == "sample")   // a sample path may contain spaces: it runs to the next opcode
                while (i + 1 < tokens.size() && ! tokens[i + 1].containsChar ('=') && ! tokens[i + 1].startsWithChar ('<'))
                    val << " " << tokens[++i];
            (where == inRegion ? region : group).set (key, val);
        }
    }
    flushRegion();
    return kit;
}

// ------------------------------------------------------------------ built-in kits
namespace
{
struct KitInfo { const char* name; const char* sfz; };
const KitInfo builtIn[] = { { "Black Pearl", "Black_Pearl_5pc.sfz" }, { "Red Zeppelin", "Red_Zeppelin_5pc.sfz" } };

const char* findResource (const juce::String& originalName, int& size)
{
    for (int i = 0; i < KitData::namedResourceListSize; ++i)
        if (originalName == KitData::originalFilenames[i]) return KitData::getNamedResource (KitData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

std::unique_ptr<KitSample> decodeFlac (const juce::String& path)
{
    int size = 0;
    const char* data = findResource (path.fromLastOccurrenceOf ("/", false, false), size);
    if (data == nullptr) return {};
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (data, (size_t) size, false), true));
    if (r == nullptr || r->lengthInSamples <= 0) return {};
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    auto s = std::make_unique<KitSample>();
    s->rate = r->sampleRate;
    s->data.resize ((size_t) b.getNumSamples());
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        float v = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch) v += b.getSample (ch, i);
        v /= (float) b.getNumChannels();
        s->peak = juce::jmax (s->peak, std::abs (v));
        s->data[(size_t) i] = (int16_t) juce::jlimit (-32767, 32767, (int) std::lround (v * 32767.0f));
    }
    return s;
}

std::mutex& lock() { static std::mutex m; return m; }
std::map<juce::String, std::unique_ptr<SampleKit>>& loaded() { static std::map<juce::String, std::unique_ptr<SampleKit>> m; return m; }
}

namespace Kits
{
const juce::StringArray& names()
{
    static const juce::StringArray n { "Black Pearl", "Red Zeppelin", classic };
    return n;
}

juce::String describe (const juce::String& name)
{
    if (name == "Black Pearl") return "Pearl kit with Sabian cymbals. AVL Drumkits by Glen MacArthur, CC BY-SA 3.0";
    if (name == "Red Zeppelin") return "Ludwig kit with Zildjian cymbals. AVL Drumkits by Glen MacArthur, CC BY-SA 3.0";
    return "RiffForge's original synthesized drums";
}

const SampleKit* get (const juce::String& name)
{
    const KitInfo* info = nullptr;
    for (auto& k : builtIn) if (name == k.name) info = &k;
    if (info == nullptr) return nullptr;
    std::lock_guard<std::mutex> g (lock());
    auto& m = loaded();
    if (auto it = m.find (name); it != m.end()) return it->second.get();
    int size = 0;
    const char* sfz = findResource (info->sfz, size);
    if (sfz == nullptr) return nullptr;
    auto kit = SampleKit::fromSfz (juce::String::fromUTF8 (sfz, size), decodeFlac);
    kit->name = name;
    kit->credit = describe (name);
    // Level match: the kits are recorded hot; bring them to about the classic kit's loudness.
    kit->trim = name == "Black Pearl" ? 0.42f : 0.5f;        // measured: Rock/Funk/Metal/Ballad within ~1 dB of classic
    auto* raw = kit.get();
    m[name] = std::move (kit);
    return raw;
}

void preloadInBackground()
{
    juce::Thread::launch ([] { for (auto& k : builtIn) get (k.name); });
}
}
