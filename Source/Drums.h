// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Project.h"
#include "DSP.h"

struct DrumStyle { const char* name; float swing; int unit; const char* lanes[Lane::count]; };
const std::vector<DrumStyle>& drumStyles();
const char* laneLabel (int lane);

void setPatternFromStyle (DrumPart&, const juce::String& style, int steps);
void resizePattern (DrumPart&, int steps);
DrumPart defaultDrums (int beatsPerBar);
double swingOffset (int step, double stepDur, float swing, int unit);

// Synthesized drum kit + metronome. Audio-thread safe (no allocation after prepare).
class DrumSynth
{
public:
    void prepare (double sampleRate);
    void reset();
    void trigger (int lane, float velocity);
    void click (bool downbeat);
    // Adds into L/R
    void render (float* L, float* R, int n, float gain, float clickGain);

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
    double sr = 48000;
    std::array<Voice, 48> voices;
    rf::Noise noise;
    std::array<rf::Biquad, Lane::count> laneF1, laneF2;
    rf::Biquad clickLP, rideTone;
};
