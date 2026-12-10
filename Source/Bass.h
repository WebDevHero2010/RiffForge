// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

namespace sfz { class Sfizz; }

// =====================================================================================
// The Virtual Bassist's sounds: sampled bass guitars in SFZ, played by sfizz.
//  - Growlybass Lite is built in (a trimmed Growlybass, see Tools/basses).
//  - Bigger basses download like the drum kits (BassLibrary in KitLibrary.h).
// =====================================================================================

struct BassInstrument
{
    juce::String id;             // shown, and saved with songs
    juce::String description, credit, licence, licenceUrl, homepage;
    juce::String sfzName;        // the instrument file, inside its folder
    int keyOffset = 12;          // MIDI note = concert pitch + this (Karoryfer maps basses an octave up)
    int lowest = 28;             // its lowest concert pitch (E1; 23 = B0 on a 5-string)
    float trim = 1.0f;           // level, matched across basses
    bool builtIn = false;
};

namespace Basses
{
    const juce::String& defaultBass();          // "Growlybass Lite"
    const BassInstrument& builtIn();
    // Every bass the song can choose: the built-in one, then the downloadable ones.
    std::vector<const BassInstrument*> all();
    const BassInstrument* find (const juce::String& id);
    // The built-in bass's files, written out from the app the first time they're needed
    // (sfizz plays from disk). Any thread; returns the .sfz file (empty file on failure).
    juce::File builtInFile (juce::String& error);
    void setFolderForTesting (const juce::File&);
}

// One bass guitar, played by sfizz. Notes are concert pitch (E1 = 28).
class BassPlayer
{
public:
    BassPlayer();
    ~BassPlayer();
    // Blocking: reads the instrument and preloads its samples. Off the audio thread.
    bool load (const juce::File& sfz, const BassInstrument&, juce::String& error);
    bool isLoaded() const { return loaded; }
    const juce::String& getId() const { return id; }
    const BassInstrument& instrument() const { return inst; }

    // Not while rendering.
    void prepare (double sampleRate, int maxBlock);
    double sampleRate() const { return rate; }
    void setOffline (bool);

    // Audio thread.
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);
    void render (float* L, float* R, int n, float gain);
    void silence();

    int numRegions() const;
    int numActiveVoices() const;

private:
    std::unique_ptr<sfz::Sfizz> synth;
    BassInstrument inst;
    juce::String id;
    bool loaded = false;
    int maxBlock = 512;
    double rate = 48000.0;
    std::vector<float> bufL, bufR;
};
