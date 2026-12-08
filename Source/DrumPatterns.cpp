// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "DrumPatterns.h"
#include <PatternData.h>

static const char* laneKey[] = { "crash", "ride", "ohh", "chh", "tom", "snare", "kick" };

// ================================================================= text
namespace PatternText
{
juce::String encode (const std::vector<uint8_t>& v)
{
    juce::String s;
    s.preallocateBytes (v.size() + 1);
    for (auto x : v) s << (x == Step::accent ? "X" : x == Step::hit ? "x" : x == Step::ghost ? "g" : ".");
    return s;
}

std::vector<uint8_t> decode (const juce::String& s)
{
    std::vector<uint8_t> v;
    for (auto c : s)
    {
        if (c == ' ' || c == '|') continue;   // spacing for people reading the files
        v.push_back (c == 'X' ? Step::accent : c == 'x' ? Step::hit : c == 'g' ? Step::ghost : Step::off);
    }
    return v;
}
}

// ================================================================= one pattern
int DrumPattern::hitCount() const
{
    int n = 0;
    for (auto& l : steps) for (auto v : l) n += v != 0;
    return n;
}

juce::var DrumPattern::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", id);
    o->setProperty ("name", name);
    o->setProperty ("genre", genre);
    if (source.isNotEmpty()) o->setProperty ("source", source);
    if (credit.isNotEmpty()) o->setProperty ("credit", credit);
    o->setProperty ("beats", beats);
    o->setProperty ("bars", bars);
    if (bpm > 0) o->setProperty ("bpm", bpm);
    if (swing > 0) { o->setProperty ("swing", std::round (swing * 100.0f) / 100.0f); o->setProperty ("unit", unit); }
    auto* l = new juce::DynamicObject();
    for (int i = 0; i < Lane::count; ++i)
        if (std::any_of (steps[(size_t) i].begin(), steps[(size_t) i].end(), [] (uint8_t v) { return v != 0; }))
            l->setProperty (laneKey[i], PatternText::encode (steps[(size_t) i]));
    o->setProperty ("lanes", l);
    return o;
}

std::optional<DrumPattern> DrumPattern::fromVar (const juce::var& v)
{
    if (! v.isObject()) return std::nullopt;
    DrumPattern p;
    p.id = v["id"].toString();
    p.name = v["name"].toString();
    p.genre = v["genre"].toString();
    p.source = v.getProperty ("source", "riffforge").toString();
    p.credit = v["credit"].toString();
    p.beats = juce::jlimit (1, 16, (int) v.getProperty ("beats", 4));
    p.bars = juce::jlimit (1, 8, (int) v.getProperty ("bars", 1));
    p.bpm = (int) v.getProperty ("bpm", 0);
    p.swing = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("swing", 0.0));
    p.unit = (int) v.getProperty ("unit", 16) == 8 ? 8 : 16;
    if (p.id.isEmpty() || p.name.isEmpty()) return std::nullopt;
    const int len = p.stepsPerBar() * p.bars;
    const auto lanes = v["lanes"];
    for (int i = 0; i < Lane::count; ++i)
    {
        auto s = PatternText::decode (lanes[laneKey[i]].toString());
        auto& dst = p.steps[(size_t) i];
        dst.assign ((size_t) len, 0);
        // a shorter string repeats (so one bar of hi-hats can cover a two-bar pattern)
        for (int k = 0; k < len && ! s.empty(); ++k) dst[(size_t) k] = s[(size_t) k % s.size()];
    }
    return p;
}

void DrumPattern::applyTo (DrumPart& d, int riffBeats) const
{
    d.style = name;
    d.patternId = id;
    d.genre = genre;
    d.swing = swing;
    d.unit = unit;
    d.bars = bars;
    const int spb = stepsPerBar(), riffSpb = riffBeats * 4;
    for (int l = 0; l < Lane::count; ++l)
    {
        auto& dst = d.pattern[(size_t) l];
        dst.assign ((size_t) (riffSpb * bars), 0);
        // other time signatures: each bar is cut short, or repeats from its start to fill
        for (int b = 0; b < bars; ++b)
            for (int i = 0; i < riffSpb; ++i)
                dst[(size_t) (b * riffSpb + i)] = steps[(size_t) l][(size_t) (b * spb + i % spb)];
    }
}

DrumPattern DrumPattern::fromPart (const DrumPart& d, int riffBeats)
{
    DrumPattern p;
    p.name = d.style; p.genre = d.genre; p.swing = d.swing; p.unit = d.unit;
    p.beats = riffBeats; p.bars = juce::jmax (1, d.bars);
    p.steps = d.pattern;
    return p;
}

// ================================================================= MIDI
namespace MidiDrums
{
int laneForNote (int n)
{
    switch (n)
    {
        case 35: case 36: return Lane::kick;
        case 37: case 38: case 39: case 40: return Lane::snare;          // side stick, snare, clap, electric snare
        case 22: case 42: case 44: return Lane::chh;                     // 22: Roland closed-hat edge
        case 26: case 46: return Lane::ohh;                              // 26: Roland open-hat edge
        case 41: case 43: case 45: case 47: case 48: case 50: case 58: return Lane::tom;
        case 49: case 52: case 55: case 57: return Lane::crash;          // crashes, china, splash
        case 51: case 53: case 59: return Lane::ride;
        default: return -1;
    }
}

std::optional<Performance> read (const juce::MidiFile& file, juce::String& error, double bpmOverride)
{
    const int tpq = file.getTimeFormat();
    if (tpq <= 0) { error = "This MIDI file counts time in SMPTE frames, which RiffForge can't read. Save it with beats (PPQ) timing."; return std::nullopt; }

    Performance p;
    // time signature and tempo: the first ones in the file
    int num = 4, den = 4; double tempoSecs = 0.5;   // 120 BPM
    bool gotSig = false, gotTempo = false;
    for (int t = 0; t < file.getNumTracks(); ++t)
        for (auto* e : *file.getTrack (t))
        {
            const auto& m = e->message;
            if (! gotSig && m.isTimeSignatureMetaEvent()) { m.getTimeSignatureInfo (num, den); gotSig = true; }
            if (! gotTempo && m.isTempoMetaEvent()) { tempoSecs = m.getTempoSecondsPerQuarterNote(); gotTempo = tempoSecs > 0; }
        }
    if (den <= 0 || (num * 16) % den != 0 || (num * 16 / den) % 4 != 0)
    {
        error = "RiffForge plays bars of whole beats (2/4, 3/4, 4/4, 6/8...), and this file is in " + juce::String (num) + "/" + juce::String (den) + ".";
        return std::nullopt;
    }
    p.beats = num * 16 / den / 4;
    if (p.beats < 1 || p.beats > 16) { error = "That time signature isn't supported."; return std::nullopt; }
    const double fileBpm = 60.0 / juce::jmax (0.05, tempoSecs);
    p.bpm = bpmOverride > 0 ? bpmOverride : fileBpm;

    // Drums are on channel 10 by convention; files from drum plugins sometimes use another.
    int onTen = 0, total = 0;
    for (int t = 0; t < file.getNumTracks(); ++t)
        for (auto* e : *file.getTrack (t))
            if (e->message.isNoteOn()) { ++total; onTen += e->message.getChannel() == 10; }
    if (total == 0) { error = "There are no notes in this MIDI file."; return std::nullopt; }
    const bool onlyTen = onTen > 0;

    // With bpmOverride, the file's own tempo is only how its ticks map to seconds.
    const double ticksToBeats = bpmOverride > 0 ? (tempoSecs / (60.0 / bpmOverride)) / tpq : 1.0 / tpq;
    for (int t = 0; t < file.getNumTracks(); ++t)
        for (auto* e : *file.getTrack (t))
        {
            const auto& m = e->message;
            if (! m.isNoteOn() || (onlyTen && m.getChannel() != 10)) continue;
            const int lane = laneForNote (m.getNoteNumber());
            if (lane < 0) { ++p.ignoredNotes; continue; }
            p.hits.push_back ({ m.getTimeStamp() * ticksToBeats, lane, (int) m.getVelocity() });
        }
    if (p.hits.empty())
    {
        error = "None of the notes in this file are drums RiffForge knows (it reads General MIDI drum notes: kick 36, snare 38, hi-hat 42...).";
        return std::nullopt;
    }
    std::sort (p.hits.begin(), p.hits.end(), [] (const Hit& a, const Hit& b) { return a.beat < b.beat; });
    return p;
}

// Where a note at position p in the beat (0..1) sits on a straight grid, for swing r
// (r = where the swung off-beat lands: 0.5 straight, 0.667 triplet).
static double unswing (double p, double r)
{
    return p < r ? p * 0.5 / r : 0.5 + (p - r) * 0.5 / (1.0 - r);
}

struct Feel { int unit = 16; double r = 0.5; };

static double placeOnGrid (double beat, const Feel& f)
{
    const double whole = std::floor (beat);
    double frac = beat - whole;
    if (f.r > 0.5 + 1e-6)
    {
        if (f.unit == 8) frac = unswing (frac, f.r);
        else
        {
            const double half = std::floor (frac * 2.0);
            frac = (half + unswing (frac * 2.0 - half, f.r)) / 2.0;
        }
    }
    return (whole + frac) * 4.0;   // in 16ths
}

static double gridError (const Performance& p, const Feel& f, double shift = 0)
{
    double e = 0;
    for (auto& h : p.hits)
    {
        const double s = placeOnGrid (h.beat + shift, f);
        e += (s - std::round (s)) * (s - std::round (s));
    }
    return e / juce::jmax<size_t> (1, p.hits.size());
}

Grid quantise (const Performance& p)
{
    // The feel: straight, an 8th-note shuffle or a 16th swing, whichever the notes sit on best
    // (a swing has to fit clearly better than straight to be chosen). Recordings can also sit
    // a little early or late against the beat overall, so that's found too (less than a 16th).
    Feel best;
    double shift = 0, bestErr = 1e9, straightErr = 1e9;
    for (double sh = -0.125; sh < 0.125; sh += 1.0 / 96.0)
        if (const double e = gridError (p, {}, sh); e < straightErr) { straightErr = e; shift = sh; }
    bestErr = straightErr;
    double swungShift = shift; Feel swung;
    double swungErr = 1e9;
    for (int unit : { 8, 16 })
        for (double r = 0.54; r <= 0.72; r += 0.01)
            for (double sh = -0.125; sh < 0.125; sh += 1.0 / 48.0)
            {
                const Feel f { unit, r };
                if (const double e = gridError (p, f, sh); e < swungErr) { swungErr = e; swung = f; swungShift = sh; }
            }
    if (swungErr < straightErr * 0.6 && straightErr - swungErr > 0.0003) { best = swung; shift = swungShift; bestErr = swungErr; }   // convincingly swung

    Grid g;
    g.beats = p.beats;
    g.unit = best.unit;
    g.swing = best.r > 0.5 ? (float) juce::jlimit (0.0, 1.0, (best.r - 0.5) / (2.0 / 3.0 - 0.5)) : 0.0f;
    const int spb = g.stepsPerBar();
    const int lastStep = (int) std::llround (placeOnGrid (p.hits.back().beat + shift, best));
    g.bars = juce::jmax (1, lastStep / spb + 1);
    for (auto& c : g.cells) c.assign ((size_t) (g.bars * spb), 0);

    // loudness: each lane against its own loudest hits (players differ, and so do kits)
    std::array<int, Lane::count> loud {};
    {
        std::array<std::vector<int>, Lane::count> vels;
        for (auto& h : p.hits) vels[(size_t) h.lane].push_back (h.velocity);
        for (int l = 0; l < Lane::count; ++l)
        {
            auto& v = vels[(size_t) l];
            if (v.empty()) continue;
            std::sort (v.begin(), v.end());
            loud[(size_t) l] = v[(size_t) ((v.size() - 1) * 9 / 10)];   // 90th percentile
        }
    }
    auto rank = [] (uint8_t v) { return v == Step::accent ? 3 : v == Step::hit ? 2 : v == Step::ghost ? 1 : 0; };
    for (auto& h : p.hits)
    {
        const int s = (int) std::llround (placeOnGrid (h.beat + shift, best));
        if (s < 0 || s >= (int) g.cells[0].size()) continue;
        const int ref = juce::jmax (1, loud[(size_t) h.lane]);
        uint8_t v = Step::hit;
        if (h.velocity < ref * 0.55 && h.velocity < 70) v = Step::ghost;
        else if (h.velocity >= ref * 0.97 && ref >= 64) v = Step::accent;
        auto& c = g.cells[(size_t) h.lane][(size_t) s];
        if (rank (v) > rank (c)) c = v;
    }
    return g;
}

void alignDownbeat (Grid& g)
{
    // Drummers come in on the "one" with a kick, hit the snare on the backbeat and keep time on
    // the hats or ride on the 8ths. If that fits clearly better somewhere later in the bar, the
    // recording started mid-bar (or a 16th off), so the bar lines move.
    const int spb = g.stepsPerBar(), n = (int) g.cells[0].size();
    if (n < spb * 2) return;
    auto score = [&] (int shift)
    {
        double s = 0;
        for (int i = shift; i < n; ++i)
        {
            const int pos = (i - shift) % spb;
            const auto k = g.cells[Lane::kick][(size_t) i], sn = g.cells[Lane::snare][(size_t) i];
            if (k && pos == 0) s += 2;
            if (sn && sn != Step::ghost && g.beats >= 2 && pos % 8 == 4) s += 1;
            for (int l : { (int) Lane::chh, (int) Lane::ride, (int) Lane::ohh })
                if (g.cells[(size_t) l][(size_t) i] && g.cells[(size_t) l][(size_t) i] != Step::ghost) s += pos % 2 == 0 ? 0.2 : -0.2;
        }
        return s;
    };
    int bestShift = 0;
    double best = score (0);
    for (int sh = 1; sh < spb; ++sh)
        if (const double v = score (sh); v > best * 1.15 + 1.0) { best = v; bestShift = sh; }
    if (bestShift == 0) return;
    for (auto& c : g.cells) c.erase (c.begin(), c.begin() + bestShift);
    g.bars = juce::jmax (1, (int) g.cells[0].size() / spb);
    for (auto& c : g.cells) c.resize ((size_t) (g.bars * spb), 0);
}

static bool barIsEmpty (const Grid& g, int bar)
{
    const int spb = g.stepsPerBar();
    for (int l = 0; l < Lane::count; ++l)
        for (int i = 0; i < spb; ++i)
            if (g.cells[(size_t) l][(size_t) (bar * spb + i)]) return false;
    return true;
}

// How alike two stretches of bars are: shared hits / all hits (crashes don't count; they
// mark sections, not the groove).
static float similarity (const Grid& g, int a, int b, int bars)
{
    const int spb = g.stepsPerBar();
    int both = 0, either = 0;
    for (int l = 0; l < Lane::count; ++l)
    {
        if (l == Lane::crash) continue;
        for (int i = 0; i < bars * spb; ++i)
        {
            const bool x = g.cells[(size_t) l][(size_t) (a * spb + i)] != 0, y = g.cells[(size_t) l][(size_t) (b * spb + i)] != 0;
            both += x && y; either += x || y;
        }
    }
    return either == 0 ? 1.0f : (float) both / (float) either;
}

Loop findLoop (const Grid& g, int maxBars)
{
    // For a loop of L bars, each place in it (bar 1 of L, bar 2 of L...) gets the bar that's
    // most like the others in that place. How typical the loop is: how alike every bar is to
    // its place's bar, on average. The shortest loop that's typical enough wins.
    auto tryLength = [&] (int L)
    {
        Loop loop;
        double total = 0; int counted = 0, all = 0, outliers = 0;
        for (int phase = 0; phase < L; ++phase)
        {
            std::vector<int> barsHere;
            for (int b = phase; b < g.bars; b += L) if (! barIsEmpty (g, b)) barsHere.push_back (b);
            if (barsHere.empty()) return Loop {};
            int medoid = barsHere.front(); float best = -1;
            for (int a : barsHere)
            {
                float sum = 0;
                for (int b : barsHere) if (b != a) sum += similarity (g, a, b, 1);
                if (sum > best) { best = sum; medoid = a; }
            }
            loop.barIndex.push_back (medoid);
            // bars nothing like their place's bar are fills or breaks: they don't count against
            // the loop, as long as there aren't too many of them
            for (int b : barsHere)
            {
                if (b == medoid && barsHere.size() > 1) continue;
                const float sim = similarity (g, medoid, b, 1);
                ++all;
                if (sim < 0.5f) { ++outliers; continue; }
                total += sim; ++counted;
            }
        }
        loop.typicality = counted > 0 ? (float) (total / counted) : (all == 0 ? 1.0f : 0.0f);
        if (all > 0 && outliers * 3 > all) loop.typicality *= 0.5f;   // mostly not this loop
        return loop;
    };
    std::vector<Loop> loops;
    float most = 0;
    for (int L = 1; L <= juce::jmin (maxBars, g.bars); L *= 2)
    {
        auto loop = tryLength (L);
        if (loop.barIndex.empty()) continue;
        most = juce::jmax (most, loop.typicality);
        loops.push_back (loop);
    }
    if (loops.empty()) { Loop l; l.barIndex = { 0 }; return l; }
    for (auto& l : loops) if (l.typicality >= 0.95f) return l;            // it repeats (nearly) exactly
    for (auto& l : loops) if (l.typicality >= most - 0.04f) return l;     // the shortest that's about as typical as any
    return loops.back();
}

DrumPattern cut (const Grid& g, const Loop& loop)
{
    DrumPattern p;
    p.beats = g.beats; p.bars = loop.bars(); p.unit = g.unit; p.swing = g.swing;
    const int spb = g.stepsPerBar();
    for (int l = 0; l < Lane::count; ++l)
    {
        auto& dst = p.steps[(size_t) l];
        dst.clear();
        for (int b : loop.barIndex)
        {
            auto& src = g.cells[(size_t) l];
            dst.insert (dst.end(), src.begin() + b * spb, src.begin() + (b + 1) * spb);
        }
    }
    return p;
}

std::optional<DrumPattern> importFile (const juce::File& f, juce::String& error, juce::String& note)
{
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in)) { error = "Couldn't read " + f.getFileName() + " as a MIDI file."; return std::nullopt; }
    auto perf = read (mf, error);
    if (! perf) return std::nullopt;
    auto grid = quantise (*perf);
    // skip a silent lead-in
    int first = 0;
    while (first < grid.bars - 1 && barIsEmpty (grid, first)) ++first;
    if (first > 0)
    {
        for (auto& c : grid.cells) c.erase (c.begin(), c.begin() + first * grid.stepsPerBar());
        grid.bars -= first;
    }
    const auto loop = findLoop (grid, 4);
    auto p = cut (grid, loop);
    p.bpm = (int) std::lround (perf->bpm);
    p.name = f.getFileNameWithoutExtension().replaceCharacter ('_', ' ').trim();
    p.source = "user";
    if (grid.bars > loop.bars())
        note = "used the main groove (" + juce::String (loop.bars()) + (loop.bars() == 1 ? " bar" : " bars") + ") from its " + juce::String (grid.bars) + " bars";
    if (perf->ignoredNotes > 0)
        note << (note.isEmpty() ? "" : "; ") << juce::String (perf->ignoredNotes) << " notes weren't drums the Virtual Drummer plays";
    return p;
}

juce::MidiFile toMidi (const DrumPattern& p, int repeats)
{
    static const int notes[] = { 49, 51, 46, 42, 45, 38, 36 };
    juce::MidiMessageSequence seq;
    const int tpq = 480, stepTicks = tpq / 4;
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (p.beats, 4), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / juce::jmax (40, p.bpm > 0 ? p.bpm : 120))), 0);
    const int len = p.length();
    for (int r = 0; r < juce::jmax (1, repeats); ++r)
        for (int i = 0; i < len; ++i)
            for (int l = 0; l < Lane::count; ++l)
            {
                const auto v = p.steps[(size_t) l][(size_t) i];
                if (! v) continue;
                double t = (double) ((r * len + i) * stepTicks);
                // as the Virtual Drummer plays it (swingOffset in Drums.cpp)
                if (p.swing > 0)
                {
                    static const double k8[] = { 0, 0.333, 0.667, 0.333 };
                    t += p.unit == 8 ? p.swing * stepTicks * k8[i % 4] : (i % 2 == 1 ? p.swing * stepTicks * 0.333 : 0.0);
                }
                const juce::uint8 vel = v == Step::accent ? 120 : v == Step::ghost ? 45 : 90;
                seq.addEvent (juce::MidiMessage::noteOn (10, notes[l], vel), t);
                seq.addEvent (juce::MidiMessage::noteOff (10, notes[l]), t + stepTicks / 2);
            }
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);
    return mf;
}
}

// ================================================================= library
DrumPatterns& DrumPatterns::get() { static DrumPatterns d; return d; }

static void loadInto (std::vector<DrumPattern>& out, const char* data, int size)
{
    const auto v = juce::JSON::parse (juce::String::fromUTF8 (data, size));
    if (auto* a = v["patterns"].getArray())
        for (auto& x : *a)
            if (auto p = DrumPattern::fromVar (x)) out.push_back (*p);
}

DrumPatterns::DrumPatterns()
{
    loadInto (builtIn, PatternData::riffforge_json, PatternData::riffforge_jsonSize);
    loadInto (builtIn, PatternData::groove_json, PatternData::groove_jsonSize);
}

const juce::StringArray& DrumPatterns::genres()
{
    static const juce::StringArray g { "Rock", "Metal", "Punk", "Blues", "Jazz", "Country", "Funk", "Pop",
                                       "Soul & R&B", "Hip-Hop", "Reggae", "Latin", "World", "Dance", "My Patterns" };
    return g;
}

void DrumPatterns::setUserFolder (const juce::File& folder)
{
    {
        const juce::ScopedLock sl (lock);
        userFolder = folder;
        user.clear();
        const auto v = juce::JSON::parse (folder.getChildFile ("patterns.json").loadFileAsString());
        if (auto* a = v["patterns"].getArray())
            for (auto& x : *a)
                if (auto p = DrumPattern::fromVar (x)) { p->source = "user"; user.push_back (*p); }
    }
    sendChangeMessage();
}

void DrumPatterns::saveUser() const
{
    if (userFolder == juce::File()) return;
    userFolder.createDirectory();
    juce::Array<juce::var> a;
    for (auto& p : user) a.add (p.toVar());
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("patterns", a);
    userFolder.getChildFile ("patterns.json").replaceWithText (juce::JSON::toString (juce::var (o)));
}

std::vector<DrumPattern> DrumPatterns::all() const
{
    const juce::ScopedLock sl (lock);
    auto out = builtIn;
    out.insert (out.end(), user.begin(), user.end());
    return out;
}

std::vector<DrumPattern> DrumPatterns::inGenre (const juce::String& genre, int beats) const
{
    const juce::ScopedLock sl (lock);
    std::vector<DrumPattern> out;
    auto take = [&] (const std::vector<DrumPattern>& from)
    {
        for (auto& p : from)
            if ((genre.isEmpty() || p.genre == genre || (genre == "My Patterns" && p.source == "user")) && (beats == 0 || p.beats == beats))
                out.push_back (p);
    };
    if (genre == "My Patterns") take (user);
    else { take (builtIn); take (user); }
    return out;
}

std::optional<DrumPattern> DrumPatterns::find (const juce::String& id) const
{
    const juce::ScopedLock sl (lock);
    for (auto* list : { &builtIn, &user })
        for (auto& p : *list) if (p.id == id) return p;
    return std::nullopt;
}

std::optional<DrumPattern> DrumPatterns::findByName (const juce::String& name) const
{
    const juce::ScopedLock sl (lock);
    for (auto& p : builtIn) if (p.source == "riffforge" && p.name == name) return p;
    return std::nullopt;
}

int DrumPatterns::count (const juce::String& genre, int beats) const { return (int) inGenre (genre, beats).size(); }

juce::String DrumPatterns::addUser (DrumPattern p, juce::String& error)
{
    if (p.hitCount() == 0) { error = "That pattern has no hits."; return {}; }
    if (p.name.trim().isEmpty()) p.name = "My pattern";
    if (p.genre.isEmpty() || ! genres().contains (p.genre)) p.genre = "My Patterns";
    p.source = "user";
    juce::String text;
    for (auto& l : p.steps) text << PatternText::encode (l) << "|";
    p.id = "user:" + juce::String::toHexString (text.hashCode64()) + juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0xffff));
    {
        const juce::ScopedLock sl (lock);
        user.push_back (p);
        saveUser();
    }
    sendChangeMessage();
    return p.id;
}

bool DrumPatterns::removeUser (const juce::String& id)
{
    {
        const juce::ScopedLock sl (lock);
        auto it = std::find_if (user.begin(), user.end(), [&] (auto& p) { return p.id == id; });
        if (it == user.end()) return false;
        user.erase (it);
        saveUser();
    }
    sendChangeMessage();
    return true;
}

bool DrumPatterns::renameUser (const juce::String& id, const juce::String& name, const juce::String& genre)
{
    {
        const juce::ScopedLock sl (lock);
        auto it = std::find_if (user.begin(), user.end(), [&] (auto& p) { return p.id == id; });
        if (it == user.end()) return false;
        if (name.trim().isNotEmpty()) it->name = name.trim();
        if (genres().contains (genre)) it->genre = genre;
        saveUser();
    }
    sendChangeMessage();
    return true;
}
