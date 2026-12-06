// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

namespace sfz { class Sfizz; }

// =====================================================================================
// Downloadable Virtual Drummer kits, played by sfizz (https://sfz.tools/sfizz, BSD-2-Clause).
// These kits use the full SFZ/ARIA language (macros, includes, round-robins, several
// microphones mixed by controllers, hi-hat pedal CCs), which sfizz implements; it also
// streams samples from disk, so a large kit doesn't have to sit in memory.
// =====================================================================================

// Which kit notes RiffForge's seven drum lanes play.
struct KitLaneMap
{
    int kick = 36, snare = 38, hatClosed = 42, hatOpen = 46, ride = 51;
    int crash1 = 49, crash2 = 57;
    int tomHigh = 48, tomMid = 45, tomFloor = 41;
    // Some kits open/close the hi-hat with a pedal controller instead of separate notes.
    int hatCC = -1, hatClosedValue = 127, hatOpenValue = 0;
    float trim = 1.0f;   // level match with the other kits
};

class SfzKitPlayer
{
public:
    SfzKitPlayer();
    ~SfzKitPlayer();

    // Blocking: parses the kit and preloads the start of every sample. Call off the audio thread.
    bool load (const juce::File& sfzFile, const KitLaneMap& map, juce::String& error);
    bool isLoaded() const { return loaded; }
    juce::String getKitId() const { return kitId; }
    void setKitId (const juce::String& id) { kitId = id; }

    // Not while rendering.
    void prepare (double sampleRate, int maxBlock);
    double sampleRate() const { return rate; }
    // Offline renders wait for every sample to be read instead of streaming in real time.
    void setOffline (bool offline);

    // Audio thread. lane is Lane::*, velocity 0..1, barPos 0..1 (toms walk down in fills).
    void trigger (int lane, int midiVelocity, float barPos, juce::uint32 hitCount);
    void render (float* L, float* R, int n, float gain);
    void silence();

    int numRegions() const;
    int numActiveVoices() const;
    const KitLaneMap& laneMap() const { return map; }

private:
    std::unique_ptr<sfz::Sfizz> synth;
    KitLaneMap map;
    bool loaded = false;
    juce::String kitId;
    int maxBlock = 512;
    double rate = 48000.0;
    std::vector<float> bufL, bufR;
    float level = 1.0f;
};
