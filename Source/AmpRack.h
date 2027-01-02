// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "DSP.h"
#include "NamAmp.h"
#include "RackEffects.h"
#include "Pedals.h"

// Settings for the built-in guitar rack. Knob values are 0..10 unless noted.
// The amp and cab, as blocks (AMP FORGE can have a second of each, 2.4.3)
struct AmpBlock
{
    // The amp is either one of the built-in "classic" models or a NAM capture from the tone library
    // (nam = its id, namName = its name, so a song can say what's missing on another computer).
    // With a capture, GAIN drives its input, the EQ knobs shape its output and VOLUME sets the level.
    bool on = false; juce::String source = "classic", model = "crunch", nam, namName;
    float gain = 5, bass = 5, mid = 5, treble = 6, presence = 5, volume = 6;
    bool operator== (const AmpBlock&) const = default;
};
struct CabBlock
{
    // The cab is a built-in "classic" voicing or an impulse response ("ir") from the tone library.
    bool on = false; juce::String source = "classic", type = "4x12", ir, irName;
    bool operator== (const CabBlock&) const = default;
};

struct RackSettings
{
    // Every effect starts OFF so plugin users hear their plugins untouched; knob settings are kept.
    // Gate, chorus, delay and reverb each have a type: "classic" (the original) or one of
    // RackFx's (RackEffects.h).
    struct Gate { bool on = false; float threshold = -58; juce::String type = "classic"; bool operator== (const Gate&) const = default; } gate;
    struct Comp { bool on = false; float amount = 4; bool operator== (const Comp&) const = default; } comp;
    // Pedals (2.4.2; Pedals.h), in the order they play: up to four in the AMP RACK, eight in AMP FORGE
    std::vector<PedalSettings> pedals;
    AmpBlock amp, amp2;   // amp2, cab2: AMP FORGE's second amp and cab (only when in `order`)
    CabBlock cab, cab2;
    struct Chorus { bool on = false; float rate = 3, depth = 4, mix = 4; juce::String type = "classic"; bool operator== (const Chorus&) const = default; } chorus;
    struct Delay { bool on = false; float time = 380, feedback = 3, mix = 3; juce::String sync = "off", type = "classic"; bool operator== (const Delay&) const = default; } delay;
    struct Reverb { bool on = false; float size = 4, mix = 2; juce::String type = "classic"; bool operator== (const Reverb&) const = default; } reverb;

    // ---- AMP FORGE (2.4.3): the blocks in any order
    // Block ids: "gate", "comp", "p0".."p7" (pedals[i]), "amp", "amp2", "cab", "cab2", "chorus", "delay", "reverb".
    // `order` is the chain as AMP FORGE left it; empty: the standard order (the AMP RACK's).
    // The guitar is mono until the first of chorus, delay and reverb, which make it stereo, so those
    // three always come last (in any order among themselves).
    juce::StringArray order;
    static constexpr int kRackPedals = 4;

    // The chain as it plays: `order`, cleaned up (unknown ids dropped), with any block switched on
    // that isn't in it put back where it goes, every pedal in it, and the stereo effects last.
    juce::StringArray chain() const;
    static juce::StringArray standardChain (int pedalCount);
    // True if the AMP RACK can show this chain: the standard order (blocks taken out are fine, they're
    // off), no second amp or cab, at most four pedals.
    bool isStandard() const;
    static bool isStereo (const juce::String& id) { return id == "chorus" || id == "delay" || id == "reverb"; }
    static bool isPedal (const juce::String& id) { return id.length() == 2 && id[0] == 'p' && juce::CharacterFunctions::isDigit (id[1]); }
    bool* onFlag (const juce::String& id);        // the block's switch (null: no such block)
    bool isOn (const juce::String& id) const;

    // AMP FORGE's edits (each leaves `order` set and the pedals numbered in chain order)
    bool moveBlock (const juce::String& id, int toIndex);   // to that place in chain(); false if it can't go there
    void removeBlock (const juce::String& id);              // out of the chain (switched off; a pedal is deleted)
    // kind: "pedal" (with `pedal`), "gate", "comp", "amp", "amp2", "cab", "cab2", "chorus", "delay", "reverb".
    // Returns the new block's id, or {} if it's already there (or eight pedals are).
    juce::String addBlock (const juce::String& kind, int atIndex, const PedalSettings& pedal = {});
    juce::StringArray addable() const;                       // kinds addBlock would take now
    // A copy of the block, with its settings, right after it: a pedal (up to eight), or the amp or cab as the
    // second amp or cab. Returns the copy's id, or {} if it can't be copied.
    juce::String duplicateBlock (const juce::String& id);
    bool canDuplicate (const juce::String& id) const;
    // The AMP RACK's pedal edits, keeping `order` in step
    void removePedal (int index);
    void swapPedals (int a, int b);

    bool operator== (const RackSettings&) const = default;

    juce::var toVar() const;
    static RackSettings fromVar (const juce::var&);
private:
    void setOrder (const juce::StringArray& chainNow);   // stores it, renumbering pedals to their order in it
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
    // 2.4.6: the chain as stages, worked out ahead (planFor reads the chain's names, which allocates). With
    // ampsOn from ampsOnFor, setSettings (s, plan, ampsOn) is the audio thread's way to switch riffs' tones.
    struct Plan { std::array<juce::uint8, 24> stages {}; int count = 0; };
    static Plan planFor (const RackSettings&);
    static int ampsOnFor (const RackSettings&);
    void setSettings (const RackSettings& s, const Plan& plan, int ampsOn);
    RackSettings getSettings() const;
    void setTempo (double bpm) { tempo.store (bpm); dirty.store (true); }
    double getTempo() const { return tempo.load(); }
    // The delay the rack adds with these settings at the current rate (the pedals' captures change it).
    int latencyFor (const RackSettings&) const;
    // The rack's delay for the settings it has now (safe from any thread; follows riff changes mid-song).
    int latencyNow() const { return reportedLatency.load(); }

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
    // ---- the chain as stages, in order (AMP FORGE, 2.4.3), worked out off the audio thread
    enum Stage : juce::uint8 { stGate = 0, stComp = 1, stPedal = 10, stAmp = 30, stCab = 40, stChorus = 50, stDelay = 51, stReverb = 52 };
    // an amp (classic model or capture) and a cab (classic voicing or IR): two of each for AMP FORGE
    struct AmpStage
    {
        rf::Biquad preHP, preMid, bass, mid, treble, presence;
        float k = 1, kNorm = 1, asym = 0, level = 1, namIn = 1, namOut = 1;
        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        NamCapture* cap = nullptr;   // its capture, when it plays one and it's loaded (else the classic model plays)
        bool blocked = false;        // its capture plays in the other amp already: bypassed
        void set (const AmpBlock&, double sampleRate);
    };
    struct CabStage
    {
        rf::Biquad hp, peak, notch, lp, lp2;
        juce::dsp::Convolution* ir = nullptr;
        bool blocked = false;        // its IR plays in the other cab already: bypassed
        void set (const CabBlock&, double sampleRate);
    };
    int processAmp (int which, const AmpBlock&, int n);   // returns the delay it added
    void processCab (int which, const CabBlock&, int n);
    void processChorus (float* L, float* R, int n);
    void processDelay (float* L, float* R, int n, bool classicOn);

    // audio thread
    int resolvedGen = -1;
    std::array<NamCapture*, PedalSettings::kMax> curPedalNam {};
    PedalChain pedalChain;
    std::array<AmpStage, 2> amps;
    std::array<CabStage, 2> cabs;
    Plan plan, pendingPlan;   // plan goes with `cur`, pendingPlan with `pending`
    std::atomic<int> reportedLatency { 0 };
    std::vector<float> padBuf; int padPos = 0, rackLatency = 0, osLatency = 0;

    mutable juce::SpinLock lock;
    RackSettings pending, cur;
    std::atomic<bool> dirty { true };
    std::atomic<double> tempo { 120.0 };
    double sr = 48000.0;

    // gate / comp
    float gateEnv = 0, gateGain = 0, gateThr = 0, gAtk = 0, gRel = 0, gEnvRel = 0;
    // the Metal gate (beta 4): keyed from the clean guitar, opened and closed with hysteresis and a hold,
    // and applied twice: where the gate block is, and again at the end of the amp chain (lined up with its latency)
    rf::Biquad metalKeyHp;
    float metalEnv = 0, metalGain = 0, mAtk = 0, mRel = 0, mEnvRel = 0;
    int metalHold = 0, metalHoldLen = 0; bool metalOpen = false;
    std::vector<float> metalRing; int metalPos = 0;   // the gain, per sample, for the stages after
    void metalGate (const float* key, int n) noexcept;   // writes this block's gain into metalRing
    void applyMetal (float* m, int n, int latency) const noexcept;
    float compEnv = 0, compThrDb = -24, compMakeup = 1, cAtk = 0, cRel = 0;
    juce::AudioBuffer<float> mono;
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
