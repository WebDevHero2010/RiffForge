// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "AmpRack.h"

constexpr int kNumTracks = 8;

namespace Lane { enum { crash, ride, ohh, chh, tom, snare, kick, count }; }

struct DrumPart
{
    bool enabled = true;
    juce::String style = "Rock";
    float swing = 0.0f;
    int unit = 16;             // 16 = 16th swing, 8 = 8th-note shuffle
    bool crashOnStart = true;
    bool fill = false;
    std::array<std::vector<uint8_t>, Lane::count> pattern;  // one bar; 0 off, 1 hit, 2 accent
    int steps() const { return (int) pattern[0].size(); }
};

struct Riff
{
    juce::String id, name;
    int bars = 4;
    juce::String notes;
    DrumPart drums;
    std::array<juce::String, kNumTracks> takes;   // take ids, empty = no take
    int numTakes() const { int n = 0; for (auto& t : takes) n += t.isNotEmpty(); return n; }
};

struct Track
{
    juce::String name;
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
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
    int bpm = 120, beatsPerBar = 4;
    bool metronome = true, countIn = true;
    int latencyOffsetMs = 0;            // added on top of the driver-reported latency
    std::array<Track, kNumTracks> tracks;
    float drumVolume = 0.8f;
    bool drumMute = false, drumSolo = false;
    std::vector<Riff> riffs;
    std::vector<SongBlock> song;
    RackSettings rack;
    std::vector<PluginSlotState> plugins;
    std::map<juce::String, Take> takes;

    Riff* findRiff (const juce::String& id);
    const Riff* findRiff (const juce::String& id) const;
    double riffSeconds (const Riff& r) const { return r.bars * beatsPerBar * 60.0 / bpm; }
    double songSeconds() const;
    std::vector<juce::String> songSegments() const;   // riff ids, repeats expanded
    Riff makeRiff (const juce::String& name) const;

    static Project createDefault();
};

juce::String newId();

// .riffforge files are zip archives: project.json + takes/<id>.flac
bool saveProjectFile (const Project&, const juce::File&, juce::String& error, const juce::StringArray* onlyRiffs = nullptr);
bool loadProjectFile (Project&, const juce::File&, juce::String& error);   // also reads files from the Electron version
