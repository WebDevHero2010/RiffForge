// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <set>
#include "AmpRack.h"
#include "FxStrip.h"
#include "SfzKit.h"

constexpr int kMaxLayers = 99;   // layers per riff (2.4.0; was 16 for the whole song)

namespace Lane { enum { crash, ride, ohh, chh, tom, snare, kick, count }; }

// Drum steps: off, hit, accent, ghost (a quiet hit)
namespace Step { enum : uint8_t { off = 0, hit = 1, accent = 2, ghost = 3 }; }

struct DrumPart
{
    bool enabled = true;
    juce::String style = "Rock";        // the pattern's name, as shown ("Custom" once edited)
    juce::String patternId = "rf:rock"; // where it came from in the pattern library (see DrumPatterns.h)
    juce::String genre = "Rock";
    float swing = 0.0f;
    int unit = 16;             // 16 = 16th swing, 8 = 8th-note shuffle
    bool crashOnStart = true;
    bool fill = false;
    int bars = 1;              // the pattern's length: 1, 2 or 4 bars looped through the riff, or the whole riff (up to 64)
    bool wholeRiff = false;    // WHOLE RIFF: the part is as long as its riff, and follows the riff's length
    float intensity = 0.5f;    // how hard the drummer plays it: 0 calm, 0.5 as written, 1 all-out
    float variation = 0.0f;    // VARIATION (2.4.0): 0 the same every pass; up to 1, each pass a little different (Drums.h riffStep)
    juce::String part;         // PART (2.4.0): Intro, Verse, Chorus... of the session (the pattern), made by DrumParts::make; empty = the pattern as it is
    std::array<std::vector<uint8_t>, Lane::count> pattern;  // 16th steps for all its bars (Step::)
    int length() const { return (int) pattern[0].size(); }
    int stepsPerBar() const { return bars > 0 ? length() / bars : length(); }
    bool operator== (const DrumPart&) const = default;   // (undo compares the song with how it was: History.h)
};

// The Virtual Bassist's part in one riff: notes on a 16th grid, looped through the riff.
struct BassNote
{
    int step = 0;          // where it starts, in 16ths from the start of the part
    int length = 2;        // how long it's held, in 16ths
    int pitch = 28;        // concert pitch as a MIDI note (the low E string is E1 = 28)
    uint8_t velocity = 100;
    bool operator== (const BassNote& o) const { return step == o.step && length == o.length && pitch == o.pitch && velocity == o.velocity; }
};

struct BassPart
{
    bool enabled = false;
    juce::String style;            // how it was written ("Follow the riff", "Root eighths", ...)
    int bars = 1;                  // its length (1 to 8 bars), looped through the riff
    int stepsPerBar = 16;          // the riff's beats per bar x 4
    std::vector<BassNote> notes;
    int length() const { return bars * stepsPerBar; }
    bool operator== (const BassPart&) const = default;
};

struct PluginSlotState
{
    juce::String descriptionXml;   // PluginDescription as XML
    juce::String name;
    juce::String stateBase64;
    bool bypassed = false;
    juce::String uid;              // which plugin this is while the song is open (not saved), so undo can bring it back
    // The same plugin in the same place, on or off alike (its settings aside: see LayerMix::plugins)
    bool sameSlot (const PluginSlotState& o) const { return uid == o.uid && name == o.name && bypassed == o.bypassed && descriptionXml == o.descriptionXml; }
    bool operator== (const PluginSlotState& o) const { return sameSlot (o); }
};

// 2.4.5: a point on a layer's volume envelope: where (in the riff's beats, from its start) and how loud
// (0 = silent, 1 = as the take is). Between points the level glides in a straight line; before the first
// and after the last it holds. No points: no envelope.
struct EnvPoint
{
    double beat = 0;
    float gain = 1.0f;
    bool operator== (const EnvPoint&) const = default;
};
struct Envelope
{
    std::vector<EnvPoint> points;   // sorted by beat
    bool active() const { return ! points.empty(); }
    float at (double beat) const;   // the level at that beat
    void add (double beat, float gain);   // a point (replacing one on the same beat); returns nothing, keeps them sorted
    // A section silent, with short fades either side so it doesn't click (fade in beats)
    void silence (double from, double to, double fade);
    bool operator== (const Envelope&) const = default;
};

// A layer's mix in one riff. Every riff has its own (so a guitar can sit left in the verse
// and right in the chorus).
struct LayerMix
{
    juce::String icon;   // its instrument (LayerIcons.h); empty: the one its name suggests. Kept here so it goes wherever the layer does.
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
    FxStrip fx;          // 2.4.4: Layer FX, on this layer's recorded sound (goes with the layer, like its icon)
    Envelope env;        // 2.4.5: its volume envelope in this riff (before its FX, so echoes ring on)
    bool fxOff = false;  // its FX switched off as a whole (each effect keeps its settings and whether it's on)
    // The layer's own plugins (PLUGINS on its lane), after its FX and before its volume and pan. They play in
    // the engine (AudioEngine::syncLayerPlugins). stateBase64 is brought up to date when the song is saved or
    // a plugin leaves, so it isn't compared: an edit inside a plugin isn't an undo step.
    std::vector<PluginSlotState> plugins;
    bool operator== (const LayerMix& o) const
    {
        return icon == o.icon && volume == o.volume && pan == o.pan && mute == o.mute && solo == o.solo && fx == o.fx && env == o.env && fxOff == o.fxOff
            && std::equal (plugins.begin(), plugins.end(), o.plugins.begin(), o.plugins.end(), [] (const PluginSlotState& a, const PluginSlotState& b) { return a.sameSlot (b); });
    }
};

struct Riff
{
    juce::String id, name;
    // Its colour in the riff bank and the song (Theme::trackColour 0..5). -1: by its place in the bank, as before;
    // moving a riff gives every riff its colour for good, so each keeps it wherever it goes (AppState::moveRiff).
    int colour = -1;
    // Its place in the riff bank (0 = top left, row by row). -1: right after the riff before it, as before; moving a
    // riff gives every riff its place for good, so the bank can have free slots between riffs (Project::riffSlots).
    int slot = -1;
    int bars = 4;
    double bpm = 120;   // each riff has its own tempo (2.4.0: to 0.01 BPM, so RiffWorks tempos come across exactly)
    int beatsPerBar = 4;   // and time signature: beatsPerBar / beatUnit
    // 2.4.5: real x/8 and x/16 time signatures. The tempo still counts quarter notes (like RiffWorks and every
    // DAW); a beat is the bottom number's note, so 7/8 at 120 is seven eighths at 240 eighths a minute. The
    // drums, bass and metronome play beats of that note (as 7/8 imports did before, as 7/4 at double tempo).
    int beatUnit = 4;      // 4, 8 or 16
    double beatBpm() const { return bpm * beatUnit / 4.0; }   // beats of the bottom number a minute
    juce::String meterText() const { return juce::String (beatsPerBar) + "/" + juce::String (beatUnit); }
    static int validUnit (int u) { return u == 8 || u == 16 ? u : 4; }
    // 2.4.5: RIFF GAIN, the riff's own master (like RiffWorks): the whole riff louder or softer, after its
    // RIFF FX, without changing its mix. 1 = 0 dB; minGainDb..maxGainDb.
    float gain = 1.0f;
    static constexpr float minGainDb = -24.0f, maxGainDb = 6.0f;
    juce::String notes;
    DrumPart drums;
    // The riff's own layers (2.4.0: each riff has its own, like RiffWorks). These three always
    // have the same length: a layer's name, its take (id, empty = no take yet) and its mix.
    std::vector<juce::String> names;
    std::vector<juce::String> takes;
    std::vector<LayerMix> mix;
    int numLayers() const { return (int) names.size(); }
    juce::String layerName (int i) const { return i >= 0 && i < numLayers() ? names[(size_t) i] : juce::String(); }
    float drumVolume = 0.8f;           // the Virtual Drummer's lane in this riff (0 .. maxDrumVolume)
    static constexpr float maxDrumVolume = 2.0f;   // +6 dB (2.3.3; was 1.2): loud InstantDrummer settings in RiffWorks songs need it
    bool drumMute = false, drumSolo = false;
    BassPart bass;                     // the Virtual Bassist
    float bassVolume = 0.8f;           // its lane in this riff
    bool bassMute = false, bassSolo = false;
    RackSettings rack;                 // AMP RACK: the guitar tone for this riff
    FxStrip fx;                        // 2.4.4: Riff FX, on the riff's mix
    bool fxDrums = true, fxBass = true;  // ...with the drums, and the bass, in it too (D and B on the RIFF FX lane)
    bool fxOff = false;                // RIFF FX switched off as a whole (ON on its lane): the effects keep their settings
    bool fxMute = false;               // ...or muted for a moment (M on its lane), to hear the riff without them
    // RIFF FX's own plugins (PLUGINS on its lane): after its FX, on the same mix; ON and M switch them too
    std::vector<PluginSlotState> fxPlugins;
    // The Virtual Drummer's and Bassist's own FX and plugins in this riff (FX and PLUGINS on their lanes), on
    // their sound before it joins the riff's (and RIFF FX)
    FxStrip drumFx, bassFx;
    bool drumFxOff = false, bassFxOff = false;
    std::vector<PluginSlotState> drumPlugins, bassPlugins;
    // every list of plugins in the riff: each layer's, the drums', the bass's and RIFF FX's
    template <typename F> void forEachPluginList (F&& f) { for (auto& m : mix) f (m.plugins); f (drumPlugins); f (bassPlugins); f (fxPlugins); }
    template <typename F> void forEachPluginList (F&& f) const { for (auto& m : mix) f (m.plugins); f (drumPlugins); f (bassPlugins); f (fxPlugins); }
    int numTakes() const { int n = 0; for (auto& t : takes) n += t.isNotEmpty(); return n; }
    // Is anything in this riff soloed? The drum and bass lanes' solo counts only while the Virtual Drummer or
    // Bassist is on: switched off, its lane isn't shown, so nothing would tell why the layers went quiet.
    bool anySolo() const
    {
        bool any = (drumSolo && drums.enabled) || (bassSolo && bass.enabled);
        for (auto& m : mix) any |= m.solo;
        return any;
    }
    bool operator== (const Riff&) const = default;
};

struct SongBlock
{
    juce::String riffId; int repeats = 1;
    bool operator== (const SongBlock&) const = default;
};

// 2.4.5: SONG VERSIONS: other arrangements of the same riffs (a radio edit, a live version, a long intro...).
// The one playing is always Project::song; the others wait here, each with its own name and blocks.
struct SongVersion
{
    juce::String name;
    std::vector<SongBlock> song;
    bool operator== (const SongVersion&) const = default;
};

struct Take
{
    std::shared_ptr<const juce::AudioBuffer<float>> audio;   // stereo
    double sampleRate = 48000.0;
    // Re-amping: the guitar as it came in, before the AMP RACK and PLUGINS (mono, same length and
    // timing as audio). Takes recorded before 2.2 don't have one.
    std::shared_ptr<const juce::AudioBuffer<float>> dry;
};

// Take comping (Comp.h): [start, end) of a layer's comp comes from `take` (samples at the take's rate).
struct CompPiece
{
    juce::String take;
    juce::int64 start = 0, end = 0;
    bool operator== (const CompPiece& o) const { return take == o.take && start == o.start && end == o.end; }
};

// A plugin in the PLUGINS chain, as undo sees it (History.h)
struct PluginRef
{
    juce::String uid, name;
    bool bypassed = false;
    bool operator== (const PluginRef&) const = default;
};

struct Project
{
    juce::String name = "Untitled Song";
    juce::String drumKit = "Black Pearl"; // Virtual Drummer kit for the whole song (see Kits::names)
    juce::String bassInstrument = "Growlybass Lite";   // Virtual Bassist sound for the whole song (see Bass.h)
    double bpm = 120;                     // defaults for new riffs (and for files saved before riffs had their own)
    int beatsPerBar = 4;
    // Tempos are kept to 0.01 BPM, between 40 and 300.
    static double clampBpm (double v) { return juce::jlimit (40.0, 300.0, std::round (v * 100.0) / 100.0); }
    // "120", "117.5" or "93.25": no trailing zeros.
    static juce::String bpmText (double v)
    {
        auto s = juce::String (clampBpm (v), 2);
        if (s.containsChar ('.')) s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        return s;
    }
    bool metronome = true;
    int countInBars = 1;         // LEAD IN: 0 (none) to 4 bars of count-in before recording
    bool loopTakes = false;      // TAKES: LOOP keeps recording pass after pass, each extra take on a new layer
    bool loopMuteTakes = true;   // LOOP mutes the extra take layers; LOOP (NO MUTE) leaves them playing
    int latencyOffsetMs = 0;            // added on top of the driver-reported latency
    juce::String referenceFile;         // 2.4.5: REFERENCE TRACK: a mix to compare the song with (the file's full path; not undone)
    std::vector<Riff> riffs;
    std::vector<SongBlock> song;
    juce::String versionName = "Main";     // 2.4.5: the name of the arrangement in `song`
    // 2.4.5: when the song began as a RiffWorks import: {"app": "RiffWorks", "file": "Song.rws", "importedAt": "2026-12-24",
    // "appVersion": "2.4.5"}. Kept through every save (CloudForge shows these songs as started in RiffWorks).
    juce::var importedFrom;
    // 2.4.5: the id a project shared on CloudForge carries, so a song made from the download finds its original
    // (CloudShare::findRemixSource). Empty for songs that weren't downloaded.
    juce::String sharedId;
    std::vector<SongVersion> versions;     // and the song's other arrangements (SongVersion)
    // Switches to versions[i] (the one playing now takes its place in the list). False if there's no such version.
    bool switchVersion (int i);
    // A riff that's deleted leaves every arrangement
    void removeFromSongs (const juce::String& riffId);
    std::vector<PluginSlotState> plugins; // the PLUGINS chain is the same for the whole song
    // When drumKit is Kits::pluginKit, the Virtual Drummer plays this instrument plugin over MIDI,
    // with these note numbers (General MIDI drums by default).
    PluginSlotState drumPlugin;
    KitLaneMap drumNotes;
    int drumMidiChannel = 1;              // 1-16; the channel the drum plugin listens on
    // The room the Virtual Drummer plays in (DrumRoom.h) and how much of it is heard (0..1).
    // Not added to a drum plugin, which has rooms of its own.
    juce::String drumRoom = "studio";
    float drumRoomLevel = 0.35f;
    FxStrip songFx;                       // 2.4.4: Song FX (MASTER FX), on everything that plays, before the master limiter
    bool songFxDrums = true, songFxBass = true;   // MASTER FX on the Virtual Drummer / Virtual Bassist too
    std::map<juce::String, Take> takes;
    int loadedVersion = 3;   // the file format it was opened from (not saved): before 3, its layers were the song's and were moved into each riff
    // A comped take's pieces, by the comp take's id, so it can be edited again (Comp.h). Their
    // takes are saved with the song even when no layer plays them.
    std::map<juce::String, std::vector<CompPiece>> comps;
    // 2.4.5: time-stretched takes (TakeStretch.h): by the stretched take's id, the take it was stretched from and how
    // much longer it is (new length / original length). The originals are saved with the song, so stretching again
    // always starts from them (no loss from stretching a stretch).
    struct Stretched { juce::String from; double ratio = 1.0; bool operator== (const Stretched&) const = default; };
    std::map<juce::String, Stretched> stretches;
    // The takes a song (or just the riffs in `only`) needs: what its layers play, and what their comps are made of.
    std::set<juce::String> takesUsed (const juce::StringArray* only = nullptr) const;

    Riff* findRiff (const juce::String& id);
    const Riff* findRiff (const juce::String& id) const;
    double riffSeconds (const Riff& r) const { return r.bars * r.beatsPerBar * 60.0 / r.beatBpm(); }
    double songSeconds() const;
    std::vector<juce::String> songSegments() const;   // riff ids, repeats expanded
    // A new riff, with no layers yet (like RiffWorks: recording makes the first). With 'like', it
    // has that riff's drum and bass lane levels and tone.
    Riff makeRiff (const juce::String& name, const Riff* like = nullptr) const;
    // DUPLICATE: a copy of the riff with its own id, layers and takes included (they share audio).
    Riff duplicateRiff (const Riff&, const juce::String& name) const;
    // Where each riff is in the bank (riffs are kept in that order): its own slot, or the one after the riff
    // before it; always after the one before
    std::vector<int> riffSlots() const;
    int riffAtSlot (int slot) const;   // the riff in that slot, -1 if it's free
    int lastRiffSlot() const;          // the last slot with a riff (-1: none)
    // The riff at `from` to slot `toSlot` of the bank: a free slot takes it as it is (its old slot is left free); in a
    // taken one, that riff and the ones right after it move along by one, up to the next free slot. Every riff first
    // keeps the slot and colour it has now, so the colours go with the riffs. The song's blocks stay. False if
    // nothing moved.
    bool moveRiff (int from, int toSlot);
    // 2.4.5: SORT in the riff bank. The riffs fill the bank from the first slot with no gaps, in this order:
    // byName (natural: Riff 2 before Riff 10), bySong (the order they first play in the song; the rest after, as they
    // were) or closeGaps (as they are). Each keeps its colour; layers and the song's blocks stay. False if nothing moved.
    enum class RiffSort { byName, bySong, closeGaps };
    bool sortRiffs (RiffSort);

    static void normalise (Riff&);                     // names, takes and mix the same length (a riff can have none)
    void normalise();                                  // every riff
    static juce::String nextLayerName (const Riff&);
    static int addLayer (Riff&, const juce::String& name = {});   // returns the new index, -1 at the limit
    // Loop recording: a new layer for take number `takeNumber` (2, 3...) of layer `fromLayer` in `riff`,
    // named "<layer> Take N", with that layer's volume and pan, muted so the takes don't all play at
    // once (unless mute is false). Returns its index, -1 at the layer limit.
    static int addTakeLayer (Riff& riff, int fromLayer, int takeNumber, const juce::String& takeId, bool mute = true);
    static void removeLayer (Riff&, int index);
    // MIX TO ALL RIFFS: each of `to`'s layers gets the mix of `from`'s layer with the same name (the
    // second "Rhythm" the second's); layers `from` doesn't have keep theirs. Icons stay as they are.
    static void copyMixByName (const Riff& from, Riff& to);
    // Layer FX: `from`'s layer's FX onto every layer of `to` with that name. Returns how many got them.
    static int copyFxByName (const Riff& from, int layer, Riff& to);
    // Layer names across the song, in order of first use (stems: one per name)
    juce::StringArray layerNamesInSong() const;
    juce::int64 audioBytes() const;   // the takes (and their dry guitars) in memory
    double nativeRate() const;        // the rate most of the song's takes were recorded at (48 kHz with none): lossless exports keep it
    // Dry stems: a copy whose takes play their clean guitar (as recorded, before the amp and effects),
    // each layer at full volume in the centre. Takes without one (before 2.2, imports) are left out.
    Project withDryTakes() const;

    static Project createDefault();   // clean start: empty song, one "Riff 1" with no layers yet
    static Project createDemo();      // two riffs, a song and 8 layers in each (used by tests)
};

juce::String newId();

// .riffforge files are zip archives: project.json + takes/<id>.flac
bool saveProjectFile (const Project&, const juce::File&, juce::String& error, const juce::StringArray* onlyRiffs = nullptr);
// 2.4.5: the song's project.json, as saved in a .riffforge, with what CloudForge shows: "appVersion", "credits"
// for the drum kit and bass ({credit, licence, licenceUrl, homepage}), and "tone3000" {id, url, author, licence}
// on each amp, cab or pedal whose capture came from TONE3000. withoutPluginState leaves out plugins' saved settings
// (CloudForge's project_info, sent when the project file itself isn't shared).
juce::String riffForgeVersion();   // e.g. "2.4.5-beta"
juce::var importMark (const juce::String& app, const juce::String& file);   // a new importedFrom (today, this version)
// 2.4.5: takes out what only means something on this computer, before a song is shared: the folders its plugins are in
// (another computer finds them by their ids), its reference track, and the name of the RiffWorks file it came from.
void prepareForSharing (Project&);
juce::var importMarkForSharing (const juce::var& importedFrom);   // a copy without the RiffWorks file's name (for CloudForge)
juce::var projectJson (const Project&, const juce::StringArray* onlyRiffs = nullptr, bool withoutPluginState = false);
bool loadProjectFile (Project&, const juce::File&, juce::String& error);   // also reads files from the Electron version

// Where a tone (NAM capture or IR id) plays in the song: "Verse · amp", "Solo · pedal 1"... (Tones window)
juce::StringArray toneUsesInSong (const Project& p, const juce::String& toneId);
