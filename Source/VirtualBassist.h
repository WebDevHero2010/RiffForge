// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "Project.h"

// VIRTUAL BASSIST: listens to a recorded riff and writes a bass line for it.
//
//  1. Hear   - where the riff's notes start (the AI Drummer's onset detection) and, for each,
//              its lowest pitch: the note itself, or the root of a chord. A pitch's harmonics
//              are summed (subharmonic summation), so distortion and power chords (whose fifth
//              and octave are harmonics of the root) still give the root.
//  2. Write  - a bass line in a style: doubling the riff an octave down, driving root 8ths,
//              roots on the drummer's kicks, long notes, or a groove with octaves and fifths.
//
// Everything runs on the user's computer, in a few milliseconds, off the audio thread.
namespace Bassist
{
    // ------------------------------------------------------------------ hear
    struct HeardNote
    {
        int step = 0;          // 16th step it starts on
        int length = 1;        // steps until the next note (or the sound stops)
        float pitch = 0;       // its lowest pitch, as a (fractional) MIDI note; 0 = none heard
        float strength = 0;    // how hard it was played, 0..1
        float confidence = 0;  // how clearly the pitch stood out, 0..1
    };

    // The lowest pitch in some audio (Hz), or 0 if there's no clear one. Searches loHz..hiHz.
    float lowestPitch (const float* mono, int n, double sampleRate, float loHz = 38.0f, float hiHz = 420.0f, float* confidence = nullptr);

    // The notes of a recording, on a grid of numSteps 16ths of stepSeconds each.
    std::vector<HeardNote> hear (const juce::AudioBuffer<float>&, double sampleRate, double stepSeconds, int numSteps, double startSeconds = 0);
    // Several layers heard together: each step's lowest pitched note.
    std::vector<HeardNote> combine (const std::vector<std::vector<HeardNote>>&, int numSteps);
    // A layer that's a bass already (by its name): "all layers" leaves it out.
    bool isBassLayer (const Project&, int layer);
    // A riff's recorded layers (layer -1: all of them but bass layers), over its first maxBars bars.
    std::vector<HeardNote> listen (const Project&, const Riff&, int layer, int maxBars = 8);

    // ------------------------------------------------------------------ write
    enum class Style { followRiff, rootEighths, lockToKick, longNotes, groove };
    struct StyleInfo { Style style; const char* name; const char* about; };
    const std::vector<StyleInfo>& styles();
    Style styleFromName (const juce::String&);

    struct Options
    {
        Style style = Style::followRiff;
        int lowest = 28;           // the instrument's lowest note (E1; 23 = a 5-string's low B)
        int octave = 0;            // -1, 0 or +1 octave from where the bassist would play it
        float variation = 0.3f;    // 0 = plain, 1 = busier, more passing notes
        juce::int64 seed = 1;
        int maxBars = 8;
        const DrumPart* drums = nullptr;   // the riff's drum part, for Lock to the kick and accents
    };

    // The pitch class (0 = C) the bassist hears as each step's root: in each 8th note, the
    // riff's pitch that sounds most (hard, long and clear), held until the next one.
    std::vector<int> roots (const std::vector<HeardNote>&, int numSteps);

    // The bass line for a riff of 'beats' quarter notes per bar and 'bars' bars.
    std::optional<BassPart> write (const std::vector<HeardNote>&, int beats, int bars, const Options&, juce::String& error);

    // Note names for the UI ("E1", "F#2").
    juce::String noteName (int midi);
}
