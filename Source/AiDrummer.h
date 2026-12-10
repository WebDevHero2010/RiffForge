// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "Project.h"

// AI DRUMMER: listens to a recorded riff and writes a drum part that follows its rhythm.
//
//  1. Rhythm  - finds where the notes start (onsets) in a recording, on a 16th-note grid.
//  2. Model   - Magenta's GrooVAE "tap2drum" (Drumify): turns that rhythm ("taps") into a full,
//               human-sounding groove for kick, snare, hi-hats, toms and cymbals.
//               Google Magenta, Apache-2.0. Downloaded on first use, not shipped (Library).
//  3. Part    - the groove as a Virtual Drummer pattern, so it can be edited, saved and exported
//               like any other.
//
// The model runs on the CPU with Eigen in a few milliseconds, off the audio thread.
namespace AiDrummer
{
    // ------------------------------------------------------------------ rhythm
    struct Rhythm
    {
        std::vector<float> strength;   // per 16th step: 0 = no note, else how hard (0..1)
        std::vector<float> offset;     // per step: where in it the note landed, -0.5..0.5 of a step
        int numSteps() const { return (int) strength.size(); }
        int numNotes() const { int n = 0; for (auto s : strength) n += s > 0; return n; }
    };

    // Onsets of a recording (any channels; mixed to mono), from 'startSeconds', on a grid of
    // numSteps steps of stepSeconds each.
    Rhythm detect (const juce::AudioBuffer<float>&, double sampleRate, double stepSeconds, int numSteps, double startSeconds = 0);
    // Several layers heard together (the louder note wins each step).
    Rhythm combine (const std::vector<Rhythm>&);
    // A busy riff's accents: when more than maxDensity of the steps have notes, just its
    // strongest notes (with a little preference for the beat). A drummer locks onto those.
    Rhythm accents (const Rhythm&, float maxDensity);
    // The rhythm of a riff's recordings: one layer, or all of them (layer -1), over its first
    // maxBars bars.
    Rhythm listen (const Project&, const Riff&, int layer, int maxBars = 4);

    // ------------------------------------------------------------------ model
    // GrooVAE's 9 drum classes, in its order.
    namespace Drum { enum { kick, snare, closedHat, openHat, lowTom, midTom, highTom, crash, ride, count }; }

    struct Hit { bool on = false; float velocity = 0, offset = 0; };
    using GrooveStep = std::array<Hit, Drum::count>;

    class Model
    {
    public:
        Model();
        ~Model();
        // A Magenta.js checkpoint folder (config.json, weights_manifest.json and its weight files).
        bool load (const juce::File& folder, juce::String& error);
        bool isLoaded() const;
        int stepsPerChunk() const;   // 32 for the 2-bar model

        // taps: one rhythm chunk of stepsPerChunk() steps. variation < 0 = the model's single most
        // likely groove; 0..1 = sampled, more surprising as it rises. seed makes it repeatable.
        std::vector<GrooveStep> drumify (const Rhythm& taps, float variation, juce::int64 seed) const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    // ------------------------------------------------------------------ part
    // The model's groove as a pattern of 'bars' bars of 'beats' quarter notes.
    // Toms go to the tom lane; quiet hits become ghost notes, hard ones accents.
    DrumPart toPart (const std::vector<GrooveStep>&, int beats, int bars);

    struct Options
    {
        float variation = 0.3f;    // 0 = steady, 1 = adventurous
        juce::int64 seed = 1;      // another seed, another groove (TRY ANOTHER)
        int takes = 12;            // grooves tried per 2 bars; the best fit to the riff is kept
        bool keepBackbeat = true;  // a bar the model left without snare or kick gets them
        float maxDensity = 0.45f;  // busier riffs (notes on most 16ths): the drummer follows their accents
        int maxBars = 4;           // the Virtual Drummer's longest pattern
    };
    // How well a groove fits a riff's rhythm (higher is better).
    float score (const std::vector<GrooveStep>&, const Rhythm& riff, int stepsPerBar);

    // The whole thing: rhythm of a riff -> its drum part. Riffs longer than maxBars use their
    // first maxBars bars (the pattern then loops, like any other).
    std::optional<DrumPart> generate (const Model&, const Rhythm&, int beats, int bars, const Options&, juce::String& error);

    // ------------------------------------------------------------------ library
    // Where the model lives once downloaded, and how to get it (like the drum kits).
    namespace Library
    {
        juce::File folder();                  // <app data>/RiffForge/AI Drummer/tap2drum_2bar
        void setFolderForTesting (const juce::File&);
        const juce::String& sourceUrl();      // Magenta's checkpoint folder
        struct File { const char* name; const char* sha256; };
        const std::vector<File>& files();     // what's downloaded, with the checksums it must match
        constexpr int downloadMB = 16;
        bool isInstalled();

        // Downloads the model (background thread), checking every file; installs it only when
        // all of it arrived intact. done() is called on the message thread: empty = installed.
        void download (std::function<void (juce::String error)> done);
        bool isDownloading();

        // The model, loaded once and shared (any thread). Null with error when not installed or broken.
        std::shared_ptr<const Model> model (juce::String& error);
    }
}
