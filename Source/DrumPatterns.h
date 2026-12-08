// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Project.h"

// =====================================================================================
// Drum patterns for the Virtual Drummer, sorted by genre.
//
//   - RiffForge's own patterns (Resources/Patterns/riffforge.json)
//   - grooves from the Groove MIDI Dataset: real drummers, quantised into loops
//     (Resources/Patterns/groove.json, made by Tools/MakePatterns.cpp; CC BY 4.0)
//   - your own: MIDI files you import, kept next to RiffForge's settings
//
// A pattern is 1, 2 or 4 bars of 16th-note steps per lane, each step off, hit, accent or
// ghost. A riff keeps its own copy, so songs play the same on any computer.
// =====================================================================================
struct DrumPattern
{
    juce::String id;             // "rf:rock", "gmd:d3-s1-12", "user:<hash>"
    juce::String name, genre;
    juce::String source;         // "riffforge", "groove" or "user"
    juce::String credit;         // who made it, and the licence
    int beats = 4;               // quarter notes per bar (the riff's time signature)
    int bars = 1;                // 1, 2 or 4
    int bpm = 0;                 // the tempo it was played at (0: any)
    int unit = 16;               // swing: 16 = 16th swing, 8 = 8th-note shuffle
    float swing = 0;
    std::array<std::vector<uint8_t>, Lane::count> steps;   // beats * 4 * bars each

    int stepsPerBar() const { return beats * 4; }
    int length() const { return (int) steps[0].size(); }
    int hitCount() const;
    juce::var toVar() const;
    static std::optional<DrumPattern> fromVar (const juce::var&);
    // Put it in a riff's drum part (fitting it to the riff's time signature).
    void applyTo (DrumPart&, int riffBeatsPerBar) const;
    // The riff's current part, as a pattern (for saving your edits as one of your patterns).
    static DrumPattern fromPart (const DrumPart&, int riffBeatsPerBar);
};

// Reading drum MIDI files: General MIDI drum notes (plus the usual extras) onto the
// Virtual Drummer's lanes, quantised to 16ths, with swing worked out from the playing.
namespace MidiDrums
{
    struct Hit { double beat; int lane; int velocity; };
    struct Performance
    {
        std::vector<Hit> hits;
        int beats = 4;           // quarter notes per bar
        double bpm = 120;
        int ignoredNotes = 0;    // notes that aren't drums the Virtual Drummer has
    };
    // bpmOverride: the tempo the file was really played at, when its tempo events are wrong.
    std::optional<Performance> read (const juce::MidiFile&, juce::String& error, double bpmOverride = 0);
    int laneForNote (int note);   // -1: not a drum we play

    struct Grid
    {
        int beats = 4, unit = 16, bars = 0;
        float swing = 0;
        std::array<std::vector<uint8_t>, Lane::count> cells;   // the whole performance
        int stepsPerBar() const { return beats * 4; }
    };
    Grid quantise (const Performance&);
    // Moves the grid so bar lines fall where the groove's "one" is (kick on 1, snare on 2 and 4).
    void alignDownbeat (Grid&);

    struct Loop
    {
        std::vector<int> barIndex;   // the performance's bars that make the loop, in order
        float typicality = 0;        // how much of the performance plays it (0..1)
        int bars() const { return (int) barIndex.size(); }
    };
    // The groove: the shortest loop (1, 2 or 4 bars) that most of the performance plays,
    // made of its most typical bars (so fills and one-off variations are left out).
    Loop findLoop (const Grid&, int maxBars = 4);
    DrumPattern cut (const Grid&, const Loop&);

    // A whole MIDI file to one pattern. note says which bars were used, when it was long.
    std::optional<DrumPattern> importFile (const juce::File&, juce::String& error, juce::String& note);
    // The other way: a pattern as a General MIDI drum file (for using it in other apps).
    juce::MidiFile toMidi (const DrumPattern&, int repeats = 1);
}

class DrumPatterns : public juce::ChangeBroadcaster
{
public:
    static DrumPatterns& get();

    // Where your imported patterns are kept. Loads them.
    void setUserFolder (const juce::File&);
    juce::File getUserFolder() const { return userFolder; }

    static const juce::StringArray& genres();   // in menu order
    std::vector<DrumPattern> all() const;
    std::vector<DrumPattern> inGenre (const juce::String& genre, int beats = 0) const;   // beats 0: any
    std::optional<DrumPattern> find (const juce::String& id) const;
    // Patterns from before 1.9.5 are named by style ("Rock", "Funk"...).
    std::optional<DrumPattern> findByName (const juce::String& name) const;
    int count (const juce::String& genre = {}, int beats = 0) const;

    juce::String addUser (DrumPattern, juce::String& error);   // returns its id
    bool removeUser (const juce::String& id);
    bool renameUser (const juce::String& id, const juce::String& name, const juce::String& genre);

private:
    DrumPatterns();
    void saveUser() const;
    mutable juce::CriticalSection lock;
    std::vector<DrumPattern> builtIn, user;
    juce::File userFolder;
};

// Lane strings in pattern files: one character per step.
namespace PatternText
{
    juce::String encode (const std::vector<uint8_t>&);            // . x X g
    std::vector<uint8_t> decode (const juce::String&);
}
