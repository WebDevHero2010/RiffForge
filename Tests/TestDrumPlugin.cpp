// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// Minimal VST3 instrument used only by the tests to prove the Virtual Drummer can play a drum
// plugin: every note-on makes a short click whose level follows the velocity. Its state is
// the number of notes it has heard, and which note numbers.
#include <JuceHeader.h>
class TestDrum : public juce::AudioProcessor
{
public:
    TestDrum() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        // what it heard, readable by the host: note count, and whether notes 24/36/38/42 came
        addParameter (count = new juce::AudioParameterInt (juce::ParameterID { "count", 1 }, "Count", 0, 100000, 0));
        for (int n : { 24, 36, 38, 42 })
            addParameter (flags[n] = new juce::AudioParameterBool (juce::ParameterID { "n" + juce::String (n), 1 }, "Note " + juce::String (n), false));
    }
    const juce::String getName() const override { return "RF Test Drum"; }
    void prepareToPlay (double sr, int) override { rate = sr; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
    {
        b.clear();
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (! msg.isNoteOn()) continue;
            ++notes; seen.setBit (msg.getNoteNumber());
            *count = juce::jmin (100000, notes);
            if (auto it = flags.find (msg.getNoteNumber()); it != flags.end()) *it->second = true;
            remaining = (int) (rate * 0.03); level = msg.getFloatVelocity();
            startAt = m.samplePosition;
        }
        for (int i = juce::jmax (0, startAt); i < b.getNumSamples() && remaining > 0; ++i, --remaining)
            for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, level * 0.5f);
        startAt = 0;
    }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& mb) override
    {
        juce::MemoryOutputStream o (mb, false);
        o.writeInt (notes); o.writeString (seen.toString (10));
    }
    void setStateInformation (const void* d, int n) override
    {
        juce::MemoryInputStream in (d, (size_t) n, false);
        notes = in.readInt(); seen.parseString (in.readString(), 10);
        *count = juce::jmin (100000, notes);
        for (auto& [n, f] : flags) *f = seen[n];
    }
    double rate = 48000;
    int notes = 0, remaining = 0, startAt = 0;
    float level = 0;
    juce::BigInteger seen;
    juce::AudioParameterInt* count = nullptr;
    std::map<int, juce::AudioParameterBool*> flags;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestDrum(); }
