// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Project.h"
#include "DSP.h"
#include "SampleKit.h"
#include "SfzKit.h"

const char* laneLabel (int lane);

// Puts a pattern from the library (DrumPatterns.h) in a part, by name ("Rock", "Funk"...);
// unknown names get Rock. stepsPerBar: the riff's (beats per bar x 4).
void setPatternFromStyle (DrumPart&, const juce::String& style, int stepsPerBar);
// Fits a part to a new time signature, keeping its number of bars.
void resizePattern (DrumPart&, int stepsPerBar);
// How loud each kind of step plays.
inline float stepVelocity (int v) { return v == Step::accent ? 1.0f : v == Step::ghost ? 0.35f : 0.7f; }

// What the drummer plays at step k of the pattern (k: 0..length-1) at the part's INTENSITY.
// Below the middle they play softer and simpler (no ghost notes, 8ths instead of 16ths on the
// hats, closed instead of open hats, no toms); above it louder and busier (accents on the
// beat, hats filled in to 8ths, a crash on every bar). In the middle: exactly as written.
struct PlayedStep { int value = 0; float velocity = 0; };
PlayedStep playedStep (const DrumPart&, int lane, int k);
DrumPart defaultDrums (int beatsPerBar);
double swingOffset (int step, double stepDur, float swing, int unit);

// The Virtual Drummer's voice: a sampled kit (when one is set) or the classic synthesized kit,
// plus the metronome click. Audio-thread safe (no allocation after prepare).
class DrumSynth
{
public:
    void prepare (double sampleRate);
    void reset();
    // Kits live for the whole app run, so a plain pointer is safe; null = classic synth.
    void setKit (const SampleKit* k) { kit = k; }
    // A downloaded kit (played by sfizz); takes over from 'kit' while set.
    void setSfzKit (SfzKitPlayer* p) { sfzKit = p; }
    const SampleKit* getKit() const { return kit; }
    // barPos: where in the bar the hit falls (0..1); fills use it to move round the toms.
    void trigger (int lane, float velocity, float barPos = 0.0f);
    void click (bool downbeat);
    // Adds into L/R
    // clickL/clickR: where the metronome goes (default: with the drums)
    void render (float* L, float* R, int n, float gain, float clickGain, float* clickL = nullptr, float* clickR = nullptr);

private:
    struct Voice
    {
        int lane = -1;               // -1 free; Lane::count = metronome click
        int age = 0, length = 0;
        float vel = 1;
        double phase = 0, freq = 0, freqEnd = 0, freqMul = 1;
        float toneAmp = 0, toneDecay = 1, noiseAmp = 0, noiseDecay = 1, clickAmp = 0, clickDecay = 1;
        rf::Biquad nf1, nf2, tf;
        bool square = false, triangle = false, useToneFilter = false;
    };
    Voice& allocate();
    void triggerSample (int lane, float velocity, float barPos);
    void renderSamples (float* L, float* R, int n, float gain);
    struct SampleVoice
    {
        const KitRegion* region = nullptr;   // null = free
        double pos = 0, step = 1;
        float gl = 0, gr = 0, fade = 1, fadeStep = 0;
        juce::uint32 age = 0;
    };
    std::array<SampleVoice, 64> sampleVoices;
    const SampleKit* kit = nullptr;
    SfzKitPlayer* sfzKit = nullptr;
    juce::uint32 rnd = 0x9e3779b9u, hits = 0;
    float rand01() { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return (float) (rnd & 0xffffff) / 16777216.0f; }
    double sr = 48000;
    std::array<Voice, 48> voices;
    rf::Noise noise;
    std::array<rf::Biquad, Lane::count> laneF1, laneF2;
    rf::Biquad clickLP, rideTone;
};
