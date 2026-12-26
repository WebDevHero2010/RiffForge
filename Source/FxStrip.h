// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <array>
#include <JuceHeader.h>

// An FX strip (2.4.4): seven effects in a fixed order, for mixing what's been recorded.
//   Filter -> Drive -> EQ -> Compressor -> Modulation -> Delay -> Reverb
// There's one on every layer (its recorded sound), one on every riff (the riff's mix, with or without
// the drums and bass) and one on the song (everything, before the master limiter). Every slot starts
// off; a strip with nothing on costs nothing. None of them delays the sound (no latency to make up).
// The settings are in the units shown (Hz, dB, ms, %), so the knobs and the DSP read the same numbers.
struct FxStrip
{
    struct Filter
    {
        bool on = false;
        juce::String type = "low";   // low (low-pass), high (high-pass), band (band-pass)
        float cutoff = 4000;         // Hz, 40 .. 18000
        float resonance = 1;         // 0 .. 10
        // 2.4.5 (RiffWorks' Attaq): "fixed" stays put (a wah left in one spot); "envelope" opens up as you
        // play harder (an auto-wah); "sequence" steps through a pattern in time with the riff. Sensitivity:
        // how far it opens on a hard note, or on a step that's all the way up.
        juce::String mode = "fixed";
        float sensitivity = 5;       // 0 .. 10
        int numSteps = 8;            // sequence: 4, 6 or 8
        juce::String stepLength = "1/8";   // sequence: 1/4, 1/8, 1/16 (a step)
        std::array<float, 8> steps { 1.0f, 0.25f, 0.6f, 0.1f, 0.85f, 0.3f, 0.7f, 0.0f };   // sequence: 0 .. 1 each
        bool operator== (const Filter&) const = default;
    } filter;
    struct Drive
    {
        bool on = false;
        // soft (warm saturation), hard (clipping), fuzz (lopsided, buzzy), crush (bits and rate); 2.4.5: "bands"
        // (RiffWorks' TripWire), the sound split in three, each band with its own level, compression and drive
        juce::String type = "soft";
        float amount = 4;            // 0 .. 10
        float tone = 6;              // 0 .. 10 (dark .. bright)
        float mix = 100;             // %
        struct Band
        {
            float level = 0;         // dB, -24 .. +12
            float comp = 0;          // 0 .. 10 (none .. squashed)
            float drive = 12;        // dB into the distortion, 0 .. 36
            juce::String shape = "off";   // the distortion: off, soft, hard, fuzz
            bool operator== (const Band&) const = default;
        };
        std::array<Band, 3> bands;   // low, mid, high
        float lowX = 400, highX = 4000;   // Hz: the crossovers (low/mid 60 .. 2000, mid/high 800 .. 12000)
        int editBand = 1;            // the band its knobs show (0 low .. 2 high)
        bool operator== (const Drive&) const = default;
    } drive;
    struct Eq
    {
        bool on = false;
        float low = 0, mid = 0, high = 0;   // dB, -15 .. +15 (low shelf 120 Hz, mid peak, high shelf 6 kHz)
        float midFreq = 1000;               // Hz, 200 .. 5000
        // 2.4.5 (RiffWorks' No Equal): the shelves can move, and a low cut and a high cut (0 = off)
        float lowFreq = 120;                // Hz, 40 .. 500
        float highFreq = 6000;              // Hz, 1500 .. 12000
        float lowCut = 0;                   // Hz, 0 (off) or 20 .. 500
        float highCut = 0;                  // Hz, 0 (off) or 1000 .. 20000
        bool operator== (const Eq&) const = default;
    } eq;
    struct Comp
    {
        bool on = false;
        float threshold = -18;       // dB, -50 .. 0
        float ratio = 4;             // 1 .. 20
        float attack = 10;           // ms, 0.5 .. 100
        float release = 150;         // ms, 20 .. 1000
        float makeup = 0;            // dB, 0 .. 24
        bool operator== (const Comp&) const = default;
    } comp;
    struct Mod
    {
        bool on = false;
        // chorus, flanger, tremolo, vibrato; 2.4.5 (RiffWorks' Tempest): phaser, autopan, and a swept
        // lowpass, bandpass or highpass filter
        juce::String type = "chorus";
        juce::String shape = "sine";    // 2.4.5: sine, triangle, square, saw, random
        juce::String sync = "off";      // 2.4.5: off (rate in Hz), or one sweep every 2/1, 1/1, 1/2, 1/4, 1/8, 1/16 (of a 4/4 bar), or 1/4t, 1/8t, 1/16t (triplets)
        float rate = 1.0f;              // Hz, 0.05 .. 10
        float depth = 50;               // %
        float mix = 50;                 // % (vibrato is all wet)
        bool operator== (const Mod&) const = default;
    } mod;
    struct Delay
    {
        bool on = false;
        float time = 375;               // ms, 20 .. 2000 (when sync is off)
        juce::String sync = "off";      // off, 1/4, 1/8, 1/8d, 1/16, 1/4t, 1/8t, 1/16t (to the riff's tempo)
        float feedback = 35;            // %, 0 .. 95
        float mix = 25;                 // %
        bool pingPong = false;
        // 2.4.5 (RiffWorks' 4x4): "taps", four echoes, each with its own level and time. Taps 1 and 4 repeat on
        // their own side (left, right); 2 and 3 bounce across (2 starts on the left, 3 on the right). Synced,
        // a tap's time is a number of steps of the sync note; free, it's in ms.
        juce::String mode = "single";
        struct Tap
        {
            float level = 0;            // %
            float time = 375;           // ms (free)
            int steps = 2;              // of the sync note (synced), 1 .. 16
            bool operator== (const Tap&) const = default;
        };
        std::array<Tap, 4> taps { Tap { 70, 375, 3 }, Tap { 0, 500, 4 }, Tap { 0, 250, 2 }, Tap { 70, 500, 4 } };
        float damping = 48;             // %: each repeat this much darker (48: about 5.5 kHz, as before 2.4.5)
        bool operator== (const Delay&) const = default;
    } delay;
    struct Reverb
    {
        bool on = false;
        juce::String type = "room";     // 2.4.5 (RiffWorks' SuperTanker): room, hall, plate, spring, shiny
        float size = 50;                // %
        float damping = 50;             // %
        float mix = 25;                 // %
        // 2.4.5 Beta 3: before, turning the reverb on also raised the dry sound by about 5 dB (JUCE's reverb
        // doubles its dry level). New reverbs don't; reverbs saved before keep it, so old mixes sound the same.
        bool legacyDry = false;
        bool operator== (const Reverb&) const = default;
    } reverb;

    bool active() const { return filter.on || drive.on || eq.on || comp.on || mod.on || delay.on || reverb.on; }
    int numOn() const { return (int) filter.on + drive.on + eq.on + comp.on + mod.on + delay.on + reverb.on; }
    // The slots, in order: their ids and names (for the editor, history and tooltips)
    static const juce::StringArray& slotIds() { static const juce::StringArray ids { "filter", "drive", "eq", "comp", "mod", "delay", "reverb" }; return ids; }
    static juce::String slotName (const juce::String& id);
    bool isOn (const juce::String& slot) const;
    void setOn (const juce::String& slot, bool on);
    // "Reverb, Delay": what's on, for a tooltip ({} when nothing is)
    juce::String summary() const;
    // A delay synced to the tempo: its time in ms at this BPM (time itself when sync is off)
    static float delayMs (const Delay&, double bpm);
    static float tapMs (const Delay&, int tap, double bpm);   // 2.4.5: a tap's time in ms
    // 2.4.5: the modulation's speed in Hz (its rate, or from the tempo when synced)
    static float modHz (const Mod&, double bpm);

    juce::var toVar() const;                 // only what differs from the defaults is written
    static FxStrip fromVar (const juce::var&);
    bool operator== (const FxStrip&) const = default;
};

// 2.4.5: FX presets (like RiffWorks): a whole strip with a name. A few come with RiffForge; your own are
// kept in the app's settings (not the song), so every song, and every layer, riff and MASTER FX, can use them.
namespace FxPresets
{
    struct Preset { juce::String name; FxStrip fx; };
    const std::vector<Preset>& builtIn();
    std::vector<Preset> mine (juce::PropertySet&);                                  // sorted by name
    void save (juce::PropertySet&, const juce::String& name, const FxStrip&);        // (the same name: replaced)
    void remove (juce::PropertySet&, const juce::String& name);
    constexpr const char* settingsKey = "fxPresets";
}
