// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Makes Resources/Patterns/groove.json from the Groove MIDI Dataset (Google Magenta, CC BY 4.0,
// https://magenta.tensorflow.org/datasets/groove), using the same MIDI reading as importing
// a file in RiffForge: each "beat" performance is quantised, its most typical 1, 2 or 4 bars
// kept as a loop, near-duplicates dropped, and the rest sorted into RiffForge's genres.
//
//   cmake --build build --target MakePatterns
//   MakePatterns <groove folder with info.csv> Resources/Patterns/groove.json

#include <JuceHeader.h>
#include "../Source/DrumPatterns.h"

static juce::String genreFor (const juce::String& style)
{
    const auto g = style.upToFirstOccurrenceOf ("/", false, false), sub = style.fromFirstOccurrenceOf ("/", false, false);
    if (g == "rock") return "Rock";
    if (g == "punk") return "Punk";
    if (g == "blues") return "Blues";
    if (g == "jazz") return "Jazz";
    if (g == "country") return "Country";
    if (g == "funk") return "Funk";
    if (g == "pop") return "Pop";
    if (g == "soul" || g == "gospel") return "Soul & R&B";
    if (g == "hiphop") return "Hip-Hop";
    if (g == "reggae") return "Reggae";
    if (g == "latin" || g == "afrocuban") return "Latin";
    if (g == "afrobeat" || g == "highlife" || g == "middleeastern") return "World";
    if (g == "neworleans") return sub == "secondline" ? "Jazz" : "Funk";
    if (g == "dance") return "Dance";
    return {};
}

static juce::String nameFor (const juce::String& style)
{
    const auto g = style.upToFirstOccurrenceOf ("/", false, false), sub = style.fromFirstOccurrenceOf ("/", false, false);
    static const std::map<juce::String, juce::String> main {
        { "rock", "Rock" }, { "punk", "Punk" }, { "blues", "Blues" }, { "jazz", "Jazz" }, { "country", "Country" }, { "funk", "Funk" },
        { "pop", "Pop" }, { "soul", "Soul" }, { "gospel", "Gospel" }, { "hiphop", "Hip-Hop" }, { "reggae", "Reggae" }, { "latin", "Latin" },
        { "afrocuban", "Afro-Cuban" }, { "afrobeat", "Afrobeat" }, { "highlife", "Highlife" }, { "middleeastern", "Middle Eastern" },
        { "neworleans", "New Orleans" }, { "dance", "Dance" } };
    static const std::map<juce::String, juce::String> subs {
        { "purdieshuffle", "Purdie Shuffle" }, { "mediumfast", "Medium-Fast Swing" }, { "sambareggae", "Samba Reggae" },
        { "secondline", "Second Line" }, { "halftime", "Half-Time Rock" }, { "chacha", "Cha-Cha" }, { "prog", "Prog Rock" },
        { "indie", "Indie Rock" }, { "soft", "Soft Pop" }, { "shuffle", "Shuffle" }, { "fast", "Fast" }, { "funk", "Funk" },
        { "latin", "Latin Funk" }, { "rock", "Funk Rock" }, { "rockabilly", "Rockabilly" }, { "folk", "Folk Rock" } };
    const auto base = main.count (g) ? main.at (g) : g;
    if (sub.isEmpty() || sub.startsWith ("groove")) return base;
    if (subs.count (sub))
    {
        const auto s = subs.at (sub);
        if (sub == "shuffle" || sub == "fast") return base + " " + s;
        if (sub == "funk" && g == "jazz") return "Jazz Funk";
        if (sub == "funk") return base + " Funk";
        return s;
    }
    juce::StringArray words;
    for (auto w : juce::StringArray::fromTokens (sub, "-", {})) words.add (w.substring (0, 1).toUpperCase() + w.substring (1));
    auto n = words.joinIntoString (" ");
    return n.containsIgnoreCase (base) ? n : n;
}

static float likeness (const DrumPattern& a, const DrumPattern& b)
{
    if (a.beats != b.beats || a.bars != b.bars) return 0;
    int both = 0, either = 0;
    for (int l = 0; l < Lane::count; ++l)
        for (int i = 0; i < a.length(); ++i)
        {
            const bool x = a.steps[(size_t) l][(size_t) i] != 0, y = b.steps[(size_t) l][(size_t) i] != 0;
            both += x && y; either += x || y;
        }
    return either ? (float) both / (float) either : 1.0f;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::cerr << "MakePatterns <groove folder> <out.json>\n"; return 1; }
    const juce::File root (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    auto rows = juce::StringArray::fromLines (root.getChildFile ("info.csv").loadFileAsString());
    if (rows.size() < 2) { std::cerr << "no info.csv in " << root.getFullPathName() << "\n"; return 1; }
    const auto head = juce::StringArray::fromTokens (rows[0], ",", "");
    auto col = [&] (const juce::String& n) { return head.indexOf (n); };

    struct Cand { DrumPattern p; float typ; juce::String style; };
    std::vector<Cand> cands;
    int read = 0, skipped = 0;
    for (int r = 1; r < rows.size(); ++r)
    {
        const auto f = juce::StringArray::fromTokens (rows[r], ",", "");
        if (f.size() < head.size() || f[col ("beat_type")] != "beat") continue;
        const auto sig = f[col ("time_signature")];
        int beats = sig == "4-4" ? 4 : sig == "3-4" || sig == "6-8" ? 3 : 0;
        if (beats == 0) { ++skipped; continue; }
        const auto style = f[col ("style")], genre = genreFor (style);
        if (genre.isEmpty()) { ++skipped; continue; }
        juce::FileInputStream in (root.getChildFile (f[col ("midi_filename")]));
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) { ++skipped; continue; }
        juce::String err;
        const double bpm = f[col ("bpm")].getDoubleValue();
        auto perf = MidiDrums::read (mf, err, bpm);
        if (! perf) { ++skipped; continue; }
        perf->beats = beats;
        auto grid = MidiDrums::quantise (*perf);
        MidiDrums::alignDownbeat (grid);
        const auto loop = MidiDrums::findLoop (grid, 4);
        auto p = MidiDrums::cut (grid, loop);
        if (loop.typicality < 0.5f || p.hitCount() < 6) { ++skipped; continue; }
        {
            // every bar of the loop has to be playing (not a lead-in or a break)
            bool thin = false;
            for (int b = 0; b < p.bars; ++b)
            {
                int n = 0;
                for (int l = 0; l < Lane::count; ++l)
                    for (int i = 0; i < p.stepsPerBar(); ++i) n += p.steps[(size_t) l][(size_t) (b * p.stepsPerBar() + i)] != 0;
                thin = thin || n < p.beats * 2;
            }
            if (thin) { ++skipped; continue; }
        }
        // In backbeat styles, keep only loops that clearly sit right in the bar (kick on the one,
        // snare on 2 and 4): those were quantised from a clean start and play as expected.
        if (genre != "Jazz" && genre != "Latin" && genre != "World" && genre != "Reggae" && beats == 4)
        {
            int ones = 0, backbeats = 0;
            for (int b = 0; b < p.bars; ++b)
            {
                const int o = b * 16;
                ones += p.steps[Lane::kick][(size_t) o] != 0;
                for (int k : { 4, 12 })
                {
                    const auto v = p.steps[Lane::snare][(size_t) (o + k)];
                    backbeats += v == Step::hit || v == Step::accent;
                }
            }
            if (ones * 2 < p.bars || backbeats < p.bars * 3 / 2) { ++skipped; continue; }
        }
        ++read;
        const auto drummer = f[col ("drummer")].fromFirstOccurrenceOf ("drummer", false, false);
        p.id = "gmd:" + f[col ("id")].replace ("/", "-").replace ("drummer", "d").replace ("session", "s");
        p.genre = genre;
        p.source = "groove";
        p.bpm = (int) std::lround (bpm);
        p.credit = "Groove MIDI Dataset (Google Magenta), drummer " + drummer + ", CC BY 4.0";
        cands.push_back ({ p, loop.typicality, style });
    }
    // the most typical first; drop near-copies within a genre
    std::stable_sort (cands.begin(), cands.end(), [] (auto& a, auto& b) { return a.typ > b.typ; });
    std::map<juce::String, std::vector<DrumPattern>> byGenre;
    std::map<juce::String, juce::String> styleOf;
    for (auto& c : cands)
    {
        auto& list = byGenre[c.p.genre];
        if (list.size() >= (c.p.genre == "Rock" ? 40u : 32u)) continue;
        if (std::any_of (list.begin(), list.end(), [&] (auto& o) { return likeness (o, c.p) >= 0.85f; })) continue;
        styleOf[c.p.id] = c.style;
        list.push_back (c.p);
    }
    juce::Array<juce::var> all;
    int kept = 0;
    for (auto& g : DrumPatterns::genres())
    {
        auto it = byGenre.find (g);
        if (it == byGenre.end()) continue;
        auto& list = it->second;
        for (auto& p : list) p.name = nameFor (styleOf[p.id]);
        // number same-named ones, slowest first
        std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.name != b.name ? a.name < b.name : a.bpm < b.bpm; });
        std::map<juce::String, int> total, seen;
        for (auto& p : list) ++total[p.name];
        for (auto& p : list)
        {
            if (total[p.name] > 1) p.name << " " << ++seen[p.name];
            all.add (p.toVar());
            ++kept;
        }
        std::cout << g << ": " << list.size() << "\n";
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("about", "Drum grooves from the Groove MIDI Dataset by Google Magenta (https://magenta.tensorflow.org/datasets/groove), "
                             "licensed CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Quantised into loops by RiffForge's Tools/MakePatterns.cpp. "
                             "Lanes: one character per 16th: . off, x hit, X accent, g ghost.");
    o->setProperty ("version", 1);
    o->setProperty ("patterns", all);
    out.replaceWithText (juce::JSON::toString (juce::var (o), true));
    std::cout << "read " << read << ", skipped " << skipped << ", kept " << kept << " -> " << out.getFullPathName() << "\n";
    return 0;
}
