// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

struct RackSettings;
struct AirwinConsolidatedBase;

// =====================================================================================
// The Amp Rack's extra gate, chorus, delay and reverb types.
//
// Each slot still has its original ("classic") effect, and these alongside it:
//   Gate:   Soft, Tight, Tone           (Airwindows SoftGate, DigitalBlack, Gatelope)
//   Chorus: Ensemble, Stereo, Vibrato   (Airwindows ChorusEnsemble, StereoChorus, Vibrato)
//           Flanger                     (RiffForge)
//   Delay:  Ping-Pong                   (RiffForge)
//           Tape, Doubler               (Airwindows TapeDelay2, Doublelay)
//   Reverb: Plate, Hall, Chamber        (Airwindows kPlateA, kGuitarHall2, Chamber2)
//           Spring                      (RiffForge)
//           Cloud                       (Cloud Seed by Ghost Note Audio)
// Airwindows is by Chris Johnson (MIT), here in the airwin2rack form by Paul Walker and
// contributors (MIT); Cloud Seed's core is by Ghost Note Audio / Valdemar Erlingsson (MIT).
// See ThirdParty/. Every effect is made up front, so riffs can switch types mid-song.
// =====================================================================================
namespace RackFx
{
    struct Type { const char* id; const char* name; const char* about; };
    const std::vector<Type>& gateTypes();
    const std::vector<Type>& chorusTypes();
    const std::vector<Type>& delayTypes();
    const std::vector<Type>& reverbTypes();
    bool isType (const std::vector<Type>&, const juce::String& id);
}

class RackEffects
{
public:
    RackEffects();
    ~RackEffects();

    void prepare (double sampleRate, int maxBlock);   // allocates
    // Message thread, now and then: settings that can't change on the audio thread (Cloud's size).
    void messageThreadTick();

    // Audio thread. Each returns false if the type is the classic one (the caller does that).
    bool gate (const RackSettings&, float* mono, int n) noexcept;
    bool chorus (const RackSettings&, float* L, float* R, int n) noexcept;
    bool delay (const RackSettings&, float seconds, float* L, float* R, int n) noexcept;
    bool reverb (const RackSettings&, float* L, float* R, int n) noexcept;

    // Tape delay: the knob value (0..1) that gives this echo time. Public for the tests.
    static float tapeSpeedFor (float seconds);

private:
    struct Air;
    std::unique_ptr<Air> softGate, tightGate, toneGate, ensemble, stereoChorus, vibrato, tape, doubler, plate, hall, chamber;
    struct Cloud;
    std::unique_ptr<Cloud> cloud;

    // our own: flanger, ping-pong, spring
    std::vector<float> flBuf, ppL, ppR;
    int flPos = 0, ppPos = 0;
    double flPhase = 0;
    float flFb = 0, ppLpL = 0, ppLpR = 0;
    struct Spring
    {
        std::array<float, 48> ap {};   // the dispersion: a chain of first-order allpasses
        std::vector<float> line; int pos = 0;
        float lp = 0, hp = 0, hpIn = 0;
    };
    Spring springL, springR;
    std::vector<float> dryL, dryR;
    double sr = 48000.0;
    int maxBlock = 512;
    std::atomic<float> cloudSizeWanted { -1.0f };
    float cloudSizeApplied = -2.0f;
};
