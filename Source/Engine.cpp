// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Engine.h"
#include "PluginScanner.h"
#include "Diagnostics.h"
#include "VstFormat.h"
#include <optional>
#include "PowerThrottling.h"
#include "KitLibrary.h"
#include "Folders.h"

using Graph = juce::AudioProcessorGraph;

// ============================================================ snapshot
static std::shared_ptr<const juce::AudioBuffer<float>> resampleBuffer (const juce::AudioBuffer<float>& in, double fromSr, double sr, int channels)
{
    const double ratio = fromSr / sr;
    const int outLen = (int) std::floor (in.getNumSamples() / ratio);
    auto out = std::make_shared<juce::AudioBuffer<float>> (channels, juce::jmax (1, outLen));
    for (int ch = 0; ch < channels; ++ch)
    {
        juce::LagrangeInterpolator li;
        li.process (ratio, in.getReadPointer (juce::jmin (ch, in.getNumChannels() - 1)), out->getWritePointer (ch), outLen);
    }
    return out;
}

static std::shared_ptr<const juce::AudioBuffer<float>> resampleTake (const Take& t, double sr) { return resampleBuffer (*t.audio, t.sampleRate, sr, 2); }

std::shared_ptr<Snapshot> buildSnapshot (const Project& p, double sr, const std::vector<juce::String>& segs, int only, ResampleCache* cache,
                                         std::shared_ptr<SfzKitPlayer> player, bool drumPluginReady, std::shared_ptr<BassPlayer> bass,
                                         const LayerPluginMap* layerPlugins, int plugBlock)
{
    auto s = std::make_shared<Snapshot>();
    s->sr = sr; s->metronome = p.metronome;
    s->plugBlock = juce::jmax (16, plugBlock);
    if (only == -1) { s->songFx = p.songFx; s->songFxDrums = p.songFxDrums; s->songFxBass = p.songFxBass; }   // (stems are without the song's FX)
    s->roomLevel = p.drumRoom == "dry" || DrumRoom::find (p.drumRoom) == nullptr ? 0.0f : juce::jlimit (0.0f, 1.0f, p.drumRoomLevel);
    s->drumKit = Kits::get (p.drumKit);
    for (int g = 0; g < Lane::mixCount; ++g) s->kitGain[(size_t) g] = juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 12.0f, p.kitMix[(size_t) g]), -59.9f);
    if (p.drumKit == Kits::pluginKit)
    {
        s->drumPlugin = drumPluginReady;
        s->drumNotes = p.drumNotes;
        s->drumChannel = juce::jlimit (1, 16, p.drumMidiChannel);
        if (! drumPluginReady) s->drumKit = Kits::get (Kits::defaultKit());   // stand-in while it loads (or if it's missing)
    }
    if (KitLibrary::find (p.drumKit) != nullptr)
    {
        if (player != nullptr && player->isLoaded() && player->getKitId() == p.drumKit) s->sfzKit = player;
        else s->drumKit = Kits::get (Kits::defaultKit());       // stand-in until the kit is loaded (or if it isn't installed)
    }
    // only >= 0: a stem, by layer name (Project::layerNamesInSong), across the riffs that have it
    const auto onlyName = only >= 0 ? p.layerNamesInSong()[only] : juce::String();
    for (auto& r : p.riffs)
    {
        const int nt = r.numLayers();   // each riff has its own layers
        RiffSnap rs;
        rs.id = r.id; rs.key = r.id.hashCode64(); if (rs.key == 0) rs.key = 1; rs.bars = r.bars; rs.bpm = r.beatBpm(); rs.tempo = r.bpm; rs.beatsPerBar = r.beatsPerBar; rs.beatUnit = r.beatUnit; rs.groupStarts = r.groupStarts(); rs.clickGroups = r.clickGroups && r.beatUnit != 4; rs.drums = r.drums; rs.drums.beatUnit = r.beatUnit;
        rs.length = (int) std::llround (p.riffSeconds (r) * sr);
        rs.rack = r.rack;
        rs.rackPlan = AmpRackProcessor::planFor (r.rack); rs.rackAmpsOn = AmpRackProcessor::ampsOnFor (r.rack);
        rs.fx = r.fxOff || r.fxMute ? FxStrip() : r.fx;   // (switched off or muted: as if it had nothing on)
        rs.drumFx = r.drumFxOff ? FxStrip() : r.drumFx;
        rs.bassFx = r.bassFxOff ? FxStrip() : r.bassFx;
        static const std::vector<PluginSlotState> none;
        if (layerPlugins != nullptr)
            for (auto [from, to] : { std::pair { &r.drumPlugins, &rs.drumPlugins }, std::pair { &r.bassPlugins, &rs.bassPlugins },
                                     std::pair { r.fxOff || r.fxMute ? &none : &r.fxPlugins, &rs.fxPlugins } })   // (RIFF FX off or muted: without its plugins too)
                for (auto& ps : *from)
                    if (auto it = layerPlugins->find (ps.uid); it != layerPlugins->end() && it->second != nullptr)
                    {
                        to->push_back ({ it->second.get(), ps.bypassed });
                        s->plugKeep.push_back (it->second);
                    }
        rs.fxDrums = r.fxDrums; rs.fxBass = r.fxBass; rs.gain = r.gain;
        rs.layerFx.resize ((size_t) nt);
        rs.env.resize ((size_t) nt);
        rs.fades.assign ((size_t) nt, {});
        for (int i = 0; i < nt; ++i)
        {   // 2.4.6: FADES (and the declick ramp every take gets at the riff's edges)
            const auto declick = (juce::int64) std::llround (RiffSnap::declickSeconds * sr);
            const double perBeat = sr * 60.0 / r.beatBpm();
            const auto* mx = i < (int) r.mix.size() ? &r.mix[(size_t) i] : nullptr;
            rs.fades[(size_t) i] = { juce::jmax (declick, mx != nullptr ? (juce::int64) std::llround (mx->fadeIn * perBeat) : 0),
                                     juce::jmax (declick, mx != nullptr ? (juce::int64) std::llround (mx->fadeOut * perBeat) : 0),
                                     mx != nullptr ? mx->fadeShape : 0 };
        }
        for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
            for (auto& pt : r.mix[(size_t) i].env.points)
                rs.env[(size_t) i].push_back ({ pt.beat * sr * 60.0 / r.beatBpm(), pt.gain });
        {   // 2.4.6: filter envelopes
            auto snapOf = [&] (const FilterEnv& f)
            {
                FilterSnap fs; fs.type = f.type; fs.resonance = f.resonance;
                for (auto& pt : f.env.points) fs.points.push_back ({ pt.beat * sr * 60.0 / r.beatBpm(), pt.gain });
                return fs;
            };
            rs.filters.assign ((size_t) nt, {});
            for (int i = 0; i < nt && i < (int) r.mix.size(); ++i) rs.filters[(size_t) i] = snapOf (r.mix[(size_t) i].filter);
            rs.riffFilter = snapOf (r.riffFilter);
            rs.balance.assign ((size_t) nt, {});   // 2.4.6: balance stages
            for (int i = 0; i < nt && i < (int) r.mix.size(); ++i) rs.balance[(size_t) i] = BalanceSnap::make (r.mix[(size_t) i].balance, sr);
            rs.drumBalance = BalanceSnap::make (r.drumBalance, sr);
            rs.bassBalance = BalanceSnap::make (r.bassBalance, sr);
            rs.masterFilter = snapOf (r.masterFilter);
        }
        for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
            if (r.mix[(size_t) i].fx.active() && ! r.mix[(size_t) i].fxOff) { rs.layerFx[(size_t) i] = r.mix[(size_t) i].fx; s->fxLayers = juce::jmax (s->fxLayers, i + 1); }
        // each layer's own plugins, the ones that are loaded (the rest join it once they are)
        rs.layerPlugins.resize ((size_t) nt);
        if (layerPlugins != nullptr)
            for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
                for (auto& ps : r.mix[(size_t) i].plugins)
                    if (auto it = layerPlugins->find (ps.uid); it != layerPlugins->end() && it->second != nullptr)
                    {
                        rs.layerPlugins[(size_t) i].push_back ({ it->second.get(), ps.bypassed });
                        s->plugKeep.push_back (it->second);
                    }
        {   // could its lanes play at the same time? (plugins on two layers or more, or on the drums and the bass)
            int lanes = 0;
            for (size_t i = 0; i < rs.layerPlugins.size(); ++i)
                if (! rs.layerPlugins[i].empty()) { ++lanes; s->plugLayers = juce::jmax (s->plugLayers, (int) i + 1); }
            if (lanes >= 2 || (! rs.drumPlugins.empty() && ! rs.bassPlugins.empty())) s->parallel = true;
        }
        // this riff's mix: solo only counts within the riff
        const bool anySolo = r.anySolo();   // (a drummer or bassist that's off doesn't count)
        rs.gainL.assign ((size_t) nt, 0.0f); rs.gainR.assign ((size_t) nt, 0.0f);
        rs.faderL.assign ((size_t) nt, 1.0f); rs.faderR.assign ((size_t) nt, 1.0f);
        for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
        {
            const auto& m = r.mix[(size_t) i];
            float g = (m.mute || (anySolo && ! m.solo)) ? 0.0f : m.volume;
            if (only >= 0) g = (r.names[(size_t) i] == onlyName) ? m.volume : 0.0f;   // a stem: every layer with that name
            if (only == -2 || only == -3) g = 0.0f;
            rs.gainL[(size_t) i] = g * juce::jmin (1.0f, 1.0f - m.pan);
            rs.gainR[(size_t) i] = g * juce::jmin (1.0f, 1.0f + m.pan);
            rs.faderL[(size_t) i] = m.volume * juce::jmin (1.0f, 1.0f - m.pan);
            rs.faderR[(size_t) i] = m.volume * juce::jmin (1.0f, 1.0f + m.pan);
        }
        rs.drumGain = only == -1 ? ((r.drumMute || (anySolo && ! r.drumSolo)) ? 0.0f : r.drumVolume)
                    : only == -2 ? r.drumVolume : 0.0f;
        rs.bass = r.bass;
        rs.bassGain = ! r.bass.enabled ? 0.0f
                    : only == -1 ? ((r.bassMute || (anySolo && ! r.bassSolo)) ? 0.0f : r.bassVolume)
                    : only == -3 ? r.bassVolume : 0.0f;
        rs.takes.resize ((size_t) nt);
        rs.dries.resize ((size_t) nt);
        for (int i = 0; i < nt && i < (int) r.takes.size(); ++i)
        {
            const auto& id = r.takes[(size_t) i];
            if (id.isEmpty()) continue;
            auto it = p.takes.find (id);
            if (it == p.takes.end() || ! it->second.audio) continue;
            if (const auto& dry = it->second.dry; dry != nullptr)
            {   // the dry guitar, for re-amping (HEAR IT)
                if (std::abs (it->second.sampleRate - sr) < 0.5) rs.dries[(size_t) i] = dry;
                else
                {
                    const auto key = id + "#dry";
                    auto c = cache != nullptr ? cache->find (key) : ResampleCache::iterator();
                    if (cache != nullptr && c != cache->end() && std::abs (c->second.first - sr) < 0.5) rs.dries[(size_t) i] = c->second.second;
                    else
                    {
                        auto res = resampleBuffer (*dry, it->second.sampleRate, sr, 1);
                        if (cache) (*cache)[key] = { sr, res };
                        rs.dries[(size_t) i] = res;
                    }
                }
            }
            if (std::abs (it->second.sampleRate - sr) < 0.5) { rs.takes[(size_t) i] = it->second.audio; continue; }
            if (cache)
            {
                auto c = cache->find (id);
                if (c != cache->end() && std::abs (c->second.first - sr) < 0.5) { rs.takes[(size_t) i] = c->second.second; continue; }
            }
            auto res = resampleTake (it->second, sr);
            if (cache) (*cache)[id] = { sr, res };
            rs.takes[(size_t) i] = res;
        }
        s->riffs.push_back (std::move (rs));
    }
    const bool own = segs == p.songSegments();
    const auto plainSegs = own ? p.songPlainSegments() : std::vector<bool>();   // 2.4.6 (a list of its own: none)
    const auto endSegs = own ? p.songBlockEnds() : std::vector<bool>();
    for (size_t k = 0; k < segs.size(); ++k)
        if (int idx = s->indexOf (segs[k]); idx >= 0)
        {
            s->song.push_back (idx);
            s->songPlain.push_back (k < plainSegs.size() && plainSegs[k]);
            s->songEnds.push_back (k < endSegs.size() && endSegs[k]);
        }
    for (int idx : s->song)
    {   // 2.4.6: three riffs can ring on at once (and a fourth fade out), each with all its FX
        const auto& rs = s->riffs[(size_t) idx];
        int on = (int) rs.fx.active() + (int) rs.drumFx.active() + (int) rs.bassFx.active();
        for (size_t i = 0; i < rs.layerFx.size(); ++i) on += rs.takes[i] != nullptr && rs.layerFx[i].active();
        s->ringFx = juce::jmax (s->ringFx, 4 * on);
    }
    if (bass != nullptr && bass->isLoaded()) s->bass = bass;
    return s;
}

// ============================================================ renderer
void SongRenderer::allNotesOff() { pendingAllOff = true; }

void SongRenderer::addHit (const Snapshot& s, int lane, float vel, float barPos, int offset, int art)
{
    if (midiOut == nullptr) return;
    const auto& m = s.drumNotes;
    const int note = m.noteFor (lane, barPos, hits, art);
    ++hits;
    if (note < 0 || note > 127) return;
    if (m.hatCC >= 0 && Lane::family (lane) == Lane::chh)   // (the pedal and closed hat close it)
        midiOut->addEvent (juce::MidiMessage::controllerEvent (s.drumChannel, m.hatCC, m.hatClosedValue), partBase + chunkBase + offset);
    if (m.hatCC >= 0 && lane == Lane::ohh)
    {
        const float shut = art == Art::half ? 0.5f : art == Art::crack ? 0.8f : 0.0f;
        midiOut->addEvent (juce::MidiMessage::controllerEvent (s.drumChannel, m.hatCC,
                           juce::roundToInt ((float) m.hatOpenValue + ((float) m.hatClosedValue - (float) m.hatOpenValue) * shut)), partBase + chunkBase + offset);
    }
    lastPluginNote[(size_t) lane] = note + 1;
    // a little human variation, like the built-in kits
    const int velocity = juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f) + rng.nextInt (11) - 5);
    const int at = chunkBase + offset;
    midiOut->addEvent (juce::MidiMessage::noteOn (s.drumChannel, note, (juce::uint8) velocity), partBase + at);
    notesSent.fetch_add (1);
    if (numNoteOffs < (int) noteOffs.size())
        noteOffs[(size_t) numNoteOffs++] = { clock + at + (juce::int64) (s.sr * 0.12), note, s.drumChannel };
}

void SongRenderer::chokeHit (const Snapshot& s, int lane, int offset)
{
    if (midiOut == nullptr || lane < 0 || lane >= Lane::count || lastPluginNote[(size_t) lane] <= 0) return;
    midiOut->addEvent (juce::MidiMessage::aftertouchChange (s.drumChannel, lastPluginNote[(size_t) lane] - 1, 127), partBase + chunkBase + offset);
}

void SongRenderer::render (const Snapshot& s, Transport& t, float* L, float* R, int n, int muteTrack, bool clicks)
{
    const juce::ScopedNoDenormals nd;   // (echoes dying away to nothing are slow without it, in a mixdown too)
    if (pendingAllOff && midiOut != nullptr)
    {
        pendingAllOff = false;
        for (int ch = 1; ch <= 16; ++ch) midiOut->addEvent (juce::MidiMessage::allNotesOff (ch), 0);
        numNoteOffs = 0;
    }
    // In parts that end where a riff does (2.4.6): each riff's FX and levels are on exactly its own part
    const float* const wasLiveL = liveL; const float* const wasLiveR = liveR;
    float* const wasDryOut = dryOut;
    const auto wasAlsoL = alsoL, wasAlsoR = alsoR;
    const int most = busL.size() >= (size_t) busSize && layL.size() >= (size_t) busSize ? busSize : juce::jmax (1, n);
    for (int done = 0; done < n;)
    {
        const int part = nextPart (s, t, juce::jmin (most, n - done));
        partBase = done;
        if (wasLiveL != nullptr) { liveL = wasLiveL + done; liveR = wasLiveR + done; }
        for (size_t k = 0; k < alsoL.size(); ++k) if (wasAlsoL[k] != nullptr) { alsoL[k] = wasAlsoL[k] + done; alsoR[k] = wasAlsoR[k] + done; }
        if (wasDryOut != nullptr) dryOut = wasDryOut + done;
        renderPart (s, t, L + done, R + done, part, muteTrack, clicks);
        done += part;
    }
    partBase = 0;
    for (auto& sp : spares) if (auto* p = sp.load(); p != nullptr && ! p->isClear()) { p->clearSome(); break; }
    liveL = wasLiveL; liveR = wasLiveR; dryOut = wasDryOut;
    alsoL = wasAlsoL; alsoR = wasAlsoR;
}

void SongRenderer::enterRiff (const Snapshot& s, Transport& t)
{
    int idx = -1;
    if (t.mode == PlayMode::song) { if (t.segIndex < (int) s.song.size()) idx = s.song[(size_t) t.segIndex]; }
    else if (t.mode == PlayMode::recordOnce) { if (t.segIndex == 0) idx = t.loopRiff; }
    else idx = t.loopRiff;
    if (idx < 0 || idx >= (int) s.riffs.size() || s.riffs[(size_t) idx].length <= 0) { t.ended = true; return; }
    t.curRiff = idx; t.pos = 0;
    if (t.mode == PlayMode::loop && t.loopTo > t.loopFrom && t.startAt <= 0) t.startAt = t.loopFrom;   // 2.4.6: LOOP (the selection)
    if (t.startAt > 0) { t.pos = juce::jmin (t.startAt, (juce::int64) juce::jmax (0, s.riffs[(size_t) idx].length - 1)); t.startAt = 0; }
}

int SongRenderer::nextPart (const Snapshot& s, Transport& t, int most)
{
    if (t.preroll > 0) return (int) std::min<juce::int64> (most, t.preroll);
    for (;;)
    {
        if (t.ended) return most;
        if (t.curRiff < 0) { enterRiff (s, t); continue; }
        const auto& r = s.riffs[(size_t) t.curRiff];
        const bool ranged = t.mode == PlayMode::loop && t.loopTo > t.loopFrom && t.loopTo < r.length;
        if (ranged && t.pos >= t.loopTo) { t.prevRiff = t.curRiff; t.curRiff = -1; t.pos = 0; continue; }   // (round to its start)
        return (int) std::min<juce::int64> (most, juce::jmax ((juce::int64) 1, (ranged ? t.loopTo : r.length) - t.pos));
    }
}

// ---- 2.4.6: riffs that ring on
// One stage (a layer's FX, RIFF FX...) at a change of riffs. leaving: its settings in the riff that's over, if it rings on
// from here; in: the same stage of the coming riff, if that's still ringing from last time (it goes on with that); next: the
// coming riff's settings (the same as leaving's: its sweeps go on).
void SongRenderer::handOver (FxProcessor*& live, const FxStrip* leaving, RingStage& out, RingStage* in, const FxStrip* next)
{
    auto* const now = live;
    if (leaving != nullptr && now != nullptr)
    {
        if (in != nullptr && in->fx != nullptr) { live = in->fx; out = { now, in->home }; *in = {}; return; }
        int home = -1;
        if (auto* sp = takeSpare (home))
        {
            if (next != nullptr && *next == *leaving) sp->follow (*next, *now); else sp->idle();
            live = sp;
            out = { now, home };
            return;
        }
        now->idle();   // (none to spare: it stops here)
    }
    else if (in != nullptr && in->fx != nullptr && now != nullptr)
    {
        now->idle();
        spares[(size_t) in->home].store (now);
        live = in->fx;
        *in = {};
    }
    else if (now != nullptr && next != nullptr && next->active() && ! now->isClear())
    {   // it starts here: with one that's clear already, if there is one
        int home = -1;
        if (auto* sp = takeSpare (home, true)) { now->idle(); spares[(size_t) home].store (now); sp->idle(); live = sp; }
    }
}

FxProcessor* SongRenderer::takeSpare (int& home, bool onlyClear)
{
    for (int pass = 0; pass < (onlyClear ? 1 : 2); ++pass)   // (a clear one if possible)
        for (size_t k = 0; k < spares.size(); ++k)
            if (auto* p = spares[k].load(); p != nullptr && (pass == 1 || p->isClear())) { spares[k].store (nullptr); home = (int) k; return p; }
    return nullptr;
}

void SongRenderer::dropRing (Ring& g)
{
    auto back = [this] (RingStage& st) { if (st.fx != nullptr) { st.fx->idle(); spares[(size_t) st.home].store (st.fx); } st = {}; };
    for (int i = 0; i < g.numLayers; ++i) back (g.layers[(size_t) i].stage);
    back (g.riffFx); back (g.drumFx); back (g.bassFx);
    g.numLayers = 0;
    g.on = false;
}

void SongRenderer::moveTo (const Snapshot& s, int riff)
{
    const juce::int64 key = riff >= 0 ? s.riffs[(size_t) riff].key : 0;
    if (soundingKey == key) return;
    const int was = soundingKey != 0 ? findRiff (s, soundingKey) : -1;
    soundingKey = key;
    const RiffSnap* a = was >= 0 ? &s.riffs[(size_t) was] : nullptr;
    const RiffSnap* b = riff >= 0 ? &s.riffs[(size_t) riff] : nullptr;
    Ring* coming = nullptr;   // the coming riff, still ringing from last time
    for (auto& g : rings) if (g.on && b != nullptr && g.key == key) coming = &g;
    for (;;)
    {   // at most two others: the oldest makes room, with a quick fade
        Ring* oldest = nullptr; int others = 0;
        for (auto& g : rings) if (g.on && &g != coming && g.cutAt < 0) { ++others; if (oldest == nullptr || g.age > oldest->age) oldest = &g; }
        if (others <= 2) break;
        oldest->cutAt = oldest->age;
    }
    Ring* out = nullptr;
    if (std::all_of (rings.begin(), rings.end(), [] (const Ring& g) { return g.on; }))
    {   // (changes in quick succession: the one that has faded most goes)
        Ring* most = nullptr;
        for (auto& g : rings) if (&g != coming && g.cutAt >= 0 && (most == nullptr || g.age - g.cutAt > most->age - most->cutAt)) most = &g;
        if (most != nullptr) dropRing (*most);
    }
    for (auto& g : rings) if (! g.on) { out = &g; break; }
    jassert (out != nullptr);
    if (out == nullptr) return;
    out->key = a != nullptr ? a->key : 0;
    out->age = out->quiet = out->faint = 0; out->numLayers = 0;
    out->limit = (juce::int64) (maxRingInSong * renderSr);
    out->cutAt = -1; out->liveLayer = -1; out->liveAlso = { -1, -1 };
    out->quarter = songClock.end; out->seconds = songClock.endSeconds;
    out->riffPlugs = out->drumPlugs = out->bassPlugs = true;
    out->riffFx = out->drumFx = out->bassFx = {};
    bool echoes = false;   // (an echo can come after two seconds of silence)
    const int comingLayers = coming != nullptr ? coming->numLayers : 0;
    for (int i = 0; i < kMaxLayers; ++i)
    {
        RingLayer* in = nullptr;
        for (int k = 0; k < comingLayers; ++k) if (coming->layers[(size_t) k].layer == i) in = &coming->layers[(size_t) k];
        const auto u = (size_t) i;
        const bool played = a != nullptr && u < a->takes.size() && u < a->gainL.size() && a->takes[u] != nullptr && (a->gainL[u] != 0 || a->gainR[u] != 0);
        const bool fxOn = played && u < a->layerFx.size() && a->layerFx[u].active() && layerFx[u].load() != nullptr;
        const bool plugs = played && u < a->layerPlugins.size() && anyPlaying (a->layerPlugins[u]);
        const bool starts = b != nullptr && u < b->layerFx.size() && b->layerFx[u].active() && layerFx[u].load() != nullptr;
        if (! fxOn && ! plugs && in == nullptr && ! starts) continue;
        RingLayer x;
        x.layer = i; x.filter = layerFilter[u];
        const FxStrip* next = b != nullptr && u < b->layerFx.size() ? &b->layerFx[u] : nullptr;
        FxProcessor* now = layerFx[u].load();
        handOver (now, fxOn ? &a->layerFx[u] : nullptr, x.stage, in != nullptr ? &in->stage : nullptr, next);
        layerFx[u].store (now);
        if (in != nullptr) layerFilter[u] = in->filter; else if (fxOn || plugs) layerFilter[u].reset();
        if (plugs || x.stage.fx != nullptr) { out->layers[(size_t) out->numLayers++] = x; echoes = echoes || plugs || a->layerFx[u].delay.on; }
    }
    auto stage = [&] (FxProcessor*& live, FxStrip RiffSnap::* strip, RingStage Ring::* st)
    {
        const FxStrip* leaving = a != nullptr && (a->*strip).active() ? &(a->*strip) : nullptr;
        if (leaving != nullptr) echoes = echoes || leaving->delay.on;
        handOver (live, leaving, out->*st, coming != nullptr ? &(coming->*st) : nullptr, b != nullptr ? &(b->*strip) : nullptr);
    };
    stage (riffFx, &RiffSnap::fx, &Ring::riffFx);
    stage (drumFx, &RiffSnap::drumFx, &Ring::drumFx);
    stage (bassFx, &RiffSnap::bassFx, &Ring::bassFx);
    out->riffFilter = riffFilter;
    if (coming != nullptr) riffFilter = coming->riffFilter; else riffFilter.reset();
    if (coming != nullptr) dropRing (*coming);   // (its stages play again now)
    if (a != nullptr)
    {
        out->drums = ! drumsOff (*a); out->bass = ! bassOff (*a);
        echoes = echoes || anyPlaying (a->fxPlugins) || anyPlaying (a->drumPlugins) || anyPlaying (a->bassPlugins);
        out->hold = (juce::int64) ((echoes ? 2.2 : 0.3) * renderSr);
        out->least = s.drumPlugin && out->drums ? (juce::int64) (4.0 * renderSr) : 0;   // (a drum plugin's cymbals aren't heard here)
        out->on = true;
    }
    if (b == nullptr)
    {   // the end of the song: what still rings gets a while longer, and fades out if it would go on
        for (auto& g : rings) if (g.on) g.limit = juce::jmin (g.limit, g.age + (juce::int64) (maxRing * renderSr));
        return;
    }
    // a plugin that the coming riff plays too can't ring for the last one as well
    auto playsToo = [b] (const std::vector<RiffSnap::LayerPlug>& list)
    {
        for (auto& x : list)
        {
            auto in = [&x] (const std::vector<RiffSnap::LayerPlug>& v) { for (auto& y : v) if (y.p == x.p) return true; return false; };
            if (in (b->fxPlugins) || in (b->drumPlugins) || in (b->bassPlugins)) return true;
            for (auto& v : b->layerPlugins) if (in (v)) return true;
        }
        return false;
    };
    for (auto& g : rings)
    {
        const int at = g.on ? findRiff (s, g.key) : -1;
        if (at < 0) continue;
        const auto& r = s.riffs[(size_t) at];
        for (int i = 0; i < g.numLayers; ++i)
            if (auto& x = g.layers[(size_t) i]; (size_t) x.layer < r.layerPlugins.size() && playsToo (r.layerPlugins[(size_t) x.layer])) x.plugs = false;
        if (playsToo (r.fxPlugins)) g.riffPlugs = false;
        if (playsToo (r.drumPlugins)) g.drumPlugs = false;
        if (playsToo (r.bassPlugins)) g.bassPlugs = false;
    }
}

// A riff that's over, for n more samples, into sumL/R (through MASTER FX) and postL/R (past them). withDrums, withBass:
// what's on the drums' and the bass's bus is its own.
void SongRenderer::playRing (const Snapshot& s, Ring& g, const RiffSnap& r, bool withDrums, bool withBass, bool plugsOpen, int n)
{
    using Vec = juce::FloatVectorOperations;
    const juce::int64 pos = (juce::int64) r.length + g.age;
    Vec::clear (ringL.data(), n); Vec::clear (ringR.data(), n);
    // its layers
    auto layer = [&] (RingLayer& x, float* L, float* R, PlugScratch& sc)
    {
        const auto i = (size_t) x.layer;
        Vec::clear (L, n); Vec::clear (R, n);
        laneFx (x.stage.fx, i < r.layerFx.size() ? &r.layerFx[i] : nullptr,
                plugsOpen && x.plugs && ! g.isLive (x.layer) && i < r.layerPlugins.size() ? &r.layerPlugins[i] : nullptr, L, R, n, timeIn (g, r), s.plugBlock, sc);
        if (i < r.filters.size() && r.filters[i].active()) x.filter.process (r.filters[i], pos, renderSr, L, R, n);
    };
    auto mixIn = [&] (const RingLayer& x, const float* L, const float* R)
    {
        const auto i = (size_t) x.layer;
        if (i >= r.gainL.size()) return;   // (the layer has been deleted meanwhile)
        Vec::addWithMultiply (ringL.data(), L, r.gainL[i], n);
        Vec::addWithMultiply (ringR.data(), R, r.gainR[i], n);
    };
    int withPlugins = 0; bool room4all = true;
    for (int k = 0; k < g.numLayers; ++k)
    {
        auto& x = g.layers[(size_t) k];
        withPlugins += x.plugs && ! g.isLive (x.layer) && (size_t) x.layer < r.layerPlugins.size() && anyPlaying (r.layerPlugins[(size_t) x.layer]);
        room4all = room4all && laneBuf[(size_t) k].load() != nullptr;
    }
    if (auto* pool = workers.load(); pool != nullptr && plugsOpen && room4all && g.numLayers >= 2 && withPlugins >= parallelFrom)
    {   // (at the same time, like the layers that play: their buffers are free again by now)
        auto job = [&] (int index, int thread) { auto* b = laneBuf[(size_t) index].load(); layer (g.layers[(size_t) index], b, b + busSize, *scratch[(size_t) thread]); };
        pool->run (g.numLayers, job);
        for (int k = 0; k < g.numLayers; ++k) { const auto* b = laneBuf[(size_t) k].load(); mixIn (g.layers[(size_t) k], b, b + busSize); }
    }
    else
        for (int k = 0; k < g.numLayers; ++k)
        {
            layer (g.layers[(size_t) k], tmpL.data(), tmpR.data(), *scratch[0]);
            mixIn (g.layers[(size_t) k], tmpL.data(), tmpR.data());
        }
    // the fade, for one that would ring for ever
    const double fadeLen = 4.0 * renderSr, fadeFrom = (double) g.limit - fadeLen, cutLen = 0.3 * renderSr;
    auto level = [&] (juce::int64 at)
    {
        const double end = juce::jlimit (0.0, 1.0, 1.0 - ((double) at - fadeFrom) / fadeLen);
        return (float) (g.cutAt < 0 ? end : end * juce::jlimit (0.0, 1.0, 1.0 - (double) (at - g.cutAt) / cutLen));
    };
    const float g0 = level (g.age), g1 = level (g.age + n);
    float peak = 0.0f;
    auto send = [&] (float* L, float* R, std::vector<float>& toL, std::vector<float>& toR)
    {
        if (g0 < 1.0f || g1 < 1.0f)
            for (int i = 0; i < n; ++i) { const float k = g0 + (g1 - g0) * (float) i / (float) n; L[i] *= k; R[i] *= k; }
        for (auto* x : { L, R }) { const auto m = Vec::findMinAndMax (x, n); peak = juce::jmax (peak, -m.getStart(), m.getEnd()); }
        Vec::add (toL.data(), L, n); Vec::add (toR.data(), R, n);
    };
    // its drums and bass: their own FX, then RIFF FX if they go through them
    const bool riffPlugs = plugsOpen && g.riffPlugs && anyPlaying (r.fxPlugins);
    const bool riffFxOn = g.riffFx.fx != nullptr && r.fx.active(), filterOn = r.riffFilter.active();
    const bool riffStage = riffFxOn || riffPlugs || filterOn;
    const bool masterOn = s.songFx.active() && songFx != nullptr;
    auto lane = [&] (bool with, std::vector<float>& bL, std::vector<float>& bR, RingStage& st, const FxStrip& strip, bool plugsOk,
                     const std::vector<RiffSnap::LayerPlug>& plugins, bool throughRiff, bool throughMaster)
    {
        const bool plugs = plugsOpen && plugsOk && anyPlaying (plugins);
        if (! with && st.fx == nullptr && ! plugs) return;
        if (with) { Vec::copy (tmpL.data(), bL.data(), n); Vec::copy (tmpR.data(), bR.data(), n); }
        else { Vec::clear (tmpL.data(), n); Vec::clear (tmpR.data(), n); }
        laneFx (st.fx, &strip, plugs ? &plugins : nullptr, tmpL.data(), tmpR.data(), n, timeIn (g, r), s.plugBlock, *scratch[0]);
        if (riffStage && throughRiff) { Vec::add (ringL.data(), tmpL.data(), n); Vec::add (ringR.data(), tmpR.data(), n); return; }
        Vec::multiply (tmpL.data(), r.gain, n); Vec::multiply (tmpR.data(), r.gain, n);
        const bool past = masterOn && ! throughMaster;
        send (tmpL.data(), tmpR.data(), past ? postL : sumL, past ? postR : sumR);
    };
    lane (withDrums, busL, busR, g.drumFx, r.drumFx, g.drumPlugs, r.drumPlugins, r.fxDrums, s.songFxDrums);
    lane (withBass, basL, basR, g.bassFx, r.bassFx, g.bassPlugs, r.bassPlugins, r.fxBass, s.songFxBass);
    laneFx (g.riffFx.fx, &r.fx, riffPlugs ? &r.fxPlugins : nullptr, ringL.data(), ringR.data(), n, timeIn (g, r), s.plugBlock, *scratch[0]);
    Vec::multiply (ringL.data(), r.gain, n); Vec::multiply (ringR.data(), r.gain, n);
    if (filterOn) g.riffFilter.process (r.riffFilter, pos, renderSr, ringL.data(), ringR.data(), n);
    send (ringL.data(), ringR.data(), sumL, sumR);
    g.age += n;
    g.quiet = peak < 1.0e-4f ? g.quiet + n : 0;   // (-80 dB)
    // (an amp's hiss doesn't die away: once a long tail is that faint, it fades out)
    g.faint = peak < 1.0e-3f ? g.faint + n : 0;   // (-60 dB)
    if (g.faint >= g.hold && (double) g.age >= maxRing * renderSr) g.limit = juce::jmin (g.limit, g.age + (juce::int64) fadeLen);
    if ((g.quiet >= g.hold && g.age >= g.least) || g.age >= g.limit || (g.cutAt >= 0 && (double) (g.age - g.cutAt) >= cutLen)) dropRing (g);
}

void SongRenderer::renderPart (const Snapshot& s, Transport& t, float* L, float* R, int n, int muteTrack, bool clicks)
{
    // the layers, the drums (through the room) and the bass on buses of their own, for the FX; the
    // metronome straight out. (A block too big for the buses plays straight out, without FX.)
    useBus = n <= busSize && (int) busL.size() >= n && (int) layL.size() >= n;
    outL = L; outR = R;
    blockRiff = -1; blockPos = 0;
    if (! useBus)
    {
        blockL = L; blockR = R;
        renderBlock (s, t, L, R, n, muteTrack, clicks);
        if (blockRiff >= 0 && blockRiff < (int) s.riffs.size() && s.riffs[(size_t) blockRiff].gain != 1.0f)
        {   // (no buses for a block this big: RIFF GAIN on all of it)
            juce::FloatVectorOperations::multiply (L, s.riffs[(size_t) blockRiff].gain, n);
            juce::FloatVectorOperations::multiply (R, s.riffs[(size_t) blockRiff].gain, n);
        }
        lastRiffGain = blockRiff >= 0 && blockRiff < (int) s.riffs.size() ? s.riffs[(size_t) blockRiff].gain : 1.0f;
        idle (n);
        return;
    }
    // a new riff, or the end of the song: the last riff rings on
    if (t.preroll <= 0) moveTo (s, t.ended ? -1 : t.curRiff);
    if (t.ended) songClock.on = false;   // (what rings on has the time it ended: moveTo)
    drumsTo = bassTo = -1; bassLevel = -1.0f;
    const RiffSnap* cur = t.preroll <= 0 && ! t.ended && t.curRiff >= 0 ? &s.riffs[(size_t) t.curRiff] : nullptr;
    if (cur != nullptr) drumLevel = cur->drumGain;
    if (cur != nullptr || t.ended)
        for (int k = 0; k < (int) rings.size(); ++k)
        {   // the last notes of a drummer or bassist who doesn't play in this riff: the newest ring's they're from
            const auto& g = rings[(size_t) k];
            const int at = g.on ? findRiff (s, g.key) : -1;
            if (at < 0) continue;
            const auto& r = s.riffs[(size_t) at];
            if (g.drums && (cur == nullptr || drumsOff (*cur)) && (drumsTo < 0 || g.age < rings[(size_t) drumsTo].age)) { drumsTo = k; drumLevel = r.drumGain; }
            if (g.bass && (cur == nullptr || bassOff (*cur)) && (bassTo < 0 || g.age < rings[(size_t) bassTo].age)) { bassTo = k; bassLevel = r.bassGain; }
        }
    blockL = layL.data(); blockR = layR.data();
    for (auto* v : { &busL, &busR, &layL, &layR, &basL, &basR }) std::fill (v->begin(), v->begin() + n, 0.0f);
    startLive (s);
    renderBlock (s, t, layL.data(), layR.data(), n, muteTrack, clicks);
    liveUpTo (s, n);   // (what the layer's own take didn't bring along)
    room.process (busL.data(), busR.data(), n, s.roomLevel);
    auto addInto = [n] (std::vector<float>& to, const std::vector<float>& from) { juce::FloatVectorOperations::add (to.data(), from.data(), n); };
    const RiffSnap* fr = blockRiff >= 0 && blockRiff < (int) s.riffs.size() ? &s.riffs[(size_t) blockRiff] : nullptr;
    const double bpm = fr != nullptr ? fr->tempo : 120.0;   // (FX sync to quarter notes)
    // the drums' and the bass's own FX and plugins (this block's riff's), on their buses: at the same time when
    // both have plugins and there are threads for it (LaneWorkers.h)
    const PlugGate gate (plugLock);   // (a mixdown has the plugins: the lanes play without them for a moment)
    const auto* drumPlugs = fr != nullptr && gate.open ? &fr->drumPlugins : nullptr;
    const auto* bassPlugs = fr != nullptr && gate.open ? &fr->bassPlugins : nullptr;
    auto balanceLane = [&] (BalanceProc& b, const BalanceSnap* snap, float* L, float* R)
    {   // 2.4.6: the balance stage, before the lane's own FX
        if (snap != nullptr && snap->on) b.process (*snap, L, R, n);
        else if (b.on) b.reset();
    };
    auto ringRiff = [&] (int k) -> const RiffSnap* { const int at = k >= 0 && rings[(size_t) k].on ? findRiff (s, rings[(size_t) k].key) : -1; return at >= 0 ? &s.riffs[(size_t) at] : nullptr; };
    const RiffSnap* drumsOf = drumsTo >= 0 ? ringRiff (drumsTo) : fr;
    const RiffSnap* bassOf = bassTo >= 0 ? ringRiff (bassTo) : fr;
    balanceLane (drumBalance, drumsOf != nullptr ? &drumsOf->drumBalance : nullptr, busL.data(), busR.data());
    balanceLane (bassBalance, bassOf != nullptr ? &bassOf->bassBalance : nullptr, basL.data(), basR.data());
    // 2.4.6: the riffs that ring on, on a bus of their own up to MASTER FX
    const bool rang = ringing();
    if (rang)
    {
        for (auto* v : { &sumL, &sumR, &postL, &postR }) std::fill (v->begin(), v->begin() + n, 0.0f);
        const int liveAt = liveL != nullptr ? s.live.load() : -1;
        for (int k = 0; k < (int) rings.size(); ++k)
        {
            auto& g = rings[(size_t) k];
            if (! g.on) continue;
            const auto* r = ringRiff (k);
            if (r == nullptr) { dropRing (g); continue; }   // (deleted meanwhile)
            // (you're playing through one of its layers' plugins: they ring on there. Looked up every block: once you've
            // chosen another layer or riff, they're the ring's again)
            g.liveLayer = liveAt >= 0 && &s.riffs[(size_t) juce::jmin (liveAt / kMaxLayers, (int) s.riffs.size() - 1)] == r ? liveAt % kMaxLayers : -1;
            for (size_t a = 0; a < alsoL.size(); ++a)
            {   // (2.4.6: the same for the other inputs that are heard through a layer)
                const int at = alsoL[a] != nullptr ? s.liveAlso[a].load() : -1;
                g.liveAlso[a] = at >= 0 && &s.riffs[(size_t) juce::jmin (at / kMaxLayers, (int) s.riffs.size() - 1)] == r ? at % kMaxLayers : -1;
            }
            playRing (s, g, *r, k == drumsTo, k == bassTo, gate.open, n);
        }
        if (drumsTo >= 0) { std::fill (busL.begin(), busL.begin() + n, 0.0f); std::fill (busR.begin(), busR.begin() + n, 0.0f); }
        if (bassTo >= 0) { std::fill (basL.begin(), basL.begin() + n, 0.0f); std::fill (basR.begin(), basR.begin() + n, 0.0f); }
    }
    auto drumLane = [&] (PlugScratch& sc) { laneFx (drumFx, fr != nullptr ? &fr->drumFx : nullptr, drumPlugs, busL.data(), busR.data(), n, timeIn (fr, 0), s.plugBlock, sc); };
    auto bassLane = [&] (PlugScratch& sc) { laneFx (bassFx, fr != nullptr ? &fr->bassFx : nullptr, bassPlugs, basL.data(), basR.data(), n, timeIn (fr, 0), s.plugBlock, sc); };
    if (auto* pool = workers.load(); pool != nullptr && drumPlugs != nullptr && anyPlaying (*drumPlugs) && anyPlaying (*bassPlugs))
    {
        auto job = [&] (int index, int thread) { if (index == 0) drumLane (*scratch[(size_t) thread]); else bassLane (*scratch[(size_t) thread]); };
        pool->run (2, job);
    }
    else { drumLane (*scratch[0]); bassLane (*scratch[0]); }
    // The drums and the bass join the layers' bus when an FX stage wants them; whatever no stage took
    // is added after the last one.
    bool drumsIn = false, bassIn = false;
    auto addDrums = [&] { if (! drumsIn) { addInto (layL, busL); addInto (layR, busR); drumsIn = true; } };
    auto addBass = [&] { if (! bassIn) { addInto (layL, basL); addInto (layR, basR); bassIn = true; } };
    const bool riffPlugs = fr != nullptr && gate.open && anyPlaying (fr->fxPlugins);
    if (fr != nullptr && (fr->fx.active() || riffPlugs) && riffFx != nullptr)
    {
        if (fr->fxDrums) addDrums();
        if (fr->fxBass) addBass();
        laneFx (riffFx, &fr->fx, riffPlugs ? &fr->fxPlugins : nullptr, layL.data(), layR.data(), n, timeIn (fr, 0), s.plugBlock, *scratch[0]);   // its FX, then its plugins
    }
    else if (riffFx != nullptr) riffFx->idle();
    const RiffSnap* const over = t.ended && t.prevRiff >= 0 && t.prevRiff < (int) s.riffs.size() ? &s.riffs[(size_t) t.prevRiff] : nullptr;   // (the song is over: its last riff)
    {   // RIFF GAIN, after the riff's FX: on what went through them, and on the drums and bass still to come.
        // It glides across the block when it changes (a new riff, or the knob), so there's no click.
        const float g = fr != nullptr ? fr->gain : over != nullptr ? over->gain : 1.0f;
        if (lastRiffGain < 0.0f) lastRiffGain = g;   // (the very first block: nothing to glide from)
        if (g != 1.0f || lastRiffGain != 1.0f)
        {
            auto ramp = [&] (std::vector<float>& v)
            {
                const float step = (g - lastRiffGain) / (float) n;
                for (int i = 0; i < n; ++i) v[(size_t) i] *= lastRiffGain + step * (float) (i + 1);
            };
            ramp (layL); ramp (layR);
            if (! drumsIn) { ramp (busL); ramp (busR); }
            if (! bassIn) { ramp (basL); ramp (basR); }
        }
        lastRiffGain = g;
    }
    if (fr != nullptr && fr->riffFilter.active())
    {   // 2.4.6: the RIFF FX filter envelope, on what the riff's FX have (and the drums and bass if they go through them)
        if (fr->fxDrums) addDrums();
        if (fr->fxBass) addBass();
        riffFilter.process (fr->riffFilter, blockPos, renderSr, layL.data(), layR.data(), n);
    }
    else if (riffFilter.on) riffFilter.reset();
    if (rang) { addInto (layL, sumL); addInto (layR, sumR); }
    if (s.songFx.active() && songFx != nullptr)
    {
        if (s.songFxDrums) addDrums();
        if (s.songFxBass) addBass();
        songFx->process (s.songFx, layL.data(), layR.data(), n, over != nullptr ? over->tempo : bpm);
    }
    else if (songFx != nullptr) songFx->idle();
    addDrums(); addBass();
    if (rang) { addInto (layL, postL); addInto (layR, postR); }
    if (over != nullptr && over->masterFilter.active())   // (held where it ended while the song rings out)
        masterFilter.process (over->masterFilter, over->length, renderSr, layL.data(), layR.data(), n);
    else if (fr != nullptr && fr->masterFilter.active()) masterFilter.process (fr->masterFilter, blockPos, renderSr, layL.data(), layR.data(), n);   // 2.4.6: the whole mix
    else if (masterFilter.on) masterFilter.reset();
    juce::FloatVectorOperations::add (L, layL.data(), n);
    juce::FloatVectorOperations::add (R, layR.data(), n);
    idle (n);
}

// ---- the live guitar through a layer's FX and plugins
bool SongRenderer::hasLiveChain (const Snapshot& s) { return hasLiveChain (s, s.live.load()); }

bool SongRenderer::hasLiveChain (const Snapshot& s, int at)
{
    if (at < 0 || at / kMaxLayers >= (int) s.riffs.size()) return false;
    const auto& r = s.riffs[(size_t) (at / kMaxLayers)];
    const auto i = (size_t) (at % kMaxLayers);
    return i < r.layerFx.size() && i < r.layerPlugins.size() && i < r.faderL.size() && (r.layerFx[i].active() || anyPlaying (r.layerPlugins[i]));
}

void SongRenderer::startLive (const Snapshot& s)
{
    livePos = 0;
    liveRiff = nullptr; liveLayer = -1;
    for (size_t k = 0; k < alsoLive.size(); ++k)
    {   // 2.4.6: the other inputs
        auto& v = alsoLive[k];
        v.pos = 0; v.riff = nullptr; v.layer = -1;
        const int also = s.liveAlso[k].load();
        if (alsoL[k] == nullptr || ! hasLiveChain (s, also)) continue;
        v.riff = &s.riffs[(size_t) (also / kMaxLayers)];
        v.layer = also % kMaxLayers;
    }
    const int at = s.live.load();
    if (liveL == nullptr || at < 0 || ! hasLiveChain (s)) return;
    liveRiff = &s.riffs[(size_t) juce::jmin (at / kMaxLayers, (int) s.riffs.size() - 1)];
    liveLayer = at % kMaxLayers;
}

void SongRenderer::liveUpTo (const Snapshot& s, int end)
{
    // (one input: yours, or since 2.4.6 one of the others that record along)
    auto one = [&] (const float* inL, const float* inR, const RiffSnap* riff, int layer, int& pos, FxProcessor* fx)
    {
        if (inL == nullptr || end <= pos) return;
        const int from = pos, n = end - from;
        pos = end;
        juce::FloatVectorOperations::copy (tmpL.data(), inL + from, n);
        juce::FloatVectorOperations::copy (tmpR.data(), inR + from, n);
        float gl = 1.0f, gr = 1.0f;
        if (riff != nullptr)
        {
            const auto i = (size_t) layer;
            const PlugGate gate (plugLock);   // (a mixdown has the plugins: without them for a moment)
            laneFx (fx, &riff->layerFx[i], gate.open ? &riff->layerPlugins[i] : nullptr,
                    tmpL.data(), tmpR.data(), n, timeIn (riff, from), s.plugBlock, *scratch[0]);
            gl = riff->faderL[i]; gr = riff->faderR[i];
        }
        juce::FloatVectorOperations::addWithMultiply (blockL + from, tmpL.data(), gl, n);
        juce::FloatVectorOperations::addWithMultiply (blockR + from, tmpR.data(), gr, n);
    };
    one (liveL, liveR, liveRiff, liveLayer, livePos, liveFx.get());
    for (size_t k = 0; k < alsoLive.size(); ++k) one (alsoL[k], alsoR[k], alsoLive[k].riff, alsoLive[k].layer, alsoLive[k].pos, alsoLive[k].fx.get());
}

void SongRenderer::renderLive (const Snapshot& s, float* L, float* R, int n)
{
    blockL = L; blockR = R;
    songClock.on = false;   // (nothing plays)
    startLive (s);
    for (int at = 0; at < n;) { at = juce::jmin (n, at + busSize); liveUpTo (s, at); }
}

void SongRenderer::renderDrums (float* L, float* R, int n, float gain)
{
    if (n <= 0) return;
    if (! useBus) { drums.render (L, R, n, gain, clickGain); return; }
    const auto off = L - blockL;
    drums.render (busL.data() + off, busR.data() + off, n, gain, clickGain, outL + off, outR + off);   // (the clicks straight out)
}

void SongRenderer::idle (int n)
{
    // note-offs that fall in this block
    for (int i = 0; i < numNoteOffs;)
    {
        if (noteOffs[(size_t) i].at < clock + n)
        {
            if (midiOut != nullptr)
                midiOut->addEvent (juce::MidiMessage::noteOff (noteOffs[(size_t) i].channel, noteOffs[(size_t) i].note), partBase + (int) std::max<juce::int64> (0, noteOffs[(size_t) i].at - clock));
            noteOffs[(size_t) i] = noteOffs[(size_t) --numNoteOffs];
        }
        else ++i;
    }
    clock += n;
}

void SongRenderer::renderBlock (const Snapshot& s, Transport& t, float* L, float* R, int n, int muteTrack, bool clicks)
{
    int done = 0;
    while (done < n)
    {
        if (t.preroll > 0)   // count-in: clicks only, in the tempo and metre of the riff being recorded
        {
            const auto& cr = s.riffs[(size_t) juce::jlimit (0, juce::jmax (0, (int) s.riffs.size() - 1), t.loopRiff)];
            const double beatDur = s.sr * 60.0 / cr.bpm;
            const int chunk = (int) std::min<juce::int64> (n - done, t.preroll);
            const juce::int64 el = t.prerollTotal - t.preroll;
            int cursor = 0;
            for (juce::int64 b = (juce::int64) std::floor (el / beatDur);; ++b)   // (floor: a beat rounded up onto this block's first sample is this block's)
            {
                const juce::int64 bt = std::llround (b * beatDur);
                if (bt >= el + chunk) break;
                if (bt < el) continue;
                const int off = (int) (bt - el);
                renderDrums (L + done + cursor, R + done + cursor, off - cursor, cr.drumGain);
                cursor = off;
                const int beat = (int) (b % cr.beatsPerBar);
                const bool group = beat < (int) cr.groupStarts.size() && cr.groupStarts[(size_t) beat];
                if (cr.clickGroups && ! group) continue;   // (a 6/8 counted in two)
                if (countOnSticks) drums.sticks (beat == 0); else drums.click (beat == 0 ? 2 : group && cr.beatUnit != 4 ? 1 : 0);
            }
            renderDrums (L + done + cursor, R + done + cursor, chunk - cursor, cr.drumGain);
            chunkBase = done;
            renderBass (s, nullptr, t, L + done, R + done, chunk);   // only rings out what was playing
            t.preroll -= chunk; done += chunk;
            continue;
        }
        if (t.ended)
        {   // let the last hits ring out
            const int last = t.prevRiff >= 0 && t.prevRiff < (int) s.riffs.size() ? t.prevRiff : juce::jlimit (0, juce::jmax (0, (int) s.riffs.size() - 1), t.loopRiff);
            if (! useBus && blockRiff < 0) blockRiff = s.riffs.empty() ? -1 : last;   // (with buses it rings on: moveTo)
            pluginGain = s.riffs.empty() ? 0.0f : s.riffs[(size_t) last].drumGain;
            renderDrums (L + done, R + done, n - done, pluginGain);
            chunkBase = done;
            renderBass (s, nullptr, t, L + done, R + done, n - done);
            return;
        }
        if (t.curRiff < 0) { enterRiff (s, t); if (t.curRiff < 0) continue; }
        const auto& r = s.riffs[(size_t) t.curRiff];
        const bool ranged = t.mode == PlayMode::loop && t.loopTo > t.loopFrom && t.loopTo < r.length;
        if (ranged && t.pos >= t.loopTo) { t.prevRiff = t.curRiff; t.curRiff = -1; t.pos = 0; continue; }   // (round to its start)
        const int chunk = (int) std::min<juce::int64> (n - done, (ranged ? t.loopTo : r.length) - t.pos);
        chunkBase = done;
        if (blockRiff < 0) { blockRiff = t.curRiff; blockPos = t.pos - done; }
        if (! useBus) drumLevel = r.drumGain;
        pluginGain = drumLevel;
        renderSegmentChunk (s, t, r, L + done, R + done, chunk, muteTrack, clicks);
        t.pos += chunk; done += chunk;
        if (t.pos >= r.length) { t.prevRiff = t.curRiff; t.curRiff = -1; ++t.segIndex; t.pos = 0; }
        else if (ranged && t.pos >= t.loopTo) { t.prevRiff = t.curRiff; t.curRiff = -1; t.pos = 0; }
    }
}

// 2.4.6: FILTER ENVELOPES
BalanceSnap BalanceSnap::make (const Balance& b, double sr)
{
    BalanceSnap s;
    if (! b.active() || ! (sr > 0)) return s;
    s.on = true;
    s.gain = juce::Decibels::decibelsToGain (b.trimDb);
    const double nyq = sr * 0.45;
    auto norm = [] (double b0, double b1, double b2, double a0, double a1, double a2)
    { return Biquad { (float) (b0 / a0), (float) (b1 / a0), (float) (b2 / a0), (float) (a1 / a0), (float) (a2 / a0) }; };
    if (b.lowCut > 0.0f)
    {   // RBJ high-pass, Butterworth Q
        const double w = juce::MathConstants<double>::twoPi * juce::jmin ((double) b.lowCut, nyq) / sr;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678);
        s.f[s.numFilters++] = norm ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
    }
    for (auto& d : b.dips)
        if (d.active() && d.freq < nyq)
        {   // RBJ peaking EQ
            const double A = std::pow (10.0, d.gainDb / 40.0);
            const double w = juce::MathConstants<double>::twoPi * d.freq / sr;
            const double cw = std::cos (w), al = std::sin (w) / (2.0 * juce::jmax (0.1f, d.q));
            s.f[s.numFilters++] = norm (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
        }
    if (b.shelfDb != 0.0f && b.shelfFreq < nyq)
    {   // RBJ high shelf, slope 1
        const double A = std::pow (10.0, b.shelfDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * b.shelfFreq / sr;
        const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
        s.f[s.numFilters++] = norm (A * ((A + 1) + (A - 1) * cw + sq), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sq),
                                    (A + 1) - (A - 1) * cw + sq, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sq);
    }
    return s;
}

void BalanceProc::process (const BalanceSnap& s, float* L, float* R, int n)
{
    on = true;
    float* ch[2] = { L, R };
    for (int k = 0; k < s.numFilters; ++k)
    {
        const auto& f = s.f[k];
        for (int c = 0; c < 2; ++c)
        {
            float z1 = z[k][c][0], z2 = z[k][c][1];
            float* x = ch[c];
            for (int i = 0; i < n; ++i)
            {   // transposed direct form II
                const float in = x[i], out = f.b0 * in + z1;
                z1 = f.b1 * in - f.a1 * out + z2;
                z2 = f.b2 * in - f.a2 * out;
                x[i] = out;
            }
            if (! std::isfinite (z1) || ! std::isfinite (z2)) z1 = z2 = 0.0f;
            z[k][c][0] = z1; z[k][c][1] = z2;
        }
    }
    if (s.gain != 1.0f) { juce::FloatVectorOperations::multiply (L, s.gain, n); juce::FloatVectorOperations::multiply (R, s.gain, n); }
}

void SweepFilter::process (const FilterSnap& f, juce::int64 pos, double sr, float* L, float* R, int n)
{
    on = true;
    const float k = 1.0f / (0.5f + 9.5f * juce::jlimit (0.0f, 1.0f, f.resonance) * juce::jlimit (0.0f, 1.0f, f.resonance));   // (1/Q: resonance 0 is Q 0.5)
    float* ch[2] { L, R };
    for (int k0 = 0; k0 < n; k0 += 32)
    {
        const int c = juce::jmin (32, n - k0);
        // the line's openness at this piece's middle (straight lines between points; flat before the first and after the last)
        const double at = (double) (pos + k0 + c / 2);
        float open = f.points.front().second;
        if (at >= f.points.back().first) open = f.points.back().second;
        else if (at > f.points.front().first)
            for (size_t j = 1; j < f.points.size(); ++j)
                if (at < f.points[j].first)
                {
                    const auto& a = f.points[j - 1]; const auto& b = f.points[j];
                    open = a.second + (b.second - a.second) * (float) ((at - a.first) / juce::jmax (1.0, b.first - a.first));
                    break;
                }
        const float fc = juce::jmin (FilterEnv::frequency (f.type, open), (float) sr * 0.45f);
        const float g = std::tan (juce::MathConstants<float>::pi * fc / (float) sr);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        for (int s = 0; s < 2; ++s)
        {
            float* d = ch[s] + k0;
            float c1 = ic1[s], c2 = ic2[s];
            for (int i = 0; i < c; ++i)
            {
                const float x = d[i];
                const float v3 = x - c2, v1 = a1 * c1 + a2 * v3, v2 = c2 + a2 * c1 + a3 * v3;
                c1 = 2.0f * v1 - c1; c2 = 2.0f * v2 - c2;
                d[i] = f.type == FilterEnv::highPass ? x - k * v1 - v2 : f.type == FilterEnv::bandPass ? v1 * k : v2;
            }
            ic1[s] = juce::jlimit (-8.0f, 8.0f, c1); ic2[s] = juce::jlimit (-8.0f, 8.0f, c2);   // (never runs away)
        }
    }
}

// 2.4.5: a layer's volume envelope over [from, from + n) into out (straight lines between its points)
static void envelopeInto (const std::vector<std::pair<double, float>>& env, juce::int64 from, int n, float* out)
{
    size_t j = 0;   // the first point after where we are
    for (int k = 0; k < n; ++k)
    {
        const double at = (double) (from + k);
        while (j < env.size() && env[j].first <= at) ++j;
        if (j == 0) out[k] = env.front().second;
        else if (j == env.size()) out[k] = env.back().second;
        else
        {
            const auto& a = env[j - 1]; const auto& b = env[j];
            out[k] = a.second + (float) ((at - a.first) / juce::jmax (1.0e-9, b.first - a.first)) * (b.second - a.second);
        }
    }
}

void SongRenderer::renderSegmentChunk (const Snapshot& s, Transport& t, const RiffSnap& r, float* L, float* R, int n, int muteTrack, bool clicks)
{
    fxUsed.fill (false);
    const PlugGate gate (plugLock);   // (a mixdown has the plugins: the layers play without them for a moment)
    tick (r, t.pos, n);
    if (useBus) liveUpTo (s, chunkBase);   // (before this riff's part: the count-in, or the riff before)
    // Does layer i play through its FX or its plugins here?
    const auto laneWork = [&] (int i, FxProcessor*& fx, bool& plugs)
    {
        fx = useBus && i < (int) r.layerFx.size() && i < kMaxLayers && r.layerFx[(size_t) i].active() ? layerFx[(size_t) i].load() : nullptr;
        plugs = useBus && gate.open && i < (int) r.layerPlugins.size() && anyPlaying (r.layerPlugins[(size_t) i]);
        const bool filt = useBus && i < (int) r.filters.size() && i < kMaxLayers && r.filters[(size_t) i].active();   // 2.4.6
        const bool bal = useBus && i < (int) r.balance.size() && i < kMaxLayers && r.balance[(size_t) i].on;           // 2.4.6
        return fx != nullptr || plugs || filt || bal;
    };
    // Layers with plugins don't wait for each other when there are threads for it (LaneWorkers.h): they play into
    // buffers of their own first, all at the same time, and are mixed in below, in the same order as ever.
    bool parallel = false;
    if (auto* pool = workers.load(); pool != nullptr && useBus)
    {
        std::array<int, kMaxLayers> jobs;
        int numJobs = 0, withPlugins = 0;
        for (int i = 0; i < (int) r.takes.size() && i < (int) r.gainL.size() && i < kMaxLayers; ++i)
        {
            if (! r.takes[(size_t) i] || i == muteTrack || i == muteAlso[0] || i == muteAlso[1] || (i == previewTrack && t.mode == PlayMode::loop)) continue;
            if (r.gainL[(size_t) i] == 0 && r.gainR[(size_t) i] == 0) continue;
            FxProcessor* fx = nullptr; bool plugs = false;
            if (laneWork (i, fx, plugs) && laneBuf[(size_t) i].load() != nullptr) { jobs[(size_t) numJobs++] = i; withPlugins += plugs ? 1 : 0; }
        }
        parallel = numJobs >= 2 && withPlugins >= parallelFrom;
        if (parallel)
        {
            auto job = [&] (int index, int thread)
            {
                const int i = jobs[(size_t) index];
                FxProcessor* fx = nullptr; bool plugs = false;
                laneWork (i, fx, plugs);
                auto* buf = laneBuf[(size_t) i].load();
                playLane (r, t.pos, i, fx, plugs, buf, buf + busSize, n, s.plugBlock, *scratch[(size_t) thread]);
            };
            pool->run (numJobs, job);
        }
    }
    // recorded tracks
    for (int i = 0; i < (int) r.takes.size() && i < (int) r.gainL.size(); ++i)
    {
        const auto& take = r.takes[(size_t) i];
        if (! take) continue;
        if (i == muteAlso[0] || i == muteAlso[1]) continue;   // (2.4.6: it records along with muteTrack)
        const auto* env = i < (int) r.env.size() && ! r.env[(size_t) i].empty() ? &r.env[(size_t) i] : nullptr;
        if (i == muteTrack)
        {
            // punch-in: the take plays on outside the punch range
            if (punchTo <= punchFrom) continue;
            const float gl = r.gainL[(size_t) i], gr = r.gainR[(size_t) i];
            const int m = (int) std::min<juce::int64> (n, take->getNumSamples() - t.pos);
            for (int k = 0; k < m; ++k)
            {
                const juce::int64 at = t.pos + k;
                if (at >= punchFrom && at < punchTo) continue;
                float e = 1.0f;
                if (env != nullptr) envelopeInto (*env, at, 1, &e);
                if (i < (int) r.fades.size()) RiffSnap::fadeInto (r.fades[(size_t) i], take->getNumSamples(), at, 1, &e);
                L[k] += take->getSample (0, (int) at) * gl * e;
                R[k] += take->getSample (take->getNumChannels() > 1 ? 1 : 0, (int) at) * gr * e;
            }
            continue;
        }
        if (i == previewTrack && t.mode == PlayMode::loop)
        {   // re-amp preview (looping a riff): the dry guitar goes to the rack instead, dryLead samples ahead
            const auto& dry = i < (int) r.dries.size() ? r.dries[(size_t) i] : nullptr;
            if (dryOut != nullptr && dry != nullptr && dry->getNumSamples() > 0)
            {
                const juce::int64 len = dry->getNumSamples();
                const float* d = dry->getReadPointer (0);
                for (int k = 0; k < n; ++k) dryOut[chunkBase + k] += d[(t.pos + k + dryLead) % len];
            }
            continue;
        }
        const float gl = r.gainL[(size_t) i], gr = r.gainR[(size_t) i];
        if (gl == 0 && gr == 0) continue;
        const int m = (int) std::min<juce::int64> (n, take->getNumSamples() - t.pos);
        FxProcessor* fx = nullptr; bool plugs = false;
        if (laneWork (i, fx, plugs))
        {   // Layer FX, then the layer's plugins: the take through them (on after the take ends, so echoes and reverb ring out), then the fader
            const float* fromL = parallel && i < kMaxLayers ? laneBuf[(size_t) i].load() : nullptr;   // (played above, with the others)
            const float* fromR = fromL != nullptr ? fromL + busSize : tmpR.data();
            if (fromL == nullptr)
            {
                playLane (r, t.pos, i, fx, plugs, tmpL.data(), tmpR.data(), n, s.plugBlock, *scratch[0]);
                fromL = tmpL.data();
            }
            juce::FloatVectorOperations::addWithMultiply (L, fromL, gl, n);
            juce::FloatVectorOperations::addWithMultiply (R, fromR, gr, n);
            continue;
        }
        if (m <= 0) continue;
        const RiffSnap::Fade* fade = i < (int) r.fades.size() ? &r.fades[(size_t) i] : nullptr;
        const bool fading = fade != nullptr && (t.pos < fade->in || t.pos + m > take->getNumSamples() - fade->out);
        if (env != nullptr || fading)
        {
            const float* a = take->getReadPointer (0) + t.pos;
            const float* b = take->getReadPointer (take->getNumChannels() > 1 ? 1 : 0) + t.pos;
            for (int k0 = 0; k0 < m; k0 += 1024)
            {   // (in pieces: the envelope's buffer stays small even for one big block)
                const int c = juce::jmin (1024, m - k0);
                float e[1024];
                if (env != nullptr) envelopeInto (*env, t.pos + k0, c, e);
                else juce::FloatVectorOperations::fill (e, 1.0f, c);
                if (fading) RiffSnap::fadeInto (*fade, take->getNumSamples(), t.pos + k0, c, e);
                for (int k = 0; k < c; ++k) { L[k0 + k] += a[k0 + k] * gl * e[k]; R[k0 + k] += b[k0 + k] * gr * e[k]; }
            }
            continue;
        }
        juce::FloatVectorOperations::addWithMultiply (L, take->getReadPointer (0) + t.pos, gl, m);
        juce::FloatVectorOperations::addWithMultiply (R, take->getReadPointer (take->getNumChannels() > 1 ? 1 : 0) + t.pos, gr, m);
    }

    // drum + click events falling inside [pos, pos + n)
    struct Ev { int off; int lane; float vel; float barPos = 0; int art = 0; bool choke = false; };
    Ev ev[512]; int ne = 0;
    const auto& d = r.drums;
    const int res = juce::jmax (1, d.res);   // 2.4.6: GRID (16ths, triplets, 32nds)
    const int steps = r.beatsPerBar * res;
    const double stepDur = s.sr * 60.0 / r.bpm / res;
    if (d.enabled && r.drumGain > 0 && d.stepsPerBar() == steps && d.length() > 0)
    {
        const int patLen = d.length();   // the pattern loops through the riff (1, 2 or 4 bars)
        const bool feel = d.hasFeel();   // 2.4.6: FEEL (hits off the grid as a player put them)
        const juce::int64 total = (juce::int64) steps * r.bars;
        const juce::int64 k0 = std::max<juce::int64> (0, (juce::int64) std::floor ((t.pos - 2 * stepDur) / stepDur));   // (a step further back: a choke lands a step after its hit)
        const juce::int64 k1 = (juce::int64) std::floor ((t.pos + n) / stepDur) + 1;   // (+1: HUMANIZE can play a hit a touch early)
        for (juce::int64 k = k0; k <= k1 && k < total; ++k)
        {
            const int bar = (int) (k / steps), i = (int) (k % steps);
            const juce::int64 e = std::llround (k * stepDur + drumSwing (d, i, stepDur));
            const juce::int64 ce = std::llround ((k + 1) * stepDur + drumSwing (d, (i + 1) % steps, stepDur));   // 2.4.6: where a choked cymbal is grabbed
            const juce::int64 slack = (d.humanize > 0 ? (juce::int64) (0.013 * s.sr) : 0) + (feel ? (juce::int64) (0.5 * stepDur) + 1 : 0);
            const bool chokeHere = ce >= t.pos && ce < t.pos + n;
            if (! chokeHere && (e + slack < t.pos || e - slack >= t.pos + n)) continue;
            juce::ignoreUnused (bar, patLen);
            for (int lane = 0; lane < Lane::count && ne < 500; ++lane)
            {
                // at this riff's intensity, with its fill, crash and VARIATION (the pass: segIndex)
                const bool inSong = t.mode == PlayMode::song;   // 2.4.6: FILL INTO NEXT RIFF, and no crash after a block set not to
                const bool newRiff = t.prevRiff != t.curRiff || (inSong && d.songFills && newBlockAt (s.songEnds, t.segIndex));
                const auto hit = riffStep (d, r.bars, lane, (int) k, t.segIndex, newRiff && (! inSong || crashAllowedAt (s.songPlain, t.segIndex)),
                                           inSong && songFillAt (s.song, s.songPlain, t.segIndex, s.songEnds));
                if (! hit.value) continue;
                const juce::int64 he = std::max<juce::int64> (0, e + std::llround (humanTiming (d, lane, (int) k, t.segIndex) * s.sr   // HUMANIZE
                                                                       + (feel ? d.feelAt (lane, (int) k) * stepDur : 0.0)));   // and FEEL
                if (he >= t.pos && he < t.pos + n) ev[ne++] = { (int) (he - t.pos), lane, hit.velocity, (float) i / (float) steps, hit.art };
                if (chokeHere && hit.art == Art::choke && ne < 500) ev[ne++] = { (int) (ce - t.pos), lane, 0.0f, 0.0f, 0, true };
            }
        }
    }
    if (clicks && s.metronome)
    {
        const double beatDur = s.sr * 60.0 / r.bpm;
        for (juce::int64 b = (juce::int64) std::floor (t.pos / beatDur);; ++b)   // (floor: as in the count-in)
        {
            const juce::int64 bt = std::llround (b * beatDur);
            if (bt >= t.pos + n || ne >= 510) break;
            const int beat = (int) (b % r.beatsPerBar);
            const bool group = beat < (int) r.groupStarts.size() && r.groupStarts[(size_t) beat];
            if (bt >= t.pos && (group || ! r.clickGroups)) ev[ne++] = { (int) (bt - t.pos), -1, beat == 0 ? 1.0f : group && r.beatUnit != 4 ? 0.5f : 0.0f };   // 2.4.6: group starts accented
        }
    }
    // in time order, a grab before a new hit at the same moment. (An insertion sort: stable like std::stable_sort,
    // which asks the heap for a buffer, on the audio thread, every block; a block holds a handful of hits.)
    for (int i = 1; i < ne; ++i)
    {
        const Ev x = ev[i];
        int j = i;
        for (; j > 0 && (x.off != ev[j - 1].off ? x.off < ev[j - 1].off : (x.choke && ! ev[j - 1].choke)); --j) ev[j] = ev[j - 1];
        ev[j] = x;
    }
    drums.setKit (s.drumKit);
    drums.setSfzKit (s.sfzKit.get());
    drums.setMix (s.kitGain);
    int cursor = 0;
    for (int e = 0; e < ne; ++e)
    {
        if (ev[e].off > cursor) { renderDrums (L + cursor, R + cursor, ev[e].off - cursor, drumLevel); cursor = ev[e].off; }
        if (ev[e].lane < 0) drums.click (ev[e].vel > 0.75f ? 2 : ev[e].vel > 0.25f ? 1 : 0);
        else if (ev[e].choke) { if (s.drumPlugin) chokeHit (s, ev[e].lane, ev[e].off); else drums.choke (ev[e].lane); }
        else if (s.drumPlugin) addHit (s, ev[e].lane, ev[e].vel, ev[e].barPos, ev[e].off, ev[e].art);
        else drums.trigger (ev[e].lane, ev[e].vel, ev[e].barPos, ev[e].art);
    }
    renderDrums (L + cursor, R + cursor, n - cursor, drumLevel);
    renderBass (s, &r, t, L, R, n);
    // layer FX that didn't play here start clean next time (no stale echoes from another riff)
    for (int i = 0; i < kMaxLayers; ++i)
        if (! fxUsed[(size_t) i])
            if (auto* fx = layerFx[(size_t) i].load()) fx->idle();
}

void SongRenderer::ensureLayerFx (int layers, int numSpares)
{
    layers = juce::jlimit (0, kMaxLayers, layers);
    const juce::ScopedLock sl (fxLock);
    if ((int) layerFxOwned.size() < layers) layerFxOwned.resize ((size_t) layers);
    for (int i = 0; i < layers; ++i)
        if (layerFxOwned[(size_t) i] == nullptr)
        {
            auto p = std::make_unique<FxProcessor>();
            p->prepare (fxSr > 0 ? fxSr : 48000.0, busSize);
            layerFx[(size_t) i].store (p.get());
            layerFxOwned[(size_t) i] = std::move (p);
        }
    for (int i = (int) spareOwned.size(); i < juce::jmin (numSpares, (int) spares.size()); ++i)
    {
        auto p = std::make_unique<FxProcessor>();
        p->prepare (fxSr > 0 ? fxSr : 48000.0, busSize);
        spares[(size_t) i].store (p.get());
        spareOwned.push_back (std::move (p));
    }
}

void SongRenderer::ensureWorkers (int layers, int threads)
{
    layers = juce::jlimit (0, kMaxLayers, layers);
    const juce::ScopedLock sl (fxLock);
    for (int i = (int) laneBufOwned.size(); i < layers; ++i)
    {
        laneBufOwned.emplace_back (new float[(size_t) busSize * 2]());
        laneBuf[(size_t) i].store (laneBufOwned.back().get());
    }
    if (workersOwned != nullptr) return;
    const int n = juce::jlimit (1, LaneWorkers::maxThreads, threads > 0 ? threads : LaneWorkers::sensibleNumber());
    for (int i = 1; i <= n; ++i)
    {
        scratch[(size_t) i] = std::make_unique<PlugScratch>();
        scratch[(size_t) i]->buf.setSize (kPlugChannels, busSize);
        scratch[(size_t) i]->midi.ensureSize (256);
    }
    workersOwned = std::make_unique<LaneWorkers> (n);
    workers.store (workersOwned.get());   // (from here on the audio thread uses them)
}

void RiffSnap::fadeInto (const Fade& f, juce::int64 len, juce::int64 pos, int n, float* g)
{
    if (f.in > 0 && pos < f.in)
        for (int k = 0; k < n && pos + k < f.in; ++k) g[k] *= FadeShape::gain (f.shape, (float) (pos + k) / (float) f.in);
    const juce::int64 from = len - f.out;
    if (f.out > 0 && pos + n > from)
        for (int k = (int) std::max<juce::int64> (0, from - pos); k < n; ++k)
            g[k] *= FadeShape::gain (f.shape, (float) (len - (pos + k)) / (float) f.out);
}

void SongRenderer::playLane (const RiffSnap& r, juce::int64 pos, int i, FxProcessor* fx, bool plugs, float* L, float* R, int n, int block, PlugScratch& sc)
{
    const auto& take = r.takes[(size_t) i];
    const int k = juce::jlimit (0, n, (int) std::min<juce::int64> (n, take->getNumSamples() - pos));
    if (k > 0) juce::FloatVectorOperations::copy (L, take->getReadPointer (0) + pos, k);
    if (k > 0) juce::FloatVectorOperations::copy (R, take->getReadPointer (take->getNumChannels() > 1 ? 1 : 0) + pos, k);
    if (k < n) { juce::FloatVectorOperations::clear (L + k, n - k); juce::FloatVectorOperations::clear (R + k, n - k); }
    if (i < (int) r.env.size() && ! r.env[(size_t) i].empty())
        for (int k0 = 0; k0 < k; k0 += 1024)
        {   // 2.4.5: the envelope before the FX and the plugins, so echoes and reverb ring on after it closes
            // (in pieces on the stack: lanes play on several threads at once)
            const int c = juce::jmin (1024, k - k0);
            float e[1024];
            envelopeInto (r.env[(size_t) i], pos + k0, c, e);
            juce::FloatVectorOperations::multiply (L + k0, e, c);
            juce::FloatVectorOperations::multiply (R + k0, e, c);
        }
    if (i < (int) r.fades.size() && k > 0)
    {   // 2.4.6: FADES (and the declick at the riff's edges), before the FX too
        const auto& f = r.fades[(size_t) i];
        const juce::int64 len = take->getNumSamples();
        if (pos < f.in || pos + k > len - f.out)
            for (int k0 = 0; k0 < k; k0 += 1024)
            {
                const int c = juce::jmin (1024, k - k0);
                float e[1024];
                juce::FloatVectorOperations::fill (e, 1.0f, c);
                RiffSnap::fadeInto (f, len, pos + k0, c, e);
                juce::FloatVectorOperations::multiply (L + k0, e, c);
                juce::FloatVectorOperations::multiply (R + k0, e, c);
            }
    }
    if (i < (int) r.balance.size() && i < kMaxLayers)
    {   // 2.4.6: its balance stage, on the take before its FX (the guitar you play along with stays as you hear it)
        if (r.balance[(size_t) i].on) layerBalance[(size_t) i].process (r.balance[(size_t) i], L, R, n);
        else if (layerBalance[(size_t) i].on) layerBalance[(size_t) i].reset();
    }
    if (liveL != nullptr && &r == liveRiff && i == liveLayer)
    {   // you're playing along on this layer: the guitar joins its take (each plugin has one instance per layer)
        juce::FloatVectorOperations::add (L, liveL + chunkBase, n);
        juce::FloatVectorOperations::add (R, liveR + chunkBase, n);
        livePos = chunkBase + n;
        if (liveFx != nullptr) liveFx->idle();
    }
    for (size_t k = 0; k < alsoLive.size(); ++k)
        if (auto& v = alsoLive[k]; alsoL[k] != nullptr && &r == v.riff && i == v.layer)
        {   // (2.4.6: or one of the other inputs is)
            juce::FloatVectorOperations::add (L, alsoL[k] + chunkBase, n);
            juce::FloatVectorOperations::add (R, alsoR[k] + chunkBase, n);
            v.pos = chunkBase + n;
            if (v.fx != nullptr) v.fx->idle();
        }
    if (fx != nullptr) { fx->process (r.layerFx[(size_t) i], L, R, n, r.tempo); fxUsed[(size_t) i] = true; }   // (FX sync to quarter notes)
    if (plugs) runPlugins (r.layerPlugins[(size_t) i], L, R, n, timeIn (&r, chunkBase), renderSr, block, sc);
    if (i < (int) r.filters.size() && i < kMaxLayers)
    {   // 2.4.6: its filter envelope, after its FX and plugins
        if (r.filters[(size_t) i].active()) layerFilter[(size_t) i].process (r.filters[(size_t) i], pos, renderSr, L, R, n);
        else if (layerFilter[(size_t) i].on) layerFilter[(size_t) i].reset();
    }
}

void SongRenderer::tick (const RiffSnap& r, juce::int64 pos, int n)
{
    auto& c = songClock;
    const double perSample = r.tempo / (60.0 * renderSr), in = (double) pos * perSample, bar = 4.0 * r.beatsPerBar / juce::jmax (1, r.beatUnit);
    if (! c.on) { c.on = true; c.end = in; c.endSeconds = (double) pos / renderSr; }   // (play can start inside a riff)
    c.quarter = c.end; c.seconds = c.endSeconds; c.bpm = r.tempo; c.at = chunkBase;
    c.bar = c.quarter - std::fmod (in + 1.0e-6, bar) + 1.0e-6;
    c.end += n * perSample; c.endSeconds += n / renderSr;
}

SongRenderer::PlugTime SongRenderer::timeIn (const RiffSnap* r, int offset) const
{
    PlugTime x;
    if (r != nullptr) { x.bpm = r->tempo; x.beats = r->beatsPerBar; x.unit = r->beatUnit; }
    if (! songClock.on) return x;   // (stopped, or counting in: just the tempo)
    const double on = (offset - songClock.at) / renderSr;
    x.playing = true;
    x.quarter = songClock.quarter + on * songClock.bpm / 60.0; x.seconds = songClock.seconds + on; x.bar = songClock.bar;
    return x;
}

SongRenderer::PlugTime SongRenderer::timeIn (const Ring& g, const RiffSnap& r) const
{
    const double on = (double) g.age / renderSr, in = on * r.tempo / 60.0, bar = 4.0 * r.beatsPerBar / juce::jmax (1, r.beatUnit);
    return { r.tempo, g.quarter + in, g.quarter + std::floor (in / bar) * bar, g.seconds + on, r.beatsPerBar, r.beatUnit, true };
}

void SongRenderer::PlugHead::set (const PlugTime& t, int samplesOn, double sampleRate)
{
    const double on = t.playing ? samplesOn / sampleRate : 0.0;
    info.setBpm (t.bpm);
    info.setTimeSignature (TimeSignature { t.beats, t.unit });
    info.setPpqPosition (t.quarter + on * t.bpm / 60.0);
    info.setPpqPositionOfLastBarStart (t.bar);
    info.setTimeInSeconds (t.seconds + on);
    info.setTimeInSamples ((juce::int64) std::llround ((t.seconds + on) * sampleRate));
    info.setIsPlaying (t.playing);
}

void SongRenderer::laneFx (FxProcessor* p, const FxStrip* strip, const std::vector<RiffSnap::LayerPlug>* plugs, float* L, float* R, int n, const PlugTime& time, int block, PlugScratch& sc) const
{
    if (p != nullptr)
    {
        if (strip != nullptr && strip->active()) p->process (*strip, L, R, n, time.bpm);
        else p->idle();
    }
    if (plugs != nullptr && anyPlaying (*plugs)) runPlugins (*plugs, L, R, n, time, renderSr, block, sc);
}

void SongRenderer::runPlugins (const std::vector<RiffSnap::LayerPlug>& plugs, float* L, float* R, int n, const PlugTime& time, double sampleRate, int block, PlugScratch& sc)
{
    auto& plugBuf = sc.buf;
    auto& plugMidi = sc.midi;
    for (auto& lp : plugs)
    {
        auto* p = lp.p;
        if (p == nullptr || lp.bypassed) continue;
        const int ins = p->getTotalNumInputChannels(), outs = p->getTotalNumOutputChannels();
        const int ch = juce::jmax (2, ins, outs);
        if (ch > plugBuf.getNumChannels() || outs == 0) continue;
        p->setPlayHead (&sc.head);
        for (int off = 0; off < n; off += block)
        {
            const int k = juce::jmin (block, n - off);
            plugBuf.copyFrom (0, 0, L + off, k);
            plugBuf.copyFrom (1, 0, R + off, k);
            for (int c = 2; c < ch; ++c) plugBuf.clear (c, 0, k);
            if (ins == 1) { plugBuf.addFrom (0, 0, plugBuf, 1, 0, k); plugBuf.applyGain (0, 0, k, 0.5f); }   // a mono plugin hears both sides
            juce::AudioBuffer<float> view (plugBuf.getArrayOfWritePointers(), ch, k);
            plugMidi.clear();
            sc.head.set (time, off, sampleRate);
            p->processBlock (view, plugMidi);
            juce::FloatVectorOperations::copy (L + off, plugBuf.getReadPointer (0), k);
            juce::FloatVectorOperations::copy (R + off, plugBuf.getReadPointer (outs > 1 ? 1 : 0), k);
        }
        p->setPlayHead (nullptr);   // (this thread's; the next block may be another's)
    }
}

// The bass: its notes that start in [pos, pos + n) and the note-offs that are due, rendered
// in between. Notes end on the renderer's clock, so one held over a riff change still ends on time.
void SongRenderer::renderBass (const Snapshot& s, const RiffSnap* r, const Transport& t, float* L, float* R, int n)
{
    auto* bass = s.bass.get();
    if (bass == nullptr || n <= 0) return;
    if (useBus) { const auto off = L - blockL; L = basL.data() + off; R = basR.data() + off; }   // (its own bus, for the riff FX)
    if (bassReset.exchange (false)) { bass->silence(); numBassOn = 0; }
    const juce::int64 base = clock + chunkBase;
    struct Ev { int off; int pitch; int vel; };   // vel 0: note-off
    Ev ev[96]; int ne = 0;
    for (int i = 0; i < numBassOn;)
    {
        if (bassOn[(size_t) i].offAt < base + n)
        {
            if (ne < 96) ev[ne++] = { (int) std::max<juce::int64> (0, bassOn[(size_t) i].offAt - base), bassOn[(size_t) i].pitch, 0 };
            bassOn[(size_t) i] = bassOn[(size_t) --numBassOn];
        }
        else ++i;
    }
    float gain = lastBassGain;
    if (r != nullptr)
    {
        gain = lastBassGain = bassLevel >= 0.0f ? bassLevel : r->bassGain;
        const auto& b = r->bass;
        const int steps = r->beatsPerBar * 4;
        if (b.enabled && r->bassGain > 0 && b.stepsPerBar == steps && b.length() > 0 && ! b.notes.empty())
        {
            const double stepDur = s.sr * 60.0 / r->bpm / 4.0;
            const int len = b.length();
            const auto& d = r->drums;   // the bassist swings with the drummer
            const juce::int64 total = (juce::int64) steps * r->bars;
            const juce::int64 k0 = std::max<juce::int64> (0, (juce::int64) std::floor ((t.pos - stepDur) / stepDur));
            const juce::int64 k1 = (juce::int64) std::floor ((t.pos + n) / stepDur);
            for (juce::int64 k = k0; k <= k1 && k < total; ++k)
            {
                const int i = (int) (k % steps), at = (int) (k % len);
                const juce::int64 e = std::llround (k * stepDur + (d.enabled ? swingOffset (i, stepDur, d.swing, d.unit) : 0.0));
                if (e < t.pos || e >= t.pos + n) continue;
                for (auto& note : b.notes)
                    if (note.step == at && ne < 94)
                    {
                        const int off = (int) (e - t.pos);
                        ev[ne++] = { off, note.pitch, note.velocity };
                        // let go a touch before the next note (a bassist's fingers do), so its
                        // string noise and the next note's attack are both heard
                        const juce::int64 hold = (juce::int64) std::llround (juce::jmax (0.5, note.length - 0.12) * stepDur);
                        if (numBassOn < (int) bassOn.size()) bassOn[(size_t) numBassOn++] = { note.pitch, base + off + hold };
                        else ev[ne++] = { juce::jmin (n - 1, off + (int) hold), note.pitch, 0 };
                    }
            }
        }
    }
    // offs before ons at the same moment (a repeated note restarts cleanly)
    std::sort (ev, ev + ne, [] (const Ev& a, const Ev& b) { return a.off != b.off ? a.off < b.off : a.vel < b.vel; });
    int cursor = 0;
    for (int e = 0; e < ne; ++e)
    {
        if (ev[e].off > cursor) { bass->render (L + cursor, R + cursor, ev[e].off - cursor, gain); cursor = ev[e].off; }
        if (ev[e].vel > 0) bass->noteOn (ev[e].pitch, ev[e].vel);
        else bass->noteOff (ev[e].pitch);
    }
    bass->render (L + cursor, R + cursor, n - cursor, gain);
}

// Runs an instrument plugin for a block and adds its first two outputs into L/R.
static void addPluginOutput (juce::AudioPluginInstance& plugin, juce::AudioBuffer<float>& scratch, juce::MidiBuffer& midi,
                             float* L, float* R, int n, float gain)
{
    const int chans = juce::jmax (2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels());
    if (scratch.getNumChannels() < chans || scratch.getNumSamples() < n) scratch.setSize (chans, juce::jmax (n, scratch.getNumSamples()), false, false, true);
    juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), chans, n);
    view.clear();
    plugin.processBlock (view, midi);
    const int outs = plugin.getTotalNumOutputChannels();
    if (outs <= 0 || gain <= 0.0f) return;
    juce::FloatVectorOperations::addWithMultiply (L, view.getReadPointer (0), gain, n);
    juce::FloatVectorOperations::addWithMultiply (R, view.getReadPointer (outs > 1 ? 1 : 0), gain, n);
}

// The song's bass, or the built-in one when it isn't installed (missing = true then).
static const BassInstrument& bassToPlay (const Project& p, bool& missing)
{
    missing = false;
    const auto* b = Basses::find (p.bassInstrument);
    if (b == nullptr) return Basses::builtIn();
    if (! b->builtIn && ! KitLibrary::get().isInstalled (b->id)) { missing = true; return Basses::builtIn(); }
    return *b;
}

static bool loadBass (const BassInstrument& b, BassPlayer& player, juce::String& err)
{
    const auto file = b.builtIn ? Basses::builtInFile (err) : KitLibrary::get().sfzFile (b.id);
    return file.existsAsFile() && player.load (file, b, err);
}

bool renderOffline (const Project& p, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out,
                    juce::AudioPluginInstance* drumPlugin, const RenderProgress& progress, const LayerPluginMap* layerPlugins, RenderTail* tail)
{
    // A downloaded kit gets its own player for the render (the live one belongs to the audio thread).
    std::shared_ptr<SfzKitPlayer> player;
    if (auto* def = KitLibrary::find (p.drumKit); def != nullptr && KitLibrary::get().isInstalled (p.drumKit))
    {
        player = std::make_shared<SfzKitPlayer>();
        juce::String err;
        if (player->load (KitLibrary::get().sfzFile (p.drumKit), def->map, err))
        {
            player->setKitId (p.drumKit);
            player->prepare (sr, 4096);
            player->setOffline (true);
        }
        else player.reset();
    }
    std::shared_ptr<BassPlayer> bass;
    {
        bool used = false;
        for (auto& r : p.riffs) used |= r.bass.enabled;
        if (used)
        {
            bool missing = false;
            bass = std::make_shared<BassPlayer>();
            juce::String err;
            if (loadBass (bassToPlay (p, missing), *bass, err)) { bass->prepare (sr, 4096); bass->setOffline (true); }
            else bass.reset();
        }
    }
    auto s = buildSnapshot (p, sr, segs, only, nullptr, player, drumPlugin != nullptr, bass, layerPlugins, 1024);   // (blocks of 1024 below)
    if (s->song.empty()) return false;
    juce::int64 music = 0;
    for (int idx : s->song) music += s->riffs[(size_t) idx].length;
    juce::int64 total = music + (juce::int64) (2.0 * sr);
    const bool untilQuiet = tail != nullptr && tail->untilQuiet && tail->totalSamples <= 0;
    if (tail != nullptr && tail->totalSamples > 0) total = tail->totalSamples;
    else if (untilQuiet) total = music + (juce::int64) (juce::jmax (0.5, tail->maxSeconds) * sr);
    if (tail != nullptr) tail->musicEnds = music;
    const float quietLevel = juce::Decibels::decibelsToGain (-80.0f);
    const juce::int64 quietFor = (juce::int64) ((tail != nullptr ? tail->quietSeconds : 0.5) * sr);
    juce::int64 lastLoud = music;   // (untilQuiet: the last sample over -80 dB, past the last bar)
    out.setSize (2, (int) total);
    out.clear();
    SongRenderer r; r.prepare (sr);
    r.ensureLayerFx (s->fxLayers, s->ringFx);
    r.room.setRoom (p.drumRoom);
    r.room.waitUntilLoaded (5000);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> scratch;
    const bool usePlugin = s->drumPlugin && drumPlugin != nullptr;
    if (usePlugin) { r.midiOut = &midi; drumPlugin->reset(); }
    Transport t; t.mode = PlayMode::song;
    for (juce::int64 done = 0; done < total;)
    {
        const int n = (int) std::min<juce::int64> (1024, total - done);   // (small blocks: a riff's FX change on time)
        auto* L = out.getWritePointer (0, (int) done);
        auto* R = out.getWritePointer (1, (int) done);
        midi.clear();
        r.render (*s, t, L, R, n);
        if (usePlugin) addPluginOutput (*drumPlugin, scratch, midi, L, R, n, r.pluginGain);
        if (untilQuiet && done + n > music)
        {   // after the last bar: stop once it has been quiet for half a second
            for (int i = juce::jmax (0, (int) (music - done)); i < n; ++i)
                if (std::abs (L[i]) > quietLevel || std::abs (R[i]) > quietLevel) lastLoud = done + i + 1;
            if (done + n - lastLoud >= quietFor) { total = done + n; done = total; break; }
        }
        done += n;
        const double f = untilQuiet ? juce::jmin (0.99, (double) done / (double) std::max<juce::int64> (1, music)) : (double) done / (double) total;
        if (progress && (done % (1024 * 64) == 0 || done >= total) && ! progress (f)) return false;   // (stopped)
    }
    if (total < out.getNumSamples()) out.setSize (2, (int) total, true);
    if (only == -1)
        PeakLimiter::processOffline (out, sr);   // peaks over -1 dB only (see PeakLimiter.h)
    return true;
}

bool bounceLayers (const Project& song, const juce::String& riffId, const std::vector<int>& layers, Take& out, juce::String& error,
                   const BounceRender& render)
{
    const auto* src = song.findRiff (riffId);
    if (src == nullptr) { error = "That riff isn't in the song"; return false; }
    // A copy with only this riff, its chosen layers under one name (so they render as one stem: volume, pan,
    // envelope, layer FX and plugins, nothing of the riff's or the song's), the rest silent.
    Project p;
    p.metronome = false;   // (and the built-in kit: no drums play, so none needs loading)
    p.takes = song.takes;
    Riff r = *src;
    r.fx = {}; r.fxPlugins.clear(); r.gain = 1.0f;
    r.drums.enabled = false; r.bass.enabled = false;
    const juce::String bus = "RiffForge bounce";
    int chosen = 0;
    for (int i = 0; i < r.numLayers(); ++i)
    {
        const bool in = std::find (layers.begin(), layers.end(), i) != layers.end() && r.takes[(size_t) i].isNotEmpty();
        if (in) { r.names[(size_t) i] = bus; ++chosen; }
        else r.takes[(size_t) i].clear();
    }
    if (chosen == 0) { error = "None of those layers has a recording to bounce"; return false; }
    p.riffs = { r };
    p.song = { { r.id, 1 } };
    const double sr = song.nativeRate();
    const int only = p.layerNamesInSong().indexOf (bus);
    // twice round, keeping the second: what was still ringing at the end comes round into the start, as it does looping
    juce::AudioBuffer<float> buf;
    const std::vector<juce::String> twice { r.id, r.id };
    if (only < 0 || ! (render ? render (p, twice, only, sr, buf) : renderOffline (p, twice, only, sr, buf))) { error = "Couldn't render the layers"; return false; }
    const int len = (int) std::llround (p.riffSeconds (r) * sr);
    if (len <= 0 || buf.getNumSamples() < 2 * len) { error = "Couldn't render the layers"; return false; }
    auto audio = std::make_shared<juce::AudioBuffer<float>> (2, len);
    for (int c = 0; c < 2; ++c) audio->copyFrom (c, 0, buf, c, len, len);
    out = {};
    out.audio = audio;
    out.sampleRate = sr;
    return true;
}

// ============================================================ engine
AudioEngine::AudioEngine()
{
    VstFormat::addFormats (formatManager);
    graph = std::make_unique<Graph>();
    graph->setPlayConfigDetails (2, 2, 48000.0, 512);
    renderer.midiOut = &drumMidi;
    renderer.plugLock = &layerPlugLock;
    drumMidi.ensureSize (8192);
    inNode = graph->addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioInputNode));
    outNode = graph->addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioOutputNode));
    auto rp = std::make_unique<AmpRackProcessor>();
    rackProc = rp.get();
    rackNode = graph->addNode (std::move (rp));
    rewire();
    fx.setSize (2, 8192); mix.setSize (2, 8192); dryIn.setSize (1, 8192); previewIn.setSize (1, 8192);
    for (auto& c : also) c.io.setSize (3, 8192);
    renderer.prepare (48000.0);
    snap = std::make_shared<Snapshot>();
    startTimerHz (30);
}

AudioEngine::~AudioEngine() { shutdown(); }

void AudioEngine::loadSettings (juce::PropertiesFile* s)
{
    settings = s;
    if (settings)
    {
        if (auto xml = settings->getXmlValue ("pluginList")) knownPlugins.recreateFromXml (*xml);
        inputChannel.store (settings->getIntValue ("inputChannel", 0));
        inputGain.store ((float) settings->getDoubleValue ("inputGain", 1.0));
        monitor.store (settings->getBoolValue ("monitor", true));
    }
}

void AudioEngine::openAudio()
{
    if (audioOpened) return;
    audioOpened = true;
    auto devXml = settings ? settings->getXmlValue ("audioDevice") : nullptr;
    deviceManager.initialise (2, 2, devXml.get(), true);
    deviceManager.addAudioCallback (this);
}

void AudioEngine::shutdown()
{
    if (! graph) return;
    stopTimer();
    deviceManager.removeAudioCallback (this);
    closeRecordingFiles();
    if (settings)
    {
        if (audioOpened) if (auto xml = deviceManager.createStateXml()) settings->setValue ("audioDevice", xml.get());
        if (auto xml = knownPlugins.createXml()) settings->setValue ("pluginList", xml.get());
        settings->setValue ("inputChannel", inputChannel.load());
        settings->setValue ("inputGain", (double) inputGain.load());
        settings->setValue ("monitor", monitor.load());
        settings->saveIfNeeded();
    }
    deviceManager.closeAudioDevice();
    slots.clear();
    closing.clear();   // (any still on their way out)
    { const juce::CriticalSection::ScopedLockType dl (drumInstLock); drumInstReady.store (false); drumInst = nullptr; }
    ++layerPlugGeneration;
    { const juce::SpinLock::ScopedLockType sl (snapLock); snap = nullptr; }   // (the layers' plugins go before the formats that made them)
    graveyard.clear();
    { const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock); layerPlugs.clear(); }
    graph = nullptr;
}

void AudioEngine::restartDevice (double viaRate)
{
    auto setup = deviceManager.getAudioDeviceSetup();
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr) { deviceManager.restartLastAudioDevice(); return; }
    const double want = setup.sampleRate > 0 ? setup.sampleRate : dev->getCurrentSampleRate();
    if (viaRate > 0 && std::abs (viaRate - want) > 1.0 && dev->getAvailableSampleRates().contains (viaRate))
    {
        auto via = setup; via.sampleRate = viaRate;
        deviceManager.setAudioDeviceSetup (via, true);
        setup.sampleRate = want;
        deviceManager.setAudioDeviceSetup (setup, true);   // (and back: the driver sets the hardware's speed again)
    }
    else
    {
        deviceManager.closeAudioDevice();
        deviceManager.restartLastAudioDevice();
    }
}

// ---------------------------------------------------------------- project
void AudioEngine::setProject (Project* p)
{
    stop();
    project = p;
    resampleCache.clear();
    // another song: its layers' plugins load afresh (anything still loading was for the one before)
    ++layerPlugGeneration;
    layerPlugsLoading.clear();
    layerPlugProblems.clear();
    layerPlugQueue.clear();
    if (std::exchange (layerPlugBusy, false))
    {
        layerPlugsDone = layerPlugsTotal = 0; layerPlugNow = {};
        if (onLayerPluginLoad) onLayerPluginLoad();   // (nothing is loading any more)
    }
    {
        const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock);
        if (onLayerPluginGone) for (auto& [uid, inst] : layerPlugs) onLayerPluginGone (inst.get());
        layerPlugs.clear();
    }
    rackRiffId = p->riffs.empty() ? juce::String() : p->riffs.front().id;
    applyRackFor (rackRiffId, true);
    eachRack ([&] (AmpRackProcessor& rk) { rk.setTempo (p->riffs.empty() ? p->bpm : p->riffs.front().bpm); });
    projectChanged();
}

// ---------------------------------------------------------------- downloaded kits
void AudioEngine::updateKitPlayer()
{
    const auto id = project->drumKit;
    const auto* def = KitLibrary::find (id);
    if (def == nullptr) { livePlayer.reset(); loadingKit.clear(); return; }        // built-in kit
    if (livePlayer != nullptr && livePlayer->getKitId() == id) return;              // already loaded
    livePlayer.reset();
    if (! KitLibrary::get().isInstalled (id))
    {
        if (missingKitReported != id && onKitMessage)
            onKitMessage ("This song uses the " + id + ", which isn't installed, so Black Pearl is playing. "
                          "Download it from VIRTUAL DRUMMER > MORE KITS.");
        missingKitReported = id;
        return;
    }
    if (loadingKit == id) return;
    loadingKit = id;
    if (onKitMessage) onKitMessage ("Loading the " + id + "...");
    const auto file = KitLibrary::get().sfzFile (id);
    const auto map = def->map;
    const double sr = sampleRate.load();
    const int block = maxBlock;
    std::weak_ptr<bool> alive = aliveToken;
    juce::Thread::launch ([this, alive, id, file, map, sr, block]
    {
        auto player = std::make_shared<SfzKitPlayer>();
        juce::String err;
        const bool ok = player->load (file, map, err);
        player->setKitId (id);
        player->prepare (sr, block);
        juce::MessageManager::callAsync ([this, alive, id, player, ok, err]
        {
            if (alive.expired()) return;
            if (loadingKit == id) loadingKit.clear();
            if (! ok) { if (onKitMessage) onKitMessage (err); return; }
            if (project == nullptr || project->drumKit != id) return;   // changed again meanwhile
            if (sampleRate.load() != player->sampleRate()) player->prepare (sampleRate.load(), maxBlock);   // device changed while loading
            livePlayer = player;
            if (onKitMessage) onKitMessage (id + " ready");
            projectChanged();
        });
    });
}

// ---------------------------------------------------------------- the Virtual Bassist's bass
// Loaded in the background once a riff has a bass part (and again when the song's bass changes).
void AudioEngine::updateBassPlayer()
{
    bool wanted = false;
    for (auto& r : project->riffs) wanted |= r.bass.enabled;
    if (! wanted && liveBass == nullptr) return;   // nothing to play yet: don't load
    bool missing = false;
    const auto& b = bassToPlay (*project, missing);
    if (missing && missingBassReported != project->bassInstrument && onKitMessage)
        onKitMessage ("This song's bass, " + project->bassInstrument + ", isn't installed, so Growlybass Lite is playing. "
                      "Download it from VIRTUAL BASSIST.");
    if (missing) missingBassReported = project->bassInstrument;
    if (liveBass != nullptr && liveBass->getId() == b.id) return;
    if (loadingBass == b.id) return;
    loadingBass = b.id;
    const auto inst = b;
    const double sr = sampleRate.load();
    const int block = maxBlock;
    std::weak_ptr<bool> alive = aliveToken;
    juce::Thread::launch ([this, alive, inst, sr, block]
    {
        auto player = std::make_shared<BassPlayer>();
        juce::String err;
        const bool ok = loadBass (inst, *player, err);
        player->prepare (sr, block);
        juce::MessageManager::callAsync ([this, alive, inst, player, ok, err]
        {
            if (alive.expired()) return;
            if (loadingBass == inst.id) loadingBass.clear();
            if (! ok) { if (onKitMessage) onKitMessage (err); return; }
            bool missingNow = false;
            if (project == nullptr || bassToPlay (*project, missingNow).id != inst.id) { projectChanged(); return; }   // changed meanwhile
            if (sampleRate.load() != player->sampleRate()) player->prepare (sampleRate.load(), maxBlock);
            liveBass = player;
            projectChanged();
        });
    });
}

void AudioEngine::releaseBass (const juce::String& id)
{
    if (liveBass != nullptr && liveBass->getId() == id)
    {
        liveBass.reset();
        projectChanged();
        for (int i = 0; i < 50; ++i)
        {
            graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [] (auto& p) { return p.use_count() == 1; }), graveyard.end());
            if (graveyard.empty()) break;
            juce::Thread::sleep (10);
        }
    }
}

bool AudioEngine::bassReady() const { return liveBass != nullptr; }

void AudioEngine::releaseKit (const juce::String& id)
{
    if (livePlayer != nullptr && livePlayer->getKitId() == id)
    {
        livePlayer.reset();
        projectChanged();
        // Wait (briefly) for the audio thread and older snapshots to let go, so its files can be deleted.
        for (int i = 0; i < 50; ++i)
        {
            graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [] (auto& p) { return p.use_count() == 1; }), graveyard.end());
            if (graveyard.empty()) break;
            juce::Thread::sleep (10);
        }
    }
}

void AudioEngine::applyRackFor (const juce::String& riffId, bool force)
{
    if (project == nullptr || (! force && riffId == appliedRackRiff)) return;
    if (auto* r = project->findRiff (riffId)) { eachRack ([&] (AmpRackProcessor& rk) { rk.setSettings (r->rack); }); appliedRackRiff = riffId; }
}

void AudioEngine::setRackRiff (const juce::String& riffId)
{
    rackRiffId = riffId;
    if (! playing.load()) applyRackFor (riffId, false);
}

void AudioEngine::rackChanged()
{
    // edits apply straight away, even mid-song (you hear the knob you're turning)
    applyRackFor (rackRiffId, true);
    projectChanged();     // so the riff keeps its new tone when playback comes back round to it
}

void AudioEngine::projectChanged()
{
    if (! project) return;
    updateKitPlayer();
    updateBassPlayer();
    {
        // load every NAM capture and IR the song's riffs use, so riff changes never wait on a file
        std::vector<RackSettings> tones;
        for (auto& r : project->riffs) tones.push_back (r.rack);
        eachRack ([&] (AmpRackProcessor& rk) { rk.useTones (tones); });
    }
    renderer.room.setRoom (project->drumRoom);   // loads in the background if it changed
    syncLayerPlugins();
    auto ns = buildSnapshot (*project, sampleRate.load(), project->songSegments(), -1, &resampleCache, livePlayer, drumInstReady.load(), liveBass,
                             &layerPlugs, layerPlugBlock);
    renderer.ensureLayerFx (ns->fxLayers, ns->ringFx);   // (before it plays: this allocates)
    if (LaneWorkers::available && ns->parallel) renderer.ensureWorkers (juce::jmax (ns->fxLayers, ns->plugLayers));   // (so do these, the first time)
    liveInto (*ns);
    std::shared_ptr<Snapshot> old;
    { const juce::SpinLock::ScopedLockType sl (snapLock); old = snap; snap = ns; }
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        auto remap = [&] (int idx) { return (old && idx >= 0 && idx < (int) old->riffs.size()) ? ns->indexOf (old->riffs[(size_t) idx].id) : -1; };
        if (transport.curRiff >= 0)
        {
            const int n = remap (transport.curRiff);
            if (n < 0 || transport.pos >= ns->riffs[(size_t) n].length) { transport.curRiff = -1; transport.pos = 0; ++transport.segIndex; }
            else transport.curRiff = n;
        }
        transport.prevRiff = remap (transport.prevRiff);
        transport.loopRiff = juce::jmax (0, ns->indexOf (loopRiffId));
        rackRiffIdx = -1;      // re-apply the playing riff's tone (it may have just changed)
    }
    if (old) graveyard.push_back (old);
}

void AudioEngine::setMonitorLayer (const juce::String& riffId, int layer)
{
    if (layer == monitorLayer && riffId == monitorRiffId) return;
    monitorRiffId = riffId; monitorLayer = layer;
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    if (s != nullptr) liveInto (*s);
}

void AudioEngine::liveInto (Snapshot& s) const
{
    const int riff = s.indexOf (monitorRiffId);
    s.live.store (Snapshot::liveOf (riff, monitorLayer));
    // 2.4.6: the other inputs, each through its own layer of the same riff (a layer has one of each plugin: not twice)
    for (size_t k = 0; k < also.size(); ++k)
    {
        const int layer = also[k].layer;
        bool twice = layer == monitorLayer;
        for (size_t j = 0; j < k; ++j) twice |= also[j].layer == layer;
        s.liveAlso[k].store (twice ? -1 : Snapshot::liveOf (riff, layer));
    }
}

void AudioEngine::setAlsoInputs (const std::vector<AlsoInput>& inputs)
{
    if (recActive.load() || recDone.load()) return;   // (a recording keeps what it started with)
    for (size_t k = 0; k < also.size(); ++k)
    {
        auto& c = also[k];
        if (k >= inputs.size() || inputs[k].layer < 0) { c.on.store (false); c.layer = -1; continue; }
        c.layer = inputs[k].layer;
        c.input.store (juce::jmax (-1, inputs[k].input));
        if (c.on.load()) continue;
        // It was idle, or it's new: the tone and tempo the AMP RACK has right now (while idle it missed the riffs that
        // played), and for a new one the captures and IRs the song uses
        if (c.rack == nullptr)
        {
            c.rack = std::make_unique<AmpRackProcessor>();
            c.rack->setSettings (rackProc->getSettings());
            if (project != nullptr)
            {
                std::vector<RackSettings> tones;
                for (auto& r : project->riffs) tones.push_back (r.rack);
                c.rack->useTones (tones);
            }
            const double sr = sampleRate.load();
            c.rack->setPlayConfigDetails (2, 2, sr, maxBlock);
            c.rack->prepareToPlay (sr, maxBlock);
        }
        c.rack->setSettings (rackProc->getSettings());
        c.rack->setTempo (rackProc->getTempo());
        c.peak.store (0.0f);
        c.on.store (true);
    }
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    if (s != nullptr) liveInto (*s);   // (you hear each through its own layer's FX and plugins)
}

// ---------------------------------------------------------------- transport
bool AudioEngine::play (PlayMode m, const juce::String& riffId, int startSegment, juce::int64 startAt)
{
    if (! project) return false;
    stop();
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    if (m == PlayMode::song && s->song.empty()) return false;
    loopRiffId = riffId;
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        transport = Transport();
        rackRiffIdx = -1;
        transport.mode = m;
        transport.loopRiff = juce::jmax (0, s->indexOf (riffId));
        transport.segIndex = startSegment;
        transport.startAt = juce::jmax ((juce::int64) 0, startAt);
        if (m == PlayMode::loop && loopRangeTo > loopRangeFrom)
        {
            transport.loopFrom = (juce::int64) std::llround (loopRangeFrom * s->sr);
            transport.loopTo = (juce::int64) std::llround (loopRangeTo * s->sr);
        }
        if (startAt > 0 && m == PlayMode::song && startSegment > 0 && startSegment - 1 < (int) s->song.size())
            transport.prevRiff = s->song[(size_t) (startSegment - 1)];   // (so a resumed riff doesn't crash as if it had just started)
        renderer.reset();
        // the reference track starts where the song does (a riff loop: from its top)
        double startSec = 0;
        if (m == PlayMode::song)
            for (int k = 0; k < startSegment && k < (int) s->song.size(); ++k) startSec += s->riffs[(size_t) s->song[(size_t) k]].length / s->sr;
        refStartSec.store (startSec + juce::jmax ((juce::int64) 0, startAt) / s->sr);
        refRestart.store (true);
        playing.store (true);
    }
    currentMode = m;
    if (onTransportChanged) onTransportChanged();
    return true;
}

void AudioEngine::setReference (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate)
{
    const juce::SpinLock::ScopedLockType l (refLock);
    refRetired = refAudio;
    refAudio = std::move (audio);
    refRate = rate > 0 ? rate : 48000.0;
    refRestart.store (true);   // (from where the song is: the next play() sets it; meanwhile from the top)
    if (refAudio == nullptr) refOn.store (false);
}

void AudioEngine::stop()
{
    const bool was = playing.load() || recActive.load();
    const bool wasLoop = recLoop && recActive.load();
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        playing.store (false);
        recActive.store (false);
        recDone.store (false);
        transport = Transport();
        ringOut = false;
        rackRiffIdx = -1;
    }
    drumAllOff.store (true);          // the drum plugin lets go of anything still sounding
    if (wasLoop)
    {
        harvestLoop (true);
        recLoop = false;
        if (onLoopFinished) onLoopFinished (recRiffId, recTrack, recLoopPasses);
    }
    recLoop = false;
    if (was && onTransportChanged) onTransportChanged();
}

// Copies each finished pass out of the loop-recording ring into a new take. With final (after stop),
// a pass the transport finished playing whose last few ms (the round-trip latency) hadn't come back
// in yet is kept too, padded with silence; a pass cut short is dropped.
void AudioEngine::harvestLoop (bool final)
{
    if (! recLoop || project == nullptr || recLength <= 0) return;
    const int cap = recBuffer.getNumSamples();
    for (;;)
    {
        const juce::int64 written = recWritten.load();
        const juce::int64 start = recOffset + (juce::int64) recLoopPasses * recLength, end = start + recLength;
        const bool whole = written >= end;
        if (! whole && ! (final && written >= end - recLat)) return;
        if (written - start > cap) { ++recLoopPasses; continue; }     // fell too far behind: that pass is lost
        const int have = (int) std::min<juce::int64> (recLength, written - start);
        juce::AudioBuffer<float> copy (2, (int) recLength), dry (1, (int) recLength);
        copy.clear(); dry.clear();
        auto ringCopy = [&] (juce::AudioBuffer<float>& to, int toCh, int ch, juce::int64 at, int count)
        {
            const int from = (int) (at % cap);
            const int first = std::min (count, cap - from);
            to.copyFrom (toCh, 0, recBuffer, ch, from, first);
            if (count > first) to.copyFrom (toCh, first, recBuffer, ch, 0, count - first);
        };
        for (int ch = 0; ch < 2; ++ch) ringCopy (copy, ch, ch, start, have);
        // the dry guitar of the same pass, without the rack's latency
        const juce::int64 dryStart = start - (recOffset - recDryOffset);
        ringCopy (dry, 0, 2, dryStart, (int) std::min<juce::int64> (recLength, written - dryStart));
        const auto id = newId();
        project->takes[id] = { std::make_shared<juce::AudioBuffer<float>> (std::move (copy)), sampleRate.load(),
                               std::make_shared<juce::AudioBuffer<float>> (std::move (dry)) };
        const int pass = recLoopPasses++;
        if (onLoopTake) onLoopTake (recRiffId, recTrack, pass, id);
        if (pass == 0 && recHearTakes.load()) recMuted.store (-1);    // MUTE off: play take 1 back under the next ones
        if (! whole) return;
    }
}

void AudioEngine::setLoopHearTakes (bool hear)
{
    recHearTakes.store (hear);
    if (recLoop && recActive.load() && recLoopPasses > 0)
        recMuted.store (hear ? -1 : recTrack);   // take 1 is on the armed layer, kept silent while muted
}

void AudioEngine::setLoopRange (double fromSeconds, double toSeconds)
{
    loopRangeFrom = juce::jmax (0.0, fromSeconds);
    loopRangeTo = toSeconds > fromSeconds ? toSeconds : 0.0;
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    const juce::SpinLock::ScopedLockType tl (transportLock);
    if (transport.mode != PlayMode::loop || recActive.load()) return;
    transport.loopFrom = loopRangeTo > 0 ? (juce::int64) std::llround (loopRangeFrom * s->sr) : 0;
    transport.loopTo = loopRangeTo > 0 ? (juce::int64) std::llround (loopRangeTo * s->sr) : 0;
}

void AudioEngine::setLoopRiff (const juce::String& id)
{
    loopRiffId = id;
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    const juce::SpinLock::ScopedLockType tl (transportLock);
    transport.loopRiff = juce::jmax (0, s->indexOf (id));
}

bool AudioEngine::record (int track, const juce::String& riffId, juce::String& error, bool loop, bool hearTakes,
                          juce::int64 punchFrom, juce::int64 punchTo, juce::int64 startAt, juce::int64 stopAt, bool along)
{
    if (! project) return false;
    if (! inputOn.load()) { error = "Turn on your guitar input first"; return false; }
    if (! deviceRunning.load()) { error = "No audio device is open - check Settings"; return false; }
    stop();
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    const int idx = s->indexOf (riffId);
    if (idx < 0) { error = "Riff not found"; return false; }
    const juce::int64 length = s->riffs[(size_t) idx].length;
    const auto& rr = s->riffs[(size_t) idx];
    const juce::int64 preroll = std::llround (s->sr * 60.0 / rr.bpm * rr.beatsPerBar * juce::jlimit (0, 4, project->countInBars));
    const juce::int64 lat = std::max<juce::int64> (0, roundTripLatency() + (juce::int64) std::llround (effectiveOffsetMs (project->latencyOffsetMs) * s->sr / 1000.0));
    if (length <= 0) { error = "This riff has no length"; return false; }
    // loop: a ring holding a few passes (the message thread empties it 30 times a second)
    const juce::int64 size = loop ? 3 * length + (juce::int64) s->sr : preroll + lat + length + maxBlock + 16;
    recBuffer.setSize (3, (int) size, false, true, false);   // wet left, wet right, dry
    recBuffer.clear();
    recRiffId = riffId; recTrack = track; recOffset = preroll + lat; recLength = length;
    // the dry guitar is taken before the rack and plugins, so it doesn't have their latency
    recDryOffset = std::max<juce::int64> (0, recOffset - processingLatency());
    // 2.4.6: the layers that record along (setAlsoInputs), on single takes: each has its own rack's latency, and no plugins'
    const bool punching = ! loop && punchTo > punchFrom && punchFrom >= 0;
    for (auto& c : also)
    {
        c.recording = false;
        const auto* pr = project->findRiff (riffId);
        const int layers = pr != nullptr ? pr->numLayers() : 0;
        if (! along || loop || punching || ! c.on.load() || c.layer < 0 || c.layer >= layers || c.layer == track) continue;
        bool twice = false;
        for (auto& o : also) twice |= &o != &c && o.recording && o.recTrack == c.layer;
        if (twice) continue;
        const int rackLat = c.rack->latencyNow();
        const juce::int64 alsoLat = juce::jlimit ((juce::int64) 0, lat, lat - processingLatency() + rackLat);   // (never past the armed layer's: the pass ends by it)
        c.rec.setSize (3, (int) size, false, true, false);
        c.rec.clear();
        c.recTrack = c.layer;
        c.recOffset = preroll + alsoLat;
        c.recDryOffset = std::max<juce::int64> (0, c.recOffset - rackLat);
        c.recording = true;
    }
    reampTrack.store (-1);   // recording ends HEAR IT
    recLoop = loop; recLat = lat; recLoopPasses = 0; recWritten.store (0);
    recHearTakes = loop && hearTakes; recMuted.store (track);
    if (auto* r = project->findRiff (riffId)) openRecordingFiles (r->name, r->layerName (track));
    loopRiffId = riffId;
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        transport = Transport();
        rackRiffIdx = -1;
        transport.mode = loop ? PlayMode::loop : PlayMode::recordOnce;
        transport.loopRiff = idx;
        transport.preroll = transport.prerollTotal = preroll;
        renderer.reset();
        const bool punch = ! loop && punchTo > punchFrom && punchFrom >= 0;
        renderer.punchFrom = punch ? punchFrom : -1;
        renderer.punchTo = punch ? juce::jmin (punchTo, length) : -1;
        // (punch-in from a bar or two before: the pass starts there, so what's played lands at its place in the take)
        const juce::int64 from = loop ? 0 : juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, length - 1), startAt);
        const juce::int64 until = loop || stopAt <= from ? length : juce::jmin (length, stopAt);
        transport.startAt = from;
        recPos = from; recTarget = preroll + lat + until;
        recActive.store (true);
        playing.store (true);
    }
    currentMode = loop ? PlayMode::loop : PlayMode::recordOnce;
    if (onTransportChanged) onTransportChanged();
    return true;
}

AudioEngine::Position AudioEngine::getPosition()
{
    Position p;
    Transport t; std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    { const juce::SpinLock::ScopedLockType tl (transportLock); t = transport; p.playing = playing.load(); }
    if (! p.playing || ! s) return p;
    if (t.preroll > 0)
    {
        const auto& cr = s->riffs[(size_t) juce::jlimit (0, juce::jmax (0, (int) s->riffs.size() - 1), t.loopRiff)];
        const double beatDur = s->sr * 60.0 / cr.bpm;
        p.countIn = true;
        p.countBeat = (int) ((t.prerollTotal - t.preroll) / beatDur) + 1;
        return p;
    }
    if (t.curRiff >= 0 && t.curRiff < (int) s->riffs.size())
    {
        const auto& r = s->riffs[(size_t) t.curRiff];
        p.riffId = r.id; p.segIndex = t.segIndex;
        p.progress = r.length > 0 ? (double) t.pos / r.length : 0;
        p.seconds = t.pos / s->sr;
        p.samples = t.pos;
        const double beatDur = s->sr * 60.0 / r.bpm;
        const double beats = t.pos / beatDur;
        p.bar = (int) (beats / r.beatsPerBar) + 1;
        p.beat = (int) std::fmod (beats, (double) r.beatsPerBar) + 1;
        p.step = (int) (t.pos / (beatDur / 4.0)) % (r.beatsPerBar * 4);
    }
    return p;
}

double AudioEngine::nearestStandardRate (double measured)
{
    for (double r : { 32000.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        if (std::abs (measured / r - 1.0) < 0.015) return r;
    return 0.0;
}

void AudioEngine::timerCallback()
{
    // beta 4: after the device has run for 7 seconds (measured over the last 5), compare how fast it really goes with what its driver says.
    // Only a clear match with another standard rate counts (44100 for a "48000" device), so a hiccup or a
    // stall can't set it off.
    if (! clockChecked && deviceRunning.load())
        if (const double first = clockFirstMs.load(); first > 0.0)
        {
            // (the first 2 seconds are left out: drivers often stall or catch up while starting)
            const double now = juce::Time::getMillisecondCounterHiRes(), secs = (now - first) / 1000.0;
            if (secs >= 2.0 && clockFromMs == 0.0) { clockFromMs = now; clockFromSamples = clockSamples.load(); }
            else if (clockFromMs > 0.0 && (now - clockFromMs) >= (clockSuspect > 0.0 ? 10000.0 : 5000.0))
            {
                const double reported = sampleRate.load(),
                             measured = (double) (clockSamples.load() - clockFromSamples) / ((now - clockFromMs) / 1000.0);
                switch (clockStep (reported, measured, clockSuspect))
                {
                    case ClockStep::measureAgain:   // (2.4.5: once more, over 10 s, before saying anything)
                        clockSuspect = nearestStandardRate (measured);
                        Diagnostics::log ("Audio device clock: first look says about " + juce::String (measured, 0) + " Hz (driver says "
                                          + juce::String ((int) reported) + " Hz); measuring again in case the device is still settling");
                        clockFromMs = now; clockFromSamples = clockSamples.load();
                        break;
                    case ClockStep::mismatch:
                        clockChecked = true;
                        if (clockFix (clockRestarted) == ClockFix::restartDevice)
                        {   // Beta 3: some drivers start their hardware at the wrong speed now and then (a restart of RiffForge
                            // fixed it): restart the device once, by itself, and measure again before warning
                            clockRestarted = true;
                            Diagnostics::log ("Audio device clock: the driver says " + juce::String ((int) reported) + " Hz, but it runs at about "
                                              + juce::String (measured, 0) + " Hz. Restarting the audio device to fix it, then measuring again");
                            std::weak_ptr<bool> alive = aliveToken;
                            juce::MessageManager::callAsync ([this, alive, via = nearestStandardRate (measured)] { if (! alive.expired()) restartDevice (via); });
                        }
                        else if (onClockMismatch) onClockMismatch (reported, measured);
                        break;
                    case ClockStep::ok:
                        clockChecked = true;
                        if (std::exchange (clockRestarted, false))
                            Diagnostics::log ("Audio device clock: right after restarting the device (" + juce::String ((int) reported) + " Hz)");
                        if (clockSuspect > 0.0)
                            Diagnostics::log ("Audio device clock: settled at the driver's " + juce::String ((int) reported) + " Hz (about "
                                              + juce::String (measured, 0) + " Hz), no warning");
                        break;
                }
            }
        }
    eachRack ([] (AmpRackProcessor& rk) { rk.collectGarbage(); });
    rackLatencyNow.store (processingLatency());
    if (recLoop && recActive.load()) harvestLoop (false);
    if (! recActive.load() && diskWet != nullptr) closeRecordingFiles();   // (the take's done: its files are finished)
    if (recDone.load())
    {
        juce::AudioBuffer<float> copy, dry;
        std::array<juce::AudioBuffer<float>, maxAlso> alsoCopy, alsoDry;   // 2.4.6: the layers that recorded along
        // the riff's length out of what came in: the take from `offset`, its dry guitar from `dryOffset`
        auto lift = [this] (const juce::AudioBuffer<float>& from, juce::int64 offset, juce::int64 dryOffset,
                            juce::AudioBuffer<float>& wet, juce::AudioBuffer<float>& dryOut)
        {
            const int len = (int) std::min<juce::int64> (recLength, from.getNumSamples() - offset);
            if (len <= 0) return;
            wet.setSize (2, (int) recLength);
            wet.clear();
            for (int ch = 0; ch < 2; ++ch) wet.copyFrom (ch, 0, from, ch, (int) offset, len);
            dryOut.setSize (1, (int) recLength);
            dryOut.clear();
            const int dlen = (int) std::min<juce::int64> (recLength, from.getNumSamples() - dryOffset);
            if (dlen > 0) dryOut.copyFrom (0, 0, from, 2, (int) dryOffset, dlen);
        };
        {
            const juce::SpinLock::ScopedLockType tl (transportLock);
            recDone.store (false);
            lift (recBuffer, recOffset, recDryOffset, copy, dry);
            for (size_t k = 0; k < also.size(); ++k)
                if (also[k].recording) lift (also[k].rec, also[k].recOffset, also[k].recDryOffset, alsoCopy[k], alsoDry[k]);
        }
        recAlsoLayers.clear();
        if (copy.getNumSamples() > 0 && project)
            if (auto* r = project->findRiff (recRiffId))
            {
                const auto id = newId();
                const auto old = r->takes[(size_t) recTrack];
                project->takes[id] = { std::make_shared<juce::AudioBuffer<float>> (std::move (copy)), sampleRate.load(),
                                       std::make_shared<juce::AudioBuffer<float>> (std::move (dry)) };
                r->takes[(size_t) recTrack] = id;
                for (size_t k = 0; k < also.size(); ++k)
                {
                    const int layer = also[k].recTrack;
                    if (alsoCopy[k].getNumSamples() <= 0 || layer < 0 || layer >= r->numLayers()) continue;
                    const auto alsoId = newId();
                    project->takes[alsoId] = { std::make_shared<juce::AudioBuffer<float>> (std::move (alsoCopy[k])), sampleRate.load(),
                                               std::make_shared<juce::AudioBuffer<float>> (std::move (alsoDry[k])) };
                    r->takes[(size_t) layer] = alsoId;
                    recAlsoLayers.push_back (layer);
                }
                projectChanged();
                if (onTakeRecorded) onTakeRecorded (recRiffId, recTrack, id, old);
            }
        for (auto& c : also) { c.recording = false; c.rec.setSize (0, 0); }   // (their buffers aren't kept: a riff can be minutes long)
    }
    if (transportEnded.exchange (false) && onTransportChanged) onTransportChanged();
    // While playing, the audio thread switches the tone at each riff; once stopped, go back to
    // the tone of the riff on screen.
    if (project != nullptr && ! playing.load() && rackFollowsPlayback.exchange (false))
        applyRackFor (rackRiffId, true);
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [] (auto& p) { return p.use_count() == 1; }), graveyard.end());
}

// ---------------------------------------------------------------- audio callback
void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* dev)
{
    const double sr = dev->getCurrentSampleRate();
    // 2.4.6: a device that was unplugged can still be "restarted" by its driver (ASIO's reset request) and then report
    // a nonsense rate. Getting the drum room ready at that rate never finished, so the window froze (Marcus's iRig, the
    // hang log's stack). Leave everything as it was, play nothing, and say the device is gone.
    if (! std::isfinite (sr) || sr < 8000.0 || sr > 768000.0)
    {
        const bool wasUsable = deviceUsable.exchange (false);
        deviceRunning.store (false);
        if (! wasUsable) return;   // (said already: RiffForge is trying it again until it's back)
        Diagnostics::log ("Audio device \"" + dev->getName() + "\" restarted at " + juce::String (sr) + " Hz, which can't be right: it was probably unplugged. Nothing plays until it's back");
        std::weak_ptr<bool> alive = aliveToken;
        juce::MessageManager::callAsync ([this, alive, name = dev->getName()]
        {
            if (! alive.expired() && onDeviceError)
                onDeviceError (TRANS ("The audio device (DEVICE) stopped answering. Was it unplugged? Plug it back in, or pick another one in SETTINGS").replace ("DEVICE", name));
        });
        return;
    }
    deviceUsable.store (true);
    maxBlock = juce::jlimit (32, 8192, dev->getCurrentBufferSizeSamples());
    graph->setPlayConfigDetails (2, 2, sr, maxBlock);
    graph->prepareToPlay (sr, maxBlock);
    for (auto& c : also)
        if (c.rack != nullptr) { c.rack->setPlayConfigDetails (2, 2, sr, maxBlock); c.rack->prepareToPlay (sr, maxBlock); }
    renderer.prepare (sr);
    if (livePlayer != nullptr) livePlayer->prepare (sr, maxBlock);
    if (liveBass != nullptr) liveBass->prepare (sr, maxBlock);
    {
        const juce::CriticalSection::ScopedLockType dl (drumInstLock);
        if (drumInst != nullptr) drumInst->prepareToPlay (sr, maxBlock);
    }
    limiter.prepare (sr);
    {   // 2.4.6: the drop sounds. Our own sounds, made here.
        dropPos = -1;
        dropSnd = nullptr;
        auto normalise = [] (std::vector<float>& v)
        {
            float peak = 0.0f;
            for (auto x : v) peak = juce::jmax (peak, std::abs (x));
            if (peak > 0) juce::FloatVectorOperations::multiply (v.data(), 0.3f / peak, (int) v.size());   // (about -10 dB)
        };
        {   // Click-in, "latched into place": a bright snap that rings a few plastic-like body modes (about
            // 1.9-2.8 kHz), a quieter latch click 19 ms later, and a faint ring, 150 ms in all
            auto& snd = dropSnds[0];
            snd.assign ((size_t) (sr * 0.15), 0.0f);
            juce::Random rnd (7);
            struct Mode { double f, decay, amp; };
            auto click = [&] (double start, double gain, std::initializer_list<Mode> modes)
            {
                float last = 0.0f;
                for (size_t i = (size_t) (start * sr); i < snd.size(); ++i)
                {
                    const double t = (double) i / sr - start;
                    const float nz = rnd.nextFloat() * 2.0f - 1.0f;
                    double y = (nz - last) * std::exp (-t * 2500.0) * 0.5;   // (noise, differenced: bright)
                    last = nz;
                    for (auto& m : modes)
                        y += m.amp * std::sin (juce::MathConstants<double>::twoPi * m.f * t) * std::exp (-t * m.decay);
                    snd[i] += (float) (gain * y * std::min (1.0, t * 8000.0));
                }
            };
            click (0.0,   1.0,  { { 2410, 8, 0.02 }, { 2380, 180, 0.30 }, { 1960, 260, 0.18 }, { 2760, 320, 0.14 } });
            click (0.019, 0.22, { { 2450, 220, 0.30 }, { 1850, 300, 0.15 } });
            normalise (snd);
        }
        {   // Chirp: a crisp snap, a short high ping, then two quick rising notes (E6, B6), 160 ms in all
            auto& snd = dropSnds[1];
            snd.assign ((size_t) (sr * 0.16), 0.0f);
            juce::Random rnd (7);
            float last = 0.0f;
            auto note = [&] (double f, double start, double len, double gain, double t)
            {
                const double u = t - start;
                if (u < 0 || u > len) return 0.0;
                const double env = std::min (1.0, u * 400.0) * std::exp (-u * 38.0);
                return (std::sin (juce::MathConstants<double>::twoPi * f * u) + 0.15 * std::sin (juce::MathConstants<double>::twoPi * 2.0 * f * u)) * env * gain;
            };
            for (size_t i = 0; i < snd.size(); ++i)
            {
                const double t = (double) i / sr;
                const float nz = rnd.nextFloat() * 2.0f - 1.0f;
                const double snap = (nz - last) * std::exp (-t * 1800.0) * 0.35;
                last = nz;
                const double ping = std::sin (juce::MathConstants<double>::twoPi * 2200.0 * t) * std::exp (-t * 260.0) * 0.18;
                snd[i] = (float) (snap + ping + note (1318.5, 0.018, 0.08, 0.13, t) + note (1975.5, 0.052, 0.10, 0.12, t));
            }
            normalise (snd);
        }
    }
    deviceLatency.store (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples());
    deviceRunning.store (true);
    const bool changed = std::abs (sampleRate.load() - sr) > 0.5;
    sampleRate.store (sr);
    clockSamples.store (0); clockFirstMs.store (0.0);
    // (these run later, on the message thread: not once the engine is gone)
    std::weak_ptr<bool> alive = aliveToken;
    juce::MessageManager::callAsync ([this, alive] { if (alive.expired()) return; clockChecked = false; clockFromMs = 0.0; clockFromSamples = 0; clockSuspect = 0.0; });
    if (changed)
        juce::MessageManager::callAsync ([this, alive] { if (! alive.expired()) projectChanged(); });
}

void AudioEngine::audioDeviceStopped() { deviceRunning.store (false); }

void AudioEngine::audioDeviceError (const juce::String& e)
{
    deviceRunning.store (false);
    std::weak_ptr<bool> alive = aliveToken;
    juce::MessageManager::callAsync ([this, alive, e] { if (! alive.expired() && onDeviceError) onDeviceError (e); });
}

std::vector<float> AudioEngine::calibrationClick (double sr)
{
    // a short burst at 2 kHz (about 1.3 ms): sharp enough to time, and it survives a headphone and a cable
    const int len = juce::jmax (16, (int) std::lround (sr * 0.00133));
    std::vector<float> c ((size_t) len);
    for (int i = 0; i < len; ++i)
        c[(size_t) i] = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 2000.0f * (float) i / (float) sr)
                      * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (len - 1)));
    return c;
}

bool AudioEngine::startCalibration()
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr || ! dev->isOpen() || sampleRate.load() <= 0) return false;
    stop();
    calActive.store (false); calDone.store (false);
    const double sr = sampleRate.load();
    calSr = sr;
    calReported = deviceLatency.load();
    calClick = calibrationClick (sr);
    calAt.clear();
    const int gap = (int) std::lround (sr * 0.4);   // (an echo from the room dies away before the next)
    for (int k = 0; k < calClicks; ++k) calAt.push_back ((int) std::lround (sr * 0.3) + k * gap);
    calBuf.setSize (1, calAt.back() + gap + (int) std::lround (sr * 0.3));
    calBuf.clear();
    calPos = 0;
    calActive.store (true);
    return true;
}

AudioEngine::Calibration AudioEngine::finishCalibration()
{
    calDone.store (false);
    return analyseCalibration (calBuf.getReadPointer (0), calBuf.getNumSamples(), calAt, calClick, calSr, calReported);
}

AudioEngine::Calibration AudioEngine::analyseCalibration (const float* rec, int len, const std::vector<int>& clickAt, const std::vector<float>& click,
                                                          double sr, int reported)
{
    Calibration c;
    c.reported = reported;
    c.sent = (int) clickAt.size();
    const int maxLag = (int) std::lround (sr * 0.25), cl = (int) click.size();
    std::vector<int> found;
    std::vector<double> corr ((size_t) maxLag);
    for (int k : clickAt)
    {
        // how well the click matches what came in, at each delay (either way up: a headphone can flip it)
        for (int lag = 0; lag < maxLag; ++lag)
        {
            double s = 0;
            const int from = k + lag;
            if (from + cl > len) { corr[(size_t) lag] = 0; continue; }
            for (int i = 0; i < cl; ++i) s += (double) rec[from + i] * click[(size_t) i];
            corr[(size_t) lag] = std::abs (s);
        }
        const auto best = (int) (std::max_element (corr.begin(), corr.end()) - corr.begin());
        auto sorted = corr;
        std::nth_element (sorted.begin(), sorted.begin() + maxLag / 2, sorted.end());
        const double floor = sorted[(size_t) maxLag / 2];
        // a click, not noise: well above the rest of the window, and not lost in silence
        if (corr[(size_t) best] > 1.0e-4 && corr[(size_t) best] > 8.0 * juce::jmax (floor, 1.0e-9)) found.push_back (best);
    }
    if (found.size() < 3)
    {
        c.why = found.empty() ? "No clicks came back in. Check the cable goes from an output to the guitar input, and that the input level isn't all the way down."
                              : "Only " + juce::String ((int) found.size()) + " of " + juce::String (c.sent) + " clicks came back clearly. Turn the output up a little, or use a cable instead of a headphone.";
        return c;
    }
    auto sorted = found;
    std::sort (sorted.begin(), sorted.end());
    const int median = sorted[sorted.size() / 2];
    const int tol = juce::jmax (2, (int) std::lround (sr * 0.001));   // the clicks must agree to 1 ms
    std::vector<int> agree;
    for (int d : found) if (std::abs (d - median) <= tol) agree.push_back (d);
    c.heard = (int) agree.size();
    if (c.heard * 4 < c.sent * 3)
    {
        c.why = "The clicks came back at different times (" + juce::String (c.heard) + " of " + juce::String (c.sent) + " agreed). Keep things still and try again, or use a cable.";
        return c;
    }
    std::sort (agree.begin(), agree.end());
    c.measured = agree[agree.size() / 2];
    c.offsetMs = (int) std::lround ((c.measured - reported) * 1000.0 / sr);
    c.ok = true;
    return c;
}

int AudioEngine::roundTripLatency() const
{
    // The guitar goes through the rack and then each plugin in turn, so their delays simply add up.
    // (Counted here rather than asking the graph, which only re-reads them when it rebuilds.)
    int lat = deviceLatency.load() + (rackProc != nullptr ? rackProc->latencyNow() : 0);
    for (auto& s : slots)
        if (! s.bypassed && s.node != nullptr)
            if (auto* p = s.node->getProcessor(); p->getTotalNumInputChannels() > 0 && p->getTotalNumOutputChannels() > 0)
                lat += p->getLatencySamples();
    return lat;
}

juce::String AudioEngine::latencyReport (int extraOffsetMs, juce::AudioIODevice* device)
{
    juce::String r ("Latency:\n");
    auto* dev = device != nullptr ? device : deviceManager.getCurrentAudioDevice();
    if (dev == nullptr) return r + "  no audio device open\n";
    if (dev->getCurrentSampleRate() < 8000.0)   // 2.4.6: an unplugged device reports 0 Hz (no sense in milliseconds)
        return r + "  the device reports " + juce::String (dev->getCurrentSampleRate()) + " Hz: it isn't really running (unplugged?)\n";
    const double sr = dev->getCurrentSampleRate();
    auto ms = [sr] (int samples) { return juce::String (samples * 1000.0 / sr, 1) + " ms"; };
    auto part = [&] (int samples) { return juce::String (samples) + " samples (" + ms (samples) + ")"; };
    const auto type = dev->getTypeName();
    const int in = dev->getInputLatencyInSamples(), out = dev->getOutputLatencyInSamples(), buffer = dev->getCurrentBufferSizeSamples();
    r << "  driver (" << type << ", \"" << dev->getName() << "\"): input " << part (in) << " + output " << part (out)
      << "; buffer " << part (buffer) << " at " << juce::String ((int) sr) << " Hz\n";
    const int rack = rackProc != nullptr ? rackProc->latencyNow() : 0;
    r << "  amp rack: " << part (rack) << "\n";
    int plugins = 0;
    juce::StringArray rows;
    for (auto& s : slots)
    {
        if (s.node == nullptr) continue;
        auto* p = s.node->getProcessor();
        const bool inLine = p->getTotalNumInputChannels() > 0 && p->getTotalNumOutputChannels() > 0;
        const int l = p->getLatencySamples();
        if (! s.bypassed && inLine) plugins += l;
        rows.add ("    " + s.desc.name + " (" + s.desc.pluginFormatName + "): " + part (l)
                  + (s.bypassed ? ", bypassed (not counted)" : ! inLine ? ", not in the guitar's path (not counted)" : ""));
    }
    r << "  plugins: " << (rows.isEmpty() ? juce::String ("none") : part (plugins)) << "\n";
    if (! rows.isEmpty()) r << rows.joinIntoString ("\n") << "\n";
    const int heard = in + out + rack + plugins;
    const int moved = juce::jmax (0, roundTripLatency() + (int) std::lround (extraOffsetMs * sr / 1000.0));
    r << "  you hear yourself about " << ms (heard) << " after you play (driver + amp rack + plugins, as reported)\n";
    r << "  takes are moved " << ms (moved) << " earlier: the round trip " << ms (roundTripLatency()) << ", "
      << (extraOffsetMs >= 0 ? "+" : "") << extraOffsetMs << " ms extra offset\n";
    // what to look at first
    juce::StringArray hints;
    if (type.containsIgnoreCase ("DirectSound"))
        hints.add ("DirectSound is the slowest Windows driver: the interface's ASIO driver or Windows Audio (Exclusive Mode) is much lower");
    else if (type.containsIgnoreCase ("Windows Audio") && ! type.containsIgnoreCase ("Exclusive") && ! type.containsIgnoreCase ("Low Latency"))
        hints.add ("Windows Audio (shared mode) adds delay that the driver doesn't report: the interface's ASIO driver or Windows Audio (Exclusive Mode) is lower");
    if (buffer >= 512) hints.add ("the buffer is large (" + juce::String (buffer) + " samples): 128 or 256 is usual for playing live");
    if (std::abs (extraOffsetMs) >= 20)
        hints.add ("the extra offset is large (" + juce::String (extraOffsetMs) + " ms): takes land that much " + (extraOffsetMs < 0 ? "later" : "earlier") + " than the driver's numbers say");
    if (plugins + rack > (int) (0.010 * sr)) hints.add ("the amp rack and plugins add " + ms (plugins + rack) + " to what you hear");
    if (dev->getXRunCount() > 0) hints.add (juce::String (dev->getXRunCount()) + " dropouts so far: the buffer may be too small for this computer");
    for (auto& h : hints) r << "  ! " << h << "\n";
    return r;
}

juce::StringArray AudioEngine::activeInputNames()
{
    if (inputNamesForTesting) return inputNamesForTesting();
    juce::StringArray out;
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        auto names = dev->getInputChannelNames();
        auto bits = dev->getActiveInputChannels();
        for (int i = 0; i < names.size(); ++i) if (bits[i]) out.add (names[i]);
    }
    return out;
}

int AudioEngine::readTuner (float* dest, int max)
{
    const auto scope = tunerFifo.read (juce::jmin (max, tunerFifo.getNumReady()));
    int n = 0;
    for (int i = 0; i < scope.blockSize1; ++i) dest[n++] = tunerData[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i) dest[n++] = tunerData[(size_t) (scope.startIndex2 + i)];
    return n;
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    raiseAudioThread();   // (Windows, once per thread: Pro Audio priority, no power throttling; see PowerThrottling.h)
    if (! deviceUsable.load (std::memory_order_relaxed))
    {   // 2.4.6: started at a nonsense rate (audioDeviceAboutToStart): silence
        for (int ch = 0; ch < numOut; ++ch) if (out[ch] != nullptr) juce::FloatVectorOperations::clear (out[ch], n);
        return;
    }
    // the device's real speed: count samples from its first callback on (checked in timerCallback)
    if (clockFirstMs.load (std::memory_order_relaxed) == 0.0) clockFirstMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
    else clockSamples.fetch_add (n, std::memory_order_relaxed);
    for (int off = 0; off < n; off += maxBlock)
        processChunk (in, numIn, out, numOut, off, juce::jmin (maxBlock, n - off));
}

void AudioEngine::processChunk (const float* const* in, int numIn, float* const* out, int numOut, int off, int n)
{
    juce::ScopedNoDenormals nd;
    if (calActive.load())
    {   // latency calibration: only the clicks go out, and the input (as it arrives, before any gain) is kept
        const int ch = inputChannel.load();
        const float* a = numIn > 0 ? in[juce::jlimit (0, numIn - 1, ch < 0 ? 0 : ch)] : nullptr;
        const int len = calBuf.getNumSamples();
        float* rec = calBuf.getWritePointer (0);
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 at = calPos + i;
            float v = 0.0f;
            for (int k : calAt)
                if (at >= k && at < k + (juce::int64) calClick.size()) v = calClick[(size_t) (at - k)];
            for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) out[c][off + i] = v;
            if (at < len) rec[at] = a != nullptr ? a[off + i] : 0.0f;
        }
        calPos += n;
        if (calPos >= len) { calActive.store (false); calDone.store (true); }
        return;
    }
    float* f0 = fx.getWritePointer (0);
    float* f1 = fx.getWritePointer (1);

    // ---- input
    float pk = 0;
    if (inputOn.load() && numIn > 0)
    {
        const int own = armedInput.load();   // (2.4.6: the armed layer's, if one was chosen for it: silent if it isn't on)
        const int ch = own != LayerMix::defaultInput ? own : inputChannel.load();
        const float* a = nullptr; const float* b = nullptr;
        if (ch < 0 && numIn > 1) { a = in[0]; b = in[1]; }
        else if (own == LayerMix::defaultInput || ch < numIn) a = in[juce::jlimit (0, numIn - 1, ch < 0 ? 0 : ch)];
        const float g = inputGain.load();
        for (int i = 0; i < n; ++i)
        {
            float v = a ? (b ? (a[off + i] + b[off + i]) * 0.5f : a[off + i]) : 0.0f;
            v *= g;
            f0[i] = v;
            pk = juce::jmax (pk, std::abs (v));
        }
        const auto scope = tunerFifo.write (juce::jmin (n, tunerFifo.getFreeSpace()));
        for (int i = 0; i < scope.blockSize1; ++i) tunerData[(size_t) (scope.startIndex1 + i)] = f0[i];
        for (int i = 0; i < scope.blockSize2; ++i) tunerData[(size_t) (scope.startIndex2 + i)] = f0[scope.blockSize1 + i];
    }
    else juce::FloatVectorOperations::clear (f0, n);
    if (pk > inPeak.load()) inPeak.store (pk);
    // ---- playback (first, so HEAR IT can feed a layer's dry guitar to the rack in place of the input)
    drumMidi.clear();
    float* L = mix.getWritePointer (0);
    float* R = mix.getWritePointer (1);
    juce::FloatVectorOperations::clear (L, n);
    juce::FloatVectorOperations::clear (R, n);
    float* pv = previewIn.getWritePointer (0);
    juce::FloatVectorOperations::clear (pv, n);
    const int preview = recActive.load() ? -1 : reampTrack.load();
    // ---- amp rack + plugins
    auto playRack = [&]
    {
        juce::FloatVectorOperations::copy (dryIn.getWritePointer (0), f0, n);
        juce::FloatVectorOperations::copy (f1, f0, n);
        juce::AudioBuffer<float> view (fx.getArrayOfWritePointers(), 2, n);
        midi.clear();
        graph->processBlock (view, midi);
    };
    // Monitoring through a layer with FX or plugins of its own (setMonitorLayer): the guitar goes through the rack
    // first then, so the renderer can take it through them.
    bool live = monitor.load() && inputOn.load() && ! (preview >= 0 && playing.load());
    if (live)
    {
        const juce::SpinLock::ScopedLockType sl (snapLock);
        live = snap != nullptr && SongRenderer::hasLiveChain (*snap);
    }
    if (live) playRack();
    // ---- 2.4.6: the other inputs that record along (setAlsoInputs), each through an AMP RACK of its own. Then you hear
    // them like your own: through the FX and plugins of their own layers if those have any on, or straight (below).
    std::array<bool, maxAlso> alsoOn {}, alsoLive {}, alsoHeard {};
    for (size_t k = 0; k < also.size(); ++k)
    {
        auto& c = also[k];
        if (! c.on.load()) continue;
        alsoOn[k] = true;
        float* a0 = c.io.getWritePointer (0); float* a1 = c.io.getWritePointer (1); float* ad = c.io.getWritePointer (2);
        const int ch = c.input.load();
        const int from = juce::jmax (0, ch);
        if (inputOn.load() && from < numIn && in[from] != nullptr)
        {
            const bool mixed = ch < 0 && numIn > 1 && in[1] != nullptr;   // (the mix of the first two)
            juce::FloatVectorOperations::copyWithMultiply (a0, in[from] + off, inputGain.load() * (mixed ? 0.5f : 1.0f), n);
            if (mixed) juce::FloatVectorOperations::addWithMultiply (a0, in[1] + off, inputGain.load() * 0.5f, n);
            if (const float apk = c.io.getMagnitude (0, 0, n); apk > c.peak.load()) c.peak.store (apk);
        }
        else juce::FloatVectorOperations::clear (a0, n);
        juce::FloatVectorOperations::copy (ad, a0, n);
        juce::FloatVectorOperations::copy (a1, a0, n);
        juce::AudioBuffer<float> view (c.io.getArrayOfWritePointers(), 2, n);
        midi.clear();
        c.rack->processBlock (view, midi);
    }
    if (monitor.load() && inputOn.load() && (alsoOn[0] || alsoOn[1]))
    {
        const juce::SpinLock::ScopedLockType sl (snapLock);
        for (size_t k = 0; k < also.size(); ++k)
            alsoLive[k] = alsoOn[k] && snap != nullptr && SongRenderer::hasLiveChain (*snap, snap->liveAlso[k].load());
    }
    const bool anyAlsoLive = alsoLive[0] || alsoLive[1];
    auto alsoToRenderer = [&]
    {
        for (size_t k = 0; k < also.size(); ++k)
            if (alsoLive[k]) { renderer.alsoL[k] = also[k].io.getReadPointer (0); renderer.alsoR[k] = also[k].io.getReadPointer (1); alsoHeard[k] = true; }
    };
    bool liveHeard = false, rendered = false;
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        if (playing.load() || ringOut)   // (ringOut, 2.4.6: the song is over, and its last notes, echoes and reverb die away)
        {
            std::shared_ptr<Snapshot> s;
            { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
            if (s)
            {
                renderer.clickGain = clickLevel.load();
                renderer.countOnSticks = countSticks.load();
                renderer.previewTrack = preview;
                renderer.dryOut = pv;
                renderer.dryLead = rackLatencyNow.load();
                if (live) { renderer.liveL = f0; renderer.liveR = f1; liveHeard = true; }
                alsoToRenderer();
                rendered = true;
                for (size_t k = 0; k < also.size(); ++k)   // (the layers that record along are silent too)
                    renderer.muteAlso[k] = recActive.load() && also[k].recording ? also[k].recTrack : -1;
                renderer.render (*s, transport, L, R, n, recActive.load() ? recMuted.load() : -1, true);
                renderer.previewTrack = -1; renderer.dryOut = nullptr;
                renderer.liveL = renderer.liveR = nullptr;
                renderer.alsoL = renderer.alsoR = { nullptr, nullptr };
                // tempo-synced effects follow the riff that's playing
                const int cur = transport.curRiff >= 0 ? transport.curRiff : transport.prevRiff;
                if (cur >= 0 && cur < (int) s->riffs.size() && s->riffs[(size_t) cur].tempo != rackTempo)
                {
                    rackTempo = s->riffs[(size_t) cur].tempo; rackProc->setTempo (rackTempo);
                    for (auto& c : also) if (c.on.load()) c.rack->setTempo (rackTempo);
                }
                // ...and so does the guitar's tone (AMP RACK tones are per riff)
                if (cur >= 0 && cur < (int) s->riffs.size() && cur != rackRiffIdx)
                {
                    rackRiffIdx = cur; const auto& rr = s->riffs[(size_t) cur]; rackProc->setSettings (rr.rack, rr.rackPlan, rr.rackAmpsOn); rackFollowsPlayback.store (true);
                    for (auto& c : also) if (c.on.load()) c.rack->setSettings (rr.rack, rr.rackPlan, rr.rackAmpsOn);
                }
                if (transport.ended && transport.mode != PlayMode::recordOnce) 
                {
                    if (! ringOut) { playing.store (false); transportEnded.store (true); ringOut = true; ringAge = ringQuiet = 0; }
                    const double rate = s->sr, end = SongRenderer::maxRing * rate, fade = rate;
                    const float peak = juce::jmax (mix.getMagnitude (0, 0, n), mix.getMagnitude (1, 0, n));
                    if (! live && ! anyAlsoLive && (double) (ringAge + n) > end - fade)
                    {
                        auto level = [&] (juce::int64 at) { return (float) juce::jlimit (0.0, 1.0, (end - (double) at) / fade); };
                        for (int c = 0; c < 2; ++c) mix.applyGainRamp (c, 0, n, level (ringAge), level (ringAge + n));
                    }
                    ringAge += n;
                    ringQuiet = peak < 1.0e-4f ? ringQuiet + n : 0;   // (-80 dB; two seconds of it, for MASTER FX's longest echo)
                    if ((ringQuiet > (juce::int64) (2.2 * rate) && ! renderer.ringing()) || (double) ringAge >= end) ringOut = false;
                }
            }
        }
        else if (live || anyAlsoLive)
        {
            std::shared_ptr<Snapshot> s;
            { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
            if (s)
            {
                if (live) { renderer.liveL = f0; renderer.liveR = f1; liveHeard = true; }
                alsoToRenderer();
                renderer.renderLive (*s, L, R, n);
                renderer.liveL = renderer.liveR = nullptr;
                renderer.alsoL = renderer.alsoR = { nullptr, nullptr };
            }
        }
    }
    const bool previewing = ! live && preview >= 0 && playing.load();
    if (previewing) juce::FloatVectorOperations::copy (f0, pv, n);   // the layer's dry guitar, not the input
    if (! live) playRack();

    // ---- monitoring (HEAR IT is heard whether or not the input is monitored)
    // (through a layer's FX and plugins it's in the mix already)
    if (((monitor.load() && inputOn.load()) || previewing) && ! liveHeard)
    {
        juce::FloatVectorOperations::add (L, f0, n);
        juce::FloatVectorOperations::add (R, f1, n);
    }

    // (2.4.6: the other inputs too)
    for (size_t k = 0; k < also.size(); ++k)
        if (alsoOn[k] && ! alsoHeard[k] && monitor.load() && inputOn.load())
        {
            juce::FloatVectorOperations::add (L, also[k].io.getReadPointer (0), n);
            juce::FloatVectorOperations::add (R, also[k].io.getReadPointer (1), n);
        }

    // ---- recording: the guitar after the rack and plugins (channels 0-1), and before them (channel 2)
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        const float* d = dryIn.getReadPointer (0);
        if (recActive.load() && recLoop)
        {
            const int cap = recBuffer.getNumSamples();
            const juce::int64 at = recWritten.load();
            const int from = (int) (at % cap), first = std::min (n, cap - from);
            recBuffer.copyFrom (0, from, f0, first); recBuffer.copyFrom (1, from, f1, first); recBuffer.copyFrom (2, from, d, first);
            if (n > first)
            {
                recBuffer.copyFrom (0, 0, f0 + first, n - first); recBuffer.copyFrom (1, 0, f1 + first, n - first);
                recBuffer.copyFrom (2, 0, d + first, n - first);
            }
            recWritten.store (at + n);
            writeRecordingFiles (f0, f1, d, n);
        }
        else if (recActive.load())
        {
            const int m = (int) std::min<juce::int64> (n, recBuffer.getNumSamples() - recPos);
            if (m > 0) { recBuffer.copyFrom (0, (int) recPos, f0, m); recBuffer.copyFrom (1, (int) recPos, f1, m); recBuffer.copyFrom (2, (int) recPos, d, m); }
            for (auto& c : also)   // 2.4.6: the layers that record along, each into a buffer of its own
            {
                const int k = c.recording && c.on.load() ? (int) std::min<juce::int64> (n, c.rec.getNumSamples() - recPos) : 0;
                for (int chn = 0; chn < 3 && k > 0; ++chn) c.rec.copyFrom (chn, (int) recPos, c.io.getReadPointer (chn), k);
            }
            writeRecordingFiles (f0, f1, d, n);
            recPos += n;
            if (recPos >= recTarget) { recActive.store (false); recDone.store (true); playing.store (false); transportEnded.store (true); }
        }
    }
    // ---- drum instrument plugin (the renderer put the drum hits into drumMidi)
    if (drumInstReady.load())
    {
        if (! playing.load() && ! rendered) { const juce::SpinLock::ScopedLockType tl (transportLock); renderer.idle (n); }
        const juce::CriticalSection::ScopedTryLockType dl (drumInstLock);
        if (dl.isLocked() && drumInst != nullptr)
        {
            if (drumAllOff.exchange (false))
                for (int ch = 1; ch <= 16; ++ch) drumMidi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
            // TEST button: kick, then snare, then closed hi-hat, a quarter second apart
            if (const int step = drumTest.load(); step > 0)
            {
                std::shared_ptr<Snapshot> s;
                { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
                const double sr = sampleRate.load();
                if (step == 1) drumTestAt = 0;
                if (s != nullptr && drumTestAt <= 0)
                {
                    const int lanes[] = { Lane::kick, Lane::snare, Lane::chh };
                    renderer.audition (*s, lanes[step - 1]);
                    drumTest.store (step < 3 ? step + 1 : 0);
                    drumTestAt = (juce::int64) (sr * 0.25);
                }
                drumTestAt -= n;
            }
            addPluginOutput (*drumInst, drumScratch, drumMidi, L, R, n, renderer.pluginGain);
        }
    }
    if (playing.load())
    {   // 2.4.5: the reference track (A/B)
        std::shared_ptr<const juce::AudioBuffer<float>> ra;
        double rr = 0;
        { const juce::SpinLock::ScopedLockType l (refLock); ra = refAudio; rr = refRate; }
        if (ra != nullptr)
        {
            if (refRestart.exchange (false)) refPos = refStartSec.load() * rr;
            const double step = rr / juce::jmax (1.0, sampleRate.load());
            if (refOn.load() && ! recActive.load())
            {
                const int len = ra->getNumSamples();
                const float g = refGain.load();
                const float* a = ra->getReadPointer (0);
                const float* b = ra->getReadPointer (juce::jmin (1, ra->getNumChannels() - 1));
                for (int i = 0; i < n; ++i)
                {
                    const double at = refPos + i * step;
                    const int k = (int) at;
                    if (k + 1 >= len) { L[i] = R[i] = 0.0f; continue; }
                    const float f = (float) (at - k);
                    L[i] = (a[k] + (a[k + 1] - a[k]) * f) * g;
                    R[i] = (b[k] + (b[k + 1] - b[k]) * f) * g;
                }
            }
            refPos += n * step;
        }
    }
    if (masterMute.load()) { juce::FloatVectorOperations::clear (L, n); juce::FloatVectorOperations::clear (R, n); }
    else
    {
        const float mg = masterGain.load();
        juce::FloatVectorOperations::multiply (L, mg, n);
        juce::FloatVectorOperations::multiply (R, mg, n);
    }

    if (const int go = dropGo.exchange (-1); go >= 0) { dropSnd = &dropSnds[go]; dropPos = 0; }
    if (dropPos >= 0 && dropSnd != nullptr)
    {   // 2.4.6: the drop sound, after the master volume (so MUTE quiets it too)
        const auto& snd = *dropSnd;
        const int k = juce::jmin (n, (int) snd.size() - dropPos);
        if (k > 0 && ! masterMute.load())
        {
            juce::FloatVectorOperations::add (L, snd.data() + dropPos, k);
            juce::FloatVectorOperations::add (R, snd.data() + dropPos, k);
        }
        dropPos = k > 0 && dropPos + k < (int) snd.size() ? dropPos + k : -1;
    }
    limiter.process (L, R, n);   // peaks over -1 dB only (see PeakLimiter.h)

    float pl = 0, pr = 0, sl = 0, sr = 0;
    for (int i = 0; i < n; ++i) { pl = juce::jmax (pl, std::abs (L[i])); pr = juce::jmax (pr, std::abs (R[i])); sl += L[i] * L[i]; sr += R[i] * R[i]; }
    // (added, not stored: the meter takes the sums away from the message thread at any moment)
    auto addTo = [] (std::atomic<float>& a, float v) { float was = a.load (std::memory_order_relaxed); while (! a.compare_exchange_weak (was, was + v, std::memory_order_relaxed)) {} };
    addTo (outSquaresL, sl); addTo (outSquaresR, sr); outSquaresN.fetch_add (n, std::memory_order_relaxed);
    if (pl > outPeakL.load()) outPeakL.store (pl);
    if (pr > outPeakR.load()) outPeakR.store (pr);
    const float opk = juce::jmax (pl, pr);
    if (opk > outPeak.load()) outPeak.store (opk);

    for (int c = 0; c < numOut; ++c)
    {
        if (! out[c]) continue;
        if (numOut == 1) for (int i = 0; i < n; ++i) out[c][off + i] = (L[i] + R[i]) * 0.5f;
        else if (c < 2) juce::FloatVectorOperations::copy (out[c] + off, c == 0 ? L : R, n);
        else juce::FloatVectorOperations::clear (out[c] + off, n);
    }
}

// ---------------------------------------------------------------- plugins
static void preferStereo (juce::AudioPluginInstance& p)
{
    p.enableAllBuses();
    auto layout = p.getBusesLayout();
    if (layout.inputBuses.size() > 0) layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (p.checkBusesLayoutSupported (layout)) p.setBusesLayout (layout);
}

juce::AudioPluginInstance* AudioEngine::plugin (int i)
{
    if (i < 0 || i >= (int) slots.size()) return nullptr;
    return dynamic_cast<juce::AudioPluginInstance*> (slots[(size_t) i].node->getProcessor());
}

void AudioEngine::rewire()
{
    for (auto& c : graph->getConnections()) graph->removeConnection (c, Graph::UpdateKind::none);
    std::vector<Graph::Node*> chain { inNode.get(), rackNode.get() };
    for (auto& s : slots)
    {
        auto* p = s.node->getProcessor();
        if (! s.bypassed && p->getTotalNumInputChannels() > 0 && p->getTotalNumOutputChannels() > 0) chain.push_back (s.node.get());
    }
    chain.push_back (outNode.get());
    for (size_t i = 0; i + 1 < chain.size(); ++i)
    {
        auto* a = chain[i]; auto* b = chain[i + 1];
        const int outs = a->getProcessor()->getTotalNumOutputChannels();
        const int ins = b->getProcessor()->getTotalNumInputChannels();
        if (outs == 0 || ins == 0) continue;
        for (int d = 0; d < juce::jmin (2, ins); ++d)
            graph->addConnection ({ { a->nodeID, juce::jmin (d, outs - 1) }, { b->nodeID, d } }, Graph::UpdateKind::none);
    }
    graph->rebuild();
}

// 2.4.5: a song's plugins are looked up in this computer's plugin list (PluginScan::findInList)
static juce::String notInList (const juce::String& name)
{
    return "Couldn't load " + name + ": it isn't in your plugin list. If it's installed, scan for plugins, then open the song again";
}

void AudioEngine::addPlugin (const juce::PluginDescription& desc, std::function<void (juce::String)> done)
{
    formatManager.createPluginInstanceAsync (desc, sampleRate.load(), maxBlock,
        [this, desc, done, generation = chainGeneration] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (generation != chainGeneration) return;   // another song was opened meanwhile
            if (! inst) { done (err.isNotEmpty() ? err : juce::String ("Couldn't load ") + desc.name); return; }
            preferStereo (*inst);
            auto node = graph->addNode (std::move (inst));
            slots.push_back ({ node, false, desc, newId() });
            rewire();
            if (onPluginsChanged) onPluginsChanged();
            done ({});
        });
}

void AudioEngine::removePlugin (int i)
{
    if (i < 0 || i >= (int) slots.size()) return;
    auto node = slots[(size_t) i].node;
    slots.erase (slots.begin() + i);
    graph->removeNode (node.get());
    rewire();
    if (onPluginsChanged) onPluginsChanged();
}

void AudioEngine::movePlugin (int from, int to)
{
    if (from < 0 || to < 0 || from >= (int) slots.size() || to >= (int) slots.size()) return;
    std::swap (slots[(size_t) from], slots[(size_t) to]);
    rewire();
    if (onPluginsChanged) onPluginsChanged();
}

std::vector<PluginRef> AudioEngine::pluginChain() const
{
    std::vector<PluginRef> chain;
    for (auto& s : slots) chain.push_back ({ s.uid, s.desc.name, s.bypassed });
    return chain;
}

PluginSlotState AudioEngine::pluginState (int i)
{
    PluginSlotState st;
    if (i < 0 || i >= (int) slots.size()) return st;
    auto& s = slots[(size_t) i];
    if (auto xml = s.desc.createXml()) st.descriptionXml = xml->toString (juce::XmlElement::TextFormat().singleLine());
    st.name = s.desc.name;
    juce::MemoryBlock mb;
    s.node->getProcessor()->getStateInformation (mb);
    st.stateBase64 = mb.toBase64Encoding();
    st.bypassed = s.bypassed;
    st.uid = s.uid;
    return st;
}

void AudioEngine::insertPlugin (const PluginSlotState& st, int index, std::function<void (juce::String)> done)
{
    juce::PluginDescription d;
    auto xml = juce::parseXML (st.descriptionXml);
    if (! xml || ! d.loadFromXml (*xml)) { if (done) done ("Couldn't load " + st.name); return; }
    if (! PluginScan::findInList (knownPlugins, d)) { if (done) done (notInList (st.name)); return; }
    std::weak_ptr<bool> alive = aliveToken;
    formatManager.createPluginInstanceAsync (d, sampleRate.load(), maxBlock,
        [this, alive, st, d, index, done, generation = chainGeneration] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (alive.expired() || generation != chainGeneration) return;
            if (! inst) { if (done) done ("Couldn't load " + st.name + (err.isNotEmpty() ? ": " + err : juce::String())); return; }
            preferStereo (*inst);
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (st.stateBase64) && mb.getSize() > 0) inst->setStateInformation (mb.getData(), (int) mb.getSize());
            auto node = graph->addNode (std::move (inst));
            slots.insert (slots.begin() + juce::jlimit (0, (int) slots.size(), index), { node, st.bypassed, d, st.uid });
            rewire();
            if (onPluginsChanged) onPluginsChanged();
            if (done) done ({});
        });
}

void AudioEngine::arrangePlugins (const std::vector<PluginRef>& order)
{
    std::vector<Slot> arranged;
    for (auto& ref : order)
    {
        auto it = std::find_if (slots.begin(), slots.end(), [&] (auto& s) { return s.uid == ref.uid; });
        if (it == slots.end()) continue;   // (not loaded)
        it->bypassed = ref.bypassed;
        arranged.push_back (std::move (*it));
        slots.erase (it);
    }
    for (auto& s : slots) arranged.push_back (std::move (s));
    slots = std::move (arranged);
    rewire();
    if (onPluginsChanged) onPluginsChanged();
}

void AudioEngine::setPluginBypassed (int i, bool b)
{
    if (i < 0 || i >= (int) slots.size()) return;
    slots[(size_t) i].bypassed = b;
    rewire();
}

void AudioEngine::storePluginStates()
{
    if (! project) return;
    if (drumInst != nullptr && project->drumKit == Kits::pluginKit)
    {
        juce::MemoryBlock mb;
        drumInst->getStateInformation (mb);
        project->drumPlugin.stateBase64 = mb.toBase64Encoding();
    }
    project->plugins.clear();
    for (int i = 0; i < (int) slots.size(); ++i) project->plugins.push_back (pluginState (i));
    storeLayerPluginStates();
}

// ---------------------------------------------------------------- each layer's own plugins
void AudioEngine::prepareLayerPlugin (juce::AudioPluginInstance& p, double sr, int block)
{
    preferStereo (p);
    p.setNonRealtime (false);
    p.prepareToPlay (sr, block);
}

juce::AudioPluginInstance* AudioEngine::layerPlugin (const juce::String& uid)
{
    const auto it = layerPlugs.find (uid);
    return it != layerPlugs.end() ? it->second.get() : nullptr;
}

juce::String AudioEngine::layerPluginProblem (const juce::String& uid) const
{
    const auto it = layerPlugProblems.find (uid);
    return it != layerPlugProblems.end() ? it->second : juce::String();
}

PluginSlotState AudioEngine::layerPluginState (const PluginSlotState& s)
{
    auto out = s;
    if (auto* p = layerPlugin (s.uid))
    {
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        out.stateBase64 = mb.toBase64Encoding();
    }
    return out;
}

void AudioEngine::storeLayerPluginStates()
{
    if (! project) return;
    for (auto& r : project->riffs)
        r.forEachPluginList ([this] (std::vector<PluginSlotState>& list)
        {
            for (auto& ps : list)
                if (layerPlugin (ps.uid) != nullptr) ps.stateBase64 = layerPluginState (ps).stateBase64;
        });
}

// Loads what the song's layers have and isn't loaded yet, and lets go of what no layer has any more.
// A plugin's instance plays one layer only: a layer that was copied (DUPLICATE, copy to a riff, a loop take)
// gets an instance of its own, starting from the same settings.
void AudioEngine::syncLayerPlugins()
{
    if (! project) return;
    const double sr = sampleRate.load();
    if (! layerPlugs.empty() && (std::abs (layerPlugSr - sr) > 0.5 || layerPlugBlock != maxBlock))
    {   // the device's rate or block size changed
        const juce::CriticalSection::ScopedLockType pl (layerPlugLock);
        for (auto& [uid, p] : layerPlugs) prepareLayerPlugin (*p, sr, maxBlock);
    }
    layerPlugSr = sr; layerPlugBlock = maxBlock;

    std::set<juce::String> used;
    std::vector<PluginSlotState*> all;
    for (auto& r : project->riffs)
        r.forEachPluginList ([&all] (std::vector<PluginSlotState>& list) { for (auto& ps : list) all.push_back (&ps); });
    for (auto* each : all)
            {
                auto& ps = *each;
                if (ps.uid.isEmpty() || used.count (ps.uid) > 0)
                {
                    if (layerPlugin (ps.uid) != nullptr) ps.stateBase64 = layerPluginState (ps).stateBase64;
                    ps.uid = newId();
                }
                used.insert (ps.uid);
                if (layerPlugs.count (ps.uid) > 0 || layerPlugsLoading.count (ps.uid) > 0 || layerPlugProblems.count (ps.uid) > 0) continue;
                juce::PluginDescription d;
                auto xml = juce::parseXML (ps.descriptionXml);
                if (! xml || ! d.loadFromXml (*xml)) { layerPlugProblems[ps.uid] = "Couldn't read which plugin " + ps.name + " is"; continue; }
                if (! PluginScan::findInList (knownPlugins, d)) { layerPlugProblems[ps.uid] = notInList (ps.name); continue; }
                auto state = ps.stateBase64;
                if (parkedPlugin)   // (back from undo: with its settings as they were when it left)
                    if (auto* parked = parkedPlugin (ps.uid); parked != nullptr && parked->stateBase64.isNotEmpty()) state = parked->stateBase64;
                layerPlugsLoading.insert (ps.uid);
                layerPlugQueue.push_back ({ ps.uid, ps.name, state, d });   // (they load one at a time: loadNextLayerPlugin)
                ++layerPlugsTotal;
            }
    if (! layerPlugQueue.empty() && ! layerPlugBusy)
    {
        layerPlugBusy = true;
        std::weak_ptr<bool> alive = aliveToken;
        // (not from in here: whoever changed the song finishes first, a song being opened for one)
        juce::Timer::callAfterDelay (1, [this, alive, generation = layerPlugGeneration] { if (! alive.expired() && generation == layerPlugGeneration) loadNextLayerPlugin(); });
    }
    // what no layer has any more (a snapshot still playing it keeps it until it's done with it)
    const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock);
    for (auto it = layerPlugs.begin(); it != layerPlugs.end();)
        if (used.count (it->first) > 0) ++it;
        else { if (onLayerPluginGone) onLayerPluginGone (it->second.get()); it = layerPlugs.erase (it); }
    for (auto it = layerPlugProblems.begin(); it != layerPlugProblems.end();)
        it = used.count (it->first) > 0 ? std::next (it) : layerPlugProblems.erase (it);
}

// The next of the lanes' plugins that are waiting: says so first (onLayerPluginLoad), gives the window a moment
// to show it, then loads it, which holds the window up until it's there.
void AudioEngine::loadNextLayerPlugin()
{
    if (layerPlugQueue.empty())
    {
        layerPlugBusy = false;
        layerPlugsDone = layerPlugsTotal = 0; layerPlugNow = {};
        if (onLayerPluginLoad) onLayerPluginLoad();
        return;
    }
    layerPlugNow = layerPlugQueue.front().name;
    if (onLayerPluginLoad) onLayerPluginLoad();
    std::weak_ptr<bool> alive = aliveToken;
    juce::Timer::callAfterDelay (layerPlugsDone == 0 ? 120 : 30, [this, alive, generation = layerPlugGeneration]
    {
        if (alive.expired() || generation != layerPlugGeneration) return;
        if (layerPlugQueue.empty()) { loadNextLayerPlugin(); return; }
        auto job = std::move (layerPlugQueue.front());
        layerPlugQueue.pop_front();
        formatManager.createPluginInstanceAsync (job.desc, sampleRate.load(), maxBlock,
            [this, alive, uid = job.uid, name = job.name, state = job.state, generation] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
            {
                if (alive.expired() || generation != layerPlugGeneration) return;
                layerPlugsLoading.erase (uid);
                ++layerPlugsDone;
                if (inst == nullptr) layerPlugProblems[uid] = "Couldn't load " + name + (err.isNotEmpty() ? ": " + err : juce::String());
                else
                {
                    juce::MemoryBlock mb;
                    if (state.isNotEmpty() && mb.fromBase64Encoding (state) && mb.getSize() > 0) inst->setStateInformation (mb.getData(), (int) mb.getSize());
                    prepareLayerPlugin (*inst, sampleRate.load(), maxBlock);
                    {
                        const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock);
                        layerPlugs[uid] = std::shared_ptr<juce::AudioPluginInstance> (inst.release());
                    }
                    projectChanged();   // (it plays from the next snapshot on)
                }
                if (onLayerPluginsChanged) onLayerPluginsChanged();
                loadNextLayerPlugin();
            });
    });
}

PluginSlotState AudioEngine::drumPluginState()
{
    auto st = project != nullptr ? project->drumPlugin : PluginSlotState();
    if (drumInst != nullptr && st.uid.isNotEmpty() && drumInstUid == st.uid)   // (else it isn't loaded: as it was saved)
    {
        juce::MemoryBlock mb;
        drumInst->getStateInformation (mb);
        st.stateBase64 = mb.toBase64Encoding();
    }
    return st;
}

void AudioEngine::closePlugins (std::function<void()> then)
{
    if (then) closingThen.push_back (std::move (then));
    if (isClosingPlugins()) return;   // (already closing: then() runs with the rest)
    stop();
    ++chainGeneration; ++drumGeneration; ++layerPlugGeneration;   // (anything still loading was for this song)
    layerPlugsLoading.clear();
    layerPlugQueue.clear();
    if (std::exchange (layerPlugBusy, false))
    {
        layerPlugsDone = layerPlugsTotal = 0; layerPlugNow = {};
        if (onLayerPluginLoad) onLayerPluginLoad();
    }
    // out of the sound, all at once (quick): the amp rack's chain, the drum plugin, the lanes' plugins
    for (auto& s : slots)
    {
        Closing c;
        c.name = s.desc.name;
        c.node = s.node;
        if (graph != nullptr) graph->removeNode (s.node.get());
        closing.push_back (std::move (c));
    }
    if (! slots.empty()) { slots.clear(); rewire(); if (onPluginsChanged) onPluginsChanged(); }
    {
        Closing c;
        {
            const juce::CriticalSection::ScopedLockType dl (drumInstLock);
            drumInstReady.store (false);
            c.own = std::move (drumInst);
            drumInstUid = {};
        }
        if (c.own != nullptr) { c.name = c.own->getName(); closing.push_back (std::move (c)); }
    }
    {
        LayerPluginMap gone;
        {
            const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock);
            gone.swap (layerPlugs);
        }
        for (auto& [uid, inst] : gone)
        {
            if (onLayerPluginGone) onLayerPluginGone (inst.get());
            Closing c;
            c.name = inst->getName();
            c.shared = inst;
            closing.push_back (std::move (c));
        }
        if (! gone.empty() && onLayerPluginsChanged) onLayerPluginsChanged();
    }
    projectChanged();   // (the next snapshot plays none of them)
    closingDone = 0;
    closingTotal = (int) closing.size();
    closeNextPlugin();
}

void AudioEngine::closeNextPlugin()
{
    if (closing.empty())
    {
        closingBusy = false;
        const bool said = closingTotal > 0;
        closingDone = closingTotal = 0;
        if (said && onPluginClose) onPluginClose();
        auto then = std::move (closingThen);
        closingThen.clear();
        for (auto& f : then) if (f) f();
        return;
    }
    closingBusy = true;
    if (onPluginClose) onPluginClose();
    std::weak_ptr<bool> alive = aliveToken;
    juce::Timer::callAfterDelay (closingDone == 0 ? 120 : 30, [this, alive]
    {
        if (alive.expired() || closing.empty()) return;
        auto& c = closing.front();
        // a lane's plugin: older snapshots let go first (the audio thread drops them within a block or two)
        graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [] (auto& p) { return p.use_count() == 1; }), graveyard.end());
        if (c.shared != nullptr && c.shared.use_count() > 1 && ++c.waited < 50)
        {
            juce::Timer::callAfterDelay (10, [this, alive] { if (! alive.expired()) closeNextPlugin(); });
            return;
        }
        {
            auto gone = std::move (closing.front());
            closing.pop_front();
            if (gone.own != nullptr) gone.own->releaseResources();
        }   // (closed here: the window waits for this one)
        ++closingDone;
        closeNextPlugin();
    });
}

void AudioEngine::restorePlugins (std::function<void (juce::StringArray)> done)
{
    ++chainGeneration; ++drumGeneration;   // (anything still loading was for the song before)
    for (auto& s : slots) graph->removeNode (s.node.get());
    slots.clear();
    rewire();
    auto list = std::make_shared<std::vector<PluginSlotState>> (project ? project->plugins : std::vector<PluginSlotState>());
    restoreNext (list, 0, std::make_shared<juce::StringArray>(), done);
}

void AudioEngine::restoreNext (std::shared_ptr<std::vector<PluginSlotState>> list, size_t idx, std::shared_ptr<juce::StringArray> missing,
                               std::function<void (juce::StringArray)> done)
{
    if (idx >= list->size())
    {
        if (onPluginsChanged) onPluginsChanged();
        restoreDrumPlugin (missing, done);
        return;
    }
    const auto st = (*list)[idx];
    juce::PluginDescription d;
    auto xml = juce::parseXML (st.descriptionXml);
    if (! xml || ! d.loadFromXml (*xml) || ! PluginScan::findInList (knownPlugins, d)) { missing->add (st.name); restoreNext (list, idx + 1, missing, done); return; }
    formatManager.createPluginInstanceAsync (d, sampleRate.load(), maxBlock,
        [this, st, d, list, idx, missing, done, generation = chainGeneration] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String&)
        {
            if (generation != chainGeneration) return;   // (this list was for the song before)
            if (inst)
            {
                preferStereo (*inst);
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (st.stateBase64) && mb.getSize() > 0) inst->setStateInformation (mb.getData(), (int) mb.getSize());
                auto node = graph->addNode (std::move (inst));
                slots.push_back ({ node, st.bypassed, d, newId() });
                rewire();
            }
            else missing->add (st.name);
            restoreNext (list, idx + 1, missing, done);
        });
}

// ---------------------------------------------------------------- drum instrument plugin
void AudioEngine::setDrumPlugin (const juce::PluginDescription& wanted, const juce::String& stateBase64, std::function<void (juce::String)> done, const juce::String& uid)
{
    auto desc = wanted;
    if (! PluginScan::findInList (knownPlugins, desc)) { ++drumGeneration; if (done) done (notInList (wanted.name)); return; }
    std::weak_ptr<bool> alive = aliveToken;
    formatManager.createPluginInstanceAsync (desc, sampleRate.load(), maxBlock,
        [this, alive, desc, stateBase64, done, uid, generation = ++drumGeneration] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (alive.expired() || generation != drumGeneration) return;
            if (! inst) { if (done) done (err.isNotEmpty() ? err : "Couldn't load " + desc.name); return; }
            // stereo out if it offers it; no audio input needed
            auto layout = inst->getBusesLayout();
            if (! layout.outputBuses.isEmpty())
            {
                auto l2 = layout;
                l2.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
                for (auto& b : l2.inputBuses) b = juce::AudioChannelSet::disabled();
                if (inst->checkBusesLayoutSupported (l2)) inst->setBusesLayout (l2);
            }
            juce::MemoryBlock mb;
            if (stateBase64.isNotEmpty() && mb.fromBase64Encoding (stateBase64) && mb.getSize() > 0)
                inst->setStateInformation (mb.getData(), (int) mb.getSize());
            inst->prepareToPlay (sampleRate.load(), maxBlock);
            const int chans = juce::jmax (2, inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
            std::unique_ptr<juce::AudioPluginInstance> old;
            {
                const juce::CriticalSection::ScopedLockType dl (drumInstLock);
                old = std::move (drumInst);
                drumInst = std::move (inst);
                drumInstDesc = desc;
                drumInstUid = uid;
                drumScratch.setSize (chans, juce::jmax (maxBlock, 8192));
                drumMidi.ensureSize (8192);
                drumInstReady.store (true);
            }
            if (old) old->releaseResources();
            projectChanged();
            if (done) done ({});
        });
}

void AudioEngine::clearDrumPlugin()
{
    ++drumGeneration;
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::CriticalSection::ScopedLockType dl (drumInstLock);
        drumInstReady.store (false);
        old = std::move (drumInst);
        drumInstDesc = {};
        drumInstUid.clear();
    }
    if (old) old->releaseResources();
    projectChanged();
}

void AudioEngine::restoreDrumPlugin (std::shared_ptr<juce::StringArray> missing, std::function<void (juce::StringArray)> done)
{
    const auto st = project != nullptr ? project->drumPlugin : PluginSlotState();
    juce::PluginDescription d;
    auto xml = juce::parseXML (st.descriptionXml);
    if (st.descriptionXml.isEmpty() || xml == nullptr || ! d.loadFromXml (*xml))
    {
        if (drumInst != nullptr) clearDrumPlugin();
        if (done) done (*missing);
        return;
    }
    setDrumPlugin (d, st.stateBase64, [this, missing, done, name = st.name] (juce::String err)
    {
        if (err.isNotEmpty()) { missing->add (name + " (drums)"); if (drumInst != nullptr) clearDrumPlugin(); }
        if (done) done (*missing);
    }, st.uid);
}

bool AudioEngine::renderSong (const Project& p, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out,
                              const RenderProgress& progress, RenderTail* tail)
{
    // The layers' own plugins play in the render too: live playback of them pauses meanwhile.
    const juce::CriticalSection::ScopedLockType pl (layerPlugLock);
    LayerPluginMap plugs;
    { const juce::CriticalSection::ScopedLockType ml (layerPlugMapLock); plugs = layerPlugs; }
    for (auto& [uid, inst] : plugs) { inst->setNonRealtime (true); inst->prepareToPlay (sr, 1024); inst->reset(); }
    auto render = [&] (juce::AudioPluginInstance* drums) { return renderOffline (p, segs, only, sr, out, drums, progress, plugs.empty() ? nullptr : &plugs, tail); };
    bool ok;
    if (p.drumKit != Kits::pluginKit || ! drumInstReady.load()) ok = render (nullptr);
    else
    {
        const juce::CriticalSection::ScopedLockType dl (drumInstLock);      // live playback of the drum plugin pauses
        if (drumInst == nullptr) ok = render (nullptr);
        else
        {
            drumInst->setNonRealtime (true);
            drumInst->prepareToPlay (sr, 4096);
            ok = render (drumInst.get());
            drumInst->setNonRealtime (false);
            drumInst->prepareToPlay (sampleRate.load(), maxBlock);
            drumInst->reset();
        }
    }
    for (auto& [uid, inst] : plugs) { prepareLayerPlugin (*inst, sampleRate.load(), maxBlock); inst->reset(); }
    return ok;
}

// ============================================================ re-amping (PRINT TONE)
std::vector<std::unique_ptr<juce::AudioPluginInstance>> AudioEngine::copyPluginChain (double sr, int blockSize, juce::String& error)
{
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> out;
    juce::StringArray failed;
    for (auto& slot : slots)
    {
        if (slot.bypassed || slot.node == nullptr) continue;
        auto* live = dynamic_cast<juce::AudioPluginInstance*> (slot.node->getProcessor());
        if (live == nullptr || live->getTotalNumInputChannels() == 0) continue;
        juce::String err;
        auto copy = formatManager.createPluginInstance (slot.desc, sr, blockSize, err);
        if (copy == nullptr) { failed.add (slot.desc.name); continue; }
        juce::MemoryBlock state;
        live->getStateInformation (state);
        if (state.getSize() > 0) copy->setStateInformation (state.getData(), (int) state.getSize());
        copy->setPlayConfigDetails (2, 2, sr, blockSize);
        copy->prepareToPlay (sr, blockSize);
        out.push_back (std::move (copy));
    }
    if (! failed.isEmpty()) error = "Couldn't load " + failed.joinIntoString (", ") + " to print the tone";
    return out;
}

bool AudioEngine::reamp (const Take& in, const RackSettings& rack, double bpm, const std::vector<juce::AudioPluginInstance*>& plugins,
                         Take& out, juce::String& error)
{
    if (in.dry == nullptr || in.dry->getNumSamples() <= 0) { error = "This take has no dry guitar to re-amp"; return false; }
    const double sr = in.sampleRate;
    const int len = in.dry->getNumSamples(), block = 512;

    AmpRackProcessor rp;
    rp.setSettings (rack);
    rp.setTempo (bpm);
    rp.useTones ({ rack });
    if (! rp.waitForTones (20000)) { error = "Couldn't load the tone's capture or IR"; return false; }
    rp.setPlayConfigDetails (2, 2, sr, block);
    rp.prepareToPlay (sr, block);

    int latency = 0;
    // a first block sets the rack up (and its latency, which depends on the capture's rate)
    {
        juce::AudioBuffer<float> warm (2, block); warm.clear(); juce::MidiBuffer m;
        rp.processBlock (warm, m);
        latency = rp.latencyNow();
        for (auto* p : plugins) { p->processBlock (warm, m); latency += p->getLatencySamples(); }
        rp.reset();
        for (auto* p : plugins) p->reset();
    }

    // The riff loops: play the dry guitar round twice (plus the latency) and keep the second time
    // round, so the end's tails run into the start just as they do when the riff repeats.
    const juce::int64 total = 2 * (juce::int64) len + latency;
    juce::AudioBuffer<float> wet (2, len);
    wet.clear();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    const float* d = in.dry->getReadPointer (0);
    for (juce::int64 at = 0; at < total; at += block)
    {
        const int n = (int) std::min<juce::int64> (block, total - at);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i) buf.setSample (0, i, d[(at + i) % len]);
        buf.copyFrom (1, 0, buf, 0, 0, n);
        midi.clear();
        rp.processBlock (buf, midi);
        for (auto* p : plugins) { midi.clear(); p->processBlock (buf, midi); }
        // keep the output that lines up with the second time round
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 pos = at + i - latency - len;
            if (pos >= 0 && pos < len) { wet.setSample (0, (int) pos, buf.getSample (0, i)); wet.setSample (1, (int) pos, buf.getSample (1, i)); }
        }
    }
    out.audio = std::make_shared<juce::AudioBuffer<float>> (std::move (wet));
    out.sampleRate = sr;
    out.dry = in.dry;
    return true;
}

// ---- 2.4.5: the RECORDINGS folder
void AudioEngine::openRecordingFiles (const juce::String& riffName, const juce::String& layerName)
{
    closeRecordingFiles();
    lastRecordingFile = juce::File(); recordingsProblem = {};
    const auto folder = Folders::chosen (settings, Folders::recordingsKey);
    if (folder == juce::File()) return;   // (off: the take is kept in the song only)
    if (! folder.isDirectory()) { recordingsProblem = "The recordings folder can't be found (" + folder.getFullPathName() + "): this take is only in the song"; return; }
    const double sr = sampleRate.load();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S");
    const auto song = project != nullptr ? project->name : juce::String();
    const auto base = juce::File::createLegalFileName (stamp + " " + song + " - " + riffName + " - " + layerName);
    auto open = [&] (const juce::String& fileName, int channels) -> std::unique_ptr<juce::AudioFormatWriter>
    {
        const auto f = folder.getNonexistentChildFile (fileName, ".wav", false);
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
        if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) return nullptr;
        auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (channels).withBitsPerSample (24);
        auto w = juce::WavAudioFormat().createWriterFor (os, opts);
        if (w != nullptr && channels == 2) lastRecordingFile = f;
        return w;
    };
    auto wet = open (base, 2), dry = open (base + " (dry)", 1);
    if (wet == nullptr || dry == nullptr) { recordingsProblem = "Couldn't write to the recordings folder (" + folder.getFullPathName() + "): this take is only in the song"; lastRecordingFile = juce::File(); return; }
    if (diskThread == nullptr) { diskThread = std::make_unique<juce::TimeSliceThread> ("RiffForge recordings"); diskThread->startThread(); }
    const int fifo = juce::jmax (65536, (int) (sr * 4.0));   // (4 seconds in hand while the disk catches up)
    auto w1 = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (wet.release(), *diskThread, fifo);
    auto w2 = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (dry.release(), *diskThread, fifo);
    const juce::SpinLock::ScopedLockType tl (transportLock);
    diskWet = std::move (w1); diskDry = std::move (w2);
    diskWetSkip = recOffset; diskDrySkip = recDryOffset;   // (the count-in, and the latency the take leaves out)
    diskWetLeft = diskDryLeft = recLoop ? -1 : recLength;
}

void AudioEngine::writeRecordingFiles (const float* l, const float* r, const float* dry, int n)
{
    if (diskWet == nullptr) return;
    auto put = [n] (juce::AudioFormatWriter::ThreadedWriter& w, juce::int64& skip, juce::int64& left, std::initializer_list<const float*> chans)
    {
        const int from = (int) std::min<juce::int64> (skip, n);
        skip -= from;
        int count = n - from;
        if (left >= 0) count = (int) std::min<juce::int64> (count, left);
        if (count <= 0) return;
        const float* p[2] {};
        int i = 0;
        for (auto* c : chans) p[i++] = c + from;
        w.write (p, count);   // (a lock-free FIFO: if the disk falls 4 seconds behind, the rest is dropped from the file, never from the take)
        if (left >= 0) left -= count;
    };
    put (*diskWet, diskWetSkip, diskWetLeft, { l, r });
    put (*diskDry, diskDrySkip, diskDryLeft, { dry });
}

void AudioEngine::closeRecordingFiles()
{
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> a, b;
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        a = std::move (diskWet); b = std::move (diskDry);
    }
    // (deleting a ThreadedWriter writes what's left in its FIFO and finishes the file)
}
