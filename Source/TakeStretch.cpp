// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "TakeStretch.h"
#include "TimeStretch.h"

TakeStretch::Plan TakeStretch::plan (const Project& p, const juce::String& riffId, double fromBpm, double toBpm)
{
    Plan out;
    out.riffId = riffId; out.fromBpm = fromBpm; out.toBpm = toBpm;
    const auto* r = p.findRiff (riffId);
    if (r == nullptr || fromBpm <= 0 || toBpm <= 0 || std::abs (fromBpm - toBpm) < 1e-9) return out;
    Riff before = *r; before.bpm = fromBpm;
    const double riffSecondsBefore = p.riffSeconds (before);
    for (int i = 0; i < r->numLayers(); ++i)
    {
        const auto& id = r->takes[(size_t) i];
        if (id.isEmpty()) continue;
        Item it;
        it.layer = i; it.takeId = id; it.original = id;
        double base = 1.0;
        if (auto x = p.stretches.find (id); x != p.stretches.end() && p.takes.count (x->second.from))
        {
            it.original = x->second.from;
            base = x->second.ratio;
        }
        auto t = p.takes.find (it.original);
        if (t == p.takes.end() || t->second.audio == nullptr || t->second.audio->getNumSamples() == 0) continue;
        it.source = t->second;
        it.ratio = base * fromBpm / toBpm;   // (slower: longer)
        // a take that fills the riff loops; a shorter one (a part that stops) has silence after it
        const double nowLen = it.source.audio->getNumSamples() * base, riffLen = riffSecondsBefore * it.source.sampleRate;
        it.loop = std::abs (nowLen - riffLen) <= 0.02 * riffLen;
        out.items.push_back (std::move (it));
    }
    return out;
}

static std::shared_ptr<juce::AudioBuffer<float>> stretchBuffer (const juce::AudioBuffer<float>& in, double ratio, double sr, bool loop)
{
    const int inLen = in.getNumSamples(), outLen = juce::jmax (1, (int) std::llround (inLen * ratio));
    std::vector<const float*> ch;
    for (int c = 0; c < in.getNumChannels(); ++c) ch.push_back (in.getReadPointer (c));
    auto res = TimeStretch::stretch (ch, inLen, outLen, sr, loop);
    if (res.size() != ch.size()) return nullptr;
    auto out = std::make_shared<juce::AudioBuffer<float>> ((int) res.size(), outLen);
    for (int c = 0; c < (int) res.size(); ++c) out->copyFrom (c, 0, res[(size_t) c].data(), outLen);
    return out;
}

bool TakeStretch::render (Plan& plan, juce::String& error, const std::function<bool (double)>& progress)
{
    const int n = (int) plan.items.size();
    for (int k = 0; k < n; ++k)
    {
        if (progress && ! progress ((double) k / juce::jmax (1, n))) return false;
        auto& it = plan.items[(size_t) k];
        it.result = {};
        if (std::abs (it.ratio - 1.0) < 1e-6) continue;   // back at the tempo it was recorded at: the original
        it.result.sampleRate = it.source.sampleRate;
        auto audio = stretchBuffer (*it.source.audio, it.ratio, it.source.sampleRate, it.loop);
        if (audio == nullptr) { error = "the recording is too short to stretch"; return false; }
        it.result.audio = audio;
        if (it.source.dry != nullptr && it.source.dry->getNumSamples() > 0)
            it.result.dry = stretchBuffer (*it.source.dry, it.ratio, it.source.sampleRate, it.loop);
    }
    if (progress) progress (1.0);
    return true;
}

int TakeStretch::apply (Project& p, const Plan& plan)
{
    auto* r = p.findRiff (plan.riffId);
    if (r == nullptr || std::abs (r->bpm - plan.toBpm) > 1e-9) return 0;
    for (auto& it : plan.items)
        if (it.layer >= r->numLayers() || r->takes[(size_t) it.layer] != it.takeId) return 0;
    int changed = 0;
    for (auto& it : plan.items)
    {
        auto& slot = r->takes[(size_t) it.layer];
        if (it.result.audio == nullptr)
        {   // the original again
            if (std::abs (it.ratio - 1.0) >= 1e-6) continue;
            if (slot != it.original) { slot = it.original; ++changed; }
            continue;
        }
        const auto id = newId();
        p.takes[id] = it.result;
        p.stretches[id] = { it.original, it.ratio };
        slot = id;
        ++changed;
    }
    return changed;
}
