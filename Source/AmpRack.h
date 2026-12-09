// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "DSP.h"
#include "NamAmp.h"
#include "RackEffects.h"

// Settings for the built-in guitar rack. Knob values are 0..10 unless noted.
struct RackSettings
{
    // Every effect starts OFF so plugin users hear their plugins untouched; knob settings are kept.
    // Gate, chorus, delay and reverb each have a type: "classic" (the original) or one of
    // RackFx's (RackEffects.h).
    struct { bool on = false; float threshold = -58; juce::String type = "classic"; } gate;
    struct { bool on = false; float amount = 4; } comp;
    // The amp is either one of the built-in "classic" models or a NAM capture from the tone library
    // (nam = its id, namName = its name, so a song can say what's missing on another computer).
    // With a capture, GAIN drives its input, the EQ knobs shape its output and VOLUME sets the level.
    struct { bool on = false; juce::String source = "classic", model = "crunch", nam, namName;
             float gain = 5, bass = 5, mid = 5, treble = 6, presence = 5, volume = 6; } amp;
    // The cab is a built-in "classic" voicing or an impulse response ("ir") from the tone library.
    struct { bool on = false; juce::String source = "classic", type = "4x12", ir, irName; } cab;
    struct { bool on = false; float rate = 3, depth = 4, mix = 4; juce::String type = "classic"; } chorus;
    struct { bool on = false; float time = 380, feedback = 3, mix = 3; juce::String sync = "off", type = "classic"; } delay;
    struct { bool on = false; float size = 4, mix = 2; juce::String type = "classic"; } reverb;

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

    // ---- NAM captures and impulse responses (message thread)
    // Loads (in the background) every capture and IR these tones use, and lets go of the rest,
    // so switching riffs mid-song never waits for a file.
    void useTones (const std::vector<RackSettings>& tones);
    enum class ToneState { none, loading, ready, missing, failed };
    ToneState toneState (const juce::String& toneId, juce::String* message = nullptr) const;
    // Frees captures the audio thread has stopped using. Call now and then (the engine's timer does).
    void collectGarbage();
    // Waits for loading to finish (for tests and offline work). True if everything is ready.
    bool waitForTones (int timeoutMs);

    // AudioProcessor
    const juce::String getName() const override { return "RiffForge Rack"; }
    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override { prepared.store (false); }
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

    struct LoadedTone
    {
        juce::String id;
        std::shared_ptr<NamCapture> nam;
        std::unique_ptr<juce::dsp::Convolution> ir;
    };
    struct ToneTable { int gen = 0; std::vector<std::shared_ptr<LoadedTone>> tones; };
    void loadTone (const juce::String& id, const juce::String& type);   // background thread
    void publish();                                                     // toneLock held
    void resolveTones (const ToneTable*);                               // audio thread
    int fixedLatency() const;
    bool isPrepared() const;
    std::atomic<bool> prepared { false };

    juce::dsp::ConvolutionMessageQueue convQueue;   // declared before anything holding a Convolution
    mutable juce::CriticalSection toneLock;
    std::vector<std::shared_ptr<LoadedTone>> loaded;                  // toneLock
    std::map<juce::String, std::pair<ToneState, juce::String>> states; // toneLock
    std::shared_ptr<ToneTable> published;                             // toneLock
    std::vector<std::shared_ptr<ToneTable>> retired;                  // toneLock
    std::atomic<ToneTable*> live { nullptr };
    std::atomic<int> audioGen { 0 }, pendingJobs { 0 };
    int nextGen = 1, maxBlockSize = 512;
    // audio thread
    int resolvedGen = -1;
    juce::String resolvedNam, resolvedIr;
    NamCapture* curNam = nullptr;
    juce::dsp::Convolution* curIr = nullptr;
    float namIn = 1, namOut = 1;
    std::vector<float> padBuf; int padPos = 0, rackLatency = 0, osLatency = 0;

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
    RackEffects effects;   // the other gate, chorus, delay and reverb types

    juce::ThreadPool loader { 1 };   // last, so it stops before anything it loads into goes away

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpRackProcessor)
};
