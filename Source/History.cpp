// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "History.h"
#include "AppState.h"

// ---------------------------------------------------------------- states
bool History::State::sameAs (const State& o) const
{
    if (riffs.size() != o.riffs.size()) return false;
    for (size_t i = 0; i < riffs.size(); ++i)
        if (riffs[i] != o.riffs[i] && ! (*riffs[i] == *o.riffs[i])) return false;
    return song == o.song && versionName == o.versionName && versions == o.versions && drumKit == o.drumKit && bassInstrument == o.bassInstrument && drumRoom == o.drumRoom
        && drumRoomLevel == o.drumRoomLevel && songFx == o.songFx && songFxDrums == o.songFxDrums && songFxBass == o.songFxBass && drumNotes == o.drumNotes && drumMidiChannel == o.drumMidiChannel
        && plugins == o.plugins && drumPluginUid == o.drumPluginUid;
}

void History::State::applyTo (Project& p) const
{
    std::vector<Riff> rs;
    rs.reserve (riffs.size());
    for (auto& r : riffs) rs.push_back (*r);
    p.riffs = std::move (rs);
    p.song = song;
    p.versionName = versionName; p.versions = versions;
    p.drumKit = drumKit; p.bassInstrument = bassInstrument;
    p.drumRoom = drumRoom; p.drumRoomLevel = drumRoomLevel; p.songFx = songFx; p.songFxDrums = songFxDrums; p.songFxBass = songFxBass;
    p.drumNotes = drumNotes; p.drumMidiChannel = drumMidiChannel;
    p.bpm = bpm; p.beatsPerBar = beatsPerBar;
}

History::State History::capture (AppState& st) const
{
    auto& p = st.project;
    State s;
    s.riffs.reserve (p.riffs.size());
    for (size_t i = 0; i < p.riffs.size(); ++i)
    {
        const auto& r = p.riffs[i];
        // the riff as it was last time, if it still is (usually in the same place)
        std::shared_ptr<const Riff> was;
        if (i < base.riffs.size() && base.riffs[i]->id == r.id) was = base.riffs[i];
        else for (auto& b : base.riffs) if (b->id == r.id) { was = b; break; }
        s.riffs.push_back (was != nullptr && *was == r ? was : std::make_shared<const Riff> (r));
    }
    s.song = p.song;
    s.versionName = p.versionName; s.versions = p.versions;
    s.drumKit = p.drumKit; s.bassInstrument = p.bassInstrument;
    s.drumRoom = p.drumRoom; s.drumRoomLevel = p.drumRoomLevel; s.songFx = p.songFx; s.songFxDrums = p.songFxDrums; s.songFxBass = p.songFxBass;
    s.drumNotes = p.drumNotes; s.drumMidiChannel = p.drumMidiChannel;
    s.bpm = p.bpm; s.beatsPerBar = p.beatsPerBar;
    s.plugins = st.engine.pluginChain();
    if (p.drumPlugin.descriptionXml.isNotEmpty() && p.drumPlugin.uid.isEmpty()) p.drumPlugin.uid = newId();   // (from a song file)
    s.drumPluginUid = p.drumPlugin.uid;
    return s;
}

// What's saved with the song but isn't undone, to know whether the song is as saved.
juce::String History::settingsOf (const Project& p)
{
    return juce::StringArray { juce::String ((int) p.metronome), juce::String (p.countInBars), juce::String ((int) p.loopTakes),
                               juce::String ((int) p.loopMuteTakes), juce::String (p.latencyOffsetMs), p.referenceFile }.joinIntoString (" ");
}

// ---------------------------------------------------------------- steps
void History::reset (AppState& st)
{
    undoSteps.clear(); redoSteps.clear(); parkedPlugins.clear(); forgotten = false;
    base = {};
    base = capture (st);
    base.serial = ++lastSerial;
    started = true;
    restored (st);
    markSaved (st);
}

bool History::pending (const AppState& st) const { return seen != st.changeCount; }

void History::settle (AppState& st, bool typing)
{
    if (! started) { reset (st); return; }
    if (held()) return;
    if (! pending (st)) { selRiff = st.selRiff; armed = st.armed; hint.clear(); return; }   // (the selection before the next edit)
    seen = st.changeCount;
    const auto named = std::exchange (hint, {});
    auto now = capture (st);
    auto what = describe (base, now);
    if (what.label.isNotEmpty())
    {
        if (named.isNotEmpty()) what.label = named;
        now.serial = ++lastSerial;
        const auto t = juce::Time::getMillisecondCounter();
        // turning the same knob again, or still typing in the same field
        const bool same = what.run && lastRun && redoSteps.empty() && ! undoSteps.empty() && undoSteps.back().label == what.label
                       && undoSteps.back().riffId == what.riffId && (t - lastAt < 1500 || (typing && lastTyping));
        if (! same) undoSteps.push_back ({ base, what.label, what.riffId, selRiff, armed });
        else if (undoSteps.back().state.sameAs (now)) { now.serial = undoSteps.back().state.serial; undoSteps.pop_back(); }   // turned back to where it was
        if ((int) undoSteps.size() > kMaxSteps) { undoSteps.erase (undoSteps.begin()); forgotten = true; }
        redoSteps.clear();
        base = std::move (now);
        lastAt = t; lastRun = what.run; lastTyping = typing;
        forgetUnusedPlugins();
    }
    selRiff = st.selRiff; armed = st.armed;
}

std::optional<History::Step> History::step (AppState& st, bool redo)
{
    auto& from = redo ? redoSteps : undoSteps;
    auto& to = redo ? undoSteps : redoSteps;
    if (from.empty()) return {};
    auto s = std::move (from.back());
    from.pop_back();
    to.push_back ({ base, s.label, s.riffId, st.selRiff, st.armed });
    base = s.state;
    lastRun = false;   // the next edit is a new step, whatever it is
    return s;
}

std::optional<History::Step> History::jumpTo (AppState& st, int to)
{
    std::optional<Step> last;
    to = juce::jlimit (0, (int) (undoSteps.size() + redoSteps.size()), to);
    while (position() != to) last = step (st, to > position());
    return last;
}

void History::restored (AppState& st)
{
    seen = st.changeCount;
    hint.clear();
    selRiff = st.selRiff; armed = st.armed;
    lastRun = false;
}

void History::notePlugins (AppState& st)
{
    base.plugins = st.engine.pluginChain();
    base.drumPluginUid = st.project.drumPlugin.uid;
}

juce::StringArray History::labels() const
{
    juce::StringArray l;
    for (auto& s : undoSteps) l.add (s.label);
    for (auto it = redoSteps.rbegin(); it != redoSteps.rend(); ++it) l.add (it->label);
    return l;
}

// ---------------------------------------------------------------- plugins
void History::park (const PluginSlotState& p)
{
    if (p.uid.isNotEmpty() && p.descriptionXml.isNotEmpty()) parkedPlugins[p.uid] = p;
}

const PluginSlotState* History::parked (const juce::String& uid) const
{
    const auto it = parkedPlugins.find (uid);
    return it != parkedPlugins.end() ? &it->second : nullptr;
}

// Settings of plugins no step can bring back any more (a sampler's can be large)
void History::forgetUnusedPlugins()
{
    if (parkedPlugins.empty()) return;
    std::set<juce::String> used;
    auto add = [&used] (const State& s)
    {
        for (auto& p : s.plugins) used.insert (p.uid);
        used.insert (s.drumPluginUid);
        for (auto& r : s.riffs) r->forEachPluginList ([&used] (const std::vector<PluginSlotState>& list) { for (auto& p : list) used.insert (p.uid); });   // (the lanes' own)
    };
    add (base);
    for (auto* steps : { &undoSteps, &redoSteps }) for (auto& s : *steps) add (s.state);
    for (auto it = parkedPlugins.begin(); it != parkedPlugins.end();)
        it = used.count (it->first) ? std::next (it) : parkedPlugins.erase (it);
}

// ---------------------------------------------------------------- saved or not
void History::markSaved (AppState& st)
{
    settle (st);
    savedSerial = pending (st) ? -1 : base.serial;   // (still held: what was saved isn't a state of its own)
    savedSettings = settingsOf (st.project);
}

bool History::atSaved (const AppState& st) const { return base.serial == savedSerial && savedSettings == settingsOf (st.project); }

// ---------------------------------------------------------------- what changed, in words
// "FX Lead: Reverb on", "FX Lead: Delay" (a knob), or just the strip's name
static juce::String fxStep (const juce::String& strip, const FxStrip& a, const FxStrip& b)
{
    for (auto& id : FxStrip::slotIds())
        if (a.isOn (id) != b.isOn (id)) return strip + ": " + FxStrip::slotName (id) + (b.isOn (id) ? " on" : " off");
    const juce::String ids[] = { "filter", "drive", "eq", "comp", "mod", "delay", "reverb" };
    const bool same[] = { a.filter == b.filter, a.drive == b.drive, a.eq == b.eq, a.comp == b.comp, a.mod == b.mod, a.delay == b.delay, a.reverb == b.reverb };
    int changed = 0, at = 0;
    for (int i = 0; i < 7; ++i) if (! same[i]) { ++changed; at = i; }
    return changed == 1 ? strip + ": " + FxStrip::slotName (ids[at]) : strip;
}

History::What History::describeRiff (const Riff& a, const Riff& b)
{
    const auto in = " in " + b.name;
    auto what = [&b] (const juce::String& label, bool run = false) { return What { label, b.id, run }; };

    // ---- layers
    if (b.numLayers() > a.numLayers())
        return what (b.numLayers() - a.numLayers() == 1 ? "Add layer " + [&]
        {
            for (int i = 0; i < a.numLayers(); ++i) if (a.names[(size_t) i] != b.names[(size_t) i]) return b.names[(size_t) i];
            return b.names.back();
        }() : "Add layers" + in);
    if (b.numLayers() < a.numLayers())
        return what (a.numLayers() - b.numLayers() == 1 ? "Delete layer " + [&]
        {
            // (two layers can have the same name: their takes tell them apart)
            for (int i = 0; i < b.numLayers(); ++i) if (a.names[(size_t) i] != b.names[(size_t) i] || a.takes[(size_t) i] != b.takes[(size_t) i]) return a.names[(size_t) i];
            return a.names.back();
        }() : "Delete layers" + in);
    if (a.takes != b.takes)
    {
        int n = 0, at = 0, cleared = 0;
        for (int i = b.numLayers(); --i >= 0;)
            if (a.takes[(size_t) i] != b.takes[(size_t) i]) { ++n; at = i; cleared += b.takes[(size_t) i].isEmpty(); }
        if (n == 1) return what ((cleared ? "Clear " : "Change the take of ") + b.names[(size_t) at]);
        return what ((cleared == n ? "Clear all layers" : "Change takes") + in);
    }
    if (a.names != b.names)
        for (int i = 0; i < b.numLayers(); ++i)
            if (a.names[(size_t) i] != b.names[(size_t) i]) return what ("Rename layer " + a.names[(size_t) i], true);

    // ---- the riff itself (a new length or time signature also changes the drum pattern)
    if (a.name != b.name) return what ("Rename " + a.name);
    if (a.beatsPerBar != b.beatsPerBar || a.beatUnit != b.beatUnit) return what ("Time signature of " + b.name, true);
    if (a.bars != b.bars) return what ("Length of " + b.name, true);
    if (a.bpm != b.bpm) return what ("Tempo of " + b.name, true);
    if (a.gain != b.gain) return what ("RIFF GAIN of " + b.name, true);

    // ---- the Virtual Drummer and the Virtual Bassist
    if (! (a.drums == b.drums))
    {
        const auto &x = a.drums, &y = b.drums;
        auto rest = x;   // y, if only this one thing changed
        if (rest.enabled = y.enabled; rest == y) return what (juce::String (y.enabled ? "Drums on" : "Drums off") + in);
        rest = x; if (rest.intensity = y.intensity; rest == y) return what ("Drum intensity" + in, true);
        rest = x; if (rest.swing = y.swing; rest == y) return what ("Drum swing" + in, true);
        rest = x; if (rest.variation = y.variation; rest == y) return what ("Drum variation" + in, true);
        if (x.pattern != y.pattern) return what (y.style != x.style && y.style != "Custom" ? "Drum pattern " + y.style + in : "Edit the drums" + in);
        return what ("Drum settings" + in);
    }
    if (! (a.bass == b.bass))
    {
        if (a.bass.notes != b.bass.notes)
            return what (b.bass.notes.empty() ? "Clear the bass line" + in : b.bass.style == "Edited" ? "Edit the bass line" + in : "Write a bass line" + in);
        return what (a.bass.enabled != b.bass.enabled ? juce::String (b.bass.enabled ? "Bass on" : "Bass off") + in : "Bass settings" + in);
    }
    if (! (a.rack == b.rack)) return what ("Tone of " + b.name, true);
    // ---- FX (2.4.4)
    if (a.fxOff != b.fxOff) return what ("RIFF FX " + juce::String (b.fxOff ? "off" : "on") + in);
    if (a.fxMute != b.fxMute) return what ("RIFF FX " + juce::String (b.fxMute ? "muted" : "unmuted") + in);
    if (a.drumFxOff != b.drumFxOff) return what ("Drum FX " + juce::String (b.drumFxOff ? "off" : "on") + in);
    if (a.bassFxOff != b.bassFxOff) return what ("Bass FX " + juce::String (b.bassFxOff ? "off" : "on") + in);
    if (! (a.drumFx == b.drumFx)) return what (fxStep ("Drum FX of " + b.name, a.drumFx, b.drumFx), true);
    if (! (a.bassFx == b.bassFx)) return what (fxStep ("Bass FX of " + b.name, a.bassFx, b.bassFx), true);
    if (a.drumPlugins != b.drumPlugins) return what ("Drum plugins" + in);
    if (a.bassPlugins != b.bassPlugins) return what ("Bass plugins" + in);
    if (a.fxPlugins != b.fxPlugins) return what ("RIFF FX plugins" + in);
    if (a.fxDrums != b.fxDrums) return what ("Drums " + juce::String (b.fxDrums ? "through" : "out of") + " RIFF FX" + in);
    if (a.fxBass != b.fxBass) return what ("Bass " + juce::String (b.fxBass ? "through" : "out of") + " RIFF FX" + in);
    if (! (a.fx == b.fx)) return what (fxStep ("Riff FX of " + b.name, a.fx, b.fx), true);
    for (size_t i = 0; i < b.mix.size() && i < a.mix.size(); ++i)
        if (a.mix[i].fxOff != b.mix[i].fxOff) return what ("FX " + juce::String (b.mix[i].fxOff ? "off" : "on") + " on " + b.names[i]);
    {
        int changed = 0, at = 0;
        for (size_t i = 0; i < b.mix.size() && i < a.mix.size(); ++i)
            if (! (a.mix[i].fx == b.mix[i].fx)) { ++changed; at = (int) i; }
        if (changed == 1) return what (fxStep ("FX " + b.names[(size_t) at], a.mix[(size_t) at].fx, b.mix[(size_t) at].fx), true);
        if (changed > 1) return what ("Layer FX" + in);
    }
    // ---- a layer's own plugins
    for (size_t i = 0; i < b.mix.size() && i < a.mix.size(); ++i)
    {
        const auto &x = a.mix[i].plugins, &y = b.mix[i].plugins;
        if (std::equal (x.begin(), x.end(), y.begin(), y.end(), [] (auto& p, auto& q) { return p.sameSlot (q); })) continue;
        const auto layer = " on " + b.names[i];
        auto has = [] (const std::vector<PluginSlotState>& v, const juce::String& uid) { return std::any_of (v.begin(), v.end(), [&] (auto& p) { return p.uid == uid; }); };
        for (auto& p : y) if (! has (x, p.uid)) return what ("Add plugin " + p.name + layer);
        for (auto& p : x) if (! has (y, p.uid)) return what ("Remove plugin " + p.name + layer);
        for (size_t k = 0; k < y.size() && k < x.size(); ++k) if (x[k].uid != y[k].uid) return what ("Move plugin " + y[k].name + layer);
        for (size_t k = 0; k < y.size() && k < x.size(); ++k) if (x[k].bypassed != y[k].bypassed) return what (y[k].name + (y[k].bypassed ? " off" : " on") + layer);
        return what ("Plugins" + layer);
    }
    for (size_t i = 0; i < b.mix.size() && i < a.mix.size(); ++i)   // 2.4.5
        if (! (a.mix[i].env == b.mix[i].env)) return what ("Volume envelope of " + b.names[i], true);

    // ---- the mix
    struct Moved { juce::String label; bool run; };
    std::vector<Moved> moved;
    auto lane = [&moved] (const juce::String& name, float v0, float v1, bool m0, bool m1, bool s0, bool s1)
    {
        if (v0 != v1) moved.push_back ({ "Volume " + name, true });
        if (m0 != m1) moved.push_back ({ (m1 ? "Mute " : "Unmute ") + name, false });
        if (s0 != s1) moved.push_back ({ (s1 ? "Solo " : "Unsolo ") + name, false });
    };
    lane ("Drums", a.drumVolume, b.drumVolume, a.drumMute, b.drumMute, a.drumSolo, b.drumSolo);
    lane ("Bass", a.bassVolume, b.bassVolume, a.bassMute, b.bassMute, a.bassSolo, b.bassSolo);
    for (size_t i = 0; i < b.mix.size() && i < a.mix.size(); ++i)
    {
        const auto &x = a.mix[i], &y = b.mix[i];
        lane (b.names[i], x.volume, y.volume, x.mute, y.mute, x.solo, y.solo);
        if (x.pan != y.pan) moved.push_back ({ "Pan " + b.names[i], true });
    }
    if (moved.size() == 1) return what (moved[0].label, moved[0].run);
    if (moved.size() > 1) return what ("Mix of " + b.name);

    if (a.notes != b.notes) return what ("Notes of " + b.name, true);
    return what ("Edit " + b.name);
}

History::What History::describe (const State& a, const State& b)
{
    if (a.sameAs (b)) return {};

    // ---- riffs
    auto find = [] (const State& s, const juce::String& id) -> const Riff* { for (auto& r : s.riffs) if (r->id == id) return r.get(); return nullptr; };
    std::vector<const Riff*> added, removed;
    std::vector<std::pair<const Riff*, const Riff*>> edited;
    for (auto& r : b.riffs)
    {
        if (auto* was = find (a, r->id)) { if (was != r.get() && ! (*was == *r)) edited.push_back ({ was, r.get() }); }
        else added.push_back (r.get());
    }
    for (auto& r : a.riffs) if (find (b, r->id) == nullptr) removed.push_back (r.get());
    if (added.size() == 1 && removed.empty()) return { "Create " + added[0]->name, added[0]->id };
    if (removed.size() == 1 && added.empty()) return { "Delete " + removed[0]->name, removed[0]->id };
    if (! added.empty() || ! removed.empty()) return { added.empty() ? "Delete " + juce::String (removed.size()) + " riffs" : "Add " + juce::String (added.size()) + " riffs", {} };
    if (edited.size() == 1) return describeRiff (*edited[0].first, *edited[0].second);
    if (edited.size() > 1) return { "Edit " + juce::String (edited.size()) + " riffs", {} };

    // ---- song versions (2.4.5)
    if (a.versionName != b.versionName || ! (a.versions == b.versions))
    {
        if (b.versions.size() > a.versions.size()) return { "New version " + b.versionName, {} };
        if (b.versions.size() < a.versions.size()) return { "Delete version " + a.versionName, {} };
        if (a.song == b.song) return { "Rename version " + b.versionName, {} };
        return { "Switch to version " + b.versionName, {} };
    }
    // ---- the song
    if (! (a.song == b.song))
    {
        auto nameOf = [&] (const SongBlock& k) { auto* r = find (b, k.riffId); return r != nullptr ? r->name : juce::String ("a riff"); };
        if (b.song.size() == a.song.size() + 1)
        {
            size_t i = 0;
            while (i < a.song.size() && a.song[i] == b.song[i]) ++i;
            return { "Add " + nameOf (b.song[i]) + " to the song", {} };
        }
        if (a.song.size() == b.song.size() + 1)
        {
            size_t i = 0;
            while (i < b.song.size() && a.song[i] == b.song[i]) ++i;
            return { "Take " + nameOf (a.song[i]) + " out of the song", {} };
        }
        if (a.song.size() == b.song.size())
        {
            int differ = 0; size_t at = 0;
            for (size_t i = 0; i < a.song.size(); ++i) if (! (a.song[i] == b.song[i])) { ++differ; at = i; }
            if (differ == 1 && a.song[at].riffId == b.song[at].riffId) return { "Repeats of " + nameOf (b.song[at]), {} };
        }
        return { "Arrange the song", {} };
    }

    // ---- plugins (the drum plugin before the kit: choosing one changes both)
    if (a.drumPluginUid != b.drumPluginUid) return { b.drumPluginUid.isNotEmpty() ? juce::String ("Drum plugin") : "Drum kit " + b.drumKit, {} };
    if (a.plugins != b.plugins)
    {
        auto has = [] (const State& s, const juce::String& uid) { return std::any_of (s.plugins.begin(), s.plugins.end(), [&] (auto& p) { return p.uid == uid; }); };
        for (auto& p : b.plugins) if (! has (a, p.uid)) return { "Add plugin " + p.name, {} };
        for (auto& p : a.plugins) if (! has (b, p.uid)) return { "Remove plugin " + p.name, {} };
        for (size_t i = 0; i < b.plugins.size(); ++i) if (a.plugins[i].uid != b.plugins[i].uid) return { "Move plugin " + b.plugins[i].name, {} };
        for (size_t i = 0; i < b.plugins.size(); ++i) if (a.plugins[i].bypassed != b.plugins[i].bypassed) return { b.plugins[i].name + (b.plugins[i].bypassed ? " off" : " on"), {} };
    }

    // ---- the song's sounds
    if (a.drumKit != b.drumKit) return { "Drum kit " + b.drumKit, {} };
    if (a.bassInstrument != b.bassInstrument) return { "Bass " + b.bassInstrument, {} };
    if (a.drumRoom != b.drumRoom) return { "Drum room", {} };
    if (a.drumRoomLevel != b.drumRoomLevel) return { "Drum room level", {}, true };
    if (! (a.songFx == b.songFx)) return { fxStep ("MASTER FX", a.songFx, b.songFx), {}, true };
    if (a.songFxDrums != b.songFxDrums || a.songFxBass != b.songFxBass) return { "MASTER FX on the drummer and bassist", {}, true };
    if (! (a.drumNotes == b.drumNotes) || a.drumMidiChannel != b.drumMidiChannel) return { "Drum plugin notes", {} };
    return { "Edit the song", {} };
}
