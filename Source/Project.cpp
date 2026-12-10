// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Project.h"
#include "DrumPatterns.h"
#include "Drums.h"

static const char* laneKeys[] = { "crash", "ride", "ohh", "chh", "tom", "snare", "kick" };

juce::String newId()
{
    static juce::Random rng;
    return juce::String::toHexString (rng.nextInt64()).substring (0, 10);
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
    if (like != nullptr)
    {
        r.mix = like->mix;
        r.drumVolume = like->drumVolume; r.drumMute = like->drumMute; r.drumSolo = like->drumSolo;
        r.bassVolume = like->bassVolume; r.bassMute = like->bassMute; r.bassSolo = like->bassSolo;
        r.rack = like->rack;
    }
    r.takes.resize (tracks.size());
    r.mix.resize (tracks.size());
    return r;
}

void Project::normalise()
{
    if (tracks.empty()) tracks.push_back ({ "Layer 1" });
    if ((int) tracks.size() > kMaxTracks) tracks.resize ((size_t) kMaxTracks);
    for (auto& r : riffs) { r.takes.resize (tracks.size()); r.mix.resize (tracks.size()); }
}

juce::String Project::nextTrackName() const
{
    for (int n = (int) tracks.size() + 1;; ++n)
    {
        const auto name = "Layer " + juce::String (n);
        if (std::none_of (tracks.begin(), tracks.end(), [&] (const Track& t) { return t.name == name; })) return name;
    }
}

int Project::addTrack (const juce::String& name)
{
    if ((int) tracks.size() >= kMaxTracks) return -1;
    Track t; t.name = name.isNotEmpty() ? name : nextTrackName();
    tracks.push_back (t);
    normalise();
    return (int) tracks.size() - 1;
}

void Project::removeTrack (int index)
{
    if (index < 0 || index >= (int) tracks.size() || tracks.size() <= 1) return;
    tracks.erase (tracks.begin() + index);
    for (auto& r : riffs)
    {
        if (index < (int) r.takes.size()) r.takes.erase (r.takes.begin() + index);
        if (index < (int) r.mix.size()) r.mix.erase (r.mix.begin() + index);
    }
    normalise();
}

Project Project::createDefault()
{
    Project p;
    p.tracks = { { "Rhythm 1" }, { "Rhythm 2" }, { "Lead" } };
    p.riffs = { p.makeRiff ("Untitled Riff") };
    p.song.clear();
    return p;
}

Project Project::createDemo()
{
    Project p;
    for (int i = 0; i < 8; ++i)
        p.tracks.push_back ({ i == 0 ? juce::String ("Rhythm") : i == 1 ? juce::String ("Lead") : "Track " + juce::String (i + 1) });
    auto verse = p.makeRiff ("Verse");
    auto chorus = p.makeRiff ("Chorus");
    chorus.drums.style = "Hard Rock";
    setPatternFromStyle (chorus.drums, "Hard Rock", p.beatsPerBar * 4);
    p.riffs = { verse, chorus };
    p.song = { { verse.id, 2 }, { chorus.id, 2 }, { verse.id, 1 }, { chorus.id, 2 } };
    return p;
}

// ---------------------------------------------------------------- JSON
static juce::var drumsToVar (const DrumPart& d)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("enabled", d.enabled); o->setProperty ("style", d.style); o->setProperty ("swing", d.swing);
    o->setProperty ("unit", d.unit); o->setProperty ("crashOnStart", d.crashOnStart); o->setProperty ("fill", d.fill);
    o->setProperty ("patternId", d.patternId); o->setProperty ("genre", d.genre); o->setProperty ("bars", d.bars);
    o->setProperty ("intensity", d.intensity);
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
    b.stepsPerBar = juce::jlimit (8, 28, (int) v.getProperty ("stepsPerBar", r.beatsPerBar * 4));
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
    // from 1.9.5: patterns can be 1, 2 or 4 bars long and have ghost notes
    d.bars = juce::jlimit (1, 8, (int) v.getProperty ("bars", 1));
    d.intensity = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("intensity", 0.5));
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

static juce::var projectToVar (const Project& p, const juce::StringArray* only)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "riffforge"); o->setProperty ("version", 2);
    o->setProperty ("name", p.name); o->setProperty ("bpm", p.bpm); o->setProperty ("beatsPerBar", p.beatsPerBar);
    o->setProperty ("drumKit", p.drumKit);
    o->setProperty ("bassInstrument", p.bassInstrument);
    o->setProperty ("drumRoom", p.drumRoom); o->setProperty ("drumRoomLevel", p.drumRoomLevel);
    o->setProperty ("metronome", p.metronome); o->setProperty ("countIn", p.countIn); o->setProperty ("latencyOffsetMs", p.latencyOffsetMs);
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
    juce::Array<juce::var> tracks;
    for (size_t i = 0; i < p.tracks.size(); ++i)
        tracks.add (mixVar (first != nullptr && i < first->mix.size() ? first->mix[i] : LayerMix(), p.tracks[i].name));
    o->setProperty ("tracks", tracks);
    if (first != nullptr) o->setProperty ("drumBus", drumBusVar (*first));
    juce::Array<juce::var> riffs;
    for (auto& r : p.riffs)
    {
        if (only && ! only->contains (r.id)) continue;
        auto* ro = new juce::DynamicObject();
        ro->setProperty ("id", r.id); ro->setProperty ("name", r.name); ro->setProperty ("bars", r.bars); ro->setProperty ("notes", r.notes);
        ro->setProperty ("bpm", r.bpm); ro->setProperty ("beatsPerBar", r.beatsPerBar);
        ro->setProperty ("drums", drumsToVar (r.drums));
        juce::Array<juce::var> takes;
        for (auto& t : r.takes) takes.add (t.isEmpty() ? juce::var() : juce::var (t));
        ro->setProperty ("takes", takes);
        juce::Array<juce::var> mix;
        for (auto& m : r.mix) mix.add (mixVar (m, {}));
        ro->setProperty ("mix", mix);
        ro->setProperty ("drumBus", drumBusVar (r));
        ro->setProperty ("bass", bassToVar (r));
        ro->setProperty ("rack", r.rack.toVar());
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
    p.name = v.getProperty ("name", "Untitled Song").toString();
    p.bpm = juce::jlimit (40, 300, (int) v.getProperty ("bpm", 120));
    p.beatsPerBar = juce::jlimit (2, 7, (int) v.getProperty ("beatsPerBar", 4));
    p.metronome = v.getProperty ("metronome", true);
    // Songs saved before the sampled kits keep the drums they were made with.
    p.drumKit = v.getProperty ("drumKit", "Classic").toString();
    p.bassInstrument = v.getProperty ("bassInstrument", "Growlybass Lite").toString();
    // Songs from before 1.9.5 had no room: they stay dry.
    p.drumRoom = v.getProperty ("drumRoom", "dry").toString();
    p.drumRoomLevel = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("drumRoomLevel", 0.35));
    p.countIn = v.getProperty ("countIn", true);
    p.latencyOffsetMs = (int) v.getProperty ("latencyOffsetMs", 0);
    if (auto* a = v["tracks"].getArray(); a && ! a->isEmpty())
        p.tracks.assign ((size_t) juce::jmin (kMaxTracks, a->size()), Track());
    // Files before 1.8.8 had one mix, drum lane and tone for the whole song: every riff starts from those.
    auto mixFrom = [] (const juce::var& tv)
    {
        LayerMix m;
        m.volume = (float) (double) tv.getProperty ("volume", 0.8); m.pan = (float) (double) tv.getProperty ("pan", 0.0);
        m.mute = tv.getProperty ("mute", false); m.solo = tv.getProperty ("solo", false);
        return m;
    };
    std::vector<LayerMix> songMix (p.tracks.size());
    if (auto* a = v["tracks"].getArray())
        for (int i = 0; i < (int) p.tracks.size() && i < a->size(); ++i)
        {
            auto tv = (*a)[i];
            p.tracks[(size_t) i].name = tv.getProperty ("name", p.tracks[(size_t) i].name).toString();
            songMix[(size_t) i] = mixFrom (tv);
        }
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
            r.bars = juce::jlimit (1, 64, (int) rv.getProperty ("bars", 4));
            r.notes = rv.getProperty ("notes", "").toString();
            r.bpm = juce::jlimit (40, 300, (int) rv.getProperty ("bpm", p.bpm));                    // older files: the song's tempo
            r.beatsPerBar = juce::jlimit (2, 7, (int) rv.getProperty ("beatsPerBar", p.beatsPerBar));
            r.drums = drumsFromVar (rv["drums"], r.beatsPerBar * 4);
            bassFromVar (r, rv["bass"]);
            r.takes.resize (p.tracks.size());
            if (auto* t = rv["takes"].getArray())
                for (int i = 0; i < (int) p.tracks.size() && i < t->size(); ++i)
                    if (! (*t)[i].isVoid() && (*t)[i].toString().isNotEmpty()) r.takes[(size_t) i] = (*t)[i].toString();
            r.mix = songMix;
            if (auto* m = rv["mix"].getArray())
                for (int i = 0; i < (int) r.mix.size() && i < m->size(); ++i) r.mix[(size_t) i] = mixFrom ((*m)[i]);
            drumBusInto (r, rv.hasProperty ("drumBus") ? rv["drumBus"] : v["drumBus"]);
            r.rack = rv.hasProperty ("rack") ? RackSettings::fromVar (rv["rack"]) : songRack;
            p.riffs.push_back (r);
        }
    if (auto* a = v["song"].getArray())
        for (auto& bv : *a) p.song.push_back ({ bv.getProperty ("riffId", "").toString(), juce::jmax (1, (int) bv.getProperty ("repeats", 1)) });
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

// ---------------------------------------------------------------- save / load
bool saveProjectFile (const Project& p, const juce::File& file, juce::String& error, const juce::StringArray* only)
{
    juce::ZipFile::Builder zip;
    const auto json = juce::JSON::toString (projectToVar (p, only));
    zip.addEntry (new juce::MemoryInputStream (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 6, "project.json", juce::Time::getCurrentTime());

    juce::FlacAudioFormat flac;
    std::set<juce::String> written;
    for (auto& r : p.riffs)
    {
        if (only && ! only->contains (r.id)) continue;
        for (auto& id : r.takes)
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
        p.takes[id] = { buf, reader->sampleRate };
    }
    if (p.riffs.empty()) p.riffs.push_back (p.makeRiff ("Untitled Riff"));
    p.normalise();
    return true;
}
