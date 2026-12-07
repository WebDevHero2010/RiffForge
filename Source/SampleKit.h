// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// Sampled drum kits for the Virtual Drummer. A kit is an SFZ map plus its samples,
// built into the app (the AVL Drumkits by Glen MacArthur, CC BY-SA 3.0).
//
// Only the SFZ features drum kits need are read: <group>/<region>, key, lokey/hikey,
// lovel/hivel, pan, volume, group and off_by (hi-hat choke). Kits are loaded once and
// kept for the life of the app, so the audio thread can hold plain pointers to them.
// =====================================================================================
struct KitSample
{
    std::vector<int16_t> data;     // mono
    double rate = 44100.0;
    float peak = 0;                // 0..1, for the loudness match
};

struct KitRegion
{
    int lokey = 0, hikey = 127, lovel = 1, hivel = 127;
    float pan = 0.0f;              // -1..1
    float gain = 1.0f;             // from volume=
    int group = 0, offBy = 0;
    const KitSample* sample = nullptr;
};

class SampleKit
{
public:
    juce::String name, credit;
    float trim = 1.0f;                                 // brings the kit to the classic kit's level
    std::vector<KitRegion> regions;
    std::vector<std::unique_ptr<KitSample>> samples;

    const KitRegion* find (int key, int vel) const;
    bool hasKey (int key) const;

    // Parse an SFZ map; 'loadSample' returns the decoded sample for a path in the map (or null to skip it).
    static std::unique_ptr<SampleKit> fromSfz (const juce::String& sfzText,
                                               const std::function<std::unique_ptr<KitSample> (const juce::String&)>& loadSample);
};

namespace Kits
{
    inline const char* classic = "Classic";              // the original synthesized kit
    inline const char* pluginKit = "Drum Plugin";        // an instrument plugin (Kontakt, EZdrummer...) played over MIDI
    const juce::StringArray& names();                     // { "Black Pearl", "Red Zeppelin", "Classic" }
    inline const char* defaultKit() { return "Black Pearl"; }
    juce::String describe (const juce::String& name);     // one line for the panel (credit / what it is)
    // The built-in kit with this name, loading it the first time (thread-safe). Null for Classic or unknown names.
    const SampleKit* get (const juce::String& name);
    void preloadInBackground();
}
