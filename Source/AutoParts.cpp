// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "AutoParts.h"
#include "AiDrummer.h"
#include "VirtualBassist.h"

namespace AutoParts
{
namespace
{
    using Audio = std::vector<std::pair<std::shared_ptr<const juce::AudioBuffer<float>>, double>>;
    Audio recordings (const Project& p, const Riff& r, bool skipBass)
    {
        Audio out;
        for (int i = 0; i < r.numLayers(); ++i)
        {
            if (r.takes[(size_t) i].isEmpty() || (skipBass && Bassist::isBassLayer (r, i))) continue;
            auto t = p.takes.find (r.takes[(size_t) i]);
            if (t != p.takes.end() && t->second.audio) out.push_back ({ t->second.audio, t->second.sampleRate });
        }
        return out;
    }
    bool realDrums (const DrumPart& d) { return d.patternId == "riffworks:drums" || d.patternId.startsWith ("audio:") || d.patternId.startsWith ("id-"); }
    juce::int64 seedFor (const juce::String& id) { return (juce::int64) (id.hashCode64() & 0x7fffffff) + 1; }
}

Plan plan (const Project& p, bool drums, bool bass)
{
    Plan pl;
    for (auto& r : p.riffs)
    {
        if (r.numTakes() == 0) continue;
        if (drums && ! realDrums (r.drums)) pl.drums.push_back (r.id);
        bool hasBass = false;
        for (int i = 0; i < r.numLayers(); ++i) hasBass |= r.takes[(size_t) i].isNotEmpty() && Bassist::isBassLayer (r, i);
        if (bass && ! hasBass) pl.bass.push_back (r.id);
    }
    return pl;
}

Written write (const Project& p, const Plan& pl, int lowestBassNote, std::function<void (float)> progress)
{
    Written w;
    const int total = (int) (pl.drums.size() + pl.bass.size());
    int done = 0;
    auto tick = [&] { ++done; if (progress) progress ((float) done / (float) juce::jmax (1, total)); };
    if (! pl.drums.empty())
    {
        juce::String err;
        auto model = AiDrummer::Library::model (err);
        if (model == nullptr) { w.error = err; w.failed += (int) pl.drums.size(); done += (int) pl.drums.size(); }
        else
            for (auto& id : pl.drums)
            {
                const auto* r = p.findRiff (id);
                if (r == nullptr) { tick(); continue; }
                const int beats = r->beatsPerBar, steps = beats * 4 * juce::jmin (r->bars, 4);
                const double stepSeconds = 60.0 / juce::jmax (1.0, r->beatBpm()) / 4.0;
                std::vector<AiDrummer::Rhythm> heard;
                for (auto& [buf, sr] : recordings (p, *r, false)) heard.push_back (AiDrummer::detect (*buf, sr, stepSeconds, steps));
                AiDrummer::Options o;
                o.seed = seedFor (id);
                juce::String e;
                if (auto part = AiDrummer::generate (*model, AiDrummer::combine (heard), beats, r->bars, o, e)) w.drums[id] = *part;
                else ++w.failed;
                tick();
            }
    }
    for (auto& id : pl.bass)
    {
        const auto* r = p.findRiff (id);
        if (r == nullptr) { tick(); continue; }
        const int beats = r->beatsPerBar, steps = beats * 4 * juce::jmin (r->bars, 8);
        const double stepSeconds = 60.0 / juce::jmax (1.0, r->beatBpm()) / 4.0;
        std::vector<std::vector<Bassist::HeardNote>> heard;
        for (auto& [buf, sr] : recordings (p, *r, true)) heard.push_back (Bassist::hear (*buf, sr, stepSeconds, steps));
        Bassist::Options o;
        o.seed = seedFor (id);
        o.lowest = juce::jmax (28, lowestBassNote);
        // the drums it'll play with: the AI Drummer's new part when there is one
        const DrumPart drums = w.drums.count (id) ? w.drums[id] : r->drums;
        o.drums = &drums;
        juce::String e;
        if (auto part = Bassist::write (Bassist::combine (heard, steps), beats, r->bars, o, e)) w.bass[id] = *part;
        else ++w.failed;
        tick();
    }
    return w;
}

int apply (Project& p, const Written& w)
{
    std::set<juce::String> changed;
    for (auto& [id, part] : w.drums)
        if (auto* r = p.findRiff (id))
        {
            auto d = part;
            d.enabled = r->drums.enabled;   // (a riff whose drums were off in RiffWorks stays off)
            d.intensity = r->drums.intensity; d.swing = r->drums.swing; d.unit = r->drums.unit; d.variation = r->drums.variation;
            r->drums = d;
            changed.insert (id);
        }
    for (auto& [id, part] : w.bass)
        if (auto* r = p.findRiff (id)) { r->bass = part; changed.insert (id); }
    return (int) changed.size();
}
}
