// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "FxStrip.h"

// Plays an FxStrip on stereo audio. prepare() allocates (not on the audio thread); process() and
// reset() never do. Slots that are off are skipped, and switching one on starts it clean (no stale
// echoes or reverb from before). No slot adds latency.
class FxProcessor
{
public:
    FxProcessor();
    ~FxProcessor();
    void prepare (double sampleRate, int maxBlock);
    bool isPrepared() const { return sr > 0; }
    void reset() noexcept;
    // Not played this block: whatever's on starts clean the next time it's played (cheap, any thread
    // that owns the processor at the time; no clearing of buffers here).
    void idle() noexcept { was.filter.on = was.drive.on = was.eq.on = was.comp.on = was.mod.on = was.delay.on = was.reverb.on = false; }
    // bpm: for a delay synced to the tempo
    void process (const FxStrip&, float* L, float* R, int n, double bpm) noexcept;

    // (public for the tests)
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1[2] {}, z2[2] {};
        void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
        float run (float x, int c) noexcept
        {
            const float y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            return y;
        }
        void lowShelf (double sr, double f, double dB) noexcept;
        void highShelf (double sr, double f, double dB) noexcept;
        void peak (double sr, double f, double q, double dB) noexcept;
        void lowPass (double sr, double f, double q) noexcept;    // 2.4.5: 12 dB/octave, for the EQ's cuts and the spring
        void highPass (double sr, double f, double q) noexcept;
    };

private:
    double sr = 0;
    int maxBlock = 0;
    FxStrip was;   // the settings last processed (a slot switched on starts clean)

    // filter: a state-variable filter (Simper's TPT form), per channel
    float svfIc1[2] {}, svfIc2[2] {};
    float filterCut = -1;   // smoothed cutoff
    float filterEnv = 0;    // 2.4.5: envelope mode: how hard you're playing
    double seqPos = 0;      // 2.4.5: sequence mode: where it is, in steps
    // drive
    float driveLp[2] {}, crushHold[2] {};
    float crushCount = 0;
    // 2.4.5: three bands (Linkwitz-Riley crossovers: two Butterworths each way), a compressor on each
    Biquad xoLo[2], xoRest[2], xoMid[2], xoHi[2];
    float bandEnv[3] {};
    float xoSetLo = -1, xoSetHi = -1;
    // EQ
    Biquad eqLow, eqMid, eqHigh, eqLoCut, eqHiCut;
    FxStrip::Eq eqSet;
    bool eqSetValid = false;
    // compressor
    float compEnv = 0;
    // modulation: a short delay line
    std::vector<float> modL, modR;
    int modPos = 0;
    double modPhase = 0;
    float modFb[2] {};
    // 2.4.5: random shape (a new level each sweep, glided), phaser (four all-pass stages), swept filter
    float modRandFrom = 0, modRandTo = 0;
    float apZ[2][4] {}, apFb[2] {};
    float msvf1[2] {}, msvf2[2] {};
    // delay
    std::vector<float> dlL, dlR;
    int dlPos = 0;
    float dlTime = -1;       // smoothed, in samples
    float dlDamp[2] {};
    // 2.4.5: four taps: lines 1 and 4 are dlL and dlR; 2 and 3 bounce across
    std::vector<float> dl2, dl3;
    float tapTime[4] { -1, -1, -1, -1 };
    float tapDamp[4] {};
    // reverb
    juce::Reverb reverb;
    juce::Reverb::Parameters revParams;
    // 2.4.5: reverb types: the wet sound on its own, coloured, then added to the dry
    std::vector<float> revL, revR;
    Biquad revA, revB, revC;
    juce::String revType;

    void filterBlock (const FxStrip::Filter&, double bpm, float* L, float* R, int n) noexcept;
    void driveBlock (const FxStrip::Drive&, float* L, float* R, int n) noexcept;
    void bandsBlock (const FxStrip::Drive&, float* L, float* R, int n) noexcept;
    void eqBlock (const FxStrip::Eq&, float* L, float* R, int n) noexcept;
    void compBlock (const FxStrip::Comp&, float* L, float* R, int n) noexcept;
    void modBlock (const FxStrip::Mod&, double bpm, float* L, float* R, int n) noexcept;
    float lfo (const juce::String& shape, double phase) noexcept;   // -1 .. 1
    void delayBlock (const FxStrip::Delay&, double bpm, float* L, float* R, int n) noexcept;
    void tapsBlock (const FxStrip::Delay&, double bpm, float* L, float* R, int n) noexcept;
    void reverbBlock (const FxStrip::Reverb&, float* L, float* R, int n) noexcept;
    JUCE_DECLARE_NON_COPYABLE (FxProcessor)
};
