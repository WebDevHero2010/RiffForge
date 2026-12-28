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
// 2.4.6: to a riff of this many beats at the part's own GRID (res steps to a beat)
inline void resizeToBeats (DrumPart& d, int beats) { resizePattern (d, beats * juce::jmax (1, d.res)); }
// 2.4.6: GRID: another number of steps to a beat; each hit moves to the nearest step of the new grid
void setGridRes (DrumPart&, int res);
// a step on this part's grid falls on a 1/div of a beat (div 1: the beat, 2: an 8th, 4: a 16th)
inline bool onDiv (int step, int div, int res) { return res > 0 && (step * div) % res == 0; }
// swing for a step of this part (16th or 8th swing on 16th and 32nd grids; triplet grids are already swung)
double drumSwing (const DrumPart&, int step, double stepDur);
// A WHOLE RIFF part follows its riff's length: shorter cuts it, longer repeats its last 4 bars
// (not bar 1, which often has a crash or a pickup). Other parts are left as they are.
void fitWholeRiff (DrumPart&, int riffBars);
// How loud each kind of step plays.
inline float stepVelocity (int v) { return v == Step::accent ? 1.0f : v == Step::ghost ? 0.35f : 0.7f; }

// What the drummer plays at step k of the pattern (k: 0..length-1) at the part's INTENSITY.
// Below the middle they play softer and simpler (no ghost notes, 8ths instead of 16ths on the
// hats, closed instead of open hats, no toms); above it louder and busier (accents on the
// beat, hats filled in to 8ths, a crash on every bar). In the middle: exactly as written.
struct PlayedStep { int value = 0; float velocity = 0; int art = 0; };   // art: Art:: (2.4.6)
PlayedStep playedStep (const DrumPart&, int lane, int k);
// What the drummer plays at step k of the riff (k: 0 .. riffBars * stepsPerBar - 1), on pass `pass` (it
// goes up each time a riff starts, in a loop or a song): the pattern at its INTENSITY, the fill on the
// last bar, the crash where a new riff starts, and VARIATION (each pass a little different, the same
// way every time it's played or exported). value 0 = nothing; velocity 0..1.
// newRiff: the crash on beat one may play. songFill (2.4.6, FILL INTO NEXT RIFF): this pass is the last before a different riff.
PlayedStep riffStep (const DrumPart&, int riffBars, int lane, int k, int pass, bool newRiff, bool songFill = false);
// 2.4.6: in a song (segments as riff ids or indices, and whether each is followed by no fill or crash): is pass `seg`
// the last before a different riff, and may the next one start with its crash?
// ends (lined up with segs, may be empty): the last pass of each song block. A riff placed twice side by side as two
// blocks gets the fill between them too (Marcus, 2.4.6 Beta 1); repeats inside one block don't.
template <typename T> bool songFillAt (const std::vector<T>& segs, const std::vector<bool>& plain, int seg, const std::vector<bool>& ends = {})
{
    if (seg < 0 || seg + 1 >= (int) segs.size() || (seg < (int) plain.size() && plain[(size_t) seg])) return false;
    return segs[(size_t) seg + 1] != segs[(size_t) seg] || (seg < (int) ends.size() && ends[(size_t) seg]);
}
// 2.4.6: pass `seg` starts a new song block of the same riff as the pass before (it gets FILL INTO NEXT RIFF's crash)
inline bool newBlockAt (const std::vector<bool>& ends, int seg) { return seg > 0 && seg - 1 < (int) ends.size() && ends[(size_t) seg - 1]; }
inline bool crashAllowedAt (const std::vector<bool>& plain, int seg) { return ! (seg > 0 && seg - 1 < (int) plain.size() && plain[(size_t) seg - 1]); }
DrumPart defaultDrums (int beatsPerBar);
// 2.4.6: HUMANIZE: how far off the grid the drummer plays lane's hit at step k on pass `pass`, in
// seconds (up to about 12 ms early or late at full HUMANIZE; the same every time it's played or
// exported). The kick and snare stay tighter than the hats and cymbals.
double humanTiming (const DrumPart&, int lane, int k, int pass);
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
    // 2.4.6: KIT MIXER gains (Lane::mix*), for hits from now on (a downloaded kit mixes what's ringing too)
    void setMix (const std::array<float, Lane::mixCount>& g);
    // barPos: where in the bar the hit falls (0..1); fills use it to move round the toms.
    // art (2.4.6): Art:: (an open hat half open or just cracked; a cymbal to be choked later)
    void trigger (int lane, float velocity, float barPos = 0.0f, int art = 0);
    void click (int level);   // 2 the bar's first beat, 1 a group's first beat (2.4.6, x/8), 0 the others
    // 2.4.6: the drummer's sticks clicked together (the count-in on sticks); goes where the click goes
    void sticks (bool downbeat);
    // 2.4.6: stop what's ringing on that lane (a cymbal grabbed; a closed hat stops the open one)
    void choke (int lane);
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
    void triggerSample (int lane, float velocity, float barPos, int art);
    void damp (int lane, bool ringingOnly);
    void renderSamples (float* L, float* R, int n, float gain);
    struct SampleVoice
    {
        const KitRegion* region = nullptr;   // null = free
        double pos = 0, step = 1;
        float gl = 0, gr = 0, fade = 1, fadeStep = 0;
        juce::uint32 age = 0;
        int lane = -1, chokeIn = -1;   // 2.4.6: samples to go before it's damped (a half-open hat); -1 never
    };
    std::array<SampleVoice, 64> sampleVoices;
    const SampleKit* kit = nullptr;
    SfzKitPlayer* sfzKit = nullptr;
    juce::uint32 rnd = 0x9e3779b9u, hits = 0;
    std::array<float, Lane::mixCount> mix { 1, 1, 1, 1, 1 };
    float rand01() { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return (float) (rnd & 0xffffff) / 16777216.0f; }
    double sr = 48000;
    std::array<Voice, 48> voices;
    rf::Noise noise;
    std::array<rf::Biquad, Lane::count> laneF1, laneF2;
    rf::Biquad clickLP, rideTone, stickF1, stickF2;
};
