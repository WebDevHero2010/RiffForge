// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "InstantDrummer.h"

namespace InstantDrummer
{
namespace
{
    // InstantDrummer's part codes, as its exports name them
    const std::pair<const char*, const char*> kCodes[] = {
        { "VER", "Verse" }, { "CHO", "Chorus" }, { "BRE", "Bridge" }, { "INT", "Intro" }, { "OUT", "Outro" }, { "END", "Ending" },
        { "CRA", "Crash" }, { "SOL", "Solo" }, { "BAS", "Basic" }, { "DOU", "Double" }, { "TOM", "Tom fill" }, { "FIL", "Fill" },
        { "ALT", "Alternate" }, { "PRE", "Pre-chorus" }, { "HAL", "Half time" }, { "ROCK", "Rock" }, { "META", "Metal" } };

    int levenshtein (const juce::String& a, const juce::String& b)
    {
        std::vector<int> prev ((size_t) b.length() + 1), cur ((size_t) b.length() + 1);
        for (int j = 0; j <= b.length(); ++j) prev[(size_t) j] = j;
        for (int i = 1; i <= a.length(); ++i)
        {
            cur[0] = i;
            for (int j = 1; j <= b.length(); ++j)
                cur[(size_t) j] = juce::jmin (prev[(size_t) j] + 1, cur[(size_t) j - 1] + 1, prev[(size_t) j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1));
            std::swap (prev, cur);
        }
        return prev[(size_t) b.length()];
    }

    juce::String slug (const juce::String& s)
    {
        juce::String out;
        for (auto c : s.toLowerCase())
            if (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128) out << juce::String::charToString (c);
            else if (out.isNotEmpty() && ! out.endsWithChar ('-')) out << "-";
        return out.trimCharactersAtEnd ("-");
    }

    juce::File libraryFolder() { return DrumPatterns::get().getUserFolder().getChildFile ("InstantDrummer"); }

    // The whole part as played, every bar (InstantDrummer parts start on the one).
    std::optional<DrumPattern> partPattern (const Part& p, juce::String& error)
    {
        juce::FileInputStream in (p.midi);
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) { error = "couldn't read " + p.midi.getFileName(); return std::nullopt; }
        auto perf = MidiDrums::read (mf, error, p.bpm > 0 ? (double) p.bpm : 0.0);
        if (! perf) return std::nullopt;
        auto grid = MidiDrums::quantise (*perf);
        if (grid.bars <= 0) { error = "no drum hits in " + p.midi.getFileName(); return std::nullopt; }
        DrumPattern d;
        d.beats = grid.beats;
        d.bars = juce::jlimit (1, 64, grid.bars);
        d.bpm = (int) std::lround (perf->bpm);
        d.unit = grid.unit;
        d.swing = grid.swing;
        const int len = d.stepsPerBar() * d.bars;
        for (int l = 0; l < Lane::count; ++l)
        {
            auto& dst = d.steps[(size_t) l];
            dst.assign ((size_t) len, 0);
            const auto& src = grid.cells[(size_t) l];
            for (int i = 0; i < len && i < (int) src.size(); ++i) dst[(size_t) i] = src[(size_t) i];
        }
        return d;
    }
}

juce::String squash (const juce::String& s)
{
    return s.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");
}

juce::String tidy (const juce::String& s)
{
    const auto t = s.trim();
    if (t != t.toUpperCase()) return t;                      // already has its own capitals
    juce::String out;
    bool start = true;
    for (auto c : t)
    {
        if (juce::CharacterFunctions::isLetter (c)) { out << juce::String::charToString (start ? juce::CharacterFunctions::toUpperCase (c) : juce::CharacterFunctions::toLowerCase (c)); start = false; }
        else { out << juce::String::charToString (c); if (! juce::CharacterFunctions::isDigit (c)) start = true; }
    }
    return out;
}

juce::String sessionName (const juce::String& folderName)
{
    auto n = folderName.trim();
    if (n.endsWithIgnoreCase (" converted")) n = n.dropLastCharacters (10).trim();
    while (n.endsWithChar (')') && n.containsChar ('(')) n = n.upToLastOccurrenceOf ("(", false, false).trim();   // "(1)" copies
    return tidy (n);
}

juce::String labelFor (const juce::String& code, int variant)
{
    const auto up = code.toUpperCase().trim();
    juce::String label;
    for (auto& [c, name] : kCodes) if (up == c) label = name;
    // some sessions spell the codes out a little more ("VERS", "BRID", "CHOR")
    if (label.isEmpty() && up.length() >= 3 && up.length() <= 5)
        for (auto& [c, name] : kCodes)
            if (juce::String (name).toUpperCase().startsWith (up)) { label = name; break; }
    if (label.isEmpty() && up.isEmpty()) label = "Groove";   // parts with no code, only numbers ("CHILLFACTOR3_(4)")
    if (label.isEmpty()) label = tidy (code).replaceCharacters ("_-", "  ").trim();
    return variant > 1 ? label + " " + juce::String (variant) : label;
}

Part parsePart (const juce::String& partFolder, const juce::String& sessionFolder)
{
    Part p;
    auto n = partFolder.trim();
    if (n.startsWithIgnoreCase ("drums_")) n = n.substring (6);
    // "120bpm_" in front: the tempo it was exported at
    if (const int i = n.indexOfIgnoreCase ("bpm_"); i > 0 && n.substring (0, i).containsOnly ("0123456789"))
    {
        p.bpm = n.substring (0, i).getIntValue();
        n = n.substring (i + 4);
    }
    // the session's own name in front ("6CYLINDER_", "DEMO-")
    const auto ses = sessionFolder.trim().upToLastOccurrenceOf (" converted", false, true).trim();
    if (ses.isNotEmpty() && n.startsWithIgnoreCase (ses) && n.length() > ses.length() && juce::String ("_- ").containsChar (n[ses.length()]))
        n = n.substring (ses.length() + 1);
    else if (const int cut = n.indexOfAnyOf ("_-"); cut >= 6 && squash (ses).startsWith (squash (n.substring (0, cut)).substring (0, 6))
             && levenshtein (squash (n.substring (0, cut)), squash (ses).substring (0, squash (n.substring (0, cut)).length())) <= 1)
        n = n.substring (cut + 1);   // the session's name cut short ("CHILLFACTOR3_" in CHILLFACTORY3)
    // the export number at the end ("VER7", "BOMBA_11", "ALT 1")
    int end = n.length();
    while (end > 0 && juce::CharacterFunctions::isDigit (n[end - 1])) --end;
    if (end < n.length())
    {
        p.order = n.substring (end).getIntValue();
        n = n.substring (0, end).trimCharactersAtEnd ("_- ");
    }
    // "(1)": a second part with the same code
    if (n.endsWithChar (')') && n.containsChar ('('))
    {
        p.variant = n.fromLastOccurrenceOf ("(", false, false).getIntValue() + 1;
        n = n.upToLastOccurrenceOf ("(", false, false).trim();
    }
    p.raw = n;
    p.label = labelFor (n, p.variant);
    return p;
}

juce::String Session::packId() const
{
    return "id-" + slug (collection.isNotEmpty() ? collection + "-" + name : name);
}

std::vector<Session> scan (const juce::File& root)
{
    std::map<juce::String, Session> byFolder;
    for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*.mid;*.midi", juce::File::findFiles))
    {
        const auto midi = entry.getFile();
        const auto partDir = midi.getParentDirectory();
        const auto sesDir = partDir == root ? root : partDir.getParentDirectory();
        auto& s = byFolder[sesDir.getFullPathName()];
        if (s.folder == juce::File())
        {
            s.folder = sesDir;
            s.name = sessionName (sesDir.getFileName());
            const auto above = sesDir.getParentDirectory();
            if (sesDir != root && above.isAChildOf (root.getParentDirectory()) && above != root.getParentDirectory()
                && ! above.getFileName().endsWithIgnoreCase (" converted") && above.getFileName() != root.getFileName())
                s.collection = above.getFileName().trim();
        }
        auto p = parsePart (partDir == root ? midi.getFileNameWithoutExtension() : partDir.getFileName(), sesDir.getFileName());
        p.midi = midi;
        for (auto ext : { ".rx2", ".RX2", ".rex", ".REX" })
            if (auto f = midi.withFileExtension (ext); f.existsAsFile()) { p.loop = f; break; }
        if (p.loop == juce::File())
            for (const auto& f : partDir.findChildFiles (juce::File::findFiles, false, "*.rx2;*.rex"))
                if (partDir != root) { p.loop = f; break; }
        // the same part twice (a copy of the folder): keep one
        bool dup = false;
        for (auto& q : s.parts) dup = dup || (q.raw == p.raw && q.variant == p.variant && q.order == p.order);
        if (! dup) s.parts.push_back (p);
    }
    std::vector<Session> out;
    for (auto& [k, s] : byFolder)
    {
        std::sort (s.parts.begin(), s.parts.end(), [] (const Part& a, const Part& b) { return a.order != b.order ? a.order < b.order : a.label < b.label; });
        // two parts that would show the same name get numbers
        std::map<juce::String, int> seen;
        for (auto& p : s.parts) if (int n = ++seen[p.label]; n > 1) p.label << " " << n;
        // the same session found twice (a copied folder): keep the first
        bool dup = false;
        for (auto& o : out) dup = dup || (o.packId() == s.packId());
        if (! dup && ! s.parts.empty()) out.push_back (std::move (s));
    }
    return out;
}

bool isInstantDrummerPack (const juce::String& packId) { return packId.startsWith ("id-"); }

juce::File loopFor (const juce::String& patternId)
{
    // pattern ids are "id-<pack>:<part>"; the loop is kept as InstantDrummer/<pack>/<part>.rx2
    if (! patternId.startsWith ("id-")) return {};
    const auto pack = patternId.upToFirstOccurrenceOf (":", false, false), part = patternId.fromFirstOccurrenceOf (":", false, false);
    for (auto ext : { ".rx2", ".rex" })
        if (auto f = libraryFolder().getChildFile (pack).getChildFile (part + ext); f.existsAsFile()) return f;
    return {};
}

Result importFolder (const juce::File& root)
{
    Result r;
    if (DrumPatterns::get().getUserFolder() == juce::File()) { r.problems.add ("There's no folder for your drum patterns yet."); return r; }
    for (auto& s : scan (root))
    {
        const auto pack = s.packId();
        juce::Array<juce::var> patterns;
        auto loops = libraryFolder().getChildFile (pack);
        loops.deleteRecursively();
        loops.createDirectory();
        for (auto& p : s.parts)
        {
            juce::String err;
            auto pat = partPattern (p, err);
            if (! pat) { r.problems.add (s.name + " " + p.label + ": " + err); continue; }
            const auto partSlug = slug (p.label);
            pat->id = pack + ":" + partSlug;
            pat->name = s.name + " " + p.label;
            pat->genre = "My Patterns";
            pat->source = "instantdrummer";
            pat->credit = "Your own InstantDrummer export";
            auto v = pat->toVar();
            if (auto* o = v.getDynamicObject()) o->setProperty ("rw", p.raw + (p.variant > 1 ? "(" + juce::String (p.variant - 1) + ")" : juce::String()));
            patterns.add (v);
            ++r.parts;
            if (p.loop.existsAsFile() && p.loop.copyFileTo (loops.getChildFile (partSlug + p.loop.getFileExtension().toLowerCase())))
                ++r.loops;
        }
        if (patterns.isEmpty()) continue;
        DrumPatterns::InstalledPack info;
        info.id = pack;
        info.name = (s.collection.isNotEmpty() ? s.collection + " " : juce::String()) + s.name;
        info.credit = "Imported from your InstantDrummer export";
        info.licence = "your own files";
        auto* o = new juce::DynamicObject();
        o->setProperty ("patterns", patterns);
        o->setProperty ("about", "InstantDrummer session " + s.name + (s.collection.isNotEmpty() ? " (" + s.collection + ")" : juce::String())
                                 + ", imported from " + s.folder.getFileName());
        juce::String err;
        if (DrumPatterns::get().installPack (info, juce::JSON::toString (juce::var (o)), err)) ++r.sessions;
        else r.problems.add (s.name + ": " + err);
    }
    if (r.sessions == 0 && r.problems.isEmpty()) r.problems.add ("No InstantDrummer parts (MIDI files) were found in " + root.getFileName() + ".");
    return r;
}

std::optional<Match> find (const juce::String& drummer, const juce::String& part)
{
    if (drummer.trim().isEmpty() || drummer == "None") return std::nullopt;
    const auto whole = squash (drummer), last = squash (drummer.fromLastOccurrenceOf (".", false, false));
    std::optional<Match> best;
    int bestScore = 0;
    for (auto& pack : DrumPatterns::get().installedPacks())
    {
        if (! isInstantDrummerPack (pack.id)) continue;
        // the session: "DiscreteDrums.6Cylinder" against "DiscreteDrums 6Cylinder", or just "6Cylinder"
        const auto pn = squash (pack.name);
        auto sessionScore = [&]
        {
            if (pn == whole) return 3;
            if (last.length() >= 3 && pn.endsWith (last)) return 2;
            if (pn.length() >= 4 && whole.startsWith (pn)) return 2;    // "AfroIslandGrooves.Bomba": the session's style as the drummer
            if (last.length() >= 4 && (pn.contains (last) || last.contains (pn))) return 1;
            return 0;
        }();
        if (sessionScore == 0) continue;
        const auto rp = squash (part);
        for (auto& p : DrumPatterns::get().inPack (pack.id, 0))
        {
            // the part's name without the session's ("6Cylinder Verse" -> "verse")
            const auto label = squash (p.id.fromFirstOccurrenceOf (":", false, false));
            int partScore = 0;
            if (rp.isNotEmpty())
            {
                if (rp == label) partScore = 10;
                else if (rp.length() >= 3 && (label.startsWith (rp) || rp.startsWith (label))) partScore = 7;
                else
                {
                    // exports cut long names to 8 letters ("MekanicBeats-Cheap" -> "MEHANICB")
                    const auto cut = rp.substring (0, juce::jmax (label.length(), 3));
                    if (label.length() >= 5 && levenshtein (cut, label) <= 1) partScore = 6;
                }
            }
            if (partScore == 0)
            {   // no part match: the session's verse or basic groove, else its first part
                partScore = label.startsWith ("verse") || label.startsWith ("basic") ? 2 : 1;
            }
            const int score = sessionScore * 100 + partScore;
            if (score > bestScore)
            {
                bestScore = score;
                best = Match { p.id, pack.name, p.name, partScore >= 6 };
            }
        }
    }
    return best;
}
}
