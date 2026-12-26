// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "RiffWorks.h"
#include "LayerIcons.h"
#include "DrumPatterns.h"
#include "DrumTranscriber.h"
#include "InstantDrummer.h"
#include "Engine.h"
#include <wavpack.h>

namespace RiffWorks
{
bool isSongFile (const juce::File& f) { return f.hasFileExtension ("rws;rwr"); }
bool isRiffFile (const juce::File& f) { return f.hasFileExtension ("rwr"); }

Import combine (std::vector<Import> parts, const juce::String& songName)
{
    Import out;
    if (parts.empty()) return out;
    {   // the song's settings from the first riff's file (its riffs, song and recordings are added below, like the rest)
        auto& first = parts.front().project;
        auto riffs = std::move (first.riffs); auto song = std::move (first.song); auto takes = std::move (first.takes); auto comps = std::move (first.comps);
        out.project = first;
        first.riffs = std::move (riffs); first.song = std::move (song); first.takes = std::move (takes); first.comps = std::move (comps);
        out.project.riffs.clear(); out.project.song.clear(); out.project.takes.clear(); out.project.comps.clear();
    }
    out.project.name = songName;
    out.riffFile = true;
    {   // (riffs from several RiffWorks files: name them all)
        juce::StringArray files;
        for (auto& part : parts) files.addArray (part.files);
        out.project.importedFrom = importMark ("RiffWorks", files.joinIntoString (", "));
    }
    std::set<juce::String> used;
    for (auto& part : parts)
    {
        auto& p = part.project;
        const auto from = part.files.isEmpty() ? juce::String() : part.files[0];
        // renew riff ids already taken by an earlier file (each file's riffs are often "riff1"...)
        std::map<juce::String, juce::String> renamed;
        for (auto& r : p.riffs)
            if (used.count (r.id)) { const auto id = newId(); renamed[r.id] = id; r.id = id; }
        auto idOf = [&renamed] (const juce::String& id) { auto it = renamed.find (id); return it != renamed.end() ? it->second : id; };
        for (auto& r : p.riffs)
        {
            used.insert (r.id);
            const auto base = r.name;   // the same riff name twice (riffs exported from different songs): "Riff 2"
            for (int k = 2; std::any_of (out.project.riffs.begin(), out.project.riffs.end(), [&] (const Riff& o) { return o.name == r.name; }); ++k)
                r.name = base + " " + juce::String (k);
            out.project.riffs.push_back (std::move (r));
        }
        for (auto& b : p.song) out.project.song.push_back ({ idOf (b.riffId), b.repeats });
        for (auto& [id, t] : p.takes) out.project.takes[id] = std::move (t);
        for (auto& [id, c] : p.comps) out.project.comps[id] = std::move (c);
        for (auto i : part.riffInfo) { i.riffId = idOf (i.riffId); out.riffInfo.push_back (i); }
        for (auto& [id, s] : part.songMap) out.songMap.push_back ({ idOf (id), s });
        for (auto& n : part.notes) out.notes.add (from.isNotEmpty() ? from + ": " + n : n);
        out.log.add ("======== " + (from.isNotEmpty() ? from : juce::String ("riff")));
        out.log.addArray (part.log);
        out.files.addArray (part.files);
        out.riffs += part.riffs; out.layers += part.layers; out.blocks += part.blocks;
        out.drumsFromBounce += part.drumsFromBounce; out.drumsFromStems += part.drumsFromStems; out.drumsMatched += part.drumsMatched; out.drumsFromImported += part.drumsFromImported;
        out.takesTotal += part.takesTotal; out.takesMissing += part.takesMissing; out.tempoRounded += part.tempoRounded;
        out.tooManyLayers = out.tooManyLayers || part.tooManyLayers;
        out.layersFolder = out.layersFolder || part.layersFolder;
    }
    out.blocks = (int) out.project.song.size();
    out.log.insert (0, "RiffWorks riffs put together in one song: " + out.files.joinIntoString (", "));
    attachReport (out);
    return out;
}

static juce::File& logFolderOverride() { static juce::File f; return f; }
void setLogFolderForTesting (const juce::File& f) { logFolderOverride() = f; }

juce::File saveLog (const Import& im, const juce::File& songFile, const juce::String& appVersion)
{
    auto folder = logFolderOverride();
    if (folder == juce::File())
    {
        folder = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
        if (! folder.isDirectory()) folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        if (! folder.isDirectory()) folder = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    }
    auto f = folder.getNonexistentChildFile (juce::File::createLegalFileName ("RiffForge import log - " + songFile.getFileNameWithoutExtension()), ".txt", false);
    juce::String text;
    text << "RiffForge " << appVersion << " - RiffWorks import log\n"
         << juce::Time::getCurrentTime().toString (true, true) << ", " << juce::SystemStats::getOperatingSystemName() << "\n"
         << "Settings and file names only: no audio from the song is in this file.\n\n"
         << im.log.joinIntoString ("\n") << "\n";
    return f.replaceWithText (text) ? f : juce::File();
}

juce::String Import::summary() const
{
    auto plural = [] (int n, const char* one, const char* many) { return juce::String (n) + " " + (n == 1 ? one : many); };
    juce::String s = plural (riffs, "riff", "riffs") + ", " + plural (layers, "layer", "layers") + ", " + plural (blocks, "song block", "song blocks") + ".";
    if (drumsFromStems > 0) s << " Drums for " << plural (drumsFromStems, "riff", "riffs") << " transcribed from RiffWorks' drum stems (the Layers folder).";
    if (drumsFromBounce > 0) s << " Drums for " << plural (drumsFromBounce, "riff", "riffs") << " transcribed from "
                               << (usedExport ? "the song's export (" + songExport.getFileName() + ")." : juce::String ("the song's bounce."));
    if (drumsFromImported > 0) s << " Drums for " << plural (drumsFromImported, "riff", "riffs") << " from your own imported InstantDrummer parts.";
    if (drumsMatched > 0) s << " InstantDrummer in " << plural (drumsMatched, "riff", "riffs") << " replaced with a similar RiffForge pattern.";
    return s;
}

Import::Grade Import::grade() const
{
    Grade g;
    // the takes: all there and readable
    g.takes = takesTotal > 0 ? (int) std::lround (100.0 * (takesTotal - takesMissing) / takesTotal) : 100;
    if (tooManyLayers) g.takes = juce::jmin (g.takes, 90);
    // the drums: InstantDrummer's real drums (transcribed, or the person's own imported parts) count fully, a stand-in pattern half.
    // Riffs with the drums off or a count-in don't count.
    double drumPoints = 0; int drumRiffs = 0;
    for (auto& r : riffInfo)
    {
        if (r.drums == Drums::off || r.drums == Drums::countIn) continue;
        ++drumRiffs;
        drumPoints += r.drums == Drums::pattern ? 0.5 : 1.0;
    }
    g.drums = drumRiffs > 0 ? (int) std::lround (100.0 * drumPoints / drumRiffs) : 100;
    // the timing: exact, or a time signature shown another way (the same length), or a tempo changed
    double timePoints = 0;
    for (auto& r : riffInfo)
        timePoints += std::abs (r.rwBpm - r.bpm) > 0.005 && r.rwMeter == juce::String (r.beats) + "/" + juce::String (r.unit) ? 0.6     // tempo changed
                    : r.rwMeter != juce::String (r.beats) + "/" + juce::String (r.unit) ? 0.9                                           // 7/8 as 7/4 (same length)
                    : 1.0;
    g.timing = riffInfo.empty() ? 100 : (int) std::lround (100.0 * timePoints / (double) riffInfo.size());
    g.fx = fxEffects > 0 ? (int) std::lround (100.0 * juce::jlimit (0.0, 1.0, fxPoints / fxEffects)) : 100;
    g.percent = (int) std::lround (0.35 * g.takes + 0.35 * g.drums + 0.15 * g.timing + 0.15 * g.fx);
    g.letter = g.percent >= 97 ? "A+" : g.percent >= 90 ? "A" : g.percent >= 80 ? "B" : g.percent >= 70 ? "C" : g.percent >= 60 ? "D" : "F";
    return g;
}

std::map<juce::String, juce::String> readKeys (const juce::String& text)
{
    std::map<juce::String, juce::String> keys;
    for (auto line : juce::StringArray::fromLines (text))
    {
        line = line.trim();
        if (! line.startsWithChar ('"')) continue;
        const int close = line.indexOfChar (1, '"');
        if (close < 0 || line[close + 1] != ':') continue;
        auto value = line.substring (close + 2).trim();
        if (value.startsWithChar ('"') && value.endsWithChar ('"') && value.length() >= 2) value = value.substring (1, value.length() - 1);
        keys[line.substring (1, close)] = value;
    }
    return keys;
}

juce::String layerName (const juce::String& icon)
{
    auto words = juce::StringArray::fromTokens (icon.upToLastOccurrenceOf (".", false, false).replaceCharacter ('-', '_'), "_", {});
    words.removeEmptyStrings();
    if (words.isEmpty()) return {};
    if (words.size() == 2) words.move (1, 0);   // Guitar_Rhythm -> Rhythm Guitar
    return words.joinIntoString (" ");
}

// InstantDrummer sessions whose style isn't in their name, from the genres Sonoma's own store
// listed for them (and the drummers' known styles). Names as they appear in songs, squashed to
// letters and digits. "genre:World" picks the first pattern in that genre.
static const std::vector<std::pair<const char*, const char*>>& sessionStyles()
{
    static const std::vector<std::pair<const char*, const char*>> table {
        { "awesomemetal", "rf:metal" }, { "brandnumetal", "rf:metal" }, { "68metal", "rf:metal" },           // Drummerheads
        { "basicsrock", "rf:rock" }, { "genevieve", "rf:rock" }, { "jasonmcgerr", "rf:rock" },
        { "heavycore", "rf:metal" }, { "punkdiddle", "rf:punk" }, { "popanarchy", "rf:pop-punk" },             // Drums On Demand
        { "rimballad", "rf:ballad" }, { "fatsouthernshuffle", "rf:blues-shuffle" }, { "snappyshuffle", "rf:blues-shuffle" },
        { "halftrip", "rf:half-time-metal" }, { "earthshaking", "rf:half-time-metal" }, { "drivetrain", "rf:metal" },   // Discrete Drums Heavy Mental
        { "6cylinder", "rf:metal" }, { "heavymental", "rf:metal" }, { "funkmeister", "rf:boom-bap" }, { "ocho", "rf:rock" },
        { "snakefoot", "rf:hard-rock" }, { "mattsorumbasic", "rf:rock" }, { "mattsorum", "rf:hard-rock" },    // DrumCore drummers
        { "lonniewilson", "rf:country-train" }, { "slydunbar", "rf:reggae" }, { "johntempesta", "rf:metal" },
        { "tonybraunagel", "rf:blues-shuffle" }, { "alanwhite", "rf:rock" },
        { "rawrockbluesbeats", "rf:blues-shuffle" }, { "rawrockgrooves", "rf:rock" },                         // Sonic Reality
        { "afroisland", "genre:World" },
    };
    return table;
}

// ---- 2.4.5: RiffWorks' effects as RIFF FX and layer FX. RiffWorks has the same seven: Attaq (AutoWah), TripWire
// (Overdrive), No Equal (Eq), Stamina (Compressor), Tempest (Modulator), 4x4 (Echo) and SuperTanker (Reverb).
// An effect is on when its "bypass" key says "on" (that's its power switch, whatever the name says). The
// compressor, EQ, reverb and TripWire were worked out from real songs; the wah, the modulator and the 4x4's
// names are from the RiffWorks manual (no song with them on to check against yet), found by the words in them.
FxStrip effectsFrom (const std::map<juce::String, juce::String>& fx, juce::StringArray& notes)
{
    FxStrip f;
    auto has = [&] (const juce::String& key) { return fx.find (key) != fx.end(); };
    auto str = [&] (const juce::String& key) { auto it = fx.find (key); return it == fx.end() ? juce::String() : it->second.trim(); };
    auto val = [&] (const juce::String& key, double def) { auto it = fx.find (key); return it == fx.end() || it->second.trim().isEmpty() || it->second == "off" ? def : it->second.getDoubleValue(); };
    auto on = [&] (const juce::String& effect) { return str (effect + ".bypass") == "on"; };
    // the first key of an effect whose name has all these words (any case)
    auto find = [&] (const juce::String& effect, juce::StringArray words) -> juce::String
    {
        const auto from = effect + ".";
        for (auto it = fx.lower_bound (from); it != fx.end() && it->first.startsWith (from); ++it)
        {
            const auto name = it->first.substring (from.length()).toLowerCase();
            bool all = true;
            for (auto& w : words) all = all && name.contains (w.toLowerCase());
            if (all) return it->first;
        }
        return {};
    };
    auto unit = [] (double v) { return v > 1.0 ? v / 100.0 : v; };   // 0..1 (or a percentage)
    auto dB = [] (double gain) { return gain > 0 ? 20.0 * std::log10 (gain) : -60.0; };
    auto freq = [&] (const juce::String& key) { const auto v = str (key); return v.isEmpty() || v == "off" ? 0.0 : v.getDoubleValue(); };
    auto clampNote = [&] (double v, double lo, double hi, const juce::String& what)
    {
        if (v < lo - 1e-6 || v > hi + 1e-6) notes.addIfNotAlreadyThere (what + " was " + juce::String (v, 1) + " in RiffWorks: set to " + juce::String (juce::jlimit (lo, hi, v), 1) + ", as far as RiffForge goes");
        return juce::jlimit (lo, hi, v);
    };

    if (on ("Compressor"))
    {   // Stamina: COMPRESSION (how far below the top it starts: more is a lower threshold), SLOPE (the ratio),
        // attack and release in ms; it makes up its own gain, so MAKEUP gets about what it takes away
        auto& c = f.comp;
        c.on = true;
        const double amount = val ("Compressor.threshold", 10);
        c.threshold = (float) -clampNote (amount, 0, 50, "Compressor amount");
        c.ratio = (float) juce::jlimit (1.0, 20.0, val ("Compressor.ratio", 4));
        c.attack = (float) juce::jlimit (0.5, 100.0, val ("Compressor.attack", 10));
        c.release = (float) juce::jlimit (20.0, 1000.0, val ("Compressor.release", 100));
        c.makeup = (float) juce::jlimit (0.0, 24.0, amount * (1.0 - 1.0 / c.ratio) * 0.5);
    }
    if (on ("Eq"))
    {   // No Equal: low cut, low shelf, a peak, high shelf, high cut. A band with its frequency "off" is off.
        auto& e = f.eq;
        e.on = true;
        if (const double lc = freq ("Eq.LowCutFreq"); lc > 0) e.lowCut = (float) clampNote (lc, 20, 500, "EQ low cut (Hz)");
        if (const double hc = freq ("Eq.HighCutFreq"); hc > 0) e.highCut = (float) clampNote (hc, 1000, 20000, "EQ high cut (Hz)");
        if (const double lf = freq ("Eq.LowShelfFreq"); lf > 0)
        {
            e.lowFreq = (float) clampNote (lf, 40, 500, "EQ low frequency (Hz)");
            e.low = (float) clampNote (val ("Eq.LowShelfGain", 0), -15, 15, "EQ low (dB)");
        }
        if (const double pf = freq ("Eq.PeakFreq"); pf > 0)
        {
            e.midFreq = (float) clampNote (pf, 200, 5000, "EQ mid frequency (Hz)");
            e.mid = (float) clampNote (val ("Eq.PeakGain", 0), -15, 15, "EQ mid (dB)");
        }
        if (const double hf = freq ("Eq.HighShelfFreq"); hf > 0)
        {
            e.highFreq = (float) clampNote (hf, 1500, 12000, "EQ high frequency (Hz)");
            e.high = (float) clampNote (val ("Eq.HighShelfGain", 0), -15, 15, "EQ high (dB)");
        }
    }
    if (on ("Reverb"))
    {   // SuperTanker: its type, size, damping and mix (0 .. 1)
        auto& r = f.reverb;
        r.on = true;
        const auto type = str ("Reverb.reverbtype").toLowerCase();
        r.type = type.contains ("spring") ? "spring" : type.contains ("plate") ? "plate" : type.contains ("hall") ? "hall"
               : type.contains ("shin") || type.contains ("metal") ? "shiny" : "room";
        if (type.isNotEmpty() && ! type.contains (r.type) && ! (r.type == "shiny" && type.contains ("metal")))
            notes.addIfNotAlreadyThere ("Reverb type \"" + str ("Reverb.reverbtype") + "\" came across as " + r.type);
        r.size = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val ("Reverb.size", 0.5))));
        r.damping = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val ("Reverb.damping", 0.5))));
        r.mix = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val ("Reverb.mix", 0.25))));
    }
    if (on ("Overdrive"))
    {   // TripWire: three bands at two crossovers, each with a level, compression and drive, distortion on or off
        auto& d = f.drive;
        d.on = true;
        d.type = "bands";
        d.mix = 100;
        d.lowX = (float) juce::jlimit (60.0, 2000.0, val ("Overdrive.LowCrossoverFreq", 400));
        d.highX = (float) juce::jlimit (800.0, 12000.0, val ("Overdrive.HighCrossoverFreq", 4000));
        static const char* names[] { "Low", "Mid", "High" };
        for (int b = 0; b < 3; ++b)
        {
            const juce::String n = juce::String ("Overdrive.") + names[b];
            auto& band = d.bands[(size_t) b];
            band.level = (float) juce::jlimit (-24.0, 12.0, dB (val (n + "Level." + names[b] + "Level", 1.0)));
            band.comp = (float) juce::jlimit (0.0, 10.0, val (n + "Compression", 0));
            band.drive = (float) juce::jlimit (0.0, 36.0, dB (val (n + "Drive." + names[b] + "Drive", 4.0)));
            if (str (n + "DistortionOn") == "on")
            {
                const auto shape = str (n + "DistortionShape").toLowerCase();
                band.shape = shape.contains ("fuzz") ? "fuzz" : shape.contains ("hard") || shape.contains ("clip") ? "hard" : "soft";
                if (! shape.contains ("fuzz") && ! shape.contains ("hard") && ! shape.contains ("clip") && ! shape.contains ("soft") && shape.isNotEmpty())
                    notes.addIfNotAlreadyThere ("TripWire distortion \"" + str (n + "DistortionShape") + "\" came across as soft");
            }
        }
    }
    if (on ("AutoWah"))
    {   // Attaq: MANUAL, ENVELOPE or SEQUENCE; RANGE (where the wah is), BANDWIDTH, FILTER (LP, BP, HP),
        // SENSITIVITY, and the sequence's steps and speed
        auto& w = f.filter;
        w.on = true;
        const auto mode = str (find ("AutoWah", { "mode" })).toLowerCase();
        w.mode = mode.contains ("env") ? "envelope" : mode.contains ("seq") ? "sequence" : "fixed";
        const auto type = str (find ("AutoWah", { "filter" })).toLowerCase();
        w.type = type.contains ("hp") || type.contains ("high") ? "high" : type.contains ("lp") || type.contains ("low") ? "low" : "band";
        if (auto k = find ("AutoWah", { "range" }); k.isNotEmpty()) w.cutoff = (float) (250.0 * std::pow (2.0, juce::jlimit (0.0, 1.0, unit (val (k, 0.5))) * 5.5));
        if (auto k = find ("AutoWah", { "band" }); k.isNotEmpty()) w.resonance = (float) (10.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.3))));
        if (auto k = find ("AutoWah", { "sens" }); k.isNotEmpty()) w.sensitivity = (float) (10.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.5))));
        if (auto k = find ("AutoWah", { "step" }); k.isNotEmpty() && ! k.containsIgnoreCase ("seq"))
            if (const int n = (int) val (k, 8); n == 4 || n == 6 || n == 8) w.numSteps = n;
        for (int i = 0; i < 8; ++i)
            if (auto k = find ("AutoWah", { "sequence" + juce::String (i + 1) }); k.isNotEmpty()) w.steps[(size_t) i] = (float) juce::jlimit (0.0, 1.0, unit (val (k, 0.5)));
        if (auto k = find ("AutoWah", { "speed" }); k.isNotEmpty())
        {
            const auto v = str (k);
            w.stepLength = v.contains ("16") ? "1/16" : v.contains ("1/4") || v == "4" ? "1/4" : "1/8";
        }
        notes.addIfNotAlreadyThere ("Attaq (auto-wah) settings are read by the names in the RiffWorks manual: check how it sounds");
    }
    if (on ("Modulator"))
    {   // Tempest: PHASER, TREMOLO, FLANGER, CHORUS, VIBRATO, AUTOPAN, LP/BP/HP FILTER; SHAPE; DEPTH, RANGE, SPEED, TEMPO SYNC
        auto& m = f.mod;
        m.on = true;
        auto type = str (find ("Modulator", { "type" }));
        if (type.isEmpty()) type = str (find ("Modulator", { "effect" }));
        if (type.isEmpty()) type = str (find ("Modulator", { "mode" }));
        const auto t = type.toLowerCase();
        m.type = t.contains ("phas") ? "phaser" : t.contains ("trem") ? "tremolo" : t.contains ("flang") ? "flanger" : t.contains ("vib") ? "vibrato"
               : t.contains ("pan") ? "autopan" : t.contains ("lp") ? "lowpass" : t.contains ("bp") ? "bandpass" : t.contains ("hp") ? "highpass" : "chorus";
        const auto shape = (str (find ("Modulator", { "shape" })) + str (find ("Modulator", { "wave" }))).toLowerCase();
        m.shape = shape.contains ("tri") ? "triangle" : shape.contains ("squ") ? "square" : shape.contains ("saw") ? "saw" : shape.contains ("rand") ? "random" : "sine";
        if (auto k = find ("Modulator", { "depth" }); k.isNotEmpty()) m.depth = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.5))));
        if (auto k = find ("Modulator", { "range" }); k.isNotEmpty()) m.mix = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.5))));
        if (str (find ("Modulator", { "sync" })) == "on") m.sync = "1/4";
        if (auto k = find ("Modulator", { "speed" }); k.isNotEmpty())
        {
            const auto v = str (k);
            if (v.contains ("/"))
            {
                m.sync = v.contains ("16") ? "1/16" : v.contains ("1/8") ? "1/8" : v.contains ("1/2") ? "1/2" : v.contains ("1/1") ? "1/1" : "1/4";
                if (v.containsIgnoreCase ("t") && (m.sync == "1/4" || m.sync == "1/8" || m.sync == "1/16")) m.sync << "t";   // (1/8T, "1/8 triplet")
            }
            else m.rate = (float) juce::jlimit (0.05, 10.0, val (k, 1));
        }
        notes.addIfNotAlreadyThere ("Tempest (modulation) settings are read by the names in the RiffWorks manual: check how it sounds");
    }
    if (on ("Echo"))
    {   // 4x4: FEEDBACK, DAMPING, MIX, and four taps, each with a LEVEL and a DELAY TIME (or tempo-synced)
        auto& d = f.delay;
        d.on = true;
        d.mode = "taps";
        if (auto k = find ("Echo", { "feedback" }); k.isNotEmpty()) d.feedback = (float) (95.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.35))));
        if (auto k = find ("Echo", { "damp" }); k.isNotEmpty()) d.damping = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.5))));
        if (auto k = find ("Echo", { "mix" }); k.isNotEmpty()) d.mix = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.25))));
        const bool synced = str (find ("Echo", { "sync" })) == "on";
        if (synced) d.sync = "1/16";
        for (int t = 0; t < 4; ++t)
        {
            const auto n = juce::String (t + 1);
            auto& tap = d.taps[(size_t) t];
            if (auto k = find ("Echo", { "level", n }); k.isNotEmpty()) tap.level = (float) (100.0 * juce::jlimit (0.0, 1.0, unit (val (k, 0.0))));
            if (auto k = find ("Echo", { "time", n }); k.isNotEmpty())
            {
                const double v = val (k, 375);
                tap.time = (float) juce::jlimit (20.0, 2000.0, v <= 4.0 ? v * 1000.0 : v);   // (seconds, or ms)
                tap.steps = juce::jlimit (1, 16, juce::roundToInt (v <= 4.0 && synced ? v * 4.0 : 2.0));
            }
        }
        notes.addIfNotAlreadyThere ("4x4 (delay) settings are read by the names in the RiffWorks manual: check how it sounds");
    }
    return f;
}

juce::String describeFx (const FxStrip& f)
{
    auto n = [] (double v, int dp = 0) { return juce::String (v, dp).trimCharactersAtEnd (".").replace (".0", ""); };
    auto hz = [&] (double v) { return v >= 1000 ? n (v / 1000.0, 1) + " kHz" : n (v) + " Hz"; };
    auto db = [&] (double v) { return (v > 0 ? "+" : "") + n (v, 1) + " dB"; };
    juce::StringArray out;
    if (f.filter.on)
    {
        juce::String d = f.filter.type == "high" ? "high-pass" : f.filter.type == "band" ? "band-pass" : "low-pass";
        d << ", " << hz (f.filter.cutoff);
        if (f.filter.mode == "envelope") d << ", auto-wah";
        if (f.filter.mode == "sequence") d << ", " << f.filter.numSteps << "-step sequence";
        out.add ("Filter (" + d + ")");
    }
    if (f.drive.on)
    {
        if (f.drive.type == "bands")
        {
            juce::StringArray b; static const char* names[] { "low", "mid", "high" };
            for (int i = 0; i < 3; ++i)
            {
                const auto& x = f.drive.bands[(size_t) i];
                juce::String s = juce::String (names[i]) + " " + db (x.level);
                if (x.shape != "off") s << " " << x.shape;
                b.add (s);
            }
            out.add ("Drive (3 bands: " + b.joinIntoString (", ") + ")");
        }
        else out.add ("Drive (" + f.drive.type + ", " + n (f.drive.amount, 1) + ")");
    }
    if (f.eq.on)
    {
        juce::StringArray e;
        if (f.eq.lowCut >= 20) e.add ("low cut " + hz (f.eq.lowCut));
        if (f.eq.low != 0) e.add (db (f.eq.low) + " at " + hz (f.eq.lowFreq));
        if (f.eq.mid != 0) e.add (db (f.eq.mid) + " at " + hz (f.eq.midFreq));
        if (f.eq.high != 0) e.add (db (f.eq.high) + " at " + hz (f.eq.highFreq));
        if (f.eq.highCut >= 1000) e.add ("high cut " + hz (f.eq.highCut));
        out.add ("EQ" + (e.isEmpty() ? juce::String() : " (" + e.joinIntoString (", ") + ")"));
    }
    if (f.comp.on) out.add ("Compressor (" + n (f.comp.threshold, 1) + " dB, " + n (f.comp.ratio, 1) + ":1)");
    if (f.mod.on) out.add ("Modulation (" + f.mod.type + ", " + (f.mod.sync != "off" ? f.mod.sync : n (f.mod.rate, 2) + " Hz") + ")");
    if (f.delay.on)
    {
        if (f.delay.mode == "taps")
        {
            int taps = 0; for (auto& t : f.delay.taps) taps += t.level > 0 ? 1 : 0;
            out.add ("Delay (" + juce::String (taps) + " taps, " + n (f.delay.feedback) + "% feedback)");
        }
        else out.add ("Delay (" + (f.delay.sync != "off" ? f.delay.sync : n (f.delay.time) + " ms") + ", " + n (f.delay.feedback) + "% feedback)");
    }
    if (f.reverb.on) out.add ("Reverb (" + f.reverb.type + ", " + n (f.reverb.size) + "% size, " + n (f.reverb.mix) + "% mix)");
    return out.joinIntoString (", ");
}

juce::String matchPattern (const juce::String& drummer, const juce::String& part, int beats)
{
    const auto d = drummer.toLowerCase(), p = part.toLowerCase(), all = d + " " + p;
    if (beats == 4)
    {
        const auto squashed = d.retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");
        for (auto& [name, id] : sessionStyles())
        {
            // "MetalHead" says more than the drummer's name does, so a style word in the session wins
            if (! squashed.contains (name) || (juce::String (name) == "mattsorum" && d.contains ("metal"))) continue;
            juce::String pick (id);
            if (pick.startsWith ("genre:"))
            {
                const auto inGenre = DrumPatterns::get().inGenre (pick.fromFirstOccurrenceOf (":", false, false), beats);
                if (inGenre.empty()) break;
                return inGenre.front().id;
            }
            if (p.contains ("half") && (pick == "rf:rock" || pick == "rf:hard-rock")) return "rf:half-time";
            if (p.contains ("half") && pick == "rf:metal") return "rf:half-time-metal";
            if (p.contains ("chorus") && pick == "rf:rock") return "rf:hard-rock";
            return pick;
        }
    }
    auto has = [&] (std::initializer_list<const char*> words) { for (auto w : words) if (all.contains (w)) return true; return false; };
    auto partHas = [&] (std::initializer_list<const char*> words) { for (auto w : words) if (p.contains (w)) return true; return false; };

    juce::String genre = "Rock";
    if (has ({ "metal", "thrash", "death", "djent", "doom", "grind" })) genre = "Metal";
    else if (has ({ "punk", "hardcore" })) genre = "Punk";
    else if (has ({ "blues", "shuffle" }) && ! has ({ "country" })) genre = "Blues";
    else if (has ({ "jazz", "swing", "bebop" })) genre = "Jazz";
    else if (has ({ "country", "bluegrass", "train", "western" })) genre = "Country";
    else if (has ({ "funk" })) genre = "Funk";
    else if (has ({ "reggae", "ska", "dub" })) genre = "Reggae";
    else if (has ({ "hip", "hop", "rap", "boom bap" })) genre = "Hip-Hop";
    else if (has ({ "latin", "bossa", "samba", "salsa", "mambo", "rumba" })) genre = "Latin";
    else if (has ({ "disco", "dance", "house", "techno" })) genre = "Dance";
    else if (has ({ "soul", "motown", "r&b", "rnb" })) genre = "Soul";
    else if (has ({ "pop" })) genre = "Pop";

    if (beats == 3)
        return genre == "Jazz" ? "rf:jazz-waltz" : genre == "Country" ? "rf:country-waltz" : "rf:pop-waltz";
    if (genre == "Metal")
    {
        if (partHas ({ "half" })) return "rf:half-time-metal";
        if (has ({ "blast" })) return "rf:blast-beat";
        if (has ({ "skank" })) return "rf:thrash-skank";
        if (has ({ "gallop" })) return "rf:gallop";
        if (has ({ "double" })) return "rf:double-kick-crash";
        if (partHas ({ "chorus" })) return "rf:heavy-metal-rock";
        return "rf:metal";
    }
    if (genre == "Punk")    return partHas ({ "half" }) ? "rf:hardcore-half-time" : has ({ "pop" }) ? "rf:pop-punk" : "rf:punk";
    if (genre == "Blues")   return has ({ "slow" }) ? "rf:slow-blues" : "rf:blues-shuffle";
    if (genre == "Jazz")    return has ({ "ballad" }) ? "rf:jazz-ballad" : "rf:swing-ride";
    if (genre == "Country") return has ({ "shuffle" }) ? "rf:country-shuffle" : has ({ "two" }) ? "rf:two-step" : "rf:country-train";
    if (genre == "Funk")    return "rf:funk";
    if (genre == "Reggae")  return has ({ "step" }) ? "rf:steppers" : "rf:reggae";
    if (genre == "Hip-Hop") return has ({ "trap" }) ? "rf:trap" : "rf:boom-bap";
    if (genre == "Latin")   return "rf:bossa-nova";
    if (genre == "Dance")   return has ({ "break" }) ? "rf:breakbeat" : "rf:disco";
    if (genre == "Soul")    return "rf:motown";
    if (genre == "Pop")     return has ({ "ballad" }) ? "rf:ballad" : "rf:pop-rock";
    if (partHas ({ "half" })) return "rf:half-time";
    if (has ({ "ballad" })) return "rf:ballad";
    if (has ({ "hard", "heavy" }) || partHas ({ "chorus" })) return "rf:hard-rock";
    return "rf:rock";
}

namespace
{
struct Layer
{
    int index = 0;
    juce::String path, icon, title;   // title: the layer's name in RiffWorks (its take's, "take011", until renamed)
    float gain = 1, pan = 0;
    bool mute = false, solo = false;
    juce::int64 startOffset = 0;
    std::map<juce::String, juce::String> fx;   // 2.4.5: its effects ("Reverb.size" -> "0.95")
};

struct RwRiff
{
    juce::String id, title, notes;
    double tempo = 120;          // BPM (quarter notes)
    int bars = 4, beats = 4;     // as RiffForge counts them (see parseRiff)
    int unit = 4;                // 2.4.5: 8 or 16 for a riff that keeps its x/8 or x/16 (tempo then counts those beats)
    juce::String meterNote;      // how a RiffWorks time signature that isn't x/4 was brought across
    juce::String rwMeter = "4/4";   // the time signature as RiffWorks had it
    double rwTempo = 120;        // the tempo as RiffWorks showed it
    double sampleRate = 44100;
    float riffGain = 1;
    std::map<juce::String, juce::String> fx;   // 2.4.5: its riff effects
    std::vector<Layer> layers;
    bool drumsOn = false;
    juce::String drummer, part;
    float intensity = 0.5f;
    float drumGain = 1;          // InstantDrummer's volume
    double samplesPerBar() const { return beats * 60.0 / tempo * sampleRate; }
    double lengthSamples() const { return bars * samplesPerBar(); }
    bool isBounce() const
    {
        // (paths in the song are zip paths, with / on every system)
        return layers.size() == 1 && layers[0].path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).startsWithIgnoreCase ("MixToRiff");
    }
};

struct Edit { juce::String riff; juce::int64 start = 0, length = 0, offset = 0; };

struct Reader
{
    juce::ZipFile& zip;
    explicit Reader (juce::ZipFile& z) : zip (z) {}

    int find (const juce::String& path) const
    {
        auto p = path.replaceCharacter ('\\', '/');
        if (const int i = zip.getIndexOfFileName (p, true); i >= 0) return i;
        // an absolute path from the computer it was made on: the same file name anywhere in the song
        const auto name = p.fromLastOccurrenceOf ("/", false, false);
        for (int i = 0; i < zip.getNumEntries(); ++i)
            if (zip.getEntry (i)->filename.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).equalsIgnoreCase (name)) return i;
        return -1;
    }
    bool read (int index, juce::MemoryBlock& out) const
    {
        std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (index));
        if (in == nullptr) return false;
        out.reset();
        in->readIntoMemoryBlock (out);
        return true;
    }
    juce::String text (int index) const
    {
        juce::MemoryBlock mb;
        return read (index, mb) ? mb.toString() : juce::String();
    }
};

// WavPack (.wv): how some RiffWorks versions (2.6.1, for one) saved takes. Read from memory with the
// WavPack library (ThirdParty/wavpack). Mono comes out on both sides.
struct WvMemory { const char* data = nullptr; int64_t size = 0, pos = 0; int pushed = -1; };

static int32_t wvRead (void* id, void* out, int32_t n)
{
    auto& m = *static_cast<WvMemory*> (id);
    int32_t done = 0;
    auto* dst = static_cast<char*> (out);
    if (m.pushed >= 0 && n > 0) { *dst++ = (char) m.pushed; m.pushed = -1; ++done; --n; }
    const auto take = (int32_t) juce::jlimit ((int64_t) 0, (int64_t) n, m.size - m.pos);
    std::memcpy (dst, m.data + m.pos, (size_t) take);
    m.pos += take;
    return done + take;
}
static int64_t wvGetPos (void* id) { auto& m = *static_cast<WvMemory*> (id); return m.pos - (m.pushed >= 0 ? 1 : 0); }
static int wvSetAbs (void* id, int64_t p) { auto& m = *static_cast<WvMemory*> (id); if (p < 0 || p > m.size) return -1; m.pos = p; m.pushed = -1; return 0; }
static int wvSetRel (void* id, int64_t d, int mode)
{
    auto& m = *static_cast<WvMemory*> (id);
    const int64_t base = mode == SEEK_SET ? 0 : mode == SEEK_CUR ? wvGetPos (id) : m.size;
    return wvSetAbs (id, base + d);
}
static int wvPushBack (void* id, int c) { auto& m = *static_cast<WvMemory*> (id); m.pushed = c; return c; }
static int64_t wvLength (void* id) { return static_cast<WvMemory*> (id)->size; }
static int wvCanSeek (void*) { return 1; }

std::shared_ptr<juce::AudioBuffer<float>> decodeWavPack (const juce::MemoryBlock& mb, juce::String& found)
{
    WvMemory mem { static_cast<const char*> (mb.getData()), (int64_t) mb.getSize() };
    WavpackStreamReader64 reader {};
    reader.read_bytes = wvRead; reader.get_pos = wvGetPos; reader.set_pos_abs = wvSetAbs; reader.set_pos_rel = wvSetRel;
    reader.push_back_byte = wvPushBack; reader.get_length = wvLength; reader.can_seek = wvCanSeek;
    char error[128] = {};
    auto* wpc = WavpackOpenFileInputEx64 (&reader, &mem, nullptr, error, 0, 0);
    if (wpc == nullptr) { found = "WavPack it couldn't open (" + juce::String (error) + ")"; return nullptr; }
    const int channels = WavpackGetNumChannels (wpc);
    const int64_t frames = WavpackGetNumSamples64 (wpc);
    const bool isFloat = (WavpackGetMode (wpc) & MODE_FLOAT) != 0;
    const int bits = WavpackGetBytesPerSample (wpc) * 8;
    found = "WavPack, " + juce::String (isFloat ? "32-bit float" : juce::String (WavpackGetBitsPerSample (wpc)) + "-bit") + (channels == 1 ? " mono, " : " stereo, ")
          + juce::String ((juce::int64) frames) + " frames";
    std::shared_ptr<juce::AudioBuffer<float>> buf;
    if (channels >= 1 && frames > 0 && frames < std::numeric_limits<int>::max())
    {
        buf = std::make_shared<juce::AudioBuffer<float>> (2, (int) frames);
        buf->clear();
        const float scale = isFloat ? 1.0f : 1.0f / (float) (1u << (bits - 1));
        std::vector<int32_t> block ((size_t) 4096 * (size_t) channels);
        int64_t at = 0;
        while (at < frames)
        {
            const auto got = (int64_t) WavpackUnpackSamples (wpc, block.data(), 4096);
            if (got <= 0) break;
            for (int64_t i = 0; i < got && at + i < frames; ++i)
                for (int c = 0; c < juce::jmin (2, channels); ++c)
                {
                    const int32_t s = block[(size_t) (i * channels + c)];
                    float v;
                    if (isFloat) std::memcpy (&v, &s, 4); else v = (float) s * scale;
                    if (! std::isfinite (v)) v = 0;
                    buf->setSample (c, (int) (at + i), v);
                    if (channels == 1) buf->setSample (1, (int) (at + i), v);
                }
            at += got;
        }
        if (at < frames) found << " (only " << juce::String ((juce::int64) at) << " could be read)";
        if (at == 0) buf.reset();
    }
    WavpackCloseFile (wpc);
    return buf;
}

// A take's audio: 16-bit (.psi) or 32-bit float (.psf), stereo unless its length says mono; or WavPack (.wv).
std::shared_ptr<juce::AudioBuffer<float>> decode (const juce::MemoryBlock& mb, const juce::String& name, double expectedFrames, juce::String& found)
{
    if (mb.getSize() >= 4 && std::memcmp (mb.getData(), "wvpk", 4) == 0) return decodeWavPack (mb, found);
    const bool isFloat = name.endsWithIgnoreCase (".psf");
    if (! isFloat && ! name.endsWithIgnoreCase (".psi")) return nullptr;
    const int bytesPerSample = isFloat ? 4 : 2;
    const auto total = (juce::int64) mb.getSize() / bytesPerSample;
    const bool mono = expectedFrames > 0 && std::abs ((double) total - expectedFrames) < std::abs ((double) total / 2 - expectedFrames);
    const int channels = mono ? 1 : 2;
    const auto frames = total / channels;
    found = juce::String (isFloat ? "32-bit float" : "16-bit") + (mono ? " mono, " : " stereo, ") + juce::String (frames) + " frames"
          + (expectedFrames > 0 ? " (riff length " + juce::String ((juce::int64) std::llround (expectedFrames)) + ")" : juce::String());
    if (frames <= 0 || frames > std::numeric_limits<int>::max()) return nullptr;
    auto buf = std::make_shared<juce::AudioBuffer<float>> (2, (int) frames);
    auto* L = buf->getWritePointer (0);
    auto* R = buf->getWritePointer (1);
    const auto* bytes = static_cast<const char*> (mb.getData());
    for (juce::int64 i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
        {
            const auto at = (size_t) ((i * channels + c) * bytesPerSample);
            float v;
            if (isFloat) { uint32_t u = juce::ByteOrder::littleEndianInt (bytes + at); std::memcpy (&v, &u, 4); }
            else v = (float) (int16_t) juce::ByteOrder::littleEndianShort (bytes + at) / 32768.0f;
            if (! std::isfinite (v)) v = 0;
            (c == 0 ? L : R)[i] = v;
            if (mono) R[i] = v;
        }
    return buf;
}

// folder: where the .rif is in the song (riffs/<folder>/<id>.rif), for takes listed without their path
RwRiff parseRiff (const juce::String& id, const std::map<juce::String, juce::String>& k, const juce::String& folder = {})
{
    const auto pre = "." + id + ".";
    auto get = [&] (const juce::String& key, const juce::String& def = {}) { auto it = k.find (pre + key); return it == k.end() ? def : it->second; };
    RwRiff r;
    r.id = id;
    r.title = get ("title", id);
    r.notes = get ("notes");
    if (const double t = get ("transport.tempo").getDoubleValue(); t > 0) r.tempo = t / 1000.0;
    r.bars = juce::jmax (1, get ("transport.length", "4").getIntValue());
    r.beats = juce::jlimit (1, 16, get ("transport.timesignumerator", "4").getIntValue());
    r.rwTempo = r.tempo;
    r.rwMeter = juce::String (r.beats) + "/" + juce::String (juce::jmax (1, get ("transport.timesigdenominator", "4").getIntValue()));
    // RiffWorks counts its tempo in quarter notes whatever the time signature: a bar of 4/16 is one
    // quarter note long. RiffForge's riffs are x/4, so other signatures become x/4 riffs exactly as long.
    if (const int den = get ("transport.timesigdenominator", "4").getIntValue(); den > 0 && den != 4)
    {
        const auto was = juce::String (r.beats) + "/" + juce::String (den);
        const double quarters = r.beats * 4.0 / den;   // per bar
        if (std::abs (quarters - std::round (quarters)) < 1e-9 && quarters >= 1)
        {
            r.beats = (int) std::lround (quarters);                                       // 6/8 -> 3/4, 4/16 -> 1/4
            if (r.beats == 1 && r.bars % 4 == 0) { r.beats = 4; r.bars /= 4; }            // ... 4 bars of 1/4 -> 1 bar of 4/4
            else if (r.beats == 2 && r.bars % 2 == 0 && den > 8) { r.beats = 4; r.bars /= 2; }
            r.meterNote = was + " in RiffWorks: " + juce::String (r.beats) + "/4 here (same length)";
        }
        else
        {   // 7/8, 9/8...: counted in eighths (or 16ths) at double (or 4x) the tempo. 2.4.5: RiffForge has real
            // x/8 and x/16 riffs, which play exactly that (a beat is an eighth), so they keep their signature.
            r.tempo *= den / 4.0;
            if (den == 8 || den == 16) r.unit = den;
            else r.meterNote = was + " in RiffWorks: " + juce::String (r.beats) + "/4 here at " + Project::bpmText (r.tempo) + " BPM (same length)";
        }
    }
    if (const double sr = get ("transport.samplerate").getDoubleValue(); sr > 1000) r.sampleRate = sr;
    if (auto g = get ("riffgain.riffgain"); g.isNotEmpty()) r.riffGain = (float) g.getDoubleValue();
    // 2.4.5: the effects: the riff's (rifffx) and each layer's, by the effect's name
    auto effectsOf = [&] (const juce::String& where)
    {
        static const juce::StringArray names { "Compressor", "Eq", "Reverb", "Overdrive", "Echo", "Modulator", "AutoWah" };
        std::map<juce::String, juce::String> out;
        const auto from = pre + where + ".";
        for (auto it = k.lower_bound (from); it != k.end() && it->first.startsWith (from); ++it)
        {
            const auto rest = it->first.substring (from.length());
            if (names.contains (rest.upToFirstOccurrenceOf (".", false, false))) out[rest] = it->second;
        }
        return out;
    };
    r.fx = effectsOf ("rifffx");

    std::set<int> indices;
    for (auto& [key, v] : k)
        if (key.startsWith (pre + "recorder.layer"))
        {
            auto rest = key.substring ((pre + "recorder.layer").length());
            const auto digits = rest.initialSectionContainingOnly ("0123456789");
            if (digits.isNotEmpty()) indices.insert (digits.getIntValue());
        }
    for (int i : indices)
    {
        const auto L = "layer" + juce::String (i);
        Layer l;
        l.index = i;
        l.path = get ("recorder." + L + ".fullpath");
        if (l.path.isEmpty())
            if (auto file = get ("recorder." + L); file.isNotEmpty()) l.path = "riffs/" + (folder.isNotEmpty() ? folder : id) + "/" + file;
        if (l.path.isEmpty()) continue;
        l.icon = get (L + ".icon");
        l.title = get (L + ".title").trim();
        if (auto g = get (L + ".gain.gain"); g.isNotEmpty()) l.gain = (float) g.getDoubleValue();
        if (get (L + ".Panner.power", "on") != "off") l.pan = juce::jlimit (-1.0f, 1.0f, (float) get (L + ".Panner.pan.pan").getDoubleValue());
        l.mute = get (L + ".mute") == "on";
        l.solo = get (L + ".solo") == "on";
        l.startOffset = get ("recorder." + L + ".startoffset").getLargeIntValue();
        l.fx = effectsOf (L);
        r.layers.push_back (l);
    }
    r.drumsOn = get ("drumbay.drummer.power") == "on";
    r.drummer = get ("drumbay.Drummer");
    r.part = get ("drumbay.Part");
    if (auto i = get ("drumbay.drummer.Intensity"); i.isNotEmpty()) r.intensity = juce::jlimit (0.0f, 1.0f, (float) i.getDoubleValue() / 100.0f);
    if (auto g = get ("drumbay.drummer.Gain"); g.isNotEmpty()) r.drumGain = juce::jlimit (0.0f, 8.0f, (float) g.getDoubleValue());
    if (r.drummer == "None" || r.drummer.isEmpty()) r.drumsOn = false;
    return r;
}

juce::String drummerLabel (const RwRiff& r)
{
    auto name = r.drummer.fromFirstOccurrenceOf (".", false, false);   // "DrumsOnDemand.HabaneroGroove" -> "HabaneroGroove"
    if (name.isEmpty()) name = r.drummer;
    return r.part.isNotEmpty() && r.part != "None" ? name + " - " + r.part : name;
}
}

namespace { juce::File& exportSearchFolder(); }

std::optional<Import> importSong (const juce::File& f, juce::String& error, std::function<void (float, const juce::String&)> progress,
                                  const juce::File& songExport)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) { error = "Couldn't open " + f.getFileName(); return std::nullopt; }
    // (no export given: the importer looks next to the song, see exportSearchFolder)
    exportSearchFolder() = songExport == juce::File() ? f.getParentDirectory() : juce::File();
    auto im = importSong (in, f.getFileName(), error, std::move (progress), songExport);
    exportSearchFolder() = juce::File();
    return im;
}

juce::Array<juce::File> exportCandidates (const juce::File& folder, double seconds, const juce::StringArray& names)
{
    juce::Array<juce::File> out;
    if (! folder.isDirectory() || seconds <= 0) return out;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    auto words = [] (const juce::String& s)
    {
        juce::StringArray w;
        w.addTokens (s.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789 #"), " ", "");
        w.removeEmptyStrings();
        w.removeDuplicates (false);
        return w;
    };
    std::vector<std::pair<double, juce::File>> scored;
    for (const auto& e : juce::RangedDirectoryIterator (folder, false, fm.getWildcardForAllFormats(), juce::File::findFiles))
    {
        const auto f = e.getFile();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->sampleRate <= 0) continue;
        const double len = (double) r->lengthInSamples / r->sampleRate;
        if (std::abs (len - seconds) > 3.0) continue;
        const auto fw = words (f.getFileNameWithoutExtension());
        double best = 0;
        for (auto& n : names)
        {
            const auto nw = words (n);
            int common = 0;
            for (auto& w : fw) common += nw.contains (w);
            if (! fw.isEmpty() && ! nw.isEmpty()) best = juce::jmax (best, (double) common / (double) juce::jmin (fw.size(), nw.size()));
        }
        scored.push_back ({ best - std::abs (len - seconds) * 0.01, f });
    }
    std::sort (scored.begin(), scored.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    for (auto& s : scored) out.add (s.second);
    return out;
}

namespace
{
    juce::File& exportSearchFolder() { static thread_local juce::File f; return f; }

    // The song's export (any format RiffForge reads), stereo, at the song's sample rate.
    std::shared_ptr<juce::AudioBuffer<float>> readExport (const juce::File& f, double rate, juce::String& found)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60 * 30)) return nullptr;
        const int n = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> raw (2, n);
        reader->read (&raw, 0, n, 0, true, true);
        found = reader->getFormatName() + ", " + juce::String (reader->sampleRate, 0) + " Hz, " + juce::String (n / reader->sampleRate, 1) + " s";
        if (std::abs (reader->sampleRate - rate) < 0.5) return std::make_shared<juce::AudioBuffer<float>> (std::move (raw));
        const double ratio = reader->sampleRate / rate;
        const int m = (int) std::floor (n / ratio);
        auto out = std::make_shared<juce::AudioBuffer<float>> (2, m);
        for (int c = 0; c < 2; ++c)
        {
            juce::LagrangeInterpolator li;
            li.process (ratio, raw.getReadPointer (c), out->getWritePointer (c), m);
        }
        return out;
    }

    // Where `part` (the guitars) best lines up in `whole` (the export), in samples: within +/- maxShift,
    // from 1 kHz energy envelopes (fast), then to the sample around that.
    juce::int64 alignment (const std::vector<float>& whole, const std::vector<float>& part, double rate, double maxShiftSeconds)
    {
        const int dec = juce::jmax (1, (int) (rate / 1000.0));
        auto env = [&] (const std::vector<float>& x, size_t count)
        {
            std::vector<float> e (count / (size_t) dec);
            for (size_t i = 0; i < e.size(); ++i) { float s = 0; for (int k = 0; k < dec; ++k) s += std::abs (x[i * (size_t) dec + (size_t) k]); e[i] = s; }
            return e;
        };
        const size_t span = juce::jmin (part.size(), whole.size(), (size_t) (rate * 40));
        const auto ew = env (whole, juce::jmin (whole.size(), span + (size_t) (rate * maxShiftSeconds) + 1));
        const auto ep = env (part, span);
        const int maxLag = (int) (maxShiftSeconds * 1000.0);
        int bestLag = 0; double best = -1;
        for (int lag = 0; lag <= maxLag; ++lag)   // the export can start later (a lead-in), not earlier
        {
            double s = 0;
            for (size_t i = 0; i < ep.size() && i + (size_t) lag < ew.size(); ++i) s += (double) ep[i] * ew[i + (size_t) lag];
            if (s > best) { best = s; bestLag = lag; }
        }
        juce::int64 bestFine = (juce::int64) bestLag * dec; best = -1;
        const size_t fineSpan = juce::jmin (span, (size_t) (rate * 5));
        for (juce::int64 o = juce::jmax ((juce::int64) 0, (juce::int64) bestLag * dec - dec); o <= (juce::int64) bestLag * dec + dec; ++o)
        {
            double s = 0;
            for (size_t i = 0; i < fineSpan && (size_t) o + i < whole.size(); ++i) s += (double) part[i] * whole[(size_t) o + i];
            if (s > best) { best = s; bestFine = o; }
        }
        return bestFine;
    }
}

std::optional<Import> importSong (juce::InputStream& in, const juce::String& fileName, juce::String& error,
                                  std::function<void (float, const juce::String&)> progress, const juce::File& songExport)
{
    auto say = [&] (float p, const juce::String& what) { if (progress) progress (p, what); };
    juce::ZipFile zip (in);
    Reader rd (zip);
    // A song has song.sng. A riff exported on its own (.rwr) has just the riff's .rif and takes.
    const int songIndex = rd.find ("song.sng");
    bool hasRiff = false;
    for (int i = 0; i < zip.getNumEntries(); ++i) hasRiff |= zip.getEntry (i)->filename.endsWithIgnoreCase (".rif");
    if (zip.getNumEntries() == 0)
    {
        // Not a zip at all. A file that's nothing but zeros (or empty) was a song once, most likely:
        // a copy or save that didn't finish, a failing drive, or a cloud file that never downloaded.
        bool blank = true;
        juce::int64 size = 0;
        if (in.setPosition (0))
        {
            char buf[65536];
            for (int got; blank && (got = in.read (buf, (int) sizeof (buf))) > 0;)
            {
                size += got;
                for (int i = 0; i < got; ++i) if (buf[i] != 0) { blank = false; break; }
            }
        }
        else blank = false;
        if (blank)
            error = fileName + (size == 0 ? juce::String (" is empty") : " is blank: all " + juce::File::descriptionOfSizeInBytes (size) + " of it are zeros")
                  + ", so there's no song left in it to open. This happens when a file is damaged: a copy or save that didn't finish, "
                    "a failing drive, or a cloud-synced file that never finished downloading. Try another copy of the song, or a backup.";
        else
            error = fileName + " isn't a RiffWorks song or riff, or it's damaged (it isn't the kind of file RiffWorks saves).";
        return std::nullopt;
    }
    if (songIndex < 0 && ! hasRiff) { error = fileName + " isn't a RiffWorks song or riff."; return std::nullopt; }
    const bool riffFile = songIndex < 0;
    const auto song = riffFile ? std::map<juce::String, juce::String>() : readKeys (rd.text (songIndex));

    Import im;
    im.riffFile = riffFile;
    im.files.add (fileName);
    auto& p = im.project;
    p.importedFrom = importMark ("RiffWorks", fileName);   // 2.4.5: kept with the song (CloudForge shows it as started in RiffWorks)
    auto log = [&] (const juce::String& s) { im.log.add (s); };
    auto note = [&] (const juce::String& s) { if (im.notes.addIfNotAlreadyThere (s)) log ("NOTE: " + s); };
    // 2.4.5: the grade's effects part: each effect that was on counts 1 when it came across exactly, 0.8
    // when read by the manual's names (no song to check them against yet), and 0.1 less for each setting
    // that came across differently (no lower than half)
    auto scoreFx = [&] (const std::map<juce::String, juce::String>& fx, const juce::StringArray& why)
    {
        int on = 0, manual = 0, diffs = 0;
        for (auto name : { "Compressor", "Eq", "Reverb", "Overdrive", "AutoWah", "Modulator", "Echo" })
            if (auto it = fx.find (juce::String (name) + ".bypass"); it != fx.end() && it->second.trim() == "on")
            {
                ++on;
                if (juce::String (name) == "AutoWah" || juce::String (name) == "Modulator" || juce::String (name) == "Echo") ++manual;
            }
        for (auto& w : why) if (! w.contains ("names in the RiffWorks manual")) ++diffs;
        if (on == 0) return;
        im.fxEffects += on;
        im.fxPoints += juce::jmax (0.5 * on, on - 0.2 * manual - 0.1 * diffs);
    };
    {
        auto get = [&] (const char* k) { auto it = song.find (k); return it == song.end() ? juce::String ("?") : it->second; };
        log ("File: " + fileName + " (" + juce::String (zip.getNumEntries()) + " files inside" + (riffFile ? ", a single riff" : "") + ")");
        log ("RiffWorks version: " + get ("productversion") + " " + get ("productname"));
        if (! riffFile) log ("Song: " + get (".app.currentsongname") + ", master gain " + get (".app.lb.mastergain.mastergain"));
    }

    // ---------------------------------------------------------------- riffs
    std::map<juce::String, RwRiff> riffs;
    // Two riffs can have the same id in a song (riffs/riff5/riff5.rif and riffs/riff39/riff5.rif): both
    // are kept (the second as riff5~2), and each song block is matched to the one its length fits.
    std::map<juce::String, std::vector<juce::String>> sameId;
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto name = zip.getEntry (i)->filename.replaceCharacter ('\\', '/');
        if (! name.endsWithIgnoreCase (".rif")) continue;
        const auto fileId = name.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
        const auto folder = name.upToLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("/", false, false);
        auto id = fileId;
        for (int n = 2; riffs.count (id); ++n) id = fileId + "~" + juce::String (n);
        if (id.equalsIgnoreCase ("TAPERIFF"))   // the song's own layers (across the whole song)
        {
            if (! parseRiff (id, readKeys (rd.text (i))).layers.empty())
                note ("Song layers (recorded across the whole song rather than in a riff) aren't imported.");
            continue;
        }
        riffs[id] = parseRiff (fileId, readKeys (rd.text (i)), folder);
        auto& r = riffs[id];
        r.id = id;
        sameId[fileId].push_back (id);
        if (r.meterNote.isNotEmpty()) log ("  " + r.meterNote);
        log ("Riff " + id + " \"" + r.title + "\": " + juce::String (r.tempo, 3) + " BPM, " + juce::String (r.bars) + " bars of " + juce::String (r.beats)
             + ", " + juce::String (r.sampleRate, 0) + " Hz, riff gain " + juce::String (r.riffGain, 3) + (r.isBounce() ? ", a Mix To Riff bounce" : ""));
        for (auto& l : r.layers)
            log ("  layer " + juce::String (l.index) + (l.title.isNotEmpty() ? " \"" + l.title + "\"" : juce::String()) + ": " + l.path.fromLastOccurrenceOf ("/", false, false) + ", gain " + juce::String (l.gain, 3) + ", pan " + juce::String (l.pan, 2)
                 + (l.mute ? ", muted" : "") + (l.solo ? ", solo" : "") + (l.startOffset != 0 ? ", starts at " + juce::String (l.startOffset) : juce::String())
                 + (l.icon.isNotEmpty() ? ", icon " + l.icon : juce::String()));
        log ("  InstantDrummer: " + juce::String (r.drumsOn ? "on" : "off") + ", " + (r.drummer.isEmpty() ? juce::String ("none") : r.drummer)
             + (r.part.isNotEmpty() ? ", part " + r.part : juce::String()) + ", intensity " + juce::String (r.intensity * 100.0f, 0) + ", volume " + juce::String (r.drumGain, 3));
    }
    if (riffs.empty()) { error = fileName + " has no riffs in it."; return std::nullopt; }

    // ---------------------------------------------------------------- the timeline
    std::vector<Edit> edits;
    {
        std::set<int> numbers;
        for (auto& [key, v] : song)
            if (key.startsWith (".app.lb.rs.edit"))
                numbers.insert (key.substring (15).initialSectionContainingOnly ("0123456789").getIntValue());
        for (int n : numbers)
        {
            const auto pre = ".app.lb.rs.edit" + juce::String (n) + ".";
            auto get = [&] (const char* k) { auto it = song.find (pre + k); return it == song.end() ? juce::String() : it->second; };
            Edit e { get ("riff"), get ("start").getLargeIntValue(), get ("length").getLargeIntValue(), get ("offset").getLargeIntValue() };
            if (auto same = sameId.find (e.riff); same != sameId.end() && same->second.size() > 1)
            {
                // the riff with this id whose length the block's length fits (a whole number of passes)
                double best = 1e18;
                for (auto& cand : same->second)
                {
                    const double len = riffs[cand].lengthSamples();
                    if (len <= 0) continue;
                    const double times = (double) e.length / len;
                    const double miss = std::abs (times - std::max (1.0, std::round (times))) * len;
                    if (miss < best) { best = miss; e.riff = cand; }
                }
            }
            if (riffs.count (e.riff) && e.length > 0) edits.push_back (e);
        }
        std::sort (edits.begin(), edits.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        log ("Timeline: " + juce::String ((int) edits.size()) + " blocks (of " + juce::String ((int) numbers.size()) + " in the file)");
        for (auto& e : edits)
            log ("  " + e.riff + " at " + juce::String (e.start) + " for " + juce::String (e.length) + (e.offset != 0 ? ", offset " + juce::String (e.offset) : juce::String()));
        // No timeline and one riff: the song is that riff played once (what RiffWorks exports then),
        // so an export of it can be lined up and used for the drums.
        if (edits.empty() && ! riffFile)
        {
            std::vector<juce::String> real;
            for (auto& [id, r] : riffs) if (! r.isBounce() && ! r.layers.empty()) real.push_back (id);
            if (real.size() == 1)
            {
                const auto& r = riffs[real[0]];
                edits.push_back ({ real[0], 0, (juce::int64) std::llround (r.lengthSamples()), 0 });
                log ("No timeline: the song is its one riff (" + r.title + "), played once");
            }
        }
    }
    const float masterGain = [&] { auto it = song.find (".app.lb.mastergain.mastergain"); return it == song.end() ? 1.0f : (float) it->second.getDoubleValue(); }();
    juce::int64 songLength = 0;
    for (auto& e : edits) songLength = juce::jmax (songLength, e.start + e.length);

    // A bounce of the whole song (Mix To Riff) has the drums in it. It's used for them, and isn't a
    // riff of its own unless the song plays it.
    std::set<juce::String> usedInSong;
    for (auto& e : edits) usedInSong.insert (e.riff);
    juce::String bounceId;
    for (auto& [id, r] : riffs)
        if (r.isBounce() && ! usedInSong.count (id) && songLength > 0 && std::abs (r.lengthSamples() - (double) songLength) < r.samplesPerBar())
            bounceId = id;
    log (bounceId.isNotEmpty() ? "Bounce of the whole song: " + bounceId : juce::String ("No bounce of the whole song"));
    if (bounceId.isNotEmpty()) im.bounceRiff = riffs[bounceId].title;

    // ---------------------------------------------------------------- audio
    say (0.05f, "Reading the takes");
    std::map<juce::String, std::shared_ptr<juce::AudioBuffer<float>>> audio;   // by path in the zip
    int numFiles = 0, done = 0;
    for (auto& [id, r] : riffs) numFiles += (int) r.layers.size();
    for (auto& [id, r] : riffs)
        for (auto& l : r.layers)
        {
            say (0.05f + 0.35f * (float) done++ / (float) juce::jmax (1, numFiles), "Reading the takes");
            if (audio.count (l.path)) continue;
            if (! r.isBounce()) ++im.takesTotal;
            const int idx = rd.find (l.path);
            juce::MemoryBlock mb;
            if (idx < 0 || ! rd.read (idx, mb)) { if (! r.isBounce()) ++im.takesMissing; note ("A take in " + r.title + " is missing from the file (" + l.path.fromLastOccurrenceOf ("/", false, false) + ")."); audio[l.path] = nullptr; continue; }
            juce::String found;
            auto buf = decode (mb, l.path, r.lengthSamples(), found);
            log ("Read " + l.path + ": " + (buf != nullptr || found.isNotEmpty() ? found : juce::String ("unknown format, ") + juce::String ((juce::int64) mb.getSize()) + " bytes"));
            if (buf == nullptr && ! r.isBounce()) ++im.takesMissing;
            if (buf == nullptr && found.startsWith ("WavPack")) note ("A take in " + r.title + " is WavPack that couldn't be read, maybe damaged (" + l.path.fromLastOccurrenceOf ("/", false, false) + ").");
            else if (buf == nullptr) note ("A take in " + r.title + " is in a format RiffForge doesn't know (" + l.path.fromLastOccurrenceOf ("/", false, false) + ").");
            audio[l.path] = buf;
        }

    // A riff's layers as RiffWorks mixed them (for taking the guitars out of a bounce), mono.
    auto riffMix = [&] (const RwRiff& r)
    {
        std::vector<float> mix ((size_t) std::llround (r.lengthSamples()), 0.0f);
        const bool anySolo = std::any_of (r.layers.begin(), r.layers.end(), [] (auto& l) { return l.solo; });
        for (auto& l : r.layers)
        {
            const auto& a = audio[l.path];
            if (a == nullptr || l.mute || (anySolo && ! l.solo)) continue;
            const float g = l.gain * r.riffGain, gl = g * juce::jmin (1.0f, 1.0f - l.pan), gr = g * juce::jmin (1.0f, 1.0f + l.pan);
            const auto* L = a->getReadPointer (0); const auto* R = a->getReadPointer (1);
            for (juce::int64 i = 0; i < (juce::int64) mix.size(); ++i)
            {
                const auto s = i - l.startOffset;
                if (s >= 0 && s < a->getNumSamples()) mix[(size_t) i] += 0.5f * (gl * L[s] + gr * R[s]);
            }
        }
        return mix;
    };

    // ---------------------------------------------------------------- the song's export (when there's no bounce)
    // Given, or looked for next to the song: up to three audio files as long as the song, closest name
    // first, each lined up against the guitars and kept only if they're in it (a drums-only file of the
    // same length, say, is passed over for the next).
    std::shared_ptr<juce::AudioBuffer<float>> exportAudio;
    juce::File exportFile;
    if (bounceId.isEmpty() && ! riffFile && songLength > 0 && ! edits.empty())
    {
        const double rate = riffs[edits.front().riff].sampleRate;
        juce::Array<juce::File> tries;
        if (songExport != juce::File()) tries.add (songExport);
        else if (exportSearchFolder() != juce::File())
        {
            tries = exportCandidates (exportSearchFolder(), (double) songLength / rate,
                                      { fileName.upToLastOccurrenceOf (".", false, false), song.count (".app.currentsongname") ? song.at (".app.currentsongname") : juce::String() });
            if (tries.size() > 3) tries.removeRange (3, tries.size());
            log (tries.isEmpty() ? juce::String ("No export of the song next to it (an audio file as long as the song)")
                                 : "Possible exports of the song next to it: " + [&] { juce::StringArray n; for (auto& f : tries) n.add (f.getFileName()); return n.joinIntoString (", "); }());
        }
        for (auto& f : tries) im.exportsTried.add (f.getFileName());
        im.exportChosen = songExport != juce::File();
        // the guitars as RiffWorks played them, for lining up (the first 45 s at most)
        std::vector<float> guitars;
        if (! tries.isEmpty())
        {
            guitars.assign ((size_t) juce::jmin (songLength, (juce::int64) (rate * 45)), 0.0f);
            std::map<juce::String, std::vector<float>> m;
            for (auto& e : edits)
            {
                if (! m.count (e.riff)) m[e.riff] = riffMix (riffs[e.riff]);
                const auto& mm = m[e.riff];
                if (mm.empty()) continue;
                for (juce::int64 i = 0; i < e.length && e.start + i < (juce::int64) guitars.size(); ++i)
                    guitars[(size_t) (e.start + i)] += mm[(size_t) ((i + e.offset) % (juce::int64) mm.size())];
            }
        }
        for (auto& f : tries)
        {
            say (0.42f, "Reading the song's export");
            juce::String found;
            auto ex = readExport (f, rate, found);
            if (ex == nullptr) { log ("Song export " + f.getFileName() + ": couldn't be read"); if (songExport != juce::File()) note ("The song's export (" + f.getFileName() + ") couldn't be read, so the drums are a RiffForge pattern in the drummer's style."); continue; }
            std::vector<float> mono ((size_t) ex->getNumSamples());
            for (int i = 0; i < ex->getNumSamples(); ++i) mono[(size_t) i] = 0.5f * (ex->getSample (0, i) + ex->getSample (1, i));
            const auto shift = alignment (mono, guitars, rate, 4.0);   // RiffWorks' export starts with the song; allow for a lead-in
            // a quick look: are these guitars in it?
            double gx = 0, gg = 0, xx = 0;
            for (size_t i = 0; i < guitars.size() && (size_t) shift + i < mono.size(); ++i)
            {
                const double x = mono[(size_t) shift + i], g = guitars[i];
                gx += g * x; gg += g * g; xx += x * x;
            }
            const double k = gg > 1e-9 ? gx / gg : 0.0, left = xx > 1e-12 ? (xx - 2 * k * gx + k * k * gg) / xx : 1.0;
            const bool fits = k > 0.4 && k < 1.6 && left < 0.6;
            log ("Song export " + f.getFileName() + ": " + found + ", the song starts " + juce::String (shift * 1000.0 / rate, 0) + " ms in, guitars at "
                 + juce::String (k, 2) + "x, " + juce::String (100.0 * left, 0) + "% left" + (fits || songExport != juce::File() ? juce::String() : " -> not this song's export"));
            if (! fits && songExport == juce::File()) continue;
            exportFile = f;
            exportAudio = std::make_shared<juce::AudioBuffer<float>> (2, (int) juce::jmax ((juce::int64) 1, (juce::int64) ex->getNumSamples() - shift));
            for (int c = 0; c < 2; ++c) exportAudio->copyFrom (c, 0, *ex, c, (int) shift, exportAudio->getNumSamples());
            break;
        }
    }
    im.songExport = exportFile;

    // ---------------------------------------------------------------- drums from the bounce
    std::map<juce::String, DrumPattern> transcribed;
    std::map<juce::String, double> bounceDrumRms;   // how loud a riff's drums are in the bounce (without the master volume)
    const juce::AudioBuffer<float>* bounceAudio = bounceId.isNotEmpty() ? audio[riffs[bounceId].layers[0].path].get() : exportAudio.get();
    if (bounceAudio != nullptr)
    {
        say (0.45f, exportAudio != nullptr ? "Finding the drums in the song's export" : "Finding the drums in the song's bounce");
        const auto& b = *bounceAudio;
        const auto n = (juce::int64) juce::jmin ((juce::int64) b.getNumSamples(), songLength);
        std::vector<float> residual ((size_t) n);
        for (juce::int64 i = 0; i < n; ++i) residual[(size_t) i] = 0.5f * (b.getSample (0, (int) i) + b.getSample (1, (int) i));
        double bounceEnergy = 0, leftEnergy = 0;
        for (auto v : residual) bounceEnergy += (double) v * v;
        std::map<juce::String, std::vector<float>> mixes;
        std::vector<float> gains;
        for (auto& e : edits)
        {
            auto& r = riffs[e.riff];
            if (! mixes.count (e.riff)) mixes[e.riff] = riffMix (r);
            const auto& m = mixes[e.riff];
            if (m.empty()) continue;
            // how loud the guitars are in the bounce here (least squares), then take them away
            double gb = 0, gg = 0;
            for (juce::int64 i = 0; i < e.length && e.start + i < n; ++i)
            {
                const double g = m[(size_t) ((i + e.offset) % (juce::int64) m.size())] * masterGain;
                gb += g * residual[(size_t) (e.start + i)]; gg += g * g;
            }
            const double k = gg > 1e-9 ? gb / gg : 1.0;
            if (gg > 1e-9) gains.push_back ((float) k);
            for (juce::int64 i = 0; i < e.length && e.start + i < n; ++i)
                residual[(size_t) (e.start + i)] -= (float) (k * m[(size_t) ((i + e.offset) % (juce::int64) m.size())] * masterGain);
        }
        for (auto v : residual) leftEnergy += (double) v * v;
        std::sort (gains.begin(), gains.end());
        const float typicalGain = gains.empty() ? 0.0f : gains[gains.size() / 2];
        // Only when the bounce really is this song: the guitars line up and account for much of it.
        // (An export went through RiffWorks' master output, so its guitars can be quieter or louder
        // than the takes: 0.6x to 1x in four songs. A bounce in the file is close to 1x.)
        const float lo = exportAudio != nullptr ? 0.4f : 0.7f, hi = exportAudio != nullptr ? 1.6f : 1.4f;
        const bool matches = typicalGain > lo && typicalGain < hi && leftEnergy < 0.6 * bounceEnergy;
        log ("Bounce check: guitars at " + juce::String (typicalGain, 3) + "x in the bounce, " + juce::String (100.0 * leftEnergy / juce::jmax (1e-12, bounceEnergy), 1)
             + "% of its energy left once they're taken away -> " + (matches ? "used for the drums" : "not used"));
        im.usedExport = matches && exportAudio != nullptr;
        im.exportRejected = ! matches && exportAudio != nullptr;
        if (! matches)
            note (exportAudio != nullptr
                  ? "The export (" + exportFile.getFileName() + ") doesn't match this song's riffs, so the drums are a RiffForge pattern in the drummer's style."
                  : "The song has a bounce (" + riffs[bounceId].title + ") that doesn't match its riffs, so the drums couldn't be taken from it.");
        else
        {
            for (auto& [id, r] : riffs)
            {
                if (! r.drumsOn) continue;
                double e = 0; juce::int64 count = 0;
                for (auto& ed : edits)
                    if (ed.riff == id)
                        for (juce::int64 i = ed.start; i < juce::jmin (n, ed.start + ed.length); ++i) { e += (double) residual[(size_t) i] * residual[(size_t) i]; ++count; }
                // against the takes: an export went through RiffWorks' master too (its guitars at typicalGain)
                if (count > 0 && masterGain > 1e-6f && typicalGain > 1e-3f) bounceDrumRms[id] = std::sqrt (e / (double) count) / masterGain / typicalGain;
            }
            float peak = 0;
            for (auto v : residual) peak = juce::jmax (peak, std::abs (v));
            if (peak > 1e-6f) for (auto& v : residual) v *= 0.8f / peak;
            int count = 0, total = 0;
            for (auto& [id, r] : riffs) total += r.drumsOn && usedInSong.count (id);
            for (auto& [id, r] : riffs)
            {
                if (! r.drumsOn || ! usedInSong.count (id)) continue;
                say (0.5f + 0.4f * (float) count++ / (float) juce::jmax (1, total), "Transcribing the drums in " + r.title);
                std::vector<DrumTranscriber::Segment> segs;
                const auto preroll = (juce::int64) (0.2 * r.sampleRate);
                for (auto& e : edits)
                {
                    if (e.riff != id || e.start >= n || e.offset != 0) continue;
                    const auto from = juce::jmax ((juce::int64) 0, e.start - preroll), to = juce::jmin (n, e.start + e.length);
                    DrumTranscriber::Segment s;
                    s.audio = residual.data() + from;
                    s.numSamples = (int) (to - from);
                    s.riffStart = (double) (e.start - from) / r.sampleRate;
                    s.bars = (int) std::floor ((double) (to - e.start) / r.samplesPerBar() + 0.01);
                    if (s.bars > 0) segs.push_back (s);
                }
                const auto perf = DrumTranscriber::transcribe (segs, r.sampleRate, r.tempo, r.beats);
                std::array<int, Lane::count> perLane {};
                for (auto& h : perf.hits) ++perLane[(size_t) h.lane];
                static const char* laneNames[] = { "crash", "ride", "open hat", "closed hat", "tom", "snare", "kick" };
                juce::String counts;
                for (int l = Lane::count - 1; l >= 0; --l) counts << laneNames[l] << " " << perLane[(size_t) l] << (l > 0 ? ", " : "");
                log ("Drums in " + id + ": " + juce::String ((int) segs.size()) + " passes, " + juce::String ((int) perf.hits.size()) + " hits (" + counts + ")");
                // the whole riff as played (a riff over 64 bars is split into parts, each with its own bars of it)
                if (auto pat = DrumTranscriber::wholeRiff (perf, r.beats, r.bars))
                {
                    transcribed[id] = *pat;
                    log ("  whole riff: " + juce::String (pat->bars) + (pat->bars == 1 ? " bar" : " bars") + (pat->swing > 0 ? ", swing " + juce::String (pat->swing, 2) : juce::String())
                         + " (first 4 bars below)");
                    for (int l = Lane::count - 1; l >= 0; --l)
                        log ("    " + juce::String (laneNames[l]).paddedRight (' ', 10)
                             + PatternText::encode (std::vector<uint8_t> (pat->steps[(size_t) l].begin(), pat->steps[(size_t) l].begin() + juce::jmin ((int) pat->steps[(size_t) l].size(), 4 * r.beats * 4))));
                }
                else log ("  too few hits for a groove: a matching pattern is used instead");
            }
        }
    }

    // ---------------------------------------------------------------- drum stems from RiffWorks' layer export
    // RiffWorks can export each riff's layers as WAVs, the drums on their own included:
    // Layers/<tempo>bpm_<riff>/drums_<tempo>bpm_<riff>.wav next to the song. Drums on their own are the
    // cleanest thing to transcribe (no guitars to take away), so they win over a bounce or an export.
    std::set<juce::String> stemRiffs;
    {
        const auto base = songExport != juce::File() ? songExport.getParentDirectory() : exportSearchFolder();
        const auto layersDir = base.getChildFile ("Layers");
        im.layersFolder = base != juce::File() && layersDir.isDirectory() && ! riffFile;
        if (base != juce::File() && layersDir.isDirectory() && ! riffFile)
        {
            for (auto& [id, r] : riffs)
            {
                if (! r.drumsOn || r.isBounce()) continue;
                juce::File stem;
                for (const auto& e : juce::RangedDirectoryIterator (layersDir, true, "drums_*.wav", juce::File::findFiles))
                {
                    const auto n = e.getFile().getFileNameWithoutExtension();
                    if (n.fromLastOccurrenceOf ("bpm_", false, true).equalsIgnoreCase (r.title) || n.endsWithIgnoreCase ("_" + r.title)) { stem = e.getFile(); break; }
                }
                if (stem == juce::File()) continue;
                juce::String found;
                auto st = readExport (stem, r.sampleRate, found);
                if (st == nullptr) { log ("Drum stem " + stem.getFileName() + ": couldn't be read"); continue; }
                say (0.9f, "Transcribing the drums in " + r.title + " (drum stem)");
                std::vector<float> mono ((size_t) st->getNumSamples());
                double e = 0;
                for (int i = 0; i < st->getNumSamples(); ++i) { mono[(size_t) i] = 0.5f * (st->getSample (0, i) + st->getSample (1, i)); e += (double) mono[(size_t) i] * mono[(size_t) i]; }
                DrumTranscriber::Segment s;
                s.audio = mono.data(); s.numSamples = (int) mono.size(); s.riffStart = 0;
                s.bars = juce::jmin (r.bars, (int) std::floor (mono.size() / r.samplesPerBar() + 0.01));
                if (s.bars <= 0) continue;
                const auto perf = DrumTranscriber::transcribe ({ s }, r.sampleRate, r.tempo, r.beats);
                auto pat = DrumTranscriber::wholeRiff (perf, r.beats, r.bars);
                if (! pat) { log ("Drum stem " + stem.getFileName() + ": too few hits for a groove"); continue; }
                transcribed[id] = *pat;
                stemRiffs.insert (id);
                // its level against the takes RiffWorks exported next to it (they went through the same master)
                double takes = 0; juce::int64 count = 0;
                {
                    std::vector<float> sum (mono.size(), 0.0f);
                    for (const auto& t : juce::RangedDirectoryIterator (stem.getParentDirectory(), false, "*.wav", juce::File::findFiles))
                    {
                        if (t.getFile() == stem) continue;
                        juce::String f2;
                        if (auto tb = readExport (t.getFile(), r.sampleRate, f2))
                            for (int i = 0; i < juce::jmin (tb->getNumSamples(), (int) sum.size()); ++i) sum[(size_t) i] += 0.5f * (tb->getSample (0, i) + tb->getSample (1, i));
                    }
                    for (auto v : sum) { takes += (double) v * v; ++count; }
                    takes = count > 0 ? std::sqrt (takes / (double) count) : 0.0;
                }
                const auto m = riffMix (r);
                double mine = 0; for (auto v : m) mine += (double) v * v;
                mine = m.empty() ? 0.0 : std::sqrt (mine / (double) m.size());
                const double scale = takes > 1e-6 && mine > 1e-6 ? takes / mine : 1.0;
                bounceDrumRms[id] = std::sqrt (e / juce::jmax ((double) 1, (double) mono.size())) / scale;
                log ("Drum stem for " + r.title + ": " + stem.getFileName() + " (" + found + "), " + juce::String ((int) perf.hits.size()) + " hits, the exported takes at "
                     + juce::String (scale, 2) + "x");
                for (int l = Lane::count - 1; l >= 0; --l)
                {
                    static const char* laneNames[] = { "crash", "ride", "open hat", "closed hat", "tom", "snare", "kick" };
                    log ("    " + juce::String (laneNames[l]).paddedRight (' ', 10)
                         + PatternText::encode (std::vector<uint8_t> (pat->steps[(size_t) l].begin(), pat->steps[(size_t) l].begin() + juce::jmin ((int) pat->steps[(size_t) l].size(), 4 * r.beats * 4))));
                }
            }
        }
    }

    // ---------------------------------------------------------------- the RiffForge song
    say (0.92f, "Building the song");
    {
        auto it = song.find (".app.currentsongname");
        p.name = it != song.end() && it->second.isNotEmpty() ? it->second : fileName.upToLastOccurrenceOf (".", false, false);
        if (fileName.endsWithIgnoreCase (".rwr")) p.name = fileName.upToLastOccurrenceOf (".", false, false);
    }
    // riffs in the order the song first plays them, then the rest
    std::vector<juce::String> order;
    for (auto& e : edits) if (std::find (order.begin(), order.end(), e.riff) == order.end()) order.push_back (e.riff);
    {
        std::vector<juce::String> rest;
        for (auto& [id, r] : riffs) if (id != bounceId && std::find (order.begin(), order.end(), id) == order.end()) rest.push_back (id);
        std::sort (rest.begin(), rest.end(), [] (auto& a, auto& b) { return a.compareNatural (b) < 0; });
        order.insert (order.end(), rest.begin(), rest.end());
    }
    if (bounceId.isNotEmpty())
        note (riffs[bounceId].title + " was a bounce of the whole song (Mix To Riff). It was used for the drums, not imported as a riff.");

    // layers: each riff's own, as in RiffWorks (2.4.0: before, layer N of every riff was RiffForge layer N)
    bool tooManyLayers = false;

    // takes: one per file (and part of it, for long riffs split up, and level when baked in)
    std::map<juce::String, juce::String> takeIds;
    auto takeFor = [&] (const Layer& l, juce::int64 from, juce::int64 length, float level) -> juce::String
    {
        const auto& a = audio[l.path];
        if (a == nullptr) return {};
        const auto key = l.path + "|" + juce::String (from) + "|" + juce::String (length) + "|" + juce::String (level, 4) + "|" + juce::String (l.startOffset);
        if (auto it = takeIds.find (key); it != takeIds.end()) return it->second;
        const auto total = (juce::int64) a->getNumSamples() + l.startOffset;
        const auto len = length < 0 ? total - from : juce::jmin (length, total - from);
        if (len <= 0) return {};
        auto buf = std::make_shared<juce::AudioBuffer<float>> (2, (int) len);
        buf->clear();
        for (int c = 0; c < 2; ++c)
            for (juce::int64 i = 0; i < len; ++i)
                if (const auto s = from + i - l.startOffset; s >= 0 && s < a->getNumSamples())
                    buf->setSample (c, (int) i, a->getSample (c, (int) s) * level);
        Take t;
        t.audio = buf;
        t.sampleRate = 0;   // set by the caller (the riff's rate)
        const auto id = newId();
        p.takes[id] = t;
        takeIds[key] = id;
        return id;
    };

    std::map<juce::String, std::vector<juce::String>> riffIds;   // RiffWorks riff -> RiffForge riff(s)
    constexpr int maxBars = 64;
    bool first = true;
    int built = 0;
    for (auto& id : order)
    {
        auto& rw = riffs[id];
        // beta 4: progress through the rest too (it used to sit at 92% here, on big songs for minutes)
        say (0.92f + 0.04f * (float) built++ / (float) std::max<size_t> (1, order.size()),
             "Building the riffs: " + rw.title + " (" + juce::String (built) + " of " + juce::String ((int) order.size()) + ")");
        const double quarters = rw.tempo * 4.0 / rw.unit;   // (x/8, x/16: the tempo in quarter notes, as RiffWorks showed it)
        const double bpm = Project::clampBpm (quarters);   // 2.4.0: to 0.01 BPM, so it loops exactly as it did
        if (std::abs (quarters - bpm) > 0.005)
            ++im.tempoRounded;
        if (std::abs (quarters - bpm) > 0.005)
            note (rw.title + ": tempo " + juce::String (quarters, 3) + " BPM became " + Project::bpmText (bpm) + " (RiffForge tempos go from 40 to 300 BPM in steps of 0.01), so it may loop slightly off.");
        if (first) { p.bpm = bpm; p.beatsPerBar = rw.beats; first = false; }
        const int pieces = (rw.bars + maxBars - 1) / maxBars;
        if (pieces > 1) note (rw.title + " is " + juce::String (rw.bars) + " bars long, so it's split into " + juce::String (pieces) + " riffs of up to " + juce::String (maxBars) + " bars.");
        for (int piece = 0; piece < pieces; ++piece)
        {
            const int bars = juce::jmin (maxBars, rw.bars - piece * maxBars);
            Riff r = p.makeRiff (pieces > 1 ? rw.title + " (" + juce::String (piece + 1) + "/" + juce::String (pieces) + ")" : rw.title);
            r.bars = bars; r.bpm = bpm; r.beatsPerBar = rw.beats; r.beatUnit = rw.unit;
            r.notes = rw.notes;
            if (rw.meterNote.isNotEmpty())
            {
                r.notes = r.notes.isEmpty() ? rw.meterNote + "." : r.notes + "\n" + rw.meterNote + ".";
                note ("Riffs in time signatures like 4/16 or 9/8 come across as x/4 riffs of the same length (see their notes).");
            }
            const auto from = pieces > 1 ? (juce::int64) std::llround (piece * maxBars * rw.samplesPerBar()) : 0;
            const auto length = pieces > 1 ? (juce::int64) std::llround (bars * rw.samplesPerBar()) : -1;
            r.names.clear(); r.takes.clear(); r.mix.clear();
            std::vector<const Layer*> layers;
            for (auto& l : rw.layers) layers.push_back (&l);
            std::stable_sort (layers.begin(), layers.end(), [] (auto* a, auto* b) { return a->index < b->index; });
            for (auto* lp : layers)
            {
                const auto& l = *lp;
                if (r.numLayers() >= kMaxLayers) { tooManyLayers = true; break; }
                // (the master volume was the whole song's, drums too: it doesn't change the balance, so it's left out)
                const float g = l.gain * rw.riffGain;
                // RiffForge's volume goes to 1.2; louder than that is put into the take itself
                const float level = g > 1.2f ? g : 1.0f;
                auto take = takeFor (l, from, length, level);
                if (take.isEmpty()) continue;
                p.takes[take].sampleRate = rw.sampleRate;
                // named as in RiffWorks: the layer's own name ("Acoustic L", or its take's, "take011"); if it
                // has none, after its icon (Guitar, Bass...). Unique in the riff.
                const auto base = l.title.isNotEmpty() ? l.title.substring (0, 40)
                                : l.icon.isNotEmpty() ? layerName (l.icon) : "Layer " + juce::String (l.index + 1);
                auto unique = base;
                for (int k = 2; std::find (r.names.begin(), r.names.end(), unique) != r.names.end(); ++k) unique = base + " " + juce::String (k);
                const int at = Project::addLayer (r, unique);
                r.takes[(size_t) at] = take;
                auto& m = r.mix[(size_t) at];
                m.volume = g > 1.2f ? 1.0f : g;
                m.pan = l.pan;
                m.mute = l.mute;
                m.solo = l.solo;
                m.icon = LayerIcons::fromWords (l.icon);   // the picture it had there, as near as there is
                // 2.4.5: its effects in RiffWorks, as this layer's FX
                if (! l.fx.empty())
                {
                    juce::StringArray why;
                    m.fx = effectsFrom (l.fx, why);
                    scoreFx (l.fx, why);
                    if (m.fx.active()) log ("Layer FX on " + unique + " in " + r.name + ": " + m.fx.summary());
                    for (auto& w : why) note (w);
                }
                ++im.layers;
            }

            // 2.4.5: the riff's effects in RiffWorks, as RIFF FX (on its layers: RiffWorks' riff effects
            // weren't on InstantDrummer)
            if (! rw.fx.empty())
            {
                juce::StringArray why;
                r.fx = effectsFrom (rw.fx, why);
                scoreFx (rw.fx, why);
                if (r.fx.active())
                {
                    r.fxDrums = r.fxBass = false;
                    log ("RIFF FX in " + r.name + ": " + r.fx.summary());
                }
                for (auto& w : why) note (w);
            }

            // drums
            auto& d = r.drums;
            const bool countIn = rw.part.containsIgnoreCase ("count");
            juce::String drumNote;
            // 2.4.6: the person's own InstantDrummer export of this very part beats a transcription
            const auto yours = countIn ? std::nullopt : InstantDrummer::find (rw.drummer, rw.part);
            const auto yoursPattern = yours ? DrumPatterns::get().find (yours->patternId) : std::nullopt;
            bool usedYours = false;
            auto useYours = [&]
            {
                yoursPattern->applyTo (d, rw.beats);
                d.part = "Verse";
                if (rw.part.removeCharacters (" -_").containsIgnoreCase ("nokick") && ! yours->exactPart)
                    std::fill (d.pattern[(size_t) Lane::kick].begin(), d.pattern[(size_t) Lane::kick].end(), (uint8_t) 0);
                d.intensity = 0.5f;          // as it was played
                d.fill = rw.part.containsIgnoreCase ("fill") && ! yours->exactPart;
                drumNote = "Drums: " + yoursPattern->name + ", from your imported InstantDrummer parts"
                           + (yours->exactPart ? juce::String() : juce::String (" (the closest to ") + drummerLabel (rw) + ")") + ".";
                if (piece == 0 && rw.drumsOn) ++im.drumsFromImported;
                usedYours = true;
            };
            if (yoursPattern && yours->exactPart)
                useYours();
            else if (auto it = transcribed.find (id); it != transcribed.end() && ! countIn)
            {
                auto pat = it->second;
                const auto matched = DrumPatterns::get().find (matchPattern (rw.drummer, rw.part, rw.beats));
                pat.name = "From RiffWorks";
                pat.id = "riffworks:drums";
                pat.genre = matched ? matched->genre : juce::String ("Rock");
                if (pieces > 1)   // this piece's bars of the whole riff
                {
                    const int spb = rw.beats * 4, from = piece * maxBars * spb;
                    for (auto& lane : pat.steps)
                    {
                        std::vector<uint8_t> part ((size_t) (bars * spb), 0);
                        for (int i = 0; i < (int) part.size() && from + i < (int) lane.size(); ++i) part[(size_t) i] = lane[(size_t) (from + i)];
                        lane = std::move (part);
                    }
                    pat.bars = bars;
                }
                pat.applyTo (d, rw.beats);
                d.wholeRiff = true;
                d.intensity = 0.5f;          // as it was played
                d.crashOnStart = false;      // its crashes are in the transcription, where they were played
                drumNote = "Drums: transcribed from " + juce::String (stemRiffs.count (id) ? "RiffWorks' drum stem" : im.usedExport ? "the song's export" : "the song's bounce")
                           + " (InstantDrummer " + drummerLabel (rw) + ").";
                if (piece == 0) { if (stemRiffs.count (id)) ++im.drumsFromStems; else ++im.drumsFromBounce; }
            }
            else if (yoursPattern)
                useYours();
            else if (rw.drummer.isNotEmpty() && rw.drummer != "None")
            {
                if (auto pat = DrumPatterns::get().find (matchPattern (rw.drummer, rw.part, rw.beats)))
                {
                    pat->applyTo (d, rw.beats);
                    // InstantDrummer's "No Kick" part plays its groove without the bass drum: so does the stand-in
                    const bool noKick = rw.part.removeCharacters (" -_").containsIgnoreCase ("nokick");
                    if (noKick)
                        std::fill (d.pattern[(size_t) Lane::kick].begin(), d.pattern[(size_t) Lane::kick].end(), (uint8_t) 0);
                    // InstantDrummer's intensity picked busier or calmer grooves, not how hard they're hit:
                    // a little of it carries over, so a low setting doesn't leave the drummer whispering
                    d.intensity = 0.35f + 0.3f * rw.intensity;
                    d.fill = rw.part.containsIgnoreCase ("fill");
                    if (rw.drumsOn)
                        drumNote = countIn ? "Drums: InstantDrummer played a count-in here (" + drummerLabel (rw) + "), so the Virtual Drummer is off."
                                           : "Drums: " + pat->name + (noKick ? " without the kick" : "") + ", a RiffForge pattern close to InstantDrummer's " + drummerLabel (rw) + ".";
                    if (rw.drumsOn && ! countIn && piece == 0) ++im.drumsMatched;
                }
            }
            Project::normalise (r);
            d.enabled = rw.drumsOn && ! countIn;
            {
                Import::RiffInfo info;
                info.riffId = r.id; info.name = r.name;
                info.bpm = r.bpm; info.rwBpm = rw.rwTempo; info.beats = r.beatsPerBar; info.unit = r.beatUnit; info.bars = r.bars;
                info.rwMeter = rw.rwMeter; info.layers = r.numLayers();
                if (r.fx.active()) { info.riffFx = r.fx.summary(); info.fxDetails.add ("RIFF FX: " + describeFx (r.fx)); }
                for (int t = 0; t < juce::jmin (r.numLayers(), (int) r.mix.size()); ++t)
                    if (r.mix[(size_t) t].fx.active())
                    {
                        ++info.layersWithFx;
                        info.fxDetails.add (r.names[(size_t) t] + ": " + describeFx (r.mix[(size_t) t].fx));
                    }
                info.seconds = r.bars * r.beatsPerBar * 60.0 / r.bpm;
                if (rw.drummer.isNotEmpty() && rw.drummer != "None") info.drummer = drummerLabel (rw);
                if (! rw.drumsOn) info.drums = Import::Drums::off;
                else if (countIn) info.drums = Import::Drums::countIn;
                else if (usedYours) { info.drums = Import::Drums::imported; info.pattern = d.style; }
                else if (transcribed.count (id)) info.drums = stemRiffs.count (id) ? Import::Drums::stems : im.usedExport ? Import::Drums::songExport : Import::Drums::bounce;
                else if (d.patternId.isNotEmpty())
                {
                    info.drums = Import::Drums::pattern;
                    info.pattern = d.style + (rw.part.removeCharacters (" -_").containsIgnoreCase ("nokick") ? ", no kick" : "");
                }
                im.riffInfo.push_back (info);
            }
            // InstantDrummer's volume. 1.0 there is about 1.1 here: measured on a song with a bounce, where
            // the drums' real level is known (set from the bounce below, when there is one).
            r.drumVolume = 1.1f * rw.drumGain * rw.riffGain;
            if (drumNote.isNotEmpty()) r.notes = r.notes.isEmpty() ? drumNote : r.notes + "\n" + drumNote;
            log ("RiffForge riff \"" + r.name + "\": " + Project::bpmText (r.bpm) + " BPM, " + juce::String (r.bars) + " bars of " + juce::String (r.beatsPerBar) + ", "
                 + juce::String (r.numTakes()) + (r.numTakes() == 1 ? " take" : " takes") + ", drums " + (d.enabled ? d.style + " (" + d.patternId + ")" : juce::String ("off")));
            riffIds[id].push_back (r.id);
            p.riffs.push_back (std::move (r));
        }
        ++im.riffs;
    }
    if (p.riffs.empty()) { error = fileName + " has no riffs RiffForge can use."; return std::nullopt; }
    im.tooManyLayers = tooManyLayers;
    if (tooManyLayers) note ("Only the first " + juce::String (kMaxLayers) + " layers of a riff were imported (RiffForge's limit).");

    // song blocks: each RiffWorks block is a riff played some number of times
    juce::int64 prevEnd = 0;
    bool gaps = false, cut = false, offsets = false;
    for (auto& e : edits)
    {
        auto& rw = riffs[e.riff];
        const auto& ids = riffIds[e.riff];
        if (ids.empty()) continue;
        gaps |= e.start - prevEnd > (juce::int64) (rw.samplesPerBar() / rw.beats);
        prevEnd = e.start + e.length;
        offsets |= e.offset != 0;
        const double times = (double) e.length / rw.lengthSamples();
        const int repeats = juce::jmax (1, (int) std::lround (times));
        cut |= std::abs (times - repeats) * rw.lengthSamples() > rw.samplesPerBar() / rw.beats;
        for (int k = 0; k < repeats; ++k)
            for (auto& rid : ids)
            {
                if (! p.song.empty() && p.song.back().riffId == rid && ids.size() == 1) ++p.song.back().repeats;
                else p.song.push_back ({ rid, 1 });
            }
        ++im.blocks;
    }
    if (gaps) note ("Gaps of silence between song blocks were closed up.");
    if (cut) note ("Some song blocks played part of a riff; they play the whole riff now.");
    if (offsets) note ("Some song blocks started partway into their riff; they start at the riff's beginning now.");
    if (p.song.empty())   // no timeline (a riff on its own): every riff once, in order (a split riff's parts in turn)
        for (auto& r : p.riffs) p.song.push_back ({ r.id, 1 });
    p.normalise();

    // Drums transcribed from the bounce (or export) play as loud as they were in it; other drums keep
    // InstantDrummer's volume. Either way never far under the guitars: stacked, distorted takes sound far
    // louder than their level says, so drums more than 6 dB under them are brought up to that. (Drums
    // from exports, 8 dB under as RiffWorks had them, were hard to hear next to the guitars.)
    for (auto& [rwId, ids] : riffIds)
    {
        auto& rw = riffs[rwId];
        const auto bounced = bounceDrumRms.find (rwId);
        const bool fromBounce = bounced != bounceDrumRms.end() && transcribed.count (rwId);
        double guitars = 0;
        {
            const auto m = riffMix (rw);
            double e = 0;
            for (auto v : m) e += (double) v * v;
            guitars = m.empty() ? 0.0 : std::sqrt (e / (double) m.size());
        }
        for (auto& rid : ids)
        {
            auto* r = p.findRiff (rid);
            if (r == nullptr || ! r->drums.enabled) continue;
            const float was = r->drumVolume;
            r->drumVolume = 1.0f;
            juce::AudioBuffer<float> b;
            double atOne = 0;
            if (renderOffline (p, { rid }, -2, rw.sampleRate, b))
            {
                const int len = juce::jmin (b.getNumSamples(), (int) (p.riffSeconds (*r) * rw.sampleRate));
                double e = 0;
                for (int i = 0; i < len; ++i) { const double m = 0.5 * (b.getSample (0, i) + b.getSample (1, i)); e += m * m; }
                atOne = len > 0 ? std::sqrt (e / len) : 0.0;
            }
            r->drumVolume = was;
            if (atOne <= 1e-6) continue;
            if (fromBounce)
            {
                r->drumVolume = (float) (bounced->second / atOne);
                const double under = guitars > 1e-6 ? 20.0 * std::log10 (guitars / (atOne * r->drumVolume)) : 0.0;
                if (under > 6.0) r->drumVolume = (float) (guitars * std::pow (10.0, -6.0 / 20.0) / atOne);
                log ("Drum volume in " + r->name + ": " + juce::String (r->drumVolume, 3) + " (as loud as in the " + (stemRiffs.count (rwId) ? "drum stem" : im.usedExport ? "export" : "bounce") + ", "
                     + juce::String (under, 1) + " dB under the guitars" + (under > 6.0 ? ", brought up to 6 dB under)" : ")"));
            }
            else if (guitars > 1e-6)
            {
                const double under = 20.0 * std::log10 (guitars / (atOne * was));
                if (under > 6.0) r->drumVolume = (float) (guitars * std::pow (10.0, -6.0 / 20.0) / atOne);
                log ("Drum volume in " + r->name + ": " + juce::String (r->drumVolume, 3) + " (InstantDrummer's " + juce::String (rw.drumGain, 3) + ", "
                     + juce::String (under, 1) + " dB under the guitars" + (under > 6.0 ? ", brought up to 6 dB under)" : ")"));
            }
        }
    }
    // RiffForge's drum volume goes to 2.0 (+6 dB). When the drums need more, everything comes down
    // together (the balance is what matters), and layers past 1.2 get the rest in their takes.
    // Only riffs the song plays count (an unused riff with very loud drums made a whole song quiet);
    // the others come along, so their balance stays too.
    std::set<juce::String> inSong;
    for (auto& b : p.song) inSong.insert (b.riffId);
    {
        float loudest = 0;
        for (auto& r : p.riffs) if (inSong.count (r.id)) loudest = juce::jmax (loudest, r.drumVolume);
        if (loudest > Riff::maxDrumVolume)
        {
            const float k = Riff::maxDrumVolume / loudest;
            log ("Drums need more than RiffForge's loudest volume: everything turned down by " + juce::String (20.0 * std::log10 (k), 1) + " dB to keep the balance");
            std::set<juce::String> scaled;
            for (auto& r : p.riffs)
            {
                r.drumVolume *= k;
                for (int t = 0; t < (int) r.mix.size(); ++t)
                    if (r.takes[(size_t) t].isNotEmpty()) r.mix[(size_t) t].volume *= k;
            }
        }
        for (auto& r : p.riffs) r.drumVolume = juce::jlimit (0.0f, Riff::maxDrumVolume, r.drumVolume);
    }
    // Room to breathe: RiffWorks takes are often recorded hot and stacked several deep, which
    // drives RiffForge's meters into the red. Everything comes down together (the balance stays)
    // until the loudest riff is at -14 dB on average (before the GAIN knob). That's where RiffWorks' own
    // exports sit (about -15 dB on average, from four songs with their exports). Peaks may reach +1.5 dB:
    // the safety limiter (PeakLimiter.h) brings the odd loud drum hit down to -1 dB, at most ~2.5 dB on a
    // few hits. Going by the single loudest hit instead left some songs 3-5 dB quieter than RiffWorks.
    {
        float peak = 0; double loudest = -200;
        int balanced = 0;
        for (auto& r : p.riffs)
        {
            if (! inSong.count (r.id)) continue;
            say (0.96f + 0.035f * (float) balanced++ / (float) std::max<size_t> (1, inSong.size()),
                 "Balancing the levels: " + r.name + " (" + juce::String (balanced) + " of " + juce::String ((int) inSong.size()) + ")");
            const double sr = 44100.0;
            const int len = (int) (p.riffSeconds (r) * sr);
            if (len <= 0) continue;
            juce::AudioBuffer<float> mix (2, len);
            mix.clear();
            if (r.drums.enabled && ! r.drumMute)
            {
                juce::AudioBuffer<float> d;
                if (renderOffline (p, { r.id }, -2, sr, d))
                    for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, d, c, 0, juce::jmin (len, d.getNumSamples()));
            }
            const bool anySolo = std::any_of (r.mix.begin(), r.mix.end(), [] (auto& m) { return m.solo; });
            for (int t = 0; t < (int) r.takes.size(); ++t)
            {
                const auto& m = r.mix[(size_t) t];
                auto it = p.takes.find (r.takes[(size_t) t]);
                if (it == p.takes.end() || it->second.audio == nullptr || m.mute || (anySolo && ! m.solo)) continue;
                const auto& a = *it->second.audio;
                const float g[2] = { m.volume * juce::jmin (1.0f, 1.0f - m.pan), m.volume * juce::jmin (1.0f, 1.0f + m.pan) };
                for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, a, juce::jmin (c, a.getNumChannels() - 1), 0, juce::jmin (len, a.getNumSamples()), g[c]);
            }
            double e = 0;
            for (int c = 0; c < 2; ++c) { auto* x = mix.getReadPointer (c); for (int i = 0; i < len; ++i) e += (double) x[i] * x[i]; }
            loudest = juce::jmax (loudest, 10.0 * std::log10 (e / (2.0 * len) + 1e-12));
            peak = juce::jmax (peak, mix.getMagnitude (0, len));
        }
        const double peakDb = 20.0 * std::log10 (peak + 1e-9);
        // Down when too loud; up when too quiet (as far as the volume controls go: layers 1.2, drums 2.0),
        // e.g. after the drums needed the guitars turned down above.
        double down = juce::jmax (loudest - (-14.0), peakDb - 1.5);
        if (down < 0)
        {
            float layerMax = 0, drumMax = 0;
            for (auto& r : p.riffs)
            {
                if (! inSong.count (r.id)) continue;
                if (r.drums.enabled) drumMax = juce::jmax (drumMax, r.drumVolume);
                for (int t = 0; t < (int) r.mix.size(); ++t) if (r.takes[(size_t) t].isNotEmpty()) layerMax = juce::jmax (layerMax, r.mix[(size_t) t].volume);
            }
            double room = 0;   // how far up the controls can go, in dB
            room = 20.0 * std::log10 (juce::jmin (layerMax > 0 ? 1.2 / layerMax : 100.0, drumMax > 0 ? (double) Riff::maxDrumVolume / drumMax : 100.0));
            down = -juce::jmin (-down, juce::jmax (0.0, room));
        }
        log ("Levels: loudest riff " + juce::String (loudest, 1) + " dB on average, peaks " + juce::String (peakDb, 1) + " dB"
             + (down > 0.05 ? " -> everything turned down " + juce::String (down, 1) + " dB"
                : down < -0.05 ? " -> everything turned up " + juce::String (-down, 1) + " dB" : juce::String()));
        if (std::abs (down) > 0.05)
        {
            const float k = (float) std::pow (10.0, -down / 20.0);
            for (auto& r : p.riffs)
            {
                r.drumVolume *= k;
                for (int t = 0; t < (int) r.mix.size(); ++t) r.mix[(size_t) t].volume *= k;
            }
        }
    }
    // 2.4.5: RiffWorks' riff gain comes across as RIFF GAIN. Everything above was worked out with it folded
    // into the layers, drums and bass (that's how they're balanced), so it's taken back out of them here:
    // the riff sounds the same, and its RIFF GAIN knob shows what RiffWorks had. Where taking it out would
    // push a lane past its range, only as much as fits moves to the knob.
    for (auto& [rwId, ids] : riffIds)
    {
        const float minG = juce::Decibels::decibelsToGain (Riff::minGainDb), maxG = juce::Decibels::decibelsToGain (Riff::maxGainDb);
        for (auto& rid : ids)
        {
            auto* r = p.findRiff (rid);
            if (r == nullptr) continue;
            float g = juce::jlimit (minG, maxG, riffs[rwId].riffGain);
            if (std::abs (g - 1.0f) < 1.0e-4f) continue;
            if (g < 1.0f)   // (the lanes get louder: they mustn't go past their tops)
            {
                float need = r->drums.enabled ? r->drumVolume / Riff::maxDrumVolume : 0.0f;   // (a lane that's off stays as it is)
                if (r->bass.enabled) need = juce::jmax (need, r->bassVolume / 1.2f);
                for (auto& m : r->mix) need = juce::jmax (need, m.volume / 1.2f);
                g = juce::jmax (g, juce::jmin (1.0f, need));
            }
            if (std::abs (g - 1.0f) < 1.0e-4f) continue;
            r->gain = g;
            if (r->drums.enabled) r->drumVolume /= g;
            if (r->bass.enabled) r->bassVolume /= g;
            for (auto& m : r->mix) m.volume /= g;
            log ("RIFF GAIN in " + r->name + ": " + juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB (RiffWorks' riff gain " + juce::String (riffs[rwId].riffGain, 3) + ")");
        }
    }
    {
        for (auto& r : p.riffs) log ("Layers in " + r.name + ": " + juce::StringArray (r.names.data(), (int) r.names.size()).joinIntoString (", "));
        juce::StringArray blocks;
        for (auto& b : p.song) if (auto* r = p.findRiff (b.riffId)) blocks.add (r->name + (b.repeats > 1 ? " x" + juce::String (b.repeats) : juce::String()));
        log ("Song: " + blocks.joinIntoString (", "));
        log ("Summary: " + im.summary());
    }
    for (auto& id : p.songSegments())
        if (auto* r = p.findRiff (id)) im.songMap.push_back ({ id, p.riffSeconds (*r) });
    attachReport (im);
    say (1.0f, "Done");
    return im;
}

juce::var reportVar (const Import& im)
{
    auto obj = [] { return new juce::DynamicObject(); };
    auto* r = obj();
    const auto g = im.grade();
    auto* gr = obj();
    gr->setProperty ("letter", g.letter); gr->setProperty ("percent", g.percent); gr->setProperty ("takes", g.takes);
    gr->setProperty ("drums", g.drums); gr->setProperty ("timing", g.timing); gr->setProperty ("fx", g.fx);
    r->setProperty ("grade", juce::var (gr));
    r->setProperty ("riffs", im.riffs); r->setProperty ("layers", im.layers); r->setProperty ("blocks", im.blocks);
    r->setProperty ("takesTotal", im.takesTotal); r->setProperty ("takesMissing", im.takesMissing);
    r->setProperty ("tempoRounded", im.tempoRounded); r->setProperty ("fxEffects", im.fxEffects);
    auto* d = obj();
    d->setProperty ("fromBounce", im.drumsFromBounce); d->setProperty ("fromStems", im.drumsFromStems);
    d->setProperty ("matched", im.drumsMatched); d->setProperty ("fromImported", im.drumsFromImported); d->setProperty ("usedExport", im.usedExport);
    r->setProperty ("drums", juce::var (d));
    juce::Array<juce::var> rows;
    for (auto& ri : im.riffInfo)
    {
        auto* o = obj();
        o->setProperty ("name", ri.name);
        o->setProperty ("bpm", std::round (ri.bpm * 100.0) / 100.0);
        o->setProperty ("rwBpm", std::round (ri.rwBpm * 100.0) / 100.0);
        o->setProperty ("meter", juce::String (ri.beats) + "/" + juce::String (ri.unit));
        o->setProperty ("rwMeter", ri.rwMeter);
        o->setProperty ("bars", ri.bars); o->setProperty ("layers", ri.layers);
        using D = Import::Drums;
        o->setProperty ("drums", ri.drums == D::countIn ? "countIn" : ri.drums == D::stems ? "stems" : ri.drums == D::bounce ? "bounce"
                                 : ri.drums == D::songExport ? "songExport" : ri.drums == D::pattern ? "pattern" : ri.drums == D::imported ? "imported" : "off");
        if (ri.drummer.isNotEmpty()) o->setProperty ("drummer", ri.drummer);
        if (ri.pattern.isNotEmpty()) o->setProperty ("pattern", ri.pattern);
        if (ri.riffFx.isNotEmpty()) o->setProperty ("riffFx", ri.riffFx);
        o->setProperty ("layersWithFx", ri.layersWithFx);
        rows.add (juce::var (o));
    }
    r->setProperty ("riffRows", rows);
    // the notes, without any that name a file or a folder (the song's export, a missing take...)
    static const juce::StringArray fileWords { ".rws", ".rwr", ".wav", ".mp3", ".aif", ".flac", ".ogg", ".m4a", ".txt", ".riffforge" };
    juce::Array<juce::var> notes;
    for (auto& n : im.notes)
    {
        const bool path = n.containsChar ('/') || n.containsChar ('\\') || n.contains (":\\");
        bool file = false;
        for (auto& w : fileWords) file = file || n.containsIgnoreCase (w);
        if (! path && ! file) notes.add (n);
    }
    r->setProperty ("notes", notes);
    return juce::var (r);
}

void attachReport (Import& im)
{
    if (auto* o = im.project.importedFrom.getDynamicObject()) o->setProperty ("report", reportVar (im));
}
}
