// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "DSP.h"

// Settings for the built-in guitar rack. Knob values are 0..10 unless noted.
struct RackSettings
{
    // Every effect starts OFF so plugin users hear their plugins untouched; knob settings are kept.
    struct { bool on = false; float threshold = -58; } gate;
    struct { bool on = false; float amount = 4; } comp;
    struct { bool on = false; juce::String model = "crunch"; float gain = 5, bass = 5, mid = 5, treble = 6, presence = 5, volume = 6; } amp;
    struct { bool on = false; juce::String type = "4x12"; } cab;
    struct { bool on = false; float rate = 3, depth = 4, mix = 4; } chorus;
    struct { bool on = false; float time = 380, feedback = 3, mix = 3; juce::String sync = "off"; } delay;
    struct { bool on = false; float size = 4, mix = 2; } reverb;

    juce::var toVar() const;
    static RackSettings fromVar (const juce::var&);
};

struct AmpModelInfo { const char* id; const char* label; float hp; float kBase, kPerGain, asym, mid, level; };
struct CabInfo      { const char* id; const char* label; float hp, lp, lpQ, peakF, peakG, notchF, notchG; };
const std::vector<AmpModelInfo>& ampModels();
const std::vector<CabInfo>& cabTypes();
const std::vector<std::pair<juce::String, RackSettings>>& factoryPresets();

class AmpRackProcessor : public juce::AudioProcessor
{
public:
    AmpRackProcessor();

    void setSettings (const RackSettings& s);
    RackSettings getSettings() const;
    void setTempo (double bpm) { tempo.store (bpm); dirty.store (true); }

    // AudioProcessor
    const juce::String getName() const override { return "RiffForge Rack"; }
    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    double getTailLengthSeconds() const override { return 3.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void applySettings();   // audio thread: recompute coefficients from `cur`
    float delaySeconds() const;

    mutable juce::SpinLock lock;
    RackSettings pending, cur;
    std::atomic<bool> dirty { true };
    std::atomic<double> tempo { 120.0 };
    double sr = 48000.0;

    // gate / comp
    float gateEnv = 0, gateGain = 0, gateThr = 0, gAtk = 0, gRel = 0, gEnvRel = 0;
    float compEnv = 0, compThrDb = -24, compMakeup = 1, cAtk = 0, cRel = 0;
    // amp
    rf::Biquad preHP, preMid, bass, mid, treble, presence;
    float k = 1, kNorm = 1, asym = 0, ampLevel = 1;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::AudioBuffer<float> mono;
    // cab
    rf::Biquad cabHP, cabPeak, cabNotch, cabLP, cabLP2;
    // chorus
    std::vector<float> chBuf; int chPos = 0; double lfoPhase = 0; float lfoInc = 0, chDepth = 0, chMix = 0;
    // delay
    std::vector<float> dlBuf; int dlPos = 0; juce::SmoothedValue<float> dlTime; float dlFb = 0, dlMix = 0, dlLp = 0, dlLpCoef = 0;
    // reverb
    juce::dsp::Reverb reverb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpRackProcessor)
};
