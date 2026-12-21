// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Engine.h"
#include "VstFormat.h"
#include "PowerThrottling.h"
#include "KitLibrary.h"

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
                                         std::shared_ptr<SfzKitPlayer> player, bool drumPluginReady, std::shared_ptr<BassPlayer> bass)
{
    auto s = std::make_shared<Snapshot>();
    s->sr = sr; s->metronome = p.metronome;
    if (only == -1) { s->songFx = p.songFx; s->songFxDrums = p.songFxDrums; s->songFxBass = p.songFxBass; }   // (stems are without the song's FX)
    s->roomLevel = p.drumRoom == "dry" || DrumRoom::find (p.drumRoom) == nullptr ? 0.0f : juce::jlimit (0.0f, 1.0f, p.drumRoomLevel);
    s->drumKit = Kits::get (p.drumKit);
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
        rs.id = r.id; rs.bars = r.bars; rs.bpm = r.bpm; rs.beatsPerBar = r.beatsPerBar; rs.drums = r.drums;
        rs.length = (int) std::llround (p.riffSeconds (r) * sr);
        rs.rack = r.rack;
        rs.fx = r.fx; rs.fxDrumsBass = r.fxDrumsBass;
        rs.layerFx.resize ((size_t) nt);
        for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
            if (r.mix[(size_t) i].fx.active()) { rs.layerFx[(size_t) i] = r.mix[(size_t) i].fx; s->fxLayers = juce::jmax (s->fxLayers, i + 1); }
        // this riff's mix: solo only counts within the riff
        const bool anySolo = r.anySolo();   // (a drummer or bassist that's off doesn't count)
        rs.gainL.assign ((size_t) nt, 0.0f); rs.gainR.assign ((size_t) nt, 0.0f);
        for (int i = 0; i < nt && i < (int) r.mix.size(); ++i)
        {
            const auto& m = r.mix[(size_t) i];
            float g = (m.mute || (anySolo && ! m.solo)) ? 0.0f : m.volume;
            if (only >= 0) g = (r.names[(size_t) i] == onlyName) ? m.volume : 0.0f;   // a stem: every layer with that name
            if (only == -2 || only == -3) g = 0.0f;
            rs.gainL[(size_t) i] = g * juce::jmin (1.0f, 1.0f - m.pan);
            rs.gainR[(size_t) i] = g * juce::jmin (1.0f, 1.0f + m.pan);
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
    for (auto& id : segs)
        if (int idx = s->indexOf (id); idx >= 0) s->song.push_back (idx);
    if (bass != nullptr && bass->isLoaded()) s->bass = bass;
    return s;
}

// ============================================================ renderer
void SongRenderer::allNotesOff() { pendingAllOff = true; }

void SongRenderer::addHit (const Snapshot& s, int lane, float vel, float barPos, int offset)
{
    if (midiOut == nullptr) return;
    const auto& m = s.drumNotes;
    int note = -1;
    switch (lane)
    {
        case Lane::kick:  note = m.kick; break;
        case Lane::snare: note = m.snare; break;
        case Lane::chh:   note = m.hatClosed; break;
        case Lane::ohh:   note = m.hatOpen; break;
        case Lane::ride:  note = m.ride; break;
        case Lane::crash: note = (hits & 1) ? m.crash2 : m.crash1; break;
        case Lane::tom:   note = barPos < 0.5f ? m.tomHigh : barPos < 0.9f ? m.tomMid : m.tomFloor; break;
        default: break;
    }
    ++hits;
    if (note < 0 || note > 127) return;
    // a little human variation, like the built-in kits
    const int velocity = juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f) + rng.nextInt (11) - 5);
    const int at = chunkBase + offset;
    midiOut->addEvent (juce::MidiMessage::noteOn (s.drumChannel, note, (juce::uint8) velocity), at);
    notesSent.fetch_add (1);
    if (numNoteOffs < (int) noteOffs.size())
        noteOffs[(size_t) numNoteOffs++] = { clock + at + (juce::int64) (s.sr * 0.12), note, s.drumChannel };
}

void SongRenderer::render (const Snapshot& s, Transport& t, float* L, float* R, int n, int muteTrack, bool clicks)
{
    if (pendingAllOff && midiOut != nullptr)
    {
        pendingAllOff = false;
        for (int ch = 1; ch <= 16; ++ch) midiOut->addEvent (juce::MidiMessage::allNotesOff (ch), 0);
        numNoteOffs = 0;
    }
    // the layers, the drums (through the room) and the bass on buses of their own, for the FX; the
    // metronome straight out. (A block too big for the buses plays straight out, without FX.)
    useBus = n <= busSize && (int) busL.size() >= n && (int) layL.size() >= n;
    outL = L; outR = R;
    blockRiff = -1;
    if (! useBus)
    {
        blockL = L; blockR = R;
        renderBlock (s, t, L, R, n, muteTrack, clicks);
        idle (n);
        return;
    }
    blockL = layL.data(); blockR = layR.data();
    for (auto* v : { &busL, &busR, &layL, &layR, &basL, &basR }) std::fill (v->begin(), v->begin() + n, 0.0f);
    renderBlock (s, t, layL.data(), layR.data(), n, muteTrack, clicks);
    room.process (busL.data(), busR.data(), n, s.roomLevel);
    auto addInto = [n] (std::vector<float>& to, const std::vector<float>& from) { juce::FloatVectorOperations::add (to.data(), from.data(), n); };
    const RiffSnap* fr = blockRiff >= 0 && blockRiff < (int) s.riffs.size() ? &s.riffs[(size_t) blockRiff] : nullptr;
    const double bpm = fr != nullptr ? fr->bpm : 120.0;
    // The drums and the bass join the layers' bus when an FX stage wants them; whatever no stage took
    // is added after the last one.
    bool drumsIn = false, bassIn = false;
    auto addDrums = [&] { if (! drumsIn) { addInto (layL, busL); addInto (layR, busR); drumsIn = true; } };
    auto addBass = [&] { if (! bassIn) { addInto (layL, basL); addInto (layR, basR); bassIn = true; } };
    if (fr != nullptr && fr->fx.active() && riffFx != nullptr)
    {
        if (fr->fxDrumsBass) { addDrums(); addBass(); }
        riffFx->process (fr->fx, layL.data(), layR.data(), n, bpm);
    }
    else if (riffFx != nullptr) riffFx->idle();
    if (s.songFx.active() && songFx != nullptr)
    {
        if (s.songFxDrums) addDrums();
        if (s.songFxBass) addBass();
        songFx->process (s.songFx, layL.data(), layR.data(), n, bpm);
    }
    else if (songFx != nullptr) songFx->idle();
    addDrums(); addBass();
    juce::FloatVectorOperations::add (L, layL.data(), n);
    juce::FloatVectorOperations::add (R, layR.data(), n);
    idle (n);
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
                midiOut->addEvent (juce::MidiMessage::noteOff (noteOffs[(size_t) i].channel, noteOffs[(size_t) i].note), (int) std::max<juce::int64> (0, noteOffs[(size_t) i].at - clock));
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
            for (juce::int64 b = (juce::int64) std::ceil (el / beatDur);; ++b)
            {
                const juce::int64 bt = std::llround (b * beatDur);
                if (bt >= el + chunk) break;
                if (bt < el) continue;
                const int off = (int) (bt - el);
                renderDrums (L + done + cursor, R + done + cursor, off - cursor, cr.drumGain);
                cursor = off;
                drums.click (b % cr.beatsPerBar == 0);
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
            if (blockRiff < 0) blockRiff = s.riffs.empty() ? -1 : last;   // (the riff's FX ring out with it)
            renderDrums (L + done, R + done, n - done, s.riffs.empty() ? 0.0f : s.riffs[(size_t) last].drumGain);
            chunkBase = done;
            renderBass (s, nullptr, t, L + done, R + done, n - done);
            return;
        }
        if (t.curRiff < 0)
        {
            int idx = -1;
            if (t.mode == PlayMode::song) { if (t.segIndex < (int) s.song.size()) idx = s.song[(size_t) t.segIndex]; }
            else if (t.mode == PlayMode::recordOnce) { if (t.segIndex == 0) idx = t.loopRiff; }
            else idx = t.loopRiff;
            if (idx < 0 || idx >= (int) s.riffs.size() || s.riffs[(size_t) idx].length <= 0) { t.ended = true; continue; }
            t.curRiff = idx; t.pos = 0;
            if (t.startAt > 0) { t.pos = juce::jmin (t.startAt, (juce::int64) juce::jmax (0, s.riffs[(size_t) idx].length - 1)); t.startAt = 0; }
        }
        const auto& r = s.riffs[(size_t) t.curRiff];
        const int chunk = (int) std::min<juce::int64> (n - done, r.length - t.pos);
        chunkBase = done;
        if (blockRiff < 0) blockRiff = t.curRiff;
        pluginGain = r.drumGain;
        renderSegmentChunk (s, t, r, L + done, R + done, chunk, muteTrack, clicks);
        t.pos += chunk; done += chunk;
        if (t.pos >= r.length) { t.prevRiff = t.curRiff; t.curRiff = -1; ++t.segIndex; t.pos = 0; }
    }
}

void SongRenderer::renderSegmentChunk (const Snapshot& s, Transport& t, const RiffSnap& r, float* L, float* R, int n, int muteTrack, bool clicks)
{
    fxUsed.fill (false);
    // recorded tracks
    for (int i = 0; i < (int) r.takes.size() && i < (int) r.gainL.size(); ++i)
    {
        const auto& take = r.takes[(size_t) i];
        if (! take) continue;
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
                L[k] += take->getSample (0, (int) at) * gl;
                R[k] += take->getSample (take->getNumChannels() > 1 ? 1 : 0, (int) at) * gr;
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
        if (useBus && i < (int) r.layerFx.size() && i < kMaxLayers && r.layerFx[(size_t) i].active())
            if (auto* fx = layerFx[(size_t) i].load())
            {   // Layer FX: the take through its strip (on after the take ends, so echoes and reverb ring out), then the fader
                const int k = juce::jmax (0, m);
                if (k > 0) juce::FloatVectorOperations::copy (tmpL.data(), take->getReadPointer (0) + t.pos, k);
                if (k > 0) juce::FloatVectorOperations::copy (tmpR.data(), take->getReadPointer (take->getNumChannels() > 1 ? 1 : 0) + t.pos, k);
                if (k < n) { juce::FloatVectorOperations::clear (tmpL.data() + k, n - k); juce::FloatVectorOperations::clear (tmpR.data() + k, n - k); }
                fx->process (r.layerFx[(size_t) i], tmpL.data(), tmpR.data(), n, r.bpm);
                juce::FloatVectorOperations::addWithMultiply (L, tmpL.data(), gl, n);
                juce::FloatVectorOperations::addWithMultiply (R, tmpR.data(), gr, n);
                fxUsed[(size_t) i] = true;
                continue;
            }
        if (m <= 0) continue;
        juce::FloatVectorOperations::addWithMultiply (L, take->getReadPointer (0) + t.pos, gl, m);
        juce::FloatVectorOperations::addWithMultiply (R, take->getReadPointer (take->getNumChannels() > 1 ? 1 : 0) + t.pos, gr, m);
    }

    // drum + click events falling inside [pos, pos + n)
    struct Ev { int off; int lane; float vel; float barPos = 0; };
    Ev ev[512]; int ne = 0;
    const int steps = r.beatsPerBar * 4;
    const double stepDur = s.sr * 60.0 / r.bpm / 4.0;
    const auto& d = r.drums;
    if (d.enabled && r.drumGain > 0 && d.stepsPerBar() == steps && d.length() > 0)
    {
        const int patLen = d.length();   // the pattern loops through the riff (1, 2 or 4 bars)
        const juce::int64 total = (juce::int64) steps * r.bars;
        const juce::int64 k0 = std::max<juce::int64> (0, (juce::int64) std::floor ((t.pos - stepDur) / stepDur));
        const juce::int64 k1 = (juce::int64) std::floor ((t.pos + n) / stepDur);
        for (juce::int64 k = k0; k <= k1 && k < total; ++k)
        {
            const int bar = (int) (k / steps), i = (int) (k % steps);
            const juce::int64 e = std::llround (k * stepDur + swingOffset (i, stepDur, d.swing, d.unit));
            if (e < t.pos || e >= t.pos + n) continue;
            juce::ignoreUnused (bar, patLen);
            for (int lane = 0; lane < Lane::count && ne < 500; ++lane)
            {
                // at this riff's intensity, with its fill, crash and VARIATION (the pass: segIndex)
                const auto hit = riffStep (d, r.bars, lane, (int) k, t.segIndex, t.prevRiff != t.curRiff);
                if (hit.value) ev[ne++] = { (int) (e - t.pos), lane, hit.velocity, (float) i / (float) steps };
            }
        }
    }
    if (clicks && s.metronome)
    {
        const double beatDur = s.sr * 60.0 / r.bpm;
        for (juce::int64 b = (juce::int64) std::ceil (t.pos / beatDur);; ++b)
        {
            const juce::int64 bt = std::llround (b * beatDur);
            if (bt >= t.pos + n || ne >= 510) break;
            if (bt >= t.pos) ev[ne++] = { (int) (bt - t.pos), -1, (b % r.beatsPerBar == 0) ? 1.0f : 0.0f };
        }
    }
    std::sort (ev, ev + ne, [] (const Ev& a, const Ev& b) { return a.off < b.off; });
    drums.setKit (s.drumKit);
    drums.setSfzKit (s.sfzKit.get());
    int cursor = 0;
    for (int e = 0; e < ne; ++e)
    {
        if (ev[e].off > cursor) { renderDrums (L + cursor, R + cursor, ev[e].off - cursor, r.drumGain); cursor = ev[e].off; }
        if (ev[e].lane < 0) drums.click (ev[e].vel > 0.5f);
        else if (s.drumPlugin) addHit (s, ev[e].lane, ev[e].vel, ev[e].barPos, ev[e].off);
        else drums.trigger (ev[e].lane, ev[e].vel, ev[e].barPos);
    }
    renderDrums (L + cursor, R + cursor, n - cursor, r.drumGain);
    renderBass (s, &r, t, L, R, n);
    // layer FX that didn't play here start clean next time (no stale echoes from another riff)
    for (int i = 0; i < kMaxLayers; ++i)
        if (! fxUsed[(size_t) i])
            if (auto* fx = layerFx[(size_t) i].load()) fx->idle();
}

void SongRenderer::ensureLayerFx (int layers)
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
        gain = lastBassGain = r->bassGain;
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
                    juce::AudioPluginInstance* drumPlugin, const RenderProgress& progress)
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
    auto s = buildSnapshot (p, sr, segs, only, nullptr, player, drumPlugin != nullptr, bass);
    if (s->song.empty()) return false;
    juce::int64 total = (juce::int64) (2.0 * sr);
    for (int idx : s->song) total += s->riffs[(size_t) idx].length;
    out.setSize (2, (int) total);
    out.clear();
    SongRenderer r; r.prepare (sr);
    r.ensureLayerFx (s->fxLayers);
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
        done += n;
        if (progress && (done % (1024 * 64) == 0 || done >= total) && ! progress ((double) done / (double) total)) return false;   // (stopped)
    }
    if (only == -1)
        PeakLimiter::processOffline (out, sr);   // peaks over -1 dB only (see PeakLimiter.h)
    return true;
}

// ============================================================ engine
AudioEngine::AudioEngine()
{
    VstFormat::addFormats (formatManager);
    graph = std::make_unique<Graph>();
    graph->setPlayConfigDetails (2, 2, 48000.0, 512);
    renderer.midiOut = &drumMidi;
    drumMidi.ensureSize (8192);
    inNode = graph->addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioInputNode));
    outNode = graph->addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioOutputNode));
    auto rp = std::make_unique<AmpRackProcessor>();
    rackProc = rp.get();
    rackNode = graph->addNode (std::move (rp));
    rewire();
    fx.setSize (2, 8192); mix.setSize (2, 8192); dryIn.setSize (1, 8192); previewIn.setSize (1, 8192);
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
    { const juce::CriticalSection::ScopedLockType dl (drumInstLock); drumInstReady.store (false); drumInst = nullptr; }
    graph = nullptr;
}

// ---------------------------------------------------------------- project
void AudioEngine::setProject (Project* p)
{
    stop();
    project = p;
    resampleCache.clear();
    rackRiffId = p->riffs.empty() ? juce::String() : p->riffs.front().id;
    applyRackFor (rackRiffId, true);
    rackProc->setTempo (p->riffs.empty() ? p->bpm : p->riffs.front().bpm);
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
    if (auto* r = project->findRiff (riffId)) { rackProc->setSettings (r->rack); appliedRackRiff = riffId; }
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
        rackProc->useTones (tones);
    }
    renderer.room.setRoom (project->drumRoom);   // loads in the background if it changed
    auto ns = buildSnapshot (*project, sampleRate.load(), project->songSegments(), -1, &resampleCache, livePlayer, drumInstReady.load(), liveBass);
    renderer.ensureLayerFx (ns->fxLayers);   // (before it plays: this allocates)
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
        if (startAt > 0 && m == PlayMode::song && startSegment > 0 && startSegment - 1 < (int) s->song.size())
            transport.prevRiff = s->song[(size_t) (startSegment - 1)];   // (so a resumed riff doesn't crash as if it had just started)
        renderer.reset();
        playing.store (true);
    }
    currentMode = m;
    if (onTransportChanged) onTransportChanged();
    return true;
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

void AudioEngine::setLoopRiff (const juce::String& id)
{
    loopRiffId = id;
    std::shared_ptr<Snapshot> s;
    { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
    const juce::SpinLock::ScopedLockType tl (transportLock);
    transport.loopRiff = juce::jmax (0, s->indexOf (id));
}

bool AudioEngine::record (int track, const juce::String& riffId, juce::String& error, bool loop, bool hearTakes,
                          juce::int64 punchFrom, juce::int64 punchTo)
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
    const juce::int64 lat = std::max<juce::int64> (0, roundTripLatency() + (juce::int64) std::llround (project->latencyOffsetMs * s->sr / 1000.0));
    if (length <= 0) { error = "This riff has no length"; return false; }
    // loop: a ring holding a few passes (the message thread empties it 30 times a second)
    const juce::int64 size = loop ? 3 * length + (juce::int64) s->sr : preroll + lat + length + maxBlock + 16;
    recBuffer.setSize (3, (int) size, false, true, false);   // wet left, wet right, dry
    recBuffer.clear();
    recRiffId = riffId; recTrack = track; recOffset = preroll + lat; recLength = length;
    // the dry guitar is taken before the rack and plugins, so it doesn't have their latency
    recDryOffset = std::max<juce::int64> (0, recOffset - processingLatency());
    reampTrack.store (-1);   // recording ends HEAR IT
    recLoop = loop; recLat = lat; recLoopPasses = 0; recWritten.store (0);
    recHearTakes = loop && hearTakes; recMuted.store (track);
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
        recPos = 0; recTarget = preroll + lat + length;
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

void AudioEngine::timerCallback()
{
    rackProc->collectGarbage();
    rackLatencyNow.store (processingLatency());
    if (recLoop && recActive.load()) harvestLoop (false);
    if (recDone.load())
    {
        juce::AudioBuffer<float> copy, dry;
        {
            const juce::SpinLock::ScopedLockType tl (transportLock);
            recDone.store (false);
            const int len = (int) std::min<juce::int64> (recLength, recBuffer.getNumSamples() - recOffset);
            if (len > 0)
            {
                copy.setSize (2, (int) recLength);
                copy.clear();
                for (int ch = 0; ch < 2; ++ch) copy.copyFrom (ch, 0, recBuffer, ch, (int) recOffset, len);
                dry.setSize (1, (int) recLength);
                dry.clear();
                const int dlen = (int) std::min<juce::int64> (recLength, recBuffer.getNumSamples() - recDryOffset);
                if (dlen > 0) dry.copyFrom (0, 0, recBuffer, 2, (int) recDryOffset, dlen);
            }
        }
        if (copy.getNumSamples() > 0 && project)
            if (auto* r = project->findRiff (recRiffId))
            {
                const auto id = newId();
                const auto old = r->takes[(size_t) recTrack];
                project->takes[id] = { std::make_shared<juce::AudioBuffer<float>> (std::move (copy)), sampleRate.load(),
                                       std::make_shared<juce::AudioBuffer<float>> (std::move (dry)) };
                r->takes[(size_t) recTrack] = id;
                projectChanged();
                if (onTakeRecorded) onTakeRecorded (recRiffId, recTrack, id, old);
            }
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
    maxBlock = juce::jlimit (32, 8192, dev->getCurrentBufferSizeSamples());
    graph->setPlayConfigDetails (2, 2, sr, maxBlock);
    graph->prepareToPlay (sr, maxBlock);
    renderer.prepare (sr);
    if (livePlayer != nullptr) livePlayer->prepare (sr, maxBlock);
    if (liveBass != nullptr) liveBass->prepare (sr, maxBlock);
    {
        const juce::CriticalSection::ScopedLockType dl (drumInstLock);
        if (drumInst != nullptr) drumInst->prepareToPlay (sr, maxBlock);
    }
    limiter.prepare (sr);
    deviceLatency.store (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples());
    deviceRunning.store (true);
    const bool changed = std::abs (sampleRate.load() - sr) > 0.5;
    sampleRate.store (sr);
    if (changed)
        juce::MessageManager::callAsync ([this] { projectChanged(); });
}

void AudioEngine::audioDeviceStopped() { deviceRunning.store (false); }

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
    const double sr = juce::jmax (1.0, dev->getCurrentSampleRate());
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
    for (int off = 0; off < n; off += maxBlock)
        processChunk (in, numIn, out, numOut, off, juce::jmin (maxBlock, n - off));
}

void AudioEngine::processChunk (const float* const* in, int numIn, float* const* out, int numOut, int off, int n)
{
    juce::ScopedNoDenormals nd;
    float* f0 = fx.getWritePointer (0);
    float* f1 = fx.getWritePointer (1);

    // ---- input
    float pk = 0;
    if (inputOn.load() && numIn > 0)
    {
        const int ch = inputChannel.load();
        const float* a = nullptr; const float* b = nullptr;
        if (ch < 0 && numIn > 1) { a = in[0]; b = in[1]; }
        else a = in[juce::jlimit (0, numIn - 1, ch < 0 ? 0 : ch)];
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
    {
        const juce::SpinLock::ScopedLockType tl (transportLock);
        if (playing.load())
        {
            std::shared_ptr<Snapshot> s;
            { const juce::SpinLock::ScopedLockType sl (snapLock); s = snap; }
            if (s)
            {
                renderer.clickGain = clickLevel.load();
                renderer.previewTrack = preview;
                renderer.dryOut = pv;
                renderer.dryLead = rackLatencyNow.load();
                renderer.render (*s, transport, L, R, n, recActive.load() ? recMuted.load() : -1, true);
                renderer.previewTrack = -1; renderer.dryOut = nullptr;
                // tempo-synced effects follow the riff that's playing
                const int cur = transport.curRiff >= 0 ? transport.curRiff : transport.prevRiff;
                if (cur >= 0 && cur < (int) s->riffs.size() && s->riffs[(size_t) cur].bpm != rackTempo)
                { rackTempo = s->riffs[(size_t) cur].bpm; rackProc->setTempo (rackTempo); }
                // ...and so does the guitar's tone (AMP RACK tones are per riff)
                if (cur >= 0 && cur < (int) s->riffs.size() && cur != rackRiffIdx)
                { rackRiffIdx = cur; rackProc->setSettings (s->riffs[(size_t) cur].rack); rackFollowsPlayback.store (true); }
                if (transport.ended && transport.mode != PlayMode::recordOnce) { playing.store (false); transportEnded.store (true); }
            }
        }
    }
    const bool previewing = preview >= 0 && playing.load();
    if (previewing) juce::FloatVectorOperations::copy (f0, pv, n);   // the layer's dry guitar, not the input
    juce::FloatVectorOperations::copy (dryIn.getWritePointer (0), f0, n);
    juce::FloatVectorOperations::copy (f1, f0, n);

    // ---- amp rack + plugins
    juce::AudioBuffer<float> view (fx.getArrayOfWritePointers(), 2, n);
    midi.clear();
    graph->processBlock (view, midi);

    // ---- monitoring (HEAR IT is heard whether or not the input is monitored)
    if ((monitor.load() && inputOn.load()) || previewing)
    {
        juce::FloatVectorOperations::add (L, f0, n);
        juce::FloatVectorOperations::add (R, f1, n);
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
        }
        else if (recActive.load())
        {
            const int m = (int) std::min<juce::int64> (n, recBuffer.getNumSamples() - recPos);
            if (m > 0) { recBuffer.copyFrom (0, (int) recPos, f0, m); recBuffer.copyFrom (1, (int) recPos, f1, m); recBuffer.copyFrom (2, (int) recPos, d, m); }
            recPos += n;
            if (recPos >= recTarget) { recActive.store (false); recDone.store (true); playing.store (false); transportEnded.store (true); }
        }
    }
    // ---- drum instrument plugin (the renderer put the drum hits into drumMidi)
    if (drumInstReady.load())
    {
        if (! playing.load()) { const juce::SpinLock::ScopedLockType tl (transportLock); renderer.idle (n); }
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
    if (masterMute.load()) { juce::FloatVectorOperations::clear (L, n); juce::FloatVectorOperations::clear (R, n); }
    else
    {
        const float mg = masterGain.load();
        juce::FloatVectorOperations::multiply (L, mg, n);
        juce::FloatVectorOperations::multiply (R, mg, n);
    }

    limiter.process (L, R, n);   // peaks over -1 dB only (see PeakLimiter.h)

    float pl = 0, pr = 0;
    for (int i = 0; i < n; ++i) { pl = juce::jmax (pl, std::abs (L[i])); pr = juce::jmax (pr, std::abs (R[i])); }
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
    if (! xml || ! d.loadFromXml (*xml)) { missing->add (st.name); restoreNext (list, idx + 1, missing, done); return; }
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
void AudioEngine::setDrumPlugin (const juce::PluginDescription& desc, const juce::String& stateBase64, std::function<void (juce::String)> done, const juce::String& uid)
{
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
                              const RenderProgress& progress)
{
    if (p.drumKit != Kits::pluginKit || ! drumInstReady.load()) return renderOffline (p, segs, only, sr, out, nullptr, progress);
    const juce::CriticalSection::ScopedLockType dl (drumInstLock);      // live playback of the drum plugin pauses
    if (drumInst == nullptr) return renderOffline (p, segs, only, sr, out, nullptr, progress);
    drumInst->setNonRealtime (true);
    drumInst->prepareToPlay (sr, 4096);
    const bool ok = renderOffline (p, segs, only, sr, out, drumInst.get(), progress);
    drumInst->setNonRealtime (false);
    drumInst->prepareToPlay (sampleRate.load(), maxBlock);
    drumInst->reset();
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
