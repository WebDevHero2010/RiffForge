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

void DrumSynth::reset()
{
    for (auto& v : voices) v.lane = -1;
    for (auto& v : sampleVoices) v.region = nullptr;
}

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

// ---------------------------------------------------------------- sampled kit
// General MIDI notes for each lane; toms walk down the kit as a fill moves through the bar.
static int laneNote (const SampleKit& kit, int lane, float barPos, juce::uint32 hit)
{
    auto pick = [&kit] (std::initializer_list<int> notes) { for (int n : notes) if (kit.hasKey (n)) return n; return -1; };
    switch (lane)
    {
        case Lane::kick:  return pick ({ 36, 35 });
        case Lane::snare: return pick ({ 38, 40 });
        case Lane::chh:   return pick ({ 42, 44 });
        case Lane::ohh:   return pick ({ 46, 42 });
        case Lane::ride:  return pick ({ 51, 59, 53 });
        case Lane::crash: return (hit & 1) ? pick ({ 57, 49 }) : pick ({ 49, 57 });     // alternate the two crashes
        case Lane::tom:   return barPos < 0.5f ? pick ({ 48, 45, 47 }) : barPos < 0.9f ? pick ({ 45, 47, 41 }) : pick ({ 41, 43 });
        default: return -1;
    }
}

void DrumSynth::triggerSample (int lane, float vel, float barPos)
{
    const int note = laneNote (*kit, lane, barPos, hits++);
    if (note < 0) return;
    // A real drummer never hits twice exactly the same: nudge velocity, level and pitch a touch.
    const int midiVel = juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f + (rand01() - 0.5f) * 10.0f));
    const auto* region = kit->find (note, midiVel);
    if (region == nullptr || region->sample == nullptr || region->sample->data.empty()) return;

    // hi-hat choke etc.: regions marked off_by=<this group> stop quickly
    if (region->group != 0)
        for (auto& v : sampleVoices)
            if (v.region != nullptr && v.region->offBy == region->group && v.fadeStep == 0)
                v.fadeStep = (float) (1.0 / (0.006 * sr));

    SampleVoice* slot = &sampleVoices[0];
    for (auto& v : sampleVoices)
    {
        if (v.region == nullptr) { slot = &v; break; }
        if (v.age > slot->age) slot = &v;               // steal the oldest
    }
    auto& v = *slot;
    v = SampleVoice();
    v.region = region;
    v.step = region->sample->rate / sr * (1.0 + (rand01() - 0.5) * 0.008);
    const float velCurve = (float) (midiVel * midiVel) / (127.0f * 127.0f);      // SFZ default amp_veltrack
    const float g = velCurve * region->gain * kit->trim * juce::Decibels::decibelsToGain ((rand01() - 0.5f) * 1.5f);
    const float a = (region->pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    v.gl = g * std::cos (a) * juce::MathConstants<float>::sqrt2;
    v.gr = g * std::sin (a) * juce::MathConstants<float>::sqrt2;
}

void DrumSynth::renderSamples (float* L, float* R, int n, float gain)
{
    for (auto& v : sampleVoices)
    {
        if (v.region == nullptr) continue;
        const auto& d = v.region->sample->data;
        const double len = (double) d.size() - 1.0;
        const float k = gain / 32767.0f;
        for (int i = 0; i < n; ++i)
        {
            if (v.pos >= len || v.fade <= 0.0f) { v.region = nullptr; break; }
            const auto idx = (size_t) v.pos;
            const float frac = (float) (v.pos - (double) idx);
            const float s = ((float) d[idx] + ((float) d[idx + 1] - (float) d[idx]) * frac) * k * v.fade;
            L[i] += s * v.gl; R[i] += s * v.gr;
            v.pos += v.step;
            if (v.fadeStep > 0) v.fade -= v.fadeStep;
        }
        v.age += (juce::uint32) n;
    }
}

void DrumSynth::trigger (int lane, float vel, float barPos)
{
    if (sfzKit != nullptr)
    {
        const int midiVel = juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f + (rand01() - 0.5f) * 10.0f));
        sfzKit->trigger (lane, midiVel, barPos, hits++);
        return;
    }
    if (kit != nullptr) { triggerSample (lane, vel, barPos); return; }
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
    if (sfzKit != nullptr) sfzKit->render (L, R, n, gain * sfzKit->laneMap().trim);
    renderSamples (L, R, n, gain);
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
