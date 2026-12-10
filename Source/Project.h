// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "AmpRack.h"
#include "SfzKit.h"

constexpr int kMaxTracks = 16;   // layers per project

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
    int bars = 1;              // the pattern's length: 1, 2 or 4 bars, looped through the riff
    float intensity = 0.5f;    // how hard the drummer plays it: 0 calm, 0.5 as written, 1 all-out
    std::array<std::vector<uint8_t>, Lane::count> pattern;  // 16th steps for all its bars (Step::)
    int length() const { return (int) pattern[0].size(); }
    int stepsPerBar() const { return bars > 0 ? length() / bars : length(); }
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
};

// A layer's mix in one riff. Every riff has its own (so a guitar can sit left in the verse
// and right in the chorus).
struct LayerMix
{
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
};

struct Riff
{
    juce::String id, name;
    int bars = 4;
    int bpm = 120, beatsPerBar = 4;   // each riff has its own tempo and time signature
    juce::String notes;
    DrumPart drums;
    std::vector<juce::String> takes;   // one slot per layer (take id, empty = no take)
    std::vector<LayerMix> mix;         // one per layer, like takes
    float drumVolume = 0.8f;           // the Virtual Drummer's lane in this riff
    bool drumMute = false, drumSolo = false;
    BassPart bass;                     // the Virtual Bassist
    float bassVolume = 0.8f;           // its lane in this riff
    bool bassMute = false, bassSolo = false;
    RackSettings rack;                 // AMP RACK: the guitar tone for this riff
    int numTakes() const { int n = 0; for (auto& t : takes) n += t.isNotEmpty(); return n; }
};

struct Track
{
    juce::String name;                 // layer names are shared; volume, pan, mute and solo live in each riff (Riff::mix)
};

struct SongBlock { juce::String riffId; int repeats = 1; };

struct Take
{
    std::shared_ptr<const juce::AudioBuffer<float>> audio;   // stereo
    double sampleRate = 48000.0;
};

struct PluginSlotState
{
    juce::String descriptionXml;   // PluginDescription as XML
    juce::String name;
    juce::String stateBase64;
    bool bypassed = false;
};

struct Project
{
    juce::String name = "Untitled Song";
    juce::String drumKit = "Black Pearl"; // Virtual Drummer kit for the whole song (see Kits::names)
    juce::String bassInstrument = "Growlybass Lite";   // Virtual Bassist sound for the whole song (see Bass.h)
    int bpm = 120, beatsPerBar = 4;       // defaults for new riffs (and for files saved before riffs had their own)
    bool metronome = true, countIn = true;
    int latencyOffsetMs = 0;            // added on top of the driver-reported latency
    std::vector<Track> tracks;            // the layers (shared by every riff)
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
    std::map<juce::String, Take> takes;

    Riff* findRiff (const juce::String& id);
    const Riff* findRiff (const juce::String& id) const;
    double riffSeconds (const Riff& r) const { return r.bars * r.beatsPerBar * 60.0 / r.bpm; }
    double songSeconds() const;
    std::vector<juce::String> songSegments() const;   // riff ids, repeats expanded
    // A new riff. With 'like', it starts with that riff's mix and tone (not its takes or drums).
    Riff makeRiff (const juce::String& name, const Riff* like = nullptr) const;

    int numTracks() const { return (int) tracks.size(); }
    void normalise();                                  // keep every riff's take list in step with the layers
    int addTrack (const juce::String& name);           // returns the new index, -1 if at the limit
    void removeTrack (int index);                      // removes the layer from every riff
    juce::String nextTrackName() const;

    static Project createDefault();   // clean start: empty song, one "Untitled Riff", 3 layers
    static Project createDemo();      // two riffs, a song and 8 layers (used by tests)
};

juce::String newId();

// .riffforge files are zip archives: project.json + takes/<id>.flac
bool saveProjectFile (const Project&, const juce::File&, juce::String& error, const juce::StringArray* onlyRiffs = nullptr);
bool loadProjectFile (Project&, const juce::File&, juce::String& error);   // also reads files from the Electron version
