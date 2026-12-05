// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Drums.h"

using namespace rf;

// x = hit, X = accent, . = rest. 16 steps = one bar of 16ths in 4/4.
// Lane order: crash, ride, ohh, chh, tom, snare, kick
const std::vector<DrumStyle>& drumStyles()
{
    static const std::vector<DrumStyle> s {
        { "Rock",          0.0f,  16, { "", "", "", "X.x.X.x.X.x.X.x.", "", "....X.......X...", "x.......x.x....." } },
        { "Hard Rock",     0.0f,  16, { "", "", "", "X.X.X.X.X.X.X.X.", "", "....X.......X...", "x.....x.x.x....." } },
        { "Funk",          0.25f, 16, { "", "", "..............x.", "XxxxXxxxXxxxXxxx", "", "....X..x.x..X...", "x..x..x...x..x.." } },
        { "Blues Shuffle", 1.0f,  8,  { "", "", "", "X.x.X.x.X.x.X.x.", "", "....X.......X...", "x.......x......." } },
        { "Metal",         0.0f,  16, { "", "X...X...X...X...", "", "", "", "....X.......X...", "xxxxxxxxxxxxxxxx" } },
        { "Punk",          0.0f,  16, { "", "", "", "x.x.x.x.x.x.x.x.", "", "..X...X...X...X.", "x...x...x...x..." } },
        { "Half-Time",     0.0f,  16, { "", "", "", "X.x.X.x.X.x.X.x.", "", "........X.......", "x.....x...x....." } },
        { "Ballad",        0.0f,  16, { "", "x...x...x...x...", "", "", "", "....X.......X...", "x.......x..x...." } },
        { "Disco",         0.0f,  16, { "", "", "..x...x...x...x.", "x...x...x...x...", "", "....X.......X...", "x...x...x...x..." } },
        { "Reggae",        0.5f,  8,  { "", "", "", "x.x.x.x.x.x.x.x.", "", "........X.......", "........x......." } },
        { "Country Train", 0.0f,  16, { "", "", "", "", "", "xxXxxxXxxxXxxxXx", "x.......x......." } } };
    return s;
}

const char* laneLabel (int lane)
{
    static const char* names[] = { "Crash", "Ride", "Open Hat", "Hi-Hat", "Tom", "Snare", "Kick" };
    return names[juce::jlimit (0, Lane::count - 1, lane)];
}

void setPatternFromStyle (DrumPart& d, const juce::String& style, int steps)
{
    const DrumStyle* st = &drumStyles()[0];
    for (auto& s : drumStyles()) if (style == s.name) st = &s;
    for (int l = 0; l < Lane::count; ++l)
    {
        const char* src = st->lanes[l];
        const int len = (int) strlen (src);
        auto& p = d.pattern[(size_t) l];
        p.assign ((size_t) steps, 0);
        for (int i = 0; i < steps && len > 0; ++i)
        {
            const char c = src[i % 16 < len ? i % 16 : 0];
            p[(size_t) i] = c == 'X' ? 2 : c == 'x' ? 1 : 0;
        }
    }
}

void resizePattern (DrumPart& d, int steps)
{
    for (auto& p : d.pattern)
    {
        std::vector<uint8_t> n ((size_t) steps, 0);
        for (int i = 0; i < steps && ! p.empty(); ++i) n[(size_t) i] = p[(size_t) i % p.size()];
        p = std::move (n);
    }
}

DrumPart defaultDrums (int beatsPerBar)
{
    DrumPart d;
    setPatternFromStyle (d, "Rock", beatsPerBar * 4);
    return d;
}

double swingOffset (int i, double stepDur, float swing, int unit)
{
    if (swing <= 0) return 0;
    if (unit == 8) return (i % 4 == 2) ? swing * stepDur * 0.667 : 0;
    return (i % 2 == 1) ? swing * stepDur * 0.333 : 0;
}

// ---------------------------------------------------------------- synth
void DrumSynth::prepare (double sampleRate)
{
    sr = sampleRate;
    auto pass = [] (Biquad& b) { b.b0 = 1; b.b1 = b.b2 = b.a1 = b.a2 = 0; };
    for (auto& f : laneF1) pass (f);
    for (auto& f : laneF2) pass (f);
    laneF1[Lane::kick].set (Biquad::lowpass, sr, 3000, 0.707);
    laneF1[Lane::snare].set (Biquad::highpass, sr, 1400, 0.707);
    laneF1[Lane::chh].set (Biquad::highpass, sr, 7500, 0.707);
    laneF2[Lane::chh].set (Biquad::bandpass, sr, 10000, 0.8);
    laneF1[Lane::ohh].set (Biquad::highpass, sr, 7000, 0.707);
    laneF2[Lane::ohh].set (Biquad::bandpass, sr, 9500, 0.7);
    laneF1[Lane::ride].set (Biquad::bandpass, sr, 6000, 2.5);
    laneF1[Lane::crash].set (Biquad::highpass, sr, 3500, 0.707);
    rideTone.set (Biquad::bandpass, sr, 3150, 8);
    reset();
}

void DrumSynth::reset() { for (auto& v : voices) v.lane = -1; }

DrumSynth::Voice& DrumSynth::allocate()
{
    Voice* best = &voices[0];
    for (auto& v : voices)
    {
        if (v.lane < 0) return v;
        if (v.age > best->age) best = &v;
    }
    return *best;
}

void DrumSynth::trigger (int lane, float vel)
{
    auto& v = allocate();
    v = Voice();
    v.lane = lane; v.vel = vel; v.age = 0;
    auto decay = [this] (double seconds) { return (float) std::exp (std::log (1.0e-4) / (seconds * sr)); };
    auto sweep = [this] (double f0, double f1, double seconds) { return std::pow (f1 / f0, 1.0 / (seconds * sr)); };
    v.nf1.copyCoefficients (laneF1[(size_t) lane]);
    v.nf2.copyCoefficients (laneF2[(size_t) lane]);
    switch (lane)
    {
        case Lane::kick:
            v.freq = 165; v.freqEnd = 48; v.freqMul = sweep (165, 48, 0.09);
            v.toneAmp = 1.1f * vel; v.toneDecay = decay (0.42);
            v.noiseAmp = 0.25f * vel; v.noiseDecay = decay (0.015);
            v.length = (int) (0.5 * sr); break;
        case Lane::snare:
            v.noiseAmp = 0.55f * vel; v.noiseDecay = decay (0.19);
            v.freq = 200; v.freqEnd = 150; v.freqMul = sweep (200, 150, 0.1); v.triangle = true;
            v.toneAmp = 0.55f * vel; v.toneDecay = decay (0.1);
            v.length = (int) (0.3 * sr); break;
        case Lane::chh:
            v.noiseAmp = 0.35f * vel * 2.0f; v.noiseDecay = decay (0.045); v.length = (int) (0.08 * sr); break;
        case Lane::ohh:
            v.noiseAmp = 0.3f * vel * 2.0f; v.noiseDecay = decay (0.32); v.length = (int) (0.4 * sr); break;
        case Lane::ride:
            v.noiseAmp = 0.28f * vel * 1.5f; v.noiseDecay = decay (0.6);
            v.freq = v.freqEnd = 3150; v.square = true; v.useToneFilter = true; v.tf.copyCoefficients (rideTone);
            v.toneAmp = 0.12f * vel * 2.0f; v.toneDecay = decay (0.5);
            v.length = (int) (0.7 * sr); break;
        case Lane::crash:
            v.noiseAmp = 0.4f * vel; v.noiseDecay = decay (1.6); v.length = (int) (1.8 * sr); break;
        case Lane::tom:
            v.freq = 190; v.freqEnd = 105; v.freqMul = sweep (190, 105, 0.3);
            v.toneAmp = 0.85f * vel; v.toneDecay = decay (0.35); v.length = (int) (0.4 * sr); break;
        default: v.lane = -1; break;
    }
}

void DrumSynth::click (bool downbeat)
{
    auto& v = allocate();
    v = Voice();
    v.lane = Lane::count;
    v.freq = v.freqEnd = downbeat ? 1760 : 1175;
    v.toneAmp = downbeat ? 0.6f : 0.4f;
    v.toneDecay = (float) std::exp (std::log (1.0e-4) / (0.05 * sr));
    v.length = (int) (0.08 * sr);
}

void DrumSynth::render (float* L, float* R, int n, float gain, float clickGain)
{
    gain *= 0.56f;   // kit trim (-5 dB): the raw voices peak above full scale
    const double twoPi = 2.0 * 3.141592653589793;
    for (auto& v : voices)
    {
        if (v.lane < 0) continue;
        const float g = v.lane == Lane::count ? clickGain : gain;
        const int todo = juce::jmin (n, v.length - v.age);
        for (int i = 0; i < todo; ++i)
        {
            float s = 0;
            if (v.toneAmp > 1.0e-5f)
            {
                double w;
                if (v.square) w = v.phase < 0.5 ? 1.0 : -1.0;
                else if (v.triangle) w = 4.0 * std::fabs (v.phase - 0.5) - 1.0;
                else w = std::sin (twoPi * v.phase);
                float t = (float) w * v.toneAmp;
                if (v.useToneFilter) t = v.tf.process (t);
                s += t;
                v.phase += v.freq / sr; if (v.phase >= 1.0) v.phase -= 1.0;
                if (v.freq > v.freqEnd) v.freq = juce::jmax (v.freqEnd, v.freq * v.freqMul);
                v.toneAmp *= v.toneDecay;
            }
            if (v.noiseAmp > 1.0e-5f)
            {
                s += v.nf2.process (v.nf1.process (noise.next())) * v.noiseAmp;
                v.noiseAmp *= v.noiseDecay;
            }
            s *= g;
            L[i] += s; R[i] += s;
        }
        v.age += todo;
        if (v.age >= v.length) v.lane = -1;
    }
}
