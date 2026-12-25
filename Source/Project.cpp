// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Project.h"
#include "KitLibrary.h"
#include "SampleKit.h"
#include "Tone3000.h"
#include "DrumPatterns.h"
#include "Drums.h"

static const char* laneKeys[] = { "crash", "ride", "ohh", "chh", "tom", "snare", "kick" };

juce::String newId()
{
    static juce::Random rng;
    return juce::String::toHexString (rng.nextInt64()).substring (0, 10);
}

bool Project::switchVersion (int i)
{
    if (i < 0 || i >= (int) versions.size()) return false;
    std::swap (versions[(size_t) i].song, song);
    std::swap (versions[(size_t) i].name, versionName);
    return true;
}

void Project::removeFromSongs (const juce::String& riffId)
{
    auto drop = [&] (std::vector<SongBlock>& blocks)
    {
        blocks.erase (std::remove_if (blocks.begin(), blocks.end(), [&] (auto& b) { return b.riffId == riffId; }), blocks.end());
    };
    drop (song);
    for (auto& v : versions) drop (v.song);
}

std::set<juce::String> Project::takesUsed (const juce::StringArray* only) const
{
    std::set<juce::String> used;
    std::vector<juce::String> todo;
    for (auto& r : riffs)
        if (only == nullptr || only->contains (r.id))
            for (auto& id : r.takes) if (id.isNotEmpty()) todo.push_back (id);
    while (! todo.empty())
    {
        const auto id = todo.back(); todo.pop_back();
        if (! used.insert (id).second) continue;
        if (auto c = comps.find (id); c != comps.end())
            for (auto& pc : c->second) todo.push_back (pc.take);
        if (auto x = stretches.find (id); x != stretches.end()) todo.push_back (x->second.from);
    }
    return used;
}

Riff* Project::findRiff (const juce::String& id)
{
    for (auto& r : riffs) if (r.id == id) return &r;
    return nullptr;
}
const Riff* Project::findRiff (const juce::String& id) const
{
    for (auto& r : riffs) if (r.id == id) return &r;
    return nullptr;
}

std::vector<juce::String> Project::songSegments() const
{
    std::vector<juce::String> v;
    for (auto& b : song)
        if (findRiff (b.riffId))
            for (int i = 0; i < b.repeats; ++i) v.push_back (b.riffId);
    return v;
}

double Project::songSeconds() const
{
    double t = 0;
    for (auto& id : songSegments()) t += riffSeconds (*findRiff (id));
    return t;
}

Riff Project::makeRiff (const juce::String& n, const Riff* like) const
{
    Riff r; r.id = newId(); r.name = n; r.bars = 4; r.bpm = bpm; r.beatsPerBar = beatsPerBar; r.drums = defaultDrums (beatsPerBar);
    r.fxOff = true;   // RIFF FX off until it's switched on (its lane shows then)
    if (like != nullptr)
    {
        // like RiffWorks, a new riff starts empty (its layers aren't copied)
        r.drumVolume = like->drumVolume; r.drumMute = like->drumMute; r.drumSolo = like->drumSolo;
        r.bassVolume = like->bassVolume; r.bassMute = like->bassMute; r.bassSolo = like->bassSolo;
        r.rack = like->rack;
    }
    r.takes.assign (r.names.size(), {});
    r.mix.resize (r.names.size());
    normalise (r);
    return r;
}

Riff Project::duplicateRiff (const Riff& from, const juce::String& n) const
{
    Riff r = from;   // layers, takes (the audio is shared and never changed in place), mix, drums, bass, tone
    r.id = newId();
    r.name = n;
    r.colour = -1;   // (the colour of the place it goes to, as before)
    r.slot = -1;     // (the slot after the riff before it)
    return r;
}

std::vector<int> Project::riffSlots() const
{
    std::vector<int> s;
    int last = -1;
    for (auto& r : riffs) { last = r.slot >= 0 ? juce::jmax (r.slot, last + 1) : last + 1; s.push_back (last); }
    return s;
}

int Project::riffAtSlot (int slot) const
{
    const auto s = riffSlots();
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == slot) return (int) i;
    return -1;
}

int Project::lastRiffSlot() const
{
    const auto s = riffSlots();
    return s.empty() ? -1 : s.back();
}

bool Project::moveRiff (int from, int toSlot)
{
    if (from < 0 || from >= (int) riffs.size() || toSlot < 0) return false;
    const auto slots = riffSlots();
    if (slots[(size_t) from] == toSlot) return false;
    for (size_t i = 0; i < riffs.size(); ++i)
    {   // every riff keeps its place and colour from now on
        riffs[i].slot = slots[i];
        if (riffs[i].colour < 0) riffs[i].colour = slots[i] % 6;
    }
    auto moving = riffs[(size_t) from];
    riffs.erase (riffs.begin() + from);
    auto taken = [this] (int s) { return std::any_of (riffs.begin(), riffs.end(), [s] (const Riff& r) { return r.slot == s; }); };
    if (taken (toSlot))
    {   // make room: that riff and the ones right after it move along by one, up to the next free slot
        int end = toSlot;
        while (taken (end)) ++end;
        for (auto& r : riffs) if (r.slot >= toSlot && r.slot < end) ++r.slot;
    }
    moving.slot = toSlot;
    riffs.push_back (moving);
    std::stable_sort (riffs.begin(), riffs.end(), [] (const Riff& a, const Riff& b) { return a.slot < b.slot; });
    return true;
}

bool Project::sortRiffs (RiffSort how)
{
    const auto slots = riffSlots();
    std::vector<size_t> order (riffs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    if (how == RiffSort::byName)
        std::stable_sort (order.begin(), order.end(), [this] (size_t a, size_t b)
                          { return riffs[a].name.trim().compareNatural (riffs[b].name.trim()) < 0; });
    else if (how == RiffSort::bySong)
    {
        std::map<juce::String, int> first;
        for (int i = 0; i < (int) song.size(); ++i) first.emplace (song[(size_t) i].riffId, i);   // (keeps the first)
        auto place = [&] (size_t i) { auto f = first.find (riffs[i].id); return f == first.end() ? INT_MAX : f->second; };
        std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return place (a) < place (b); });
    }
    bool moved = false;
    for (size_t k = 0; k < order.size(); ++k) moved = moved || order[k] != k || slots[k] != (int) k;
    if (! moved) return false;
    std::vector<Riff> sorted;
    sorted.reserve (riffs.size());
    for (size_t k = 0; k < order.size(); ++k)
    {
        auto r = riffs[order[k]];
        if (r.colour < 0) r.colour = slots[order[k]] % 6;   // (the colour it has now goes with it)
        r.slot = (int) k;
        sorted.push_back (std::move (r));
    }
    riffs = std::move (sorted);
    return true;
}

void Project::normalise (Riff& r)
{
    const size_t n = juce::jmin ((size_t) kMaxLayers, juce::jmax (r.names.size(), r.takes.size(), r.mix.size()));
    r.names.resize (n); r.takes.resize (n); r.mix.resize (n);
    for (size_t i = 0; i < n; ++i)
        if (r.names[i].isEmpty()) r.names[i] = "Layer " + juce::String ((int) i + 1);
}

void Project::normalise()
{
    for (auto& r : riffs) normalise (r);
}

juce::String Project::nextLayerName (const Riff& r)
{
    for (int n = r.numLayers() + 1;; ++n)
    {
        const auto name = "Layer " + juce::String (n);
        if (std::find (r.names.begin(), r.names.end(), name) == r.names.end()) return name;
    }
}

int Project::addLayer (Riff& r, const juce::String& name)
{
    if (r.numLayers() >= kMaxLayers) return -1;
    r.names.push_back (name.isNotEmpty() ? name : nextLayerName (r));
    r.takes.emplace_back();
    r.mix.emplace_back();
    return r.numLayers() - 1;
}

int Project::addTakeLayer (Riff& riff, int fromLayer, int takeNumber, const juce::String& takeId, bool mute)
{
    if (fromLayer < 0 || fromLayer >= riff.numLayers()) return -1;
    const auto base = riff.names[(size_t) fromLayer];
    auto name = base + " Take " + juce::String (takeNumber);
    for (int n = 2; std::find (riff.names.begin(), riff.names.end(), name) != riff.names.end(); ++n)
        name = base + " Take " + juce::String (takeNumber) + " (" + juce::String (n) + ")";
    const int i = addLayer (riff, name);
    if (i < 0) return -1;
    riff.takes[(size_t) i] = takeId;
    auto& m = riff.mix[(size_t) i];
    m = riff.mix[(size_t) fromLayer];
    m.mute = mute; m.solo = false;
    return i;
}

void Project::removeLayer (Riff& r, int index)
{
    if (index < 0 || index >= r.numLayers()) return;
    r.names.erase (r.names.begin() + index);
    r.takes.erase (r.takes.begin() + index);
    r.mix.erase (r.mix.begin() + index);
}

int Project::copyFxByName (const Riff& from, int layer, Riff& to)
{
    if (layer < 0 || layer >= from.numLayers()) return 0;
    const auto& name = from.names[(size_t) layer];
    int n = 0;
    for (int i = 0; i < to.numLayers(); ++i)
        if (to.names[(size_t) i] == name && ! (&to == &from && i == layer)) { to.mix[(size_t) i].fx = from.mix[(size_t) layer].fx; ++n; }
    return n;
}

float Envelope::at (double beat) const
{
    if (points.empty()) return 1.0f;
    if (beat <= points.front().beat) return points.front().gain;
    if (beat >= points.back().beat) return points.back().gain;
    const auto it = std::upper_bound (points.begin(), points.end(), beat, [] (double b, const EnvPoint& p) { return b < p.beat; });
    const auto& b = *it; const auto& a = *(it - 1);
    const double span = b.beat - a.beat;
    return span <= 0 ? b.gain : a.gain + (float) ((beat - a.beat) / span) * (b.gain - a.gain);
}

void Envelope::add (double beat, float gain)
{
    beat = juce::jmax (0.0, beat); gain = juce::jlimit (0.0f, 1.0f, gain);
    for (auto& p : points) if (std::abs (p.beat - beat) < 1.0e-6) { p.gain = gain; return; }
    points.insert (std::upper_bound (points.begin(), points.end(), beat, [] (double b, const EnvPoint& p) { return b < p.beat; }), { beat, gain });
}

void Envelope::silence (double from, double to, double fade)
{
    if (to <= from) return;
    fade = juce::jmin (fade, (to - from) * 0.25);
    // the level just outside the section stays as it was
    const float before = at (from - fade), after = at (to + fade);
    const bool wasEmpty = points.empty();
    points.erase (std::remove_if (points.begin(), points.end(), [&] (const EnvPoint& p) { return p.beat > from - fade && p.beat < to + fade; }), points.end());
    if (from - fade > 0 || ! wasEmpty) add (juce::jmax (0.0, from - fade), before);
    add (from, 0.0f); add (to, 0.0f);
    add (to + fade, after);
}

void Project::copyMixByName (const Riff& from, Riff& to)
{
    std::map<juce::String, int> seen;
    for (int i = 0; i < to.numLayers(); ++i)
    {
        const int nth = seen[to.names[(size_t) i]]++;
        const auto icon = to.mix[(size_t) i].icon;
        const auto fx = to.mix[(size_t) i].fx;   // (FX have their own COPY TO ALL RIFFS: copyFxByName)
        const auto plugins = to.mix[(size_t) i].plugins;   // (and a layer's plugins stay its own)
        const auto env = to.mix[(size_t) i].env;   // (an envelope belongs to its riff: the parts differ)
        for (int k = 0, n = 0; k < from.numLayers(); ++k)
            if (from.names[(size_t) k] == to.names[(size_t) i] && n++ == nth)
            {
                to.mix[(size_t) i] = from.mix[(size_t) k];
                to.mix[(size_t) i].icon = icon; to.mix[(size_t) i].fx = fx; to.mix[(size_t) i].plugins = plugins; to.mix[(size_t) i].env = env;
                break;
            }
    }
}

juce::int64 Project::audioBytes() const
{
    juce::int64 n = 0;
    for (auto& [id, t] : takes)
    {
        if (t.audio) n += (juce::int64) t.audio->getNumChannels() * t.audio->getNumSamples() * (juce::int64) sizeof (float);
        if (t.dry) n += (juce::int64) t.dry->getNumChannels() * t.dry->getNumSamples() * (juce::int64) sizeof (float);
    }
    return n;
}

double Project::nativeRate() const
{
    std::map<int, int> count;
    for (auto& id : takesUsed())
        if (auto t = takes.find (id); t != takes.end() && t->second.audio && t->second.sampleRate > 0) ++count[(int) std::lround (t->second.sampleRate)];
    int best = 48000, n = 0;
    for (auto [rate, c] : count) if (c > n) { best = rate; n = c; }
    return (double) best;
}

Project Project::withDryTakes() const
{
    Project p = *this;
    for (auto it = p.takes.begin(); it != p.takes.end();)
    {
        auto& t = it->second;
        if (t.dry == nullptr) { it = p.takes.erase (it); continue; }
        auto st = std::make_shared<juce::AudioBuffer<float>> (2, t.dry->getNumSamples());
        for (int c = 0; c < 2; ++c) st->copyFrom (c, 0, *t.dry, 0, 0, t.dry->getNumSamples());
        t.audio = st;
        ++it;
    }
    for (auto& r : p.riffs)
        for (auto& m : r.mix) { m.volume = 1.0f; m.pan = 0.0f; }
    return p;
}

juce::StringArray Project::layerNamesInSong() const
{
    juce::StringArray out;
    for (auto& id : songSegments())
        if (auto* r = findRiff (id))
            for (auto& n : r->names) out.addIfNotAlreadyThere (n);
    return out;
}

Project Project::createDefault()
{
    Project p;
    p.riffs = { p.makeRiff ("Riff 1") };
    p.song.clear();
    return p;
}

Project Project::createDemo()
{
    Project p;
    auto verse = p.makeRiff ("Verse");
    auto chorus = p.makeRiff ("Chorus");
    for (auto* r : { &verse, &chorus })
    {
        r->names.clear();
        for (int i = 0; i < 8; ++i)
            r->names.push_back (i == 0 ? juce::String ("Rhythm") : i == 1 ? juce::String ("Lead") : "Track " + juce::String (i + 1));
        r->takes.assign (8, {}); r->mix.assign (8, {});
    }
    chorus.drums.style = "Hard Rock";
    setPatternFromStyle (chorus.drums, "Hard Rock", p.beatsPerBar * 4);
    p.riffs = { verse, chorus };
    p.song = { { verse.id, 2 }, { chorus.id, 2 }, { verse.id, 1 }, { chorus.id, 2 } };
    return p;
}

// ---------------------------------------------------------------- JSON
// A tempo as saved: a whole number when it is one (so files stay as they were), else to 0.01.
static juce::var bpmVar (double bpm)
{
    const double b = Project::clampBpm (bpm);
    return b == std::round (b) ? juce::var ((int) b) : juce::var (b);
}

static juce::var drumsToVar (const DrumPart& d)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("enabled", d.enabled); o->setProperty ("style", d.style); o->setProperty ("swing", d.swing);
    o->setProperty ("unit", d.unit); o->setProperty ("crashOnStart", d.crashOnStart); o->setProperty ("fill", d.fill);
    o->setProperty ("patternId", d.patternId); o->setProperty ("genre", d.genre); o->setProperty ("bars", d.bars);
    o->setProperty ("intensity", d.intensity);
    if (d.variation > 0) o->setProperty ("variation", d.variation);
    if (d.part.isNotEmpty()) o->setProperty ("part", d.part);
    if (d.wholeRiff) o->setProperty ("wholeRiff", true);
    auto* pat = new juce::DynamicObject();
    for (int l = 0; l < Lane::count; ++l)
    {
        juce::Array<juce::var> a;
        for (auto v : d.pattern[(size_t) l]) a.add ((int) v);
        pat->setProperty (laneKeys[l], a);
    }
    o->setProperty ("pattern", pat);
    return o;
}

// The Virtual Bassist's part: notes as [step, length, pitch, velocity].
static juce::var bassToVar (const Riff& r)
{
    auto* o = new juce::DynamicObject();
    const auto& b = r.bass;
    o->setProperty ("enabled", b.enabled); o->setProperty ("style", b.style); o->setProperty ("bars", b.bars);
    o->setProperty ("stepsPerBar", b.stepsPerBar);
    juce::Array<juce::var> notes;
    for (auto& n : b.notes) notes.add (juce::Array<juce::var> { n.step, n.length, n.pitch, (int) n.velocity });
    o->setProperty ("notes", notes);
    o->setProperty ("volume", r.bassVolume); o->setProperty ("mute", r.bassMute); o->setProperty ("solo", r.bassSolo);
    return juce::var (o);
}

static void bassFromVar (Riff& r, const juce::var& v)
{
    if (! v.isObject()) return;   // songs from before 2.0: no bass
    auto& b = r.bass;
    b.enabled = v.getProperty ("enabled", false);
    b.style = v.getProperty ("style", "").toString();
    b.bars = juce::jlimit (1, 8, (int) v.getProperty ("bars", 1));
    b.stepsPerBar = juce::jlimit (4, 64, (int) v.getProperty ("stepsPerBar", r.beatsPerBar * 4));
    b.notes.clear();
    if (auto* a = v["notes"].getArray())
        for (auto& n : *a)
        {
            BassNote x;
            x.step = juce::jlimit (0, b.length() - 1, (int) n[0]);
            x.length = juce::jlimit (1, b.length() - x.step, (int) n[1]);
            x.pitch = juce::jlimit (12, 72, (int) n[2]);
            x.velocity = (uint8_t) juce::jlimit (1, 127, (int) n[3]);
            b.notes.push_back (x);
        }
    r.bassVolume = juce::jlimit (0.0f, 1.2f, (float) (double) v.getProperty ("volume", 0.8));
    r.bassMute = v.getProperty ("mute", false); r.bassSolo = v.getProperty ("solo", false);
}

static DrumPart drumsFromVar (const juce::var& v, int steps)
{
    DrumPart d = defaultDrums (steps / 4);
    if (! v.isObject()) return d;
    d.enabled = v.getProperty ("enabled", true);
    d.style = v.getProperty ("style", "Rock").toString();
    d.swing = (float) (double) v.getProperty ("swing", 0.0);
    d.unit = (int) v.getProperty ("unit", 16);
    d.crashOnStart = v.getProperty ("crashOnStart", true);
    d.fill = v.getProperty ("fill", false);
    // from 1.9.5: patterns can be 1, 2 or 4 bars long and have ghost notes; from 2.3.1 the whole riff
    d.bars = juce::jlimit (1, 64, (int) v.getProperty ("bars", 1));
    d.wholeRiff = v.getProperty ("wholeRiff", false);
    d.intensity = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("intensity", 0.5));
    d.variation = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("variation", 0.0));
    d.part = v.getProperty ("part", {}).toString();
    d.patternId = v.getProperty ("patternId", {}).toString();
    d.genre = v.getProperty ("genre", {}).toString();
    if (d.patternId.isEmpty() && d.style != "Custom") d.patternId = "rf:" + d.style.toLowerCase().replace (" ", "-");
    if (d.genre.isEmpty()) if (auto p = DrumPatterns::get().findByName (d.style)) d.genre = p->genre;
    auto pat = v["pattern"];
    int stored = 0;
    for (int l = 0; l < Lane::count; ++l)
        if (auto* a = pat[laneKeys[l]].getArray()) stored = juce::jmax (stored, a->size());
    const int oldSpb = stored > 0 && stored % d.bars == 0 ? stored / d.bars : steps;
    for (int l = 0; l < Lane::count; ++l)
    {
        auto& p = d.pattern[(size_t) l];
        p.assign ((size_t) (oldSpb * d.bars), 0);
        if (auto* a = pat[laneKeys[l]].getArray())
            for (int i = 0; i < (int) p.size() && i < a->size(); ++i) p[(size_t) i] = (uint8_t) juce::jlimit (0, 3, (int) (*a)[i]);
    }
    resizePattern (d, steps);
    return d;
}

// a list of plugins (a layer's, the drums', the bass's) in the file, and back (each gets an id for this session)
static juce::var pluginsVar (const std::vector<PluginSlotState>& list)
{
    juce::Array<juce::var> a;
    for (auto& s : list)
    {
        auto* so = new juce::DynamicObject();
        so->setProperty ("description", s.descriptionXml); so->setProperty ("name", s.name);
        so->setProperty ("state", s.stateBase64); so->setProperty ("bypassed", s.bypassed);
        a.add (so);
    }
    return a;
}

static std::vector<PluginSlotState> pluginsFrom (const juce::var& v)
{
    std::vector<PluginSlotState> out;
    if (auto* a = v.getArray())
        for (auto& sv : *a) out.push_back ({ sv["description"].toString(), sv["name"].toString(), sv["state"].toString(), (bool) sv["bypassed"], newId() });
    return out;
}

// 2.4.5: importedFrom as saved: its plain text values, and the import report card (a copy, up to 64 KB) (it's shown on a web page)
static juce::var cleanImportMark (const juce::var& v)
{
    auto* m = new juce::DynamicObject();
    if (auto* im = v.getDynamicObject())
        for (auto& kv : im->getProperties())
        {
            if (kv.value.isString()) m->setProperty (kv.name, kv.value.toString().substring (0, 200));
            else if (kv.name.toString() == "report" && kv.value.isObject())
                if (const auto text = juce::JSON::toString (kv.value, true); text.length() < 65536)
                    m->setProperty ("report", juce::JSON::parse (text));
        }
    return juce::var (m);
}

juce::var importMarkForSharing (const juce::var& v)
{
    if (! v.isObject()) return {};
    auto c = cleanImportMark (v);   // (a copy: the song's own mark is left alone)
    c.getDynamicObject()->removeProperty ("file");
    return c;
}

void prepareForSharing (Project& p)
{
    auto clean = [] (PluginSlotState& s)
    {
        auto xml = juce::parseXML (s.descriptionXml);
        if (xml == nullptr) { s.descriptionXml.clear(); return; }
        // (only VST2 and VST3 plugins are files; the other formats' ids, such as AudioUnit:..., stay)
        if (xml->getStringAttribute ("format").startsWith ("VST"))
            xml->setAttribute ("file", xml->getStringAttribute ("file").replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
        s.descriptionXml = xml->toString (juce::XmlElement::TextFormat().singleLine());
    };
    for (auto& s : p.plugins) clean (s);
    if (p.drumPlugin.descriptionXml.isNotEmpty()) clean (p.drumPlugin);
    for (auto& r : p.riffs) r.forEachPluginList ([&clean] (std::vector<PluginSlotState>& list) { for (auto& s : list) clean (s); });
    p.referenceFile.clear();
    p.importedFrom = importMarkForSharing (p.importedFrom);
    p.sharedId.clear();   // (the song it came from is sent as remix_of; a shared project gets an id of its own)
}

static juce::var projectToVar (const Project& p, const juce::StringArray* only)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "riffforge"); o->setProperty ("version", 3);   // 3: layers live in each riff (2.4.0)
    o->setProperty ("name", p.name); o->setProperty ("bpm", bpmVar (p.bpm)); o->setProperty ("beatsPerBar", p.beatsPerBar);
    o->setProperty ("drumKit", p.drumKit);
    o->setProperty ("bassInstrument", p.bassInstrument);
    o->setProperty ("drumRoom", p.drumRoom); o->setProperty ("drumRoomLevel", p.drumRoomLevel);
    if (! (p.songFx == FxStrip())) o->setProperty ("songFx", p.songFx.toVar());
    if (! p.songFxDrums) o->setProperty ("songFxDrums", false);
    if (! p.songFxBass) o->setProperty ("songFxBass", false);
    {   // comped takes' pieces
        auto* comps = new juce::DynamicObject();
        const auto used = p.takesUsed (only);
        for (auto& [id, pieces] : p.comps)
        {
            if (! used.count (id)) continue;
            juce::Array<juce::var> arr;
            for (auto& pc : pieces) arr.add (juce::Array<juce::var> { pc.take, (juce::int64) pc.start, (juce::int64) pc.end });
            comps->setProperty (id, arr);
        }
        if (comps->getProperties().size() > 0) o->setProperty ("comps", juce::var (comps));
        else delete comps;
        auto* str = new juce::DynamicObject();
        for (auto& [id, x] : p.stretches)
            if (used.count (id)) str->setProperty (id, juce::Array<juce::var> { x.from, x.ratio });
        if (str->getProperties().size() > 0) o->setProperty ("stretches", juce::var (str));
        else delete str;
    }
    if (p.referenceFile.isNotEmpty()) o->setProperty ("reference", p.referenceFile);
    o->setProperty ("metronome", p.metronome); o->setProperty ("countIn", p.countInBars > 0); o->setProperty ("countInBars", p.countInBars); o->setProperty ("loopTakes", p.loopTakes); o->setProperty ("loopMuteTakes", p.loopMuteTakes); o->setProperty ("latencyOffsetMs", p.latencyOffsetMs);
    // Mix, drum lane and tone are kept per riff. The song-level copies (from the first riff) are
    // only there so versions before 1.8.8 can still open the file.
    const Riff* first = p.riffs.empty() ? nullptr : &p.riffs.front();
    auto mixVar = [] (const LayerMix& m, const juce::String& name)
    {
        auto* to = new juce::DynamicObject();
        if (name.isNotEmpty()) to->setProperty ("name", name);
        to->setProperty ("volume", m.volume); to->setProperty ("pan", m.pan);
        to->setProperty ("mute", m.mute); to->setProperty ("solo", m.solo);
        return juce::var (to);
    };
    auto drumBusVar = [] (const Riff& r)
    {
        auto* db = new juce::DynamicObject();
        db->setProperty ("volume", r.drumVolume); db->setProperty ("mute", r.drumMute); db->setProperty ("solo", r.drumSolo);
        return juce::var (db);
    };
    // Versions before 2.4.0 had one list of layers for the whole song ("tracks", with each riff's
    // "takes" and "mix" in that order). So they can still open the file, it also has that view: every
    // layer name in the song (the second "Rhythm" in a riff is a different layer from the first).
    juce::StringArray allKeys, allNames;
    auto keysOf = [] (const Riff& r)
    {
        juce::StringArray keys;
        for (int i = 0; i < r.numLayers(); ++i)
        {
            int seen = 0;
            for (int k = 0; k < i; ++k) seen += r.names[(size_t) k] == r.names[(size_t) i];
            keys.add (r.names[(size_t) i] + "\n" + juce::String (seen));
        }
        return keys;
    };
    for (auto& r : p.riffs)
    {
        if (only && ! only->contains (r.id)) continue;
        const auto keys = keysOf (r);
        for (int i = 0; i < keys.size(); ++i)
            if (! allKeys.contains (keys[i])) { allKeys.add (keys[i]); allNames.add (r.names[(size_t) i]); }
    }
    juce::Array<juce::var> tracks;
    for (auto& n : allNames) tracks.add (mixVar (LayerMix(), n));
    o->setProperty ("tracks", tracks);
    if (first != nullptr) o->setProperty ("drumBus", drumBusVar (*first));
    juce::Array<juce::var> riffs;
    for (auto& r : p.riffs)
    {
        if (only && ! only->contains (r.id)) continue;
        auto* ro = new juce::DynamicObject();
        ro->setProperty ("id", r.id); ro->setProperty ("name", r.name); ro->setProperty ("bars", r.bars); ro->setProperty ("notes", r.notes);
        if (r.colour >= 0) ro->setProperty ("colour", r.colour);
        if (r.slot >= 0) ro->setProperty ("slot", r.slot);
        ro->setProperty ("bpm", bpmVar (r.bpm)); ro->setProperty ("beatsPerBar", r.beatsPerBar);
        if (r.beatUnit != 4) ro->setProperty ("beatUnit", r.beatUnit);   // (2.4.5: x/8, x/16; older versions read these as x/4)
        if (std::abs (r.gain - 1.0f) > 1.0e-6f) ro->setProperty ("gain", r.gain);   // (2.4.5: RIFF GAIN; older versions ignore it)
        ro->setProperty ("drums", drumsToVar (r.drums));
        juce::Array<juce::var> layers;
        for (int i = 0; i < r.numLayers(); ++i)
        {
            auto lv = mixVar (r.mix[(size_t) i], r.names[(size_t) i]);
            lv.getDynamicObject()->setProperty ("take", r.takes[(size_t) i].isEmpty() ? juce::var() : juce::var (r.takes[(size_t) i]));
            if (const auto& icon = r.mix[(size_t) i].icon; icon.isNotEmpty()) lv.getDynamicObject()->setProperty ("icon", icon);
            if (! (r.mix[(size_t) i].fx == FxStrip())) lv.getDynamicObject()->setProperty ("fx", r.mix[(size_t) i].fx.toVar());
            if (r.mix[(size_t) i].fxOff) lv.getDynamicObject()->setProperty ("fxOff", true);
            if (! r.mix[(size_t) i].plugins.empty())
            {   // the layer's own plugins (older versions ignore them)
                juce::Array<juce::var> lp;
                for (auto& s : r.mix[(size_t) i].plugins)
                {
                    auto* so = new juce::DynamicObject();
                    so->setProperty ("description", s.descriptionXml); so->setProperty ("name", s.name);
                    so->setProperty ("state", s.stateBase64); so->setProperty ("bypassed", s.bypassed);
                    lp.add (so);
                }
                lv.getDynamicObject()->setProperty ("plugins", lp);
            }
            if (const auto& env = r.mix[(size_t) i].env; env.active())
            {   // 2.4.5: [[beat, level], ...] (older versions ignore it)
                juce::Array<juce::var> pts;
                for (auto& pt : env.points) pts.add (juce::Array<juce::var> { pt.beat, pt.gain });
                lv.getDynamicObject()->setProperty ("env", pts);
            }
            layers.add (lv);
        }
        ro->setProperty ("layers", layers);
        {   // the view for versions before 2.4.0 (see "tracks" above)
            juce::Array<juce::var> takes, mix;
            const auto keys = keysOf (r);
            for (auto& key : allKeys)
            {
                const int i = keys.indexOf (key);
                takes.add (i < 0 || r.takes[(size_t) i].isEmpty() ? juce::var() : juce::var (r.takes[(size_t) i]));
                LayerMix m; if (i < 0) m.mute = true;
                mix.add (mixVar (i < 0 ? m : r.mix[(size_t) i], {}));
            }
            ro->setProperty ("takes", takes);
            ro->setProperty ("mix", mix);
        }
        ro->setProperty ("drumBus", drumBusVar (r));
        ro->setProperty ("bass", bassToVar (r));
        ro->setProperty ("rack", r.rack.toVar());
        if (! (r.fx == FxStrip())) ro->setProperty ("fx", r.fx.toVar());
        if (r.fxMute) ro->setProperty ("fxMute", true);
        if (! (r.drumFx == FxStrip())) ro->setProperty ("drumFx", r.drumFx.toVar());
        if (! (r.bassFx == FxStrip())) ro->setProperty ("bassFx", r.bassFx.toVar());
        if (r.drumFxOff) ro->setProperty ("drumFxOff", true);
        if (r.bassFxOff) ro->setProperty ("bassFxOff", true);
        if (! r.drumPlugins.empty()) ro->setProperty ("drumPlugins", pluginsVar (r.drumPlugins));
        if (! r.bassPlugins.empty()) ro->setProperty ("bassPlugins", pluginsVar (r.bassPlugins));
        if (! r.fxPlugins.empty()) ro->setProperty ("fxPlugins", pluginsVar (r.fxPlugins));
        if (! r.fxDrums || ! r.fxBass) ro->setProperty ("fxDrumsBass", r.fxDrums && r.fxBass);   // (versions before D and B: both, or neither)
        if (! r.fxDrums || ! r.fxBass) { ro->setProperty ("fxDrums", r.fxDrums); ro->setProperty ("fxBass", r.fxBass); }
        if (r.fxOff) ro->setProperty ("fxOff", true);
        riffs.add (ro);
    }
    o->setProperty ("riffs", riffs);
    juce::Array<juce::var> song;
    for (auto& b : p.song)
    {
        if (only && ! only->contains (b.riffId)) continue;
        auto* bo = new juce::DynamicObject();
        bo->setProperty ("riffId", b.riffId); bo->setProperty ("repeats", b.repeats);
        song.add (bo);
    }
    o->setProperty ("song", song);
    if (p.sharedId.isNotEmpty()) o->setProperty ("cloudForgeId", p.sharedId);
    if (p.importedFrom.isObject()) o->setProperty ("importedFrom", cleanImportMark (p.importedFrom));
    if (! p.versions.empty() || p.versionName != "Main")
    {   // 2.4.5: the other arrangements (older versions just play `song`)
        o->setProperty ("versionName", p.versionName);
        juce::Array<juce::var> vs;
        for (auto& v : p.versions)
        {
            juce::Array<juce::var> blocks;
            for (auto& b : v.song)
            {
                if (only && ! only->contains (b.riffId)) continue;
                blocks.add (juce::Array<juce::var> { b.riffId, b.repeats });
            }
            auto* vo = new juce::DynamicObject();
            vo->setProperty ("name", v.name);
            vo->setProperty ("song", blocks);
            vs.add (vo);
        }
        if (! vs.isEmpty()) o->setProperty ("versions", vs);
    }
    if (first != nullptr) o->setProperty ("rack", first->rack.toVar());
    juce::Array<juce::var> plugins;
    for (auto& s : p.plugins)
    {
        auto* so = new juce::DynamicObject();
        so->setProperty ("description", s.descriptionXml); so->setProperty ("name", s.name);
        so->setProperty ("state", s.stateBase64); so->setProperty ("bypassed", s.bypassed);
        plugins.add (so);
    }
    o->setProperty ("plugins", plugins);
    if (p.drumPlugin.descriptionXml.isNotEmpty())
    {
        auto* dp = new juce::DynamicObject();
        dp->setProperty ("description", p.drumPlugin.descriptionXml); dp->setProperty ("name", p.drumPlugin.name);
        dp->setProperty ("state", p.drumPlugin.stateBase64);
        o->setProperty ("drumPlugin", dp);
    }
    {
        const auto& m = p.drumNotes;
        auto* dn = new juce::DynamicObject();
        dn->setProperty ("kick", m.kick); dn->setProperty ("snare", m.snare); dn->setProperty ("hatClosed", m.hatClosed); dn->setProperty ("hatOpen", m.hatOpen);
        dn->setProperty ("ride", m.ride); dn->setProperty ("crash1", m.crash1); dn->setProperty ("crash2", m.crash2);
        dn->setProperty ("tomHigh", m.tomHigh); dn->setProperty ("tomMid", m.tomMid); dn->setProperty ("tomFloor", m.tomFloor);
        dn->setProperty ("channel", p.drumMidiChannel);
        o->setProperty ("drumNotes", dn);
    }
    return o;
}

static void projectFromVar (Project& p, const juce::var& v)
{
    p = Project::createDemo();   // sensible fallbacks for anything the file doesn't specify
    p.riffs.clear(); p.song.clear();
    p.loadedVersion = (int) v.getProperty ("version", 1);
    p.name = v.getProperty ("name", "Untitled Song").toString();
    p.bpm = Project::clampBpm ((double) v.getProperty ("bpm", 120));   // (2.4.0: to 0.01 BPM)
    p.beatsPerBar = juce::jlimit (1, 16, (int) v.getProperty ("beatsPerBar", 4));   // (2.4.0: 1 to 16, for RiffWorks songs; was 2 to 7)
    p.metronome = v.getProperty ("metronome", true);
    // Songs saved before the sampled kits keep the drums they were made with.
    p.drumKit = v.getProperty ("drumKit", "Classic").toString();
    p.bassInstrument = v.getProperty ("bassInstrument", "Growlybass Lite").toString();
    // Songs from before 1.9.5 had no room: they stay dry.
    p.drumRoom = v.getProperty ("drumRoom", "dry").toString();
    p.drumRoomLevel = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("drumRoomLevel", 0.35));
    p.songFx = FxStrip::fromVar (v["songFx"]);
    p.songFxDrums = (bool) v.getProperty ("songFxDrums", true);
    p.songFxBass = (bool) v.getProperty ("songFxBass", true);
    p.countInBars = v.hasProperty ("countInBars") ? juce::jlimit (0, 4, (int) v.getProperty ("countInBars", 1))
                                                  : ((bool) v.getProperty ("countIn", true) ? 1 : 0);   // before 2.1: on/off
    p.loopTakes = v.getProperty ("loopTakes", false);
    p.loopMuteTakes = v.getProperty ("loopMuteTakes", true);
    p.comps.clear();
    if (auto* comps = v["comps"].getDynamicObject())
        for (auto& prop : comps->getProperties())
            if (auto* arr = prop.value.getArray())
            {
                std::vector<CompPiece> pieces;
                for (auto& e : *arr)
                    if (auto* a = e.getArray(); a != nullptr && a->size() == 3)
                        pieces.push_back ({ (*a)[0].toString(), (juce::int64) (*a)[1], (juce::int64) (*a)[2] });
                p.comps[prop.name.toString()] = pieces;
            }
    p.stretches.clear();
    if (auto* str = v["stretches"].getDynamicObject())
        for (auto& prop : str->getProperties())
            if (auto* a = prop.value.getArray(); a != nullptr && a->size() == 2 && (double) (*a)[1] > 0)
                p.stretches[prop.name.toString()] = { (*a)[0].toString(), (double) (*a)[1] };
    p.latencyOffsetMs = (int) v.getProperty ("latencyOffsetMs", 0);
    p.referenceFile = v.getProperty ("reference", "").toString();
    // Before 2.4.0 the layers were the song's ("tracks"), and each riff had a take and a mix for each
    std::vector<juce::String> songNames;
    if (auto* a = v["tracks"].getArray())
        for (int i = 0; i < a->size(); ++i) songNames.push_back ((*a)[i].getProperty ("name", "Layer " + juce::String (i + 1)).toString());
    // Files before 1.8.8 had one mix, drum lane and tone for the whole song: every riff starts from those.
    auto mixFrom = [] (const juce::var& tv)
    {
        LayerMix m;
        m.volume = (float) (double) tv.getProperty ("volume", 0.8); m.pan = (float) (double) tv.getProperty ("pan", 0.0);
        m.mute = tv.getProperty ("mute", false); m.solo = tv.getProperty ("solo", false);
        return m;
    };
    std::vector<LayerMix> songMix (songNames.size());
    if (auto* a = v["tracks"].getArray())
        for (int i = 0; i < (int) songNames.size() && i < a->size(); ++i) songMix[(size_t) i] = mixFrom ((*a)[i]);
    auto drumBusInto = [] (Riff& r, const juce::var& db)
    {
        r.drumVolume = (float) (double) db.getProperty ("volume", 0.8);
        r.drumMute = db.getProperty ("mute", false); r.drumSolo = db.getProperty ("solo", false);
    };
    RackSettings songRack;
    if (v.hasProperty ("rack")) songRack = RackSettings::fromVar (v["rack"]);
    if (auto* a = v["riffs"].getArray())
        for (auto& rv : *a)
        {
            Riff r;
            r.id = rv.getProperty ("id", newId()).toString(); r.name = rv.getProperty ("name", "Riff").toString();
            r.colour = juce::jlimit (-1, 5, (int) rv.getProperty ("colour", -1));
            r.slot = juce::jlimit (-1, 9999, (int) rv.getProperty ("slot", -1));
            r.bars = juce::jlimit (1, 64, (int) rv.getProperty ("bars", 4));
            r.notes = rv.getProperty ("notes", "").toString();
            r.bpm = Project::clampBpm ((double) rv.getProperty ("bpm", p.bpm));                    // older files: the song's tempo
            r.beatsPerBar = juce::jlimit (1, 16, (int) rv.getProperty ("beatsPerBar", p.beatsPerBar));
            r.beatUnit = Riff::validUnit ((int) rv.getProperty ("beatUnit", 4));
            r.gain = juce::jlimit (juce::Decibels::decibelsToGain (Riff::minGainDb), juce::Decibels::decibelsToGain (Riff::maxGainDb), (float) (double) rv.getProperty ("gain", 1.0));
            r.drums = drumsFromVar (rv["drums"], r.beatsPerBar * 4);
            bassFromVar (r, rv["bass"]);
            if (auto* layers = rv["layers"].getArray())
            {
                for (auto& lv : *layers)
                {
                    if ((int) r.names.size() >= kMaxLayers) break;
                    r.names.push_back (lv.getProperty ("name", "").toString());
                    const auto t = lv["take"];
                    r.takes.push_back (t.isVoid() ? juce::String() : t.toString());
                    r.mix.push_back (mixFrom (lv));
                    r.mix.back().icon = lv.getProperty ("icon", "").toString();
                    r.mix.back().fx = FxStrip::fromVar (lv["fx"]);
                    r.mix.back().fxOff = (bool) lv.getProperty ("fxOff", false);
                    if (auto* lp = lv["plugins"].getArray())
                        for (auto& sv : *lp)   // each gets an id for this session (undo, the engine's instance)
                            r.mix.back().plugins.push_back ({ sv["description"].toString(), sv["name"].toString(), sv["state"].toString(), (bool) sv["bypassed"], newId() });
                    if (auto* pts = lv["env"].getArray())
                        for (auto& pt : *pts)
                            if (auto* xy = pt.getArray(); xy != nullptr && xy->size() >= 2)
                                r.mix.back().env.add ((double) (*xy)[0], (float) (double) (*xy)[1]);
                }
            }
            else
            {   // a song from before 2.4.0: the song's layers, converted to the riff's own
                r.names = songNames;
                r.takes.assign (songNames.size(), {});
                if (auto* t = rv["takes"].getArray())
                    for (int i = 0; i < (int) songNames.size() && i < t->size(); ++i)
                        if (! (*t)[i].isVoid() && (*t)[i].toString().isNotEmpty()) r.takes[(size_t) i] = (*t)[i].toString();
                r.mix = songMix;
                if (auto* m = rv["mix"].getArray())
                    for (int i = 0; i < (int) r.mix.size() && i < m->size(); ++i) r.mix[(size_t) i] = mixFrom ((*m)[i]);
                // a riff keeps the layers it has recordings on; a riff with none keeps them all (empty)
                if (std::any_of (r.takes.begin(), r.takes.end(), [] (auto& t) { return t.isNotEmpty(); }))
                    for (int i = (int) r.names.size(); --i >= 0;)
                        if (r.takes[(size_t) i].isEmpty())
                        {
                            r.names.erase (r.names.begin() + i); r.takes.erase (r.takes.begin() + i); r.mix.erase (r.mix.begin() + i);
                        }
                if ((int) r.names.size() > kMaxLayers) { r.names.resize (kMaxLayers); r.takes.resize (kMaxLayers); r.mix.resize (kMaxLayers); }
            }
            Project::normalise (r);
            drumBusInto (r, rv.hasProperty ("drumBus") ? rv["drumBus"] : v["drumBus"]);
            r.rack = rv.hasProperty ("rack") ? RackSettings::fromVar (rv["rack"]) : songRack;
            r.fx = FxStrip::fromVar (rv["fx"]);
            r.fxMute = (bool) rv.getProperty ("fxMute", false);
            r.drumFx = FxStrip::fromVar (rv["drumFx"]); r.bassFx = FxStrip::fromVar (rv["bassFx"]);
            r.drumFxOff = (bool) rv.getProperty ("drumFxOff", false); r.bassFxOff = (bool) rv.getProperty ("bassFxOff", false);
            r.drumPlugins = pluginsFrom (rv["drumPlugins"]); r.bassPlugins = pluginsFrom (rv["bassPlugins"]);
            r.fxPlugins = pluginsFrom (rv["fxPlugins"]);
            {   // D and B; songs from before them had one switch for both
                const bool both = (bool) rv.getProperty ("fxDrumsBass", true);
                r.fxDrums = (bool) rv.getProperty ("fxDrums", both);
                r.fxBass = (bool) rv.getProperty ("fxBass", both);
                r.fxOff = (bool) rv.getProperty ("fxOff", ! FxStrip::fromVar (rv["fx"]).active());   // (before ON: on where it had effects)
            }
            p.riffs.push_back (r);
        }
    if (auto* a = v["song"].getArray())
        for (auto& bv : *a) p.song.push_back ({ bv.getProperty ("riffId", "").toString(), juce::jmax (1, (int) bv.getProperty ("repeats", 1)) });
    p.versionName = v.getProperty ("versionName", "Main").toString();
    p.sharedId = v["cloudForgeId"].toString();
    if (p.sharedId.length() != 36 || ! p.sharedId.containsOnly ("0123456789abcdef-")) p.sharedId.clear();
    p.importedFrom = v["importedFrom"].isObject() ? cleanImportMark (v["importedFrom"]) : juce::var();
    p.versions.clear();
    if (auto* a = v["versions"].getArray())
        for (auto& vv : *a)
        {
            SongVersion sv;
            sv.name = vv.getProperty ("name", "Version").toString();
            if (auto* blocks = vv["song"].getArray())
                for (auto& b : *blocks)
                    if (auto* pair = b.getArray(); pair != nullptr && pair->size() == 2)
                        sv.song.push_back ({ (*pair)[0].toString(), juce::jmax (1, (int) (*pair)[1]) });
            p.versions.push_back (sv);
        }
    if (auto* a = v["plugins"].getArray())
        for (auto& sv : *a)
            p.plugins.push_back ({ sv["description"].toString(), sv["name"].toString(), sv["state"].toString(), (bool) sv["bypassed"] });
    if (auto dp = v["drumPlugin"]; dp.isObject())
        p.drumPlugin = { dp["description"].toString(), dp["name"].toString(), dp["state"].toString(), false };
    if (auto dn = v["drumNotes"]; dn.isObject())
    {
        auto note = [&dn] (const char* k, int def) { return juce::jlimit (0, 127, (int) dn.getProperty (k, def)); };
        auto& m = p.drumNotes;
        m.kick = note ("kick", m.kick); m.snare = note ("snare", m.snare); m.hatClosed = note ("hatClosed", m.hatClosed); m.hatOpen = note ("hatOpen", m.hatOpen);
        m.ride = note ("ride", m.ride); m.crash1 = note ("crash1", m.crash1); m.crash2 = note ("crash2", m.crash2);
        m.tomHigh = note ("tomHigh", m.tomHigh); m.tomMid = note ("tomMid", m.tomMid); m.tomFloor = note ("tomFloor", m.tomFloor);
        p.drumMidiChannel = juce::jlimit (1, 16, (int) dn.getProperty ("channel", 1));
    }
    p.normalise();
}

// ---------------------------------------------------------------- 2.4.5: what CloudForge shows about the song
namespace
{
    juce::var creditVar (const juce::String& credit, const juce::String& licence, const juce::String& licenceUrl, const juce::String& homepage)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("credit", credit);
        if (licence.isNotEmpty()) o->setProperty ("licence", licence);
        if (licenceUrl.startsWith ("https://")) o->setProperty ("licenceUrl", licenceUrl);   // (the site only takes https links)
        if (homepage.startsWith ("https://")) o->setProperty ("homepage", homepage);
        return juce::var (o);
    }

    juce::var drumKitCredit (const juce::String& kit)
    {
        if (auto* k = KitLibrary::find (kit); k != nullptr && ! k->isBass && k->credit.isNotEmpty())
            return creditVar (k->credit, k->licence, k->licenceUrl, k->homepage);
        if (kit == "Black Pearl" || kit == "Red Zeppelin")   // (built in: AVL Drumkits)
            return creditVar ("AVL Drumkits by Glen MacArthur", "CC BY-SA 3.0", "https://creativecommons.org/licenses/by-sa/3.0/", {});
        return {};   // (the synthesized kit, or a drum plugin: nothing to credit)
    }

    juce::var bassCredit (const juce::String& id)
    {
        if (auto* b = Basses::find (id); b != nullptr && b->credit.isNotEmpty())
            return creditVar (b->credit, b->licence, b->licenceUrl, b->homepage);
        return {};
    }

    // Amps, cabs and pedals (anywhere in the song) whose capture came from TONE3000 get where it came from
    void addToneSources (juce::var& v)
    {
        if (auto* a = v.getArray()) { for (auto& x : *a) addToneSources (x); return; }
        auto* o = v.getDynamicObject();
        if (o == nullptr) return;
        for (auto key : { "nam", "ir" })
            if (auto id = o->getProperty (key); id.isString() && id.toString().isNotEmpty())
                if (auto info = ToneLibrary::get().find (id.toString()); info && info->source == "tone3000" && info->t3kTone.isNotEmpty())
                {
                    auto* t = new juce::DynamicObject();
                    t->setProperty ("id", info->t3kTone);
                    if (info->url.startsWith ("https://")) t->setProperty ("url", info->url);
                    if (info->creator.isNotEmpty()) t->setProperty ("author", info->creator);
                    if (info->license.isNotEmpty()) t->setProperty ("licence", T3k::licenseLabel (info->license));
                    o->setProperty ("tone3000", juce::var (t));
                }
        for (auto& p : o->getProperties())
            if (p.value.isObject() || p.value.isArray()) { auto inner = p.value; addToneSources (inner); }   // (shares the same object or array)
    }

    void removePluginState (juce::var& v)
    {
        if (auto* a = v.getArray()) { for (auto& x : *a) removePluginState (x); return; }
        auto* o = v.getDynamicObject();
        if (o == nullptr) return;
        o->removeProperty ("state");
        for (auto& p : o->getProperties())
            if (p.value.isObject() || p.value.isArray()) { auto inner = p.value; removePluginState (inner); }   // (shares the same object or array)
    }

}

juce::String riffForgeVersion()
{
    auto* app = juce::JUCEApplicationBase::getInstance();
    return app != nullptr ? app->getApplicationVersion() : juce::String (ProjectInfo::versionString);
}

juce::var importMark (const juce::String& app, const juce::String& file)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("app", app);
    o->setProperty ("file", file);
    o->setProperty ("importedAt", juce::Time::getCurrentTime().formatted ("%Y-%m-%d"));
    o->setProperty ("appVersion", riffForgeVersion());
    return juce::var (o);
}

juce::var projectJson (const Project& p, const juce::StringArray* only, bool withoutPluginState)
{
    auto v = projectToVar (p, only);
    if (auto* o = v.getDynamicObject())
    {
        o->setProperty ("appVersion", riffForgeVersion());
        juce::var credits (new juce::DynamicObject());
        auto* c = credits.getDynamicObject();
        if (auto k = drumKitCredit (p.drumKit); k.isObject()) c->setProperty ("drumKit", k);
        if (auto b = bassCredit (p.bassInstrument); b.isObject()) c->setProperty ("bassInstrument", b);
        if (c->getProperties().size() > 0) o->setProperty ("credits", credits);
    }
    addToneSources (v);
    if (withoutPluginState) removePluginState (v);
    return v;
}

// ---------------------------------------------------------------- save / load
bool saveProjectFile (const Project& p, const juce::File& file, juce::String& error, const juce::StringArray* only)
{
    juce::ZipFile::Builder zip;
    const auto json = juce::JSON::toString (projectJson (p, only));
    zip.addEntry (new juce::MemoryInputStream (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 6, "project.json", juce::Time::getCurrentTime());

    juce::FlacAudioFormat flac;
    std::set<juce::String> written;
    for (auto& id : p.takesUsed (only))
    {
        {
            if (id.isEmpty() || written.count (id)) continue;
            auto it = p.takes.find (id);
            if (it == p.takes.end() || ! it->second.audio) continue;
            juce::MemoryBlock mb;
            {
                std::unique_ptr<juce::OutputStream> mos = std::make_unique<juce::MemoryOutputStream> (mb, false);
                auto opts = juce::AudioFormatWriterOptions().withSampleRate (it->second.sampleRate)
                                                            .withNumChannels (it->second.audio->getNumChannels())
                                                            .withBitsPerSample (24);
                auto writer = flac.createWriterFor (mos, opts);
                if (! writer) { error = "Couldn't encode audio"; return false; }
                writer->writeFromAudioSampleBuffer (*it->second.audio, 0, it->second.audio->getNumSamples());
            }
            zip.addEntry (new juce::MemoryInputStream (mb, true), 0, "takes/" + id + ".flac", juce::Time::getCurrentTime());
            if (auto& dry = it->second.dry; dry != nullptr && dry->getNumSamples() > 0)
            {   // the dry guitar, for re-amping
                juce::MemoryBlock db;
                {
                    std::unique_ptr<juce::OutputStream> mos = std::make_unique<juce::MemoryOutputStream> (db, false);
                    auto opts = juce::AudioFormatWriterOptions().withSampleRate (it->second.sampleRate).withNumChannels (1).withBitsPerSample (24);
                    auto writer = flac.createWriterFor (mos, opts);
                    if (! writer) { error = "Couldn't encode audio"; return false; }
                    writer->writeFromAudioSampleBuffer (*dry, 0, dry->getNumSamples());
                }
                zip.addEntry (new juce::MemoryInputStream (db, true), 0, "dry/" + id + ".flac", juce::Time::getCurrentTime());
            }
            written.insert (id);
        }
    }

    juce::TemporaryFile tmp (file);
    {
        juce::FileOutputStream out (tmp.getFile());
        if (! out.openedOk()) { error = "Couldn't write to " + file.getFullPathName(); return false; }
        if (! zip.writeToStream (out, nullptr)) { error = "Couldn't write project"; return false; }
        out.flush();
    }
    if (! tmp.overwriteTargetFileWithTemporary()) { error = "Couldn't replace " + file.getFileName(); return false; }
    return true;
}

static bool loadLegacy (Project& p, const juce::String& text, juce::String& error)
{
    auto v = juce::JSON::parse (text);
    if (v["format"].toString() != "riffforge") { error = "This isn't a RiffForge project"; return false; }
    projectFromVar (p, v);
    if (auto* obj = v["takeData"].getDynamicObject())
        for (auto& prop : obj->getProperties())
        {
            juce::MemoryOutputStream raw;
            if (! juce::Base64::convertFromBase64 (raw, prop.value["pcm16"].toString())) continue;
            const int n = (int) (raw.getDataSize() / 2);
            auto* s16 = static_cast<const int16_t*> (raw.getData());
            auto buf = std::make_shared<juce::AudioBuffer<float>> (2, n);
            for (int i = 0; i < n; ++i)
            {
                const float f = s16[i] / (s16[i] < 0 ? 32768.0f : 32767.0f);
                buf->setSample (0, i, f); buf->setSample (1, i, f);
            }
            p.takes[prop.name.toString()] = { buf, (double) prop.value["sampleRate"] };
        }
    return true;
}

bool loadProjectFile (Project& p, const juce::File& file, juce::String& error)
{
    if (! file.existsAsFile()) { error = "File not found"; return false; }
    {
        juce::FileInputStream in (file);
        if (in.openedOk() && in.readByte() == '{') return loadLegacy (p, file.loadFileAsString(), error);
    }
    juce::ZipFile zip (file);
    const int idx = zip.getIndexOfFileName ("project.json");
    if (idx < 0) { error = "This isn't a RiffForge project"; return false; }
    std::unique_ptr<juce::InputStream> js (zip.createStreamForEntry (idx));
    auto v = juce::JSON::parse (js->readEntireStreamAsString());
    if (v["format"].toString() != "riffforge") { error = "This isn't a RiffForge project"; return false; }
    projectFromVar (p, v);

    juce::FlacAudioFormat flac;
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        auto* e = zip.getEntry (i);
        if (! e->filename.startsWith ("takes/") || ! e->filename.endsWith (".flac")) continue;
        const auto id = e->filename.fromFirstOccurrenceOf ("takes/", false, false).upToLastOccurrenceOf (".flac", false, false);
        std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (i));
        juce::MemoryBlock mb; s->readIntoMemoryBlock (mb);
        std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
        if (! reader) continue;
        auto buf = std::make_shared<juce::AudioBuffer<float>> (2, (int) reader->lengthInSamples);
        reader->read (buf.get(), 0, (int) reader->lengthInSamples, 0, true, true);
        if (reader->numChannels == 1) buf->copyFrom (1, 0, *buf, 0, 0, buf->getNumSamples());
        p.takes[id].audio = buf;
        p.takes[id].sampleRate = reader->sampleRate;
    }
    // the dry guitar recorded with each take (2.2 on), for re-amping
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        auto* e = zip.getEntry (i);
        if (! e->filename.startsWith ("dry/") || ! e->filename.endsWith (".flac")) continue;
        const auto id = e->filename.fromFirstOccurrenceOf ("dry/", false, false).upToLastOccurrenceOf (".flac", false, false);
        auto t = p.takes.find (id);
        if (t == p.takes.end()) continue;
        std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (i));
        juce::MemoryBlock mb; s->readIntoMemoryBlock (mb);
        std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
        if (! reader) continue;
        auto buf = std::make_shared<juce::AudioBuffer<float>> (1, (int) reader->lengthInSamples);
        reader->read (buf.get(), 0, (int) reader->lengthInSamples, 0, true, false);
        t->second.dry = buf;
    }
    if (p.riffs.empty()) p.riffs.push_back (p.makeRiff ("Riff 1"));
    p.normalise();
    return true;
}

// ------------------------------------------------------------------ where a tone plays
juce::StringArray toneUsesInSong (const Project& p, const juce::String& id)
{
    juce::StringArray out;
    if (id.isEmpty()) return out;
    const juce::String sep (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    for (auto& r : p.riffs)
    {
        const auto& R = r.rack;
        const auto c = R.chain();
        if (R.amp.source == "nam" && R.amp.nam == id) out.add (r.name + sep + "amp");
        if (c.contains ("amp2") && R.amp2.source == "nam" && R.amp2.nam == id) out.add (r.name + sep + "second amp");
        if (R.cab.source == "ir" && R.cab.ir == id) out.add (r.name + sep + "cab");
        if (c.contains ("cab2") && R.cab2.source == "ir" && R.cab2.ir == id) out.add (r.name + sep + "second cab");
        for (size_t i = 0; i < R.pedals.size(); ++i)
            if (R.pedals[i].isNam() && R.pedals[i].nam == id) out.add (r.name + sep + "pedal " + juce::String ((int) i + 1));
    }
    return out;
}

