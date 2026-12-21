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

// A layer's mix in one riff. Every riff has its own (so a guitar can sit left in the verse
// and right in the chorus).
struct LayerMix
{
    juce::String icon;   // its instrument (LayerIcons.h); empty: the one its name suggests. Kept here so it goes wherever the layer does.
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
    FxStrip fx;          // 2.4.4: Layer FX, on this layer's recorded sound (goes with the layer, like its icon)
    bool operator== (const LayerMix&) const = default;
};

struct Riff
{
    juce::String id, name;
    int bars = 4;
    double bpm = 120;   // each riff has its own tempo (2.4.0: to 0.01 BPM, so RiffWorks tempos come across exactly)
    int beatsPerBar = 4;   // and time signature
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
    bool fxDrumsBass = true;           // ...with the drums and bass in it too (else just the layers)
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

struct PluginSlotState
{
    juce::String descriptionXml;   // PluginDescription as XML
    juce::String name;
    juce::String stateBase64;
    bool bypassed = false;
    juce::String uid;              // which plugin this is while the song is open (not saved), so undo can bring it back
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
    std::vector<Riff> riffs;
    std::vector<SongBlock> song;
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
    FxStrip songFx;                       // 2.4.4: Song FX (FX4ALL), on everything that plays, before the master limiter
    bool songFxDrums = true, songFxBass = true;   // FX4ALL on the Virtual Drummer / Virtual Bassist too
    std::map<juce::String, Take> takes;
    int loadedVersion = 3;   // the file format it was opened from (not saved): before 3, its layers were the song's and were moved into each riff
    // A comped take's pieces, by the comp take's id, so it can be edited again (Comp.h). Their
    // takes are saved with the song even when no layer plays them.
    std::map<juce::String, std::vector<CompPiece>> comps;
    // The takes a song (or just the riffs in `only`) needs: what its layers play, and what their comps are made of.
    std::set<juce::String> takesUsed (const juce::StringArray* only = nullptr) const;

    Riff* findRiff (const juce::String& id);
    const Riff* findRiff (const juce::String& id) const;
    double riffSeconds (const Riff& r) const { return r.bars * r.beatsPerBar * 60.0 / r.bpm; }
    double songSeconds() const;
    std::vector<juce::String> songSegments() const;   // riff ids, repeats expanded
    // A new riff, with no layers yet (like RiffWorks: recording makes the first). With 'like', it
    // has that riff's drum and bass lane levels and tone.
    Riff makeRiff (const juce::String& name, const Riff* like = nullptr) const;
    // DUPLICATE: a copy of the riff with its own id, layers and takes included (they share audio).
    Riff duplicateRiff (const Riff&, const juce::String& name) const;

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
bool loadProjectFile (Project&, const juce::File&, juce::String& error);   // also reads files from the Electron version

// Where a tone (NAM capture or IR id) plays in the song: "Verse · amp", "Solo · pedal 1"... (Tones window)
juce::StringArray toneUsesInSong (const Project& p, const juce::String& toneId);
