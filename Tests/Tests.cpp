// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// Headless checks for the engine: rendering, drums, amp rack, save/load round trip.
#include <JuceHeader.h>
#include <filesystem>
#include "Project.h"
#include "Drums.h"
#include "AmpRack.h"
#include "Engine.h"
#include "Encoders.h"
#include "TapTempo.h"
#include "Updater.h"
#include "Ambient.h"
#include "PluginScanner.h"
#include "VstFormat.h"
#include "KitLibrary.h"
#include "SampleKit.h"
#include "NamAmp.h"
#include "ToneLibrary.h"
#include "AudioImport.h"
#include "FxProcessor.h"
#include "velociloops.h"
#include "Tone3000.h"
#include "DrumPatterns.h"
#include "DrumRoom.h"
#include "RackEffects.h"
#include "AiDrummer.h"
#include "VirtualBassist.h"
#include "Bass.h"
#include "Diagnostics.h"
#include "Comp.h"
#include "FootSwitch.h"
#include "RiffWorks.h"
#include "DrumTranscriber.h"
#include "MidiLearn.h"
#include "LayerEdit.h"
#include "CloudShare.h"
#include "SecretStore.h"
#include "Feedback.h"
#include "TimeStretch.h"
#include "TakeStretch.h"
#include "Loudness.h"
#include "RecentList.h"
#include "Recovery.h"
#include "FxFrame.h"
#include "Folders.h"
#include "SongMidi.h"
#include "ImportSummary.h"
#include "GroovePacks.h"
#include "DrumsFromAudio.h"
#include "AutoParts.h"
#include "Folders.h"
#include "PeakLimiter.h"
#include "CompEditor.h"
#include "LayerIcons.h"
#include "Brand.h"
#include "InstantDrummer.h"
#include "Hydrogen.h"
#include "GuitarPro.h"
#include "Language.h"
#include "Lyrics.h"

#if ! defined (_WIN32)
 #include <execinfo.h>   // (RF_BENCH_TRACE backtraces: Linux and Mac only)
 #include <unistd.h>
#endif
static int failures = 0;

// --bench: heap allocations on the audio thread are counted while this is set (the check tool only)
static thread_local bool countAllocs = false;   // (this thread only: the loaders' threads aren't counted)
static std::atomic<long long> allocCount { 0 };
void* operator new (std::size_t n)
{
    if (countAllocs)
    {
        allocCount.fetch_add (1, std::memory_order_relaxed);
        if (std::getenv ("RF_BENCH_TRACE") != nullptr && allocCount.load() <= 12)
        {   // (where: RF_BENCH_TRACE=1 prints the first few)
           #if ! defined (_WIN32)
            countAllocs = false;
            void* frames[24]; const int k = backtrace (frames, 24);
            ::write (2, "---- alloc\n", 11); backtrace_symbols_fd (frames, k, 2);
            countAllocs = true;
           #endif
        }
    }
    if (void* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
#define CHECK(cond, msg) do { if (cond) std::cout << "PASS  " << msg << "\n"; else { std::cout << "FAIL  " << msg << "\n"; ++failures; } } while (0)

// Simulated audio device with known latency, so the realtime record path can be tested headless.
struct FakeDevice : juce::AudioIODevice
{
    FakeDevice() : AudioIODevice ("Fake", "Fake") {}
    juce::StringArray getOutputChannelNames() override { return { "L", "R" }; }
    juce::StringArray getInputChannelNames() override { return { "In 1", "In 2" }; }
    juce::Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 256 }; }
    int getDefaultBufferSize() override { return 256; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 256; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return 3; }
    juce::BigInteger getActiveInputChannels() const override { return 3; }
    int getOutputLatencyInSamples() override { return 150; }
    int getInputLatencyInSamples() override { return 100; }
};

static float peakOf (const juce::AudioBuffer<float>& b) { return b.getMagnitude (0, b.getNumSamples()); }


// ------------------------------------------------------------------ Virtual Bassist test riffs
// A plucked string (Karplus-Strong): a guitar-like tone with real harmonics and decay.
static void pluck (juce::AudioBuffer<float>& b, double sr, double t0, double t1, float midi, float gain, juce::Random& rnd)
{
    const double hz = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
    const int period = juce::jmax (2, (int) std::lround (sr / hz));
    std::vector<float> line ((size_t) period);
    for (auto& v : line) v = rnd.nextFloat() * 2.0f - 1.0f;
    int idx = 0;
    for (int i = (int) (t0 * sr); i < (int) (t1 * sr) && i < b.getNumSamples(); ++i)
    {
        const float v = line[(size_t) idx];
        const float nxt = line[(size_t) ((idx + 1) % period)];
        line[(size_t) idx] = 0.996f * 0.5f * (v + nxt);
        idx = (idx + 1) % period;
        for (int c = 0; c < b.getNumChannels(); ++c) b.addSample (c, i, v * gain);
    }
}

struct TestNote { int step; std::vector<float> pitches; };   // a note or a chord
static juce::AudioBuffer<float> makeGuitarRiff (const std::vector<TestNote>& notes, double sr, double step, int steps, float drive, int seed = 11)
{
    juce::AudioBuffer<float> b (2, (int) (sr * step * (steps + 2)));
    b.clear();
    juce::Random rnd (seed);
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const double t0 = notes[k].step * step, t1 = (k + 1 < notes.size() ? notes[k + 1].step : steps) * step;
        for (size_t j = 0; j < notes[k].pitches.size(); ++j)
            pluck (b, sr, t0 + j * 0.004, t1, notes[k].pitches[j], 0.5f / (float) notes[k].pitches.size(), rnd);   // a strum: strings a few ms apart
    }
    if (drive > 0)
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, std::tanh (b.getSample (c, i) * drive) * 0.6f);
    return b;
}

// How well the bassist hears test riffs: (roots right, pitches right incl. octave, notes).
static std::array<int, 3> bassHearing (const std::vector<TestNote>& notes, float drive, bool chordsByRoot, std::vector<juce::String>* wrong = nullptr, int seed = 11)
{
    const double sr = 48000, step = 60.0 / 110 / 4;
    const int steps = 32;
    const auto riff = makeGuitarRiff (notes, sr, step, steps, drive, seed);
    const auto heard = Bassist::hear (riff, sr, step, steps);
    int roots = 0, exact = 0;
    for (auto& n : notes)
    {
        auto it = std::find_if (heard.begin(), heard.end(), [&] (auto& h) { return h.step == n.step; });
        if (it == heard.end() || it->pitch <= 0) { if (wrong) wrong->push_back (juce::String (n.step) + ": nothing"); continue; }
        const int want = (int) std::lround (n.pitches[0]), got = (int) std::lround (it->pitch);
        const bool root = ((got - want) % 12 + 12) % 12 == 0;
        roots += root; exact += got == want;
        if (! (chordsByRoot ? root : got == want) && wrong) wrong->push_back (juce::String (n.step) + ": " + Bassist::noteName (got) + " for " + Bassist::noteName (want));
    }
    return { roots, exact, (int) notes.size() };
}

static std::vector<TestNote> testSingleNotes()
{   // a single-note riff in E minor, low strings: E2 G2 A2 B2 D3 E3 ...
    return { {0,{40}}, {2,{40}}, {3,{43}}, {4,{45}}, {6,{40}}, {8,{47}}, {10,{45}}, {11,{43}}, {12,{40}},
             {16,{50}}, {18,{52}}, {20,{47}}, {22,{45}}, {24,{43}}, {26,{42}}, {28,{40}}, {30,{38}} };
}
static std::vector<TestNote> testOpenChords()
{   // open chords, all six (or five/four) strings: E, Am, G, C, D, Em, A, and a drop-D D5
    return { {0,{40,47,52,56,59,64}}, {4,{45,52,57,60,64}}, {8,{43,47,50,55,59,67}}, {12,{48,52,55,60,64}},
             {16,{50,57,62,66}}, {20,{40,47,52,55,59,64}}, {24,{45,52,57,61,64}}, {28,{38,45,50}} };
}
static std::vector<TestNote> testPowerChords()
{   // E5 G5 A5 C5 D5 B5 F#5: root, fifth and octave
    auto pc = [] (float r) { return std::vector<float> { r, r + 7, r + 12 }; };
    return { {0,pc(40)}, {4,pc(43)}, {8,pc(45)}, {12,pc(48)}, {16,pc(50)}, {20,pc(47)}, {24,pc(42)}, {28,pc(40)} };
}

// A plugin for the lanes' tests: a gain that remembers a little of what it played (so each lane's own one matters),
// and can take its time like a real one
struct TestLanePlugin : juce::AudioPluginInstance
{
    TestLanePlugin (float g, int waitMs)
        : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())), gain (g), wait (waitMs) {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        if (wait > 0) juce::Thread::sleep (wait);
        for (int c = 0; c < juce::jmin (2, b.getNumChannels()); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, last[c] = last[c] * 0.5f + b.getSample (c, i) * gain);
        ++blocks;
    }
    using juce::AudioPluginInstance::processBlock;
    const juce::String getName() const override { return "Test"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Test"; }
    float gain, last[2] {};
    int wait;
    std::atomic<int> blocks { 0 };
};

// An echo every 100 ms, as an effect plugin with a long tail (2.4.6)
struct TestEchoPlugin : TestLanePlugin
{
    TestEchoPlugin() : TestLanePlugin (1.0f, 0) { line.setSize (2, 4800); line.clear(); }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        for (int i = 0; i < b.getNumSamples(); ++i, at = (at + 1) % 4800)
            for (int c = 0; c < 2; ++c)
            {
                const float y = b.getSample (c, i) + feedback * line.getSample (c, at);
                line.setSample (c, at, y);
                b.setSample (c, i, y);
            }
    }
    using TestLanePlugin::processBlock;
    juce::AudioBuffer<float> line;
    int at = 0;
    float feedback = 0.7f;
};

// ---- plugin menus: plugins with the same name say what tells them apart
static void testPluginMenuNames()
{
    const auto plugin = [] (const char* name, const char* maker, const char* format, const juce::String& file)
    {
        juce::PluginDescription d;
        d.name = name; d.manufacturerName = maker; d.pluginFormatName = format; d.fileOrIdentifier = file;
        return d;
    };
    const juce::File a ("C:\\Program Files\\VstPlugins"), b ("C:\\Program Files\\Steinberg\\VstPlugins");
    const juce::Array<juce::PluginDescription> list {
        plugin ("Rig", "NI", "VST", a.getChildFile ("Rig.dll").getFullPathName()),
        plugin ("Rig", "NI", "VST", b.getChildFile ("Rig.dll").getFullPathName()),
        plugin ("Rig", "NI", "VST3", "C:\\Program Files\\Common Files\\VST3\\Rig.vst3"),
        plugin ("Comp", "A", "VST", a.getChildFile ("Comp.dll").getFullPathName()),
        plugin ("Comp", "A", "VST", a.getChildFile ("Comp x64.dll").getFullPathName()),
        plugin ("Comp", "B", "VST3", "C:\\Program Files\\Common Files\\VST3\\Comp.vst3"),
        plugin ("Delay", "A", "VST3", "C:\\Program Files\\Common Files\\VST3\\Delay.vst3") };
    const auto named = PluginScan::withMenuNames (list);
    CHECK (named.size() == list.size(), "plugin menu: every plugin is still there, in the same order");
    CHECK (named[0].name == "Rig (Legacy VST, " + a.getFullPathName() + ")" && named[1].name == "Rig (Legacy VST, " + b.getFullPathName() + ")",
           "plugin menu: copies of a plugin in two folders show the folder (" + named[0].name + ")");
    CHECK (named[2].name == "Rig (VST3)", "plugin menu: the same plugin in another format shows the format");
    CHECK (named[3].name == "Comp (" + a.getChildFile ("Comp.dll").getFullPathName() + ")" && named[4].name.endsWith ("Comp x64.dll)"),
           "plugin menu: two in the same folder show their files");
    CHECK (named[5].name == "Comp" && named[6].name == "Delay", "plugin menu: other plugins keep their names (another maker's isn't a copy)");
    CHECK (named[1].fileOrIdentifier == list[1].fileOrIdentifier && named[1].isDuplicateOf (list[1]), "plugin menu: the chosen entry is still the same plugin");

    // 32-bit Legacy VST plugins say so, and a menu prefers 64 bits: it leaves out the 32-bit copy of a plugin that's there in 64 bits too
    const juce::File x86 ("C:\\Program Files (x86)\\VstPlugins");
    auto rig64 = plugin ("Rig", "NI", "VST", a.getChildFile ("Rig.dll").getFullPathName()), rig32 = plugin ("Rig", "NI", "VST", x86.getChildFile ("Rig.dll").getFullPathName());
    auto old32 = plugin ("Old", "A", "VST", x86.getChildFile ("Old.dll").getFullPathName()), other32 = plugin ("Rig", "NI", "VST", x86.getChildFile ("Rig 4.dll").getFullPathName());
    rig64.uniqueId = rig32.uniqueId = 7; old32.uniqueId = 8; other32.uniqueId = 9;   // ("Rig 4" calls itself Rig too, but is another plugin)
    const auto in32 = [&x86] (const juce::PluginDescription& d) { return d.fileOrIdentifier.startsWith (x86.getFullPathName()); };
    const auto bits = PluginScan::withMenuNames ({ rig32, rig64, old32 }, in32);
    CHECK (bits[0].name == "Rig (32-bit)" && bits[1].name == "Rig" && bits[2].name == "Old (32-bit)", "plugin menu: 32-bit plugins say so, which tells a plugin from its 64-bit copy (" + bits[0].name + ")");
    const auto offered = PluginScan::forMenus ({ rig32, rig64, old32, other32 }, in32);
    CHECK (offered.size() == 3 && offered[0].fileOrIdentifier == rig64.fileOrIdentifier && offered[1].name == "Old" && offered[2].uniqueId == 9,
           "plugin menu: 64 bits preferred, the 32-bit copy is left out; plugins that only exist in 32 bits stay (" + juce::String (offered.size()) + ")");
    CHECK (PluginScan::forMenus ({ rig32, old32 }, in32).size() == 2 && PluginScan::forMenus (list).size() == list.size(), "plugin menu: without a 64-bit copy nothing is left out");
}

#ifdef RF_TEST_VST2
// ---- VST2 plugins, each in its own RiffForge-vsthost.exe (on their own: RiffForgeTests --vst2)
static void testVst2()
{
    VstFormat::setHelperFolder (juce::File (RF_VSTHOST).getParentDirectory());
    const auto info = VstFormat::inspectDll (juce::File (RF_TEST_VST2));
    CHECK (info.isPlugin && info.is64Bit == (sizeof (void*) == 8), "VST2: recognised without loading it");
    CHECK (! VstFormat::inspectDll (juce::File ("C:\\Windows\\System32\\version.dll")).isPlugin && ! VstFormat::inspectDll (juce::File (__FILE__)).isPlugin,
           "VST2: other DLLs and files aren't taken for plugins");
    juce::AudioPluginFormatManager fm; VstFormat::addFormats (fm);
    juce::AudioPluginFormat* vst2 = nullptr;
    for (auto* f : fm.getFormats()) if (f->getName() == "VST") vst2 = f;
    CHECK (vst2 != nullptr, "VST2: offered when the helper program is there");
    juce::OwnedArray<juce::PluginDescription> found;
    if (vst2 != nullptr) vst2->findAllTypesForFile (found, RF_TEST_VST2);
    CHECK (found.size() == 1 && found[0]->name == "RF Test VST2" && found[0]->manufacturerName == "RiffForge" && ! found[0]->isInstrument,
           "VST2: the scan finds the test plugin (" + juce::String (found.size()) + ")");
    if (found.size() == 1)
    {
        const auto& desc = *found[0];
        juce::String err;
        {   // without its helper program a plugin is still recognised, isn't scanned, and loading it says what's missing
            VstFormat::setHelperFolder (juce::File (RF_VSTHOST).getParentDirectory().getChildFile ("no helper here"));
            juce::String why;
            auto none = fm.createPluginInstance (desc, 48000, 512, why);
            juce::OwnedArray<juce::PluginDescription> nothing;
            vst2->findAllTypesForFile (nothing, RF_TEST_VST2);
            CHECK (none == nullptr && why.contains ("RiffForge-vsthost") && nothing.isEmpty(), "VST2: without the helper program, loading says what's missing (" + why + ")");
            VstFormat::setHelperFolder (juce::File (RF_VSTHOST).getParentDirectory());
            CHECK (VstFormat::is32Bit (desc) == (sizeof (void*) == 4), "VST2: knows a 32-bit plugin from a 64-bit one");
        }
        auto fill = [] (juce::AudioBuffer<float>& b) { for (int c = 0; c < b.getNumChannels(); ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.8f, b.getNumSamples()); };
        auto near = [] (float a, float b) { return std::abs (a - b) < 1.0e-4f; };
        juce::MidiBuffer midi;
        if (auto inst = fm.createPluginInstance (desc, 48000, 512, err))
        {
            CHECK (inst->getTotalNumInputChannels() == 2 && inst->getTotalNumOutputChannels() == 2 && inst->getParameters().size() == 3
                   && inst->getParameters()[0]->getName (32) == "Gain" && inst->getLatencySamples() == 32, "VST2: channels, parameters and latency arrive");
            inst->prepareToPlay (48000, 512);
            juce::AudioBuffer<float> b (2, 512);
            fill (b); inst->processBlock (b, midi);
            CHECK (near (b.getSample (0, 100), 0.4f) && near (b.getSample (1, 511), 0.4f), "VST2: plays audio (0.8 -> " + juce::String (b.getSample (0, 100), 3) + ")");
            inst->getParameters()[0]->setValue (0.25f);
            fill (b); inst->processBlock (b, midi);
            CHECK (near (b.getSample (1, 10), 0.2f), "VST2: a parameter change is heard in the next block");
            CHECK (inst->getParameters()[0]->getCurrentValueAsText() == "0.25", "VST2: the plugin describes its value");
            midi.addEvent (juce::MidiMessage::noteOn (1, 100, 0.8f), 5);
            fill (b); inst->processBlock (b, midi);
            CHECK (near (b.getSample (0, 0), 0.3f), "VST2: MIDI notes reach the plugin");
            midi.clear();
            juce::AudioBuffer<float> big (2, 20000);        // more than fits in one go
            fill (big); inst->processBlock (big, midi);
            CHECK (near (big.getSample (0, 0), 0.2f) && near (big.getSample (1, 19999), 0.2f), "VST2: long blocks are played in parts");

            juce::MemoryBlock state;
            inst->getParameters()[0]->setValue (0.75f);
            inst->getStateInformation (state);
            inst->getParameters()[0]->setValue (0.1f);
            inst->setStateInformation (state.getData(), (int) state.getSize());
            CHECK (state.getSize() > 0 && near (inst->getParameters()[0]->getValue(), 0.75f), "VST2: settings are saved and restored");

            // how long a block takes in all (the plugin itself does next to nothing)
            juce::AudioBuffer<float> small (2, 64);
            std::vector<double> times;
            for (int i = 0; i < 4000; ++i)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                inst->processBlock (small, midi);
                times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6);
            }
            std::sort (times.begin(), times.end());
            CHECK (times[times.size() / 2] < 300.0, "VST2: handing a block over takes " + juce::String (times[times.size() / 2], 1) + " us (99%: "
                   + juce::String (times[times.size() * 99 / 100], 1) + " us, longest " + juce::String (times.back(), 1) + " us)");

            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            CHECK (ed != nullptr && ed->getWidth() > 0 && ed->getHeight() > 0 && std::abs (ed->getWidth() * 180 - ed->getHeight() * 320) < 700,
                   "VST2: the plugin's window opens" + (ed ? " (" + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()) + ")" : juce::String()));
            ed.reset();

            // the plugin crashes while it plays
            inst->getParameters()[1]->setValue (1.0f);
            const auto t0 = juce::Time::getMillisecondCounter();
            for (int i = 0; i < 10; ++i) { fill (b); inst->processBlock (b, midi); }
            const auto ms = juce::Time::getMillisecondCounter() - t0;
            juce::MemoryBlock after;
            inst->getStateInformation (after);
            CHECK (near (b.getSample (0, 100), 0.8f) && ms < 3000 && after == state,
                   "VST2: when a plugin crashes, RiffForge plays on and keeps its last settings (" + juce::String (ms) + " ms)");
        }
        else CHECK (false, "VST2: the test plugin loads: " + err);

        if (auto inst = fm.createPluginInstance (desc, 48000, 512, err))
        {   // ...or hangs: one late block, then the sound goes past it
            inst->prepareToPlay (48000, 512);
            inst->getParameters()[2]->setValue (1.0f);
            juce::AudioBuffer<float> b (2, 512);
            const auto t0 = juce::Time::getMillisecondCounter();
            for (int i = 0; i < 20; ++i) { fill (b); inst->processBlock (b, midi); }
            const auto ms = juce::Time::getMillisecondCounter() - t0;
            CHECK (near (b.getSample (0, 100), 0.8f) && ms < 1000, "VST2: a plugin that hangs doesn't stop the sound (" + juce::String (ms) + " ms)");
        }

        // through the engine's plugin chain, saved with the song and back
        AudioEngine eng;
        Project proj = Project::createDemo();
        eng.setProject (&proj);
        bool added = false;
        eng.addPlugin (desc, [&] (juce::String e) { added = e.isEmpty(); });
        for (int i = 0; i < 250 && ! added; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        CHECK (added && eng.numPlugins() == 1, "VST2: the engine adds it to the chain");
        if (added)
        {
            eng.plugin (0)->getParameters()[0]->setValueNotifyingHost (0.3f);
            eng.storePluginStates();
            auto pf = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_vst2.riffforge");
            saveProjectFile (proj, pf, err);
            Project back; loadProjectFile (back, pf, err);
            pf.deleteFile();
            AudioEngine eng2; eng2.setProject (&back);
            eng2.knownPlugins.addType (desc);
            bool restored = false; juce::StringArray miss;
            eng2.restorePlugins ([&] (juce::StringArray m) { restored = true; miss = m; });
            for (int i = 0; i < 250 && ! restored; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            CHECK (restored && miss.isEmpty() && eng2.numPlugins() == 1 && std::abs (eng2.plugin (0)->getParameters()[0]->getValue() - 0.3f) < 1.0e-4f,
                   "VST2: a saved song brings it back with its settings");
            eng2.shutdown();
        }
        eng.shutdown();
    }
}

// --vst2-play <plugin.dll>: loads a real VST2 plugin the way RiffForge does, plays through it and opens its window.
static void playVst2 (const juce::File& dll)
{
    VstFormat::setHelperFolder (juce::File (RF_VSTHOST).getParentDirectory());
    juce::AudioPluginFormatManager fm; VstFormat::addFormats (fm);
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : fm.getFormats()) if (f->getName() == "VST") f->findAllTypesForFile (found, dll.getFullPathName());
    CHECK (! found.isEmpty(), "the scan finds " + dll.getFileName());
    if (found.isEmpty()) return;
    juce::String err;
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto p = fm.createPluginInstance (*found[0], 48000, 128, err);
    CHECK (p != nullptr, "it loads in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms " + err);
    if (p == nullptr) return;
    std::cout << "      " << p->getName() << ": " << p->getTotalNumInputChannels() << " in, " << p->getTotalNumOutputChannels() << " out, "
              << p->getParameters().size() << " parameters, latency " << p->getLatencySamples() << "\n";
    p->prepareToPlay (48000, 128);
    juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer midi;
    if (p->acceptsMidi() && p->getTotalNumInputChannels() == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 0);
    double energy = 0.0, peak = 0.0, phase = 0.0; bool finite = true;
    std::vector<double> times;
    for (int i = 0; i < 3000; ++i)      // 8 seconds of sound, as fast as it goes
    {
        for (int s = 0; s < 128; ++s) { const auto v = (float) (0.2 * std::sin (phase)); phase += 0.0288; b.setSample (0, s, v); b.setSample (1, s, v); }
        t0 = juce::Time::getMillisecondCounterHiRes();
        p->processBlock (b, midi);
        times.push_back (juce::Time::getMillisecondCounterHiRes() - t0);
        midi.clear();
        for (int c = 0; c < 2; ++c) for (int s = 0; s < 128; ++s)
        {
            const double v = b.getSample (c, s);
            finite = finite && std::isfinite (v); energy += v * v; peak = juce::jmax (peak, std::abs (v));
        }
    }
    std::sort (times.begin(), times.end());
    CHECK (finite && energy > 0.0 && peak < 10.0, "it plays (RMS " + juce::String (std::sqrt (energy / (3000.0 * 256.0)), 3) + ", peak " + juce::String (peak, 3) + ")");
    std::cout << "      a block of 128 (2.67 ms): median " << juce::String (times[1500], 3) << " ms, 99% " << juce::String (times[2970], 3)
              << " ms, longest " << juce::String (times.back(), 3) << " ms\n";
    juce::StringArray named;
    for (auto* prm : p->getParameters()) if (named.size() < 12 && prm->getName (64).trim().isNotEmpty()) named.add (prm->getName (64) + " = " + prm->getCurrentValueAsText());
    std::cout << "      parameters: " << named.joinIntoString (", ") << "\n";
    // which parameters change the sound (the same 20 blocks each time)?
    auto level = [&]
    {
        double e = 0.0, ph = 0.0;
        for (int i = 0; i < 20; ++i)
        {
            for (int s = 0; s < 128; ++s) { const auto v = (float) (0.2 * std::sin (ph)); ph += 0.0288; b.setSample (0, s, v); b.setSample (1, s, v); }
            p->processBlock (b, midi);
            if (i >= 10) for (int s = 0; s < 128; ++s) e += (double) b.getSample (0, s) * b.getSample (0, s);
        }
        return std::sqrt (e / 1280.0);
    };
    const auto before = level();
    juce::StringArray audible;
    for (int i = 0; i < juce::jmin (64, p->getParameters().size()); ++i)
    {
        auto* prm = p->getParameters()[i];
        const auto old = prm->getValue();
        prm->setValue (old > 0.5f ? 0.0f : 1.0f);
        if (const auto now = level(); std::abs (now - before) > 0.02 * juce::jmax (1.0e-4, before)) audible.add (prm->getName (64) + ": " + juce::String (before, 3) + " -> " + juce::String (now, 3));
        prm->setValue (old);
        level();
    }
    std::cout << "      parameters that change the sound: " << (audible.isEmpty() ? juce::String ("none of the first 64") : audible.joinIntoString (", ")) << "\n";
    juce::MemoryBlock state, again;
    p->getStateInformation (state);
    p->setStateInformation (state.getData(), (int) state.getSize());
    p->getStateInformation (again);
    CHECK (state.getSize() > 0 && ! again.isEmpty(), "it saves its settings (" + juce::String ((int) state.getSize()) + " bytes) and takes them back");
    {
        juce::DocumentWindow w (p->getName(), juce::Colours::black, juce::DocumentWindow::closeButton);
        w.setUsingNativeTitleBar (true);
        auto* ed = p->createEditorIfNeeded();
        CHECK (ed != nullptr, "its window opens");
        if (ed != nullptr)
        {
            w.setContentOwned (ed, true);
            w.setTopLeftPosition (60, 60);
            w.setAlwaysOnTop (true);
            w.setVisible (true);
            for (int i = 0; i < 300; ++i)       // 6 seconds to try things in it, while it plays
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                p->processBlock (b, midi);
            }
            std::cout << "      window: " << ed->getWidth() << " x " << ed->getHeight() << "\n";
        }
    }
    // a plugin that's gone would pass the input on as it is, left and right
    double left = 0.0, right = 0.0, ph = 0.0;
    for (int i = 0; i < 400; ++i)
    {
        for (int s = 0; s < 128; ++s) { b.setSample (0, s, (float) (0.2 * std::sin (ph))); ph += 0.0288; b.setSample (1, s, 0.0f); }
        p->processBlock (b, midi);
        if (i >= 200) for (int s = 0; s < 128; ++s) { left += (double) b.getSample (0, s) * b.getSample (0, s); right += (double) b.getSample (1, s) * b.getSample (1, s); }
    }
    juce::MemoryBlock last;
    p->getStateInformation (last);
    std::cout << "      after its window closed, 0.141 on the left only gives " << juce::String (std::sqrt (left / 25600.0), 3) << " left, "
              << juce::String (std::sqrt (right / 25600.0), 3) << " right; its settings are " << (int) last.getSize() << " bytes\n";
    t0 = juce::Time::getMillisecondCounterHiRes();
    p.reset();
    std::cout << "      closed in " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) << " ms\n";
}
#endif

int main (int argc, char** argv)
{
    // Every line goes out as it is written (a file or a pipe would otherwise get it in blocks of a few KB): if the
    // tests crash, the last line shown is the last check that passed, not one some 50 checks earlier.
    std::cout << std::unitbuf;
    // --ai-ref <model folder> <taps.json> <out.json>: runs the AI Drummer's model on [[step, offset], ...]
    // and writes its groove, to compare with Magenta.js's own output (see Tests/ai_drummer_reference.md).
    // --bass-demo <song.riffforge> <style> <out.mp3>: the song with a bass line written for every riff.
    // --instantdrummer <folder>: imports a folder of converted InstantDrummer sessions into a scratch
    // library and lists what came in (for checking against a real export; nothing is kept)
    // --sfz-mix <kit.sfz> <kit id>: loads a downloaded kit for the KIT MIXER (each drum on its own output)
    // and checks every lane's hit can be turned down on its own (2.4.6)
    if (argc == 4 && juce::String (argv[1]) == "--sfz-mix")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto* k = KitLibrary::find (argv[3]);
        if (k == nullptr) { std::cout << "no such kit\n"; return 1; }
        int tagged = 0;
        SfzKitPlayer::tagOutputs (juce::File (argv[2]), k->map, tagged);
        SfzKitPlayer plain, mixed;
        juce::String err;
        plain.load (juce::File (argv[2]), k->map, err);
        mixed.load (juce::File (argv[2]), k->map, err);
        plain.setOffline (true); mixed.setOffline (true);
        std::cout << "regions " << plain.numRegions() << ", tagged " << tagged << ", mixable " << (int) mixed.mixable() << "\n";
        for (int lane = 0; lane < Lane::count; ++lane)
        {
            if (! k->map.hasOwn (lane)) continue;
            auto level = [&] (SfzKitPlayer& p, float g)
            {
                std::array<float, 5> m { 1, 1, 1, 1, 1 }; m[(size_t) Lane::mixGroup (lane)] = g;
                p.setMix (m); p.silence();
                std::vector<float> L (48000, 0.0f), R (48000, 0.0f), x (48000, 0.0f), y (48000, 0.0f);
                double e = 0;
                for (int rr = 0; rr < 12; ++rr)   // (over the kit's round robins)
                {
                    std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
                    p.render (x.data(), y.data(), 4800, 1.0f);
                    p.trigger (lane, 100, 0.0f, (juce::uint32) rr, 0);
                    p.render (L.data(), R.data(), 48000, 1.0f);
                    for (auto s : L) e += (double) s * s;
                    p.silence();
                }
                return e;
            };
            const double full = level (mixed, 1.0f), cut = level (mixed, 0.0f), before = level (plain, 1.0f), again = level (plain, 1.0f);
            std::cout << "  " << laneLabel (lane) << ": cut " << (full > 0 ? juce::String (cut / full, 4) : juce::String ("silent")) << ", as before " << (before > 0 ? juce::String (full / before, 3) : juce::String ("-")) << ", plain twice " << (before > 0 ? juce::String (again / before, 3) : juce::String ("-")) << "\n";
        }
        return 0;
    }
    if (argc == 3 && juce::String (argv[1]) == "--check-song")
    {   // 2.4.6 check tool: are a song file's recordings as they were saved?
        juce::ScopedJuceInitialiser_GUI gui;
        Project p; juce::String err; std::vector<DamagedRecording> damaged;
        if (! loadProjectFile (p, juce::File (argv[2]), err, &damaged)) { std::cout << "ERROR " << err << "\n"; return 1; }
        std::cout << p.takes.size() << " recordings, " << damaged.size() << " damaged\n";
        for (auto& line : describeDamaged (p, damaged)) std::cout << "  " << line << "\n";
        return damaged.empty() ? 0 : 2;
    }
    if (argc == 3 && juce::String (argv[1]) == "--guitar-pro")
    {   // 2.4.6 check tool: what the Guitar Pro reader finds in a tab
        juce::ScopedJuceInitialiser_GUI gui;
        juce::String err;
        auto s = GuitarPro::read (juce::File (argv[2]), err);
        if (! s) { std::cout << "ERROR " << err << "\n"; return 1; }
        const auto order = GuitarPro::playOrder (s->bars);
        std::cout << s->format << " \"" << s->title << "\" by \"" << s->artist << "\", " << s->bpm << " BPM, " << s->bars.size() << " bars, plays " << order.size() << "\n";
        for (size_t t = 0; t < s->tracks.size(); ++t)
        {
            auto& tr = s->tracks[t];
            std::map<int, int> notes;
            for (auto& h : tr.hits) ++notes[h.note];
            std::cout << "  track " << t << " \"" << tr.name << "\"" << (tr.drums ? " DRUMS " : " ") << tr.hits.size() << " hits";
            for (auto& [n, c] : notes) std::cout << " " << n << ":" << c;
            std::cout << "\n";
            if (tr.drums)
            {
                const auto mf = GuitarPro::drumMidi (*s, (int) t);
                int ons = 0;
                for (int k = 0; k < mf.getNumTracks(); ++k) for (auto* e : *mf.getTrack (k)) if (e->message.isNoteOn()) ++ons;
                juce::String e2, note;
                auto split = MidiDrums::splitSong (mf, "x", e2, "gm");
                std::cout << "    midi " << ons << " notes; " << (split ? juce::String ((int) split->grooves.size()) + " grooves over " + juce::String (split->bars) + " bars" : "no split: " + e2) << "\n";
            }
        }
        return 0;
    }
    if (argc >= 4 && juce::String (argv[1]) == "--lyrics")
    {   // 2.4.6 check tool: Transcribe lyrics on a WAV with a model file: --lyrics <model.bin> <vocals.wav> [language] [cpu]
        juce::ScopedJuceInitialiser_GUI gui;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[3])));
        if (rd == nullptr) { std::cout << "can't read the audio\n"; return 1; }
        juce::AudioBuffer<float> buf ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&buf, 0, buf.getNumSamples(), 0, true, true);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = Lyrics::transcribe (buf, rd->sampleRate, juce::File (argv[2]), argc >= 5 ? juce::String (argv[4]) : juce::String ("auto"),
                                     [] (double) { return true; }, ! (argc >= 6 && juce::String (argv[5]) == "cpu"));
        std::cout << "device: " << r.device << (r.gpu ? " (GPU)" : "") << ", " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s"
                  << (r.error.isNotEmpty() ? ", error: " + r.error : juce::String()) << "\n" << Lyrics::toLrc (r.lines);
        return r.lines.empty() ? 1 : 0;
    }
    if (argc >= 4 && juce::String (argv[1]) == "--scene")
    {   // check tool: one animated background, full size, no panels: --scene <kind number> <out.png> [frosted] [seconds]
        juce::ScopedJuceInitialiser_GUI gui;
        const Ambient::Colours cols { juce::Colour (0xff0b1424), juce::Colour (0xff9fdcff), juce::Colour (0xffe6f4ff), juce::Colour (0xffc9b8ff) };
        // (RF_SCENE_SIZE=2560x1440: another size; full screen at 1440p was the slow case in 2.4.6)
        const auto sz = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("RF_SCENE_SIZE", "1600x1000"), "x", {});
        const int W = juce::jmax (64, sz[0].getIntValue()), H = juce::jmax (64, sz[1].getIntValue());
        Ambient a; a.setKind ((Ambient::Kind) juce::String (argv[2]).getIntValue(), cols); a.setSize (W, H);
        a.warmUp (argc >= 6 ? juce::String (argv[5]).getFloatValue() : 6.0f);
        juce::Image img (juce::Image::RGB, W, H, true);
        { juce::Graphics g (img); a.paint (g, argc >= 5 && juce::String (argv[4]) == "frosted"); }
        double stepMs = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 30; ++i)
        {
            const auto s0 = juce::Time::getMillisecondCounterHiRes();
            a.step (1.0f / 30.0f);
            stepMs += juce::Time::getMillisecondCounterHiRes() - s0;
            juce::Graphics g (img); a.paint (g, argc >= 5 && juce::String (argv[4]) == "frosted");
        }
        std::cout << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 30.0, 2) << " ms a frame at " << W << "x" << H
                  << " (step " << juce::String (stepMs / 30.0, 2) << " ms)\n";
        juce::File f (argv[3]); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o);
        return 0;
    }
    if (argc == 3 && juce::String (argv[1]) == "--instantdrummer")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        auto lib = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-id-check");
        lib.deleteRecursively();
        DrumPatterns::get().setUserFolder (lib);
        const auto r = InstantDrummer::importFolder (juce::File (argv[2]));
        std::cout << r.sessions << " sessions, " << r.parts << " parts, " << r.loops << " loops\n";
        for (auto& pr : r.problems) std::cout << "PROBLEM " << pr << "\n";
        for (auto& pack : DrumPatterns::get().installedPacks())
        {
            std::cout << pack.id << "  \"" << pack.name << "\"\n";
            for (auto& pt : DrumPatterns::get().inPack (pack.id, 0))
            {
                int hits = 0; for (auto& l : pt.steps) for (auto v : l) hits += v ? 1 : 0;
                std::cout << "    " << pt.id << "  \"" << pt.name << "\"  " << pt.beats << "/4  " << pt.bars << " bars  " << pt.bpm << " BPM  " << hits << " hits"
                          << (InstantDrummer::loopFor (pt.id).existsAsFile() ? "  +rx2" : "") << "\n";
            }
        }
        for (auto q : { std::pair<const char*, const char*> { "DiscreteDrums.6Cylinder", "Verse" }, { "Demo", "MekanicBeats-Cheap" }, { "Demo", "Drum-A-Rock" },
                        { "BareBones", "Bridge" }, { "MattSorum-Basic", "Basic-Slow" }, { "AfroIslandGrooves.Bomba", "Bomba" }, { "Nobody", "Verse" } })
        {
            auto m = InstantDrummer::find (q.first, q.second);
            std::cout << "find " << q.first << " / " << q.second << " -> " << (m ? m->part + (m->exactPart ? " (exact)" : " (closest)") : juce::String ("none")) << "\n";
        }
        DrumPatterns::get().setUserFolder ({});
        lib.deleteRecursively();
        return 0;
    }
   #ifdef RF_TEST_VST2
    if (argc == 3 && juce::String (argv[1]) == "--vst2-play") { juce::ScopedJuceInitialiser_GUI gui; playVst2 (juce::File (argv[2])); return failures; }
    if (argc == 2 && juce::String (argv[1]) == "--vst2") { juce::ScopedJuceInitialiser_GUI gui; testVst2(); std::cout << (failures ? "FAILED\n" : "ALL PASSED\n"); return failures; }
   #endif
    if (argc == 5 && juce::String (argv[1]) == "--bass-demo")
    {
        juce::ScopedJuceInitialiser_GUI init;
        Project p; juce::String err;
        if (! loadProjectFile (p, juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        // the song's own bass layers out of the way, so the Virtual Bassist is the bass
        for (auto& r : p.riffs)
            for (int i = 0; i < r.numLayers(); ++i)
                if (Bassist::isBassLayer (r, i)) r.mix[(size_t) i].mute = true;
        for (auto& r : p.riffs)
        {
            Bassist::Options o; o.style = Bassist::styleFromName (argv[3]); o.drums = &r.drums;
            if (auto part = Bassist::write (Bassist::listen (p, r, -1), r.beatsPerBar, r.bars, o, err)) r.bass = *part;
            else std::cout << r.name << ": " << err << "\n";
        }
        juce::AudioBuffer<float> out;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! renderOffline (p, p.songSegments(), -1, 44100, out)) { std::cout << "render failed\n"; return 1; }
        std::cout << "rendered " << out.getNumSamples() / 44100.0 << " s in " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s\n";
        {
            auto rms = [] (const juce::AudioBuffer<float>& b) { double e = 0; for (int c = 0; c < 2; ++c) { auto* d = b.getReadPointer (c); for (int i = 0; i < b.getNumSamples(); ++i) e += (double) d[i] * d[i]; } return 10 * std::log10 (e / (2.0 * b.getNumSamples()) + 1e-12); };
            juce::AudioBuffer<float> bassOnly, drumsOnly;
            renderOffline (p, p.songSegments(), -3, 44100, bassOnly);
            renderOffline (p, p.songSegments(), -2, 44100, drumsOnly);
            std::cout << "levels: bass " << juce::String (rms (bassOnly), 1) << " dB (peak " << juce::String (bassOnly.getMagnitude (0, bassOnly.getNumSamples()), 2)
                      << "), drums " << juce::String (rms (drumsOnly), 1) << " dB, mix " << juce::String (rms (out), 1) << " dB\n";
        }
        juce::String e;
        Export::write (out, 44100, juce::File (argv[4]), Export::Format::mp3, e);
        std::cout << (e.isEmpty() ? "written" : e) << "\n";
        return 0;
    }
    // --rws <song.rws> <out.mp3>: a RiffWorks song imported and played back, with its import log.
    if ((argc == 4 || argc == 5) && juce::String (argv[1]) == "--rws")   // --rws <song> <out> [the song's export]
    {
        juce::ScopedJuceInitialiser_GUI init;
        juce::String err;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        std::optional<RiffWorks::Import> im;
        if (juce::File (argv[2]).isDirectory())   // a folder of .rwr riffs, put together in one song
        {
            auto found = juce::File (argv[2]).findChildFiles (juce::File::findFiles, false, "*.rwr");
            std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            std::vector<RiffWorks::Import> parts;
            for (auto& f : found) if (auto p = RiffWorks::importSong (f, err)) parts.push_back (std::move (*p)); else std::cout << f.getFileName() << ": " << err << "\n";
            if (! parts.empty()) im = RiffWorks::combine (std::move (parts), juce::File (argv[2]).getFileName());
        }
        else im = RiffWorks::importSong (juce::File (argv[2]), err, {}, argc == 5 ? juce::File (argv[4]) : juce::File());
        if (! im) { std::cout << err << "\n"; return 1; }
        std::cout << im->log.joinIntoString ("\n") << "\nimported in " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s\n";
        if (std::getenv ("RF_LEVELS") != nullptr)   // each riff's drums and guitars, as RiffForge plays them
            for (auto& r : im->project.riffs)
            {
                auto rms = [] (const juce::AudioBuffer<float>& b, int n) { double e = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) e += (double) b.getSample (c, i) * b.getSample (c, i); return 10 * std::log10 (e / (2.0 * n) + 1e-12); };
                juce::AudioBuffer<float> d, g, sum;
                const int n = (int) (im->project.riffSeconds (r) * 44100);
                renderOffline (im->project, { r.id }, -2, 44100, d);
                sum.setSize (2, n); sum.clear();
                for (int t = 0; t < r.numLayers(); ++t)
                    if (r.takes[(size_t) t].isNotEmpty() && ! r.mix[(size_t) t].mute
                        && renderOffline (im->project, { r.id }, im->project.layerNamesInSong().indexOf (r.names[(size_t) t]), 44100, g))
                        for (int c = 0; c < 2; ++c) sum.addFrom (c, 0, g, c, 0, juce::jmin (n, g.getNumSamples()));
                std::cout << "LEVELS " << r.name << ": drums " << juce::String (rms (d, juce::jmin (n, d.getNumSamples())), 1) << " dB, guitars " << juce::String (rms (sum, n), 1)
                          << " dB, drum volume " << r.drumVolume << ", intensity " << r.drums.intensity << (r.drums.enabled ? "" : " (off)") << "\n";
            }
        juce::AudioBuffer<float> out; juce::String e;
        if (std::getenv ("RF_NODRUMS") != nullptr) for (auto& r : im->project.riffs) r.drums.enabled = false;   // the guitars on their own
        if (! renderOffline (im->project, im->project.songSegments(), -1, 44100, out)) { std::cout << "render failed\n"; return 1; }
        const juce::File dest (argv[3]);
        Export::write (out, 44100, dest, dest.hasFileExtension ("wav") ? Export::Format::wav24 : Export::Format::mp3, e);
        std::cout << "written " << juce::String (out.getNumSamples() / 44100.0, 1) << " s " << e << "\n";
        return 0;
    }
    // --transcribe <drums.wav> <bpm> <bars> <start seconds>: the drum transcriber on a recording (mono mix).
    if (argc == 6 && juce::String (argv[1]) == "--transcribe")
    {
        juce::ScopedJuceInitialiser_GUI init;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[2])));
        if (rd == nullptr) { std::cout << "can't read\n"; return 1; }
        juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
        std::vector<float> mono ((size_t) b.getNumSamples());
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) mono[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();
        float pk = 0; for (auto v : mono) pk = juce::jmax (pk, std::abs (v));
        for (auto& v : mono) v *= 0.8f / pk;
        const double bpm = juce::String (argv[3]).getDoubleValue(), start = juce::String (argv[5]).getDoubleValue();
        const int bars = juce::String (argv[4]).getIntValue();
        const int from = (int) (start * rd->sampleRate), len = (int) (bars * 4 * 60.0 / bpm * rd->sampleRate);
        DrumTranscriber::Segment s { mono.data() + from, juce::jmin (len, (int) mono.size() - from), 0.0, bars };
        auto perf = DrumTranscriber::transcribe ({ s }, rd->sampleRate, bpm, 4);
        const char* names[] = { "crash", "ride", "ohh", "chh", "tom", "snare", "kick" };
        for (int l = 0; l < Lane::count; ++l)
        {
            std::string row ((size_t) (bars * 16), '.');
            for (auto& h : perf.hits) if (h.lane == l) { const int st = (int) std::lround (h.beat * 4); if (st >= 0 && st < bars * 16) row[(size_t) st] = 'x'; }
            std::cout << juce::String (names[l]).paddedRight (' ', 7) << row << "\n";
        }
        return 0;
    }
    // --render <song.riffforge> <only> <out.wav>: the whole song (-1), one layer (0..), drums (-2) or bass (-3), 44.1 kHz.
    if (argc >= 3 && juce::String (argv[1]) == "--bench")
    {   // 2.4.6 optimisation check tool: --bench <song.riffforge> [seconds]: how hard a song works the audio thread, and the render
        juce::ScopedJuceInitialiser_GUI gui;
        Project proj; juce::String err;
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! loadProjectFile (proj, juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        std::cout << "load: " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 1) << " ms, " << proj.riffs.size() << " riffs\n";
        proj.countInBars = 0;
        const double seconds = argc >= 4 ? juce::String (argv[3]).getDoubleValue() : 60.0;
        {
            AudioEngine eng;
            FakeDevice dev;
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            inBuf.clear();
            t0 = juce::Time::getMillisecondCounterHiRes();
            eng.play (PlayMode::song, proj.song.empty() ? proj.riffs[0].id : proj.song[0].riffId);
            std::cout << "play starts: " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 1) << " ms\n";
            for (int i = 0; i < 400; ++i)   // (warm up: the snapshot arrives, kits and caches fill)
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            std::vector<double> ms;
            const int blocks = (int) (seconds * 48000.0 / 256.0);
            allocCount = 0;
            for (int i = 0; i < blocks; ++i)
            {
                const auto a = juce::Time::getMillisecondCounterHiRes();
                countAllocs = true;
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                countAllocs = false;
                ms.push_back (juce::Time::getMillisecondCounterHiRes() - a);
            }
            eng.stop();
            std::sort (ms.begin(), ms.end());
            double sum = 0; for (auto v : ms) sum += v;
            const double budget = 256.0 / 48.0;
            std::cout << "audio thread, " << blocks << " blocks of 256 at 48 kHz (budget " << juce::String (budget, 2) << " ms):\n"
                      << "  average " << juce::String (sum / (double) ms.size(), 3) << " ms (" << juce::String (100.0 * sum / (double) ms.size() / budget, 1) << "% load), "
                      << "99th " << juce::String (ms[ms.size() * 99 / 100], 3) << " ms, worst " << juce::String (ms.back(), 3) << " ms\n"
                      << "  heap allocations " << (long long) allocCount.load() << "\n";
        }
        juce::AudioBuffer<float> out;
        t0 = juce::Time::getMillisecondCounterHiRes();
        if (! renderOffline (proj, proj.songSegments(), -1, 44100, out)) { std::cout << "render failed\n"; return 1; }
        const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, len = out.getNumSamples() / 44100.0;
        std::cout << "render: " << juce::String (len, 1) << " s of song in " << juce::String (took, 2) << " s (" << juce::String (len / juce::jmax (0.001, took), 1) << "x real time)\n";
        return 0;
    }
    if (argc == 5 && juce::String (argv[1]) == "--render")
    {
        juce::ScopedJuceInitialiser_GUI init;
        Project p; juce::String err;
        if (! loadProjectFile (p, juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        juce::AudioBuffer<float> out;
        if (! renderOffline (p, p.songSegments(), juce::String (argv[3]).getIntValue(), 44100, out)) { std::cout << "render failed\n"; return 1; }
        juce::String e;
        Export::write (out, 44100, juce::File (argv[4]), Export::Format::wav24, e);
        std::cout << "written " << out.getNumSamples() << " samples " << e << "\n";
        return 0;
    }
    // --pattern-demo <out.mp3> <id:bpm> ...: plays drum patterns one after another (4 bars each), on Black Pearl.
    if (argc >= 4 && juce::String (argv[1]) == "--pattern-demo")
    {
        juce::ScopedJuceInitialiser_GUI init;
        Project p = Project::createDefault();
        p.riffs.clear(); p.song.clear();
        p.drumKit = "Black Pearl";
        for (int a = 3; a < argc; ++a)
        {
            const juce::String arg (argv[a]);
            const auto pat = DrumPatterns::get().find (arg.upToLastOccurrenceOf (":", false, false));
            if (! pat) { std::cout << "no pattern " << arg << "\n"; continue; }
            Riff r;
            r.id = "r" + juce::String (a); r.name = pat->name;
            r.beatsPerBar = pat->beats; r.bpm = arg.fromLastOccurrenceOf (":", false, false).getIntValue();
            r.bars = juce::jmax (4, pat->bars * 2);
            r.drums = DrumPart();
            pat->applyTo (r.drums, r.beatsPerBar);
            r.drums.enabled = true; r.drums.crashOnStart = true;
            Project::normalise (r);
            p.riffs.push_back (r);
            p.song.push_back ({ r.id, 1 });
            std::cout << pat->name << " (" << r.bpm << " BPM, " << pat->beats << "/4)\n";
        }
        juce::AudioBuffer<float> out; juce::String e;
        if (! renderOffline (p, p.songSegments(), -1, 44100, out)) { std::cout << "render failed\n"; return 1; }
        Export::write (out, 44100, juce::File (argv[2]), Export::Format::mp3, e);
        std::cout << "written " << juce::String (out.getNumSamples() / 44100.0, 1) << " s " << e << "\n";
        return 0;
    }
    // --bass-probe <instrument.sfz> <key offset> <trim>: plays a test line on a bass, measures each note's
    // pitch and its level against the built-in Growlybass Lite.
    if (argc == 5 && juce::String (argv[1]) == "--bass-probe")
    {
        juce::ScopedJuceInitialiser_GUI init;
        auto play = [] (const juce::File& sfz, const BassInstrument& inst, const std::vector<int>& pitches, juce::String& heard, double& level)
        {
            BassPlayer bp; juce::String e;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            if (! bp.load (sfz, inst, e)) { std::cout << e << "\n"; return -1; }
            std::cout << "  loaded " << bp.numRegions() << " regions in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s\n";
            bp.prepare (48000, 512); bp.setOffline (true);
            const int per = 24000;
            juce::AudioBuffer<float> out (2, per * (int) pitches.size()); out.clear();
            int right = 0; double e2 = 0;
            for (size_t k = 0; k < pitches.size(); ++k)
            {
                bp.noteOn (pitches[k], 100);
                bp.render (out.getWritePointer (0, (int) k * per), out.getWritePointer (1, (int) k * per), per - 2400, 1.0f);
                bp.noteOff (pitches[k]);
                bp.render (out.getWritePointer (0, (int) k * per + per - 2400), out.getWritePointer (1, (int) k * per + per - 2400), 2400, 1.0f);
                std::vector<float> mono (14400);
                for (int i = 0; i < 14400; ++i) mono[(size_t) i] = 0.5f * (out.getSample (0, (int) k * per + 3000 + i) + out.getSample (1, (int) k * per + 3000 + i));
                for (float v : mono) e2 += (double) v * v;
                const float hz = Bassist::lowestPitch (mono.data(), (int) mono.size(), 48000, 25.0f, 200.0f);
                const int got = hz > 0 ? (int) std::lround (69 + 12 * std::log2 (hz / 440.0)) : 0;
                right += got == pitches[k];
                heard << Bassist::noteName (got) << " ";
            }
            level = 10 * std::log10 (e2 / (14400.0 * pitches.size()) + 1e-12);
            return right;
        };
        const std::vector<int> line { 23, 26, 28, 31, 33, 35, 36, 38, 40, 43, 45, 47 };   // B0 D1 E1 G1 A1 B1 C2 D2 E2 G2 A2 B2
        BassInstrument probe; probe.id = "probe"; probe.keyOffset = juce::String (argv[3]).getIntValue(); probe.trim = juce::String (argv[4]).getFloatValue();
        juce::String h1, h2; double l1 = 0, l2 = 0; juce::String e;
        std::cout << "probe:\n";
        const int r1 = play (juce::File (argv[2]), probe, line, h1, l1);
        std::cout << "  " << r1 << "/" << line.size() << " right: " << h1 << "\n";
        std::cout << "Growlybass Lite:\n";
        const int r2 = play (Basses::builtInFile (e), Basses::builtIn(), line, h2, l2);
        std::cout << "  " << r2 << "/" << line.size() << " right: " << h2 << "\n";
        std::cout << "level: probe " << juce::String (l1, 1) << " dB, Growlybass Lite " << juce::String (l2, 1) << " dB (difference " << juce::String (l2 - l1, 1) << " dB)\n";
        return 0;
    }
    // --bass-hearing: how well the Virtual Bassist hears the test riffs (quick, without the other tests).
    if (argc == 2 && juce::String (argv[1]) == "--bass-hearing")
    {
        juce::ScopedJuceInitialiser_GUI init;
        for (float drive : { 0.0f, 4.0f, 12.0f })
        {
            int r = 0, n = 0, sr2 = 0, sn = 0, pr = 0, pn = 0;
            std::vector<juce::String> w3;
            for (int seed = 1; seed <= 6; ++seed)
            {
                auto c = bassHearing (testOpenChords(), drive, true, seed == 1 ? &w3 : nullptr, seed); r += c[0]; n += c[2];
                std::vector<juce::String> ws;
                auto a2 = bassHearing (testSingleNotes(), drive, false, &ws, seed); sr2 += a2[1]; sn += a2[2];
                if (! ws.empty()) std::cout << "   seed " << seed << " single-note misses: " << juce::StringArray (ws.data(), (int) ws.size()).joinIntoString (", ") << "\n";
                auto b2 = bassHearing (testPowerChords(), drive, true, nullptr, seed); pr += b2[0]; pn += b2[2];
            }
            std::cout << "drive " << drive << " over 6 string variations: single notes " << sr2 << "/" << sn << ", power chord roots " << pr << "/" << pn
                      << ", open chord roots " << r << "/" << n << " (first: " << juce::StringArray (w3.data(), (int) w3.size()).joinIntoString (", ") << ")\n";
            std::vector<juce::String> w1, w2;
            auto a = bassHearing (testSingleNotes(), drive, false, &w1);
            auto b = bassHearing (testPowerChords(), drive, true, &w2);
            std::cout << "drive " << drive << ": single notes " << a[1] << "/" << a[2] << " exact (" << a[0] << " right note name)  "
                      << w1.size() << " wrong: " << juce::StringArray (w1.data(), (int) w1.size()).joinIntoString (", ") << "\n";
            std::cout << "          power chords " << b[0] << "/" << b[2] << " right root (" << b[1] << " right octave)  wrong: "
                      << juce::StringArray (w2.data(), (int) w2.size()).joinIntoString (", ") << "\n";
        }
        return 0;
    }
    // --bass-song <song.riffforge> <style>: what the Virtual Bassist hears and writes for every riff.
    if (argc == 4 && juce::String (argv[1]) == "--bass-song")
    {
        juce::ScopedJuceInitialiser_GUI init;
        Project p; juce::String err;
        if (! loadProjectFile (p, juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        for (auto& r : p.riffs)
        {
            const auto heard = Bassist::listen (p, r, -1);
            std::cout << "== " << r.name << "  " << r.bpm << " BPM, " << r.bars << " bars\n  heard:";
            for (auto& h : heard) std::cout << " " << h.step << ":" << (h.pitch > 0 ? Bassist::noteName ((int) std::lround (h.pitch)) : juce::String ("?")) << "/" << h.length << "(" << juce::String (h.confidence, 2) << ")";
            Bassist::Options o; o.style = Bassist::styleFromName (argv[3]); o.drums = &r.drums;
            auto part = Bassist::write (heard, r.beatsPerBar, r.bars, o, err);
            std::cout << "\n  bass: ";
            if (! part) { std::cout << err << "\n"; continue; }
            for (auto& n : part->notes) std::cout << " " << n.step << ":" << Bassist::noteName (n.pitch) << "/" << n.length;
            std::cout << "\n";
        }
        return 0;
    }
    // --ai-song <model folder> <song.riffforge> <variation> <seed> [style] [metal 0-3] [max bars]: what the AI Drummer
    // hears and writes for every riff (2.4.6: with tap2drum_4bar / groovae_2bar_humanize beside the model folder, those too)
    if (argc >= 6 && juce::String (argv[1]) == "--ai-song")
    {
        juce::ScopedJuceInitialiser_GUI init;
        AiDrummer::Model m, four, human; juce::String err, e2;
        if (! m.load (juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        const bool haveFour = four.load (juce::File (argv[2]).getSiblingFile ("tap2drum_4bar"), e2);
        const bool haveHuman = human.load (juce::File (argv[2]).getSiblingFile ("groovae_2bar_humanize"), e2) && human.isHumanizer();
        std::cout << "4-bar model: " << (haveFour ? "yes" : "no") << ", humanize model: " << (haveHuman ? "yes" : "no") << "\n";
        Project p;
        if (! loadProjectFile (p, juce::File (argv[3]), err)) { std::cout << err << "\n"; return 1; }
        for (auto& r : p.riffs)
        {
            const auto rhythm = AiDrummer::listen (p, r, -1, argc > 8 ? juce::jlimit (1, 64, juce::String (argv[8]).getIntValue()) : 4);
            AiDrummer::Options o; o.variation = juce::String (argv[4]).getFloatValue(); o.seed = juce::String (argv[5]).getLargeIntValue();
            if (argc > 6) o.style = juce::String (argv[6]) == "-" ? juce::String() : juce::String (argv[6]);
            if (argc > 7) o.metal = (AiDrummer::Options::Metal) juce::jlimit (0, 3, juce::String (argv[7]).getIntValue());
            if (argc > 8) o.maxBars = juce::jlimit (1, 64, juce::String (argv[8]).getIntValue());
            if (haveFour) o.phraseModel = &four;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto part = AiDrummer::generate (m, rhythm, r.beatsPerBar, r.bars, o, err);
            std::cout << "(" << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) << " ms";
            if (part) std::cout << ", swing " << part->swing << " /" << part->unit << ", style match " << AiDrummer::styleMatch (*part, o.style, r.beatsPerBar, 4);
            if (part && haveHuman) { auto h = *part; juce::String he; std::cout << ", humanized " << AiDrummer::humanizePart (human, h, he) << " hits " << he; }
            std::cout << ")\n";
            std::cout << "== " << r.name << "  " << r.bpm << " BPM " << r.beatsPerBar << "/4, " << r.bars << " bars, " << r.numTakes() << " layers\n";
            juce::String riff = "riff  ";
            for (int s2 = 0; s2 < rhythm.numSteps(); ++s2) riff << (rhythm.strength[(size_t) s2] > 0 ? juce::String (juce::jmin (9, (int) (rhythm.strength[(size_t) s2] * 10))) : juce::String (s2 % 4 == 0 ? "-" : " "));
            std::cout << riff << "\n";
            if (! part) { std::cout << err << "\n"; continue; }
            for (int l = 0; l < Lane::count; ++l)
            {
                juce::String row = juce::String (Lane::keys[l]).paddedRight (' ', 7); bool any = false;
                for (auto v : part->pattern[(size_t) l]) { row << (v == Step::accent ? "X" : v == Step::hit ? "x" : v == Step::ghost ? "o" : "."); any |= v != Step::off; }
                if (any) std::cout << row << "\n";
            }
        }
        return 0;
    }
    // --ai-try <model folder> <taps.json> <variation> <seed>: prints the part the AI Drummer writes.
    if (argc == 6 && juce::String (argv[1]) == "--ai-try")
    {
        AiDrummer::Model m; juce::String err;
        if (! m.load (juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        AiDrummer::Rhythm taps { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) };
        const auto list = juce::JSON::parse (juce::File (argv[3]));
        if (auto* a = list.getArray())
            for (auto& t : *a) { taps.strength[(size_t) (int) t[0]] = t.size() > 2 ? (float) (double) t[2] : 1.0f; taps.offset[(size_t) (int) t[0]] = (float) (double) t[1]; }
        AiDrummer::Options o; o.variation = juce::String (argv[4]).getFloatValue(); o.seed = juce::String (argv[5]).getLargeIntValue();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto part = AiDrummer::generate (m, taps, 4, 2, o, err);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        if (! part) { std::cout << err << "\n"; return 1; }
        juce::String riff = "riff  ";
        for (int s2 = 0; s2 < 32; ++s2) riff << (taps.strength[(size_t) s2] > 0 ? "|" : (s2 % 4 == 0 ? "-" : " "));
        std::cout << riff << "   (" << juce::String (ms, 0) << " ms)\n";
        const char* names[] = { "crash ", "ride  ", "ohh   ", "chh   ", "tom   ", "snare ", "kick  " };
        for (int l = 0; l < Lane::count; ++l)
        {
            juce::String row = names[l]; bool any = false;
            for (auto v : part->pattern[(size_t) l]) { row << (v == Step::accent ? "X" : v == Step::hit ? "x" : v == Step::ghost ? "o" : "."); any |= v != Step::off; }
            if (any) std::cout << row << "\n";
        }
        return 0;
    }
    if (argc == 5 && juce::String (argv[1]) == "--ai-ref")
    {
        AiDrummer::Model m; juce::String err;
        if (! m.load (juce::File (argv[2]), err)) { std::cout << err << "\n"; return 1; }
        AiDrummer::Rhythm taps { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) };
        const auto list = juce::JSON::parse (juce::File (argv[3]));
        if (auto* a = list.getArray())
            for (auto& t : *a) { taps.strength[(size_t) (int) t[0]] = 1.0f; taps.offset[(size_t) (int) t[0]] = (float) (double) t[1]; }
        juce::Array<juce::var> out;
        for (auto& step : m.drumify (taps, -1, 1))
        {
            for (auto& h : step) out.add (h.on ? 1.0 : 0.0);
            for (auto& h : step) out.add (h.velocity);
            for (auto& h : step) out.add (h.offset);
        }
        juce::File (argv[4]).replaceWithText (juce::JSON::toString (out));
        return 0;
    }
    // The tests also act as the plugin-scanner process for the out-of-process scanning test.
    if (argc > 1 && juce::String (argv[1]).contains (PluginScan::processId))
    {
        juce::ScopedJuceInitialiser_GUI init;
        juce::StringArray args; for (int i = 1; i < argc; ++i) args.add (argv[i]);
        if (! PluginScan::startWorkerIfAsked (args.joinIntoString (" "))) return 1;
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    juce::ScopedJuceInitialiser_GUI init;
    auto p = Project::createDemo();
    p.bpm = 120;

    // a fake 4-bar take at 44.1k (engine renders at 48k -> exercises resampling)
    const double takeSr = 44100;
    const int len = (int) (p.riffSeconds (p.riffs[0]) * takeSr);
    auto buf = std::make_shared<juce::AudioBuffer<float>> (2, len);
    for (int i = 0; i < len; ++i) { float v = 0.3f * std::sin (2 * 3.14159f * 110 * i / (float) takeSr); buf->setSample (0, i, v); buf->setSample (1, i, v); }
    p.takes["take1"] = { buf, takeSr };
    p.riffs[0].takes[0] = "take1";

    // full mix
    juce::AudioBuffer<float> out;
    bool ok = renderOffline (p, p.songSegments(), -1, 48000, out);
    const double expect = p.songSeconds() + 2.0;
    CHECK (ok, "render song");
    CHECK (std::abs (out.getNumSamples() / 48000.0 - expect) < 0.01, "song length " + juce::String (out.getNumSamples() / 48000.0, 2) + "s");
    CHECK (peakOf (out) > 0.2f && peakOf (out) <= 1.0f, "mix peak " + juce::String (peakOf (out), 3));
    {   // 2.4.5: MIX DOWN and Share ring out (run on until it's quiet, at most 2 s); stems run as long as their mix
        juce::AudioBuffer<float> rung, fixedLen;
        RenderTail tail; tail.untilQuiet = true;
        renderOffline (p, p.songSegments(), -1, 48000, rung, nullptr, {}, nullptr, &tail);
        const auto music = tail.musicEnds, n = (juce::int64) rung.getNumSamples();
        const float endPeak = n > 24000 ? juce::jmax (rung.getMagnitude (0, (int) n - 24000, 24000), rung.getMagnitude (1, (int) n - 24000, 24000)) : 1.0f;
        RenderTail exact; exact.totalSamples = music + 5 * 48000;
        renderOffline (p, p.songSegments(), 0, 48000, fixedLen, nullptr, {}, nullptr, &exact);
        CHECK (std::abs (music / 48000.0 - p.songSeconds()) < 0.01 && n >= music + 24000 && n <= music + 2 * 48000
                   && endPeak < juce::Decibels::decibelsToGain (-79.0f) && fixedLen.getNumSamples() == music + 5 * 48000,
               "mixdown 2.4.5: a render rings out until quiet (" + juce::String ((n - music) / 48000.0, 2) + " s past the end), a stem as long as asked");
    }

    // stems
    juce::AudioBuffer<float> drums, t1, t2;
    renderOffline (p, p.songSegments(), -2, 48000, drums);
    renderOffline (p, p.songSegments(), 0, 48000, t1);
    renderOffline (p, p.songSegments(), 1, 48000, t2);
    CHECK (peakOf (drums) > 0.1f, "drum stem has audio (" + juce::String (peakOf (drums), 3) + ")");
    CHECK (std::abs (peakOf (t1) - 0.3f * 0.8f) < 0.02f, "track 1 stem at its volume (" + juce::String (peakOf (t1), 3) + ")");
    CHECK (peakOf (t2) == 0.0f, "empty track stem is silent");
    // 2.4.4: lane volume and pan sliders show their value
    CHECK (ValueSlider::volumeText (0.8) == "-1.9 dB" && ValueSlider::volumeText (1.0) == "0.0 dB" && ValueSlider::volumeText (1.2) == "+1.6 dB"
           && ValueSlider::volumeText (0.0) == "-inf dB" && ValueSlider::panText (0.0) == "C" && ValueSlider::panText (-0.3) == "L 30"
           && ValueSlider::panText (1.0) == "R 100" && ValueSlider::panLabel (0.0) == "PAN C" && ValueSlider::panLabel (0.45) == "PAN R45",
           "lanes: volume shows in dB and pan as L/C/R (" + ValueSlider::volumeText (0.8) + ", " + ValueSlider::panText (-0.3) + ")");
    // 2.4.5: FX FRAME. Halo at 5 of 10 by default; only what's on (and chosen) lights it; every style draws
    {
        CHECK (Theme::frameStyle == Theme::FrameStyle::halo && Theme::frameStrength == 5 && Theme::frameRiff && Theme::frameMaster && Theme::framePulse,
               "FX FRAME: Halo, strength 5, both colours and the tempo pulse by default");
        FxFrame::Frame f;
        const bool none = ! f.any();
        f.master = true;
        const bool master = f.any();
        f.style = Theme::FrameStyle::off;
        CHECK (none && master && ! f.any(), "FX FRAME: shows only while RIFF FX or MASTER FX is on, and not when set to Off");
        const float onBeat = FxFrame::pulse (true, true, 0.0, 0.0), late = FxFrame::pulse (true, true, 0.9, 0.0), steady = FxFrame::pulse (false, true, 0.5, 3.0);
        CHECK (onBeat > late && onBeat <= 1.0f && late > 0.5f && steady == 1.0f, "FX FRAME: pulses on the beat, steady when the pulse is off");
        juce::Image img (juce::Image::ARGB, 200, 120, true);
        int lit[5] = {};
        for (int st = 0; st <= 4; ++st)
        {
            img.clear (img.getBounds());
            {   // (the Graphics must be gone before the pixels are read: on Windows, Direct2D only draws into the image then)
                juce::Graphics g (img);
                FxFrame::Frame d; d.style = (Theme::FrameStyle) st; d.riff = d.master = true; d.seconds = 1.3;
                FxFrame::paint (g, { 30.0f, 30.0f, 140.0f, 60.0f }, 6.0f, d);
            }
            for (int y = 0; y < 120; y += 2) for (int x = 0; x < 200; x += 2) if (img.getPixelAt (x, y).getAlpha() > 40) ++lit[st];
        }
        CHECK (lit[0] == 0 && lit[1] > 50 && lit[2] > 50 && lit[3] > 50 && lit[4] > 5,
               "FX FRAME: each style draws round the box, Off draws nothing (" + juce::String (lit[1]) + ", " + juce::String (lit[2]) + ", "
               + juce::String (lit[3]) + ", " + juce::String (lit[4]) + ")");
    }
    // beta 4: the device clock check only counts a clear match with another standard rate
    CHECK (AudioEngine::nearestStandardRate (44090.0) == 44100.0 && AudioEngine::nearestStandardRate (48000.0) == 48000.0
           && AudioEngine::nearestStandardRate (46000.0) == 0.0 && AudioEngine::nearestStandardRate (30000.0) == 0.0,
           "device clock: a measured speed is matched to 44100/48000/... only when it's within 1.5%");
    // 2.4.5: a mismatch is only reported when a second measurement agrees (a device just plugged in settles first)
    CHECK (AudioEngine::clockFix (false) == AudioEngine::ClockFix::restartDevice && AudioEngine::clockFix (true) == AudioEngine::ClockFix::warn,
           "clock beta 3: a wrong speed first restarts the audio device by itself; only if it's still wrong after that does the warning come up");
    {   // (and restarting with no device open does nothing harmful)
        AudioEngine e; e.restartDevice (44100.0); e.restartDevice();
        CHECK (true, "clock beta 3: restarting the audio device with none open is safe");
    }
    CHECK (AudioEngine::clockStep (48000.0, 44100.0, 0.0) == AudioEngine::ClockStep::measureAgain
           && AudioEngine::clockStep (48000.0, 44100.0, 44100.0) == AudioEngine::ClockStep::mismatch
           && AudioEngine::clockStep (48000.0, 48010.0, 44100.0) == AudioEngine::ClockStep::ok
           && AudioEngine::clockStep (48000.0, 48000.0, 0.0) == AudioEngine::ClockStep::ok
           && AudioEngine::clockStep (48000.0, 46000.0, 0.0) == AudioEngine::ClockStep::ok,
           "device clock: warns only when two measurements in a row find the same other rate");

    {
        const RackSettings d;
        CHECK (! d.gate.on && ! d.comp.on && ! d.amp.on && ! d.cab.on && ! d.chorus.on && ! d.delay.on && ! d.reverb.on, "all riff effects off by default");
        CHECK (peakOf (drums) < 0.9f, "drum stem stays under full scale (" + juce::String (peakOf (drums), 3) + ")");
    }

    // kick lands on beat one: energy in first 20ms of the drum stem
    CHECK (drums.getMagnitude (0, 0, 960) > 0.2f, "first downbeat hits");

    // mute + solo
    p.riffs[0].mix[0].mute = true;
    juce::AudioBuffer<float> muted; renderOffline (p, { p.riffs[0].id }, -1, 48000, muted);
    p.riffs[0].mix[0].mute = false; p.riffs[1].drumMute = true;
    juce::AudioBuffer<float> noDrums; renderOffline (p, { p.riffs[1].id }, -1, 48000, noDrums);
    CHECK (peakOf (noDrums) == 0.0f, "drum mute silences riff with no takes");
    p.riffs[1].drumMute = false;

    // ---- every riff has its own mix, drum lane and tone (1.8.8)
    {
        Project q = Project::createDemo();
        q.takes["take1"] = { buf, takeSr };
        for (auto& r : q.riffs) { r.takes[0] = "take1"; r.drums.enabled = false; r.bars = 1; }
        q.riffs[0].mix[0].pan = -1.0f;     // verse: hard left
        q.riffs[1].mix[0].pan = 1.0f;      // chorus: hard right
        juce::AudioBuffer<float> b;
        renderOffline (q, { q.riffs[0].id, q.riffs[1].id }, -1, 48000, b);
        const int seg = (int) (q.riffSeconds (q.riffs[0]) * 48000);
        const float vL = b.getMagnitude (0, 1000, seg - 2000), vR = b.getMagnitude (1, 1000, seg - 2000);
        const float cL = b.getMagnitude (0, seg + 1000, seg - 2000), cR = b.getMagnitude (1, seg + 1000, seg - 2000);
        CHECK (vL > 0.1f && vR < 1e-4f && cR > 0.1f && cL < 1e-4f, "riffs: a layer can be panned left in one riff and right in another ("
               + juce::String (vL, 2) + "/" + juce::String (vR, 3) + ", " + juce::String (cL, 3) + "/" + juce::String (cR, 2) + ")");
        // solo in one riff doesn't silence the other riffs
        q.riffs[0].mix[1].solo = true;      // a layer with no take: everything else in the verse goes quiet
        juce::AudioBuffer<float> b2;
        renderOffline (q, { q.riffs[0].id, q.riffs[1].id }, -1, 48000, b2);
        CHECK (b2.getMagnitude (0, 1000, seg - 2000) < 1e-4f && b2.getMagnitude (1, seg + 1000, seg - 2000) > 0.1f, "riffs: solo only applies inside its own riff");
        q.riffs[0].mix[1].solo = false;
        // the drum and bass lanes' solo only counts while they're on: switched off, their lanes aren't shown
        q.riffs[0].drumSolo = true; q.riffs[0].bassSolo = true;   // (drums and bass are off here)
        juce::AudioBuffer<float> b2b;
        renderOffline (q, { q.riffs[0].id }, -1, 48000, b2b);
        CHECK (b2b.getMagnitude (0, 1000, seg - 2000) > 0.1f && ! q.riffs[0].anySolo(), "riffs: a soloed drum or bass lane that's off doesn't silence the layers");
        q.riffs[0].drums.enabled = true;
        CHECK (q.riffs[0].anySolo(), "riffs: ...and counts again once the drummer is on");
        q.riffs[0].drums.enabled = false; q.riffs[0].drumSolo = false; q.riffs[0].bassSolo = false;
        // drum lane per riff
        for (auto& r : q.riffs) { r.drums.enabled = true; r.mix[0].mute = true; }
        q.riffs[0].drumVolume = 0.0f;
        juce::AudioBuffer<float> b3;
        renderOffline (q, { q.riffs[0].id, q.riffs[1].id }, -1, 48000, b3);
        CHECK (b3.getMagnitude (0, 0, seg - 100) < 1e-4f && b3.getMagnitude (0, seg, seg) > 0.05f, "riffs: drum volume is set per riff");
        // a new riff starts from the shown riff's mix and tone
        q.riffs[1].rack.amp.gain = 9.0f;
        const auto made = q.makeRiff ("Bridge", &q.riffs[1]);
        CHECK (made.numLayers() == 0 && made.rack.amp.gain == 9.0f && made.numTakes() == 0,
               "riffs: a new riff starts with the selected riff's tone and no layers");
        // 2.4.0: adding and removing a layer only changes that riff
        const int otherBefore = q.riffs[0].numLayers();
        const int added = Project::addLayer (q.riffs[1], "Extra");
        Project::removeLayer (q.riffs[1], 0);
        auto& rb = q.riffs[1];
        CHECK (added >= 0 && rb.names.back() == "Extra" && rb.mix.size() == rb.names.size() && rb.takes.size() == rb.names.size()
               && q.riffs[0].numLayers() == otherBefore && rb.mix[0].pan == 0.0f, "riffs: a layer added or removed in one riff leaves the others alone");
    }

    // ---- 2.4.0: the AI parts for every riff (after a RiffWorks import)
    {
        const double sr = 48000, step = 60.0 / 110 / 4;
        Project p = Project::createDefault();
        auto guitar = std::make_shared<juce::AudioBuffer<float>> (makeGuitarRiff (testSingleNotes(), sr, step, 32, 4.0f));
        auto st = std::make_shared<juce::AudioBuffer<float>> (2, guitar->getNumSamples());
        for (int c = 0; c < 2; ++c) st->copyFrom (c, 0, *guitar, 0, 0, guitar->getNumSamples());
        p.takes["g"] = { st, sr };
        auto mk = [&] (const juce::String& name, std::vector<juce::String> names, std::vector<juce::String> takes)
        {
            auto r = p.makeRiff (name);
            r.bpm = 110; r.bars = 2; r.beatsPerBar = 4;
            r.names = names; r.takes = takes; r.mix.assign (names.size(), {});
            p.riffs.push_back (r);
            return r.id;
        };
        p.riffs.clear();
        const auto plain = mk ("Verse", { "Rhythm Guitar" }, { "g" });
        const auto withBass = mk ("Chorus", { "Rhythm Guitar", "Bass" }, { "g", "g" });
        const auto empty = mk ("Intro", {}, {});
        const auto real = mk ("Bridge", { "Rhythm Guitar" }, { "g" });
        p.findRiff (real)->drums.patternId = "riffworks:drums";
        const auto plan = AutoParts::plan (p, true, true);
        auto has = [] (const std::vector<juce::String>& v, const juce::String& id) { return std::find (v.begin(), v.end(), id) != v.end(); };
        CHECK (has (plan.drums, plain) && has (plan.drums, withBass) && ! has (plan.drums, empty) && ! has (plan.drums, real),
               "ai parts: drums for riffs with recordings, not ones with their real drums or none");
        CHECK (has (plan.bass, plain) && ! has (plan.bass, withBass) && ! has (plan.bass, empty) && has (plan.bass, real),
               "ai parts: bass for riffs with recordings and no bass of their own");
        AutoParts::Plan bassOnly; bassOnly.bass = plan.bass;
        const auto w = AutoParts::write (p, bassOnly, 28);
        CHECK (w.bass.size() == 2 && w.failed == 0 && ! w.bass.at (plain).notes.empty(), "ai parts: the bassist writes a line for each (" + juce::String ((int) w.bass.size()) + ")");
        const auto before = p.findRiff (plain)->drums.intensity;
        CHECK (AutoParts::apply (p, w) == 2 && p.findRiff (plain)->bass.enabled && ! p.findRiff (empty)->bass.enabled
               && p.findRiff (plain)->drums.intensity == before, "ai parts: put in the riffs, nothing else changed");
        // the AI Drummer when it isn't installed: says so, and nothing is half done
        AiDrummer::Library::setFolderForTesting (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_no_ai_drummer"));
        AutoParts::Plan drumsOnly; drumsOnly.drums = plan.drums;
        const auto wd = AutoParts::write (p, drumsOnly, 28);
        CHECK (wd.drums.empty() && wd.error.isNotEmpty() && wd.failed == (int) plan.drums.size(), "ai parts: without the AI Drummer installed, it says so");
        AiDrummer::Library::setFolderForTesting ({});
    }

    // ---- 2.4.0: the song's play button pauses, and play carries on from there
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        for (auto& r : proj.riffs) { r.bars = 1; r.drums.enabled = false; }
        proj.song = { { proj.riffs[0].id, 2 }, { proj.riffs[1].id, 1 } };
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        inBuf.clear();
        const int len = (int) (proj.riffSeconds (proj.riffs[0]) * 48000);
        eng.play (PlayMode::song, proj.riffs[0].id);
        for (int done = 0; done < len + 5000; done += 256)   // into the second pass of the first riff
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        const auto at = eng.getPosition();
        eng.stop();
        CHECK (at.playing && at.segIndex == 1 && at.samples > 4000 && at.samples < 6000, "pause: where the song was (pass 2, " + juce::String (at.samples) + " samples in)");
        eng.play (PlayMode::song, proj.riffs[0].id, at.segIndex, at.samples);
        eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        const auto back = eng.getPosition();
        CHECK (back.playing && back.segIndex == at.segIndex && back.samples == at.samples + 256, "pause: play carries on from there");
        eng.stop();
        eng.play (PlayMode::song, proj.riffs[0].id);
        eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        CHECK (eng.getPosition().segIndex == 0 && eng.getPosition().samples == 256, "pause: playing from the start still starts at the start");
        eng.stop();
    }

    // ---- 2.4.5: the reference track: A/B plays it instead of the song, from the same place, at its gain
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        for (auto& r : proj.riffs) { r.bars = 1; r.drums.enabled = false; }
        proj.song = { { proj.riffs[0].id, 1 }, { proj.riffs[1].id, 1 } };
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.setMasterGain (1.0f);
        // a ramp at 24 kHz (half the device's rate): sample k is k / 1e6
        auto ref = std::make_shared<juce::AudioBuffer<float>> (2, 240000);
        for (int k = 0; k < 240000; ++k) { ref->setSample (0, k, k / 1.0e6f); ref->setSample (1, k, -k / 1.0e6f); }
        eng.setReference (ref, 24000);
        eng.setReferenceOn (true);
        eng.setReferenceGain (0.5f);
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        inBuf.clear();
        const int seg1 = (int) std::llround (proj.riffSeconds (proj.riffs[0]) * 48000);
        eng.play (PlayMode::song, proj.riffs[0].id, 1);   // from the second riff: the reference from there too
        eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        const float expect = (seg1 / 2 + 100 / 2.0f) / 1.0e6f * 0.5f;   // sample 100 of the block, at half rate, at half gain
        CHECK (std::abs (outBuf.getSample (0, 100) - expect) < 2e-6f && std::abs (outBuf.getSample (1, 100) + expect) < 2e-6f,
               "reference: plays from where the song is, at its own rate, at its gain (" + juce::String (outBuf.getSample (0, 100), 6) + " / " + juce::String (expect, 6) + ")");
        eng.setReferenceOn (false);
        eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        CHECK (std::abs (outBuf.getSample (0, 100) - (seg1 / 2 + (256 + 100) / 2.0f) / 1.0e6f * 0.5f) > 1e-5f, "reference: off, the song plays again");
        eng.setReference (nullptr, 0);
        CHECK (! eng.hasReference() && ! eng.referenceOn(), "reference: removed, and A/B is off");
        eng.stop();
    }

    // ---- 2.4.0: SESSION + PART, and VARIATION (in the spirit of InstantDrummer)
    {
        const auto rock = *DrumPatterns::get().find ("rf:rock");
        auto lane = [] (const DrumPattern& p, int l) { return PatternText::encode (p.steps[(size_t) l]); };
        auto hits = [] (const DrumPattern& p, int l) { int n = 0; for (auto v : p.steps[(size_t) l]) n += v != 0; return n; };
        const auto verse = DrumParts::make (rock, "Verse");
        CHECK (lane (verse, Lane::kick) == lane (rock, Lane::kick) && lane (verse, Lane::chh) == lane (rock, Lane::chh), "parts: Verse is the groove as it is");
        const auto chorus = DrumParts::make (rock, "Chorus");
        CHECK (hits (chorus, Lane::chh) == 0 && hits (chorus, Lane::ride) >= hits (rock, Lane::chh) && chorus.steps[Lane::crash][0] == Step::accent
               && lane (chorus, Lane::kick) == lane (rock, Lane::kick), "parts: Chorus moves the time to the ride, with a crash on 1");
        const auto bridge = DrumParts::make (rock, "Bridge");
        bool halfTime = hits (bridge, Lane::snare) == bridge.bars;
        for (int b = 0; b < bridge.bars; ++b) halfTime = halfTime && bridge.steps[Lane::snare][(size_t) (b * 16 + 8)] != 0;
        CHECK (halfTime, "parts: Bridge is half time (the backbeat on 3): " + lane (bridge, Lane::snare));
        const auto intro = DrumParts::make (rock, "Intro");
        bool quarters = hits (intro, Lane::chh) > 0;
        for (int k = 0; k < intro.length(); ++k) quarters = quarters && (intro.steps[Lane::chh][(size_t) k] == 0 || k % 4 == 0);
        CHECK (quarters && hits (intro, Lane::snare) == 2, "parts: Intro keeps time on quarters, with a pickup at the end");
        const auto brk = DrumParts::make (rock, "Breakdown");
        bool brkOk = hits (brk, Lane::crash) == brk.bars * 4 && hits (brk, Lane::chh) == 0 && hits (brk, Lane::snare) == brk.bars && hits (brk, Lane::kick) >= hits (rock, Lane::kick);
        for (int b = 0; b < brk.bars; ++b) brkOk = brkOk && brk.steps[Lane::snare][(size_t) (b * 16 + 8)] && brk.steps[Lane::crash][(size_t) (b * 16)] == Step::accent;
        CHECK (brkOk, "parts: Breakdown is heavy half time: the groove's kick, snare on 3, crashes on every beat");
        const auto fillPart = DrumParts::make (rock, "Fill");
        CHECK (fillPart.bars == 1 && fillPart.length() == 16 && hits (fillPart, Lane::snare) >= 4 && hits (fillPart, Lane::tom) == 4, "parts: Fill is one bar into the next riff");
        const auto ending = DrumParts::make (rock, "Ending");
        int total = 0; for (int l = 0; l < Lane::count; ++l) total += hits (ending, l);
        CHECK (ending.bars == 1 && total == 2 && ending.steps[Lane::crash][0] && ending.steps[Lane::kick][0], "parts: Ending is one last hit");
        CHECK (lane (brk, Lane::crash).substring (0, 16) != lane (ending, Lane::crash).substring (0, 16)
               && lane (brk, Lane::kick) != lane (bridge, Lane::kick), "parts: Breakdown isn't the Ending or the Bridge");

        // VARIATION: off, every pass the same; on, the first pass as written, later passes a little different, the same way every time
        DrumPart d;
        rock.applyTo (d, 4);
        d.crashOnStart = false; d.fill = false;
        auto pass = [&d] (int n)
        {
            juce::String s;
            for (int k = 0; k < 4 * 16; ++k) for (int l = 0; l < Lane::count; ++l) { const auto h = riffStep (d, 4, l, k, n, false); s << h.value << (int) (h.velocity * 100) << ","; }
            return s;
        };
        juce::String written;
        for (int k = 0; k < 4 * 16; ++k) for (int l = 0; l < Lane::count; ++l) { const auto h = playedStep (d, l, k % d.length()); written << h.value << (int) (h.velocity * 100) << ","; }
        CHECK (pass (0) == written && pass (3) == written, "variation: off, every pass plays as written");
        d.variation = 1.0f;
        int differ = 0;
        for (int n = 1; n <= 8; ++n) differ += pass (n) != written;
        CHECK (pass (0) == written && differ >= 6 && pass (5) == pass (5) && pass (5) != pass (6),
               "variation: the first pass as written, later ones each a little different (" + juce::String (differ) + " of 8), the same each time");
        // ... and not too different: the backbeat stays
        int backbeat = 0;
        for (int n = 1; n <= 8; ++n) for (int k : { 4, 12, 20, 28 }) backbeat += riffStep (d, 4, Lane::snare, k, n, false).value != 0;
        CHECK (backbeat == 32, "variation: the backbeat is still there on every pass");
        // saved with the song
        Project p = Project::createDemo();
        p.riffs[0].drums.variation = 0.7f; p.riffs[0].drums.part = "Chorus";
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_parts.riffforge");
        juce::String err; saveProjectFile (p, f, err);
        Project q; loadProjectFile (q, f, err);
        CHECK (std::abs (q.riffs[0].drums.variation - 0.7f) < 1e-4f && q.riffs[0].drums.part == "Chorus", "variation and part: saved with the song");
        f.deleteFile();
    }

    // ---- lanes at the same time (LaneWorkers.h): every job runs once, and they don't wait for each other
    {
        LaneWorkers pool (3);
        std::array<std::atomic<int>, 16> ran {};
        std::atomic<int> wrongThread { 0 };
        bool once = true;
        for (int round = 0; round < 3000 && once; ++round)
        {
            const int n = 1 + round % 16;
            for (auto& r : ran) r = 0;
            auto job = [&] (int index, int thread) { ++ran[(size_t) index]; if (thread < 0 || thread > 3) ++wrongThread; };
            pool.run (n, job);
            for (int i = 0; i < 16; ++i) once = once && ran[(size_t) i] == (i < n ? 1 : 0);
        }
        CHECK (once && wrongThread == 0 && pool.numThreads() == 3, "lane workers: in 3000 batches every job ran, and ran once");
        // (not a stopwatch: shared build machines can be slow to wake a thread. Whether the jobs overlapped is what counts.)
        std::atomic<int> busy { 0 }, most { 0 };
        auto slow = [&] (int, int)
        {
            const int now = ++busy;
            for (int m = most.load(); now > m && ! most.compare_exchange_weak (m, now);) {}
            juce::Thread::sleep (20);
            --busy;
        };
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        pool.run (4, slow);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        CHECK (most.load() >= 2, "lane workers: four jobs of 20 ms each overlap (" + juce::String (most.load()) + " at once, done in "
                                     + juce::String (juce::roundToInt (ms)) + " ms; one after another: 80)");
    }

    // ---- layers with plugins play at the same time, and sound exactly as they do one after another
    {
        const double sr = 48000;
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        const int len = (int) std::llround (p.riffSeconds (r) * sr);
        juce::Random rnd (7);
        for (int i = 0; i < 4; ++i)
        {
            auto audio = std::make_shared<juce::AudioBuffer<float>> (2, len);
            for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) audio->setSample (c, k, rnd.nextFloat() * 0.4f - 0.2f);
            p.takes["lane" + juce::String (i)] = Take { audio, sr, {} };
            r.takes[(size_t) i] = "lane" + juce::String (i);
            r.mix[(size_t) i].pan = (float) i * 0.2f - 0.3f;
            r.mix[(size_t) i].plugins = { { "<PLUGIN/>", "Test", {}, false, "p" + juce::String (i) } };
        }
        r.mix[1].fx.drive.on = true;                 // (a layer with FX and a plugin)
        r.mix[2].env.add (0.0, 1.0f); r.mix[2].env.add (2.0, 0.2f);   // (2.4.5: and one with a volume envelope, before its plugin)
        r.mix[4].fx.delay.on = true;                 // (and FX on a layer without a take: nothing to play)
        r.drums.enabled = false;
        std::vector<std::shared_ptr<TestLanePlugin>> made;
        // plays the riff for 40 blocks with new plugins: threads 0 = one after another, as an offline render does
        auto play = [&] (int threads, int waitMs, double& ms, int& workers)
        {
            LayerPluginMap map;
            made.clear();
            for (int i = 0; i < 4; ++i) { made.push_back (std::make_shared<TestLanePlugin> (0.5f + 0.1f * (float) i, waitMs)); map["p" + juce::String (i)] = made.back(); }
            const auto s = buildSnapshot (p, sr, p.songSegments(), -1, nullptr, {}, false, {}, &map, 512);
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers);
            if (threads > 0) ren.ensureWorkers (juce::jmax (s->fxLayers, s->plugLayers), threads);
            workers = ren.numWorkers();
            Transport t; t.mode = PlayMode::loop; t.loopRiff = 0;
            juce::AudioBuffer<float> out (2, 512 * 40);
            out.clear();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int b = 0; b < 40; ++b) ren.render (*s, t, out.getWritePointer (0, b * 512), out.getWritePointer (1, b * 512), 512);
            ms = juce::Time::getMillisecondCounterHiRes() - t0;
            if (! s->parallel || s->plugLayers != 4) out.clear();   // (the snapshot must say that lanes can play at once)
            return out;
        };
        double ms = 0; int workers = 0;
        const auto inTurn = play (0, 0, ms, workers);
        CHECK (workers == 0 && inTurn.getMagnitude (0, 512 * 40) > 0.05f && made[3]->blocks == 40, "lanes: without threads the layers play one after another, through their plugins");
        const auto atOnce = play (3, 0, ms, workers);
        bool same = true;
        for (int c = 0; c < 2 && same; ++c) for (int k = 0; k < 512 * 40 && same; ++k) same = inTurn.getSample (c, k) == atOnce.getSample (c, k);
        CHECK (workers == 3 && same && made[0]->blocks == 40 && made[3]->blocks == 40, "lanes: at the same time they sound exactly the same, sample for sample");
        double slowInTurn = 0, slowAtOnce = 0;
        play (0, 2, slowInTurn, workers);
        play (3, 2, slowAtOnce, workers);
        CHECK (slowAtOnce < slowInTurn * 0.6, "lanes: four layers with plugins that take their time: " + juce::String (juce::roundToInt (slowAtOnce)) + " ms at the same time, "
                                             + juce::String (juce::roundToInt (slowInTurn)) + " ms one after another");
    }

    // ---- 2.4.6: effects ring on over a change of riffs, and at the end of the song
    {
        const double sr = 48000;
        const int len = 96000;   // (a riff: a 4/4 bar at 120 BPM)
        // Riffs A, B, C, D of one bar, each with a burst of noise in its last 150 ms on its first layer.
        auto song = [&] (const juce::StringArray& order)
        {
            Project p; p.metronome = false; p.drumRoom = "dry";
            p.riffs.clear(); p.song.clear();
            for (int k = 0; k < 4; ++k)
            {
                auto a = std::make_shared<juce::AudioBuffer<float>> (2, len);
                a->clear();
                juce::Random r (k + 1);
                for (int i = len - 7200; i < len; ++i) for (int c = 0; c < 2; ++c) a->setSample (c, i, r.nextFloat() * 0.3f - 0.15f);
                Riff rf; rf.id = juce::String::charToString ((juce::juce_wchar) ('A' + k)); rf.name = rf.id; rf.bars = 1; rf.bpm = 120;
                rf.drums.enabled = false; rf.bass.enabled = false;
                p.takes["t" + rf.id] = Take { a, sr, {} };
                rf.names = { "One" }; rf.takes = { "t" + rf.id }; rf.mix.resize (1);
                p.riffs.push_back (rf);
            }
            for (auto& id : order) p.song.push_back ({ id, 1 });
            return p;
        };
        auto echoes = [] (FxStrip& f, float ms) { f.delay.on = true; f.delay.time = ms; f.delay.feedback = 45; f.delay.mix = 40; f.reverb.on = true; f.reverb.size = 60; f.reverb.mix = 40; };
        std::map<juce::String, std::shared_ptr<TestEchoPlugin>> made;
        auto render = [&] (Project p, const juce::StringArray& order)
        {
            p.song.clear();
            for (auto& id : order) p.song.push_back ({ id, 1 });
            LayerPluginMap map;
            made.clear();
            for (auto& r : p.riffs) r.forEachPluginList ([&] (auto& l) { for (auto& s : l) if (! map.count (s.uid)) { made[s.uid] = std::make_shared<TestEchoPlugin>(); map[s.uid] = made[s.uid]; } });
            RenderTail tail; tail.totalSamples = (juce::int64) juce::jmax (4, order.size()) * len + (juce::int64) (2.5 * sr);
            juce::AudioBuffer<float> b;
            renderOffline (p, p.songSegments(), 0, sr, b, nullptr, {}, &map, &tail);   // (a stem: no limiter)
            return b;
        };
        // Everything here only adds up (no drive, no compressor), so a song must sound exactly like each of its riffs
        // played alone and left to ring, added together where they start. The biggest difference, and what rings.
        auto compare = [&] (const Project& p, const juce::StringArray& order, float& rings)
        {
            const auto all = render (p, order);
            juce::AudioBuffer<float> sum (2, all.getNumSamples());
            sum.clear();
            rings = 0.0f;
            for (int k = 0; k < order.size(); ++k)
            {
                const auto one = render (p, { order[k] });
                const int at = k * len, n = juce::jmin (one.getNumSamples(), sum.getNumSamples() - at);
                for (int c = 0; c < 2; ++c) sum.addFrom (c, at, one, c, 0, n);
                rings = juce::jmax (rings, one.getRMSLevel (0, len + 4800, 9600));
            }
            // (up to the fourth change: a riff rings through the next three, then makes room)
            const int upTo = juce::jmin (all.getNumSamples(), order.size() > 3 ? 4 * len : all.getNumSamples());
            float worst = 0.0f;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < upTo; ++i) worst = juce::jmax (worst, std::abs (all.getSample (c, i) - sum.getSample (c, i)));
            return worst;
        };
        auto check = [&] (const juce::String& what, const Project& p, const juce::StringArray& order)
        {
            float rings = 0;
            const float off = compare (p, order, rings);
            CHECK (rings > 0.003f && off < 2.0e-4f, "ringing on: " + what + " (" + juce::String (rings, 4) + " of echoes, off by " + juce::String (off, 6) + ")");
        };
        const PluginSlotState plugA { "<PLUGIN/>", "Echo", {}, false, "ringA" }, plugB { "<PLUGIN/>", "Echo", {}, false, "ringB" };
        {
            auto p = song ({});
            echoes (p.riffs[0].mix[0].fx, 210);
            check ("a layer's FX, into a riff without any", p, { "A", "B" });
            echoes (p.riffs[1].mix[0].fx, 330);
            p.riffs[1].mix[0].volume = 0.4f; p.riffs[0].mix[0].pan = -0.5f;
            check ("into a riff with other FX and another fader on the same layer", p, { "A", "B" });
            check ("and back again while it still rings", p, { "A", "B", "A" });
            check ("the same riff twice, then another", p, { "A", "A", "B" });
        }
        {
            auto p = song ({});
            p.riffs[0].mix[0].plugins = { plugA };
            check ("a layer's plugin", p, { "A", "B" });
            check ("which isn't left with echoes for when its riff returns", p, { "A", "B", "A" });
            p.riffs[1].mix[0].plugins = { plugB }; p.riffs[1].gain = 0.5f; p.riffs[0].gain = 0.8f;
            check ("each riff its own plugin, and its own RIFF GAIN", p, { "A", "B", "A" });
        }
        {
            auto p = song ({});
            echoes (p.riffs[0].fx, 270);
            check ("RIFF FX", p, { "A", "B" });
            p.riffs[1].fx = p.riffs[0].fx;
            check ("the same RIFF FX in both riffs", p, { "A", "B", "A" });
            p.riffs[0].fxPlugins = { plugA }; echoes (p.riffs[0].mix[0].fx, 150);
            check ("a layer's FX, through RIFF FX and its plugin", p, { "A", "B" });
        }
        {   // three riffs ringing over each other: there are enough processors, and all of them come home
            auto p = song ({});
            for (auto& r : p.riffs) { echoes (r.mix[0].fx, 190); echoes (r.fx, 240); }
            check ("riff after riff", p, { "A", "B", "C" });
            const auto b = render (p, { "A", "B", "C", "D", "A", "B", "C", "D", "A", "C", "B", "D" });
            float least = 1.0f;
            for (int k = 1; k <= 12; ++k) least = juce::jmin (least, b.getRMSLevel (0, k * len + 4800, 9600));
            CHECK (least > 0.003f, "ringing on: every change in a long song (" + juce::String (least, 4) + ")");
        }
        {   // echoes that never end: a minute under the song, up to 20 seconds past its last bar, and hiss goes sooner
            auto p = song ({});
            p.riffs[0].mix[0].plugins = { plugA };
            auto play = [&] (float feedback, float level, int repeats)
            {
                LayerPluginMap map; auto plug = std::make_shared<TestEchoPlugin>(); plug->feedback = feedback; map["ringA"] = plug;
                auto q = p; q.riffs[0].mix[0].volume *= level;
                q.song = { { "A", 1 }, { "B", repeats } };
                juce::AudioBuffer<float> b; RenderTail t; t.untilQuiet = true; t.ringOutInFull();
                renderOffline (q, q.songSegments(), 0, sr, b, nullptr, {}, &map, &t);
                return b;
            };
            auto at = [&] (const juce::AudioBuffer<float>& b, double seconds)
            {   // (this long after riff A ended)
                const int from = len + (int) (seconds * sr);
                return from + 24000 <= b.getNumSamples() ? b.getMagnitude (0, from, 24000) : 0.0f;
            };
            const double bLen = len / sr;
            const auto b = play (1.0f, 1.0f, (int) std::ceil (64.0 / bLen));
            CHECK (at (b, 1) > 0.05f && at (b, 50) > 0.9f * at (b, 1) && at (b, 60.05) == 0.0f,
                   "ringing on: a minute at the most while the song plays (" + juce::String (at (b, 1), 3) + ", " + juce::String (at (b, 50), 3) + ", then " + juce::String (at (b, 60.05), 5) + ")");
            const int reps = (int) std::ceil (24.0 / bLen); const double end = reps * bLen;   // (Cafe Noir: its last riff is 24 s)
            const auto c = play (1.0f, 1.0f, reps);
            CHECK (at (c, end - 1) > 0.9f * at (c, 1) && at (c, end + 14) > 0.9f * at (c, 1) && (c.getNumSamples() / sr) <= bLen + end + SongRenderer::maxRing + 0.05
                     && c.getMagnitude (0, c.getNumSamples() - 480, 480) < 0.02f * at (c, 1),
                   "ringing on: an echo near feedback carries on through a last riff of 24 s, and past the last bar (" + juce::String (at (c, 1), 3) + ", " + juce::String (at (c, end - 1), 3)
                     + ", " + juce::String (at (c, end + 14), 3) + ")");
            const auto h = play (1.0f, 0.0005f / juce::jmax (0.001f, at (b, 1)), (int) std::ceil (30.0 / bLen));
            CHECK (at (h, 15) > 1.0e-4f && at (h, 25) == 0.0f, "ringing on: faint hiss goes after 20 seconds (" + juce::String (at (h, 15), 5) + ", then " + juce::String (at (h, 25), 5) + ")");
        }
        {   // a long echo through short riffs; and a riff that has to make room fades out, without a click
            auto p = song ({});
            p.riffs[0].mix[0].plugins = { plugA };
            check ("a layer's plugin, through three short riffs", p, { "A", "B", "C", "D" });
            auto take = std::make_shared<juce::AudioBuffer<float>> (2, len);   // (a slow, steady wave: any step in it stands out)
            for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) take->setSample (c, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 100.0 * i / sr));
            p.takes[p.riffs[0].takes[0]] = Take { take, sr, {} };
            auto faint = std::make_shared<juce::AudioBuffer<float>> (*take);   // (the others ring too, 60 dB lower)
            faint->applyGain (0.001f);
            p.takes["faint"] = Take { faint, sr, {} };
            p.riffs.push_back (p.riffs[3]); p.riffs[4].id = "E";
            LayerPluginMap map;
            for (int k = 0; k < 5; ++k)
            {
                auto plug = std::make_shared<TestEchoPlugin>(); plug->feedback = 0.98f;
                const auto uid = "ring" + p.riffs[(size_t) k].id;
                p.riffs[(size_t) k].mix[0].plugins = { { "<PLUGIN/>", "Echo", {}, false, uid } };
                if (k > 0) p.riffs[(size_t) k].takes[0] = "faint";
                map[uid] = plug;
            }
            p.song = { { "A", 1 }, { "B", 1 }, { "C", 1 }, { "D", 1 }, { "E", 1 } };
            juce::AudioBuffer<float> b;
            renderOffline (p, p.songSegments(), 0, sr, b, nullptr, {}, &map);
            const float third = b.getMagnitude (0, 4 * len - 4800, 4800), after = b.getMagnitude (0, 4 * len + 24000, 24000);
            float step = 0.0f;
            for (int i = 4 * len - 2400; i < 4 * len + 24000; ++i) step = juce::jmax (step, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
            CHECK (third > 0.05f && after < third * 0.02f && step < third * 0.03f,
                   "ringing on: the oldest of four riffs fades out (" + juce::String (third, 3) + ", then " + juce::String (after, 5) + ", steps " + juce::String (step, 4) + ")");
        }
        {   // the armed layer's plugin, while you're monitoring through it: another riff or layer picked while it rings
            auto p = song ({});
            p.riffs[0].mix[0].plugins = { plugA };
            LayerPluginMap map; map["ringA"] = std::make_shared<TestEchoPlugin>();
            p.song = { { "A", 1 }, { "B", 1 } };
            const auto s = buildSnapshot (p, sr, p.songSegments(), -1, nullptr, {}, false, {}, &map, 512);
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers, s->ringFx); ren.clickGain = 0.0f;
            s->live.store (Snapshot::liveOf (0, 0));
            Transport t; t.mode = PlayMode::song;
            const std::vector<float> quiet (512, 0.0f);
            juce::AudioBuffer<float> out (2, 512);
            float rang = 0.0f;
            for (int at = 0; at < len + 24000; at += 512)
            {
                if (at > len + 4800) s->live.store (Snapshot::liveOf (1, 0));
                out.clear();
                ren.liveL = ren.liveR = quiet.data();
                ren.render (*s, t, out.getWritePointer (0), out.getWritePointer (1), 512);
                if (at > len && at < len + 4000) rang = juce::jmax (rang, ren.ringing() ? 1.0f : 0.0f);
            }
            const int before = std::dynamic_pointer_cast<TestEchoPlugin> (map["ringA"])->at;
            out.clear();
            ren.render (*s, t, out.getWritePointer (0), out.getWritePointer (1), 512);
            CHECK (rang > 0.0f && std::dynamic_pointer_cast<TestEchoPlugin> (map["ringA"])->at == (before + 512) % 4800,
                   "ringing on: the armed layer's plugin rings on when another riff is picked meanwhile");
        }
        {   // plugins are told the song's tempo and place: running on from riff to riff, and their own riff's while it rings
            auto p = song ({});
            p.riffs[1].bpm = 90; p.riffs[1].beatsPerBar = 3;
            p.riffs[1].mix[0].plugins = { { "<PLUGIN/>", "Clock", {}, false, "clockB" } };
            p.riffs[0].mix[0].plugins = { { "<PLUGIN/>", "Clock", {}, false, "clockA" } };
            struct Clock : TestEchoPlugin
            {
                struct At { double bpm, quarter, bar; int beats, n; bool playing; };
                void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
                {
                    if (auto* h = getPlayHead()) if (auto i = h->getPosition())
                        told.push_back ({ i->getBpm().orFallback (0), i->getPpqPosition().orFallback (-1), i->getPpqPositionOfLastBarStart().orFallback (-1),
                                          i->getTimeSignature().orFallback (juce::AudioPlayHead::TimeSignature {}).numerator, b.getNumSamples(), i->getIsPlaying() });
                    ++calls;
                    TestEchoPlugin::processBlock (b, m);
                }
                std::vector<At> told; int calls = 0;
            };
            LayerPluginMap map; auto ca = std::make_shared<Clock>(), cb = std::make_shared<Clock>();
            map["clockA"] = ca; map["clockB"] = cb;
            p.song = { { "A", 1 }, { "B", 2 } };
            juce::AudioBuffer<float> b;
            renderOffline (p, p.songSegments(), -1, sr, b, nullptr, {}, &map);
            const double aLen = p.riffs[0].bars * p.riffs[0].beatsPerBar, bLen = p.riffs[1].bars * 3.0;
            auto steady = [&] (const Clock& c, double bpm, int beats, double from)
            {   // every block, no gap or jump, and bar lines where they are
                bool ok = c.told.size() > 20 && (int) c.told.size() == c.calls && std::abs (c.told[0].quarter - from) < 0.001;
                double due = from;
                for (auto& x : c.told)
                {
                    const double bars = (x.bar - from) / beats;
                    ok = ok && x.playing && x.bpm == bpm && x.beats == beats && std::abs (x.quarter - due) < 0.001 && std::abs (bars - std::round (bars)) < 0.001
                            && x.quarter - x.bar > -0.001 && x.quarter - x.bar < beats + 0.001;
                    due += x.n * bpm / (60.0 * sr);
                }
                return ok;
            };
            CHECK (steady (*ca, p.riffs[0].bpm, p.riffs[0].beatsPerBar, 0.0) && ca->told.back().quarter > aLen + 0.5,
                   "layer plugins: told the riff's tempo, and it's still theirs while they ring on (" + juce::String (ca->told.empty() ? 0.0 : ca->told.back().quarter, 2) + " quarters)");
            CHECK (steady (*cb, 90.0, 3, aLen) && cb->told.back().quarter > aLen + bLen * 1.5,
                   "layer plugins: the next riff's tempo and metre, without a jump when it repeats");
            CHECK (ca->getPlayHead() == nullptr && cb->getPlayHead() == nullptr, "layer plugins: nothing left pointing at the render's clock");
            // stopped, with the guitar through the layer: the riff's tempo, not playing
            const auto s = buildSnapshot (p, sr, p.songSegments(), -1, nullptr, {}, false, {}, &map, 512);
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers, s->ringFx);
            s->live.store (Snapshot::liveOf (1, 0)); cb->told.clear();
            const std::vector<float> quiet (512, 0.0f); std::vector<float> l (512), r (512);
            ren.liveL = ren.liveR = quiet.data();
            ren.renderLive (*s, l.data(), r.data(), 512);
            CHECK (cb->told.size() == 1 && cb->told[0].bpm == 90.0 && ! cb->told[0].playing, "layer plugins: stopped, they still know the riff's tempo");
        }
        {   // MIX DOWN's Ending: rung out in full, past the usual 2 seconds and gaps between echoes
            auto p = song ({});
            p.riffs[0].mix[0].fx.delay.on = true; p.riffs[0].mix[0].fx.delay.time = 900; p.riffs[0].mix[0].fx.delay.feedback = 70; p.riffs[0].mix[0].fx.delay.mix = 50;
            p.song = { { "A", 1 } };
            auto length = [&] (bool full) { juce::AudioBuffer<float> b; RenderTail t; t.untilQuiet = true; if (full) t.ringOutInFull(); renderOffline (p, p.songSegments(), -1, sr, b, nullptr, {}, nullptr, &t); return (b.getNumSamples() - len) / sr; };
            const double usual = length (false), full = length (true);
            CHECK (usual <= 2.01 && full > 5.0 && full <= SongRenderer::maxRing + 0.05, "mixdown: rung out in full, a long echo dies away (" + juce::String (usual, 1) + " s, " + juce::String (full, 1) + " s)");
        }
        {   // the drummer's last crash and the bassist's last note, when the next riff has neither
            auto p = song ({});
            auto& r = p.riffs[0];
            r.takes[0].clear();
            r.drums = defaultDrums (4); r.drums.crashOnStart = false; r.drumVolume = 0.8f;
            for (auto& l : r.drums.pattern) std::fill (l.begin(), l.end(), (uint8_t) 0);
            r.drums.pattern[(size_t) Lane::crash][15] = Step::accent;
            echoes (r.drumFx, 250);
            p.riffs[1].takes[0].clear();
            auto level = [&] (Project q)
            {
                q.song = { { "A", 1 }, { "B", 1 } };
                juce::AudioBuffer<float> b;
                renderOffline (q, q.songSegments(), -1, sr, b);
                return b.getRMSLevel (0, len + 2400, 24000);
            };
            const float off = level (p);
            p.riffs[1].drumVolume = 0.0f; p.riffs[1].drums = r.drums;
            const float down = level (p);
            p.riffs[1].drumVolume = r.drumVolume; for (auto& l : p.riffs[1].drums.pattern) std::fill (l.begin(), l.end(), (uint8_t) 0);
            p.riffs[1].drumFx = r.drumFx;
            const float same = level (p);
            CHECK (off > 0.005f && std::abs (off / down - 1.0f) < 0.1f && std::abs (off / same - 1.0f) < 0.25f,
                   "ringing on: the drummer's last crash, into a riff without drums, with their fader down, or with drums (" + juce::String (off, 4) + ", " + juce::String (down, 4) + ", " + juce::String (same, 4) + ")");
        }
        {   // live: the song is over at its last bar, and what still sounds dies away
            auto p = song ({});
            echoes (p.riffs[0].mix[0].fx, 210);
            p.song = { { "A", 1 } };
            AudioEngine eng;
            eng.setProject (&p);
            FakeDevice dev;
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            juce::AudioBuffer<float> in (2, 256), out (2, 256);
            in.clear();
            auto run = [&] (double seconds, float& level)
            {
                level = 0;
                for (int k = 0; k < (int) (seconds * sr / 256); ++k)
                {
                    eng.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                    level = juce::jmax (level, out.getMagnitude (0, 0, 256));
                }
            };
            float during = 0, after = 0, later = 0, stopped = 0;
            eng.play (PlayMode::song, "A");
            run (2.05, during);
            const bool over = ! eng.isPlaying();
            run (0.8, after); run (8.0, later); run (0.5, later);
            CHECK (over && during > 0.05f && after > 0.01f && later < 1.0e-4f, "ringing on: at the end of the song too, and then silence (" + juce::String (after, 3) + ", " + juce::String (later, 5) + ")");
            eng.play (PlayMode::song, "A");
            run (2.05, during);
            eng.stop();
            run (0.5, stopped);
            CHECK (stopped == 0.0f, "ringing on: STOP stops it");
        }
    }

    // ---- 2.4.6: hearing yourself through the armed layer's own FX and plugins
    {
        const double sr = 48000;
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        r.bars = 1; r.drums.enabled = false; r.bass.enabled = false;
        const int len = (int) std::llround (p.riffSeconds (r) * sr), total = 512 * 40, start = len - 5000;   // (the riff comes round after 5000 samples)
        juce::Random rnd (11);
        juce::AudioBuffer<float> guitar (2, total);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < total; ++k) guitar.setSample (c, k, rnd.nextFloat() * 0.4f - 0.2f);
        auto take = std::make_shared<juce::AudioBuffer<float>> (2, len), both = std::make_shared<juce::AudioBuffer<float>> (2, len);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) take->setSample (c, k, rnd.nextFloat() * 0.4f - 0.2f);
        both->makeCopyOf (*take);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < total; ++k) both->addSample (c, (start + k) % len, guitar.getSample (c, k));
        p.takes["alone"] = Take { take, sr, {} };
        p.takes["both"] = Take { both, sr, {} };
        for (auto& t : r.takes) t = {};
        r.mix[0].volume = 0.7f; r.mix[0].pan = 0.25f;
        r.mix[0].plugins = { { "<PLUGIN/>", "Test", {}, false, "live" } };
        std::shared_ptr<TestLanePlugin> plug;
        enum class How { stopped, playing, recording };
        auto play = [&] (const char* id, bool playGuitar, How how, bool off)
        {
            r.takes[0] = id;
            r.mix[0].plugins[0].bypassed = off;
            plug = std::make_shared<TestLanePlugin> (0.6f, 0);
            LayerPluginMap map; map["live"] = plug;
            const auto s = buildSnapshot (p, sr, p.songSegments(), -1, nullptr, {}, false, {}, &map, 512);
            s->live.store (Snapshot::liveOf (0, 0));
            s->riffs[0].fades[0] = {};   // (2.4.6's declick at the riff's edges is the take's alone: the live guitar isn't faded)
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers); ren.clickGain = 0.0f;
            Transport t; t.mode = PlayMode::loop; t.loopRiff = 0;
            if (how == How::playing) t.startAt = start;
            if (how == How::recording) t.preroll = t.prerollTotal = 700;   // (a count-in that ends inside a block)
            juce::AudioBuffer<float> out (2, total);
            out.clear();
            for (int b = 0; b < 40; ++b)
            {
                if (playGuitar) { ren.liveL = guitar.getReadPointer (0, b * 512); ren.liveR = guitar.getReadPointer (1, b * 512); }
                auto* L = out.getWritePointer (0, b * 512); auto* R = out.getWritePointer (1, b * 512);
                if (how == How::stopped) ren.renderLive (*s, L, R, 512);
                else ren.render (*s, t, L, R, 512, how == How::recording ? 0 : -1);
            }
            if (SongRenderer::hasLiveChain (*s) == off) out.clear();
            return out;
        };
        auto apart = [&] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
        {
            float d = 0;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < total; ++k) d = juce::jmax (d, std::abs (a.getSample (c, k) - b.getSample (c, k)));
            return d;
        };
        juce::AudioBuffer<float> want (2, total);
        for (int c = 0; c < 2; ++c)
        {
            float last = 0;
            for (int k = 0; k < total; ++k) { last = last * 0.5f + guitar.getSample (c, k) * 0.6f; want.setSample (c, k, last * 0.7f * (c == 0 ? 0.75f : 1.0f)); }
        }
        const auto stopped = play ("alone", true, How::stopped, false);
        CHECK (apart (stopped, want) < 1e-5f && plug->blocks == 40, "live guitar: stopped, it's heard through the armed layer's plugin, volume and pan");
        const auto recording = play ("alone", true, How::recording, false);
        CHECK (apart (recording, want) < 1e-5f, "live guitar: the same through the count-in and while recording (" + juce::String (apart (recording, want), 6) + ")");
        const auto along = play ("alone", true, How::playing, false);
        const int blocks = plug->blocks;
        const auto together = play ("both", false, How::playing, false);
        CHECK (apart (along, together) < 1e-5f && along.getMagnitude (0, total) > 0.05f && blocks == 41,
               "live guitar: playing along with the layer's own take, both go through its plugin once, the riff's end too (" + juce::String (blocks) + " blocks, apart " + juce::String (apart (along, together), 6) + ", mag " + juce::String (along.getMagnitude (0, total), 3) + ")");
        play ("alone", true, How::stopped, true);
        CHECK (plug->blocks == 0, "live guitar: a plugin that's switched off isn't in the way");
    }

    // ---- 2.4.6: ...in the engine: heard with the layer's FX, recorded without them
    {
        struct Result { juce::AudioBuffer<float> heard { 2, 256 * 40 }; std::shared_ptr<const juce::AudioBuffer<float>> take; };
        auto run = [] (int layer)
        {
            Result res;
            AudioEngine eng;
            FakeDevice dev;
            Project proj = Project::createDemo();
            proj.countInBars = 0; proj.metronome = false;
            auto& r = proj.riffs[0];
            r.bars = 1; r.drums.enabled = false; r.bass.enabled = false;
            for (auto& t : r.takes) t = {};
            r.mix[0].fx.drive.on = true; r.mix[0].volume = 0.5f;
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            eng.setInputEnabled (true); eng.setMonitor (true);
            eng.setMonitorLayer (r.id, layer);
            bool done = false;
            eng.onTakeRecorded = [&] (auto&&...) { done = true; };
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            juce::int64 at = 0;
            auto block = [&]
            {
                for (int i = 0; i < 256; ++i, ++at) for (int c = 0; c < 2; ++c) inBuf.setSample (c, i, 0.2f * (float) std::sin ((double) at * 0.03));
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            };
            for (int b = 0; b < 40; ++b) { block(); for (int c = 0; c < 2; ++c) res.heard.copyFrom (c, b * 256, outBuf, c, 0, 256); }
            juce::String err;
            if (! eng.record (0, r.id, err)) return res;
            for (int b = 0; b < 4000 && eng.isRecording(); ++b) block();
            for (int i = 0; i < 50 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            if (done) res.take = proj.takes[r.takes[0]].audio;
            eng.onTakeRecorded = nullptr;
            return res;
        };
        const auto plain = run (-1), through = run (0);
        float heard = 0, taken = 0;
        for (int k = 0; k < 256 * 40; ++k) heard = juce::jmax (heard, std::abs (plain.heard.getSample (0, k) - through.heard.getSample (0, k)));
        const bool both = plain.take != nullptr && through.take != nullptr && plain.take->getNumSamples() == through.take->getNumSamples();
        if (both) for (int k = 0; k < plain.take->getNumSamples(); ++k) taken = juce::jmax (taken, std::abs (plain.take->getSample (0, k) - through.take->getSample (0, k)));
        CHECK (heard > 0.01f && through.heard.getMagnitude (0, 256 * 40) > 0.001f, "live guitar: the engine plays it through the armed layer's FX (" + juce::String (heard, 3) + " apart from without)");
        CHECK (both && plain.take->getMagnitude (0, plain.take->getNumSamples()) > 0.001f && taken < 1e-6f,
               "live guitar: the take is recorded without the layer's FX (" + juce::String (taken, 7) + " apart)");
    }

    // ---- 2.4.6: several layers record at once, each from an input of its own and through an AMP RACK of its own
    {
        struct Result
        {
            std::shared_ptr<const juce::AudioBuffer<float>> first, firstDry, second, secondDry;
            std::vector<int> also;
            juce::AudioBuffer<float> heard { 1, 256 * 40 }, heardRecording { 1, 256 * 40 };
            bool recorded = false;
        };
        // Input 1 and input 2 play different notes. mainInput: where the armed layer (the first) records from;
        // alsoInput (-1: none): where the second layer records from, at the same time; fxOnSecond: the second layer
        // has FX of its own on
        auto run = [] (int mainInput, int alsoInput, bool loop = false, bool fxOnSecond = false)
        {
            Result res;
            AudioEngine eng;
            FakeDevice dev;
            Project proj = Project::createDemo();
            proj.countInBars = 0; proj.metronome = false;
            auto& r = proj.riffs[0];
            r.bars = 1; r.drums.enabled = false; r.bass.enabled = false;
            while (r.numLayers() < 3) Project::addLayer (r);
            for (auto& t : r.takes) t = {};
            if (fxOnSecond) { r.mix[1].fx.drive.on = true; r.mix[1].volume = 0.5f; }
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            eng.setInputEnabled (true); eng.setMonitor (true);
            eng.setInputChannel (mainInput);
            if (alsoInput >= 0) eng.setAlsoInputs ({ { 1, alsoInput } });
            eng.setMonitorLayer (r.id, 0);   // (as the app has it: the armed layer, in the riff that's shown)
            bool done = false;
            eng.onTakeRecorded = [&] (auto&&...) { done = true; };
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            juce::int64 at = 0;
            auto block = [&]
            {
                for (int i = 0; i < 256; ++i, ++at)
                {
                    inBuf.setSample (0, i, 0.2f * (float) std::sin ((double) at * 0.03));
                    inBuf.setSample (1, i, 0.15f * (float) std::sin ((double) at * 0.047));
                }
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            };
            for (int b = 0; b < 40; ++b) { block(); res.heard.copyFrom (0, b * 256, outBuf, 0, 0, 256); }
            juce::String err;
            if (! eng.record (0, r.id, err, loop)) return res;
            if (loop)
            {   // (TAKES: LOOP is for one layer: two passes, then stop)
                eng.onLoopTake = [&] (juce::String, int track, int pass, juce::String id) { if (pass == 0) r.takes[(size_t) track] = id; };
                for (int b = 0; b < 2 * (int) (proj.riffSeconds (r) * 48000.0 / 256.0) + 40; ++b) block();
                eng.tickForTesting();
                eng.stop();
            }
            else
            {
                for (int b = 0; b < 4000 && eng.isRecording(); ++b) { block(); if (b < 40) res.heardRecording.copyFrom (0, b * 256, outBuf, 0, 0, 256); }
                for (int i = 0; i < 50 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            }
            res.recorded = done;
            auto take = [&] (int layer) { return r.takes[(size_t) layer].isNotEmpty() ? proj.takes[r.takes[(size_t) layer]] : Take(); };
            res.first = take (0).audio; res.firstDry = take (0).dry;
            res.second = take (1).audio; res.secondDry = take (1).dry;
            res.also = eng.alsoRecorded();
            eng.onTakeRecorded = nullptr; eng.onLoopTake = nullptr;
            return res;
        };
        auto apart = [] (const std::shared_ptr<const juce::AudioBuffer<float>>& a, const std::shared_ptr<const juce::AudioBuffer<float>>& b)
        {
            if (a == nullptr || b == nullptr || a->getNumSamples() != b->getNumSamples() || a->getNumChannels() != b->getNumChannels()) return 99.0f;
            float d = 0;
            for (int c = 0; c < a->getNumChannels(); ++c)
                for (int k = 0; k < a->getNumSamples(); ++k) d = juce::jmax (d, std::abs (a->getSample (c, k) - b->getSample (c, k)));
            return d;
        };
        const auto one = run (0, -1), two = run (1, -1), both = run (0, 1);
        CHECK (one.recorded && one.second == nullptr && one.also.empty(), "several layers: with one armed, only that layer gets a take");
        CHECK (both.recorded && both.also == std::vector<int> { 1 } && both.second != nullptr && both.second->getMagnitude (0, both.second->getNumSamples()) > 0.001f,
               "several layers: the second layer gets a take of its own in the same pass");
        CHECK (apart (both.first, one.first) < 1e-6f && apart (both.firstDry, one.firstDry) < 1e-6f,
               "several layers: the armed layer's take is what it is alone (" + juce::String (apart (both.first, one.first), 7) + " apart)");
        CHECK (apart (both.second, two.first) < 1e-4f && apart (both.secondDry, two.firstDry) < 1e-6f,
               "several layers: the second layer's take is its own input through a rack of its own, in time: the same as that input recorded alone ("
               + juce::String (apart (both.second, two.first), 7) + " apart, dry " + juce::String (apart (both.secondDry, two.firstDry), 7) + ")");
        CHECK (apart (both.second, one.first) > 0.01f, "several layers: ...and not the first input");
        float heardApart = 0;
        for (int k = 0; k < 256 * 40; ++k) heardApart = juce::jmax (heardApart, std::abs (both.heard.getSample (0, k) - one.heard.getSample (0, k)));
        CHECK (heardApart > 0.01f, "several layers: you hear the second input too (" + juce::String (heardApart, 3) + " apart from without it)");
        const auto looped = run (0, 1, true);
        CHECK (looped.first != nullptr && looped.second == nullptr && looped.also.empty(), "several layers: TAKES: LOOP records the armed layer only");
        // ...and each is heard through the FX and plugins of its own layer, like the first; the takes are without them
        const auto bothFx = run (0, 1, false, true), oneFx = run (0, -1, false, true);
        auto heardApartOf = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
        {
            float d = 0;
            for (int k = 0; k < 256 * 40; ++k) d = juce::jmax (d, std::abs (a.getSample (0, k) - b.getSample (0, k)));
            return d;
        };
        CHECK (heardApartOf (bothFx.heard, both.heard) > 0.01f,
               "several layers: you hear the second input through its own layer's FX (" + juce::String (heardApartOf (bothFx.heard, both.heard), 3) + " apart from without them)");
        CHECK (heardApartOf (bothFx.heardRecording, both.heardRecording) > 0.01f,
               "several layers: ...while it records too (" + juce::String (heardApartOf (bothFx.heardRecording, both.heardRecording), 3) + " apart)");
        CHECK (bothFx.recorded && apart (bothFx.second, both.second) < 1e-6f && apart (bothFx.first, both.first) < 1e-6f,
               "several layers: the takes are recorded without the layers' FX (" + juce::String (apart (bothFx.second, both.second), 7) + " apart)");
        CHECK (heardApartOf (oneFx.heard, one.heard) < 1e-6f && heardApartOf (oneFx.heardRecording, one.heardRecording) < 1e-6f,
               "several layers: a layer's FX change nothing while no input goes through it (" + juce::String (heardApartOf (oneFx.heard, one.heard), 7) + " apart)");
    }

    // ---- 2.4.6: which layers are armed together, and the input each records from (AppState)
    {
        AudioEngine eng;
        FakeDevice dev;
        juce::ApplicationProperties props;
        AppState st (eng, props);
        juce::StringArray said;
        st.toast = [&] (const juce::String& m, const juce::String&, std::function<void()>) { said.add (m); };
        st.project = Project::createDemo();
        st.project.countInBars = 0; st.project.metronome = false;
        for (auto& r : st.project.riffs) while (r.numLayers() < 4) Project::addLayer (r);
        st.selRiff = st.project.riffs[0].id;
        {
            auto& r = st.riff();
            r.bars = 1; r.drums.enabled = false; r.bass.enabled = false;
            for (auto& t : r.takes) t = {};
        }
        eng.setProject (&st.project);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        juce::StringArray inputs { "In 1", "In 2", "In 3", "In 4" };
        eng.inputNamesForTesting = [&] { return inputs; };
        eng.setInputEnabled (true); eng.setInputChannel (0);
        using Layers = std::vector<int>;
        auto click = [&] (int layer) { st.armClicked (layer); st.tidyAlso(); };
        auto fresh = [&] { for (auto& x : st.project.riffs) for (auto& m : x.mix) m.input = LayerMix::defaultInput; st.alsoArmed.clear(); st.armed = 0; st.tidyAlso(); said.clear(); };
        fresh();
        click (1);
        CHECK (st.armed == 1 && st.alsoArmed.empty() && said.isEmpty(), "arming: layers without an input of their own share INPUT's, so REC moves the arming, as ever");
        fresh();
        st.setLayerInput (1, 1, false); st.tidyAlso();
        CHECK (st.armed == 0 && st.alsoArmed == Layers { 1 } && st.inputOf (0) == 0 && st.inputOf (1) == 1, "arming: a layer with an input of its own records along");
        click (1);
        const bool out = st.armed == 0 && st.alsoArmed.empty();
        click (1);
        CHECK (out && st.alsoArmed == Layers { 1 }, "arming: its REC key takes it out and in again, and it keeps its input");
        st.setLayerInput (2, 2, false); st.tidyAlso();
        st.setLayerInput (3, 3, false); st.tidyAlso();
        CHECK (st.armed == 0 && st.alsoArmed == Layers ({ 1, 2 }) && said.size() == 1, "arming: three at most, and it says so");
        said.clear();
        st.setLayerInput (3, 1, false); st.tidyAlso();
        CHECK (st.armed == 3 && st.alsoArmed.empty() && said.size() == 1, "arming: choosing an input that's taken moves the arming, and says why");
        fresh();
        st.setLayerInput (1, 1, false); st.tidyAlso();
        eng.setInputChannel (-1);
        CHECK (! st.tidyAlso() && st.alsoArmed.empty() && said.size() == 1, "arming: INPUT set to the mix of the first two takes the second layer's input: it isn't armed any more, and it says so");
        eng.setInputChannel (0);
        fresh();
        inputs = { "In 1" };
        click (1);
        CHECK (st.armed == 1 && st.alsoArmed.empty(), "arming: with one input on, a second layer is never armed as well");
        inputs = { "In 1", "In 2", "In 3", "In 4" };
        fresh();
        st.setLayerInput (1, 1, false); st.tidyAlso();
        st.arm (2);
        CHECK (st.armed == 2 && st.alsoArmed.empty(), "arming: when the armed layer moves (1-9, the ARM list, the foot switch), the others aren't armed any more");
        fresh();
        st.setLayerInput (1, 1, false); st.tidyAlso();
        st.addLayer(); st.tidyAlso();
        const int added = st.riff().numLayers() - 1;
        CHECK (st.armed == added && added >= 4 && st.alsoArmed.empty() && st.ownInput (added) == LayerMix::defaultInput,
               "arming: ADD LAYER arms only the new layer, and that has the default input (layer " + juce::String (st.armed) + " of " + juce::String (added) + ", own input " + juce::String (st.ownInput (added)) + ")");
        fresh();
        st.setLayerInput (0, 2, false); st.setLayerInput (1, 1, false); st.tidyAlso();
        st.deleteLayer (0, false); st.tidyAlso();
        CHECK (st.armed == 0 && st.alsoArmed.empty() && st.inputOf (0) == 1, "arming: the layer that takes a deleted one's place keeps its own input");
        st.deleteLayer (0, false); st.tidyAlso();
        CHECK (st.armed == 0 && st.ownInput (0) == LayerMix::defaultInput && st.inputOf (0) == 0, "arming: ...or has the default one if none was chosen for it");
        fresh();
        {   // the other riffs' layers
            auto& other = st.project.riffs[1];
            other.names[1] = "Same"; st.riff().names[1] = "Same"; other.names[0] = "First"; other.names[2] = "Third";
            st.setLayerInput (1, 1, true); st.tidyAlso();
            const bool everywhere = other.mix[1].input == 1 && other.mix[0].input == LayerMix::defaultInput;
            const auto back = st.selRiff;
            st.selRiff = other.id; st.tidyAlso();
            CHECK (everywhere && st.armed == 0 && st.alsoArmed == Layers { 1 }, "arming: the input goes to the layers with this name in every riff, and they stay armed together there");
            other.mix[1].input = LayerMix::defaultInput; said.clear();
            CHECK (st.tidyAlso() == false && st.alsoArmed.empty(), "arming: ...but not when they'd share an input");
            st.selRiff = back; st.tidyAlso();
        }
        {   // saved with the song
            st.riff().mix[1].input = LayerMix::mixInput; st.riff().mix[2].input = 3;
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_layer_inputs.riffforge");
            juce::String err;
            Project loaded;
            const bool ok = saveProjectFile (st.project, f, err) && loadProjectFile (loaded, f, err);
            CHECK (ok && loaded.riffs[0].mix[0].input == LayerMix::defaultInput && loaded.riffs[0].mix[1].input == LayerMix::mixInput && loaded.riffs[0].mix[2].input == 3,
                   "arming: a layer's input is saved with the song " + err);
            f.deleteFile();
        }
        // while it records: nothing changes what the take is recorded from
        fresh();
        auto record = [&] (bool meddle, bool along)
        {
            fresh();
            st.riff().mix[1].input = 1; st.alsoArmed = { 1 }; st.tidyAlso();
            for (auto& t : st.riff().takes) t = {};
            eng.projectChanged();
            bool done = false;
            eng.onTakeRecorded = [&] (auto&&...) { done = true; };
            juce::AudioBuffer<float> inBuf (4, 256), outBuf (2, 256);
            juce::int64 at = 0;
            auto block = [&]
            {
                for (int i = 0; i < 256; ++i, ++at) for (int c = 0; c < 4; ++c) inBuf.setSample (c, i, 0.15f * (float) std::sin ((double) at * (0.03 + 0.017 * c)));
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 4, outBuf.getArrayOfWritePointers(), 2, 256, {});
            };
            juce::String err;
            eng.record (st.armed, st.selRiff, err, false, false, -1, -1, 0, -1, along);
            for (int b = 0; b < 4000 && eng.isRecording(); ++b)
            {
                block();
                if (meddle && b == 20) { click (0); st.setLayerInput (0, 2, false); st.tidyAlso(); st.arm (1); st.tidyAlso(); }
                if (b > 20 && ! eng.isPlaying()) break;
            }
            for (int i = 0; i < 50 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            eng.onTakeRecorded = nullptr;
            auto take = [&] (int layer) { const auto id = st.riff().takes[(size_t) layer]; return id.isNotEmpty() ? st.project.takes[id].dry : nullptr; };
            return std::make_pair (take (0), take (1));
        };
        auto same = [] (const auto& a, const auto& b)
        {
            if (a == nullptr || b == nullptr || a->getNumSamples() != b->getNumSamples()) return false;
            for (int k = 0; k < a->getNumSamples(); ++k) if (std::abs (a->getSample (0, k) - b->getSample (0, k)) > 1e-6f) return false;
            return a->getMagnitude (0, a->getNumSamples()) > 0.001f;
        };
        const auto left = record (false, true);
        const auto meddled = record (true, true);
        CHECK (same (left.first, meddled.first) && same (left.second, meddled.second) && ! same (left.first, left.second),
               "arming: clicks on REC, another input or another armed layer don't change a take that's being recorded");
        CHECK (said.size() >= 2 && st.ownInput (0) == LayerMix::defaultInput, "arming: ...and it says why");
        const auto alone = record (false, false);
        CHECK (same (alone.first, left.first) && alone.second == nullptr, "arming: with a punch range, only the armed layer records");
    }

    // ---- 2.4.6: Riff Editor LOOP: a riff loop plays just [loopFrom, loopTo) round and round
    {
        const double sr = 48000;
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        const int len = (int) std::llround (p.riffSeconds (r) * sr);
        auto audio = std::make_shared<juce::AudioBuffer<float>> (2, len);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) audio->setSample (c, k, 0.05f + 0.3f * (float) k / (float) len);   // (a ramp: where it is shows in the level)
        p.takes["ramp"] = Take { audio, sr, {} };
        for (auto& tk : r.takes) tk.clear();
        r.takes[0] = "ramp";
        r.drums.enabled = false; r.bassMute = true; p.metronome = false;
        const auto s = buildSnapshot (p, sr, p.songSegments(), -1, nullptr, {}, false, {}, nullptr, 512);
        SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers);
        Transport t; t.mode = PlayMode::loop; t.loopRiff = 0;
        const int from = 24000, to = 24000 + 7000;   // (not a whole number of blocks)
        t.loopFrom = from; t.loopTo = to;
        juce::AudioBuffer<float> out (2, 512 * 60);
        out.clear();
        for (int b = 0; b < 60; ++b) ren.render (*s, t, out.getWritePointer (0, b * 512), out.getWritePointer (1, b * 512), 512);
        bool repeats = out.getMagnitude (0, 0, 7000) > 0.01f;
        for (int k = 100; k < 7000 - 100 && repeats; k += 37) repeats = std::abs (out.getSample (0, k) - out.getSample (0, k + 7000)) < 1.0e-5f && std::abs (out.getSample (0, k) - out.getSample (0, k + 14000)) < 1.0e-5f;
        const bool starts = out.getSample (0, 200) < out.getSample (0, 6800);   // (it climbs through the loop, from loopFrom, not from the top)
        CHECK (repeats && starts, "riff editor: LOOP plays just the selection, round and round, from its start");
    }

    // ---- 2.4.6: FILTER ENVELOPES: the filter, saving, and a layer, RIFF FX and MASTER FX swept in the renderer
    {
        CHECK (std::abs (FilterEnv::frequency (FilterEnv::lowPass, 0) - 20.0f) < 0.01f && std::abs (FilterEnv::frequency (FilterEnv::lowPass, 1) - 20000.0f) < 1.0f
                   && std::abs (FilterEnv::frequency (FilterEnv::highPass, 1) - 20.0f) < 0.01f && FilterEnv::frequency (FilterEnv::bandPass, 0.5f) > 500.0f,
               "filter envelopes: closed low-pass sits at 20 Hz, open at 20 kHz; open high-pass at 20 Hz");
        // a sine through the filter, held at one openness
        auto through = [] (int type, float open, float hz)
        {
            FilterSnap f; f.type = type; f.resonance = 0.0f; f.points = { { 0.0, open } };
            SweepFilter sw;
            std::vector<float> L (48000), R (48000);
            for (int i = 0; i < 48000; ++i) L[(size_t) i] = R[(size_t) i] = std::sin ((float) i * juce::MathConstants<float>::twoPi * hz / 48000.0f);
            for (int k = 0; k < 48000; k += 512) sw.process (f, k, 48000.0, L.data() + k, R.data() + k, juce::jmin (512, 48000 - k));
            float peak = 0; for (int i = 24000; i < 48000; ++i) peak = juce::jmax (peak, std::abs (L[(size_t) i]));
            return peak;
        };
        const float lpOpen = through (FilterEnv::lowPass, 1.0f, 5000), lpShut = through (FilterEnv::lowPass, 0.3f, 5000);
        const float hpOpen = through (FilterEnv::highPass, 1.0f, 100), hpShut = through (FilterEnv::highPass, 0.3f, 100);
        CHECK (lpOpen > 0.9f && lpShut < 0.05f && hpOpen > 0.9f && hpShut < 0.05f,
               "filter envelopes: open lets the sound through, closed cuts it (low-pass on 5 kHz: " + juce::String (lpOpen, 2) + " / " + juce::String (lpShut, 3)
                   + ", high-pass on 100 Hz: " + juce::String (hpOpen, 2) + " / " + juce::String (hpShut, 3) + ")");
        // saving
        Project fp = Project::createDemo();
        fp.riffs[0].mix[0].filter.type = FilterEnv::bandPass; fp.riffs[0].mix[0].filter.resonance = 0.75f;
        fp.riffs[0].mix[0].filter.env.add (0.0, 0.1f); fp.riffs[0].mix[0].filter.env.add (8.0, 0.9f);
        fp.riffs[0].riffFilter.env.add (2.0, 0.4f);
        fp.riffs[0].masterFilter.type = FilterEnv::highPass; fp.riffs[0].masterFilter.env.add (1.0, 0.5f);
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_filter_test.riffforge");
        juce::String err; Project back;
        const bool ok = saveProjectFile (fp, file, err) && loadProjectFile (back, file, err);
        file.deleteFile();
        CHECK (ok && back.riffs[0].mix[0].filter == fp.riffs[0].mix[0].filter && back.riffs[0].riffFilter == fp.riffs[0].riffFilter
                   && back.riffs[0].masterFilter == fp.riffs[0].masterFilter && ! back.riffs[0].mix[1].filter.active() && ! back.riffs[1].riffFilter.active(),
               "filter envelopes: saved and opened (a layer's, RIFF FX's and MASTER FX's), and none where there were none " + err);
        // in the renderer: a bright take, quieter with each kind of filter shut
        const double sr = 48000;
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        const int len = (int) std::llround (p.riffSeconds (r) * sr);
        auto audio = std::make_shared<juce::AudioBuffer<float>> (2, len);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) audio->setSample (c, k, 0.3f * std::sin ((float) k * juce::MathConstants<float>::twoPi * 6000.0f / (float) sr));
        p.takes["bright"] = Take { audio, sr, {} };
        for (auto& tk : r.takes) tk.clear();
        r.takes[0] = "bright";
        r.drums.enabled = false; r.bassMute = true; p.metronome = false;
        auto level = [&] (const Project& pp)
        {
            const auto s = buildSnapshot (pp, sr, pp.songSegments(), -1, nullptr, {}, false, {}, nullptr, 512);
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers);
            Transport t; t.mode = PlayMode::loop; t.loopRiff = 0;
            juce::AudioBuffer<float> out (2, 512 * 40);
            out.clear();
            for (int b = 0; b < 40; ++b) ren.render (*s, t, out.getWritePointer (0, b * 512), out.getWritePointer (1, b * 512), 512);
            return out.getRMSLevel (0, 512 * 20, 512 * 20);
        };
        const float plain = level (p);
        Project a = p; a.riffs[0].mix[0].filter.env.add (0.0, 0.3f);
        Project b = p; b.riffs[0].riffFilter.env.add (0.0, 0.3f);
        Project c = p; c.riffs[0].masterFilter.env.add (0.0, 0.3f);
        Project d = p; d.riffs[0].masterFilter.env.add (0.0, 1.0f);
        const float la = level (a), lb = level (b), lc = level (c), ld = level (d);
        CHECK (plain > 0.05f && la < plain * 0.1f && lb < plain * 0.1f && lc < plain * 0.1f && std::abs (ld - plain) < plain * 0.1f,
               "filter envelopes: a layer's, RIFF FX's and MASTER FX's each sweep what they should; wide open changes nothing ("
                   + juce::String (plain, 3) + ": " + juce::String (la, 3) + ", " + juce::String (lb, 3) + ", " + juce::String (lc, 3) + ", " + juce::String (ld, 3) + ")");
    }

    // ---- 2.4.6: DAMAGED RECORDINGS: a song file changed after it was saved still opens, and says which recordings
    {
        Project p = Project::createDemo();
        const double sr = 48000;
        auto audio = std::make_shared<juce::AudioBuffer<float>> (2, 48000);
        auto dry = std::make_shared<juce::AudioBuffer<float>> (1, 48000);
        juce::Random rnd (7);
        for (int k = 0; k < 48000; ++k) { audio->setSample (0, k, rnd.nextFloat() - 0.5f); audio->setSample (1, k, rnd.nextFloat() - 0.5f); dry->setSample (0, k, rnd.nextFloat() - 0.5f); }
        p.takes["dmgtake0001"] = Take { audio, sr, {} };
        p.takes["dmgtake0001"].dry = dry;
        p.riffs[0].takes[1] = "dmgtake0001";
        p.riffs[0].names[1] = "wokal 1";
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_damaged_test.riffforge");
        juce::String err; Project clean; std::vector<DamagedRecording> none { { "x", false } };
        const bool saved = saveProjectFile (p, file, err);
        const bool cleanOk = saved && loadProjectFile (clean, file, err, &none);
        // damage the dry copy's bytes, as a disk or a transfer might
        juce::MemoryBlock bytes; file.loadFileAsData (bytes);
        const auto name = juce::String ("dry/dmgtake0001.flac");
        int at = -1;
        for (size_t i = 0; i + (size_t) name.length() < bytes.getSize(); ++i)
            if (std::memcmp ((const char*) bytes.getData() + i, name.toRawUTF8(), (size_t) name.length()) == 0) { at = (int) i; break; }
        bool hit = at > 0 && (size_t) at + (size_t) name.length() + 4000 < bytes.getSize();
        if (hit) for (int k = 0; k < 16; ++k) static_cast<char*> (bytes.getData())[at + name.length() + 3000 + k] ^= 0x5A;
        file.replaceWithData (bytes.getData(), bytes.getSize());
        const bool caught = ! songFileIntact (file);   // (what saving checks before it replaces anything)
        Project back; std::vector<DamagedRecording> damaged;
        const bool opened = loadProjectFile (back, file, err, &damaged);
        const auto where = describeDamaged (back, damaged);
        file.deleteFile();
        // repair: the damaged re-amp copy dropped, the copy reads back clean
        const int dropped = dropDamagedDry (back, damaged);
        const auto fixedFile = file.getSiblingFile ("rf_damaged_test_fixed.riffforge");
        Project fixed; std::vector<DamagedRecording> after { { "x", false } };
        const bool repaired = saveProjectFile (back, fixedFile, err) && songFileIntact (fixedFile) && loadProjectFile (fixed, fixedFile, err, &after);
        fixedFile.deleteFile();
        CHECK (dropped == 1 && repaired && after.empty() && fixed.takes["dmgtake0001"].audio != nullptr && fixed.takes["dmgtake0001"].dry == nullptr,
               "damaged recordings: Repair a copy drops the damaged re-amp copy, keeps the take, and the copy is clean " + err);
        CHECK (saved && cleanOk && none.empty() && hit && opened && damaged.size() == 1 && damaged[0].takeId == "dmgtake0001" && damaged[0].dry
                   && where.size() == 1 && where[0].contains ("wokal 1") && where[0].contains (p.riffs[0].name) && back.takes["dmgtake0001"].audio != nullptr && caught,
               "damaged recordings: a song with a damaged recording still opens, and says which layer's recording it is ("
                   + where.joinIntoString ("; ") + ") " + err);
    }

    // ---- 2.4.6: saving keeps the last save as a backup, and checks the new file first
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_backup_test");
        dir.deleteRecursively(); dir.createDirectory();
        const auto f = dir.getChildFile ("song.riffforge"), bak = dir.getChildFile ("song.riffforge.bak");
        Project a = Project::createDemo(); a.riffs[0].name = "First";
        Project b = Project::createDemo(); b.riffs[0].name = "Second";
        juce::String err; Project now, before;
        const bool ok = saveProjectFile (a, f, err, nullptr, true) && ! bak.exists() && saveProjectFile (b, f, err, nullptr, true)
                        && loadProjectFile (now, f, err) && loadProjectFile (before, bak, err) && songFileIntact (f);
        const bool noBakWithout = saveProjectFile (a, dir.getChildFile ("other.riffforge"), err) && saveProjectFile (b, dir.getChildFile ("other.riffforge"), err)
                                  && ! dir.getChildFile ("other.riffforge.bak").exists();
        dir.deleteRecursively();
        CHECK (ok && now.riffs[0].name == "Second" && before.riffs[0].name == "First" && noBakWithout,
               "saving: the last save stays beside the song as .bak (only when asked), and the new file is checked " + err);
    }

    // ---- 2.4.6: BALANCE STAGE (2.4.7's Auto Balance writes here): the filters, saving only when used, and the renderer
    {
        auto through = [] (const Balance& bal, float hz)
        {
            const auto snap = BalanceSnap::make (bal, 48000.0);
            BalanceProc bp;
            std::vector<float> L (48000), R (48000);
            for (int i = 0; i < 48000; ++i) L[(size_t) i] = R[(size_t) i] = std::sin ((float) i * juce::MathConstants<float>::twoPi * hz / 48000.0f);
            for (int k = 0; k < 48000; k += 512) if (snap.on) bp.process (snap, L.data() + k, R.data() + k, juce::jmin (512, 48000 - k));
            float peak = 0; for (int i = 24000; i < 48000; ++i) peak = juce::jmax (peak, std::abs (R[(size_t) i]));
            return peak;
        };
        Balance none, cut, dip, trim, shelf, wide;
        cut.lowCut = 400.0f;
        dip.dips[0] = { 1000.0f, -12.0f, 4.0f };
        trim.trimDb = -6.0f;
        shelf.shelfDb = 6.0f; shelf.shelfFreq = 2500.0f;
        wide.dips[0] = { 200.0f, -3.0f, 0.7f };
        const float s200 = through (shelf, 200), s10k = through (shelf, 10000), w200 = through (wide, 200), w120 = through (wide, 120), w1k = through (wide, 1000);
        CHECK (shelf.active() && std::abs (s200 - 1.0f) < 0.03f && std::abs (s10k - 1.995f) < 0.1f && std::abs (w200 - 0.708f) < 0.02f && w120 < 0.85f && w1k > 0.9f,
               "balance stage: the high shelf lifts the top and leaves the lows; a wide cut (Q 0.7) covers the low mids ("
                   + juce::String (s200, 3) + " " + juce::String (s10k, 3) + " " + juce::String (w200, 3) + " " + juce::String (w120, 3) + " " + juce::String (w1k, 3) + ")");
        const float n1 = through (none, 1000), c100 = through (cut, 100), c4k = through (cut, 4000), d1k = through (dip, 1000), d4k = through (dip, 4000), t1k = through (trim, 1000);
        CHECK (! none.active() && cut.active() && dip.active() && trim.active() && std::abs (n1 - 1.0f) < 0.01f && c100 < 0.1f && c4k > 0.97f
                   && std::abs (d1k - 0.251f) < 0.02f && d4k > 0.95f && std::abs (t1k - 0.501f) < 0.01f,
               "balance stage: low cut, a narrow cut and the trim do what they say (" + juce::String (c100, 3) + " " + juce::String (c4k, 3) + " "
                   + juce::String (d1k, 3) + " " + juce::String (d4k, 3) + " " + juce::String (t1k, 3) + ")");
        // saving: only when used, so songs without it are written as before
        Project fp = Project::createDemo();
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_balance_test.riffforge");
        juce::String err; Project back;
        const auto plainText = juce::JSON::toString (projectJson (fp));
        bool ok = true;
        fp.riffs[0].mix[0].balance.trimDb = -3.5f; fp.riffs[0].mix[0].balance.lowCut = 90.0f; fp.riffs[0].mix[0].balance.dips[1] = { 2500.0f, -4.0f, 6.0f };
        fp.riffs[0].mix[0].balance.shelfDb = 4.5f; fp.riffs[0].mix[0].balance.shelfFreq = 3000.0f;
        fp.riffs[0].drumBalance.lowCut = 40.0f; fp.riffs[1].bassBalance.dips[0] = { 250.0f, -3.0f, 3.0f };
        ok = ok && saveProjectFile (fp, file, err) && loadProjectFile (back, file, err);
        file.deleteFile();
        const auto& bb = back.riffs[0].mix[0].balance;
        CHECK (ok && ! plainText.contains ("alance") && bb.trimDb == -3.5f && bb.lowCut == 90.0f && bb.dips[0] == fp.riffs[0].mix[0].balance.dips[1]
                   && ! bb.dips[1].active() && bb.shelfDb == 4.5f && bb.shelfFreq == 3000.0f && back.riffs[0].drumBalance == fp.riffs[0].drumBalance && back.riffs[1].bassBalance == fp.riffs[1].bassBalance
                   && ! back.riffs[0].mix[1].balance.active() && ! back.riffs[0].bassBalance.active(),
               "balance stage: saved and opened (a layer's, the drums', the bass's), and not written at all when unused " + err);
        LayerMix m1, m2; m2.balance.trimDb = -1.0f;
        CHECK (! (m1 == m2), "balance stage: a change is a change to the layer's mix (an undo step)");
        // in the renderer: a take 6 dB down through its trim, cut by its low cut; nothing changes without it
        const double sr = 48000;
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        const int len = (int) std::llround (p.riffSeconds (r) * sr);
        auto audio = std::make_shared<juce::AudioBuffer<float>> (2, len);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) audio->setSample (c, k, 0.3f * std::sin ((float) k * juce::MathConstants<float>::twoPi * 80.0f / (float) sr));
        p.takes["low"] = Take { audio, sr, {} };
        for (auto& tk : r.takes) tk.clear();
        r.takes[0] = "low";
        r.drums.enabled = false; r.bassMute = true; p.metronome = false;
        auto level = [&] (const Project& pp)
        {
            const auto s = buildSnapshot (pp, sr, pp.songSegments(), -1, nullptr, {}, false, {}, nullptr, 512);
            SongRenderer ren; ren.prepare (sr); ren.ensureLayerFx (s->fxLayers);
            Transport t; t.mode = PlayMode::loop; t.loopRiff = 0;
            juce::AudioBuffer<float> out (2, 512 * 40);
            out.clear();
            for (int b = 0; b < 40; ++b) ren.render (*s, t, out.getWritePointer (0, b * 512), out.getWritePointer (1, b * 512), 512);
            return out.getRMSLevel (0, 512 * 20, 512 * 20);
        };
        const float plain = level (p);
        Project a = p; a.riffs[0].mix[0].balance.trimDb = -6.0f;
        Project b = p; b.riffs[0].mix[0].balance.lowCut = 400.0f;
        Project c = p; c.riffs[0].mix[0].balance.dips[0] = { 5000.0f, -12.0f, 8.0f };   // (far from the take: next to nothing)
        const float la = level (a), lb = level (b), lc = level (c);
        CHECK (plain > 0.05f && std::abs (la / plain - 0.501f) < 0.02f && lb < plain * 0.1f && std::abs (lc - plain) < plain * 0.02f,
               "balance stage: the renderer plays a layer's trim, low cut and cuts, before its FX (" + juce::String (plain, 3) + ": "
                   + juce::String (la, 3) + ", " + juce::String (lb, 3) + ", " + juce::String (lc, 3) + ")");
        // the drums' balance stage, on the drum bus
        Project dp = Project::createDemo(); for (auto& tk : dp.riffs[0].takes) tk.clear(); dp.riffs[0].bassMute = true; dp.metronome = false;
        const float drumsPlain = level (dp);
        Project dq = dp; dq.riffs[0].drumBalance.trimDb = -12.0f;
        const float drumsDown = level (dq);
        CHECK (drumsPlain > 0.005f && std::abs (drumsDown / drumsPlain - 0.251f) < 0.03f,
               "balance stage: the drummer's plays on the drums (" + juce::String (drumsPlain, 4) + " -> " + juce::String (drumsDown, 4) + ")");
    }

    // ---- the lanes' plugins load one at a time, and the engine says how far it is (for the note in the window)
    {
        AudioEngine eng;
        Project p = Project::createDemo();
        juce::PluginDescription d;
        d.name = "Nowhere"; d.pluginFormatName = "VST3"; d.fileOrIdentifier = "C:\\nowhere\\Nowhere.vst3";
        const auto xml = d.createXml()->toString();
        for (int i = 0; i < 3; ++i) p.riffs[0].mix[(size_t) i].plugins = { { xml, "Nowhere " + juce::String (i + 1), {}, false, "load" + juce::String (i) } };
        eng.knownPlugins.addType (d);
        juce::StringArray said;
        eng.onLayerPluginLoad = [&] { const auto l = eng.layerPluginLoad(); said.add (juce::String (l.done) + "/" + juce::String (l.total) + " " + l.name); };
        FakeDevice dev;
        eng.setProject (&p);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        CHECK (eng.isLayerPluginLoading ("load0") && eng.isLayerPluginLoading ("load2") && said.isEmpty(), "plugin loading: nothing loads while the song is still being opened");
        for (int i = 0; i < 200 && (said.isEmpty() || ! said[said.size() - 1].startsWith ("0/0")); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        CHECK (said.joinIntoString (", ") == "0/3 Nowhere 1, 1/3 Nowhere 2, 2/3 Nowhere 3, 0/0 ", "plugin loading: one at a time, saying which and how far (" + said.joinIntoString (", ") + ")");
        CHECK (! eng.isLayerPluginLoading ("load1") && eng.layerPluginProblem ("load1").startsWith ("Couldn't load Nowhere 2"), "plugin loading: one that can't be loaded says so, and the next one loads");
        eng.onLayerPluginLoad = nullptr;
    }

    // ---- RIFF FX's own plugins: saved with the song, and counted among the riff's plugin lists
    {
        Project p = Project::createDemo();
        p.riffs[0].fxPlugins = { { "<PLUGIN name=\"Shimmer\"/>", "Shimmer", "c2hpbQ==", true, "s1" } };
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_rifffxplugins.riffforge");
        juce::String err; saveProjectFile (p, f, err);
        Project q; loadProjectFile (q, f, err);
        const auto& back = q.riffs[0].fxPlugins;
        CHECK (back.size() == 1 && back[0].name == "Shimmer" && back[0].stateBase64 == "c2hpbQ==" && back[0].bypassed && q.riffs[1].fxPlugins.empty(),
               "RIFF FX plugins: saved with the song (" + err + ")");
        int lists = 0, found = 0;
        p.riffs[0].forEachPluginList ([&] (const std::vector<PluginSlotState>& l) { ++lists; for (auto& ps : l) found += ps.name == "Shimmer"; });
        CHECK (found == 1 && lists == (int) p.riffs[0].mix.size() + 3, "RIFF FX plugins: one of the riff's plugin lists (so they load, undo and save like the others)");
        f.deleteFile();
    }

    // ---- 2.4.0: drums from audio - a recording of a rock beat at 110 BPM, after a little silence
    {
        juce::ScopedJuceInitialiser_GUI init;
        const double sr = 48000;
        Project src = Project::createDefault();
        auto& r = src.riffs[0];
        r.bpm = 110; r.bars = 4; r.beatsPerBar = 4;
        DrumPatterns::get().find ("rf:rock")->applyTo (r.drums, 4);
        r.drums.enabled = true; r.drums.crashOnStart = false; r.drums.swing = 0;
        src.song = { { r.id, 1 } };
        juce::AudioBuffer<float> drums;
        renderOffline (src, src.songSegments(), -2, sr, drums);
        const int lead = (int) (0.3 * sr);
        juce::AudioBuffer<float> rec (2, drums.getNumSamples() + lead);
        rec.clear();
        for (int c = 0; c < 2; ++c) rec.copyFrom (c, lead, drums, c, 0, drums.getNumSamples());
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_drums_from_audio.wav");
        juce::String err;
        Export::write (rec, sr, f, Export::Format::wav24, err);
        double rate = 0;
        auto mono = DrumsFromAudio::read (f, rate, err);
        CHECK (mono && rate == sr && mono->getNumChannels() == 1 && mono->getNumSamples() == rec.getNumSamples(), "drums from audio: reads the recording " + err);
        if (mono)
        {
            const double bpm = DrumsFromAudio::estimateTempo (*mono, rate);
            CHECK (std::abs (bpm - 110) < 1.5, "drums from audio: hears the tempo (" + juce::String (bpm, 2) + " BPM)");
            const double start = DrumsFromAudio::firstHit (*mono, rate);
            CHECK (std::abs (start - 0.3) < 0.02, "drums from audio: finds the first hit (" + juce::String (start, 3) + " s)");
            auto got = DrumsFromAudio::transcribe (*mono, rate, 110, 4, 4, start, err);
            CHECK (got && got->wholeRiff && got->barsHeard >= 4 && got->pattern.bars == 4,
                   "drums from audio: four bars for a 4-bar riff are the whole riff, as played (" + (got ? juce::String (got->barsHeard) + " bars heard, "
                   + juce::String (got->pattern.bars) + (got->wholeRiff ? " whole" : " loop") : juce::String()) + ") " + err);
            if (got)
            {
                const auto& want = r.drums.pattern;
                int kickRight = 0, kickAll = 0, snareRight = 0, snareAll = 0;
                for (int i = 0; i < 16; ++i)
                {
                    kickAll += want[Lane::kick][(size_t) i] != 0; kickRight += want[Lane::kick][(size_t) i] != 0 && got->pattern.steps[Lane::kick][(size_t) i] != 0;
                    snareAll += want[Lane::snare][(size_t) i] != 0; snareRight += want[Lane::snare][(size_t) i] != 0 && got->pattern.steps[Lane::snare][(size_t) i] != 0;
                }
                CHECK (kickRight == kickAll && snareRight == snareAll && kickAll > 0,
                       "drums from audio: the kick and snare are where they were played (" + PatternText::encode (got->pattern.steps[Lane::kick]).substring (0, 16) + ")");
                DrumPart d;
                got->pattern.applyTo (d, 4);
                CHECK (d.length() == 64 && d.stepsPerBar() == 16, "drums from audio: the part fits the riff");
            }
            auto groove = DrumsFromAudio::transcribe (*mono, rate, 110, 4, 8, start, err);
            CHECK (groove && ! groove->wholeRiff && groove->pattern.bars <= 4, "drums from audio: for a longer riff, the main groove loops");
            juce::AudioBuffer<float> blip (1, 4800); blip.clear();
            CHECK (! DrumsFromAudio::transcribe (blip, rate, 110, 4, 4, 0, err) && err.isNotEmpty(), "drums from audio: too short says so");
        }
        f.deleteFile();
        juce::String e2; double r2;
        CHECK (! DrumsFromAudio::read (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("nope.wav"), r2, e2) && e2.isNotEmpty(),
               "drums from audio: a file it can't read says so");
    }

    // ---- 2.4.0: the song's drums as MIDI
    {
        Project p = Project::createDemo();
        auto& a = p.riffs[0]; auto& b = p.riffs[1];
        a.bpm = 120; a.beatsPerBar = 4; a.bars = 2;
        b.bpm = 90;  b.beatsPerBar = 3; b.bars = 1;
        for (auto* r : { &a, &b })
        {
            auto& d = r->drums;
            d = DrumPart(); d.bars = 1; d.swing = 0; d.fill = false; d.songFills = false; d.crashOnStart = true; d.intensity = 0.5f;
            for (auto& lane : d.pattern) lane.assign ((size_t) (r->beatsPerBar * 4), Step::off);
            d.pattern[Lane::kick][0] = Step::accent;
            d.pattern[Lane::snare][4] = Step::ghost;
        }
        p.song = { { a.id, 2 }, { b.id, 1 } };
        {   // 2.4.6: FILL INTO NEXT RIFF: a fill only on the last pass before the riff changes, and none where a change is set plain
            Project q = p;
            for (auto& r : q.riffs) r.drums.songFills = true;
            auto snaresIn = [] (const juce::MidiFile& f, double from, double to)
            {
                int n = 0;
                const auto* t = f.getTrack (0);
                for (int i = 0; i < t->getNumEvents(); ++i)
                {
                    const auto& m = t->getEventPointer (i)->message;
                    if (m.isNoteOn() && m.getNoteNumber() == 38 && m.getTimeStamp() >= from && m.getTimeStamp() < to) ++n;
                }
                return n;
            };
            const auto f1 = SongMidi::drums (q, q.songSegments());
            const double tpq = f1.getTimeFormat();   // (A: 2 bars of 4/4 a pass)
            const int firstPass = snaresIn (f1, 7 * tpq, 8 * tpq), secondPass = snaresIn (f1, 15 * tpq, 16 * tpq);
            q.song[0].plain = true;
            const auto f2 = SongMidi::drums (q, q.songSegments());
            const int plainPass = snaresIn (f2, 15 * tpq, 16 * tpq);
            CHECK (firstPass == 0 && secondPass >= 2 && plainPass == 0,
                   "song fills: a fill only before the riff changes (not on the repeat), and none at a plain change (" + juce::String (firstPass) + ", " + juce::String (secondPass) + ", " + juce::String (plainPass) + ")");
            const std::vector<bool> plain { false, true, false };
            const std::vector<int> segs { 0, 0, 1 }, segs2 { 0, 1, 1 };
            CHECK (! songFillAt (segs, {}, 0) && songFillAt (segs, {}, 1) && ! songFillAt (segs, {}, 2) && ! songFillAt (segs, plain, 1)
                       && crashAllowedAt (plain, 1) && ! crashAllowedAt (plain, 2) && songFillAt (segs2, plain, 0),
                   "song fills: which passes get one, and the crash after a plain change is left out");
            {   // 2.4.6 Beta 1 (Marcus): the same riff placed twice side by side, as two blocks, gets the fill between them
                // and the crash after it; repeats inside one block still don't
                Project t2 = q;
                t2.song = { { t2.riffs[0].id, 1 }, { t2.riffs[0].id, 1 }, { t2.riffs[1].id, 1 } };
                for (auto& sb : t2.song) sb.plain = false;
                const auto f3 = SongMidi::drums (t2, t2.songSegments());
                const int between = snaresIn (f3, 7 * tpq, 8 * tpq), beforeB = snaresIn (f3, 15 * tpq, 16 * tpq);
                int crashAt2 = 0;
                const auto* tr = f3.getTrack (0);
                for (int i = 0; i < tr->getNumEvents(); ++i)
                {
                    const auto& m = tr->getEventPointer (i)->message;
                    if (m.isNoteOn() && (m.getNoteNumber() == 49 || m.getNoteNumber() == 57) && std::abs (m.getTimeStamp() - 8 * tpq) < 0.1 * tpq) ++crashAt2;
                }
                const std::vector<bool> ends { true, true, true }, endsRep { false, true, true };
                CHECK (between >= 2 && beforeB >= 2 && crashAt2 == 1 && songFillAt (segs, {}, 0, ends) && ! songFillAt (segs, {}, 0, endsRep)
                           && newBlockAt (ends, 1) && ! newBlockAt (endsRep, 1) && t2.songBlockEnds() == ends,
                       "song fills: two blocks of one riff side by side get a fill and crash between them (" + juce::String (between) + ", " + juce::String (beforeB) + ", " + juce::String (crashAt2) + ")");
            }
            // saving: the flag, and blocks set plain (in the song and in a version); a part from before 2.4.6 opens with it off
            q.versions.push_back ({ "Live", q.song });
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_songfills_test.riffforge");
            juce::String err; Project back;
            const bool ok = saveProjectFile (q, file, err) && loadProjectFile (back, file, err);
            file.deleteFile();
            DrumPart old;
            auto v = juce::JSON::parse (R"({"enabled":true,"style":"Rock","fill":false})");
            const auto parsed = drumsFromVarForTesting (v);
            CHECK (ok && back.song == q.song && back.song[0].plain && back.versions.size() == 1 && back.versions[0].song[0].plain && back.riffs[0].drums.songFills && ! parsed.songFills && old.songFills,
                   "song fills: saved and opened; a new part has it on, one saved before 2.4.6 off " + err);
        }
        const auto mf = SongMidi::drums (p, p.songSegments());
        const auto* tr = mf.getTrack (0);
        int tempos = 0, sigs = 0, markers = 0, kicks = 0, snares = 0, crashes = 0;
        double lastTempoTick = -1, bTempo = 0; int bSigNum = 0;
        juce::StringArray markerNames;
        int kickVel = 0, snareVel = 0, chan = 0;
        for (auto* e : *tr)
        {
            const auto& mm = e->message;
            if (mm.isTempoMetaEvent()) { ++tempos; lastTempoTick = mm.getTimeStamp(); bTempo = mm.getTempoSecondsPerQuarterNote(); }
            if (mm.isTimeSignatureMetaEvent()) { ++sigs; int n, d; mm.getTimeSignatureInfo (n, d); bSigNum = n; }
            if (mm.isTextMetaEvent() && mm.getMetaEventType() == 6) { ++markers; markerNames.add (mm.getTextFromTextMetaEvent()); }
            if (mm.isNoteOn())
            {
                chan = mm.getChannel();
                if (mm.getNoteNumber() == 36) { ++kicks; if (! kickVel) kickVel = mm.getVelocity(); }
                if (mm.getNoteNumber() == 38) { ++snares; if (! snareVel) snareVel = mm.getVelocity(); }
                if (mm.getNoteNumber() == 49 || mm.getNoteNumber() == 57) ++crashes;
            }
        }
        const int q = SongMidi::ticksPerQuarter;
        CHECK (tempos == 2 && std::abs (lastTempoTick - 2 * 2 * 4 * q) < 1 && std::abs (bTempo - 60.0 / 90) < 1e-4 && sigs == 2 && bSigNum == 3,
               "drum MIDI: each riff's tempo and time signature, where it starts (after Verse x2)");
        CHECK (markers == 2 && markerNames[0] == a.name && markerNames[1] == b.name, "drum MIDI: a marker where each riff starts (not at a repeat)");
        CHECK (kicks == 2 * 2 + 1 && snares == 2 * 2 + 1, "drum MIDI: the whole arrangement, repeats included (" + juce::String (kicks) + " kicks)");
        CHECK (chan == 10 && kickVel > snareVel + 40, "drum MIDI: General MIDI drums on channel 10; accents loud, ghost notes soft");
        CHECK (crashes == 2, "drum MIDI: a crash where each new riff starts, not on the repeat");
        CHECK (std::abs (tr->getEndTime() - (2 * 2 * 4 + 3) * q) < 1, "drum MIDI: as long as the song");
        // the drum plugin's notes and channel
        p.drumNotes.kick = 35; p.drumMidiChannel = 2;
        bool mapped = false;
        const auto mapped2 = SongMidi::drums (p, p.songSegments(), SongMidi::Mapping::drumPlugin);   // (kept: the loop reads it)
        for (auto* e : *mapped2.getTrack (0))
            if (e->message.isNoteOn() && e->message.getNoteNumber() == 35 && e->message.getChannel() == 2) mapped = true;
        CHECK (mapped, "drum MIDI: or with the drum plugin's notes and channel");
        // swing moves the off-beat 16ths later
        a.drums.swing = 0.6f; a.drums.unit = 16;
        a.drums.pattern[Lane::chh][1] = Step::hit;
        double hatAt = -1;
        const auto swung = SongMidi::drums (p, { a.id });
        for (auto* e : *swung.getTrack (0))
            if (e->message.isNoteOn() && e->message.getNoteNumber() == 42) { hatAt = e->message.getTimeStamp(); break; }
        CHECK (hatAt > q / 4.0 + 1, "drum MIDI: swing as played (" + juce::String (hatAt) + " ticks)");
        // a file DAWs read
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_song_drums.mid");
        juce::String err;
        CHECK (SongMidi::write (mf, f, err), "drum MIDI: writes " + err);
        juce::MidiFile back;
        { juce::FileInputStream in (f); back.readFrom (in); }
        CHECK (back.getNumTracks() == 1 && back.getTimeFormat() == q, "drum MIDI: the file reads back");
        f.deleteFile();
    }

    // ---- 2.4.0: crash recovery
    {
        juce::ScopedJuceInitialiser_GUI init;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_recovery");
        dir.deleteRecursively();
        Recovery::setFolderForTesting (dir);
        CHECK (! Recovery::pending(), "recovery: nothing to offer at first");
        Project p = Project::createDemo();
        p.name = "Unsaved Idea";
        auto b = std::make_shared<juce::AudioBuffer<float>> (2, 4800);
        b->clear(); b->setSample (0, 10, 0.5f);
        p.takes["tk"] = { b, 48000.0 };
        p.riffs[0].takes[0] = "tk";
        const auto orig = dir.getSiblingFile ("Unsaved Idea.riffforge");
        juce::String err;
        CHECK (Recovery::save (p, orig, err), "recovery: a copy saves " + err);
        auto info = Recovery::pending();
        CHECK (info && info->name == "Unsaved Idea" && info->original == orig && info->copy.existsAsFile(), "recovery: the copy is offered with the song's name and file");
        Project back;
        CHECK (info && loadProjectFile (back, info->copy, err) && back.riffs[0].takes[0] == "tk" && back.takes.count ("tk")
               && std::abs (back.takes["tk"].audio->getSample (0, 10) - 0.5f) < 1e-3f, "recovery: the copy has the work, takes included");
        Recovery::clear();
        CHECK (! Recovery::pending() && dir.getNumberOfChildFiles (juce::File::findFiles) == 0, "recovery: saving or quitting clears it");
        // a copy that was still being written when the work was saved is dropped
        std::atomic<bool> started { false };
        juce::Thread::launch ([&] { started = true; juce::String e; Recovery::save (p, orig, e); });
        while (! started) juce::Thread::sleep (1);
        Recovery::clear();
        juce::Thread::sleep (300);
        const bool leftover = Recovery::pending().has_value();
        Recovery::clear();
        CHECK (! dir.getChildFile ("Unsaved work (saving).riffforge").existsAsFile(), "recovery: no half-written copy is left behind");
        juce::ignoreUnused (leftover);   // (it may have finished just before clear(): then the next save or quit clears it)
        Recovery::setFolderForTesting ({});
        dir.deleteRecursively();
        // a folder chosen in SETTINGS > Folders, and the default while it's missing (an unplugged drive)
        {
            auto chosen = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_recovery_chosen");
            chosen.deleteRecursively(); chosen.createDirectory();
            Recovery::setChosenFolder (chosen);
            CHECK (Recovery::folder() == chosen.getChildFile ("RiffForge Recovery") && Recovery::save (p, orig, err)
                   && chosen.getChildFile ("RiffForge Recovery").getChildFile ("Unsaved work.riffforge").existsAsFile() && Recovery::pending(),
                   "recovery: the copy goes to the chosen folder, and is found there");
            Recovery::clear();
            chosen.deleteRecursively();   // unplugged
            CHECK (Recovery::folder() == Folders::defaultRecovery() && ! Recovery::pending(), "recovery: the default folder while the chosen one is missing");
            Recovery::setChosenFolder ({});
        }
    }

    // ---- 2.4.0: each riff owns its layers
    {
        juce::ScopedJuceInitialiser_GUI init;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_layers240");
        dir.deleteRecursively(); dir.createDirectory();
        auto tone = [] (float level)
        {
            auto b = std::make_shared<juce::AudioBuffer<float>> (2, 96000);
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b->getWritePointer (c), level, 96000);
            return b;
        };
        // a song saved by 2.3: three song-wide layers; the verse has takes on A and C, the chorus none
        {
            const juce::String json = R"({"format":"riffforge","version":2,"name":"Old","bpm":120,"beatsPerBar":4,
                "tracks":[{"name":"A","volume":0.8},{"name":"B","volume":0.8},{"name":"C","volume":0.8}],
                "riffs":[{"id":"v","name":"Verse","bars":4,"takes":["ta",null,"tc"],"mix":[{"volume":0.5,"pan":-1},{"volume":0.8},{"volume":0.3,"pan":1}]},
                         {"id":"c","name":"Chorus","bars":4,"takes":[null,null,null]}],
                "song":[{"riffId":"v","repeats":1},{"riffId":"c","repeats":1}]})";
            auto f = dir.getChildFile ("old.riffforge");
            juce::ZipFile::Builder zb;
            juce::MemoryOutputStream js; js << json;
            zb.addEntry (new juce::MemoryInputStream (js.getMemoryBlock(), true), 0, "project.json", juce::Time::getCurrentTime());
            { juce::FileOutputStream out (f); zb.writeToStream (out, nullptr); }
            Project p; juce::String err;
            CHECK (loadProjectFile (p, f, err) && p.loadedVersion == 2, "layers 2.4: a 2.3 song opens " + err);
            const auto* v = p.findRiff ("v");
            const auto* c = p.findRiff ("c");
            CHECK (v && (v->names == std::vector<juce::String> { "A", "C" }) && v->takes[0] == "ta" && v->takes[1] == "tc"
                   && std::abs (v->mix[0].pan + 1.0f) < 1e-6f && std::abs (v->mix[1].volume - 0.3f) < 1e-6f,
                   "layers 2.4: an old riff keeps the layers it has recordings on, with their mix");
            CHECK (c && (c->names == std::vector<juce::String> { "A", "B", "C" }) && c->numTakes() == 0, "layers 2.4: an old riff with no recordings keeps all its layers");
        }
        // save and reopen: every riff's own layers; the file still has the song-wide view for older versions
        {
            Project p = Project::createDemo();
            p.takes["r1"] = { tone (0.2f), 48000.0 };
            p.takes["r2"] = { tone (0.3f), 48000.0 };
            auto& verse = p.riffs[0];
            auto& chorus = p.riffs[1];
            verse.bars = chorus.bars = 2; verse.bpm = chorus.bpm = 120;   // 4 s = 192000 at 48k... the takes are 2 s
            verse.names = { "Rhythm", "Solo" }; verse.takes = { "r1", {} }; verse.mix.assign (2, {});
            chorus.names = { "Keys", "Rhythm", "Rhythm" }; chorus.takes = { {}, "r2", {} }; chorus.mix.assign (3, {});
            for (auto& r : p.riffs) { r.drums.enabled = false; r.bass.enabled = false; }
            auto f = dir.getChildFile ("new.riffforge");
            juce::String err;
            CHECK (saveProjectFile (p, f, err), "layers 2.4: saves " + err);
            Project q;
            CHECK (loadProjectFile (q, f, err) && q.riffs[0].names == verse.names && q.riffs[1].names == chorus.names
                   && q.riffs[1].takes[1] == "r2" && q.riffs[1].takes[2].isEmpty(), "layers 2.4: each riff's layers save and load");
            {
                juce::ZipFile zip (f);
                std::unique_ptr<juce::InputStream> js (zip.createStreamForEntry (zip.getIndexOfFileName ("project.json")));
                const auto v = juce::JSON::parse (js->readEntireStreamAsString());
                auto* tracks = v["tracks"].getArray();
                auto* vt = v["riffs"][0]["takes"].getArray();
                auto* ct = v["riffs"][1]["takes"].getArray();
                CHECK ((int) v["version"] == 3 && tracks && tracks->size() == 4 && vt && vt->size() == 4 && ct && ct->size() == 4
                       && (*vt)[0].toString() == "r1" && (*ct)[0].toString() == "r2",
                       "layers 2.4: the file keeps a song-wide view (Rhythm, Solo, Keys, the second Rhythm) for older versions");
            }
            // DUPLICATE copies the layers and takes; a new riff gets the names, empty
            const auto dup = p.duplicateRiff (chorus, "Chorus copy");
            CHECK (dup.id != chorus.id && dup.names == chorus.names && dup.takes == chorus.takes, "layers 2.4: DUPLICATE copies the riff's layers and takes");
            const auto made = p.makeRiff ("New", &chorus);
            CHECK (made.numLayers() == 0 && made.numTakes() == 0, "layers 2.4: a new riff starts empty, like RiffWorks");
            Riff one; Project::addLayer (one, "Only");
            Project::removeLayer (one, 0);
            CHECK (one.numLayers() == 0, "layers 2.4: a riff's last layer can be deleted");
            {   // MIX TO ALL RIFFS: by layer name
                Riff from, to;
                from.names = { "Rhythm", "Lead", "Rhythm" }; from.mix.assign (3, {}); from.takes.assign (3, {});
                from.mix[0].pan = -1; from.mix[1].volume = 0.2f; from.mix[2].pan = 1;
                to.names = { "Lead", "Rhythm", "Rhythm", "Keys", "Rhythm" }; to.mix.assign (5, {}); to.takes.assign (5, {});
                to.mix[3].volume = 0.5f;
                Project::copyMixByName (from, to);
                CHECK (std::abs (to.mix[0].volume - 0.2f) < 1e-6f && to.mix[1].pan == -1 && to.mix[2].pan == 1 && std::abs (to.mix[3].volume - 0.5f) < 1e-6f
                       && to.mix[4].pan == 0 && to.mix.size() == 5, "layers 2.4: MIX TO ALL RIFFS copies by layer name");
            }
            // stems: one per layer name, across riffs where it sits at different places
            p.song = { { verse.id, 1 }, { chorus.id, 1 } };
            const auto names = p.layerNamesInSong();
            CHECK (names.joinIntoString (",") == "Rhythm,Solo,Keys", "layers 2.4: the song's layer names, in order of first use");
            juce::AudioBuffer<float> stem;
            renderOffline (p, p.songSegments(), names.indexOf ("Rhythm"), 48000, stem);
            const int seg = (int) (p.riffSeconds (verse) * 48000);
            CHECK (stem.getMagnitude (0, 1000, 20000) > 0.05f && stem.getMagnitude (0, seg + 1000, 20000) > 0.05f,
                   "layers 2.4: the Rhythm stem has the verse's and the chorus's Rhythm");
            renderOffline (p, p.songSegments(), names.indexOf ("Keys"), 48000, stem);
            CHECK (stem.getMagnitude (0, 0, stem.getNumSamples()) < 1e-4f, "layers 2.4: an empty layer's stem is silent");
            CHECK (p.audioBytes() == 2 * (juce::int64) (2 * 96000 * sizeof (float)), "settings: the song's audio in memory is counted");
            // exports: lossless at the rate the takes were recorded at; 32-bit float WAV; dry stems
            CHECK (p.nativeRate() == 48000.0, "export: the song's own rate (48 kHz takes)");
            p.takes["r1"].sampleRate = p.takes["r2"].sampleRate = 44100.0;
            CHECK (p.nativeRate() == 44100.0 && Project().nativeRate() == 48000.0, "export: 44.1 kHz takes export at 44.1 kHz; no takes, 48 kHz");
            p.takes["r1"].sampleRate = p.takes["r2"].sampleRate = 48000.0;
            {
                auto dry = std::make_shared<juce::AudioBuffer<float>> (1, 96000);
                juce::FloatVectorOperations::fill (dry->getWritePointer (0), 0.4f, 96000);
                p.takes["r1"].dry = dry;   // the verse's Rhythm has a clean guitar; the chorus's doesn't
                const auto d = p.withDryTakes();
                CHECK (d.takes.count ("r1") && ! d.takes.count ("r2") && std::abs (d.takes.at ("r1").audio->getSample (1, 100) - 0.4f) < 1e-6f
                       && d.riffs[0].mix[0].volume == 1.0f, "export: dry stems play the clean guitar at full volume; takes without one are left out");
                juce::AudioBuffer<float> ds;
                renderOffline (d, d.songSegments(), names.indexOf ("Rhythm"), 48000, ds);
                CHECK (ds.getMagnitude (0, 1000, 20000) > 0.3f && ds.getMagnitude (0, seg + 1000, 20000) < 1e-4f, "export: the dry Rhythm stem has the verse's clean guitar");
                p.takes["r1"].dry = nullptr;
            }
            {
                juce::AudioBuffer<float> b (2, 1000);
                for (int i = 0; i < 1000; ++i) { b.setSample (0, i, 1.5f); b.setSample (1, i, -0.123456f); }
                auto wf = dir.getChildFile ("float.wav");
                juce::String werr;
                CHECK (Export::find (Export::Format::wav32) != nullptr && Export::write (b, 44100.0, wf, Export::Format::wav32, werr), "export: 32-bit float WAV writes " + werr);
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (new juce::FileInputStream (wf), true));
                juce::AudioBuffer<float> back (2, 1000);
                if (rd) rd->read (&back, 0, 1000, 0, true, true);
                CHECK (rd && rd->usesFloatingPointData && rd->bitsPerSample == 32 && rd->sampleRate == 44100.0
                       && std::abs (back.getSample (0, 10) - 1.5f) < 1e-6f && std::abs (back.getSample (1, 10) + 0.123456f) < 1e-7f,
                       "export: 32-bit float WAV keeps the samples exactly (even over 0 dB)");
            }
        }
        dir.deleteRecursively();
    }

    // every one of RiffForge's own drum patterns renders
    for (auto& st : DrumPatterns::get().all())
    {
        if (st.source != "riffforge") continue;
        Project q = Project::createDemo();
        q.riffs[0].beatsPerBar = st.beats;
        st.applyTo (q.riffs[0].drums, st.beats);
        juce::AudioBuffer<float> b; renderOffline (q, { q.riffs[0].id }, -1, 48000, b);
        CHECK (peakOf (b) > 0.05f, juce::String ("pattern ") + st.name);
    }
    // 3/4 time
    {
        Project q = Project::createDemo();
        for (auto& r : q.riffs) { r.beatsPerBar = 3; resizePattern (r.drums, 12); }
        juce::AudioBuffer<float> b; renderOffline (q, { q.riffs[0].id }, -1, 48000, b);
        CHECK (std::abs (b.getNumSamples() / 48000.0 - (4 * 3 * 0.5 + 2)) < 0.01, "3/4 riff length");
    }

    // ---- Virtual Drummer kits
    {
        auto loud = [] (const juce::String& kitName, const juce::String& style, float& peak)
        {
            Project q = Project::createDemo();
            q.drumRoom = "dry";   // the kits themselves, without the room
            q.drumKit = kitName;
            auto& r = q.riffs[0];
            r.bars = 4; r.bpm = 120; r.beatsPerBar = 4;
            r.drums.style = style; setPatternFromStyle (r.drums, style, 16);
            r.drums.crashOnStart = true; r.drums.fill = true;
            juce::AudioBuffer<float> b;
            renderOffline (q, { r.id }, -2, 48000, b);
            peak = b.getMagnitude (0, b.getNumSamples());
            double sum = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = 0; i < b.getNumSamples(); ++i) sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
            return (float) juce::Decibels::gainToDecibels (std::sqrt (sum / (b.getNumSamples() * b.getNumChannels())));
        };
        for (auto style : { "Rock", "Funk", "Metal", "Ballad" })
        {
            float pc = 0, pb = 0, pr = 0;
            const float c = loud ("Classic", style, pc), bp = loud ("Black Pearl", style, pb), rz = loud ("Red Zeppelin", style, pr);
            CHECK (std::abs (bp - c) < 2.0f && std::abs (rz - c) < 2.0f && pb < 0.95f && pr < 0.95f,
                   juce::String ("kits: ") + style + " level matches the classic kit (classic " + juce::String (c, 1) + " dB, Black Pearl " + juce::String (bp, 1)
                   + ", Red Zeppelin " + juce::String (rz, 1) + "; peaks " + juce::String (pb, 2) + "/" + juce::String (pr, 2) + ")");
        }

        for (auto name : { "Black Pearl", "Red Zeppelin" })
        {
            const auto* kit = Kits::get (name);
            CHECK (kit != nullptr && kit->regions.size() >= 60, juce::String ("kits: ") + name + " loads (" + juce::String (kit ? (int) kit->regions.size() : 0) + " samples mapped)");
            if (kit == nullptr) continue;
            // every lane sounds, and harder hits use a different (louder) sample
            DrumSynth d; d.prepare (48000); d.setKit (kit);
            bool allSound = true, layered = true; juce::String quiet;
            for (int lane = 0; lane < Lane::count; ++lane)
            {
                float pk[2] = {};
                for (int v = 0; v < 2; ++v)
                {
                    d.reset();
                    std::vector<float> L (24000, 0.0f), R (24000, 0.0f);
                    d.trigger (lane, v == 0 ? 0.3f : 1.0f);
                    d.render (L.data(), R.data(), 24000, 1.0f, 0.0f);
                    for (int i = 0; i < 24000; ++i) pk[v] = juce::jmax (pk[v], std::abs (L[(size_t) i]), std::abs (R[(size_t) i]));
                }
                if (pk[1] < 0.02f) { allSound = false; quiet << laneLabel (lane) << " "; }
                if (pk[1] <= pk[0] * 1.2f) layered = false;
            }
            CHECK (allSound, juce::String ("kits: every drum in ") + name + " plays " + quiet);
            CHECK (layered, juce::String ("kits: ") + name + " hits harder at higher velocity");
            // closed hi-hat chokes a ringing open hi-hat
            auto tail = [&d] (bool choke)
            {
                d.reset();
                std::vector<float> L (48000, 0.0f), R (48000, 0.0f);
                d.trigger (Lane::ohh, 1.0f);
                d.render (L.data(), R.data(), 4800, 1.0f, 0.0f);
                if (choke) d.trigger (Lane::chh, 0.05f);
                d.render (L.data() + 4800, R.data() + 4800, 48000 - 4800, 1.0f, 0.0f);
                double e = 0; for (int i = 24000; i < 48000; ++i) e += (double) L[(size_t) i] * L[(size_t) i];
                return e;
            };
            const double open = tail (false), choked = tail (true);
            CHECK (choked < open * 0.05, juce::String ("kits: closing the hi-hat cuts off the open hi-hat in ") + name);
        }

        // Listening demo (only when asked): each groove on each kit, as one MP3.
        if (auto demoDir = juce::SystemStats::getEnvironmentVariable ("RF_KIT_DEMO", {}); demoDir.isNotEmpty())
        {
            juce::AudioBuffer<float> all (2, 0);
            for (auto style : { "Rock", "Funk", "Half-Time", "Ballad", "Metal" })
                for (auto kitName : { "Classic", "Black Pearl", "Red Zeppelin" })
                {
                    Project q = Project::createDemo();
                    q.drumKit = kitName;
                    auto& r = q.riffs[0];
                    r.bars = 4; r.bpm = juce::String (style) == "Ballad" ? 76 : juce::String (style) == "Metal" ? 150 : 104; r.beatsPerBar = 4;
                    r.drums.style = style; setPatternFromStyle (r.drums, style, 16);
                    r.drums.crashOnStart = true; r.drums.fill = true;
                    juce::AudioBuffer<float> b;
                    renderOffline (q, { r.id }, -2, 44100, b);
                    b.setSize (2, b.getNumSamples() - 44100, true);      // trim most of the tail
                    const int at = all.getNumSamples();
                    all.setSize (2, at + b.getNumSamples() + 22050, true);
                    for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, at, b, ch, 0, b.getNumSamples());
                }
            juce::String e;
            Export::write (all, 44100, juce::File (demoDir).getChildFile ("RiffForge-drum-kits-demo.mp3"), Export::Format::mp3, e);
            std::cout << "DEMO written " << all.getNumSamples() / 44100.0 << " s " << e << "\n";
        }

        // songs made before the sampled kits keep the classic drums; new songs get Black Pearl
        {
            Project fresh = Project::createDefault();
            CHECK (fresh.drumKit == "Black Pearl", "kits: new songs start with the Black Pearl kit");
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_kit.riffforge");
            juce::String err;
            fresh.drumKit = "Red Zeppelin"; saveProjectFile (fresh, f, err);
            Project back; loadProjectFile (back, f, err);
            CHECK (back.drumKit == "Red Zeppelin", "kits: the chosen kit is saved with the song");
            // a 1.7 file: save, then strip the field the way older versions wrote it
            Project v17 = Project::createDemo();
            auto f17 = f.getSiblingFile ("rf_kit17.riffforge");
            saveProjectFile (v17, f17, err);
            {
                juce::ZipFile z (f17);
                std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (z.getIndexOfFileName ("project.json")));
                auto json = juce::JSON::parse (in->readEntireStreamAsString());
                if (auto* o = json.getDynamicObject()) o->removeProperty ("drumKit");
                juce::ZipFile::Builder zb;
                auto tmpJson = f.getSiblingFile ("project.json"); tmpJson.replaceWithText (juce::JSON::toString (json));
                zb.addFile (tmpJson, 9, "project.json");
                f17.deleteFile(); juce::FileOutputStream out (f17); zb.writeToStream (out, nullptr);
            }
            Project old; loadProjectFile (old, f17, err);
            CHECK (old.drumKit == "Classic", "kits: older songs keep the classic drums");
        }

        // the kit reader: note names, paths with spaces, choke groups
        {
            const juce::String sfz = "<group> key=c4 group=1\n<region> sample=My Samples/a b.wav lovel=1 hivel=64\n"
                                     "<region> hivel=127 lovel=65 sample=x.wav\n<group> lokey=40 hikey=41 off_by=1 pan=-50 // comment\n<region> sample=y.wav\n";
            juce::StringArray seen;
            auto kit = SampleKit::fromSfz (sfz, [&seen] (const juce::String& path) { seen.add (path); auto k = std::make_unique<KitSample>(); k->data.assign (10, 1); return k; });
            CHECK (kit->regions.size() == 3 && kit->regions[0].lokey == 60 && kit->regions[0].hivel == 64 && kit->regions[1].lovel == 65
                   && kit->regions[2].lokey == 40 && kit->regions[2].hikey == 41 && kit->regions[2].offBy == 1 && std::abs (kit->regions[2].pan + 0.5f) < 1e-6f
                   && seen.contains ("My Samples/a b.wav"), "kits: SFZ maps are read correctly");
        }
    }

    // ---------------------------------------------------------------- downloadable kits (sfizz)
    {
        // catalogue: six kits, each either a GitHub download pinned to a commit or one of RiffForge's
        // own "drum-kits" release files with its SHA-256; credits and licences; no clash with built-ins
        {
            const auto& cat = KitLibrary::catalogue();
            bool ok = cat.size() == 6;
            juce::StringArray ids;
            for (auto& k : cat)
            {
                const auto commit = k.url.fromLastOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (".zip", false, false);
                const bool pinned = commit.length() == 40 && commit.containsOnly ("0123456789abcdef");
                const bool released = k.url.startsWith ("https://github.com/WebDevHero2010/RiffForge/releases/download/drum-kits/")
                                      && k.sha256.length() == 64 && k.sha256.containsOnly ("0123456789abcdef");
                ok = ok && k.url.startsWith ("https://github.com/") && k.url.endsWith (".zip") && (pinned || released)
                     && k.homepage.startsWith ("https://") && k.licence.startsWith ("CC BY") && k.licenceUrl.startsWith ("https://creativecommons.org/")
                     && k.credit.isNotEmpty() && k.shortCredit.isNotEmpty() && k.sfzName.endsWith (".sfz") && k.downloadBytes > 20'000'000
                     && ! Kits::names().contains (k.id) && ! ids.contains (k.id);
                ids.add (k.id);
            }
            CHECK (ok && KitLibrary::find ("Salamander Drumkit") != nullptr && KitLibrary::find ("Crocell Kit") != nullptr && KitLibrary::find ("The Aasimonster") != nullptr && KitLibrary::find ("Black Pearl") == nullptr,
                   "kit downloads: catalogue lists six pinned or checksummed, credited kits (" + ids.joinIntoString (", ") + ")");
        }

        // A tiny SFZ kit in the style of the real ones: #define, #include, default_path with
        // backslashes, round robins, hi-hat choke groups.
        auto work = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_sfzkit_test");
        work.deleteRecursively();
        auto src = work.getChildFile ("src/Some-Repo-0123/Stereo");
        src.getChildFile ("Samples").createDirectory();
        auto writeTone = [] (const juce::File& f, float hz, float seconds, float level)
        {
            const int n = (int) (seconds * 48000);
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = level * std::sin (6.2831853f * hz * i / 48000.0f) * std::exp (-4.0f * i / (float) n);
                b.setSample (0, i, v); b.setSample (1, i, v);
            }
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (b, 0, n);
        };
        writeTone (src.getChildFile ("Samples/kick1.wav"), 60, 0.5f, 0.8f);
        writeTone (src.getChildFile ("Samples/kick2.wav"), 70, 0.5f, 0.8f);
        writeTone (src.getChildFile ("Samples/snare.wav"), 200, 0.4f, 0.7f);
        writeTone (src.getChildFile ("Samples/hat.wav"), 3000, 2.0f, 0.4f);
        writeTone (src.getChildFile ("Samples/tom.wav"), 120, 0.6f, 0.6f);
        writeTone (src.getChildFile ("Samples/cym.wav"), 5000, 3.0f, 0.4f);
        src.getChildFile ("hats.sfzh").replaceWithText ("<group> key=$HHC group=7 off_by=8\n<region> sample=hat.wav\n"
                                                        "<group> key=$HHO group=8 off_by=7\n<region> sample=hat.wav\n");
        src.getChildFile ("Test Kit.sfz").replaceWithText (
            "#define $HHC 42\n#define $HHO 46\n<control> default_path=Samples\\\n"
            "<group> key=36 seq_length=2\n<region> seq_position=1 sample=kick1.wav\n<region> seq_position=2 sample=kick2.wav\n"
            "<group> key=38\n<region> sample=snare.wav\n#include \"hats.sfzh\"\n"
            "<group> sample=tom.wav\n<region> key=41\n<region> key=45\n<region> key=48\n<group> lokey=49 hikey=59\n<region> sample=cym.wav\n");

        KitLaneMap map;
        {
            SfzKitPlayer pl; juce::String err;
            const bool ok = pl.load (src.getChildFile ("Test Kit.sfz"), map, err);
            CHECK (ok && pl.numRegions() == 9, "kit downloads: sfizz reads #define, #include and default_path (" + juce::String (pl.numRegions()) + " regions) " + err);
            pl.prepare (48000, 512); pl.setOffline (true);
            auto hit = [&pl] (int lane, std::vector<float>& L)
            {
                std::vector<float> R (L.size(), 0.0f);
                std::fill (L.begin(), L.end(), 0.0f);
                pl.trigger (lane, 110, 0.0f, 0);
                pl.render (L.data(), R.data(), (int) L.size(), 1.0f);
            };
            std::vector<float> a (9600), b (9600);
            hit (Lane::kick, a); hit (Lane::kick, b);
            float pa = 0, diff = 0;
            for (size_t i = 0; i < a.size(); ++i) { pa = juce::jmax (pa, std::abs (a[i])); diff = juce::jmax (diff, std::abs (a[i] - b[i])); }
            CHECK (pa > 0.05f && diff > 0.05f, "kit downloads: the kit plays, and repeated hits take turns between samples (peak "
                   + juce::String (pa, 2) + ", difference " + juce::String (diff, 2) + ")");
            // the closed hi-hat chokes the open one
            auto tail = [&pl] (bool choke)
            {
                pl.silence();
                std::vector<float> L (48000, 0.0f), R (48000, 0.0f);
                pl.render (L.data(), R.data(), 4800, 1.0f);
                std::fill (L.begin(), L.end(), 0.0f);
                pl.trigger (Lane::ohh, 110, 0.0f, 0);
                pl.render (L.data(), R.data(), 4800, 1.0f);
                if (choke) pl.trigger (Lane::chh, 1, 0.0f, 0);
                pl.render (L.data() + 4800, R.data() + 4800, 48000 - 4800, 1.0f);
                double e = 0; for (int i = 24000; i < 48000; ++i) e += (double) L[(size_t) i] * L[(size_t) i];
                return e;
            };
            const double open = tail (false), choked = tail (true);
            CHECK (open > 1.0 && choked < open * 0.05, "kit downloads: closing the hi-hat cuts off the open hi-hat (" + juce::String (open, 2) + " -> " + juce::String (choked, 4) + ")");
        }

        // Install from a zip laid out like GitHub's (repository folder first), use it in a song,
        // then delete it and fall back to Black Pearl.
        auto root = work.getChildFile ("Kits");
        auto& lib = KitLibrary::get();
        lib.setRoot (root);
        {
            auto z = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_sum_test.zip");
            z.replaceWithText ("pretend kit");
            DownloadableKit d; d.sha256 = juce::SHA256 (z).toHexString();
            const bool good = KitLibrary::checksumMatches (d, z);
            z.appendText ("!");
            const bool tampered = KitLibrary::checksumMatches (d, z);
            DownloadableKit pinned;   // a commit-pinned kit has no checksum
            CHECK (good && ! tampered && KitLibrary::checksumMatches (pinned, z), "kit downloads: a release kit's zip must match its SHA-256");
            z.deleteFile();
        }
        DownloadableKit def = KitLibrary::catalogue()[0];
        def.sfzName = "Test Kit.sfz";
        auto zip = work.getChildFile ("kit.zip");
        {
            juce::ZipFile::Builder zb;
            for (auto& f : work.getChildFile ("src").findChildFiles (juce::File::findFiles, true))
                zb.addFile (f, 0, f.getRelativePathFrom (work.getChildFile ("src")).replaceCharacter ('\\', '/'));
            juce::FileOutputStream out (zip); zb.writeToStream (out, nullptr);
        }
        juce::String err;
        int steps = 0;
        const bool installed = lib.installFromZip (def, zip, err, [&steps] (double) { ++steps; return true; });
        CHECK (installed && lib.isInstalled (def.id) && lib.sfzFile (def.id).existsAsFile() && lib.status (def.id).bytesOnDisk > 100'000 && steps > 0,
               "kit downloads: a downloaded kit unpacks and registers (" + lib.sfzFile (def.id).getRelativePathFrom (root) + ") " + err);
        lib.setRoot (root);
        CHECK (lib.isInstalled (def.id) && ! root.getChildFile (def.id + ".unpacking").exists(), "kit downloads: installed kits are found again next launch");

        auto songWith = [] (const juce::String& kitName)
        {
            Project q = Project::createDemo();
            q.drumKit = kitName;
            auto& r = q.riffs[0];
            r.bars = 1; r.bpm = 120; r.beatsPerBar = 4;
            resizePattern (r.drums, 16);
            for (auto& lane : r.drums.pattern) std::fill (lane.begin(), lane.end(), (uint8_t) 0);
            r.drums.pattern[Lane::kick][0] = 2; r.drums.pattern[Lane::snare][4] = 2; r.drums.pattern[Lane::chh][2] = 2;
            r.drums.crashOnStart = false; r.drums.fill = false; r.drums.swing = 0;
            juce::AudioBuffer<float> b;
            renderOffline (q, { r.id }, -2, 48000, b);
            return b;
        };
        auto same = [] (const juce::AudioBuffer<float>& x, const juce::AudioBuffer<float>& y)
        {
            if (x.getNumSamples() != y.getNumSamples()) return false;
            for (int i = 0; i < x.getNumSamples(); ++i) if (std::abs (x.getSample (0, i) - y.getSample (0, i)) > 1e-4f) return false;
            return true;
        };
        const auto pearl = songWith ("Black Pearl");
        const auto withKit = songWith (def.id);
        CHECK (peakOf (withKit) > 0.02f && ! same (withKit, pearl), "kit downloads: songs export with a downloaded kit (peak " + juce::String (peakOf (withKit), 2) + ")");

        // live playback: the kit loads in the background, then plays through the audio callback
        {
            AudioEngine eng;
            FakeDevice dev;
            Project q = Project::createDemo();
            q.countInBars = 0; q.metronome = false; q.drumKit = def.id;
            auto& r = q.riffs[0];
            r.bars = 1; resizePattern (r.drums, 16);
            for (auto& lane : r.drums.pattern) std::fill (lane.begin(), lane.end(), (uint8_t) 0);
            r.drums.pattern[Lane::kick][0] = 2; r.drums.crashOnStart = false; r.drums.fill = false;
            juce::StringArray msgs;
            eng.onKitMessage = [&msgs] (const juce::String& m) { msgs.add (m); };
            eng.setProject (&q);
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            for (int i = 0; i < 200 && eng.isKitLoading(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            eng.play (PlayMode::loop, r.id);
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            inBuf.clear();
            float pk = 0;
            for (int blk = 0; blk < 60; ++blk)
            {
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                pk = juce::jmax (pk, outBuf.getMagnitude (0, 256));
            }
            eng.stop();
            CHECK (! eng.isKitLoading() && pk > 0.02f && msgs.joinIntoString ("|").contains ("ready"),
                   "kit downloads: a downloaded kit loads in the background and plays live (peak " + juce::String (pk, 2) + "; " + msgs.joinIntoString (" / ") + ")");
            eng.audioDeviceStopped();
            eng.releaseKit (def.id);
        }

        juce::String rmErr;
        const bool removed = lib.remove (def.id, rmErr);
        CHECK (removed && ! lib.isInstalled (def.id) && ! root.getChildFile (def.id).exists(), "kit downloads: deleting a kit removes its files " + rmErr);
        CHECK (same (songWith (def.id), pearl), "kit downloads: a song whose kit isn't installed plays Black Pearl");

        // a zip without the kit file is refused and leaves nothing behind
        def.sfzName = "Missing.sfz";
        CHECK (! lib.installFromZip (def, zip, err) && ! lib.isInstalled (def.id) && root.getChildFile (def.id).exists() == false
               && ! root.getChildFile (def.id + ".unpacking").exists(), "kit downloads: a download without the kit is refused (" + err + ")");
        // a zip that tries to write outside the kit folder is refused
        {
            auto evil = work.getChildFile ("evil.zip");
            auto payload = work.getChildFile ("payload.txt"); payload.replaceWithText ("x");
            juce::ZipFile::Builder zb;
            zb.addFile (payload, 0, "repo-1/../../escaped.txt");
            zb.addFile (src.getChildFile ("Test Kit.sfz"), 0, "repo-1/Test Kit.sfz");
            { juce::FileOutputStream out (evil); zb.writeToStream (out, nullptr); }
            def.sfzName = "Test Kit.sfz";
            juce::String e2;
            CHECK (! lib.installFromZip (def, evil, e2) && ! root.getParentDirectory().getChildFile ("escaped.txt").exists()
                   && ! work.getChildFile ("escaped.txt").exists() && ! lib.isInstalled (def.id), "kit downloads: unsafe file names in a download are refused (" + e2 + ")");
        }
        lib.setRoot ({});
        work.deleteRecursively();
    }

    // The whole download path against GitHub (CI only: RF_LIVE_KIT_DOWNLOAD=1). Network trouble
    // is reported but doesn't fail the run; a download that arrives but won't install or play does.
    if (juce::SystemStats::getEnvironmentVariable ("RF_LIVE_KIT_DOWNLOAD", {}) == "1")
    {
        auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_live_kits");
        root.deleteRecursively();
        auto& lib = KitLibrary::get();
        lib.setRoot (root);
        const juce::String id = "Salamander Drumkit";
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        lib.download (id);
        while (true)
        {
            const auto st = lib.status (id).state;
            if (st != KitLibrary::State::downloading && st != KitLibrary::State::unpacking) break;
            if (juce::Time::getMillisecondCounterHiRes() - t0 > 20 * 60 * 1000.0) { lib.cancel (id); break; }
            juce::Thread::sleep (250);
        }
        const auto st = lib.status (id);
        const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        if (st.state != KitLibrary::State::installed && (st.message.startsWith ("Couldn't reach") || st.message.contains ("interrupted")
                                                          || st.message.contains ("timed out") || st.state == KitLibrary::State::notInstalled))
            std::cout << "SKIP  kit downloads: couldn't download from GitHub (" << st.message << ")\n";
        else
        {
            CHECK (st.state == KitLibrary::State::installed, "kit downloads: the " + id + " downloads from GitHub and installs in "
                   + juce::String (secs, 0) + " s (" + KitLibrary::sizeText (st.bytesOnDisk) + ") " + st.message);
            SfzKitPlayer pl; juce::String err;
            CHECK (pl.load (lib.sfzFile (id), KitLibrary::find (id)->map, err) && pl.numRegions() == 535,
                   "kit downloads: the downloaded " + id + " plays (" + juce::String (pl.numRegions()) + " regions) " + err);
            juce::String rmErr;
            CHECK (lib.remove (id, rmErr) && ! root.getChildFile (id).exists(), "kit downloads: the downloaded kit deletes " + rmErr);
        }
        lib.setRoot ({});
        root.deleteRecursively();
    }

    // Real downloadable kits (only when asked): RF_KIT_PROBE=<folder holding the kits' git checkouts>.
    // Prints what every note plays, checks the lane map, and compares levels with Classic.
    if (auto probeDir = juce::SystemStats::getEnvironmentVariable ("RF_KIT_PROBE", {}); probeDir.isNotEmpty())
    {
        auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_kit_probe");
        root.deleteRecursively(); root.createDirectory();
        const std::map<juce::String, juce::String> repos { { "Muldjord Kit", "DrumGizmo.MuldjordKit" }, { "Salamander Drumkit", "salamander-drumkit" }, { "DRS Kit", "DrumGizmo.DRSKit" },
                                                           { "Black Freitag Kit", "Black-Freitag-Kit" }, { "Crocell Kit", "Crocell-Kit" }, { "The Aasimonster", "The-Aasimonster-2.1" } };
        for (auto& k : KitLibrary::catalogue())
        {
            if (! repos.count (k.id) || ! juce::File (probeDir).getChildFile (repos.at (k.id)).isDirectory()) { std::cout << "PROBE " << k.id << ": not here, skipped\n"; continue; }
            auto repo = juce::File (probeDir).getChildFile (repos.at (k.id));
            juce::File sfz;
            for (auto& f : repo.findChildFiles (juce::File::findFiles, true, k.sfzName))
                if (sfz == juce::File() || f.getFullPathName().length() < sfz.getFullPathName().length()) sfz = f;
            if (auto z = juce::File (probeDir).getChildFile (repos.at (k.id) + ".zip"); z.existsAsFile())
            {   // a real download, as GitHub serves it
                KitLibrary::get().setRoot (root);
                juce::String zerr;
                const auto t1 = juce::Time::getMillisecondCounterHiRes();
                const bool inst = KitLibrary::get().installFromZip (k, z, zerr);
                CHECK (inst && KitLibrary::get().isInstalled (k.id), "kit probe: " + k.id + " installs from its zip in "
                       + juce::String ((juce::Time::getMillisecondCounterHiRes() - t1) / 1000.0, 1) + " s (" + KitLibrary::sizeText (KitLibrary::get().status (k.id).bytesOnDisk) + ") " + zerr);
                SfzKitPlayer zp; juce::String lerr;
                CHECK (zp.load (KitLibrary::get().sfzFile (k.id), k.map, lerr) && zp.numRegions() > 100, "kit probe: the installed " + k.id + " loads (" + juce::String (zp.numRegions()) + " regions)");
                juce::String rerr;
                CHECK (KitLibrary::get().remove (k.id, rerr), "kit probe: the installed " + k.id + " deletes");
            }
            if (k.fixFrom.isNotEmpty())
            {
                auto fixed = sfz.getSiblingFile ("_probe_" + sfz.getFileName());
                fixed.replaceWithText (sfz.loadFileAsString().replace (k.fixFrom, k.fixTo), false, false, nullptr);
                sfz = fixed;
            }
            auto dest = root.getChildFile (k.id);
            repo.createSymbolicLink (dest, true);
            auto* o = new juce::DynamicObject(); o->setProperty ("sfz", sfz.getRelativePathFrom (repo)); o->setProperty ("bytes", 1);
            dest.getChildFile ("riffforge-kit.json").replaceWithText (juce::JSON::toString (juce::var (o)));

            SfzKitPlayer pl; juce::String err;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const bool ok = pl.load (sfz, k.map, err);
            std::cout << "PROBE " << k.id << ": " << (ok ? "loaded" : err) << " " << pl.numRegions() << " regions in "
                      << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) << " s\n";
            pl.prepare (48000, 512); pl.setOffline (true);
            for (int note = 35; note <= 60; ++note)
            {
                // trigger the raw note through a lane slot: temporarily map kick to it
                KitLaneMap m = k.map; m.kick = note;
                SfzKitPlayer one; one.load (sfz, m, err); one.prepare (48000, 512); one.setOffline (true);
                std::vector<float> L (72000, 0.0f), R (72000, 0.0f);
                one.trigger (Lane::kick, 100, 0.0f, 0);
                one.render (L.data(), R.data(), 512, 1.0f);
                const int voices = one.numActiveVoices();
                one.render (L.data() + 512, R.data() + 512, 72000 - 512, 1.0f);
                float pk = 0; double e1 = 0, e2 = 0;
                for (int i = 0; i < 72000; ++i) { pk = juce::jmax (pk, std::abs (L[(size_t) i]), std::abs (R[(size_t) i])); if (i < 4800) e1 += (double) L[(size_t) i] * L[(size_t) i]; else if (i > 24000) e2 += (double) L[(size_t) i] * L[(size_t) i]; }
                if (pk > 0.001f) std::cout << "  note " << note << " peak " << juce::String (pk, 3) << " voices " << voices
                                           << " body " << juce::String (juce::Decibels::gainToDecibels ((float) std::sqrt (e1 / 4800) + 1e-9f), 1)
                                           << " dB tail " << juce::String (juce::Decibels::gainToDecibels ((float) std::sqrt (e2 / 48000) + 1e-9f), 1) << " dB\n";
            }
        }
        KitLibrary::get().setRoot (root);
        auto loud = [] (const juce::String& kitName, const char* style, float& peak, double& secs)
        {
            Project q = Project::createDemo();
            q.drumKit = kitName;
            auto& r = q.riffs[0];
            r.bars = 4; r.bpm = 110; r.beatsPerBar = 4;
            r.drums.style = style; setPatternFromStyle (r.drums, style, 16);
            r.drums.crashOnStart = true; r.drums.fill = true;
            juce::AudioBuffer<float> b;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            renderOffline (q, { r.id }, -2, 48000, b);
            secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            peak = b.getMagnitude (0, b.getNumSamples());
            double sum = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = 0; i < b.getNumSamples(); ++i) sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
            return (float) juce::Decibels::gainToDecibels (std::sqrt (sum / (b.getNumSamples() * b.getNumChannels())));
        };
        for (auto style : { "Rock", "Metal", "Ballad" })
        {
            float pk = 0; double secs = 0;
            const float c = loud ("Classic", style, pk, secs);
            std::cout << "LEVEL " << style << " Classic " << juce::String (c, 1) << " dB";
            for (auto& k : KitLibrary::catalogue())
            {
                const float l = loud (k.id, style, pk, secs);
                std::cout << " | " << k.id << " " << juce::String (l, 1) << " dB (peak " << juce::String (pk, 2) << ", " << juce::String (secs, 1) << " s)";
            }
            std::cout << "\n";
        }
        if (auto demoDir = juce::SystemStats::getEnvironmentVariable ("RF_KIT_DEMO", {}); demoDir.isNotEmpty())
        {
            juce::AudioBuffer<float> all (2, 0);
            for (auto style : { "Rock", "Funk", "Half-Time", "Ballad", "Metal" })
                for (auto kitName : { "Black Pearl", "Black Freitag Kit", "Crocell Kit", "The Aasimonster" })
                {
                    Project q = Project::createDemo();
                    q.drumKit = kitName;
                    auto& r = q.riffs[0];
                    r.bars = 4; r.bpm = juce::String (style) == "Ballad" ? 76 : juce::String (style) == "Metal" ? 150 : 104; r.beatsPerBar = 4;
                    r.drums.style = style; setPatternFromStyle (r.drums, style, 16);
                    r.drums.crashOnStart = true; r.drums.fill = true;
                    juce::AudioBuffer<float> b;
                    renderOffline (q, { r.id }, -2, 44100, b);
                    b.setSize (2, b.getNumSamples() - 44100, true);
                    const int at = all.getNumSamples();
                    all.setSize (2, at + b.getNumSamples() + 22050, true);
                    for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, at, b, ch, 0, b.getNumSamples());
                }
            juce::String e;
            Export::write (all, 44100, juce::File (demoDir).getChildFile ("RiffForge-downloadable-kits-demo.mp3"), Export::Format::mp3, e);
            std::cout << "DEMO written " << all.getNumSamples() / 44100.0 << " s " << e << "\n";
        }
        KitLibrary::get().setRoot ({});
        for (auto& k : KitLibrary::catalogue())
        {
            root.getChildFile (k.id).getChildFile ("riffforge-kit.json").deleteFile();
            for (auto& f : root.getChildFile (k.id).findChildFiles (juce::File::findFiles, true, "_probe_*")) f.deleteFile();
            root.getChildFile (k.id).deleteFile();     // the link only
        }
        root.deleteRecursively();
    }

    // each riff has its own tempo and time signature
    {
        Project q = Project::createDemo();
        auto& verse = q.riffs[0]; auto& chorus = q.riffs[1];
        verse.bpm = 120; verse.beatsPerBar = 4; verse.bars = 4;        // 4 bars of 4/4 at 120 = 8 s
        chorus.bpm = 150; chorus.beatsPerBar = 3; chorus.bars = 2;     // 2 bars of 3/4 at 150 = 2.4 s
        for (auto* r : { &verse, &chorus })
        {
            resizePattern (r->drums, r->beatsPerBar * 4);
            for (auto& lane : r->drums.pattern) std::fill (lane.begin(), lane.end(), (uint8_t) 0);
            r->drums.pattern[Lane::kick][0] = 2;                     // one kick at the top of every bar
            r->drums.crashOnStart = false; r->drums.fill = false; r->drums.songFills = false; r->drums.swing = 0;
        }
        CHECK (std::abs (q.riffSeconds (verse) - 8.0) < 1e-9 && std::abs (q.riffSeconds (chorus) - 2.4) < 1e-9, "riff lengths use each riff's own tempo and metre");
        juce::AudioBuffer<float> b;
        renderOffline (q, { verse.id, chorus.id }, -2, 48000, b);
        CHECK (std::abs (b.getNumSamples() / 48000.0 - (8.0 + 2.4 + 2.0)) < 0.01, "song of mixed tempos has the right length (" + juce::String (b.getNumSamples() / 48000.0, 2) + " s)");
        auto hitAt = [&b] (double sec)
        {
            const int i0 = (int) (sec * 48000), i1 = i0 + (int) (0.03 * 48000), j0 = i0 - (int) (0.05 * 48000), j1 = i0 - (int) (0.004 * 48000);
            float after = 0, before = 0;
            for (int i = i0; i < i1 && i < b.getNumSamples(); ++i) after = juce::jmax (after, std::abs (b.getSample (0, i)));
            for (int i = juce::jmax (0, j0); i < j1; ++i) before = juce::jmax (before, std::abs (b.getSample (0, i)));
            return after > 0.05f && after > before * 3.0f;
        };
        bool all = true; juce::String missed;
        for (double tsec : { 0.0, 2.0, 4.0, 6.0, 8.0, 9.2 }) if (tsec > 0 && ! hitAt (tsec)) { all = false; missed << tsec << " "; }
        CHECK (all, "drum hits land on each riff's own bar lines (4/4 @120 then 3/4 @150) " + missed);
        CHECK (! hitAt (8.0 + 1.5) && ! hitAt (10.0), "no hits where a 4/4 or 120 BPM bar would have been");

        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_tempo.riffforge");
        juce::String err; saveProjectFile (q, f, err);
        Project r2; loadProjectFile (r2, f, err);
        CHECK (r2.riffs[0].bpm == 120 && r2.riffs[0].beatsPerBar == 4 && r2.riffs[1].bpm == 150 && r2.riffs[1].beatsPerBar == 3
               && r2.riffs[1].drums.length() == 12, "each riff's tempo and time signature save and load");
    }

    // 2.4.0: an export's render tells how far along it is, and can be stopped
    {
        Project q = Project::createDemo();
        std::vector<double> seen;
        juce::AudioBuffer<float> b;
        const bool whole = renderOffline (q, q.songSegments(), -1, 22050, b, nullptr, [&seen] (double f) { seen.push_back (f); return true; });
        bool rising = whole && seen.size() > 1 && std::abs (seen.back() - 1.0) < 1e-9;
        for (size_t i = 1; i < seen.size(); ++i) rising = rising && seen[i] > seen[i - 1];
        CHECK (rising, "export progress: rises to 1 as the song renders (" + juce::String ((int) seen.size()) + " updates)");
        int calls = 0;
        const bool stopped = ! renderOffline (q, q.songSegments(), -1, 22050, b, nullptr, [&calls] (double) { return ++calls < 2; });
        CHECK (stopped && calls == 2, "export progress: Cancel stops the render part-way");
    }

    // 2.4.0: tempos to 0.01 BPM
    {
        CHECK (Project::clampBpm (117.504) == 117.5 && Project::clampBpm (93.256) == 93.26 && Project::clampBpm (20) == 40 && Project::clampBpm (999) == 300,
               "fractional tempo: kept to 0.01 BPM between 40 and 300");
        CHECK (Project::bpmText (120) == "120" && Project::bpmText (117.5) == "117.5" && Project::bpmText (93.25) == "93.25",
               "fractional tempo: shown without trailing zeros (" + Project::bpmText (117.5) + ")");
        Project q = Project::createDemo();
        q.riffs[0].bpm = 117.25; q.riffs[0].beatsPerBar = 4; q.riffs[0].bars = 4;
        q.riffs[1].bpm = 120;
        CHECK (std::abs (q.riffSeconds (q.riffs[0]) - 4 * 4 * 60.0 / 117.25) < 1e-9, "fractional tempo: the riff's length follows it exactly");
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_fractempo.riffforge");
        juce::String err; saveProjectFile (q, f, err);
        Project r2; loadProjectFile (r2, f, err);
        CHECK (r2.riffs[0].bpm == 117.25 && r2.riffs[1].bpm == 120, "fractional tempo: saves and loads");
        juce::String saved;   // (the song file is a zip; its project.json holds the tempos)
        {
            juce::ZipFile z (f);
            if (auto* e = z.getEntry ("project.json"))
                if (std::unique_ptr<juce::InputStream> s { z.createStreamForEntry (*e) }) saved = s->readEntireStreamAsString();
        }
        CHECK (saved.contains ("117.25") && saved.contains ("120") && ! saved.contains ("120.0"), "fractional tempo: a whole tempo is still saved as a whole number");
        juce::AudioBuffer<float> b;
        renderOffline (q, { q.riffs[0].id }, -2, 48000, b);
        CHECK (std::abs (b.getNumSamples() - (4 * 4 * 60.0 / 117.25 + 2.0) * 48000) < 48, "fractional tempo: plays and exports at its exact length");
        const auto segs = std::vector<juce::String> { q.riffs[0].id };
        const auto mf = SongMidi::drums (q, segs);
        double tempoSecs = 0;
        if (mf.getNumTracks() > 0) for (auto* e : *mf.getTrack (0)) if (e->message.isTempoMetaEvent()) { tempoSecs = e->message.getTempoSecondsPerQuarterNote(); break; }
        CHECK (std::abs (60.0 / tempoSecs - 117.25) < 0.001, "fractional tempo: the drum MIDI file has it exactly (" + juce::String (60.0 / juce::jmax (1e-9, tempoSecs), 3) + ")");
    }

    // amp rack: every preset processes a guitar-ish signal without blowing up
    for (auto& [name, settings] : factoryPresets())
    {
        AmpRackProcessor rack;
        rack.setSettings (settings);
        rack.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        float pk = 0; bool finite = true;
        for (int blk = 0; blk < 200; ++blk)
        {
            for (int i = 0; i < 512; ++i) { float v = 0.2f * std::sin (2 * 3.14159f * 82.4f * (blk * 512 + i) / 48000.f) * std::exp (-((blk * 512 + i) % 48000) / 20000.f); b.setSample (0, i, v); b.setSample (1, i, v); }
            rack.processBlock (b, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { float v = b.getSample (c, i); finite &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
        }
        CHECK (finite && pk > 0.05f && pk <= 1.0f, "preset " + name + " peak " + juce::String (pk, 2));
    }

    // save / load round trip
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_test.riffforge");
    juce::String err;
    p.plugins.push_back ({ "<PLUGIN name=\"Fake\"/>", "Fake Plugin", "AAAA", true });
    p.riffs[1].rack.amp.gain = 8.5f; p.riffs[1].mix[1].pan = -0.6f; p.riffs[1].drumVolume = 0.35f;
    CHECK (saveProjectFile (p, f, err), "save project " + err);
    Project q;
    CHECK (loadProjectFile (q, f, err), "load project " + err);
    CHECK (q.riffs.size() == p.riffs.size() && q.song.size() == p.song.size(), "riffs + song restored");
    CHECK (q.takes.count ("take1") && std::abs (q.takes["take1"].audio->getSample (0, 1000) - buf->getSample (0, 1000)) < 1.0e-4f, "take audio restored (FLAC 24-bit)");
    CHECK (q.takes["take1"].sampleRate == takeSr, "take sample rate restored");
    CHECK (q.plugins.size() == 1 && q.plugins[0].bypassed, "plugin slot state restored");
    CHECK (q.riffs[0].rack.amp.model == p.riffs[0].rack.amp.model && q.riffs[1].rack.amp.gain == p.riffs[1].rack.amp.gain
           && q.riffs[1].mix[1].pan == p.riffs[1].mix[1].pan && q.riffs[1].drumVolume == p.riffs[1].drumVolume, "each riff's mix and tone restored");
    CHECK (q.riffs[1].drums.style == "Hard Rock" && q.riffs[1].drums.pattern[Lane::kick] == p.riffs[1].drums.pattern[Lane::kick], "drum pattern restored");

    // a take shared by two layers / riffs (layer copy) is stored once and restored in both places
    {
        Project c = p;
        c.riffs[0].takes[3] = "take1";
        c.riffs[1].takes[0] = "take1";
        auto cf = f.getSiblingFile ("rf_copy.riffforge");
        saveProjectFile (c, cf, err);
        juce::ZipFile z (cf);
        int flacs = 0;
        for (int i = 0; i < z.getNumEntries(); ++i) flacs += z.getEntry (i)->filename.endsWith (".flac");
        Project cb; loadProjectFile (cb, cf, err);
        CHECK (flacs == 1 && cb.riffs[0].takes[3] == "take1" && cb.riffs[1].takes[0] == "take1" && cb.takes.size() == 1,
               "copied layer shares one stored take");
        juce::AudioBuffer<float> both; renderOffline (cb, { cb.riffs[0].id }, 3, 48000, both);
        CHECK (peakOf (both) > 0.2f, "copied layer plays on its new track");
    }

    // share-riff (subset) file
    juce::StringArray only { p.riffs[0].id };
    auto f2 = f.getSiblingFile ("rf_share.riffforge");
    saveProjectFile (p, f2, err, &only);
    Project s; loadProjectFile (s, f2, err);
    CHECK (s.riffs.size() == 1 && s.takes.size() == 1, "share-riff file holds one riff + its take");

    // legacy Electron JSON file
    {
        juce::String json = R"({"format":"riffforge","version":1,"name":"Old Song","bpm":100,"beatsPerBar":4,
            "tracks":[{"name":"Gtr","volume":0.5,"pan":0,"mute":false,"solo":false}],
            "drumBus":{"volume":0.7,"mute":false},
            "riffs":[{"id":"abc","name":"Intro","bars":2,"drums":{"enabled":true,"style":"Funk","swing":0.25,"unit":16,"crashOnStart":true,"fill":false,
              "pattern":{"kick":[1,0,0,1,0,0,1,0,0,0,1,0,0,1,0,0]}},"takes":["t1",null,null,null,null,null,null,null]}],
            "song":[{"riffId":"abc","repeats":2}],
            "rack":{"amp":{"model":"lead","gain":6}},
            "takeData":{"t1":{"sampleRate":48000,"pcm16":"AAD/fwCA"}}})";
        auto lf = f.getSiblingFile ("rf_legacy.riffforge");
        lf.replaceWithText (json);
        Project l;
        CHECK (loadProjectFile (l, lf, err), "load Electron-version file " + err);
        CHECK (l.name == "Old Song" && l.bpm == 100 && l.riffs.size() == 1 && l.riffs[0].rack.amp.model == "lead", "legacy fields");
        CHECK (l.riffs[0].bpm == 100 && l.riffs[0].beatsPerBar == 4, "older files: riffs take the song's tempo and time signature");
        CHECK (l.takes.count ("t1") && l.takes["t1"].audio->getNumSamples() == 3 && l.takes["t1"].audio->getSample (0, 1) > 0.99f, "legacy take decoded");
    }

    // songs from before 1.8.8: the song-wide mix, drum lane and tone go to every riff
    {
        Project o = Project::createDemo();
        auto of = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_187.riffforge");
        juce::String e;
        saveProjectFile (o, of, e);
        juce::var json;
        {
            juce::ZipFile z (of);
            std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (z.getIndexOfFileName ("project.json")));
            json = juce::JSON::parse (in->readEntireStreamAsString());
        }
        if (auto* tr = json["tracks"].getArray()) (*tr)[1].getDynamicObject()->setProperty ("pan", 0.7);
        json["drumBus"].getDynamicObject()->setProperty ("volume", 0.4);
        json["rack"].getDynamicObject()->setProperty ("amp", juce::JSON::parse (R"({"model":"lead","gain":7})"));
        if (auto* rs = json["riffs"].getArray())
            for (auto& r : *rs) for (auto k : { "mix", "drumBus", "rack", "layers" }) r.getDynamicObject()->removeProperty (k);   // (layers: 2.4.0)
        {
            auto tmpJson = of.getSiblingFile ("project.json"); tmpJson.replaceWithText (juce::JSON::toString (json));
            juce::ZipFile::Builder zb; zb.addFile (tmpJson, 9, "project.json");
            of.deleteFile(); juce::FileOutputStream out (of); zb.writeToStream (out, nullptr);
        }
        Project back; loadProjectFile (back, of, e);
        bool all = back.riffs.size() == 2;
        for (auto& r : back.riffs) all = all && std::abs (r.mix[1].pan - 0.7f) < 1e-4f && std::abs (r.drumVolume - 0.4f) < 1e-4f && r.rack.amp.model == "lead";
        CHECK (all, "riffs: songs from before 1.8.8 give every riff the song's mix, drum lane and tone");
    }

    // the guitar's tone follows the riff that's playing, then the riff on screen once stopped
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        for (auto& r : proj.riffs) { r.bars = 1; r.drums.enabled = false; }
        proj.riffs[0].rack.amp.gain = 2.0f;
        proj.riffs[1].rack.amp.gain = 9.0f;
        proj.song = { { proj.riffs[0].id, 1 }, { proj.riffs[1].id, 1 } };
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.setRackRiff (proj.riffs[0].id);
        const bool shownFirst = std::abs (eng.rackForTesting().amp.gain - 2.0f) < 1e-4f;
        eng.play (PlayMode::song, proj.riffs[0].id);
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        inBuf.clear();
        const int firstLen = (int) (proj.riffSeconds (proj.riffs[0]) * 48000);
        for (int done = 0; done < firstLen + 2048; done += 256)
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
        const bool followed = std::abs (eng.rackForTesting().amp.gain - 9.0f) < 1e-4f;
        eng.stop();
        eng.tickForTesting();
        const bool backToShown = std::abs (eng.rackForTesting().amp.gain - 2.0f) < 1e-4f;
        eng.audioDeviceStopped();
        CHECK (shownFirst && followed && backToShown, "riffs: RIFF EFFECTS follow the riff that's playing, and the shown riff when stopped");
    }

    // ---- realtime record path with latency compensation (simulated device)
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        proj.riffs[0].bars = 1;                       // 2 s at 120 BPM
        proj.riffs[0].drums.enabled = false;
        for (auto& r : proj.riffs) r.rack = factoryPresets().back().second;   // DI: input passes through unchanged
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        eng.setInputEnabled (true);
        eng.setMonitor (false);
        juce::String recRiff; int recTrack = -1;
        eng.onTakeRecorded = [&] (juce::String r, int t, juce::String, juce::String) { recRiff = r; recTrack = t; };
        juce::String err;
        const bool started = eng.record (0, proj.riffs[0].id, err);
        CHECK (started, "record starts " + err);
        const int rt = eng.roundTripLatency();
        CHECK (rt >= 250, "round-trip latency includes driver latency (" + juce::String (rt) + " samples)");
        {
            const auto rep = eng.latencyReport (-50, &dev);
            CHECK (rep.contains ("input " + juce::String (dev.getInputLatencyInSamples()) + " samples") && rep.contains ("takes are moved")
                   && rep.contains ("you hear yourself about") && rep.contains ("extra offset is large (-50 ms): takes land that much later"),
                   "diagnostics: the latency breakdown has the driver's numbers, how late you hear yourself, and a large offset flagged");
        }
        // The player "hears" beat 2 (sample 24000 of the riff) and plays a click that reaches the input the
        // driver's latency later; the rack then adds its own (fixed) delay, which RiffForge also takes off.
        const juce::int64 hitAt = 24000 + dev.getInputLatencyInSamples() + dev.getOutputLatencyInSamples();
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        juce::int64 clock = 0;
        for (int blk = 0; blk < 2000 && recTrack < 0; ++blk)
        {
            inBuf.clear();
            if (hitAt >= clock && hitAt < clock + 256) { inBuf.setSample (0, (int) (hitAt - clock), 0.9f); inBuf.setSample (1, (int) (hitAt - clock), 0.9f); }
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            clock += 256;
            if (! eng.isRecording()) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
        }
        for (int i = 0; i < 20 && recTrack < 0; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
        CHECK (recTrack == 0 && recRiff == proj.riffs[0].id, "take delivered to the armed track");
        if (recTrack == 0)
        {
            auto& take = *proj.takes[proj.riffs[0].takes[0]].audio;
            int peakIdx = 0; float pk = 0;
            for (int i = 0; i < take.getNumSamples(); ++i) if (std::abs (take.getSample (0, i)) > pk) { pk = std::abs (take.getSample (0, i)); peakIdx = i; }
            CHECK (take.getNumSamples() == 96000, "take is exactly one riff long (" + juce::String (take.getNumSamples()) + ")");
            CHECK (std::abs (peakIdx - 24000) <= 2, "latency compensated: hit lands on beat 2 (sample " + juce::String (peakIdx) + ")");

            // play it back through the realtime path
            eng.play (PlayMode::loop, proj.riffs[0].id);
            float outPk = 0;
            for (int blk = 0; blk < 200; ++blk)
            {
                inBuf.clear();
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                outPk = std::max (outPk, outBuf.getMagnitude (0, 256));
            }
            CHECK (outPk > 0.3f, "recorded take plays back (" + juce::String (outPk, 2) + ")");
            auto pos = eng.getPosition();
            CHECK (pos.playing && pos.riffId == proj.riffs[0].id, "transport position reports the playing riff");
            eng.stop();
        }
        eng.audioDeviceStopped();
        eng.shutdown();
    }

    // ---- 2.4.5: the RECORDINGS folder: every take also goes to a WAV there while it's recorded (and its dry guitar)
    {
        auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_recordings_test");
        folder.deleteRecursively(); folder.createDirectory();
        juce::PropertiesFile::Options po; po.applicationName = "rf_rec_test"; po.filenameSuffix = ".settings";
        po.folderName = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_rec_settings").getFullPathName();
        juce::PropertiesFile props (juce::File (po.folderName).getChildFile ("rf_rec_test.settings"), po);
        props.setValue (Folders::recordingsKey, folder.getFullPathName());
        AudioEngine eng;
        eng.loadSettings (&props);
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 1; proj.metronome = false;
        proj.riffs[0].bars = 1;
        proj.riffs[0].drums.enabled = false;
        for (auto& r : proj.riffs) r.rack = factoryPresets().back().second;   // DI
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        eng.setInputEnabled (true);
        eng.setMonitor (false);
        int recTrack = -1;
        eng.onTakeRecorded = [&] (juce::String, int t, juce::String, juce::String) { recTrack = t; };
        juce::String err;
        CHECK (eng.record (0, proj.riffs[0].id, err) && eng.recordingsProblem.isEmpty() && eng.lastRecordingFile.getParentDirectory() == folder,
               "recordings folder: recording starts a WAV in the chosen folder (" + eng.lastRecordingFile.getFileName() + ")");
        const auto wav = eng.lastRecordingFile;
        const juce::int64 lat = dev.getInputLatencyInSamples() + dev.getOutputLatencyInSamples();
        const juce::int64 hitAt = 96000 + 24000 + lat;   // (after the 1-bar count-in: beat 2 of the take)
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        juce::int64 clock = 0;
        for (int blk = 0; blk < 3000 && recTrack < 0; ++blk)
        {
            inBuf.clear();
            if (hitAt >= clock && hitAt < clock + 256) for (int ch = 0; ch < 2; ++ch) inBuf.setSample (ch, (int) (hitAt - clock), 0.9f);
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            clock += 256;
            if (! eng.isRecording()) eng.tickForTesting();
        }
        eng.tickForTesting();   // (closes the files)
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        auto readAll = [&] (const juce::File& f)
        {
            juce::AudioBuffer<float> b;
            if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
            {
                b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            }
            return b;
        };
        const auto w = readAll (wav), d = readAll (wav.getSiblingFile (wav.getFileNameWithoutExtension() + " (dry).wav"));
        int peakIdx = -1; float pk = 0;
        for (int i = 0; i < w.getNumSamples(); ++i) if (std::abs (w.getSample (0, i)) > pk) { pk = std::abs (w.getSample (0, i)); peakIdx = i; }
        CHECK (recTrack == 0 && w.getNumChannels() == 2 && w.getNumSamples() == 96000 && std::abs (peakIdx - 24000) <= 2 && pk > 0.8f,
               "recordings folder: the WAV is the take itself: one riff long, no count-in, latency compensated (" + juce::String (w.getNumSamples())
               + " samples, hit at " + juce::String (peakIdx) + ")");
        CHECK (d.getNumChannels() == 1 && d.getNumSamples() == 96000, "recordings folder: the dry guitar is beside it, mono, the same length");
        // a folder that's gone (an unplugged drive): the take still records, into the song, and says why there's no file
        folder.deleteRecursively();
        recTrack = -1;
        CHECK (eng.record (0, proj.riffs[0].id, err) && eng.recordingsProblem.contains ("can't be found") && eng.lastRecordingFile == juce::File(),
               "recordings folder: a missing folder doesn't stop recording, and says so");
        eng.stop();
        eng.audioDeviceStopped();
        eng.shutdown();
        props.setValue (Folders::recordingsKey, juce::String());
    }

    // ---- loop recording: pass after pass until stop, each a take; and a longer lead-in
    for (const int leadBars : { 0, 2 })
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = leadBars; proj.metronome = false;
        proj.riffs[0].bars = 1;                       // 2 s at 120 BPM = 96000 samples
        proj.riffs[0].drums.enabled = false;
        for (auto& r : proj.riffs) r.rack = factoryPresets().back().second;
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        eng.setInputEnabled (true);
        eng.setMonitor (false);
        struct Got { int track, pass; juce::String id; };
        std::vector<Got> got;
        int finished = -1;
        bool singleCalled = false;
        eng.onTakeRecorded = [&] (juce::String, int, juce::String, juce::String) { singleCalled = true; };
        eng.onLoopTake = [&] (juce::String, int t, int pass, juce::String id) { got.push_back ({ t, pass, id }); };
        eng.onLoopFinished = [&] (juce::String, int, int n) { finished = n; };
        juce::String err;
        CHECK (eng.record (1, proj.riffs[0].id, err, true), "loop recording starts " + err);
        CHECK (eng.isLoopRecording() && eng.isRecording(), "loop recording: the engine says it's loop recording");
        const juce::int64 preroll = (juce::int64) leadBars * 96000;
        const juce::int64 lat = dev.getInputLatencyInSamples() + dev.getOutputLatencyInSamples();
        // the player hits beat 2 of every pass, a little louder each time; stop 3.5 passes in
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        const juce::int64 stopAt = preroll + 96000 * 3 + 48000;
        for (juce::int64 clock = 0; clock < stopAt; clock += 256)
        {
            inBuf.clear();
            for (int pass = 0; pass < 4; ++pass)
            {
                const juce::int64 hit = preroll + pass * 96000 + 24000 + lat;
                if (hit >= clock && hit < clock + 256)
                    for (int ch = 0; ch < 2; ++ch) inBuf.setSample (ch, (int) (hit - clock), 0.2f + 0.2f * (float) pass);
            }
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            if ((clock / 256) % 16 == 0) eng.tickForTesting();
        }
        const auto tag = " (" + juce::String (leadBars) + "-bar lead-in)";
        CHECK (got.size() == 3, "loop recording: a take for each whole pass, handed over while recording" + tag + " got " + juce::String ((int) got.size()));
        eng.stop();
        CHECK (got.size() == 3 && finished == 3, "loop recording: stop drops the unfinished pass and reports 3 takes" + tag);
        CHECK (! singleCalled && ! eng.isRecording(), "loop recording: no single-take callback, and it's stopped" + tag);
        bool ok = got.size() == 3;
        for (int k = 0; k < (int) got.size(); ++k)
        {
            ok = ok && got[(size_t) k].pass == k && got[(size_t) k].track == 1;
            auto it = proj.takes.find (got[(size_t) k].id);
            if (it == proj.takes.end()) { ok = false; continue; }
            auto& take = *it->second.audio;
            int peakIdx = 0; float pk = 0;
            for (int i = 0; i < take.getNumSamples(); ++i) if (std::abs (take.getSample (0, i)) > pk) { pk = std::abs (take.getSample (0, i)); peakIdx = i; }
            const bool good = take.getNumSamples() == 96000 && std::abs (peakIdx - 24000) <= 2 && std::abs (pk - (0.2f + 0.2f * k)) < 0.02f;
            if (! good) std::cout << "  take " << k << ": " << take.getNumSamples() << " samples, peak " << pk << " at " << peakIdx << "\n";
            ok = ok && good;
        }
        CHECK (ok, "loop recording: each take is one riff long, latency compensated, and holds its own pass" + tag);

        // stopping just after a pass ends, before its last few ms came back in, keeps that pass
        got.clear(); finished = -1;
        CHECK (eng.record (0, proj.riffs[0].id, err, true), "loop recording starts again");
        for (juce::int64 clock = 0; clock < preroll + 96000 + 64; clock += 64)
        {
            inBuf.clear();
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 64, {});
        }
        eng.stop();
        CHECK (got.size() == 1 && finished == 1 && proj.takes[got[0].id].audio->getNumSamples() == 96000,
               "loop recording: a pass that finished playing right before stop is kept" + tag);
        eng.audioDeviceStopped();
        eng.shutdown();
    }

    // ---- re-amping: every take keeps the dry guitar, in time with the take
    {
        auto peakAt = [] (const juce::AudioBuffer<float>& b, int ch)
        {
            int at = 0; float pk = 0;
            for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (ch, i)) > pk) { pk = std::abs (b.getSample (ch, i)); at = i; }
            return std::pair<int, float> (at, pk);
        };
        RackSettings amped;                              // a classic amp: 4x oversampled, so the rack has latency
        amped.amp.on = true; amped.amp.model = "crunch"; amped.amp.gain = 2;
        for (const bool loop : { false, true })
        {
            AudioEngine eng;
            FakeDevice dev;
            Project proj = Project::createDemo();
            proj.countInBars = 0; proj.metronome = false;
            proj.riffs[0].bars = 1;
            proj.riffs[0].drums.enabled = false;
            for (auto& r : proj.riffs) r.rack = amped;
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            eng.setInputEnabled (true);
            eng.setMonitor (false);
            std::vector<juce::String> ids;
            eng.onTakeRecorded = [&] (juce::String, int, juce::String id, juce::String) { ids.push_back (id); };
            eng.onLoopTake = [&] (juce::String, int, int, juce::String id) { ids.push_back (id); };
            juce::String err;
            CHECK (eng.record (1, proj.riffs[0].id, err, loop), "re-amp: recording starts " + err);
            const juce::int64 lat = dev.getInputLatencyInSamples() + dev.getOutputLatencyInSamples();
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            for (juce::int64 clock = 0; clock < 96000 * 2 + 4096; clock += 256)
            {
                inBuf.clear();
                for (int pass = 0; pass < 2; ++pass)
                    if (const juce::int64 hit = pass * 96000 + 24000 + lat; hit >= clock && hit < clock + 256)
                        for (int ch = 0; ch < 2; ++ch) inBuf.setSample (ch, (int) (hit - clock), 0.5f);
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                eng.tickForTesting();
            }
            eng.stop();
            const auto tag = juce::String (loop ? " (loop)" : " (single)");
            bool ok = ! ids.empty();
            for (auto& id : ids)
            {
                const auto& t = proj.takes[id];
                if (t.dry == nullptr) { ok = false; continue; }
                const auto [dAt, dPk] = peakAt (*t.dry, 0);
                const auto [wAt, wPk] = peakAt (*t.audio, 0);
                const bool good = t.dry->getNumSamples() == t.audio->getNumSamples() && dAt == 24000 && std::abs (dPk - 0.5f) < 0.01f
                                  && std::abs (wAt - 24000) <= 8;
                if (! good) std::cout << "  dry peak " << dPk << " at " << dAt << ", wet at " << wAt << "\n";
                ok = ok && good;
            }
            CHECK (ok, "re-amp: the take's dry guitar is the input as played, lined up with the take" + tag);
            eng.audioDeviceStopped();
            eng.shutdown();
        }

        // saved and opened again with the song
        {
            Project q = Project::createDemo();
            auto dry = std::make_shared<juce::AudioBuffer<float>> (1, 4800);
            dry->clear(); dry->setSample (0, 1200, 0.75f);
            auto wet = std::make_shared<juce::AudioBuffer<float>> (2, 4800);
            wet->clear();
            q.takes["t1"] = { wet, 48000.0, dry };
            q.riffs[0].takes[0] = "t1";
            auto f = juce::File::createTempFile (".riffforge");
            juce::String err;
            Project back;
            CHECK (saveProjectFile (q, f, err) && loadProjectFile (back, f, err), "re-amp: song with a dry guitar saves and opens " + err);
            const auto& t = back.takes["t1"];
            CHECK (t.dry != nullptr && t.dry->getNumChannels() == 1 && t.dry->getNumSamples() == 4800 && std::abs (t.dry->getSample (0, 1200) - 0.75f) < 0.001f,
                   "re-amp: the dry guitar is saved with the song");
            f.deleteFile();
        }

        // PRINT TONE: lined up with the take, and the end's tail carries round to the start
        {
            auto dry = std::make_shared<juce::AudioBuffer<float>> (1, 96000);
            dry->clear(); dry->setSample (0, 24000, 0.5f);
            Take in { std::make_shared<juce::AudioBuffer<float>> (2, 96000), 48000.0, dry };
            Take out; juce::String err;
            CHECK (AudioEngine::reamp (in, amped, 120.0, {}, out, err), "re-amp: PRINT TONE renders " + err);
            const auto [at, pk] = peakAt (*out.audio, 0);
            CHECK (out.audio->getNumSamples() == 96000 && std::abs (at - 24000) <= 8 && pk > 0.05f && out.dry == dry,
                   "re-amp: the printed take lines up with the dry guitar (" + juce::String (at) + ") and keeps it");
            RackSettings verb = factoryPresets().back().second;
            verb.reverb.on = true; verb.reverb.size = 8; verb.reverb.mix = 6;
            dry->clear(); dry->setSample (0, 95000, 0.8f);   // a hit just before the riff ends
            Take tail; 
            CHECK (AudioEngine::reamp (in, verb, 120.0, {}, tail, err), "re-amp: PRINT TONE with reverb renders " + err);
            CHECK (tail.audio->getMagnitude (0, 0, 4000) > 0.001f, "re-amp: a reverb tail from the end of the riff carries round into its start");
            Take none { in.audio, 48000.0, nullptr };
            CHECK (! AudioEngine::reamp (none, amped, 120.0, {}, out, err), "re-amp: a take without a dry guitar can't be re-amped");
        }

        // HEAR IT: the layer's dry guitar goes through the rack, live and in time, instead of its take
        {
            AudioEngine eng;
            FakeDevice dev;
            Project proj = Project::createDemo();
            proj.countInBars = 0; proj.metronome = false;
            proj.riffs[0].bars = 1;
            proj.riffs[0].drums.enabled = false;
            proj.riffs[0].bassVolume = 0.0f;
            for (auto& r : proj.riffs) r.rack = amped;
            for (auto& m : proj.riffs[0].mix) { m.mute = false; m.solo = false; m.volume = 1.0f; m.pan = 0.0f; }
            for (auto& id : proj.riffs[0].takes) id = {};
            auto dry = std::make_shared<juce::AudioBuffer<float>> (1, 96000);
            dry->clear(); dry->setSample (0, 24000, 0.5f);
            auto wet = std::make_shared<juce::AudioBuffer<float>> (2, 96000);
            wet->clear(); wet->setSample (0, 60000, 0.9f); wet->setSample (1, 60000, 0.9f);   // the take: a hit somewhere else
            proj.takes["t1"] = { wet, 48000.0, dry };
            proj.riffs[0].takes[1] = "t1";
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            eng.projectChanged();
            eng.setMonitor (false);
            for (const bool hear : { false, true })
            {
                eng.setReampPreview (hear ? 1 : -1);
                eng.tickForTesting();
                eng.play (PlayMode::loop, proj.riffs[0].id);
                juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256), got (1, 96000);
                inBuf.clear(); got.clear();
                for (int clock = 0; clock < 96000; clock += 256)
                {
                    eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                    got.copyFrom (0, clock, outBuf, 0, 0, std::min (256, 96000 - clock));
                }
                eng.stop();
                const float atDry = got.getMagnitude (0, 23990, 40), atTake = got.getMagnitude (0, 59990, 40);
                const auto [at, pk] = peakAt (got, 0);
                if (hear)
                    CHECK (atTake < 0.01f && atDry > 0.05f && std::abs (at - 24000) <= 16,
                           "re-amp: HEAR IT plays the dry guitar through the rack in time (" + juce::String (at) + "), not the take");
                else
                    CHECK (atTake > 0.5f && atDry < 0.01f, "re-amp: without HEAR IT the layer plays its take");
            }
            eng.audioDeviceStopped();
            eng.shutdown();
        }
    }

    // ---- take comping
    {
        using P = std::vector<CompPiece>;
        auto pieces = Comp::assign ({}, "a", 0, 1000);
        CHECK ((pieces == P { { "a", 0, 1000 } }), "comp: one take for the whole riff");
        pieces = Comp::assign (pieces, "b", 250, 500);
        CHECK ((pieces == P { { "a", 0, 250 }, { "b", 250, 500 }, { "a", 500, 1000 } }), "comp: a range from another take splits the piece around it");
        pieces = Comp::assign (pieces, "b", 500, 750);
        CHECK ((pieces == P { { "a", 0, 250 }, { "b", 250, 750 }, { "a", 750, 1000 } }), "comp: neighbouring ranges from the same take merge");
        pieces = Comp::assign (pieces, "a", 200, 800);
        CHECK ((pieces == P { { "a", 0, 1000 } }), "comp: giving the range back merges it all again");
        pieces = Comp::assign (pieces, "c", 0, 100);
        CHECK (Comp::takeAt (pieces, 50) == "c" && Comp::takeAt (pieces, 100) == "a" && Comp::takeAt (pieces, 2000).isEmpty(), "comp: which take plays where");

        // render: steady tones from two takes, joined with an equal-power crossfade
        const int len = 48000;
        auto tone = [&] (float level, bool withDry)
        {
            auto w = std::make_shared<juce::AudioBuffer<float>> (2, len);
            for (int i = 0; i < len; ++i) { w->setSample (0, i, level); w->setSample (1, i, level); }
            std::shared_ptr<juce::AudioBuffer<float>> d;
            if (withDry) { d = std::make_shared<juce::AudioBuffer<float>> (1, len); for (int i = 0; i < len; ++i) d->setSample (0, i, level * 0.5f); }
            return Take { w, 48000.0, d };
        };
        std::map<juce::String, Take> takes { { "a", tone (0.2f, true) }, { "b", tone (0.6f, true) } };
        Take out; juce::String err;
        const P comp { { "a", 0, 24000 }, { "b", 24000, len } };
        CHECK (Comp::render (takes, comp, len, out, err), "comp: renders " + err);
        const int f = Comp::fadeSamples (48000.0);
        CHECK (std::abs (out.audio->getSample (0, 1000) - 0.2f) < 1e-5f && std::abs (out.audio->getSample (1, 40000) - 0.6f) < 1e-5f,
               "comp: each piece plays its own take");
        // halfway through the join both are at cos/sin(45°) = 0.707
        CHECK (std::abs (out.audio->getSample (0, 24000) - (0.2f + 0.6f) * 0.7071f) < 0.01f
               && std::abs (out.audio->getSample (0, 24000 - f / 2 - 1) - 0.2f) < 1e-5f && std::abs (out.audio->getSample (0, 24000 + f / 2 + 1) - 0.6f) < 1e-5f,
               "comp: a 10 ms equal-power crossfade at the join, and nowhere else");
        CHECK (out.dry != nullptr && std::abs (out.dry->getSample (0, 1000) - 0.1f) < 1e-5f && std::abs (out.dry->getSample (0, 40000) - 0.3f) < 1e-5f,
               "comp: the dry guitar is joined the same way, so a comp can be re-amped");
        takes["c"] = tone (0.4f, false);
        CHECK (Comp::render (takes, P { { "a", 0, 24000 }, { "c", 24000, len } }, len, out, err) && out.dry == nullptr,
               "comp: no dry guitar when a take used has none");
        CHECK (! Comp::render (takes, P { { "zz", 0, len } }, len, out, err), "comp: a missing take is an error");

        // saved with the song, with the takes it uses even when no layer plays them
        Project q = Project::createDemo();
        for (auto& [id, t] : takes) q.takes[id] = t;
        Take comped; Comp::render (q.takes, comp, len, comped, err);
        q.takes["comp1"] = comped;
        q.comps["comp1"] = comp;
        for (auto& r : q.riffs) for (auto& t : r.takes) t = {};
        q.riffs[0].takes[0] = "comp1";
        const auto used = q.takesUsed();
        CHECK (used.count ("comp1") && used.count ("a") && used.count ("b") && ! used.count ("c"), "comp: a song needs the comp's takes too");
        auto file = juce::File::createTempFile (".riffforge");
        Project back;
        err.clear();
        CHECK (saveProjectFile (q, file, err) && loadProjectFile (back, file, err), "comp: saves and opens " + err);
        CHECK (back.comps["comp1"] == comp && back.takes.count ("a") && back.takes.count ("b") && ! back.takes.count ("c"),
               "comp: the pieces and their takes come back with the song");
        file.deleteFile();
    }

    // ---- punch-in: the layer's take plays on outside the punch range while the pass records
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        proj.riffs[0].bars = 1;
        proj.riffs[0].drums.enabled = false;
        proj.riffs[0].bassVolume = 0.0f;
        for (auto& r : proj.riffs) r.rack = factoryPresets().back().second;
        for (auto& m : proj.riffs[0].mix) { m.mute = false; m.solo = false; m.volume = 1.0f; m.pan = 0.0f; }
        for (auto& id : proj.riffs[0].takes) id = {};
        auto old = std::make_shared<juce::AudioBuffer<float>> (2, 96000);
        for (int i = 0; i < 96000; ++i) { old->setSample (0, i, 0.3f); old->setSample (1, i, 0.3f); }
        proj.takes["old"] = { old, 48000.0, nullptr };
        proj.riffs[0].takes[1] = "old";
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        eng.setInputEnabled (true);
        eng.setMonitor (false);
        juce::String got, prev;
        eng.onTakeRecorded = [&] (juce::String, int, juce::String id, juce::String o) { got = id; prev = o; };
        juce::String err;
        CHECK (eng.record (1, proj.riffs[0].id, err, false, false, 24000, 48000), "punch-in: recording starts " + err);
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256), heard (1, 96000);
        inBuf.clear(); heard.clear();
        for (int clock = 0; clock < 96000 + 4096; clock += 256)
        {
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            if (clock < 96000) heard.copyFrom (0, clock, outBuf, 0, 0, std::min (256, 96000 - clock));
            eng.tickForTesting();
        }
        CHECK (heard.getMagnitude (0, 1000, 20000) > 0.25f && heard.getMagnitude (0, 24100, 23800) < 0.001f && heard.getMagnitude (0, 48100, 40000) > 0.25f,
               "punch-in: you hear the layer's take before and after the punch range, and only yourself inside it ("
               + juce::String (heard.getMagnitude (0, 1000, 20000), 3) + ", " + juce::String (heard.getMagnitude (0, 24100, 23800), 4) + ", " + juce::String (heard.getMagnitude (0, 48100, 40000), 3) + ")");
        CHECK (got.isNotEmpty() && prev == "old" && proj.takes[got].audio->getNumSamples() == 96000, "punch-in: the whole pass is recorded");
        // the pass then replaces just the range (as MainComponent::punchIn does)
        Take comped;
        CHECK (Comp::render (proj.takes, Comp::assign ({ { "old", 0, 96000 } }, got, 24000, 48000), 96000, comped, err)
               && std::abs (comped.audio->getSample (0, 10000) - 0.3f) < 1e-5f && std::abs (comped.audio->getSample (0, 36000)) < 1e-5f
               && std::abs (comped.audio->getSample (0, 70000) - 0.3f) < 1e-5f,
               "punch-in: the new pass replaces only the punch range");
        // without a punch range, the layer is silent all the way through, as before
        CHECK (eng.record (1, proj.riffs[0].id, err), "punch-in: a normal take starts");
        heard.clear();
        for (int clock = 0; clock < 96000; clock += 256)
        {
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            heard.copyFrom (0, clock, outBuf, 0, 0, std::min (256, 96000 - clock));
        }
        eng.stop();
        CHECK (heard.getMagnitude (0, 0, 96000) < 0.001f, "punch-in: without one, the armed layer is silent while recording");
        // 2.4.6: LEAD IN starts the pass a bar or two before the punch, and it stops a beat after: what's played
        // lands at its place in a take as long as the riff, silent elsewhere
        {
            got = {};
            juce::AudioBuffer<float> loud (2, 256);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 256; ++i) loud.setSample (ch, i, (i % 2 ? 0.4f : -0.4f));
            CHECK (eng.record (1, proj.riffs[0].id, err, false, false, 48000, 60000, 36000, 72000), "punch-in: a lead-in pass starts " + err);
            int calls = 0;
            for (int clock = 0; clock < 96000 + 4096 && got.isEmpty(); clock += 256, ++calls)
            {
                eng.audioDeviceIOCallbackWithContext (loud.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                eng.tickForTesting();
            }
            const auto* t = got.isNotEmpty() ? proj.takes[got].audio.get() : nullptr;
            CHECK (t != nullptr && t->getNumSamples() == 96000 && calls * 256 < 96000 / 2 + 8192,
                   "punch-in: the lead-in pass ends a beat after the punch, as long a take as the riff (" + juce::String (calls * 256) + " samples played)");
            if (t != nullptr)
                CHECK (t->getMagnitude (0, 0, 30000) < 1e-4f && t->getMagnitude (0, 40000, 28000) > 0.05f && t->getMagnitude (0, 80000, 16000) < 1e-4f,
                       "punch-in: what's played sits where it was played in the take (" + juce::String (t->getMagnitude (0, 0, 30000), 4) + ", "
                       + juce::String (t->getMagnitude (0, 40000, 28000), 3) + ", " + juce::String (t->getMagnitude (0, 80000, 16000), 4) + ")");
        }
        eng.audioDeviceStopped();
        eng.shutdown();
    }

    // ---- 2.4.5: editing part of a layer: cut/copy/paste, silence, volume, fades; crossfades; dry guitar along
    {
        const double sr = 48000;
        auto make = [&] (int n, float level, bool withDry)
        {
            Take t; t.sampleRate = sr;
            auto a = std::make_shared<juce::AudioBuffer<float>> (2, n);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) a->setSample (ch, i, level);
            t.audio = a;
            if (withDry) { auto d = std::make_shared<juce::AudioBuffer<float>> (1, n); for (int i = 0; i < n; ++i) d->setSample (0, i, level * 0.5f); t.dry = d; }
            return t;
        };
        const auto base = make (48000, 0.5f, true);
        const int edge = LayerEdit::edgeSamples (sr);
        {
            const auto c = LayerEdit::copy (base, 1000, 3000);
            CHECK (c.audio->getNumSamples() == 2000 && c.dry != nullptr && c.dry->getNumSamples() == 2000 && c.sampleRate == sr, "layer edit: copy takes the part, dry guitar too");
            const auto s = LayerEdit::silence (base, 10000, 20000);
            CHECK (s.audio->getSample (0, 15000) == 0.0f && s.dry->getSample (0, 15000) == 0.0f && s.audio->getSample (1, 9999) == 0.5f && s.audio->getSample (0, 20000) == 0.5f
                   && s.audio->getSample (0, 10000 + edge / 2) > 0.1f && s.audio->getSample (0, 10000 + edge / 2) < 0.4f,
                   "layer edit: silence is silent inside, untouched outside, and ramps at its edges (no clicks)");
            CHECK (base.audio->getSample (0, 15000) == 0.5f, "layer edit: the original take is left as it was (for undo)");
            const auto g = LayerEdit::gain (base, 10000, 20000, 6.0f);
            CHECK (std::abs (g.audio->getSample (0, 15000) - 0.5f * juce::Decibels::decibelsToGain (6.0f)) < 1e-5 && g.audio->getSample (0, 5000) == 0.5f,
                   "layer edit: +6 dB on the part only");
            const auto fi = LayerEdit::fade (base, 0, 10000, true), fo = LayerEdit::fade (base, 0, 10000, false);
            CHECK (fi.audio->getSample (0, 0) == 0.0f && std::abs (fi.audio->getSample (0, 9999) - 0.5f) < 1e-4 && fo.audio->getSample (0, 9999) < 1e-4
                   && std::abs (fo.audio->getSample (0, 0) - 0.5f) < 1e-6 && fi.audio->getSample (0, 20000) == 0.5f, "layer edit: fade in and fade out");
        }
        {
            const auto clip = make (4800, -0.25f, true);
            Take out; juce::String err;
            const int xf = 480;
            CHECK (LayerEdit::paste (base, clip, 24000, xf, 48000, out, err) && out.audio->getNumSamples() == 48000
                   && out.audio->getSample (0, 24000 + 2400) == -0.25f && out.audio->getSample (0, 23999) == 0.5f && out.audio->getSample (0, 24000 + 4800) == 0.5f
                   && out.dry != nullptr && out.dry->getSample (0, 26400) == -0.125f, "layer edit: paste lays the part over the take, dry guitar too");
            // equal power: in the middle of the crossfade both are at cos/sin(45 degrees)
            const float mid = out.audio->getSample (0, 24000 + xf / 2), want = (0.5f - 0.25f) * std::sqrt (0.5f);
            CHECK (std::abs (mid - want) < 0.01f && std::abs (out.audio->getSample (0, 24000 + 4800 - xf / 2) - want) < 0.01f, "layer edit: equal-power crossfades at both ends of a paste");
            CHECK (LayerEdit::paste (base, clip, 46000, xf, 48000, out, err) && out.audio->getNumSamples() == 48000 && out.audio->getSample (0, 47999) == -0.25f,
                   "layer edit: a paste past the end of the riff is cut off there");
            const auto shortTake = make (10000, 0.5f, false);
            CHECK (LayerEdit::paste (shortTake, clip, 20000, xf, 48000, out, err) && out.audio->getNumSamples() == 24800 && out.audio->getSample (0, 15000) == 0.0f
                   && out.audio->getSample (0, 20000) == -0.25f && out.dry == nullptr, "layer edit: pasting past a short take's end makes it longer (no dry: the take had none)");
            CHECK (LayerEdit::paste (Take(), clip, 4800, xf, 48000, out, err) && out.audio->getNumSamples() == 9600 && out.audio->getSample (0, 4800) == -0.25f,
                   "layer edit: pasting into an empty layer");
            auto other = clip; other.sampleRate = 44100;
            CHECK (! LayerEdit::paste (base, other, 0, xf, 48000, out, err) && err.contains ("44.1"), "layer edit: a part at another sample rate isn't pasted");
        }
        // 2.4.6: nudge
        {
            Take t; t.sampleRate = sr;
            auto a = std::make_shared<juce::AudioBuffer<float>> (2, 48000);
            a->clear();
            for (int ch = 0; ch < 2; ++ch) for (int i = 10000; i < 20000; ++i) a->setSample (ch, i, 0.5f);
            t.audio = a;
            const auto later = LayerEdit::nudge (t, 10000, 20000, 3000, 480, 48000);
            CHECK (later.audio->getNumSamples() == 48000 && std::abs (later.audio->getSample (0, 11000)) < 1.0e-6f && std::abs (later.audio->getSample (0, 22000) - 0.5f) < 1.0e-6f
                       && std::abs (later.audio->getSample (0, 15000) - 0.5f) < 1.0e-6f && std::abs (later.audio->getSample (1, 23500)) < 1.0e-6f,
                   "riff editor: nudge later moves the part and leaves silence where it was");
            const auto early = LayerEdit::nudge (t, 10000, 20000, -12000, 480, 48000);
            CHECK (std::abs (early.audio->getSample (0, 5000) - 0.5f) < 1.0e-6f && std::abs (early.audio->getSample (0, 9000)) < 1.0e-6f && std::abs (early.audio->getSample (0, 15000)) < 1.0e-6f,
                   "riff editor: nudged before the start, the part is cut off there");
        }
        // 2.4.6: where notes start, and audio quantize (120 BPM: a 16th is 6000 samples at 48 kHz)
        {
            const int n = 96000;
            const int starts[] { 6000 + 700, 18000 - 500, 30000 + 1200, 42000, 54000 - 900, 66000 + 300, 78000 - 1400 };
            auto pluck = [&] (const int* at, int count)
            {
                Take t; t.sampleRate = sr;
                auto a = std::make_shared<juce::AudioBuffer<float>> (2, n);
                a->clear();
                juce::Random rnd (3);
                for (int k = 0; k < count; ++k)
                    for (int i = 0; i < 9000 && at[k] + i < n; ++i)
                    {
                        const float env = std::exp (-(float) i / 2500.0f);
                        const float v = env * (0.4f * std::sin ((float) i * 0.07f) + (i < 200 ? 0.3f * (rnd.nextFloat() * 2 - 1) : 0.0f));
                        for (int ch = 0; ch < 2; ++ch) a->addSample (ch, at[k] + i, v);
                    }
                t.audio = a;
                return t;
            };
            const auto t = pluck (starts, 7);
            const auto on = LayerEdit::onsets (t, 0, n);
            bool close = on.size() == 7;
            juce::String seen;
            for (size_t k = 0; k < on.size(); ++k) { seen << (int) on[k] << " "; if (k < 7) close = close && std::abs ((int) on[k] - starts[k]) <= 72; }
            CHECK (close, "riff editor: note starts found within 1.5 ms (" + seen.trim() + ")");
            int moved = 0;
            const auto q = LayerEdit::quantize (t, 0, n, 6000.0, 1.0f, 240, &moved);
            const auto qon = LayerEdit::onsets (q, 0, n);
            bool onGrid = qon.size() == 7;
            for (auto s : qon) onGrid = onGrid && std::abs ((int) (s % 6000 > 3000 ? s % 6000 - 6000 : s % 6000)) <= 72;
            CHECK (moved == 6 && onGrid, "riff editor: quantize 100% puts every note on the 16ths (" + juce::String (moved) + " moved)");
            const auto h = LayerEdit::quantize (t, 0, n, 6000.0, 0.5f, 240, &moved);
            const auto hon = LayerEdit::onsets (h, 0, n);
            CHECK (hon.size() == 7 && std::abs ((int) hon[0] - (6000 + 350)) <= 72 && std::abs ((int) hon[6] - (78000 - 700)) <= 72,
                   "riff editor: quantize 50% moves each note halfway, keeping some of the feel");
            const auto none = LayerEdit::quantize (pluck (starts + 3, 1), 0, n, 6000.0, 1.0f, 240, &moved);
            CHECK (moved == 0, "riff editor: a note already on the grid isn't moved");
        }
    }

    // ---- 2.4.5: MIDI learn: a controller's CC moves a knob or fader; learned, saved, one control per CC; the foot switch passes CCs on
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-midilearn-test");
        dir.deleteRecursively(); dir.createDirectory();
        juce::PropertiesFile::Options po; po.applicationName = "rf-ml"; po.folderName = dir.getFullPathName(); po.filenameSuffix = ".xml";
        juce::PropertiesFile props (dir.getChildFile ("settings.xml"), po);
        auto& ml = MidiLearn::get();
        ml.setSettings (&props);
        juce::String said;
        ml.onMessage = [&] (const juce::String& m) { said = m; };
        juce::Slider master, fader;
        master.setRange (0.0, 1.6, 0.001);
        fader.setRange (0.0, 1.2, 0.01);
        double heard = -1;
        fader.onValueChange = [&] { heard = fader.getValue(); };
        ml.add (master, "master", "MASTER gain");
        ml.add (fader, "layer1.vol", "Volume of layer 1");
        auto cc = [] (int ch, int n, int v) { return juce::MidiMessage::controllerEvent (ch, n, v); };
        CHECK (! ml.handle (cc (1, 7, 100)) && master.getValue() == 0.0, "midi learn: a CC nothing learned does nothing");
        ml.learn ("layer1.vol");
        CHECK (ml.handle (cc (2, 11, 0)) && ml.bindingFor ("layer1.vol").cc == 11 && ml.bindingFor ("layer1.vol").channel == 2 && ml.learningKey().isEmpty()
               && said.contains ("learned CC 11"), "midi learn: the next CC is learned, and it says so");
        CHECK (ml.handle (cc (2, 11, 127)) && std::abs (fader.getValue() - 1.2) < 1e-9 && std::abs (heard - 1.2) < 1e-9
               && ml.handle (cc (2, 11, 0)) && fader.getValue() == 0.0, "midi learn: the CC moves the fader end to end, as if it were dragged");
        CHECK (! ml.handle (cc (3, 11, 64)) && fader.getValue() == 0.0, "midi learn: the same CC on another channel isn't it");
        ml.learn ("master");
        ml.handle (cc (2, 11, 5));
        CHECK (ml.bindingFor ("master").cc == 11 && ml.bindingFor ("layer1.vol").cc == -1, "midi learn: a CC moves one control; learning it again moves it over");
        {   // saved: another start of the app has it
            ml.setSettings (&props);
            CHECK (ml.bindingFor ("master").cc == 11 && ml.bindingFor ("master").channel == 2, "midi learn: saved in the app's settings");
        }
        {   // a newer fader for the same key (the lanes are made again for each riff) is the one that moves
            juce::Slider newer; newer.setRange (0.0, 1.6, 0.001);
            ml.add (newer, "master", "MASTER gain");
            ml.handle (cc (2, 11, 127));
            CHECK (std::abs (newer.getValue() - 1.6) < 1e-9, "midi learn: the newest control for a name is the one that moves");
            ml.add (master, "master", "MASTER gain");
        }
        {   // through the foot switch: a learned CC isn't a pedal press; others still are
            juce::AudioDeviceManager dm;
            FootSwitch fs (dm, &props);
            int presses = 0;
            fs.onAction = [&] (FootSwitch::Action) { ++presses; };
            fs.onControl = [&] (const juce::MidiMessage& m) { return ml.handle (m); };
            fs.setBinding (FootSwitch::Action::stop, { FootSwitch::Binding::cc, 11 });
            fs.handle (cc (2, 11, 0)); fs.handle (cc (2, 11, 127));
            const bool learnedWins = presses == 0 && std::abs (master.getValue() - 1.6) < 1e-9;
            fs.handle (cc (1, 64, 0)); fs.handle (cc (1, 64, 127));   // the sustain pedal: record
            CHECK (learnedWins && presses == 1, "midi learn: the foot switch hands it learned CCs; its own pedals still work");
        }
        ml.forget ("master");
        CHECK (ml.bindingFor ("master").cc == -1 && ! ml.handle (cc (2, 11, 3)), "midi learn: forgotten");
        ml.onMessage = nullptr;
        ml.setSettings (nullptr);
        dir.deleteRecursively();
    }

    // ---- foot switch (MIDI pedals)
    {
        using A = FootSwitch::Action;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-foot-test");
        dir.deleteRecursively(); dir.createDirectory();
        juce::PropertiesFile::Options po; po.applicationName = "rf-foot"; po.folderName = dir.getFullPathName(); po.filenameSuffix = ".xml";
        juce::PropertiesFile props (dir.getChildFile ("settings.xml"), po);
        juce::AudioDeviceManager dm;
        std::vector<A> fired;
        {
            FootSwitch fs (dm, &props);
            fs.onAction = [&] (A a) { fired.push_back (a); };
            CHECK (fs.input() == FootSwitch::allInputs && fs.binding (A::record).type == FootSwitch::Binding::cc && fs.binding (A::record).number == 64,
                   "foot switch: out of the box it listens to every MIDI input, and the sustain pedal records");
            auto cc = [] (int n, int v) { return juce::MidiMessage::controllerEvent (1, n, v); };
            fs.handle (cc (64, 127)); fs.handle (cc (64, 0)); fs.handle (cc (64, 127)); fs.handle (cc (64, 127));
            CHECK ((fired == std::vector<A> { A::record, A::record }), "foot switch: a pedal fires when pressed, not when let go or held");
            fired.clear();
            fs.setLatching (true);
            fs.handle (cc (64, 0)); fs.handle (cc (64, 127));
            CHECK ((fired == std::vector<A> { A::record, A::record }), "foot switch: a latching pedal fires on every press, on and off");
            fs.setLatching (false);
            fired.clear();
            fs.learn (A::nextRiff);
            fs.handle (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100));
            CHECK (fired.empty() && fs.binding (A::nextRiff).type == FootSwitch::Binding::note && fs.learningAction() == A::count,
                   "foot switch: LEARN takes the next press, without firing anything");
            fs.handle (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100));
            fs.handle (juce::MidiMessage::noteOff (1, 60));
            CHECK (fired == std::vector<A> { A::nextRiff }, "foot switch: the learned note fires its action");
            fs.learn (A::stop);
            fs.handle (cc (64, 0)); fs.handle (cc (64, 127));
            CHECK (fs.binding (A::stop).number == 64 && fs.binding (A::record).type == FootSwitch::Binding::none,
                   "foot switch: learning a pedal another action used moves it");
            fired.clear();
            fs.handle (juce::MidiMessage::programChange (1, 4));
            fs.learn (A::metronome);
            fs.handle (juce::MidiMessage::programChange (1, 4));
            fs.handle (juce::MidiMessage::programChange (1, 4));
            CHECK (fired == std::vector<A> { A::metronome } && FootSwitch::describe (fs.binding (A::metronome)) == "Program 5",
                   "foot switch: program changes can be pedals too");
            fs.setInput ({});
        }
        {
            FootSwitch again (dm, &props);
            CHECK (again.input().isEmpty() && again.binding (A::nextRiff).type == FootSwitch::Binding::note && again.binding (A::stop).number == 64,
                   "foot switch: the input and pedals are remembered");
        }
        dir.deleteRecursively();
    }

    // ---- LOOP with MUTE off: take 1 plays back while take 2 records; with MUTE it stays silent.
    // flip: MUTE is pressed during pass 2, before take 1's note comes round again.
    for (const auto [startHear, flip] : { std::pair<bool, bool> { false, false }, { true, false }, { false, true }, { true, true } })
    {
        const bool hear = flip ? ! startHear : startHear;   // what pass 2 should sound like
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDemo();
        proj.countInBars = 0; proj.metronome = false;
        proj.riffs[0].bars = 1;
        proj.riffs[0].drums.enabled = false;
        proj.riffs[0].bassVolume = 0.0f;
        for (auto& r : proj.riffs) r.rack = factoryPresets().back().second;
        for (auto& m : proj.riffs[0].mix) { m.mute = false; m.solo = false; m.volume = 1.0f; }
        eng.setProject (&proj);
        eng.audioDeviceAboutToStart (&dev);
        eng.projectChanged();
        eng.setInputEnabled (true);
        eng.setMonitor (false);
        eng.onLoopTake = [&] (juce::String, int t, int pass, juce::String id)
        {
            if (pass == 0) proj.riffs[0].takes[(size_t) t] = id;
            else proj.addTakeLayer (proj.riffs[0], t, pass + 1, id, ! startHear);
            eng.projectChanged();
        };
        // silence the other layers so only the takes can sound
        for (int t = 0; t < proj.riffs[0].numLayers(); ++t) if (t != 1) proj.riffs[0].takes[(size_t) t] = {};
        eng.projectChanged();
        juce::String err;
        CHECK (eng.record (1, proj.riffs[0].id, err, true, startHear), "loop (no mute) recording starts " + err);
        const juce::int64 lat = dev.getInputLatencyInSamples() + dev.getOutputLatencyInSamples();
        juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
        float pass2Peak = 0;
        for (juce::int64 clock = 0; clock < 96000 * 2 + 30000; clock += 256)
        {
            inBuf.clear();
            const juce::int64 hit = 24000 + lat;                // only pass 1 has a note
            if (hit >= clock && hit < clock + 256) for (int ch = 0; ch < 2; ++ch) inBuf.setSample (ch, (int) (hit - clock), 0.8f);
            if (flip && clock == 110080) eng.setLoopHearTakes (hear);   // pass 1 is handed over by now; its note is at 120000
            eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
            if ((clock / 256) % 16 == 0) eng.tickForTesting();
            if (clock >= 112000 && clock < 96000 * 2) pass2Peak = std::max (pass2Peak, outBuf.getMagnitude (0, 0, 256));
        }
        eng.stop();
        CHECK (hear ? pass2Peak > 0.1f : pass2Peak < 0.01f,
               juce::String (flip ? (hear ? "loop: MUTE turned off while recording, take 1 plays under take 2" : "loop: MUTE turned on while recording, take 1 goes silent")
                                  : hear ? "loop (no mute): take 1 plays while take 2 records" : "loop: take 1 stays silent while take 2 records")
               + " (" + juce::String (pass2Peak, 3) + ")");
        if (hear && ! flip)
        {
            const int last = proj.riffs[0].numLayers() - 1;
            CHECK (! proj.riffs[0].mix[(size_t) last].mute, "loop (no mute): the new take layer isn't muted");
        }
        eng.audioDeviceStopped();
        eng.shutdown();
    }

    // ---- diagnostic log
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-diag-test");
        dir.deleteRecursively(); dir.createDirectory();
        Diagnostics::setFolderForTesting (dir);
        juce::PropertiesFile::Options po; po.applicationName = "rf-diag-test"; po.folderName = dir.getFullPathName(); po.filenameSuffix = ".xml";
        juce::PropertiesFile props (dir.getChildFile ("settings.xml"), po);
        Diagnostics::log ("should not be written");
        CHECK (! Diagnostics::isOn() && ! Diagnostics::logFile().existsAsFile(), "diagnostic log: off by default, writes nothing");
        Diagnostics::setOn (true, &props);
        juce::AudioDeviceManager dm;
        Diagnostics::log ("Test event\n" + Diagnostics::audioReport (dm));
        const auto text = Diagnostics::logFile().loadFileAsString();
        CHECK (text.contains ("diagnostic logging on") && text.contains ("Operating system: " + juce::SystemStats::getOperatingSystemName())
               && text.contains ("Processor: ") && text.contains ("Memory: ") && text.contains ("Test event") && text.contains ("Device in use: none"),
               "diagnostic log: on writes the system report, events and the audio report");
        CHECK (props.getBoolValue ("diagnosticLog", false), "diagnostic log: the choice is remembered");
        Diagnostics::setOn (false, &props);
        const auto size = Diagnostics::logFile().getSize();
        Diagnostics::log ("after off");
        CHECK (! props.getBoolValue ("diagnosticLog", true) && Diagnostics::logFile().getSize() == size
               && Diagnostics::logFile().loadFileAsString().contains ("switched off"), "diagnostic log: off stops writing and keeps the file");
        Diagnostics::restore (&props);
        CHECK (! Diagnostics::isOn(), "diagnostic log: stays off after a restart when it was off");
        CHECK (Diagnostics::whatItCollects().contains ("does not record any audio") && Diagnostics::whatItCollects().contains (Diagnostics::logFile().getFileName()),
               "diagnostic log: the explanation names the file and what isn't collected");
        // the SETTINGS page report reads the device boxes
        juce::Component page; juce::ComboBox box; juce::Label label ({}, "Output:");
        page.addAndMakeVisible (box); page.addAndMakeVisible (label); label.attachToComponent (&box, true);
        box.addItem ("Mac mini Speakers", 1); box.addItem ("Volt 4", 2); box.setSelectedId (2, juce::dontSendNotification);
        auto rep = Diagnostics::settingsPageReport (page);
        CHECK (rep.contains ("Output box shows \"Volt 4\", ticked in its list: \"Volt 4\""), "diagnostic log: reports what a device box shows and ticks");
        box.setText ("Volt 4 ", juce::dontSendNotification);
        CHECK (Diagnostics::settingsPageReport (page).contains ("ticked in its list: nothing"), "diagnostic log: notices a box whose text no longer matches its list");
        // 2.3.3: the freeze watchdog notes when the window stops answering, and when it answers again
        Diagnostics::setOn (true, &props);
        Diagnostics::startWatchdog();
        Diagnostics::uiBeat();
        Diagnostics::uiDoing ("drawing the whole window");
        juce::Thread::sleep (4200);                                       // the window "stuck" for 4 s
        const auto stuck = Diagnostics::logFile().loadFileAsString();
        for (int i = 0; i < 20; ++i) { Diagnostics::uiBeat(); juce::Thread::sleep (100); }   // answering again
        const auto after = Diagnostics::logFile().loadFileAsString();
        Diagnostics::stopWatchdog();
        CHECK (stuck.contains ("The window hasn't answered for") && stuck.contains ("It was busy drawing the whole window."),
               "diagnostic log: a window that stops answering is noted, with what it was busy with");
        CHECK (after.contains ("The window answers again, after"), "diagnostic log: and when it answers again");
        Diagnostics::setOn (false, &props);
        Diagnostics::setFolderForTesting ({});
        dir.deleteRecursively();
    }

    // ---- loop recording: extra takes on new layers; LEAD IN bars saved
    {
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        const int before = r.numLayers();
        const int otherBefore = p.riffs[1].numLayers();
        r.mix[1].volume = 0.6f; r.mix[1].pan = -0.3f;
        const int a = p.addTakeLayer (r, 1, 2, "t2");
        const int b = p.addTakeLayer (r, 1, 3, "t3");
        CHECK (a == before && b == before + 1 && r.names[(size_t) a] == r.names[1] + " Take 2"
               && r.names[(size_t) b] == r.names[1] + " Take 3", "take layers: added at the end, named after the layer and take");
        CHECK (r.takes[(size_t) a] == "t2" && r.mix[(size_t) a].mute && std::abs (r.mix[(size_t) a].volume - 0.6f) < 1e-6f
               && std::abs (r.mix[(size_t) a].pan + 0.3f) < 1e-6f && p.riffs[1].numLayers() == otherBefore,
               "take layers: hold the take, muted, with the layer's volume and pan; only in that riff");
        const int c = p.addTakeLayer (r, 1, 2, "t2b");
        CHECK (c > b && r.names[(size_t) c] != r.names[(size_t) a], "take layers: names stay unique");
        while (r.numLayers() < kMaxLayers) Project::addLayer (r);
        CHECK (p.addTakeLayer (r, 1, 9, "x") == -1, "take layers: none past the layer limit");

        Project q = Project::createDemo();
        q.countInBars = 3; q.loopTakes = true; q.loopMuteTakes = false;
        auto f = juce::File::createTempFile (".riffforge");
        juce::String err;
        Project back;
        CHECK (saveProjectFile (q, f, err) && loadProjectFile (back, f, err) && back.countInBars == 3 && back.loopTakes && ! back.loopMuteTakes,
               "lead-in: 3 bars and loop takes are saved with the project " + err);
        // a project from before 2.1 only has countIn (on/off)
        auto legacy = [&] (bool on)
        {
            juce::var v;
            { juce::ZipFile zip (f); std::unique_ptr<juce::InputStream> js (zip.createStreamForEntry (zip.getIndexOfFileName ("project.json"))); v = juce::JSON::parse (js->readEntireStreamAsString()); }
            v.getDynamicObject()->removeProperty ("countInBars");
            v.getDynamicObject()->setProperty ("countIn", on);
            auto g = juce::File::createTempFile (".riffforge");
            juce::ZipFile::Builder zb;
            zb.addEntry (new juce::MemoryInputStream (juce::JSON::toString (v).toRawUTF8(), juce::JSON::toString (v).getNumBytesAsUTF8(), true), 9, "project.json", juce::Time::getCurrentTime());
            { juce::FileOutputStream out (g); zb.writeToStream (out, nullptr); }
            Project o; juce::String e;
            loadProjectFile (o, g, e);
            g.deleteFile();
            return o.countInBars;
        };
        CHECK (legacy (false) == 0, "lead-in: an older project with the count-in off opens with none");
        CHECK (legacy (true) == 1, "lead-in: an older project with the count-in on opens with 1 bar");
        f.deleteFile();
    }

   #ifdef RF_TEST_VST3
    // ---- real VST3 hosting: scan, instantiate, process, chain in the engine, save + restore
    {
        juce::AudioPluginFormatManager fm; fm.addDefaultFormats();
        juce::OwnedArray<juce::PluginDescription> found;
        juce::AudioPluginFormat* vst3 = nullptr;
        for (auto* f : fm.getFormats()) if (f->getName() == "VST3") vst3 = f;
        CHECK (vst3 != nullptr, "VST3 hosting compiled in");
        if (vst3) vst3->findAllTypesForFile (found, RF_TEST_VST3);
        CHECK (found.size() == 1 && found[0]->name == "RF Test Gain", "scan finds test VST3 (" + juce::String (found.size()) + ")");
        // the same scan in a separate scanner process, and recovery when the scanner crashes.
        // The scanner is the RiffForge app itself when it's been built (as in real use), else this test program.
        if (vst3)
        {
            auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
            juce::String who = "the test program";
           #ifdef RF_APP_BINARY
            if (juce::File (RF_APP_BINARY).existsAsFile()) { exe = juce::File (RF_APP_BINARY); who = "the RiffForge app"; }
           #endif
            auto scanner = PluginScan::makeOutOfProcessScanner (exe);
            juce::OwnedArray<juce::PluginDescription> viaProcess;
            const bool ok1 = scanner->findPluginTypesFor (*vst3, viaProcess, RF_TEST_VST3);
            struct Crasher : juce::VST3PluginFormat { juce::String getName() const override { return PluginScan::crashForTesting; } } crasher;
            juce::OwnedArray<juce::PluginDescription> none;
            const bool crashed = ! scanner->findPluginTypesFor (crasher, none, "anything");
            juce::OwnedArray<juce::PluginDescription> again;
            const bool ok2 = scanner->findPluginTypesFor (*vst3, again, RF_TEST_VST3);
            scanner->scanFinished();
            CHECK (ok1 && viaProcess.size() == 1 && viaProcess[0]->name == "RF Test Gain" && crashed && ok2 && again.size() == 1,
                   "plugins: " + who + " scans plugins in a separate process, and a plugin that crashes it doesn't stop the scan ("
                   + juce::String ((int) ok1) + juce::String (viaProcess.size()) + juce::String ((int) crashed) + juce::String ((int) ok2) + juce::String (again.size()) + ")");
        }
        if (found.size() == 1)
        {
            juce::String err;
            auto inst = fm.createPluginInstance (*found[0], 48000, 512, err);
            CHECK (inst != nullptr, "instantiate VST3 " + err);
            if (inst)
            {
                inst->prepareToPlay (48000, 512);
                juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.8f);
                inst->processBlock (b, m);
                CHECK (std::abs (b.getSample (0, 100) - 0.4f) < 1e-3f, "VST3 processes audio (0.8 -> " + juce::String (b.getSample (0, 100), 3) + ")");
                inst->releaseResources();
            }

            // through the engine's plugin chain + project save/restore
            AudioEngine eng;
            Project proj = Project::createDemo();
            eng.setProject (&proj);
            bool added = false;
            eng.addPlugin (*found[0], [&] (juce::String e) { added = e.isEmpty(); });
            for (int i = 0; i < 50 && ! added; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            CHECK (added && eng.numPlugins() == 1, "engine adds VST3 to the chain");
            if (added)
            {
                if (auto* p = eng.plugin (0)) if (auto* prm = p->getParameters()[0]) prm->setValueNotifyingHost (0.25f);
                eng.setPluginBypassed (0, true);
                eng.storePluginStates();
                CHECK (proj.plugins.size() == 1 && proj.plugins[0].name == "RF Test Gain" && proj.plugins[0].bypassed, "plugin state stored in project");
                auto pf = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_plug.riffforge");
                saveProjectFile (proj, pf, err);
                Project back; loadProjectFile (back, pf, err);
                {   // 2.4.5: a song's plugins come from this computer's plugin list: not in it, it's missing; in another folder here, it's found
                    AudioEngine eng4; eng4.setProject (&back);
                    auto open4 = [&]
                    {
                        bool finished = false; juce::StringArray gone;
                        eng4.restorePlugins ([&] (juce::StringArray m) { finished = true; gone = m; });
                        for (int i = 0; i < 50 && ! finished; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                        return finished ? gone.joinIntoString (",") : juce::String ("not finished");
                    };
                    const auto unlisted = open4();
                    const int none = eng4.numPlugins();
                    juce::String drumErr;
                    eng4.setDrumPlugin (*found[0], {}, [&] (juce::String e) { drumErr = e; });
                    const auto was = back.plugins[0].descriptionXml;
                    auto elsewhere = *found[0]; elsewhere.fileOrIdentifier = "Z:\\Elsewhere\\RF Test Gain.vst3";
                    back.plugins[0].descriptionXml = elsewhere.createXml()->toString();
                    eng4.knownPlugins.addType (*found[0]);
                    const auto listed = open4();
                    CHECK (unlisted == "RF Test Gain" && none == 0 && drumErr.contains ("plugin list") && listed.isEmpty() && eng4.numPlugins() == 1,
                           "plugins 2.4.5: a song loads the plugins in this computer's list, wherever they're installed, and says which aren't in it");
                    back.plugins[0].descriptionXml = was;
                    eng4.shutdown();
                }
                AudioEngine eng2; eng2.setProject (&back);
                eng2.knownPlugins.addType (*found[0]);
                bool restored = false; juce::StringArray miss;
                eng2.restorePlugins ([&] (juce::StringArray m) { restored = true; miss = m; });
                for (int i = 0; i < 50 && ! restored; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                CHECK (restored && miss.isEmpty() && eng2.numPlugins() == 1 && eng2.isPluginBypassed (0), "plugin restored from saved project");
                if (auto* p = eng2.plugin (0)) CHECK (std::abs (p->getParameters()[0]->getValue() - 0.25f) < 1e-3f, "plugin parameter state restored");
                {   // 2.4.5 (issue #23): closing a song's plugins says so, one at a time, then goes on; none: goes on at once
                    juce::StringArray said; bool closed = false, quick = false;
                    eng2.onPluginClose = [&] { const auto c = eng2.pluginClose(); said.add (c.total == 0 ? juce::String ("done") : c.name + " " + juce::String (c.done + 1) + "/" + juce::String (c.total)); };
                    eng2.closePlugins ([&] { closed = true; });
                    const bool waited = ! closed && eng2.isClosingPlugins() && eng2.numPlugins() == 0;
                    for (int i = 0; i < 100 && ! closed; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    eng2.closePlugins ([&] { quick = true; });
                    CHECK (waited && closed && quick && ! eng2.isClosingPlugins() && said.joinIntoString (",") == "RF Test Gain 1/1,done",
                           "plugins 2.4.5: closing a song's plugins says which and how far, then goes on (" + said.joinIntoString (",") + ")");
                    eng2.onPluginClose = nullptr;
                }
                eng2.shutdown();
            }
            eng.shutdown();
            // undo: a plugin taken out comes back where it was, with its settings and its id
            {
                AudioEngine eng3;
                eng3.knownPlugins.addType (*found[0]);
                Project p3 = Project::createDemo();
                eng3.setProject (&p3);
                auto pump = [] (std::function<bool()> ready) { for (int i = 0; i < 100 && ! ready(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };
                for (int k = 0; k < 3; ++k) { bool in = false; eng3.addPlugin (*found[0], [&] (juce::String) { in = true; }); pump ([&] { return in; }); }
                const auto before = eng3.pluginChain();
                CHECK (before.size() == 3 && before[0].uid.isNotEmpty() && before[0].uid != before[1].uid && before[1].uid != before[2].uid, "undo: every plugin in the chain has an id of its own");
                if (before.size() == 3)
                {
                    eng3.plugin (1)->getParameters()[0]->setValueNotifyingHost (0.75f);
                    eng3.setPluginBypassed (1, true);
                    const auto was = eng3.pluginChain();
                    const auto parked = eng3.pluginState (1);
                    eng3.removePlugin (1);
                    bool back = false; juce::String e3;
                    eng3.insertPlugin (parked, 1, [&] (juce::String e) { back = true; e3 = e; });
                    pump ([&] { return back; });
                    CHECK (back && e3.isEmpty() && eng3.pluginChain() == was && std::abs (eng3.plugin (1)->getParameters()[0]->getValue() - 0.75f) < 1e-3f,
                           "undo: a removed plugin comes back in its place, with its settings, still bypassed");
                    auto turned = was; std::swap (turned[0], turned[2]); turned[1].bypassed = false;
                    eng3.arrangePlugins (turned);
                    CHECK (eng3.pluginChain() == turned, "undo: the chain goes back into the order it had");
                    auto broken = parked; broken.descriptionXml = "<nonsense/>";
                    juce::String e4;
                    eng3.insertPlugin (broken, 0, [&] (juce::String e) { e4 = e; });
                    CHECK (e4.isNotEmpty() && eng3.numPlugins() == 3, "undo: a plugin that can't be loaded says so and leaves the chain alone");
                    // one still loading when another song is opened isn't put into that song
                    bool late = false, opened = false;
                    eng3.insertPlugin (parked, 0, [&] (juce::String) { late = true; });
                    eng3.addPlugin (*found[0], [&] (juce::String) { late = true; });
                    p3.plugins.clear();
                    eng3.restorePlugins ([&] (juce::StringArray) { opened = true; });
                    for (int i = 0; i < 25; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    CHECK (opened && ! late && eng3.numPlugins() == 0, "undo: a plugin still loading isn't put into the next song");
                }
                eng3.shutdown();
            }
        }
    }
   #endif

   #ifdef RF_TEST_VST2
    testVst2();
   #endif
    testPluginMenuNames();

   #ifdef RF_TEST_DRUM_VST3
    // ---- the Virtual Drummer playing a drum instrument plugin (like Kontakt) over MIDI
    {
        juce::AudioPluginFormatManager fm; fm.addDefaultFormats();
        juce::AudioPluginFormat* vst3 = nullptr;
        for (auto* f : fm.getFormats()) if (f->getName() == "VST3") vst3 = f;
        juce::OwnedArray<juce::PluginDescription> found;
        if (vst3) vst3->findAllTypesForFile (found, RF_TEST_DRUM_VST3);
        CHECK (found.size() == 1 && found[0]->isInstrument, "drum plugin: the test drum instrument is found as an instrument");
        if (found.size() == 1)
        {
            auto pump = [] (std::function<bool()> done) { for (int i = 0; i < 200 && ! done(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };
            auto notesHeard = [] (juce::AudioPluginInstance* p, juce::BigInteger& seen)
            {   // the test plugin reports what it heard through its parameters
                const auto& prm = p->getParameters();
                if (prm.size() < 5) return -1;
                const int notes = (int) std::lround (prm[0]->getValue() * 100000.0f);
                const int ids[] = { 24, 36, 38, 42 };
                for (int i = 0; i < 4; ++i) if (prm[i + 1]->getValue() > 0.5f) seen.setBit (ids[i]);
                return notes;
            };
            Project proj = Project::createDemo();
            for (auto& r : proj.riffs) { r.bars = 1; r.drums.crashOnStart = false; r.drums.fill = false; }
            proj.drumKit = Kits::pluginKit;
            if (auto xml = found[0]->createXml()) proj.drumPlugin = { xml->toString(), found[0]->name, {}, false };
            AudioEngine eng;
            eng.setProject (&proj);
            eng.knownPlugins.addType (*found[0]);
            bool loaded = false; juce::String loadErr;
            eng.setDrumPlugin (*found[0], {}, [&] (juce::String e) { loadErr = e; loaded = true; });
            pump ([&] { return loaded; });
            CHECK (loaded && loadErr.isEmpty() && eng.hasDrumPlugin() && eng.drumPluginName() == "RF Test Drum", "drum plugin: loads " + loadErr);
            {   // undo: unloaded and loaded again, it's the same one; the last one asked for wins
                proj.drumPlugin.uid = "drums-1";
                bool again = false;
                eng.setDrumPlugin (*found[0], {}, [&] (juce::String) { again = true; }, "drums-1");
                pump ([&] { return again; });
                const auto parked = eng.drumPluginState();
                CHECK (parked.uid == "drums-1" && parked.stateBase64.isNotEmpty() && parked.descriptionXml == proj.drumPlugin.descriptionXml, "undo: the drum plugin's settings are kept when it goes");
                bool late = false;
                eng.setDrumPlugin (*found[0], {}, [&] (juce::String) { late = true; }, "drums-2");
                eng.clearDrumPlugin();
                for (int i = 0; i < 25; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                CHECK (! late && ! eng.hasDrumPlugin(), "undo: a drum plugin let go while it's still loading stays gone");
                bool back = false; juce::String backErr;
                eng.setDrumPlugin (*found[0], parked.stateBase64, [&] (juce::String e) { back = true; backErr = e; }, parked.uid);
                pump ([&] { return back; });
                CHECK (back && backErr.isEmpty() && eng.hasDrumPlugin() && eng.drumPluginState().uid == "drums-1", "undo: the drum plugin comes back");
            }

            // export: the drum hits go to the plugin as MIDI notes
            juce::AudioBuffer<float> b;
            const bool rendered = eng.renderSong (proj, { proj.riffs[0].id }, -1, 48000, b);
            juce::BigInteger seen;
            const int heard = eng.getDrumPlugin() != nullptr ? notesHeard (eng.getDrumPlugin(), seen) : 0;
            CHECK (rendered && peakOf (b) > 0.1f && heard >= 8 && seen[36] && seen[38] && seen[42],
                   "drum plugin: exports play the drum plugin (" + juce::String (heard) + " notes)");
            // custom note numbers and channel
            proj.drumNotes.kick = 24;
            proj.drumMidiChannel = 10;
            juce::AudioBuffer<float> b2;
            eng.renderSong (proj, { proj.riffs[0].id }, -1, 48000, b2);
            juce::BigInteger seen2; notesHeard (eng.getDrumPlugin(), seen2);
            CHECK (seen2[24], "drum plugin: the note numbers can be changed");
            proj.drumNotes.kick = 36;
            proj.drumMidiChannel = 1;
            // the drum volume of the riff applies, and muting the drums silences the plugin
            proj.riffs[0].drumMute = true;
            juce::AudioBuffer<float> b3;
            eng.renderSong (proj, { proj.riffs[0].id }, -1, 48000, b3);
            CHECK (peakOf (b3) < 1e-4f, "drum plugin: muted drums send no notes");
            proj.riffs[0].drumMute = false;

            // live: the plugin plays along through the audio callback
            FakeDevice dev;
            eng.projectChanged();
            eng.audioDeviceAboutToStart (&dev);
            eng.play (PlayMode::loop, proj.riffs[0].id);
            juce::AudioBuffer<float> inBuf (2, 256), outBuf (2, 256);
            inBuf.clear();
            float pk = 0;
            for (int blk = 0; blk < 200; ++blk)
            {
                eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                pk = juce::jmax (pk, outBuf.getMagnitude (0, 256));
            }
            eng.stop();
            eng.audioDeviceStopped();
            CHECK (pk > 0.05f && eng.drumNotesSent() > 0, "drum plugin: plays live (peak " + juce::String (pk, 2) + ", " + juce::String (eng.drumNotesSent()) + " notes sent)");
            // TEST SOUND plays through the plugin while stopped
            {
                FakeDevice dev2;
                eng.audioDeviceAboutToStart (&dev2);
                for (int blk = 0; blk < 40; ++blk) eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                const int before = eng.drumNotesSent();
                eng.testDrumPlugin();
                float tp = 0;
                for (int blk = 0; blk < 200; ++blk)
                {
                    eng.audioDeviceIOCallbackWithContext (inBuf.getArrayOfReadPointers(), 2, outBuf.getArrayOfWritePointers(), 2, 256, {});
                    tp = juce::jmax (tp, outBuf.getMagnitude (0, 256));
                }
                eng.audioDeviceStopped();
                CHECK (tp > 0.05f && eng.drumNotesSent() - before == 3, "drum plugin: TEST SOUND plays kick, snare and hi-hat while stopped");
            }

            // saved with the song and loaded again (with its settings)
            eng.storePluginStates();
            auto pf = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_drumplug.riffforge");
            juce::String err;
            saveProjectFile (proj, pf, err);
            Project back; loadProjectFile (back, pf, err);
            AudioEngine eng2; eng2.setProject (&back);
            eng2.knownPlugins.addType (*found[0]);
            bool restored = false; juce::StringArray miss;
            eng2.restorePlugins ([&] (juce::StringArray m) { restored = true; miss = m; });
            pump ([&] { return restored; });
            juce::BigInteger seen3;
            const int kept = eng2.getDrumPlugin() != nullptr ? notesHeard (eng2.getDrumPlugin(), seen3) : -1;
            CHECK (restored && miss.isEmpty() && eng2.hasDrumPlugin() && back.drumKit == Kits::pluginKit && kept > 0,
                   "drum plugin: saved with the song and restored with its state (" + juce::String (kept) + " notes remembered)");
            eng2.shutdown();

            // a song whose drum plugin isn't loaded plays Black Pearl instead
            Project pearl = proj; pearl.drumKit = "Black Pearl";
            juce::AudioBuffer<float> withPearl, withMissing;
            renderOffline (pearl, { pearl.riffs[0].id }, -1, 48000, withPearl);
            renderOffline (proj, { proj.riffs[0].id }, -1, 48000, withMissing);      // no plugin given
            bool same = withPearl.getNumSamples() == withMissing.getNumSamples();
            for (int i = 0; same && i < withPearl.getNumSamples(); ++i) same = std::abs (withPearl.getSample (0, i) - withMissing.getSample (0, i)) < 1e-4f;
            CHECK (same, "drum plugin: without the plugin, Black Pearl plays");
            eng.shutdown();
        }
    }
   #endif

    // ---- tap tempo maths
    {
        TapTempo t;
        for (int i = 0; i < 8; ++i) t.tap (1000 + i * 500.0);
        CHECK (t.ready() && std::abs (t.bpm() - 120.0) < 0.01, "tap tempo: steady 500 ms taps = 120 BPM (" + juce::String (t.bpm(), 2) + ")");
        TapTempo jitter;
        const double offs[] = { 0, 0.468, 0.951, 1.425, 1.902, 2.391, 2.857, 3.336 };   // ~126 BPM with human timing
        for (double o : offs) jitter.tap (5000 + o * 1000);
        CHECK (std::abs (jitter.bpm() - 125.8) < 1.5, "tap tempo: human-timed taps read ~126 BPM (" + juce::String (jitter.bpm(), 1) + ")");
        TapTempo missed;
        for (double ms : { 0.0, 600.0, 1200.0, 2400.0, 3000.0, 3600.0, 4200.0 }) missed.tap (10000 + ms);   // one skipped beat
        CHECK (std::abs (missed.bpm() - 100.0) < 0.5, "tap tempo: a missed tap is ignored (" + juce::String (missed.bpm(), 2) + ")");
        TapTempo pause;
        for (int i = 0; i < 4; ++i) pause.tap (i * 500.0);
        for (int i = 0; i < 4; ++i) pause.tap (10000 + i * 750.0);     // 2 s+ pause, then 80 BPM
        CHECK (pause.count() == 4 && std::abs (pause.bpm() - 80.0) < 0.01, "tap tempo: a pause starts over (" + juce::String (pause.bpm(), 2) + ")");
        TapTempo few; few.tap (0); few.tap (500); few.tap (1000);
        CHECK (! few.ready(), "tap tempo: needs at least 4 taps");
    }

    // ---- export formats: encode a 3 s tone, then decode / inspect the file
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_export");
        dir.createDirectory();
        for (auto& info : Export::formats())
        {
            const double sr = info.sampleRate > 0 ? info.sampleRate : 48000.0;   // (lossless: the song's own rate)
            juce::AudioBuffer<float> tone (2, (int) (3 * sr));
            for (int i = 0; i < tone.getNumSamples(); ++i)
            {
                const float v = 0.5f * std::sin (2.0f * 3.14159265f * 440.0f * (float) i / (float) sr);
                tone.setSample (0, i, v); tone.setSample (1, i, v);
            }
            auto f = dir.getChildFile (juce::String ("tone_") + juce::String ((int) info.format) + info.ext);
            juce::String err;
            const bool wrote = Export::write (tone, sr, f, info.format, err);
            CHECK (wrote && f.getSize() > 2000, juce::String ("export ") + info.label + " (" + juce::String (f.getSize()) + " bytes) " + err);
            if (! wrote) continue;
            if (info.format == Export::Format::opus)
            {
                juce::MemoryBlock mb; f.loadFileAsData (mb);
                const auto* d = static_cast<const juce::uint8*> (mb.getData());
                const bool header = mb.getSize() > 64 && memcmp (d, "OggS", 4) == 0 && memcmp (d + 28, "OpusHead", 8) == 0;
                // granule position of the last Ogg page = samples at 48 kHz (+ pre-skip)
                juce::int64 granule = -1;
                for (size_t i = mb.getSize() - 27; i > 0; --i)
                    if (memcmp (d + i, "OggS", 4) == 0) { granule = (juce::int64) juce::ByteOrder::littleEndianInt64 (d + i + 6); break; }
                const double secs = granule / 48000.0;
                CHECK (header && std::abs (secs - 3.0) < 0.1, "Opus file is valid Ogg Opus, " + juce::String (secs, 3) + " s");
                continue;
            }
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (! r)
            {
                // No AAC decoder available to the tests on this OS: check it's a real MP4/M4A container instead.
                juce::MemoryBlock mb; f.loadFileAsData (mb);
                const auto* d = static_cast<const char*> (mb.getData());
                const bool mp4 = mb.getSize() > 12 && memcmp (d + 4, "ftyp", 4) == 0;
                CHECK (info.format == Export::Format::aac && mp4, juce::String (info.label) + " is a valid MP4 container (ftyp header)");
                continue;
            }
            juce::AudioBuffer<float> back (2, (int) r->lengthInSamples);
            r->read (&back, 0, (int) r->lengthInSamples, 0, true, true);
            const double secs = (double) r->lengthInSamples / r->sampleRate;
            const float pk = back.getMagnitude (0, back.getNumSamples());
            CHECK (std::abs (secs - 3.0) < 0.15 && pk > 0.35f && pk < 0.7f,
                   juce::String ("decode ") + info.label + ": " + juce::String (secs, 3) + " s, peak " + juce::String (pk, 2));
        }
       #if JUCE_MAC || JUCE_WINDOWS
        CHECK (Export::find (Export::Format::aac) != nullptr, "AAC/M4A offered on this platform");
       #else
        CHECK (Export::find (Export::Format::aac) == nullptr, "AAC/M4A hidden on Linux (no system encoder)");
       #endif
    }

    // ---- 1.2.0: clean new projects + variable layers
    {
        auto d = Project::createDefault();
        CHECK (d.song.empty() && d.riffs.size() == 1 && d.riffs[0].name == "Riff 1", "new project: empty song, one riff called Riff 1 (like the riffs CREATE makes)");
        auto& d0 = d.riffs[0];
        CHECK (d0.numLayers() == 0 && d0.takes.empty() && d0.mix.empty(), "new project: no layers yet, like RiffWorks (recording makes the first)");
        for (auto n : { "Rhythm 1", "Rhythm 2", "Lead" }) Project::addLayer (d0, n);
        CHECK (d0.takes.size() == 3 && d0.mix.size() == 3, "riff has one take and mix per layer");
        const int added = Project::addLayer (d0);
        CHECK (added == 3 && d0.names[3] == "Layer 4" && d0.takes.size() == 4, "add layer");
        d0.takes[1] = "t-r2";
        d0.takes[2] = "t-lead";
        Project::removeLayer (d0, 1);
        CHECK (d0.numLayers() == 3 && d0.names[1] == "Lead" && d0.takes[1] == "t-lead" && d0.takes.size() == 3, "delete layer removes its name, take and mix");
        for (int i = 0; i < 120; ++i) Project::addLayer (d0);
        CHECK (d0.numLayers() == kMaxLayers && kMaxLayers == 99, "layer limit holds at 99 a riff");

        // a 99-layer riff round-trips, and renders a take on the last layer
        auto buf16 = std::make_shared<juce::AudioBuffer<float>> (2, 48000);
        for (int i = 0; i < 48000; ++i) { buf16->setSample (0, i, 0.25f); buf16->setSample (1, i, 0.25f); }
        d.takes["last"] = { buf16, 48000.0 };
        d0.takes[98] = "last";
        d0.names[98] = "Last One";
        auto f16 = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_99.riffforge");
        juce::String e16; saveProjectFile (d, f16, e16);
        Project d2; loadProjectFile (d2, f16, e16);
        CHECK (d2.riffs[0].numLayers() == 99 && d2.riffs[0].takes[98] == "last" && d2.riffs[0].names[98] == "Last One", "99-layer riff saves and loads");
        d2.song = { { d2.riffs[0].id, 1 } };   // stems are by the layer names the song uses
        juce::AudioBuffer<float> o16; renderOffline (d2, { d2.riffs[0].id }, d2.layerNamesInSong().indexOf ("Last One"), 48000, o16);
        CHECK (peakOf (o16) > 0.15f, "take on layer 99 renders (as its stem)");
    }

    // ---- animated backgrounds
    {
        const Ambient::Colours cols { juce::Colour (0xff0b1424), juce::Colour (0xff9fdcff), juce::Colour (0xffe6f4ff), juce::Colour (0xffc9b8ff) };
        for (auto kind : { Ambient::Kind::snow, Ambient::Kind::fire, Ambient::Kind::rain, Ambient::Kind::storm, Ambient::Kind::petals, Ambient::Kind::leaves, Ambient::Kind::moon,
                           Ambient::Kind::city, Ambient::Kind::meteors, Ambient::Kind::aurora, Ambient::Kind::synthwave,
                           Ambient::Kind::ocean, Ambient::Kind::desert, Ambient::Kind::lava, Ambient::Kind::street, Ambient::Kind::doom, Ambient::Kind::kaiju, Ambient::Kind::backdrop })
            for (bool frosted : { false, true })
            {
                Ambient a;
                a.setKind (kind, cols);
                a.setSize (640, 400);
                a.warmUp (5.0f);
                if (kind == Ambient::Kind::storm) a.strikeForTesting();
                juce::Image img (juce::Image::RGB, 640, 400, true);
                { juce::Graphics g (img); a.paint (g, frosted); }
                // the scene should not be one flat colour, and something bright should be in it
                juce::Colour first = img.getPixelAt (0, 0);
                bool varied = false; float brightest = 0;
                for (int y = 0; y < 400; y += 4) for (int x = 0; x < 640; x += 4)
                {
                    auto c = img.getPixelAt (x, y);
                    varied = varied || c != first;
                    brightest = juce::jmax (brightest, c.getBrightness());
                }
                const char* names[] = { "", "glass backdrop", "snow", "fire", "rain", "storm", "petals", "leaves", "earth from the moon", "neon city", "starry sky", "northern lights", "synthwave sunset",
                                        "deep blue", "desert highway", "lava flow", "rainy street", "doom is many things", "minus zero" };
                const juce::String name = juce::String (names[(int) kind]) + (frosted ? " (frosted)" : "");
                CHECK (varied && brightest > 0.25f, "background: " + name + " draws a scene (brightest " + juce::String (brightest, 2) + ")");
            }
        // particles keep moving and stay in the window after a long run
        Ambient s; s.setKind (Ambient::Kind::snow, cols); s.setSize (300, 200);
        for (int i = 0; i < 30 * 120; ++i) s.step (1.0f / 30.0f);
        juce::Image img (juce::Image::RGB, 300, 200, true);
        { juce::Graphics g (img); s.paint (g, false); }
        int lit = 0; for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) lit += img.getPixelAt (x, y).getBrightness() > 0.5f;
        CHECK (lit > 20, "background: snow is still falling after 2 minutes (" + juce::String (lit) + " bright pixels)");
        // the starry sky: meteors come on their own, and showers bring several at once
        {
            Ambient m; m.setKind (Ambient::Kind::meteors, cols); m.setSize (800, 500);
            int most = 0;
            for (int i = 0; i < 30 * 20; ++i) { m.step (1.0f / 30.0f); most = juce::jmax (most, m.numMeteors()); }
            Ambient sh; sh.setKind (Ambient::Kind::meteors, cols); sh.setSize (800, 500);
            sh.meteorShowerForTesting();
            CHECK (most >= 1 && sh.numMeteors() >= 2, "background: meteors fall, and a shower brings several (" + juce::String (sh.numMeteors()) + ")");
            // the scene changes from frame to frame
            Ambient c; c.setKind (Ambient::Kind::city, cols); c.setSize (640, 400); c.warmUp (2.0f);
            juce::Image f1 (juce::Image::RGB, 640, 400, true), f2 (juce::Image::RGB, 640, 400, true);
            { juce::Graphics g (f1); c.paint (g, false); }
            c.warmUp (0.5f);
            { juce::Graphics g (f2); c.paint (g, false); }
            int diff = 0; for (int y = 0; y < 400; y += 2) for (int x = 0; x < 640; x += 2) diff += f1.getPixelAt (x, y) != f2.getPixelAt (x, y);
            CHECK (diff > 100, "background: the neon city moves (" + juce::String (diff) + " pixels changed)");
            for (auto kind : { Ambient::Kind::aurora, Ambient::Kind::synthwave, Ambient::Kind::ocean, Ambient::Kind::desert, Ambient::Kind::lava, Ambient::Kind::street, Ambient::Kind::doom, Ambient::Kind::kaiju })
            {
                Ambient m2; m2.setKind (kind, cols); m2.setSize (640, 400); m2.warmUp (2.0f);
                juce::Image a1 (juce::Image::RGB, 640, 400, true), a2 (juce::Image::RGB, 640, 400, true);
                { juce::Graphics g (a1); m2.paint (g, false); }
                m2.warmUp (0.5f);
                { juce::Graphics g (a2); m2.paint (g, false); }
                int moved = 0; for (int y = 0; y < 400; y += 2) for (int x = 0; x < 640; x += 2) moved += a1.getPixelAt (x, y) != a2.getPixelAt (x, y);
                static const std::map<Ambient::Kind, const char*> what { { Ambient::Kind::aurora, "the northern lights move" }, { Ambient::Kind::synthwave, "the synthwave grid rolls" },
                    { Ambient::Kind::ocean, "the deep blue sways" }, { Ambient::Kind::desert, "the desert highway rolls" }, { Ambient::Kind::lava, "the lava flows" }, { Ambient::Kind::street, "the rainy street rains" },
                    { Ambient::Kind::doom, "the rune ring turns" }, { Ambient::Kind::kaiju, "the plates rise and sink" } };
                CHECK (moved > 100, "background: " + juce::String (what.at (kind)) + " (" + juce::String (moved) + " pixels changed)");
            }
        }
        // developer aid: RF_AMBIENT_SHOTS=<folder> saves full-size frames of the sky scenes
        if (auto dir = juce::SystemStats::getEnvironmentVariable ("RF_AMBIENT_SHOTS", {}); dir.isNotEmpty())
            for (auto kind : { Ambient::Kind::moon, Ambient::Kind::city, Ambient::Kind::meteors, Ambient::Kind::aurora, Ambient::Kind::synthwave,
                               Ambient::Kind::ocean, Ambient::Kind::desert, Ambient::Kind::lava, Ambient::Kind::street, Ambient::Kind::doom, Ambient::Kind::kaiju })
                for (bool frosted : { false, true })
                {
                    Ambient a; a.setKind (kind, cols); a.setSize (1600, 1000); a.warmUp (6.0f);
                    if (kind == Ambient::Kind::meteors) a.meteorShowerForTesting();
                    juce::Image img (juce::Image::RGB, 1600, 1000, true);
                    { juce::Graphics g (img); a.paint (g, frosted); }
                    if (! frosted) { auto st = a.stripForTesting(); auto pc = st.getPixelAt (800, st.getHeight() - 60); std::cout << "STRIP " << st.getWidth() << "x" << st.getHeight() << " " << pc.toDisplayString (true) << "\n"; }
                    auto f = juce::File (dir).getChildFile ("sky" + juce::String ((int) kind) + (frosted ? "f" : "") + ".png");
                    f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o);
                }
        // blur keeps the image's overall brightness
        juce::Image b (juce::Image::RGB, 40, 40, true);
        { juce::Graphics g (b); g.fillAll (juce::Colours::black); g.setColour (juce::Colours::white); g.fillRect (10, 10, 20, 20); }
        double before = 0, after = 0;
        for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) before += b.getPixelAt (x, y).getBrightness();
        Ambient::boxBlur (b, 3, 2);
        for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) after += b.getPixelAt (x, y).getBrightness();
        CHECK (std::abs (after - before) / before < 0.08 && b.getPixelAt (9, 20).getBrightness() > 0.2f, "background: frosted blur softens edges and keeps brightness");
    }

    // ---- software update
    {
        using namespace Update;
        auto isExec = [] (const juce::File& f)
        {
            std::error_code ec;
            const auto perms = std::filesystem::status (f.getFullPathName().toStdString(), ec).permissions();
            return ! ec && (perms & std::filesystem::perms::owner_exec) != std::filesystem::perms::none;
        };
        CHECK (normaliseVersion ("v1.4.0") == "1.4.0" && normaliseVersion ("RiffForge 1.3") == "1.3" && normaliseVersion ("1.2.0.") == "1.2.0", "update: version tags normalise");
        CHECK (compareVersions ("1.10.0", "1.9.9") > 0 && compareVersions ("v1.4", "1.4.0") == 0 && compareVersions ("1.3.0", "1.4.0") < 0
               && compareVersions ("2.0", "1.99.99") > 0, "update: versions compare numerically");
        CHECK (compareVersions ("2.4.4", "2.4.4-beta.1") > 0 && compareVersions ("v2.4.4-beta.2", "2.4.4-beta.1") > 0 && compareVersions ("2.4.4-beta.1", "v2.4.4-beta.1") == 0
               && compareVersions ("2.4.4-beta.10", "2.4.4-beta.9") > 0 && compareVersions ("2.4.5-beta.1", "2.4.4") > 0 && compareVersions ("2.4.3", "2.4.4-beta.1") < 0
               && compareVersions ("RiffForge 2.4.3: AMP FORGE", "2.4.3") == 0 && preRelease ("v2.4.4-beta.1") == "beta.1" && preRelease ("v2.4.4").isEmpty(),
               "update: a test build comes before its release (2.4.4-beta.1 < 2.4.4), so a beta tester is offered it");

        const juce::String json = R"({"tag_name":"v1.4.0","name":"RiffForge 1.4.0","draft":false,"prerelease":false,
            "html_url":"https://github.com/WebDevHero2010/RiffForge/releases/tag/v1.4.0","body":"## RiffForge 1.4.0\n### New\n- **Updater** with [notes](https://x.y)\n",
            "assets":[{"name":"RiffForge-v1.4.0-Linux.zip","browser_download_url":"https://github.com/a/Linux.zip","size":100,"digest":"sha256:AB12"},
                      {"name":"RiffForge-v1.4.0-macOS.zip","browser_download_url":"https://github.com/a/macOS.zip","size":200,"digest":null},
                      {"name":"RiffForge-v1.4.0-Windows.zip","browser_download_url":"https://github.com/a/Windows.zip","size":300},
                      {"name":"RiffForge-v1.4.0-x86_64.AppImage","browser_download_url":"https://github.com/a/x.AppImage","size":400},
                      {"name":"evil.zip","browser_download_url":"http://insecure/evil.zip","size":1}]})";
        auto rel = parseRelease (json);
        CHECK (rel.valid && rel.version == "1.4.0" && rel.assets.size() == 4, "update: release JSON parses (plain-http asset dropped)");
        CHECK (rel.assets[0].sha256 == "ab12" && rel.assets[1].sha256.isEmpty(), "update: SHA-256 digests read");
        CHECK (pickAsset (rel, Kind::windowsZip)->size == 300 && pickAsset (rel, Kind::macZip)->size == 200
               && pickAsset (rel, Kind::linuxZip)->size == 100 && pickAsset (rel, Kind::linuxAppImage)->size == 400, "update: right download picked for each system");
        CHECK (! parseRelease (json.replace ("\"prerelease\":false", "\"prerelease\":true")).valid, "update: pre-releases are ignored");
        const auto notes = plainNotes (rel.notes);
        CHECK (notes.contains ("NEW") && notes.contains ("Updater with notes") && ! notes.contains ("**") && ! notes.contains ("https://x.y"), "update: release notes made readable");

        // checksum verification
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_update_test");
        tmp.deleteRecursively(); tmp.createDirectory();
        auto dl = tmp.getChildFile ("dl.bin");
        dl.replaceWithText ("hello riffforge");
        Asset good { "dl.bin", "https://x", sha256Of (dl), dl.getSize() };
        juce::String err;
        CHECK (verify (dl, good, err), "update: matching download verifies");
        auto bad = good; bad.sha256 = juce::String::repeatedString ("0", 64);
        CHECK (! verify (dl, bad, err) && err.contains ("checksum"), "update: tampered download is rejected");
        auto shortA = good; shortA.size += 5;
        CHECK (! verify (dl, shortA, err) && err.contains ("incomplete"), "update: incomplete download is rejected");
        CHECK (sha256Of (dl).length() == 64 && sha256Of (dl) == juce::SHA256 (juce::String ("hello riffforge").toUTF8()).toHexString(), "update: SHA-256 of a file is correct");

        // install plans
        {
            auto appDir = tmp.getChildFile ("apps"); appDir.createDirectory();
            auto img = appDir.getChildFile ("RiffForge-1.3.0-x86_64.AppImage"); img.replaceWithText ("old");
            auto p = planInstallFor (Kind::linuxAppImage, img, { "RiffForge-1.4.0-x86_64.AppImage", "https://x", {}, 1 }, "1.3.0");
            CHECK (p.canInstall && p.newTarget.getFileName() == "RiffForge-1.4.0-x86_64.AppImage", "update: versioned AppImage gets the new name");
            auto plain = appDir.getChildFile ("RiffForge.AppImage"); plain.replaceWithText ("old");
            CHECK (planInstallFor (Kind::linuxAppImage, plain, { "RiffForge-1.4.0-x86_64.AppImage", "https://x", {}, 1 }, "1.3.0").newTarget == plain,
                   "update: renamed AppImage keeps its name");
           #if ! JUCE_WINDOWS   // a macOS path; meaningless on Windows
            auto trans = planInstallFor (Kind::macZip, juce::File ("/private/var/folders/x/AppTranslocation/ABC/d/RiffForge.app"), {}, "1.3.0");
            CHECK (! trans.canInstall && trans.reason.contains ("Applications"), "update: translocated mac app is told to move to Applications");
           #endif
        }

        err.clear();
        // End to end: stage a real download and run the real installer script against a fake install.
        auto runScript = [] (Kind k, const juce::File& script) -> int
        {
            juce::ChildProcess p;
            const bool ok = k == Kind::windowsZip ? p.start ("cmd.exe /d /c \"\"" + script.getFullPathName() + "\"\"", 0)
                                                  : p.start (juce::StringArray { "/bin/sh", script.getFullPathName() }, 0);
            if (! ok || ! p.waitForProcessToFinish (120000)) return -1;
            return (int) p.getExitCode();
        };
        const juce::int64 deadPid = 3999999;   // not running: the script shouldn't wait
        auto makeZip = [] (const juce::File& zipFile, std::vector<std::pair<juce::String, juce::String>> files)
        {
            juce::ZipFile::Builder b;
            std::vector<juce::File> srcs;
            auto src = zipFile.getSiblingFile ("zipsrc"); src.deleteRecursively(); src.createDirectory();
            for (auto& [path, text] : files) { auto f = src.getChildFile (path); f.getParentDirectory().createDirectory(); f.replaceWithText (text); b.addFile (f, 9, path); }
            zipFile.deleteFile();
            juce::FileOutputStream out (zipFile);
            b.writeToStream (out, nullptr);
        };
       #if JUCE_WINDOWS
        {
            auto inst = tmp.getChildFile ("Install Dir"); inst.createDirectory();
            inst.getChildFile ("RiffForge.exe").replaceWithText ("old");
            inst.getChildFile ("keep.txt").replaceWithText ("user file");
            auto zip = tmp.getChildFile ("RiffForge-v9-Windows.zip");
            makeZip (zip, { { "RiffForge.exe", "new" }, { "RiffForge.pdb", "symbols" } });
            juce::File staged;
            const bool st = stage (Kind::windowsZip, zip, tmp.getChildFile ("staged"), staged, err);
            CHECK (st, "update (Windows): zip unpacked " + err);
            auto plan = planInstallFor (Kind::windowsZip, inst.getChildFile ("RiffForge.exe"), {}, "1.3.0");
            auto script = writeScript (Kind::windowsZip, makeScript (Kind::windowsZip, deadPid, staged, plan, false), tmp);
            const int code = runScript (Kind::windowsZip, script);
            CHECK (code == 0 && inst.getChildFile ("RiffForge.exe").loadFileAsString().trim() == "new" && inst.getChildFile ("RiffForge.pdb").existsAsFile()
                   && inst.getChildFile ("keep.txt").existsAsFile(), "update (Windows): installer script replaced RiffForge.exe (exit " + juce::String (code) + ")");
        }
       #elif JUCE_MAC
        {
            auto apps = tmp.getChildFile ("Applications"); apps.createDirectory();
            auto oldApp = apps.getChildFile ("RiffForge.app");
            oldApp.getChildFile ("Contents/MacOS").createDirectory();
            oldApp.getChildFile ("Contents/MacOS/RiffForge").replaceWithText ("old");
            oldApp.getChildFile ("Contents/Resources").createDirectory();
            oldApp.getChildFile ("Contents/Resources/stale.txt").replaceWithText ("x");
            // build the "release" zip the way GitHub's would be unpacked: RiffForge.app at the top
            auto rel2 = tmp.getChildFile ("release"); rel2.createDirectory();
            auto newApp = rel2.getChildFile ("RiffForge.app");
            newApp.getChildFile ("Contents/MacOS").createDirectory();
            auto exe = newApp.getChildFile ("Contents/MacOS/RiffForge"); exe.replaceWithText ("new"); exe.setExecutePermission (true);
            auto zip = tmp.getChildFile ("RiffForge-v9-macOS.zip");
            juce::ChildProcess z; z.start (juce::StringArray { "/usr/bin/ditto", "-c", "-k", "--keepParent", newApp.getFullPathName(), zip.getFullPathName() }, 0); z.waitForProcessToFinish (60000);
            juce::File staged;
            const bool st = stage (Kind::macZip, zip, tmp.getChildFile ("staged"), staged, err);
            CHECK (st, "update (macOS): zip unpacked with ditto " + err);
            auto plan = planInstallFor (Kind::macZip, oldApp, {}, "1.3.0");
            CHECK (plan.canInstall, "update (macOS): install plan OK " + plan.reason);
            auto script = writeScript (Kind::macZip, makeScript (Kind::macZip, deadPid, staged, plan, false), tmp);
            const int code = runScript (Kind::macZip, script);
            auto installedExe = oldApp.getChildFile ("Contents/MacOS/RiffForge");
            CHECK (code == 0 && installedExe.loadFileAsString().trim() == "new" && isExec (installedExe)
                   && ! oldApp.getChildFile ("Contents/Resources/stale.txt").exists() && ! apps.getChildFile ("RiffForge.app.updating-old").exists(),
                   "update (macOS): installer script swapped in the new RiffForge.app (exit " + juce::String (code) + ")");
        }
       #else
        {
            // AppImage: versioned name is replaced by the new versioned name
            auto apps = tmp.getChildFile ("apps2"); apps.createDirectory();
            auto img = apps.getChildFile ("RiffForge-1.3.0-x86_64.AppImage"); img.replaceWithText ("old");
            auto dlImg = tmp.getChildFile ("RiffForge-1.4.0-x86_64.AppImage"); dlImg.replaceWithText ("new appimage");
            juce::File staged;
            CHECK (stage (Kind::linuxAppImage, dlImg, tmp.getChildFile ("staged"), staged, err), "update (Linux AppImage): staged");
            auto plan = planInstallFor (Kind::linuxAppImage, img, { dlImg.getFileName(), "https://x", {}, 1 }, "1.3.0");
            auto script = writeScript (Kind::linuxAppImage, makeScript (Kind::linuxAppImage, deadPid, staged, plan, false), tmp);
            const int code = runScript (Kind::linuxAppImage, script);
            auto now = apps.getChildFile ("RiffForge-1.4.0-x86_64.AppImage");
            CHECK (code == 0 && now.loadFileAsString().trim() == "new appimage" && isExec (now) && ! img.exists(),
                   "update (Linux AppImage): installer script replaced the AppImage (exit " + juce::String (code) + ")");

            // plain Linux build from the zip
            auto bin = apps.getChildFile ("RiffForge"); bin.replaceWithText ("old"); bin.setExecutePermission (true);
            auto zip = tmp.getChildFile ("RiffForge-v9-Linux.zip");
            makeZip (zip, { { "RiffForge", "new binary" } });
            CHECK (stage (Kind::linuxZip, zip, tmp.getChildFile ("staged2"), staged, err) && isExec (staged), "update (Linux): zip unpacked, executable");
            auto plan2 = planInstallFor (Kind::linuxZip, bin, {}, "1.3.0");
            auto script2 = writeScript (Kind::linuxZip, makeScript (Kind::linuxZip, deadPid, staged, plan2, false), tmp);
            const int code2 = runScript (Kind::linuxZip, script2);
            CHECK (code2 == 0 && bin.loadFileAsString().trim() == "new binary" && isExec (bin),
                   "update (Linux): installer script replaced the program (exit " + juce::String (code2) + ")");
        }
       #endif
       #if ! JUCE_WINDOWS
        {
            // a stand-in "RiffForge" that keeps running for 2 s: the installer must wait for it
            juce::ChildProcess sleeper;
            sleeper.start (juce::StringArray { "/bin/sh", "-c", "echo $$; exec sleep 2 >/dev/null" }, juce::ChildProcess::wantStdOut);
            juce::String pidLine;
            for (int i = 0; i < 50 && pidLine.isEmpty(); ++i) { char buf[32] = {}; const int n = sleeper.readProcessOutput (buf, 31); if (n > 0) pidLine = juce::String (buf, (size_t) n).trim(); else juce::Thread::sleep (20); }
            auto bin = tmp.getChildFile ("waitapp").getChildFile ("RiffForge");
            bin.getParentDirectory().createDirectory(); bin.replaceWithText ("old");
            auto newBin = tmp.getChildFile ("waitnew"); newBin.replaceWithText ("new");
            auto plan = planInstallFor (Kind::linuxZip, bin, {}, "1.3.0");
            auto script = writeScript (Kind::linuxZip, makeScript (Kind::linuxZip, pidLine.getLargeIntValue(), newBin, plan, false), tmp.getChildFile ("w"));
            const auto t0 = juce::Time::getMillisecondCounter();
            juce::ChildProcess inst;
            inst.start (juce::StringArray { "/bin/sh", script.getFullPathName() }, 0);
            juce::Thread::sleep (500);
            const bool replacedEarly = bin.loadFileAsString().trim() == "new";
            sleeper.waitForProcessToFinish (10000);
            inst.waitForProcessToFinish (30000);
            const int code = replacedEarly ? -2 : (int) inst.getExitCode();
            const auto waited = juce::Time::getMillisecondCounter() - t0;
            CHECK (pidLine.getLargeIntValue() > 0 && code == 0 && waited > 1200 && bin.loadFileAsString().trim() == "new",
                   "update: installer waits for RiffForge to quit before replacing it (" + juce::String ((int) waited) + " ms, pid " + pidLine + ", code " + juce::String (code) + ")");
        }
       #endif
        // the script waits while RiffForge is still running (our own PID never exits during the test)
        {
            auto k = currentKind() == Kind::linuxAppImage ? Kind::linuxZip : currentKind();
            auto s2 = makeScript (k, currentProcessId(), tmp.getChildFile ("nothing"), {}, false);
            CHECK (s2.contains (juce::String (currentProcessId())), "update: script waits for this RiffForge to quit");
        }

        // live check against GitHub (skipped when offline / rate-limited)
        Release live; juce::String liveErr;
        // Informational only: GitHub's live state changes under us (e.g. a release whose downloads are
        // still being built - including the very build running these tests), so this never fails the run.
        if (checkLatest (live, liveErr))
        {
            const bool all = pickAsset (live, Kind::windowsZip) && pickAsset (live, Kind::macZip) && pickAsset (live, Kind::linuxZip) && pickAsset (live, Kind::linuxAppImage);
            if (! all)
                std::cout << "SKIP  update: GitHub's latest release (" << live.version << ") is still getting its downloads attached\n";
            else
            {
                CHECK (compareVersions (live.version, "1.3.0") >= 0, "update: GitHub's latest release (" + live.version + ") has a download for every system");
                bool digests = true; for (auto& a : live.assets) digests = digests && a.sha256.length() == 64;
                CHECK (digests, "update: GitHub lists a SHA-256 for every download");
                // real download through the same code path the app uses, then the checksum check
                const Asset* smallest = nullptr;
                for (auto& a : live.assets) if (smallest == nullptr || a.size < smallest->size) smallest = &a;
                auto dlFile = tmp.getChildFile ("live").getChildFile (smallest->name);
                juce::int64 lastSeen = 0;
                juce::String dlErr;
                if (download (smallest->url, dlFile, smallest->size, [&lastSeen] (juce::int64 d, juce::int64) { lastSeen = d; return true; }, dlErr))
                    CHECK (verify (dlFile, *smallest, dlErr) && lastSeen == smallest->size,
                           "update: downloaded " + smallest->name + " (" + juce::String (smallest->size / 1048576.0, 1) + " MB) and its SHA-256 matches " + dlErr);
                else std::cout << "SKIP  update: live download (" << dlErr << ")\n";
            }
        }
        else std::cout << "SKIP  update: live GitHub check (" << liveErr << ")\n";
        tmp.deleteRecursively();
    }


    // ---- 2.4.4: FX strips (layer, riff and song)
    {
        const double sr = 44100;
        auto sine = [sr] (juce::AudioBuffer<float>& b, double hz, float level)
        {
            for (int c = 0; c < b.getNumChannels(); ++c)
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, level * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr));
        };
        auto rmsOf = [] (const juce::AudioBuffer<float>& b, int from, int len)
        {
            double e = 0; len = juce::jmin (len, b.getNumSamples() - from);
            for (int i = from; i < from + len; ++i) e += (double) b.getSample (0, i) * b.getSample (0, i);
            return std::sqrt (e / juce::jmax (1, len));
        };
        auto finite = [] (const juce::AudioBuffer<float>& b)
        {
            for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
            return true;
        };
        auto run = [sr] (FxProcessor& p, const FxStrip& fx, juce::AudioBuffer<float>& b, double bpm = 120)
        {
            for (int at = 0; at < b.getNumSamples(); at += 512)
            {
                const int n = juce::jmin (512, b.getNumSamples() - at);
                p.process (fx, b.getWritePointer (0, at), b.getWritePointer (1, at), n, bpm);
            }
            juce::ignoreUnused (sr);
        };
        // the settings
        FxStrip f;
        CHECK (! f.active() && f.summary().isEmpty() && f.toVar().getDynamicObject()->getProperties().size() == 0, "fx: a new strip is all off, and saves as nothing");
        f.reverb.on = true; f.reverb.mix = 40; f.delay.on = true; f.delay.sync = "1/8"; f.filter.type = "high";
        const auto back = FxStrip::fromVar (juce::JSON::parse (juce::JSON::toString (f.toVar())));
        CHECK (back == f && back.active() && back.numOn() == 2 && back.summary() == "Delay, Reverb", "fx: saved and read back the same (" + back.summary() + ")");
        CHECK (std::abs (FxStrip::delayMs (f.delay, 120) - 250.0f) < 0.01f && std::abs (FxStrip::delayMs ({ true, 300, "off" }, 120) - 300.0f) < 0.01f,
               "fx: a delay in time with the riff (an eighth at 120 BPM is 250 ms)");
        {
            auto bad = juce::JSON::parse (R"({"eq":{"on":true,"low":99,"midFreq":-5},"mod":{"type":"warp"},"delay":{"feedback":500}})");
            const auto g = FxStrip::fromVar (bad);
            CHECK (g.eq.on && g.eq.low == 15 && g.eq.midFreq == 200 && g.mod.type == "chorus" && g.delay.feedback == 95, "fx: values from a file are kept in range");
        }

        FxProcessor p; p.prepare (sr, 512);
        // nothing on: untouched
        {
            juce::AudioBuffer<float> a (2, 4096), b (2, 4096); sine (a, 440, 0.5f); b.makeCopyOf (a);
            run (p, FxStrip(), b);
            bool same = true; for (int i = 0; i < 4096; ++i) same = same && a.getSample (0, i) == b.getSample (0, i);
            CHECK (same, "fx: a strip with nothing on leaves the sound as it is");
        }
        // filter: a low-pass at 500 Hz keeps 100 Hz and cuts 8 kHz
        {
            FxStrip x; x.filter.on = true; x.filter.cutoff = 500; x.filter.resonance = 0;
            juce::AudioBuffer<float> lo (2, 8192), hi (2, 8192); sine (lo, 100, 0.5f); sine (hi, 8000, 0.5f);
            p.reset(); run (p, x, lo); p.reset(); run (p, x, hi);
            CHECK (rmsOf (lo, 4096, 4096) > 0.3 && rmsOf (hi, 4096, 4096) < 0.01, "fx: the low-pass filter passes the lows and cuts the highs");
            x.filter.type = "high"; sine (lo, 100, 0.5f); p.reset(); run (p, x, lo);
            CHECK (rmsOf (lo, 4096, 4096) < 0.05, "fx: the high-pass filter cuts the lows");
        }
        // EQ: +12 dB on the lows raises 60 Hz by about 12 dB and leaves 2 kHz alone
        {
            FxStrip x; x.eq.on = true; x.eq.low = 12;
            juce::AudioBuffer<float> lo (2, 16384), mid (2, 16384); sine (lo, 60, 0.05f); sine (mid, 2000, 0.05f);
            p.reset(); run (p, x, lo); p.reset(); run (p, x, mid);
            const double gLo = juce::Decibels::gainToDecibels (rmsOf (lo, 8192, 8192) / (0.05 / std::sqrt (2.0)));
            const double gMid = juce::Decibels::gainToDecibels (rmsOf (mid, 8192, 8192) / (0.05 / std::sqrt (2.0)));
            CHECK (gLo > 10.5 && gLo < 12.5 && std::abs (gMid) < 1.0, "fx: the EQ's low shelf boosts the lows (" + juce::String (gLo, 1) + " dB) and not the mids (" + juce::String (gMid, 1) + " dB)");
        }
        // compressor: a loud sine is brought down, a quiet one is left
        {
            FxStrip x; x.comp.on = true; x.comp.threshold = -20; x.comp.ratio = 10;
            juce::AudioBuffer<float> loud (2, 22050), quiet (2, 22050); sine (loud, 200, 0.9f); sine (quiet, 200, 0.02f);
            p.reset(); run (p, x, loud); p.reset(); run (p, x, quiet);
            CHECK (rmsOf (loud, 11025, 11025) < 0.25 && std::abs (rmsOf (quiet, 11025, 11025) - 0.02 / std::sqrt (2.0)) < 0.002, "fx: the compressor turns loud parts down and leaves quiet ones");
        }
        // delay: an impulse comes back after 250 ms (an eighth at 120 BPM), and again quieter
        {
            FxStrip x; x.delay.on = true; x.delay.sync = "1/8"; x.delay.feedback = 50; x.delay.mix = 100;
            juce::AudioBuffer<float> b (2, 44100); b.clear(); b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
            p.reset(); run (p, x, b, 120);
            const float e1 = b.getMagnitude (0, 11000, 200), e2 = b.getMagnitude (0, 22030, 200), between = b.getMagnitude (0, 2000, 8000);
            CHECK (e1 > 0.2f && e2 > 0.05f && e2 < e1 && between < 1e-4f, "fx: the delay repeats on the beat, each repeat quieter");
            // switched off and on again: nothing left over from before
            juce::AudioBuffer<float> z (2, 22050); z.clear();
            run (p, FxStrip(), z); run (p, x, z, 120);
            CHECK (z.getMagnitude (0, z.getNumSamples()) < 1e-6f, "fx: a slot switched on again starts clean");
        }
        // reverb: a tail after an impulse; ping-pong delay: the first echo on the left, the next on the right
        {
            FxStrip x; x.reverb.on = true; x.reverb.mix = 50;
            juce::AudioBuffer<float> b (2, 44100); b.clear(); b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
            p.reset(); run (p, x, b);
            CHECK (rmsOf (b, 4410, 8820) > 1e-4, "fx: the reverb rings on after the sound");
            FxStrip y; y.delay.on = true; y.delay.time = 100; y.delay.pingPong = true; y.delay.feedback = 60; y.delay.mix = 100;
            juce::AudioBuffer<float> c (2, 22050); c.clear(); c.setSample (0, 0, 1.0f); c.setSample (1, 0, 1.0f);
            p.reset(); run (p, y, c);
            CHECK (c.getMagnitude (0, 4400, 200) > 0.2f && c.getMagnitude (1, 4400, 200) < 1e-3f && c.getMagnitude (1, 8810, 200) > 0.1f,
                   "fx: ping-pong echoes go left, then right");
        }
        // everything on, loud noise: no blow-ups, nothing that isn't a number
        {
            FxStrip x;
            for (auto& id : FxStrip::slotIds()) x.setOn (id, true);
            x.drive.amount = 10; x.filter.resonance = 10; x.delay.feedback = 95; x.comp.makeup = 24;
            juce::Random rnd (7);
            bool ok = true;
            for (auto type : { "soft", "hard", "fuzz", "crush" })
                for (auto mt : { "chorus", "flanger", "tremolo", "vibrato" })
                {
                    x.drive.type = type; x.mod.type = mt;
                    juce::AudioBuffer<float> b (2, 22050);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, rnd.nextFloat() * 2 - 1);
                    p.reset(); run (p, x, b);
                    ok = ok && finite (b) && b.getMagnitude (0, b.getNumSamples()) < 200.0f;   // (+24 dB makeup on a resonant filter is loud: but it doesn't run away)
                }
            CHECK (ok, "fx: every slot on, flat out, on loud noise: stays finite and bounded");
        }
        // ---- 2.4.5: RiffWorks' effects in RIFF FX
        {
            FxStrip x;
            x.filter.mode = "sequence"; x.filter.numSteps = 6; x.filter.steps[2] = 0.33f; x.eq.lowCut = 80; x.eq.highFreq = 3000;
            x.mod.type = "phaser"; x.mod.shape = "random"; x.mod.sync = "1/2"; x.reverb.type = "spring";
            x.drive.type = "bands"; x.drive.bands[2].shape = "fuzz"; x.drive.bands[0].level = -6; x.drive.lowX = 250;
            x.delay.mode = "taps"; x.delay.taps[2].level = 40; x.delay.taps[3].steps = 7; x.delay.damping = 20; x.delay.sync = "1/16";
            const auto back2 = FxStrip::fromVar (juce::JSON::parse (juce::JSON::toString (x.toVar())));
            CHECK (back2 == x, "fx 2.4.5: the new settings (sequence, cuts, shapes, sync, reverb type, 3 bands, 4 taps) save and read back the same");
            CHECK (std::abs (FxStrip::modHz (x.mod, 120) - 1.0f) < 1e-4f && std::abs (FxStrip::tapMs (x.delay, 3, 120) - 875.0f) < 0.5f,
                   "fx 2.4.5: synced modulation and taps follow the tempo (a half note at 120 is 1 Hz; 7 sixteenths are 875 ms)");
            // triplets (final 2.4.5): at 120 a beat is 500 ms, so 1/8T = 166.7 ms, 1/16T = 83.3 ms; a 1/4T sweep is 3 Hz, 1/16T 12 Hz
            FxStrip t; t.delay.sync = "1/8t"; t.mod.sync = "1/16t";
            FxStrip t2; t2.delay.sync = "1/16t"; t2.mod.sync = "1/4t"; t2.mod.type = "tremolo";
            const auto backT = FxStrip::fromVar (juce::JSON::parse (juce::JSON::toString (t.toVar())));
            CHECK (std::abs (FxStrip::delayMs (t.delay, 120) - 500.0f / 3.0f) < 0.01f && std::abs (FxStrip::delayMs (t2.delay, 120) - 500.0f / 6.0f) < 0.01f
                       && std::abs (FxStrip::modHz (t.mod, 120) - 12.0f) < 1e-3f && std::abs (FxStrip::modHz (t2.mod, 120) - 3.0f) < 1e-3f
                       && backT == t && backT.delay.sync == "1/8t" && backT.mod.sync == "1/16t",
                   "fx 2.4.5: triplet sync (1/8T, 1/16T delays; 1/4T..1/16T sweeps) follows the tempo and saves and reads back");
        }
        {   // EQ cuts
            FxStrip x; x.eq.on = true; x.eq.lowCut = 200; x.eq.highCut = 2500;
            juce::AudioBuffer<float> lo (2, 16384), mid (2, 16384), hi (2, 16384); sine (lo, 50, 0.1f); sine (mid, 800, 0.1f); sine (hi, 8000, 0.1f);
            p.reset(); run (p, x, lo); p.reset(); run (p, x, mid); p.reset(); run (p, x, hi);
            const double ref = 0.1 / std::sqrt (2.0);
            const double gLo = juce::Decibels::gainToDecibels (rmsOf (lo, 8192, 8192) / ref), gMid = juce::Decibels::gainToDecibels (rmsOf (mid, 8192, 8192) / ref),
                         gHi = juce::Decibels::gainToDecibels (rmsOf (hi, 8192, 8192) / ref);
            CHECK (gLo < -18 && gHi < -15 && std::abs (gMid) < 1.5, "fx 2.4.5: the EQ's low and high cuts (50 Hz " + juce::String (gLo, 1) + " dB, 800 Hz " + juce::String (gMid, 1) + ", 8 kHz " + juce::String (gHi, 1) + ")");
        }
        {   // envelope wah: played hard, the filter opens (more of a 3 kHz tone gets through, for its level)
            FxStrip x; x.filter.on = true; x.filter.type = "low"; x.filter.cutoff = 300; x.filter.resonance = 0; x.filter.mode = "envelope"; x.filter.sensitivity = 10;
            juce::AudioBuffer<float> soft (2, 8192), hard (2, 8192); sine (soft, 3000, 0.01f); sine (hard, 3000, 0.8f);
            p.reset(); run (p, x, soft); p.reset(); run (p, x, hard);
            const double gs = rmsOf (soft, 4096, 4096) / (0.01 / std::sqrt (2.0)), gh = rmsOf (hard, 4096, 4096) / (0.8 / std::sqrt (2.0));
            CHECK (gh > gs * 4, "fx 2.4.5: the envelope wah opens up on a hard note (" + juce::String (gs, 3) + " soft, " + juce::String (gh, 3) + " hard)");
            // sequence: the steps take turns, in time (a step up lets the tone through, a step down doesn't)
            x.filter.mode = "sequence"; x.filter.numSteps = 4; x.filter.stepLength = "1/8"; x.filter.steps = { 1, 0, 1, 0, 0, 0, 0, 0 };
            juce::AudioBuffer<float> b (2, 44100); sine (b, 3000, 0.3f);
            p.reset(); run (p, x, b, 120);   // a step: an eighth at 120 BPM, 11025 samples
            const double up = rmsOf (b, 3000, 6000), down = rmsOf (b, 11025 + 3000, 6000);
            CHECK (up > down * 4, "fx 2.4.5: the sequence wah steps in time with the riff (" + juce::String (up, 3) + " on, " + juce::String (down, 3) + " off)");
        }
        {   // tremolo on a square, in time: it dips nearly to nothing; auto-pan moves the sound from side to side
            FxStrip x; x.mod.on = true; x.mod.type = "tremolo"; x.mod.shape = "square"; x.mod.sync = "1/4"; x.mod.depth = 100; x.mod.mix = 100;
            juce::AudioBuffer<float> b (2, 44100); sine (b, 440, 0.5f);
            p.reset(); run (p, x, b, 120);
            float lowest = 1;
            for (int at = 0; at + 441 < 44100; at += 441) lowest = juce::jmin (lowest, b.getMagnitude (0, at, 441));
            CHECK (lowest < 0.05f, "fx 2.4.5: a square-wave tremolo in time dips to almost nothing (" + juce::String (lowest, 3) + ")");
            x.mod.type = "autopan"; x.mod.shape = "sine"; sine (b, 440, 0.5f);
            p.reset(); run (p, x, b, 120);
            float most = 0;
            for (int at = 0; at + 441 < 44100; at += 441) most = juce::jmax (most, std::abs (b.getMagnitude (0, at, 441) - b.getMagnitude (1, at, 441)));
            CHECK (most > 0.3f, "fx 2.4.5: auto-pan moves the sound between left and right");
        }
        {   // reverb types: each rings on, a spring has little low end in its tail
            bool all = true;
            for (auto type : { "room", "hall", "plate", "spring", "shiny" })
            {
                FxStrip x; x.reverb.on = true; x.reverb.mix = 50; x.reverb.type = type;
                juce::AudioBuffer<float> b (2, 44100); b.clear(); b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
                p.reset(); run (p, x, b);
                all = all && rmsOf (b, 4410, 8820) > 1e-4 && finite (b);
            }
            CHECK (all, "fx 2.4.5: every reverb type rings on after the sound");
            // the level of the dry sound: the same with any type (and a room's as before)
            double lv[2]; int k = 0;
            for (auto type : { "room", "plate" })
            {
                FxStrip x; x.reverb.on = true; x.reverb.mix = 25; x.reverb.type = type;
                juce::AudioBuffer<float> b (2, 4096); b.clear(); b.setSample (0, 3000, 1.0f);   // (before its echoes come back)
                p.reset(); run (p, x, b);
                lv[k++] = b.getSample (0, 3000);
            }
            CHECK (std::abs (lv[0] - lv[1]) < 1e-3, "fx 2.4.5: a reverb type keeps the dry sound at the room's level (" + juce::String (lv[0], 3) + ", " + juce::String (lv[1], 3) + ")");
            // Beta 3: a new reverb keeps the dry at its real level (no +5 dB); one saved before keeps its old level
            {
                FxStrip x; x.reverb.on = true; x.reverb.mix = 25;
                juce::AudioBuffer<float> b (2, 4096); b.clear(); b.setSample (0, 3000, 1.0f);
                p.reset(); run (p, x, b);
                const float now = b.getSample (0, 3000);
                auto saved = x.toVar();
                saved["reverb"].getDynamicObject()->removeProperty ("legacyDry");   // as saved before Beta 3
                const auto old = FxStrip::fromVar (saved);
                juce::AudioBuffer<float> c (2, 4096); c.clear(); c.setSample (0, 3000, 1.0f);
                p.reset(); run (p, old, c);
                const float before = c.getSample (0, 3000);
                CHECK (std::abs (now - 0.9125f) < 0.01f && std::abs (before - 1.825f) < 0.02f && old.reverb.legacyDry && ! x.reverb.legacyDry
                       && FxStrip::fromVar (x.toVar()) == x && FxStrip::fromVar (old.toVar()) == old,
                       "fx beta 3: a new reverb's dry is at its real level (" + juce::String (now, 3) + "); one from an older song keeps its old level (" + juce::String (before, 3) + ")");
            }
        }
        {   // 4 taps: tap 1 echoes on the left only; tap 3 starts on the right and bounces to the left at tap 2's time
            FxStrip x; x.delay.on = true; x.delay.mode = "taps"; x.delay.feedback = 60; x.delay.mix = 100;
            for (auto& t : x.delay.taps) t.level = 0;
            x.delay.taps[0] = { 100, 100, 2 };
            juce::AudioBuffer<float> b (2, 22050); b.clear(); b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
            p.reset(); run (p, x, b);
            CHECK (b.getMagnitude (0, 4400, 200) > 0.2f && b.getMagnitude (1, 1, 22049) < 1e-4f, "fx 2.4.5: tap 1 echoes on the left only");
            x.delay.taps[0].level = 0; x.delay.taps[2] = { 100, 100, 2 }; x.delay.taps[1].time = 150;
            b.clear(); b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
            p.reset(); run (p, x, b);
            CHECK (b.getMagnitude (1, 4400, 200) > 0.2f && b.getMagnitude (0, 4400, 200) < 1e-3f && b.getMagnitude (0, 11025, 200) > 0.05f && b.getMagnitude (0, 2000, 8000) < 1e-3f,
                   "fx 2.4.5: tap 3 starts on the right and bounces to the left after tap 2's time");
        }
        {   // 3 bands: flat, it's the sound as it was; the mid band down cuts 1 kHz and not 100 Hz
            FxStrip x; x.drive.on = true; x.drive.type = "bands";
            juce::AudioBuffer<float> lo (2, 16384), mid (2, 16384); sine (lo, 100, 0.1f); sine (mid, 1000, 0.1f);
            p.reset(); run (p, x, mid);
            const double ref = 0.1 / std::sqrt (2.0), flat = juce::Decibels::gainToDecibels (rmsOf (mid, 8192, 8192) / ref);
            x.drive.bands[1].level = -24; sine (mid, 1000, 0.1f);
            p.reset(); run (p, x, lo); p.reset(); run (p, x, mid);
            const double gLo = juce::Decibels::gainToDecibels (rmsOf (lo, 8192, 8192) / ref), gMid = juce::Decibels::gainToDecibels (rmsOf (mid, 8192, 8192) / ref);
            CHECK (std::abs (flat) < 1.0 && std::abs (gLo) < 1.5 && gMid < -15, "fx 2.4.5: 3 bands: flat " + juce::String (flat, 1) + " dB; mid band down: 100 Hz " + juce::String (gLo, 1) + ", 1 kHz " + juce::String (gMid, 1));
        }
        {   // everything new on, flat out, on noise
            FxStrip x;
            for (auto& id : FxStrip::slotIds()) x.setOn (id, true);
            x.filter.resonance = 10; x.filter.sensitivity = 10; x.delay.feedback = 95; x.drive.type = "bands";
            for (auto& b : x.drive.bands) { b.drive = 36; b.comp = 10; b.level = 12; b.shape = "fuzz"; }
            for (auto& t : x.delay.taps) t.level = 100;
            x.eq.lowCut = 300; x.eq.highCut = 2500; x.delay.mode = "taps";
            juce::Random rnd (11);
            bool ok = true;
            for (auto mode : { "envelope", "sequence" })
                for (auto mt : { "phaser", "autopan", "lowpass", "bandpass", "highpass", "chorus" })
                    for (auto shape : { "sine", "square", "random" })
                    {
                        x.filter.mode = mode; x.mod.type = mt; x.mod.shape = shape; x.reverb.type = juce::String (mt) == "phaser" ? "shiny" : "spring";
                        juce::AudioBuffer<float> b (2, 11025);
                        for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, rnd.nextFloat() * 2 - 1);
                        p.reset(); run (p, x, b);
                        ok = ok && finite (b) && b.getMagnitude (0, b.getNumSamples()) < 200.0f;
                    }
            CHECK (ok, "fx 2.4.5: every new option on, flat out, on loud noise: stays finite and bounded");
        }
        {   // RiffWorks' effects (keys as in real songs: a compressor and EQ on a layer, a "Shiny" reverb, TripWire)
            juce::StringArray why;
            const std::map<juce::String, juce::String> layer {
                { "Compressor.bypass", "on" }, { "Compressor.threshold", "15.000000" }, { "Compressor.ratio", "4.000000" }, { "Compressor.attack", "10.000000" }, { "Compressor.release", "100.000000" },
                { "Eq.bypass", "on" }, { "Eq.LowCutFreq", "50" }, { "Eq.LowShelfFreq", "60" }, { "Eq.LowShelfGain", "4.500000" }, { "Eq.PeakFreq", "off" }, { "Eq.PeakGain", "1.800000" },
                { "Eq.HighShelfFreq", "off" }, { "Eq.HighCutFreq", "off" },
                { "Reverb.bypass", "on" }, { "Reverb.reverbtype", "Shiny" }, { "Reverb.size", "0.950000" }, { "Reverb.damping", "0.475000" }, { "Reverb.mix", "0.085000" },
                { "Echo.bypass", "off" }, { "Modulator.bypass", "off" } };
            const auto f1 = RiffWorks::effectsFrom (layer, why);
            CHECK (f1.comp.on && f1.comp.threshold == -15 && f1.comp.ratio == 4 && f1.comp.makeup > 0
                   && f1.eq.on && f1.eq.lowCut == 50 && f1.eq.lowFreq == 60 && f1.eq.low == 4.5f && f1.eq.mid == 0 && f1.eq.highCut == 0
                   && f1.reverb.on && f1.reverb.type == "shiny" && std::abs (f1.reverb.size - 95) < 0.01f && std::abs (f1.reverb.mix - 8.5f) < 0.01f
                   && ! f1.delay.on && ! f1.mod.on && ! f1.filter.on, "riffworks 2.4.5: a layer's compressor, EQ and reverb come across as its FX");
            const std::map<juce::String, juce::String> trip {
                { "Overdrive.bypass", "on" }, { "Overdrive.LowCrossoverFreq", "400.000000" }, { "Overdrive.HighCrossoverFreq", "4000.000000" },
                { "Overdrive.MidLevel.MidLevel", "0.547565" }, { "Overdrive.MidDrive.MidDrive", "17.782795" }, { "Overdrive.HighCompression", "4.649998" },
                { "Overdrive.HighDistortionOn", "on" }, { "Overdrive.HighDistortionShape", "Fuzz" }, { "Overdrive.LowDistortionOn", "off" } };
            const auto f2 = RiffWorks::effectsFrom (trip, why);
            CHECK (f2.drive.on && f2.drive.type == "bands" && std::abs (f2.drive.bands[1].level + 5.23f) < 0.05f && std::abs (f2.drive.bands[1].drive - 25.0f) < 0.05f
                   && f2.drive.bands[2].shape == "fuzz" && f2.drive.bands[0].shape == "off" && std::abs (f2.drive.bands[2].comp - 4.65f) < 0.01f,
                   "riffworks 2.4.5: TripWire comes across as the 3-band drive");
            CHECK (! RiffWorks::effectsFrom ({ { "Compressor.bypass", "off" }, { "Compressor.threshold", "15" } }, why).active(), "riffworks 2.4.5: an effect that's off in RiffWorks stays off");
        }
        // ---- in the song: a riff with one layer (a click at the start)
        Project song;
        Riff r = song.makeRiff ("Verse");
        CHECK (r.fxOff, "fx: a new riff starts with RIFF FX off");
        r.fxOff = false;   // (RIFF FX on: these tests are about it)
        r.bpm = 120; r.bars = 1; r.beatsPerBar = 4; r.drums.enabled = false; r.bass.enabled = false;
        r.names = { "Gtr" }; r.takes = { "click" }; r.mix.assign (1, LayerMix()); r.mix[0].volume = 1.0f;
        {
            Take t; t.sampleRate = sr;
            auto a = std::make_shared<juce::AudioBuffer<float>> (2, (int) sr * 2); a->clear();
            for (int i = 0; i < 64; ++i) { a->setSample (0, i, 0.5f); a->setSample (1, i, 0.5f); }
            t.audio = a; song.takes["click"] = t;
        }
        song.riffs.push_back (r); song.song = { { r.id, 1 } };
        juce::AudioBuffer<float> plain, layerFx, riffFx, songFx, stem;
        renderOffline (song, song.songSegments(), -1, sr, plain);
        song.riffs[0].mix[0].fx.delay = { true, 250, "off", 0, 50, false };
        renderOffline (song, song.songSegments(), -1, sr, layerFx);
        CHECK (plain.getMagnitude (0, 11000, 300) < 1e-4f && layerFx.getMagnitude (0, 11000, 300) > 0.05f, "fx: a layer's FX are heard in the song (its echo)");
        // the riff's FX: on the whole riff; the song's FX: in the mix, not in stems
        song.riffs[0].mix[0].fx = {};
        song.riffs[0].fx.delay = { true, 500, "off", 0, 50, false };
        renderOffline (song, song.songSegments(), -1, sr, riffFx);
        CHECK (riffFx.getMagnitude (0, 22000, 300) > 0.05f && riffFx.getMagnitude (0, 11000, 300) < 1e-4f, "fx: the riff's FX are heard on its layers");
        song.riffs[0].fx = {};
        song.songFx.delay = { true, 750, "off", 0, 50, false };
        renderOffline (song, song.songSegments(), -1, sr, songFx);
        renderOffline (song, song.songSegments(), 0, sr, stem);
        CHECK (songFx.getMagnitude (0, 33000, 300) > 0.05f && stem.getMagnitude (0, 33000, 300) < 1e-4f, "fx: the song's FX are in the mix but not in a stem");
        // drums and bass through the riff's FX, or not: a low-pass on the riff takes the hi-hats with it
        {
            Project d = song; d.songFx = {};
            auto& dr = d.riffs[0];
            dr.drums = song.makeRiff ("x").drums; dr.drums.enabled = true; dr.mix[0].mute = true;
            juce::AudioBuffer<float> without, through, layersOnly;
            renderOffline (d, d.songSegments(), -1, sr, without);
            dr.fx.filter = { true, "low", 150, 0 };
            renderOffline (d, d.songSegments(), -1, sr, through);
            dr.fxDrums = dr.fxBass = false;
            renderOffline (d, d.songSegments(), -1, sr, layersOnly);
            auto bright = [] (const juce::AudioBuffer<float>& b) { double e = 0; for (int i = 1; i < b.getNumSamples(); ++i) { const double v = b.getSample (0, i) - b.getSample (0, i - 1); e += v * v; } return e; };
            CHECK (bright (without) > 0 && bright (through) < bright (without) * 0.05 && std::abs (bright (layersOnly) - bright (without)) < bright (without) * 0.01,
                   "fx: the riff's FX take in the drums when that's on, and leave them when it's off");
        }
        // saved with the song and read back; MIX TO ALL RIFFS leaves FX, COPY TO ALL RIFFS copies them
        {
            Project q = song;
            q.riffs[0].mix[0].fx.reverb.on = true; q.riffs[0].fx.eq.on = true; q.riffs[0].fxDrums = false; q.riffs[0].fxOff = true; q.riffs[0].mix[0].fxOff = true;
            Riff other = q.makeRiff ("Chorus"); other.names = { "Gtr", "Lead" }; other.takes = { "", "" }; other.mix.assign (2, LayerMix());
            q.riffs.push_back (other);
            auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_fx_test.riffforge");
            juce::String err; Project loaded;
            const bool ok = saveProjectFile (q, file, err) && loadProjectFile (loaded, file, err);
            file.deleteFile();
            CHECK (ok && loaded.riffs[0].mix[0].fx == q.riffs[0].mix[0].fx && loaded.riffs[0].fx == q.riffs[0].fx && ! loaded.riffs[0].fxDrums && loaded.riffs[0].fxBass && loaded.riffs[0].fxOff && loaded.riffs[0].mix[0].fxOff
                   && loaded.songFx == q.songFx && ! loaded.riffs[1].mix[0].fx.active(), "fx: layer, riff and song FX are saved with the song " + err);
            Project::copyMixByName (q.riffs[0], q.riffs[1]);
            CHECK (! q.riffs[1].mix[0].fx.active(), "fx: MIX TO ALL RIFFS doesn't copy FX");
            CHECK (Project::copyFxByName (q.riffs[0], 0, q.riffs[1]) == 1 && q.riffs[1].mix[0].fx == q.riffs[0].mix[0].fx && ! q.riffs[1].mix[1].fx.active(),
                   "fx: COPY TO ALL RIFFS gives the FX to the layers with that name");
        }
        // a layer's own plugins (PLUGINS drawer): saved with the song, each back with an id of its own;
        // their settings aren't an undo step, and MIX TO ALL RIFFS leaves them where they are
        {
            Project q = song;
            q.riffs[0].mix[0].plugins = { { "<PLUGIN name=\"Echo\"/>", "Echo", "c3RhdGU=", false, "a" }, { "<PLUGIN name=\"Comp\"/>", "Comp", "", true, "b" } };
            auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_layer_plugins_test.riffforge");
            juce::String err; Project loaded;
            const bool ok = saveProjectFile (q, file, err) && loadProjectFile (loaded, file, err);
            file.deleteFile();
            const auto& lp = ok ? loaded.riffs[0].mix[0].plugins : std::vector<PluginSlotState>();
            CHECK (lp.size() == 2 && lp[0].name == "Echo" && lp[0].stateBase64 == "c3RhdGU=" && ! lp[0].bypassed && lp[1].bypassed
                   && lp[0].uid.isNotEmpty() && lp[0].uid != lp[1].uid,
                   "plugins: a layer's own plugins are saved with the song " + err);
            auto a = q.riffs[0].mix[0], b = a;
            b.plugins[0].stateBase64 = "b3RoZXI=";
            CHECK (a == b, "plugins: a plugin's settings changing isn't a change to the layer's mix (no undo step)");
            b.plugins[1].bypassed = false;
            CHECK (! (a == b), "plugins: switching one on or off is");
            Riff other = q.riffs[0];
            other.id = "other"; other.mix[0].plugins.clear();
            Project::copyMixByName (q.riffs[0], other);
            CHECK (other.mix[0].plugins.empty(), "plugins: MIX TO ALL RIFFS doesn't copy a layer's plugins");
        }
        // 2.4.5: FX presets: built-in ones, and your own (saved, replaced by name, deleted)
        {
            bool allOn = true; juce::StringArray names;
            for (auto& p : FxPresets::builtIn()) { allOn = allOn && p.fx.active() && p.fx == FxStrip::fromVar (p.fx.toVar()); names.addIfNotAlreadyThere (p.name); }
            CHECK (FxPresets::builtIn().size() >= 10 && allOn && names.size() == (int) FxPresets::builtIn().size(),
                   "fx presets: RiffForge's own all do something, have their own names, and survive saving");
            juce::PropertySet ps;
            CHECK (FxPresets::mine (ps).empty(), "fx presets: none of your own to start with");
            FxStrip a; a.reverb.on = true; a.reverb.size = 77;
            FxStrip b; b.delay.on = true; b.delay.sync = "1/8";
            FxPresets::save (ps, "Verb", a); FxPresets::save (ps, "Echo", b); FxPresets::save (ps, "verb", b);
            const auto got = FxPresets::mine (ps);
            CHECK (got.size() == 2 && got[0].name == "Echo" && got[1].name == "verb" && got[1].fx == b && got[0].fx == b,
                   "fx presets: saved, in name order; the same name again replaces it");
            FxPresets::remove (ps, "Echo");
            CHECK (FxPresets::mine (ps).size() == 1 && FxPresets::mine (ps)[0].name == "verb", "fx presets: deleted");
        }
        // 2.4.5: time-stretching takes: the same pitch, the new length; a riff's takes follow its tempo, always from the original
        {
            const double ssr = 48000;
            auto tone = [&] (int len)
            {
                auto b = std::make_shared<juce::AudioBuffer<float>> (2, len);
                for (int i = 0; i < len; ++i) b->setSample (0, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / ssr));
                b->copyFrom (1, 0, *b, 0, 0, len);
                return b;
            };
            // frequency from the zero crossings over the middle half
            auto freq = [&] (const juce::AudioBuffer<float>& b)
            {
                const int n = b.getNumSamples(), a = n / 4, z = 3 * n / 4;
                int cross = 0;
                for (int i = a + 1; i < z; ++i) cross += (b.getSample (0, i - 1) < 0) != (b.getSample (0, i) < 0);
                return cross / 2.0 / ((z - a) / ssr);
            };
            auto src = tone (96000);
            std::vector<const float*> ch { src->getReadPointer (0), src->getReadPointer (1) };
            auto out = TimeStretch::stretch (ch, 96000, 120000, ssr, true);
            juce::AudioBuffer<float> ob (2, 120000);
            if (out.size() == 2) for (int c = 0; c < 2; ++c) ob.copyFrom (c, 0, out[(size_t) c].data(), 120000);
            const double f = freq (ob);
            const float rmsIn = src->getRMSLevel (0, 0, 96000), rmsOut = ob.getRMSLevel (0, 24000, 72000);
            CHECK (out.size() == 2 && std::abs (f - 440.0) < 4.0 && std::abs (juce::Decibels::gainToDecibels (rmsOut / rmsIn)) < 1.5f,
                   "time-stretch: 25% longer, still 440 Hz, as loud (" + juce::String (f, 1) + " Hz)");

            Project sp;
            Riff r = sp.makeRiff ("Stretch test");
            r.bpm = 120; r.bars = 2; r.beatsPerBar = 4; r.beatUnit = 4;
            while (r.numLayers() < 2) Project::addLayer (r);
            const int len = (int) std::llround (sp.riffSeconds (r) * ssr);   // 4 s
            Take t; t.audio = tone (len); t.sampleRate = ssr;
            auto dry = std::make_shared<juce::AudioBuffer<float>> (1, len); dry->copyFrom (0, 0, *t.audio, 0, 0, len); t.dry = dry;
            sp.takes["orig"] = t;
            r.takes[0] = "orig";
            sp.riffs = { r }; sp.song = { { r.id, 1 } };
            auto stretchTo = [&] (double to)
            {
                auto& rr = sp.riffs[0];
                auto plan = TakeStretch::plan (sp, rr.id, rr.bpm, to);
                juce::String err;
                rr.bpm = to;
                return TakeStretch::render (plan, err) ? TakeStretch::apply (sp, plan) : -1;
            };
            const int n1 = stretchTo (100);
            const auto id1 = sp.riffs[0].takes[0];
            const auto& t1 = sp.takes[id1];
            CHECK (n1 == 1 && id1 != "orig" && t1.audio->getNumSamples() == (int) std::llround (len * 1.2) && t1.dry != nullptr && t1.dry->getNumSamples() == t1.audio->getNumSamples()
                   && sp.stretches[id1].from == "orig" && std::abs (sp.stretches[id1].ratio - 1.2) < 1e-9 && sp.riffs[0].takes[1].isEmpty(),
                   "time-stretch: 120 to 100 BPM makes the take (and its dry guitar) 20% longer; the original is kept");
            stretchTo (150);
            const auto id2 = sp.riffs[0].takes[0];
            CHECK (sp.stretches[id2].from == "orig" && std::abs (sp.stretches[id2].ratio - 0.8) < 1e-9 && sp.takes[id2].audio->getNumSamples() == (int) std::llround (len * 0.8),
                   "time-stretch: stretching again starts from the original recording");
            {   // saved and opened: the stretched take, where it came from, and the original
                const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_stretch_test.riffforge");
                juce::String err; Project back;
                const bool ok = saveProjectFile (sp, file, err) && loadProjectFile (back, file, err);
                file.deleteFile();
                CHECK (ok && back.stretches.count (id2) && back.stretches[id2].from == "orig" && back.takes.count ("orig") && back.takes.count (id2),
                       "time-stretch: saved with the song, original included " + err);
            }
            CHECK (stretchTo (120) == 1 && sp.riffs[0].takes[0] == "orig", "time-stretch: back at the tempo it was recorded at, it plays the original again");
            auto stale = TakeStretch::plan (sp, sp.riffs[0].id, 120, 90);
            juce::String err;
            TakeStretch::render (stale, err);
            sp.riffs[0].bpm = 95;   // (the tempo moved on meanwhile)
            CHECK (TakeStretch::apply (sp, stale) == 0 && sp.riffs[0].takes[0] == "orig", "time-stretch: a stretch for a tempo that's since changed isn't used");
        }
        // 2.4.5: loudness (EBU R128 / BS.1770): the EBU's own test (a 1 kHz sine at -23 dBFS is -23 LUFS), and normalising
        {
            auto sine = [] (double sr, float dbfs, double secs)
            {
                juce::AudioBuffer<float> b (2, (int) (sr * secs));
                const float a = juce::Decibels::decibelsToGain (dbfs);
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (0, i, a * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr));
                b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
                return b;
            };
            auto s48 = sine (48000, -23.0f, 10), s44 = sine (44100, -23.0f, 10);
            const double l48 = Loudness::integrated (s48, 48000), l44 = Loudness::integrated (s44, 44100);
            CHECK (std::abs (l48 + 23.0) < 0.1 && std::abs (l44 + 23.0) < 0.1,
                   "loudness: a 1 kHz sine at -23 dBFS measures -23 LUFS, at 48k and 44.1k (" + juce::String (l48, 2) + ", " + juce::String (l44, 2) + ")");
            juce::AudioBuffer<float> quiet (2, 48000 * 5); quiet.clear();
            CHECK (! std::isfinite (Loudness::integrated (quiet, 48000)) && ! std::isfinite (Loudness::normalise (quiet, 48000, -14).after)
                   && quiet.getMagnitude (0, quiet.getNumSamples()) == 0.0f, "loudness: silence is silent, and normalising leaves it alone");
            // a quiet passage doesn't drag the measurement down (the relative gate)
            auto gated = sine (48000, -23.0f, 20);
            gated.applyGain (0, 48000 * 10, juce::Decibels::decibelsToGain (-30.0f));
            CHECK (std::abs (Loudness::integrated (gated, 48000) + 23.0) < 0.2, "loudness: a much quieter passage is gated out");
            auto up = sine (48000, -23.0f, 10);
            const auto r1 = Loudness::normalise (up, 48000, -14);
            CHECK (std::abs (r1.after + 14.0) < 0.1 && std::abs (r1.gainDb - 9.0f) < 0.1f && ! r1.limited, "loudness: normalised up to -14 LUFS");
            auto down = sine (48000, -3.0f, 10);
            const auto r2 = Loudness::normalise (down, 48000, -16);
            CHECK (std::abs (r2.after + 16.0) < 0.1 && r2.gainDb < 0 && ! r2.limited, "loudness: normalised down to -16 LUFS");
            auto loud = sine (48000, -23.0f, 10);
            const auto r3 = Loudness::normalise (loud, 48000, 3);   // (a sine peaks about at its loudness: +3 dB peaks)
            CHECK (r3.limited && loud.getMagnitude (0, loud.getNumSamples()) <= juce::Decibels::decibelsToGain (-1.0f) * 1.001f,
                   "loudness: turned up past -1 dB peaks, the limiter holds them");
            CHECK (Loudness::targets()[0].lufs == 0 && Loudness::targets()[1].lufs == -14.0, "loudness: export choices start with as mixed, then -14");
        }
        // 2.4.5: BOUNCE: chosen layers mixed into one take with their volume and pan, the riff's length, not the riff's own gain or FX
        {
            Project bp;
            Riff r = bp.makeRiff ("Bounce test");
            while (r.numLayers() < 3) Project::addLayer (r);
            const double bsr = 48000;
            const int len = (int) std::llround (bp.riffSeconds (r) * bsr);
            for (int i = 0; i < 3; ++i)
            {
                auto a = std::make_shared<juce::AudioBuffer<float>> (2, len);
                for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (a->getWritePointer (c), 0.5f, len);
                Take t; t.audio = a; t.sampleRate = bsr;
                bp.takes["bt" + juce::String (i)] = t;
                r.takes[(size_t) i] = "bt" + juce::String (i);
            }
            r.mix[0].volume = 0.8f; r.mix[0].pan = 0.0f;
            r.mix[1].volume = 0.5f; r.mix[1].pan = -1.0f; r.mix[1].mute = true;   // (muted: still bounced when chosen)
            r.mix[2].volume = 1.0f;                                               // (not chosen)
            r.gain = 0.25f;                                                       // RIFF GAIN: not in the bounce
            r.fx.reverb.on = true;                                                // RIFF FX: not in the bounce
            bp.riffs = { r };
            bp.song = { { r.id, 1 } };
            Take out; juce::String err;
            const bool ok = bounceLayers (bp, r.id, { 0, 1 }, out, err);
            const int mid = len / 2;
            CHECK (ok && out.audio != nullptr && out.audio->getNumSamples() == len && out.sampleRate == bsr
                   && std::abs (out.audio->getSample (0, mid) - 0.65f) < 0.01f && std::abs (out.audio->getSample (1, mid) - 0.4f) < 0.01f,
                   "bounce: the layers chosen, with their volume and pan, the riff's length (" + err + " "
                   + (out.audio ? juce::String (out.audio->getSample (0, mid), 3) + " " + juce::String (out.audio->getSample (1, mid), 3) : juce::String()) + ")");
            Take hooked; int renders = 0;
            const bool viaHook = bounceLayers (bp, r.id, { 0, 1 }, hooked, err, [&renders] (const Project& p, const std::vector<juce::String>& segs, int only, double rate, juce::AudioBuffer<float>& b)
            {
                ++renders;
                return renderOffline (p, segs, only, rate, b);
            });
            CHECK (viaHook && renders == 1 && hooked.audio != nullptr && out.audio != nullptr && hooked.audio->getNumSamples() == len
                   && std::abs (hooked.audio->getSample (0, mid) - out.audio->getSample (0, mid)) < 1e-6f,
                   "bounce: played by the caller's render when there is one (the engine's has the layers' plugins)");
            Take none;
            CHECK (! bounceLayers (bp, r.id, {}, none, err) && ! bounceLayers (bp, "nope", { 0 }, none, err), "bounce: nothing chosen, or no such riff: it says so");
        }
        // 2.4.5: tuner extras: tunings (which string, how far off), A4 calibration, low notes for bass and 7-string
        {
            auto hz = [] (int midi, double a4 = 440.0) { return a4 * std::pow (2.0, (midi - 69) / 12.0); };
            const auto& all = Tuner::tunings();
            auto find = [&] (const char* start) -> const Tuner::Tuning& { for (auto& t : all) if (juce::String (t.name).startsWith (start)) return t; return all[0]; };
            const auto& dropD = find ("Drop D");
            const auto m1 = Tuner::matchString (dropD, hz (38) * std::pow (2.0, 10 / 1200.0));   // low D, 10 cents sharp
            const auto m2 = Tuner::matchString (find ("Standard"), hz (38));                      // low D in standard: the E string, 200 cents flat
            CHECK (m1.string == 0 && m1.target == 38 && std::abs (m1.cents - 10.0) < 0.01 && m2.string == 0 && std::abs (m2.cents + 200.0) < 0.01,
                   "tuner: a tuning says which string a note is for and how far off it is");
            CHECK (Tuner::matchString (all[0], 440.0).string == -1 && Tuner::noteFor (442.0f, 442.0).cents == 0 && Tuner::noteFor (442.0f).cents == 8
                   && Tuner::noteFor (442.0f, 442.0).name == "A", "tuner: chromatic is any note; A4 = 442 Hz makes 442 Hz in tune");
            bool namesOk = true;
            for (auto& t : all) for (size_t k = 1; k < t.strings.size(); ++k) namesOk = namesOk && t.strings[k] > t.strings[k - 1];
            CHECK (all.size() >= 12 && namesOk && find ("Bass").strings.size() == 4 && find ("7-string").strings.size() == 7, "tuner: the tunings, low string first");
            // a bass's low E (41.2 Hz), read at half of 48 kHz as the tuner does for low tunings
            const double f0 = hz (28), sr = 24000;
            const double lowest = Tuner::lowestHz (find ("Bass"));
            std::vector<float> buf ((size_t) juce::jmax (4096, (int) (48000 / lowest * 5)) / 2);
            for (size_t i = 0; i < buf.size(); ++i)
                buf[i] = 0.3f * (float) (std::sin (2 * juce::MathConstants<double>::pi * f0 * i / sr) + 0.5 * std::sin (4 * juce::MathConstants<double>::pi * f0 * i / sr));
            const float got = Tuner::detect (buf.data(), (int) buf.size(), sr, lowest);
            CHECK (lowest < 41.0 && std::abs (got - f0) < 0.5, "tuner: hears a bass's low E (" + juce::String (got, 2) + " Hz)");
        }
        // 2.4.5: the reference track is saved with the song (its path), and a song without one is as before
        {
            Project rp = Project::createDemo();
            rp.referenceFile = "/home/someone/Music/A finished song.flac";
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_reference_test.riffforge");
            juce::String err; Project back, back2;
            const bool ok = saveProjectFile (rp, file, err) && loadProjectFile (back, file, err);
            rp.referenceFile.clear();
            const bool ok2 = saveProjectFile (rp, file, err) && loadProjectFile (back2, file, err) && ! file.loadFileAsString().contains ("\"reference\"");
            file.deleteFile();
            CHECK (ok && ok2 && back.referenceFile == "/home/someone/Music/A finished song.flac" && back2.referenceFile.isEmpty(), "reference track: saved with the song " + err);
        }
        // 2.4.5: song versions: other arrangements of the same riffs; switching, deleting a riff, saving, undo's names
        {
            Project vp = Project::createDemo();
            const auto a = vp.riffs[0].id, b = vp.riffs[1].id;
            vp.song = { { a, 2 }, { b, 1 } };
            vp.versions = { { "Radio edit", { { b, 1 } } }, { "Live", { { a, 4 }, { b, 2 }, { a, 1 } } } };
            CHECK (vp.versionName == "Main" && vp.switchVersion (1) && vp.versionName == "Live" && vp.song.size() == 3 && vp.versions[1].name == "Main"
                   && vp.versions[1].song.size() == 2 && ! vp.switchVersion (5), "song versions: switching puts the one playing in the list");
            vp.removeFromSongs (b);
            CHECK (vp.song.size() == 2 && vp.versions[0].song.empty() && vp.versions[1].song.size() == 1, "song versions: a deleted riff leaves every version");
            vp.versions[0].song = { { a, 3 } };
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_versions_test.riffforge");
            juce::String err; Project back;
            const bool ok = saveProjectFile (vp, file, err) && loadProjectFile (back, file, err);
            file.deleteFile();
            CHECK (ok && back.versionName == "Live" && back.song == vp.song && back.versions == vp.versions, "song versions: saved and opened " + err);
            Project plain = Project::createDemo(); Project plainBack;
            const bool ok2 = saveProjectFile (plain, file, err) && loadProjectFile (plainBack, file, err);
            file.deleteFile();
            CHECK (ok2 && plainBack.versionName == "Main" && plainBack.versions.empty(), "song versions: a song with one is as before");
        }
        // 2.4.6: Riff Editor fades: the shapes, saving, and the level they give a take
        {
            bool ends = true;
            for (int s = 0; s < FadeShape::count; ++s) ends = ends && FadeShape::gain (s, 0) == 0.0f && std::abs (FadeShape::gain (s, 1) - 1.0f) < 1.0e-6f;
            CHECK (ends && FadeShape::gain (FadeShape::slow, 0.5f) < FadeShape::gain (FadeShape::linear, 0.5f) && FadeShape::gain (FadeShape::linear, 0.5f) < FadeShape::gain (FadeShape::fast, 0.5f),
                   "fades: every shape runs from silent to full; slow stays quieter than linear, fast louder");
            Project fp = Project::createDemo();
            fp.riffs[0].mix[0].fadeIn = 1.0f; fp.riffs[0].mix[0].fadeOut = 0.5f; fp.riffs[0].mix[0].fadeShape = FadeShape::slow;
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_fades_test.riffforge");
            juce::String err; Project back;
            const bool ok = saveProjectFile (fp, file, err) && loadProjectFile (back, file, err);
            file.deleteFile();
            CHECK (ok && back.riffs[0].mix[0] == fp.riffs[0].mix[0] && back.riffs[0].mix.size() > 1 && back.riffs[0].mix[1].fadeIn == 0 && back.riffs[0].mix[1].fadeOut == 0,
                   "fades: saved and opened, and layers without fades have none " + err);
            // a take 1000 samples long, 100 in, 200 out, linear: silent at the start, full in the middle, closing at the end
            RiffSnap::Fade f { 100, 200, FadeShape::linear };
            std::vector<float> g (1000, 1.0f);
            for (int p0 = 0; p0 < 1000; p0 += 64) RiffSnap::fadeInto (f, 1000, p0, juce::jmin (64, 1000 - p0), g.data() + p0);
            CHECK (g[0] == 0.0f && std::abs (g[50] - 0.5f) < 1.0e-4f && g[100] == 1.0f && g[799] == 1.0f && std::abs (g[900] - 0.5f) < 1.0e-4f && g[999] < 0.01f,
                   "fades: a take's level follows its fade in and out, also when played in pieces");
            // with no fades set, only the declick: 2 ms at each end of the riff
            RiffSnap::Fade d { 96, 96, FadeShape::linear };
            std::vector<float> h (48000, 1.0f);
            RiffSnap::fadeInto (d, 48000, 0, 48000, h.data());
            CHECK (h[0] == 0.0f && h[96] == 1.0f && h[47903] == 1.0f && h[47999] < 0.02f, "fades: no clicks where a riff starts and ends (2 ms)");
        }
        // 2.4.6: LANGUAGE: translation files, the choice, and text a file doesn't have staying in English
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_lang_test");
            dir.deleteRecursively(); dir.createDirectory();
            dir.getChildFile ("riffforge_de.txt").replaceWithText ("// a comment\nlanguage: Deutsch\ncountries: de at ch\n\n\"NEW\" = \"NEU\"\n\"N bars\" = \"N Takte\"\n");
            dir.getChildFile ("riffforge_ru.txt").replaceWithText (juce::String::fromUTF8 ("language: \xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9\n\"NEW\" = \"\xd0\x9d\xd0\x9e\xd0\x92\xd0\xab\xd0\x99\"\n"));
            dir.getChildFile ("notes.txt").replaceWithText ("not a translation");
            Language::setFoldersForTesting ({ dir });
            const auto langs = Language::available();
            const auto has = [&] (const char* code, const juce::String& name) { return std::any_of (langs.begin() + 1, langs.end(), [&] (auto& l) { return l.code == code && l.name == name; }); };
            juce::String seen; for (auto& l : langs) seen << l.code << "=" << l.name << " ";
            CHECK (langs.size() == 3 && langs[0].code == "en" && langs[1].code == "de" && has ("de", "Deutsch") && has ("ru", juce::String::fromUTF8 ("\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9")),
                   "language: English, then the translations found, each by its own name (" + seen.trim() + ")");
            CHECK (Language::apply ("de") == "de" && TRANS ("NEW") == "NEU" && TRANS ("N bars").replace ("N", "4") == "4 Takte" && TRANS ("SAVE AS...") == "SAVE AS...",
                   "language: a translation is used; what it doesn't have stays in English");
            CHECK (Language::apply ("ru") == "ru" && TRANS ("NEW") == juce::String::fromUTF8 ("\xd0\x9d\xd0\x9e\xd0\x92\xd0\xab\xd0\x99"), "language: Cyrillic text comes through");
            CHECK (Language::apply ("fr") == "en" && TRANS ("NEW") == "NEW", "language: one without a file is English");
            CHECK (Language::apply ("auto") == (Language::systemCode().startsWith ("de") ? "de" : Language::systemCode().startsWith ("ru") ? "ru" : "en"), "language: Automatic follows the computer's language when there's a file");
            juce::PropertiesFile::Options po; po.applicationName = "rf_lang"; po.filenameSuffix = ".settings";
            po.folderName = dir.getFullPathName();
            juce::PropertiesFile pf (po);
            CHECK (Language::chosen (pf) == "auto", "language: Automatic unless you pick one");
            Language::choose (pf, "de");
            CHECK (Language::chosen (pf) == "de", "language: the choice is remembered");
            // letters the interface font doesn't have come from another font (JUCE's fallback is on)
            CHECK (juce::FontOptions (14.0f).getFallbackEnabled() && Skin::font (13.0f).getFallbackEnabled(), "language: font fallback is on for the interface fonts");
            Language::apply ("en");
            Language::setFoldersForTesting ({});
            dir.deleteRecursively();
            // the template for translators lists the strings, in a file JUCE reads
            const auto tmpl = juce::File (RIFFFORGE_SOURCE_DIR).getChildFile ("Languages/template.txt");
            juce::LocalisedStrings ls (tmpl, false);
            CHECK (tmpl.existsAsFile() && ls.translate ("HIDE SONG LANE") == "HIDE SONG LANE" && tmpl.loadFileAsString().contains ("\"LAYERS\""),
                   "language: Languages/template.txt has the on-screen text (tools/collect-strings.py)");
        }
        // 2.4.6: SONG PARTS (the Song lane) and where the song is (the timer)
        {
            Project sp = Project::createDemo();
            const auto a = sp.riffs[0].id, b = sp.riffs[1].id;
            sp.song = { { a, 1, "p1" }, { b, 2, "p1" }, { a, 1, "p2" }, { b, 1 } };
            sp.songParts = { { "p1", "Verse", 1 }, { "p2", "Chorus", 2 }, { "p3", "Unused", 3 } };
            sp.versions = { { "Live", { { a, 1, "p2" } } } };
            sp.dropUnusedParts();
            CHECK (sp.songParts.size() == 2 && sp.findPart ("p2") != nullptr && sp.findPart ("p3") == nullptr, "song parts: a part no block uses is dropped (one only in another version stays)");
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_parts_test.riffforge");
            juce::String err; Project back;
            const bool ok = saveProjectFile (sp, file, err) && loadProjectFile (back, file, err);
            file.deleteFile();
            CHECK (ok && back.song == sp.song && back.songParts == sp.songParts && back.versions == sp.versions, "song parts: saved and opened with the song, and in its versions " + err);
            Project plain = Project::createDemo(), plainBack;
            const bool ok2 = saveProjectFile (plain, file, err) && loadProjectFile (plainBack, file, err);
            file.deleteFile();
            CHECK (ok2 && plainBack.songParts.empty(), "song parts: a song without them is as before");

            // the timer: the block, bar and beat at a moment
            Project tp = Project::createDemo();
            tp.riffs[0].bars = 4; tp.riffs[0].bpm = 120; tp.riffs[0].beatsPerBar = 4; tp.riffs[0].beatUnit = 4;   // 2 s a bar
            tp.riffs[1].bars = 2; tp.riffs[1].bpm = 60; tp.riffs[1].beatsPerBar = 3; tp.riffs[1].beatUnit = 4;    // 3 s a bar
            tp.song = { { tp.riffs[0].id, 2 }, { tp.riffs[1].id, 1 } };
            const auto p0 = SongPosition::at (tp, 0), p1 = SongPosition::at (tp, 11.0), p2 = SongPosition::at (tp, 16.0 + 4.0), pEnd = SongPosition::at (tp, 999);
            CHECK (p0.block == 0 && p0.songBar == 0 && p0.beat == 0 && p0.barsInBlock == 8 && p0.songBars == 10 && std::abs (p0.total - 22.0) < 1e-9,
                   "song timer: the start (8 bars of the first block with its repeat, 10 in all, 22 s)");
            CHECK (p1.block == 0 && p1.barInBlock == 5 && p1.songBar == 5 && p1.beat == 2 && p1.sixteenth == 0, "song timer: 11 s in is bar 6, beat 3");
            CHECK (p2.block == 1 && p2.barInBlock == 1 && p2.songBar == 9 && p2.beat == 1 && p2.barsInBlock == 2, "song timer: into the next riff, at its own tempo and meter");
            CHECK (pEnd.block == 1 && pEnd.seconds == pEnd.total, "song timer: past the end stays at the end");
            CHECK (SongPosition::at (Project(), 3.0).block == -1, "song timer: no song, no block");
        }
        // 2.4.5: latency calibration: clicks out, back in; the delay found from what came in
        {
            const double csr = 48000;
            const auto click = AudioEngine::calibrationClick (csr);
            std::vector<int> at; for (int k = 0; k < AudioEngine::calClicks; ++k) at.push_back (14400 + k * 19200);
            const int len = at.back() + 19200 + 14400;
            juce::Random rnd (3);
            auto make = [&] (const std::function<int (int)>& delay, float gain, float noise)
            {
                std::vector<float> rec ((size_t) len);
                for (auto& v : rec) v = (rnd.nextFloat() * 2 - 1) * noise;
                for (int k = 0; k < (int) at.size(); ++k)
                {
                    const int d = delay (k);
                    if (d < 0) continue;
                    for (int i = 0; i < (int) click.size(); ++i) rec[(size_t) (at[(size_t) k] + d + i)] += click[(size_t) i] * gain;
                }
                return rec;
            };
            auto r1 = make ([] (int) { return 517; }, 0.3f, 0.002f);
            auto c1 = AudioEngine::analyseCalibration (r1.data(), len, at, click, csr, 400);
            CHECK (c1.ok && c1.measured == 517 && c1.heard == AudioEngine::calClicks && c1.offsetMs == 2,
                   "calibration: finds the delay exactly, and the extra offset is what the driver didn't report (" + juce::String (c1.measured) + ", " + juce::String (c1.offsetMs) + " ms)");
            auto r2 = make ([] (int k) { return k == 3 ? 2400 : 300; }, -0.05f, 0.002f);   // upside down, quiet, one stray
            auto c2 = AudioEngine::analyseCalibration (r2.data(), len, at, click, csr, 300);
            CHECK (c2.ok && c2.measured == 300 && c2.heard == AudioEngine::calClicks - 1 && c2.offsetMs == 0, "calibration: clicks upside down and quiet still count; one stray is left out");
            auto r3 = make ([] (int) { return -1; }, 0.3f, 0.002f);
            CHECK (! AudioEngine::analyseCalibration (r3.data(), len, at, click, csr, 300).ok, "calibration: nothing came back: it says so");
            auto r4 = make ([] (int k) { return 200 + k * 300; }, 0.3f, 0.002f);
            CHECK (! AudioEngine::analyseCalibration (r4.data(), len, at, click, csr, 300).ok, "calibration: clicks that don't agree: it says so");
        }
        // 2.4.5: volume envelopes: straight lines between points, before the layer's FX, saved, not copied by MIX TO ALL RIFFS
        {
            Envelope e;
            CHECK (! e.active() && e.at (3.0) == 1.0f, "envelope: none is full level");
            e.add (2.0, 0.0f); e.add (0.0, 1.0f); e.add (2.0, 0.5f);
            CHECK (e.points.size() == 2 && e.points[0].beat == 0.0 && std::abs (e.at (1.0) - 0.75f) < 1e-6f && e.at (9.0) == 0.5f,
                   "envelope: points stay in order, one per beat, straight lines between them, the last level holds");
            Envelope q; q.silence (4.0, 8.0, 0.25);
            CHECK (q.at (3.0) == 1.0f && q.at (4.0) == 0.0f && q.at (6.0) == 0.0f && q.at (8.0) == 0.0f && q.at (8.5) == 1.0f && q.at (3.875) > 0.0f,
                   "envelope: Silence makes a section silent with short fades, and the rest stays as it was");

            Project g = song; g.songFx = {};
            auto& gr = g.riffs[0];
            gr.fx = {}; gr.mix[0].fx = {};
            {   // a steady take: a line from full to silent over the riff's four beats is half way at beat 2
                auto a = std::make_shared<juce::AudioBuffer<float>> (2, (int) sr * 2);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < a->getNumSamples(); ++i) a->setSample (c, i, 0.5f);
                g.takes["steady"].sampleRate = sr; g.takes["steady"].audio = a;
                gr.takes[0] = "steady";
                gr.mix[0].env.add (0.0, 1.0f); gr.mix[0].env.add (4.0, 0.0f);
                juce::AudioBuffer<float> out;
                renderOffline (g, g.songSegments(), -1, sr, out);
                const float mid = out.getSample (0, (int) sr), start = out.getSample (0, 100), end = out.getSample (0, (int) (sr * 2) - 10);
                CHECK (std::abs (mid - 0.5f * start) < 0.01f * start && start > 0.1f && std::abs (end) < 0.01f * start,
                       "envelope: the take follows the line (" + juce::String (start, 3) + ", " + juce::String (mid, 3) + ", " + juce::String (end, 4) + ")");
                juce::AudioBuffer<float> stem;
                renderOffline (g, g.songSegments(), 0, sr, stem);
                CHECK (std::abs (stem.getSample (0, (int) sr) - mid) < 0.01f * start, "envelope: stems follow it too");
            }
            {   // before the layer's FX: a click, then silence from half a beat on; its echo still rings
                gr.takes[0] = "click";
                gr.mix[0].env = {}; gr.mix[0].env.silence (0.5, 4.0, 0.05);
                gr.mix[0].fx.delay = { true, 250, "off", 0, 50, false };
                juce::AudioBuffer<float> out;
                renderOffline (g, g.songSegments(), -1, sr, out);
                CHECK (out.getMagnitude (0, 11000, 300) > 0.05f, "envelope: it comes before the layer's FX, so an echo rings on after it closes");
            }
            // saved and read back; undone with its own name; MIX TO ALL RIFFS leaves each riff's own
            Project q2 = g;
            auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_env_test.riffforge");
            juce::String err; Project loaded;
            const bool ok = saveProjectFile (q2, file, err) && loadProjectFile (loaded, file, err);
            file.deleteFile();
            CHECK (ok && loaded.riffs[0].mix[0].env == q2.riffs[0].mix[0].env && loaded.riffs[0].mix[0].env.points.size() == q2.riffs[0].mix[0].env.points.size(),
                   "envelope: saved with the song " + err);
            Riff other = q2.makeRiff ("Chorus"); other.names = { "Gtr" }; other.takes = { "" }; other.mix.assign (1, LayerMix());
            Project::copyMixByName (q2.riffs[0], other);
            CHECK (! other.mix[0].env.active(), "envelope: MIX TO ALL RIFFS doesn't copy it");
        }
        // 2.4.5: RIFF GAIN: the whole riff, after its RIFF FX, drums and bass too; saved with the song
        {
            Project g = song; g.songFx = {};
            auto& gr = g.riffs[0];
            gr.fx = {}; gr.mix[0].fx = {};
            gr.fx.drive.on = true; gr.fx.drive.amount = 8;   // (a drive: before or after it isn't the same thing)
            juce::AudioBuffer<float> at0, half;
            renderOffline (g, g.songSegments(), -1, sr, at0);
            gr.gain = 0.5f;
            renderOffline (g, g.songSegments(), -1, sr, half);
            const float a = at0.getMagnitude (0, 0, 200), b = half.getMagnitude (0, 0, 200);
            CHECK (a > 0.01f && std::abs (b - 0.5f * a) < 0.01f * a, "riff gain: half the riff, after its FX (" + juce::String (a, 4) + " -> " + juce::String (b, 4) + ")");
            // the drums, whether they go through the riff's FX or not
            gr.fx = {}; gr.mix[0].mute = true; gr.drums = song.makeRiff ("x").drums; gr.drums.enabled = true;
            for (bool through : { true, false })
            {
                gr.fxDrums = gr.fxBass = through;
                gr.gain = 1.0f; renderOffline (g, g.songSegments(), -1, sr, at0);
                gr.gain = 0.25f; renderOffline (g, g.songSegments(), -1, sr, half);
                const float x = at0.getRMSLevel (0, 0, at0.getNumSamples()), y = half.getRMSLevel (0, 0, half.getNumSamples());
                CHECK (x > 1e-3f && std::abs (y - 0.25f * x) < 0.02f * x, juce::String ("riff gain: the drums too, ") + (through ? "through" : "not through") + " the riff's FX");
            }
            // saved and read back (left out at 0 dB), and kept in range
            Project q = song; q.riffs[0].gain = 0.7f;
            Riff other = q.makeRiff ("Chorus"); other.names = { "Gtr" }; other.takes = { "" }; other.mix.assign (1, LayerMix()); q.riffs.push_back (other);
            auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_gain_test.riffforge");
            juce::String err; Project loaded;
            const bool ok = saveProjectFile (q, file, err) && loadProjectFile (loaded, file, err);
            file.deleteFile();
            CHECK (ok && loaded.riffs.size() == 2 && std::abs (loaded.riffs[0].gain - 0.7f) < 1e-6f && loaded.riffs[1].gain == 1.0f, "riff gain: saved with the song " + err);
        }
    }

    // ---- 2.4.3: REX loops (VelociLoops): read, played at any tempo; damaged files refused
    {
        // a loop of our own: 4 slices, one on each beat of a 4/4 bar at 120 BPM, 44.1 kHz stereo;
        // slice i is a 2000-sample burst at level 0.2 * (i + 1), decoded at the format's default
        // gain for new files (1000, where 1200 is unity: x 0.8333)
        juce::MemoryBlock rx2;
        {
            VLError e = VL_OK;
            VLFile f = vl_create_new (2, 44100, 120000, &e);
            VLFileInfo info {};
            vl_get_info (f, &info);
            info.ppq_length = 4 * 15360; info.time_sig_num = 4; info.time_sig_den = 4;
            info.loop_start = 0; info.loop_end = 4 * 22050;   // (one bar at 120 BPM: slices land on the beats)
            vl_set_info (f, &info);
            for (int i = 0; i < 4; ++i)
            {
                std::vector<float> l (22050, 0.0f), r (22050, 0.0f);   // (a beat long: the burst, then silence)
                for (int k = 0; k < 2000; ++k) { const float v = 0.2f * (float) (i + 1) * (k % 40 < 20 ? 1.0f : -1.0f); l[(size_t) k] = v; r[(size_t) k] = v * 0.5f; }
                vl_add_slice (f, i * 15360, l.data(), r.data(), 22050);
            }
            size_t size = 0;
            vl_save_to_memory (f, nullptr, &size);
            rx2.setSize (size);
            vl_save_to_memory (f, rx2.getData(), &size);
            vl_close (f);

        }
        juce::String err;
        auto loop = AudioImport::readLoop (rx2.getData(), rx2.getSize(), err);
        CHECK (loop != nullptr && loop->slices.size() == 4 && std::abs (loop->bpm - 120.0) < 0.01 && std::abs (loop->lengthQuarters - 4.0) < 0.001
               && loop->bars() == 1 && loop->sampleRate == 44100, "rex: a REX2 loop is read with its slices, tempo and length (" + err + ")");
        if (loop != nullptr && loop->slices.size() == 4)
        {
            CHECK (std::abs (loop->slices[2].quarters - 2.0) < 0.001 && std::abs (loop->slices[2].audio.getMagnitude (0, 0, 2000) - 0.5f) < 0.02f
                   && std::abs (loop->slices[2].audio.getMagnitude (1, 0, 2000) - 0.25f) < 0.02f, "rex: slices keep their place, levels and stereo");
            // played at 60 BPM, the beats are a second apart, with silence between (no stretching)
            const auto slow = AudioImport::render (*loop, 60.0);
            bool beatsAt = slow.getNumSamples() == 4 * 44100;
            for (int b = 0; b < 4; ++b)
                beatsAt = beatsAt && std::abs (slow.getMagnitude (0, b * 44100, 1500) - 0.5f / 3.0f * (float) (b + 1)) < 0.02f && slow.getMagnitude (0, b * 44100 + 3000, 30000) < 1.0e-4f;
            CHECK (beatsAt, "rex: at a slower tempo each slice starts on its beat, nothing stretched");
            // at 240 BPM a beat is 11025 samples; filling 2 seconds repeats the bar twice
            const auto fast = AudioImport::render (*loop, 240.0, 2.0);
            CHECK (fast.getNumSamples() == 88200 && fast.getMagnitude (0, 44100, 1500) > 0.15f && fast.getMagnitude (0, 44100 + 3 * 11025, 1500) > 0.65f,
                   "rex: at a faster tempo the loop is repeated to fill the riff");
            // faster than the slices are long: each one is cut where the next starts
            const auto squash = AudioImport::render (*loop, 2000.0);   // beats 1323 samples apart, slices 2000 long
            CHECK (std::abs (squash.getMagnitude (0, 1323 + 50, 900) - 1.0f / 3.0f) < 0.02f && squash.getMagnitude (0, 0, 1100) > 0.15f,
                   "rex: when slices are longer than a beat, each is cut where the next starts (no pile-up)");
        }
        // damaged: cut short, and one claiming an enormous length (refused before using gigabytes)
        CHECK (AudioImport::readLoop (rx2.getData(), rx2.getSize() / 2, err) == nullptr && err.isNotEmpty(), "rex: a cut-short file is refused with a reason");
        {   // 2.4.6: WAV loops with an ACID chunk say their tempo, and follow the riff's (stretched, repeated)
            const double sr = 44100, loopBpm = 100;
            const int len = (int) std::lround (8 * 60.0 / loopBpm * sr);   // 2 bars of 4/4 at 100 BPM
            juce::AudioBuffer<float> clicks (2, len);
            clicks.clear();
            for (int b = 0; b < 8; ++b) for (int i = 0; i < 400; ++i) for (int c = 0; c < 2; ++c) clicks.setSample (c, (int) (b * 60.0 / loopBpm * sr) + i, 0.8f * std::exp (-i / 60.0f));
            const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf acid loop test.wav");
            {
                juce::StringPairArray meta;
                meta.set (juce::WavAudioFormat::acidBeats, "8"); meta.set (juce::WavAudioFormat::acidTempo, "100");
                meta.set (juce::WavAudioFormat::acidNumerator, "4"); meta.set (juce::WavAudioFormat::acidDenominator, "4");
                meta.set (juce::WavAudioFormat::acidStretch, "1");
                wav.deleteFile();
                juce::WavAudioFormat fmt;
                std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 2, 24, meta, 0));
                if (w) w->writeFromAudioSampleBuffer (clicks, 0, len);
            }
            const auto info = AudioImport::tempoInfo (wav);
            const auto fast = AudioImport::read (wav, 120.0, 0, err), filled = AudioImport::read (wav, 120.0, 10.0, err), same = AudioImport::read (wav, 100.0, 0, err), plain = AudioImport::read (wav, 0, 0, err);
            wav.deleteFile();
            CHECK (std::abs (info.bpm - 100) < 0.01 && info.beats == 8 && info.numerator == 4 && info.denominator == 4 && info.from == "ACID",
                   "loops 2.4.6: a WAV's ACID chunk gives its tempo, beats and time signature (" + juce::String (info.bpm, 2) + " BPM)");
            CHECK (fast && fast->stretched && std::abs (fast->audio.getNumSamples() - len * 100.0 / 120.0) < 2 && fast->loopBars == 2
                       && filled && filled->audio.getNumSamples() == (int) std::ceil (10.0 * sr) && same && same->audio.getNumSamples() == len && plain && ! plain->stretched,
                   "loops 2.4.6: a tempo-tagged WAV is stretched to the riff's tempo and repeated through it (" + juce::String (fast ? fast->audio.getNumSamples() : 0) + " samples)");
            // where it's stretched to 120 BPM the hits land on 120's beats (the second beat at 0.5 s)
            int peakAt = 0; float peak = 0;
            if (fast) for (int i = (int) (0.4 * sr); i < (int) (0.6 * sr); ++i) if (std::abs (fast->audio.getSample (0, i)) > peak) { peak = std::abs (fast->audio.getSample (0, i)); peakAt = i; }
            CHECK (std::abs (peakAt / sr - 0.5) < 0.012, "loops 2.4.6: the stretched loop's beats land on the riff's (" + juce::String (peakAt / sr, 3) + " s)");
            juce::StringPairArray apple;
            apple.set (juce::AiffAudioFormat::appleBeats, "16"); apple.set (juce::AiffAudioFormat::appleNumerator, "4"); apple.set (juce::AiffAudioFormat::appleDenominator, "4");
            juce::StringPairArray shot; shot.set (juce::WavAudioFormat::acidBeats, "1"); shot.set (juce::WavAudioFormat::acidOneShot, "1"); shot.set (juce::WavAudioFormat::acidTempo, "120");
            const auto a = AudioImport::tempoFromMetadata (apple, 8.0), s = AudioImport::tempoFromMetadata (shot, 0.5);
            CHECK (std::abs (a.bpm - 120) < 0.01 && a.from == "Apple Loops" && s.bpm == 0 && s.oneShot
                       && AudioImport::tempoFromName ("Funk Groove 96bpm").bpm == 96 && AudioImport::tempoFromName ("drums_BPM_140_v2").bpm == 140
                       && AudioImport::tempoFromName ("Kick 808").bpm == 0 && AudioImport::tempoFromName ("120 BPM Rock").bpm == 120,
                   "loops 2.4.6: Apple Loops beats, one-shots left alone, and a tempo in the name");
        }
        {
            juce::MemoryBlock bomb (rx2);
            auto* d = static_cast<juce::uint8*> (bomb.getData());
            for (size_t i = 0; i + 18 < bomb.getSize(); ++i)
                if (d[i] == 'S' && d[i + 1] == 'I' && d[i + 2] == 'N' && d[i + 3] == 'F')
                {
                    const juce::uint32 huge = 691000000u;
                    for (int k = 0; k < 4; ++k) d[i + 8 + 6 + (size_t) k] = (juce::uint8) (huge >> (24 - 8 * k));
                    break;
                }
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            CHECK (AudioImport::readLoop (bomb.getData(), bomb.getSize(), err) == nullptr && juce::Time::getMillisecondCounterHiRes() - t0 < 2000.0,
                   "rex: a file claiming an hour of audio is refused at once (RiffForge's limit in VelociLoops)");
        }
        CHECK (AudioImport::readLoop (nullptr, 0, err) == nullptr && AudioImport::readLoop ("junk", 4, err) == nullptr, "rex: empty or junk data is refused");
        // read(): a .rx2 file fills the riff at its tempo; other audio is read as it is
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-rex-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        tmp.createDirectory();
        tmp.getChildFile ("beat.rx2").replaceWithData (rx2.getData(), rx2.getSize());
        auto a = AudioImport::read (tmp.getChildFile ("beat.rx2"), 90.0, 8.0, err);
        CHECK (a != nullptr && a->loopBpm > 119.9 && a->loopBars == 1 && a->audio.getNumSamples() == 8 * 44100 && a->audio.getNumChannels() == 2
               && a->audio.getMagnitude (0, (int) (44100 * 60.0 / 90.0 * 5), 1500) > 0.3f, "rex: importing a loop plays it at the riff's tempo for the riff's length");
        CHECK (AudioImport::isLoopFile (juce::File ("/x/a.RX2")) && AudioImport::isAudioFile (juce::File ("/x/a.flac")) && ! AudioImport::isAudioFile (juce::File ("/x/a.txt")),
               "rex: loop and audio files are told apart by their extension");
        tmp.deleteRecursively();
    }

    // ---- 2.4.3: the Tones window says where a tone plays in the song
    {
        Project p;
        Riff a; a.id = "ra"; a.name = "Verse";
        a.rack.amp.source = "nam"; a.rack.amp.nam = "T1";
        a.rack.cab.source = "ir"; a.rack.cab.ir = "IR1";
        Riff b; b.id = "rb"; b.name = "Solo";
        PedalSettings ped; ped.source = "nam"; ped.nam = "T1";
        b.rack.pedals.push_back (ped);
        b.rack.amp2.source = "nam"; b.rack.amp2.nam = "T1";   // not in the chain: doesn't count
        p.riffs.push_back (a); p.riffs.push_back (b);
        const auto u = toneUsesInSong (p, "T1");
        CHECK (u.size() == 2 && u[0].startsWith ("Verse") && u[0].endsWith ("amp") && u[1].startsWith ("Solo") && u[1].endsWith ("pedal 1"), "tones window: a capture's uses list its amp and pedal riffs, not a second amp left out of the chain");
        CHECK (toneUsesInSong (p, "IR1").size() == 1 && toneUsesInSong (p, "nope").isEmpty() && toneUsesInSong (p, {}).isEmpty(), "tones window: an IR is found in its cab, unknown or empty ids in nothing");
    }

    // ---- 1.9.0: the Amp Rack plays NAM captures and IRs; tone library; TONE3000
    {
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-tones-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        auto& lib = ToneLibrary::get();
        lib.setRoot (tmp);
        auto ex = lib.list ("nam");
        CHECK (ex.size() == 1 && ex[0].source == "example" && ex[0].license == "MIT", "tones: the example NAM capture is installed on first run");
        lib.setRoot (tmp);
        CHECK (lib.list().size() == 1, "tones: reopening the library doesn't add the example twice");
        const auto exId = ex.empty() ? juce::String() : ex[0].id;

        const juce::File examples (RF_NAM_EXAMPLES);
        juce::String err;
        const auto a1Id = lib.importFile (examples.getChildFile ("wavenet_a1_standard.nam"), err);
        const auto a1Again = lib.importFile (examples.getChildFile ("wavenet_a1_standard.nam"), err);
        CHECK (a1Id.isNotEmpty() && a1Id == a1Again && lib.list ("nam").size() == 2, "tones: importing your own capture (twice keeps one copy) " + err);

        // a cab IR: a short decaying, low-passed burst at 44.1 kHz
        auto irFile = tmp.getSiblingFile (tmp.getFileName() + "-cab.wav");
        {
            juce::AudioBuffer<float> ir (1, 2048);
            float lp = 0; juce::Random rnd (7);
            for (int i = 0; i < ir.getNumSamples(); ++i)
            {
                const float noise = i == 0 ? 1.0f : (rnd.nextFloat() * 2 - 1) * std::exp (-i / 180.0f);
                lp += 0.25f * (noise - lp);
                ir.setSample (0, i, lp);
            }
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (irFile.createOutputStream());
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 44100, 1, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples()); }
        }
        const auto irId = lib.importFile (irFile, err);
        CHECK (irId.isNotEmpty() && lib.find (irId) && lib.find (irId)->type == "ir", "tones: importing an impulse response " + err);
        juce::String badErr;
        CHECK (lib.importFile (tmp.getSiblingFile ("nope.txt"), badErr).isEmpty() && badErr.isNotEmpty(), "tones: other files are refused with a reason");

        // the captures themselves, at the capture's own rate and resampled
        auto sine = [] (float* d, int n, juce::int64 start, double rate) { for (int i = 0; i < n; ++i) d[i] = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 110.0 * (double) (start + i) / rate); };
        for (auto id : { exId, a1Id })
            for (double rate : { 48000.0, 44100.0 })
            {
                juce::String e;
                auto cap = NamCapture::load (lib.fileFor (id), e);
                if (cap == nullptr) { CHECK (false, "nam: load " + lib.fileFor (id).getFileName() + " " + e); continue; }
                cap->prepare (rate, 256);
                const int total = (int) rate * 2;
                std::vector<float> out ((size_t) total);
                juce::Random rnd (3);
                for (int pos = 0; pos < total;)
                {
                    const int n = juce::jmin (total - pos, 1 + rnd.nextInt (256));   // odd block sizes too
                    sine (out.data() + pos, n, pos, rate);
                    cap->process (out.data() + pos, n);
                    pos += n;
                }
                bool finite = true; double sum = 0; int crossings = 0;
                const int from = (int) rate / 2;
                for (int i = from; i < total; ++i)
                {
                    finite = finite && std::isfinite (out[(size_t) i]);
                    sum += out[(size_t) i] * out[(size_t) i];
                    if (i > from && (out[(size_t) i - 1] < 0) != (out[(size_t) i] < 0)) ++crossings;
                }
                const double rms = std::sqrt (sum / (total - from));
                const double hz = crossings / 2.0 / ((total - from) / rate);
                CHECK (finite && rms > 0.005 && rms < 4.0 && std::abs (hz - 110.0) < 12.0,
                       "nam: " + cap->architecture() + " capture plays at " + juce::String (rate / 1000.0, 1) + " kHz (rms " + juce::String (rms, 3)
                       + ", " + juce::String (hz, 1) + " Hz, latency " + juce::String (cap->latencySamples()) + ")");
            }
        {
            juce::String e;
            auto a2 = NamCapture::load (lib.fileFor (exId), e);
            CHECK (a2 != nullptr && a2->architecture() == "A2" && std::abs (juce::Decibels::gainToDecibels (a2->levelGain()) - (-18.0f + 26.38f)) < 0.1f,
                   "nam: the example is an A2 (NAM2) capture and its loudness is evened out");
            auto broken = tmp.getSiblingFile (tmp.getFileName() + "-broken.nam"); broken.replaceWithText ("{\"version\": \"0.5.0\", \"architecture\": \"Nope\"}");
            juce::String be;
            CHECK (NamCapture::load (broken, be) == nullptr && be.isNotEmpty(), "nam: a broken capture is refused, not crashed on (" + be + ")");
            broken.deleteFile();
        }

        // the Amp Rack: capture + IR, at 44.1 kHz (resampled to the captures' 48 kHz)
        {
            AmpRackProcessor rack;
            rack.prepareToPlay (44100, 256);
            RackSettings s;
            s.amp.on = true; s.amp.source = "nam"; s.amp.nam = exId; s.amp.namName = "NAM Example (A2)";
            s.cab.on = true; s.cab.source = "ir"; s.cab.ir = irId; s.cab.irName = "cab";
            rack.setSettings (s);
            rack.useTones ({ s });
            CHECK (rack.waitForTones (30000) && rack.toneState (exId) == AmpRackProcessor::ToneState::ready && rack.toneState (irId) == AmpRackProcessor::ToneState::ready,
                   "rack: capture and IR load in the background");
            CHECK (rack.getLatencySamples() == juce::jmax (rack.getLatencySamples(), NamCapture::resampleLatency (44100, 48000)) && rack.getLatencySamples() > 0,
                   "rack: reports one fixed latency (" + juce::String (rack.getLatencySamples()) + " samples)");
            auto run = [&] (AmpRackProcessor& r, double rate, float& rmsOut)
            {
                juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi;
                double sum = 0; int count = 0; bool finite = true;
                for (int blk = 0; blk < (int) (rate * 1.5) / 256; ++blk)
                {
                    sine (b.getWritePointer (0), 256, (juce::int64) blk * 256, rate);
                    b.copyFrom (1, 0, b, 0, 0, 256);
                    r.processBlock (b, midi);
                    if (blk > 60) for (int i = 0; i < 256; ++i) { const float x = b.getSample (0, i); finite = finite && std::isfinite (x); sum += x * x; ++count; }
                    if (blk % 20 == 0) r.collectGarbage();
                }
                rmsOut = (float) std::sqrt (sum / juce::jmax (1, count));
                return finite;
            };
            float rmsNam = 0;
            CHECK (run (rack, 44100, rmsNam) && rmsNam > 0.01f && rmsNam < 0.95f, "rack: NAM capture into an IR cab sounds (rms " + juce::String (rmsNam, 3) + ")");

            // switching to the A1 capture on the audio thread (as riffs change mid-song)
            auto s2 = s; s2.amp.nam = a1Id;
            rack.useTones ({ s, s2 });
            rack.waitForTones (30000);
            rack.setSettings (s2);
            float rmsA1 = 0;
            CHECK (run (rack, 44100, rmsA1) && rmsA1 > 0.005f, "rack: switches to another capture without reloading (rms " + juce::String (rmsA1, 3) + ")");

            // a capture that isn't on this computer: plays the classic amp instead, and says why
            auto s3 = s; s3.amp.nam = "t0123456789abcdef"; s3.amp.namName = "Somebody's Plexi";
            rack.useTones ({ s3 });
            rack.waitForTones (5000);
            juce::String why;
            const auto st = rack.toneState (s3.amp.nam, &why);
            rack.setSettings (s3);
            float rmsMissing = 0;
            CHECK (st == AmpRackProcessor::ToneState::missing && why.isNotEmpty() && run (rack, 44100, rmsMissing) && rmsMissing > 0.01f,
                   "rack: a missing capture falls back to the classic amp (" + why + ")");
            rack.useTones ({});
            rack.collectGarbage();
        }
        // every path through the amp has the same latency, so recordings line up whatever the tone
        {
            {   // beta 4: the Metal gate. A high-gain amp with a chug, then the guitar stops (only faint hiss left):
                // with the gate the hiss is gone soon after (hold 12 ms, release 18 ms); without it the amp keeps it going. The chug isn't cut.
                auto chug = [] (const juce::String& gateType, double& during, double& after)
                {
                    AmpRackProcessor r; r.prepareToPlay (48000, 256);
                    RackSettings s; s.amp.on = true; s.amp.gain = 9; s.cab.on = true;
                    s.gate.on = gateType.isNotEmpty(); s.gate.type = gateType.isEmpty() ? "classic" : gateType; s.gate.threshold = -50;
                    r.setSettings (s); r.useTones ({ s }); r.waitForTones (30000);
                    juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi; juce::Random rng (7);
                    double sumD = 0, sumA = 0; int nD = 0, nA = 0;
                    for (int blk = 0; blk < 300; ++blk)   // 1.6 s: 1 s of chug, then 0.6 s of hiss
                    {
                        for (int i = 0; i < 256; ++i)
                        {
                            const juce::int64 t = (juce::int64) blk * 256 + i;
                            const float hiss = (rng.nextFloat() * 2 - 1) * 0.0006f;   // about -67 dB
                            const float note = t < 48000 ? 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 82.4 * (double) t / 48000) : 0.0f;
                            b.setSample (0, i, note + hiss);
                        }
                        b.copyFrom (1, 0, b, 0, 0, 256);
                        r.processBlock (b, midi);
                        for (int i = 0; i < 256; ++i)
                        {
                            const juce::int64 t = (juce::int64) blk * 256 + i; const double v = b.getSample (0, i);
                            if (t > 24000 && t < 48000) { sumD += v * v; ++nD; }
                            if (t > 48000 + 9600) { sumA += v * v; ++nA; }   // from 200 ms after the guitar stops
                        }
                    }
                    during = std::sqrt (sumD / juce::jmax (1, nD)); after = std::sqrt (sumA / juce::jmax (1, nA));
                };
                double dOff, aOff, dMetal, aMetal;
                chug ({}, dOff, aOff); chug ("metal", dMetal, aMetal);
                const auto db = [] (double v) { return juce::String (juce::Decibels::gainToDecibels (v, -200.0), 1) + " dB"; };
                CHECK (std::abs (dMetal / dOff - 1.0) < 0.02 && aOff > 1.0e-4 && aMetal < aOff * 0.01,
                       "Metal gate: the chug comes through untouched (" + db (dOff) + " / " + db (dMetal) + "); the amp's hiss after it stops is gone ("
                       + db (aOff) + " -> " + db (aMetal) + ")");
            }
            auto impulseDelay = [&] (const RackSettings& s)
            {
                AmpRackProcessor r; r.prepareToPlay (44100, 128);
                r.setSettings (s); r.useTones ({ s }); r.waitForTones (30000);
                juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer midi;
                // settle, then a click
                for (int k = 0; k < 40; ++k) { b.clear(); r.processBlock (b, midi); }
                int at = -1; float best = 0;
                for (int k = 0; k < 16; ++k)
                {
                    b.clear(); if (k == 0) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); }
                    r.processBlock (b, midi);
                    for (int i = 0; i < 128; ++i) if (std::abs (b.getSample (0, i)) > best) { best = std::abs (b.getSample (0, i)); at = k * 128 + i; }
                }
                return std::pair<int, int> (at, r.getLatencySamples());
            };
            RackSettings di;   // everything off
            const auto [diAt, lat] = impulseDelay (di);
            CHECK (diAt == lat, "rack: with the amp off the dry signal is delayed by exactly the reported latency (" + juce::String (diAt) + " / " + juce::String (lat) + ")");
        }

        // ---- 2.4.2: pedals before the amp
        {
            // a 110 Hz sine through the rack (amp and cab off) with these pedals: the level of the
            // fundamental and of its 3rd harmonic (Goertzel), after it settles
            auto play = [&] (const std::vector<PedalSettings>& pedals, std::vector<float>* keep = nullptr)
            {
                AmpRackProcessor r; r.prepareToPlay (48000, 256);
                RackSettings s; s.pedals = pedals;
                r.setSettings (s); r.useTones ({ s }); r.waitForTones (30000);
                juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi;
                std::vector<float> out;
                bool finite = true;
                for (int blk = 0; blk < 300; ++blk)
                {
                    sine (b.getWritePointer (0), 256, (juce::int64) blk * 256, 48000);
                    b.copyFrom (1, 0, b, 0, 0, 256);
                    r.processBlock (b, midi);
                    if (blk >= 100) for (int i = 0; i < 256; ++i) { out.push_back (b.getSample (0, i)); finite = finite && std::isfinite (b.getSample (0, i)); }
                }
                auto goertzel = [&out] (double f)
                {
                    const double w = 2 * juce::MathConstants<double>::pi * f / 48000, c = 2 * std::cos (w);
                    double s1 = 0, s2 = 0;
                    for (auto x : out) { const double s0 = x + c * s1 - s2; s2 = s1; s1 = s0; }
                    return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) out.size();
                };
                if (keep) *keep = out;
                return std::tuple<double, double, bool> (goertzel (110), goertzel (330), finite);
            };
            auto pedal = [] (const char* type, float drive = 5, bool on = true) { PedalSettings p; p.type = type; p.drive = drive; p.on = on; return p; };
            auto impulseDelay = [&] (const RackSettings& s)   // (as above) where a click comes out, and the latency reported
            {
                AmpRackProcessor r; r.prepareToPlay (44100, 128);
                r.setSettings (s); r.useTones ({ s }); r.waitForTones (30000);
                juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer midi;
                for (int k = 0; k < 40; ++k) { b.clear(); r.processBlock (b, midi); }
                int at = -1; float best = 0;
                for (int k = 0; k < 16; ++k)
                {
                    b.clear(); if (k == 0) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); }
                    r.processBlock (b, midi);
                    for (int i = 0; i < 128; ++i) if (std::abs (b.getSample (0, i)) > best) { best = std::abs (b.getSample (0, i)); at = k * 128 + i; }
                }
                return std::pair<int, int> (at, r.latencyNow());
            };

            std::vector<float> none, offOne;
            const auto [f0, h0, ok0] = play ({}, &none);
            const auto [f1, h1, ok1] = play ({ pedal ("fuzz", 8, false) }, &offOne);
            CHECK (ok0 && ok1 && none == offOne, "pedals: a pedal that's switched off leaves the guitar exactly as it was");
            for (auto& t : pedalTypes())
            {
                const auto [f, h, ok] = play ({ pedal (t.id, 7) });
                const bool clean = juce::String (t.id) == "boost";
                CHECK (ok && f > 0.01 && (clean ? h / f < 0.02 : h / f > 3 * h0 / f0 + 0.02),
                       juce::String ("pedals: ") + t.label + (clean ? " is louder and clean" : " adds harmonics") + " (3rd harmonic " + juce::String (h / juce::jmax (1e-9, f), 3) + " of the note)");
            }
            const auto [fb, hb, okb] = play ({ pedal ("boost", 8) });
            CHECK (okb && fb > f0 * 2, "pedals: BOOST at 8 turns the guitar up (x" + juce::String (fb / f0, 1) + ")");
            const auto [fd1, hd1, okd1] = play ({ pedal ("overdrive", 2) });
            const auto [fd9, hd9, okd9] = play ({ pedal ("overdrive", 9) });
            CHECK (okd1 && okd9 && hd9 / fd9 > hd1 / fd1, "pedals: more DRIVE, more distortion");
            std::vector<float> ab, ba;
            play ({ pedal ("boost", 9), pedal ("fuzz", 3) }, &ab);
            play ({ pedal ("fuzz", 3), pedal ("boost", 9) }, &ba);
            double diff = 0;
            for (size_t i = 0; i < juce::jmin (ab.size(), ba.size()); ++i) diff += std::abs (ab[i] - ba[i]);
            CHECK (diff / (double) juce::jmax ((size_t) 1, ab.size()) > 0.01, "pedals: their order matters (a boost into a fuzz isn't a fuzz into a boost)");

            // saved with the song; at most four; anything unknown plays an overdrive
            RackSettings s;
            for (auto* t : { "boost", "fuzz", "overdrive", "distortion" }) s.pedals.push_back (pedal (t, 3));
            s.pedals[1].on = false; s.pedals[2].source = "nam"; s.pedals[2].nam = exId; s.pedals[2].namName = "NAM Example (A2)";
            auto back = RackSettings::fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
            CHECK (back.pedals == s.pedals, "pedals: saved and loaded with the riff, in order, with their captures");
            auto v = s.toVar();
            juce::Array<juce::var> ten;
            for (int i = 0; i < 10; ++i) ten.add (pedal ("fuzz").toVar());
            v.getDynamicObject()->setProperty ("pedals", ten);
            auto odd = PedalSettings::fromVar (juce::JSON::parse ("{\"type\":\"wah\",\"drive\":42}"));
            CHECK (RackSettings::fromVar (v).pedals.size() == 8 && odd.type == "overdrive" && odd.drive == 10 && RackSettings::fromVar (juce::var()).pedals.empty(),
                   "pedals: at most eight (AMP FORGE); an unknown type plays an overdrive; songs from before 2.4.2 have none");

            // ---- 2.4.3: AMP FORGE, the blocks in any order
            {
                auto join = [] (const juce::StringArray& a) { return a.joinIntoString (" "); };
                RackSettings f;
                f.pedals = { pedal ("boost"), pedal ("fuzz") };
                CHECK (join (f.chain()) == "gate comp p0 p1 amp cab chorus delay reverb" && f.isStandard() && f.order.isEmpty(),
                       "forge: with no order of its own, a rack plays in the standard order (" + join (f.chain()) + ")");
                // a pedal after the amp (an effects loop): the pedals are renumbered in the order they play
                auto loop = f;
                CHECK (loop.moveBlock ("p0", loop.chain().indexOf ("cab")) && join (loop.chain()) == "gate comp p0 amp p1 cab chorus delay reverb"
                       && loop.pedals[0].type == "fuzz" && loop.pedals[1].type == "boost" && ! loop.isStandard(),
                       "forge: a pedal moved after the amp plays there, pedals numbered in playing order (" + join (loop.chain()) + ")");
                auto back = RackSettings::fromVar (juce::JSON::parse (juce::JSON::toString (loop.toVar())));
                CHECK (join (back.chain()) == join (loop.chain()) && back.pedals == loop.pedals, "forge: the chain is saved and loaded with the riff");
                // the guitar is mono until chorus, delay or reverb, so those stay last (in any order among themselves)
                auto st = f;
                const bool refused = ! st.moveBlock ("reverb", 0) && ! st.moveBlock ("amp", st.chain().size() - 1);
                const bool swapped = st.moveBlock ("reverb", st.chain().indexOf ("chorus"));
                CHECK (refused && swapped && join (st.chain()).endsWith ("cab reverb chorus delay"), "forge: chorus, delay and reverb stay after the mono blocks, in any order (" + join (st.chain()) + ")");
                // taking blocks out, adding a second amp and cab
                auto ed = f;
                ed.removeBlock ("gate");
                ed.removeBlock ("p0");
                const auto a2 = ed.addBlock ("amp2", ed.chain().indexOf ("cab") + 1);
                const auto c2 = ed.addBlock ("cab2", ed.chain().size());
                CHECK (a2 == "amp2" && c2 == "cab2" && join (ed.chain()) == "comp p0 amp cab amp2 cab2 chorus delay reverb" && ed.pedals.size() == 1 && ed.pedals[0].type == "fuzz"
                       && ! ed.gate.on && ed.amp2.on && ! ed.addable().contains ("amp2") && ed.addable().contains ("gate"),
                       "forge: blocks taken out and a second amp and cab added (" + join (ed.chain()) + ")");
                ed.gate.on = true;   // switched on in the AMP RACK: back where it goes
                CHECK (ed.chain()[0] == "gate", "forge: a block switched back on returns to its place");
                const auto np = ed.addBlock ("pedal", 0, pedal ("distortion"));
                CHECK (np == "p0" && ed.pedals[0].type == "distortion" && ed.chain()[0] == "p0", "forge: a pedal added first plays first (" + join (ed.chain()) + ")");
                // the AMP RACK can show a chain only in its own order
                auto off = f; off.removeBlock ("gate"); off.removeBlock ("chorus");
                CHECK (off.isStandard() && ! ed.isStandard(), "forge: blocks only taken out still show in the AMP RACK; a second amp doesn't");

                // the engine plays it in that order: the standard order spelled out sounds exactly like none,
                // and a fuzz after the amp doesn't sound like one before it
                auto render = [&] (const RackSettings& rs)
                {
                    AmpRackProcessor r; r.prepareToPlay (48000, 256);
                    r.setSettings (rs); r.useTones ({ rs }); r.waitForTones (30000);
                    juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi;
                    std::vector<float> out;
                    for (int blk = 0; blk < 300; ++blk)   // 1.6 s: 1 s of chug, then 0.6 s of hiss
                    {
                        sine (b.getWritePointer (0), 256, (juce::int64) blk * 256, 48000);
                        b.copyFrom (1, 0, b, 0, 0, 256);
                        r.processBlock (b, midi);
                        for (int i = 0; i < 256; ++i) out.push_back (b.getSample (0, i) + b.getSample (1, i));
                    }
                    return out;
                };
                RackSettings tone; tone.amp.on = true; tone.cab.on = true; tone.chorus.on = true; tone.delay.on = true; tone.reverb.on = true; tone.gate.on = true;
                tone.pedals = { pedal ("fuzz", 6) };
                auto spelled = tone; spelled.order = spelled.chain();
                CHECK (render (tone) == render (spelled), "forge: the standard order spelled out plays exactly like the AMP RACK");
                auto after = tone; after.moveBlock ("p0", after.chain().indexOf ("amp") + 1);
                const auto x = render (tone), y = render (after);
                double d = 0; for (size_t i = 0; i < x.size(); ++i) d += std::abs (x[i] - y[i]);
                CHECK (d / (double) x.size() > 0.005, "forge: a fuzz after the amp sounds different from one before it");
                auto fxOrder = tone; fxOrder.moveBlock ("reverb", fxOrder.chain().indexOf ("chorus"));
                const auto z = render (fxOrder);
                double dz = 0; bool fin = true; for (size_t i = 0; i < x.size(); ++i) { dz += std::abs (x[i] - z[i]); fin = fin && std::isfinite (z[i]); }
                CHECK (fin && dz > 0, "forge: reverb before chorus and delay plays (and differs)");

                // two amps: the rack's latency covers both, and a click still comes out exactly that late
                RackSettings two; two.amp.on = true; two.amp.model = "clean"; two.amp.gain = 1;
                two.addBlock ("amp2", two.chain().indexOf ("amp") + 1); two.amp2.model = "clean"; two.amp2.gain = 1;
                RackSettings one; one.amp = two.amp;
                const auto [twoAt, twoLat] = impulseDelay (two);
                const auto [oneAt, oneLat] = impulseDelay (one);
                // (the click's peak moves a few samples through a second amp's tone stack and filters: far less than its delay)
                CHECK (twoLat == 2 * oneLat && oneLat > 8 && std::abs ((twoAt - twoLat) - (oneAt - oneLat)) <= 4,
                       "forge: two amps double the rack's latency, and the guitar comes out that late (" + juce::String (twoAt - twoLat) + " / " + juce::String (oneAt - oneLat)
                       + ", latency " + juce::String (oneLat) + ")");
                auto twoOff = two; twoOff.amp2.on = false;
                CHECK (impulseDelay (twoOff).second == oneLat, "forge: a second amp switched off adds no delay");

                // duplicating: a pedal right after itself, the amp and cab as the second ones (with their settings)
                RackSettings du; du.pedals = { pedal ("fuzz", 7) }; du.amp.on = true; du.amp.model = "lead"; du.amp.gain = 8;
                const auto pCopy = du.duplicateBlock ("p0");
                const auto aCopy = du.duplicateBlock ("amp");
                CHECK (pCopy == "p1" && du.pedals.size() == 2 && du.pedals[1] == du.pedals[0] && aCopy == "amp2" && du.amp2.model == "lead" && du.amp2.gain == 8
                       && join (du.chain()) == "gate comp p0 p1 amp amp2 cab chorus delay reverb" && ! du.canDuplicate ("amp") && ! du.canDuplicate ("gate")
                       && du.duplicateBlock ("reverb").isEmpty(),
                       "forge: Duplicate copies a pedal right after it, and the amp as the second amp (" + join (du.chain()) + ")");
                // the factory presets that show AMP FORGE off
                const RackSettings* loopBoost = nullptr; const RackSettings* stack = nullptr;
                for (auto& [name, rs] : factoryPresets()) { if (name == "Loop Boost") loopBoost = &rs; if (name == "Amp Stack") stack = &rs; }
                CHECK (loopBoost != nullptr && stack != nullptr && factoryPresets().back().first == "DI (No Amp)"
                       && loopBoost->chain().indexOf ("p1") > loopBoost->chain().indexOf ("amp") && ! loopBoost->isStandard()
                       && stack->chain().contains ("amp2") && stack->chain().indexOf ("reverb") < stack->chain().indexOf ("delay"),
                       "forge: factory presets Loop Boost (a boost after the amp) and Amp Stack (two amps, reverb into delay)");
            }

            // a pedal that plays a capture: the rack's latency grows by the capture's resampling at 44.1 kHz,
            // and the guitar still comes out exactly that late
            RackSettings withCap; PedalSettings cp; cp.source = "nam"; cp.nam = exId; cp.namName = "NAM Example (A2)"; withCap.pedals.push_back (cp);
            const auto [capAt, capLat] = impulseDelay (withCap);
            const auto [plainAt, plainLat] = impulseDelay (RackSettings());
            // (the same capture as the amp, flat EQ: where its own sound puts a click's peak)
            RackSettings asAmp; asAmp.amp.on = true; asAmp.amp.source = "nam"; asAmp.amp.nam = exId;
            asAmp.amp.bass = asAmp.amp.mid = asAmp.amp.treble = asAmp.amp.presence = 5;
            const auto [ampAt, ampLat] = impulseDelay (asAmp);
            CHECK (capLat == plainLat + NamCapture::resampleLatency (44100, 48000) && std::abs ((capAt - capLat) - (ampAt - ampLat)) <= 1,
                   "pedals: a capture pedal adds its resampling delay to the rack's latency, and lines up like the same capture as the amp ("
                   + juce::String (capAt - capLat) + " / " + juce::String (ampAt - ampLat) + ")");
            CHECK (PedalChain::latencyFor ({ cp }, 48000) == 0 && PedalChain::latencyFor ({ pedal ("fuzz") }, 44100) == 0,
                   "pedals: no extra delay at 48 kHz, or for built-in pedals");
            // one capture as the amp and a pedal at once: the pedal is skipped (a capture plays in one place)
            RackSettings both = withCap; both.amp.on = true; both.amp.source = "nam"; both.amp.nam = exId;
            float bothRms = 0;
            {
                AmpRackProcessor r; r.prepareToPlay (48000, 256); r.setSettings (both); r.useTones ({ both }); r.waitForTones (30000);
                juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi; double sum = 0; int cnt = 0; bool fin = true;
                for (int blk = 0; blk < 200; ++blk)
                {
                    sine (b.getWritePointer (0), 256, (juce::int64) blk * 256, 48000); b.copyFrom (1, 0, b, 0, 0, 256);
                    r.processBlock (b, midi);
                    if (blk > 60) for (int i = 0; i < 256; ++i) { const float x = b.getSample (0, i); fin = fin && std::isfinite (x); sum += x * x; ++cnt; }
                }
                bothRms = fin ? (float) std::sqrt (sum / juce::jmax (1, cnt)) : -1.0f;
            }
            CHECK (bothRms > 0.005f, "pedals: the amp's own capture as a pedal too plays safely (rms " + juce::String (bothRms, 3) + ")");
        }

        // songs remember which capture and IR (and their names, for a computer without them)
        {
            RackSettings s; s.amp.source = "nam"; s.amp.nam = exId; s.amp.namName = "NAM Example (A2)"; s.cab.source = "ir"; s.cab.ir = irId; s.cab.irName = "cab";
            auto back = RackSettings::fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
            CHECK (back.amp.source == "nam" && back.amp.nam == exId && back.amp.namName == "NAM Example (A2)" && back.cab.source == "ir" && back.cab.ir == irId,
                   "rack: NAM and IR choices are saved with the song");
            auto old = RackSettings::fromVar (juce::JSON::parse ("{\"amp\":{\"on\":true,\"model\":\"lead\"},\"cab\":{\"on\":true,\"type\":\"2x12\"}}"));
            CHECK (old.amp.source == "classic" && old.amp.model == "lead" && old.cab.source == "classic" && old.cab.type == "2x12", "rack: songs from before 1.9.0 keep their classic amp and cab");
        }
        juce::String rmErr;
        CHECK (lib.remove (a1Id, rmErr) && ! lib.find (a1Id) && lib.list ("nam").size() == 1, "tones: removing a capture");
        lib.setRoot (tmp);
        CHECK (lib.list().size() == 2 && lib.find (irId) && lib.find (irId)->name.isNotEmpty(), "tones: the library index survives a restart");

        // ---- TONE3000 (no network: canned answers in the documented shapes)
        {
            // RFC 7636 appendix B
            CHECK (T3k::challengeFor ("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk") == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", "t3k: PKCE S256 challenge matches the RFC");
            const auto v = T3k::makeVerifier();
            bool unreserved = v.length() == 64 && v.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~");
            CHECK (unreserved && T3k::makeVerifier() != v, "t3k: verifiers are 64 random unreserved characters");
            const auto url = T3k::authorizeUrl ("abc", "xyz").toString (true);
            CHECK (url.startsWith ("https://www.tone3000.com/api/v1/oauth/authorize?") && url.contains ("client_id=t3k_pub_") && url.contains ("redirect_uri=riffforge%3A%2F%2Ftone3000")
                   && url.contains ("code_challenge_method=S256") && url.contains ("response_type=code") && url.contains ("state=xyz") && ! url.contains ("t3k_cs_"),
                   "t3k: sign-in link (publishable key only)");
            auto r = T3k::parseRedirect ("riffforge://tone3000?code=c0de&state=xyz&tone_id=42");
            CHECK (r && r->ok() && r->code == "c0de" && r->state == "xyz" && r->toneId == "42", "t3k: reads TONE3000's redirect");
            auto c = T3k::parseRedirect ("riffforge://tone3000?canceled=true&state=xyz");
            auto e = T3k::parseRedirect ("riffforge://tone3000?error=access_denied&state=xyz");
            CHECK (c && c->canceled && ! c->ok() && e && e->error == "access_denied" && ! T3k::parseRedirect ("https://example.com/?code=1"), "t3k: cancel, errors and other links");

            const auto page = T3k::parsePage (juce::JSON::parse (R"({"data":[{"id":101,"title":"Plexi Crunch","gear":"amp-cab","format":"nam","license":"cc-by",
                "images":["https://img/1.jpg"],"tags":[{"id":1,"name":"Rock"},{"id":2,"name":"Classic Rock"}],"makes":[{"id":3,"name":"Marshall"}],
                "downloads_count":1234,"favorites_count":56,"user":{"id":9,"username":"amp_guy","display_name":null,"is_verified":false,"avatar_url":"https://img/a.png"},
                "url":"https://www.tone3000.com/tones/plexi-crunch-101"}],"page":2,"page_size":24,"total":30,"total_pages":2})"));
            CHECK (page.tones.size() == 1 && page.page == 2 && page.totalPages == 2 && page.total == 30, "t3k: reads a page of tones");
            if (! page.tones.empty())
            {
                const auto& t = page.tones[0];
                CHECK (t.id == "101" && t.title == "Plexi Crunch" && t.image == "https://img/1.jpg" && t.tags.contains ("Classic Rock") && t.makes[0] == "Marshall"
                       && t.downloads == 1234 && t.user.credit() == "amp_guy" && T3k::gearLabel (t.gear) == "Full Rig" && T3k::licenseLabel (t.license) == "CC BY 4.0",
                       "t3k: tone details, creator credit (username when there's no display name), gear and licence");
                const auto models = T3k::parseModels (juce::JSON::parse (R"({"data":[
                    {"id":1,"name":"Lite","size":"lite","model_url":"https://m/1.nam","architecture_version":"2","tone_id":101},
                    {"id":2,"name":"Standard","size":"standard","model_url":"https://m/2.nam","architecture_version":"1","tone_id":101},
                    {"id":3,"name":"Standard","size":"standard","model_url":"https://m/3.nam","architecture_version":"2","tone_id":101}],"page":1,"total_pages":1})"));
                const auto pick = T3k::pickModel (models);
                const auto pickA1 = T3k::pickModel (models, false);
                CHECK (models.size() == 3 && pick && pick->id == "3" && pickA1 && pickA1->id == "2", "t3k: downloads NAM2 standard first (or NAM when asked)");
                if (pick)
                {
                    const auto info = T3k::toneInfoFor (t, *pick);
                    CHECK (info.source == "tone3000" && info.creator == "amp_guy" && info.license == "cc-by" && info.arch == "A2" && info.t3kTone == "101"
                           && info.genres.contains ("rock") && info.url.contains ("tone3000.com") && T3k::fileNameFor (t, *pick).endsWith (".nam"),
                           "t3k: a download keeps its creator, licence, link and genres");
                }
            }
            const auto toks = T3k::parseTokens (juce::JSON::parse (R"({"access_token":"a","refresh_token":"r","token_type":"bearer","expires_in":3600})"), 1000);
            CHECK (toks.valid() && toks.refresh == "r" && toks.expiresAt == 1000 + 3600000, "t3k: reads tokens");
            const auto q = T3k::searchParams ("Hard Rock", "both", 3);
            CHECK (q["tags"] == "hard-rock" && q["format"] == "nam" && q["page"] == "3" && q["sort"] == "downloads-all-time" && ! q.containsKey ("architecture")
                   && T3k::searchParams ({}, "1", 1)["architecture"] == "1"
                   && T3k::genres().contains ("Metal") && T3k::genres().contains ("Jazz") && T3k::genres().contains ("Country"),
                   "t3k: genre searches (both architectures: none sent, TONE3000 takes one per search)");
            {   // 2.4.2: A1 and A2 searched separately and put together, most downloaded first, without repeats
                const auto a1 = juce::JSON::parse (R"({"data":[{"id":1,"title":"Old TS9","downloads_count":500},{"id":3,"title":"Fuzz","downloads_count":20}],"page":1,"total_pages":4,"total":40})");
                const auto a2 = juce::JSON::parse (R"({"data":[{"id":2,"title":"New Klon","downloads_count":900},{"id":1,"title":"Old TS9","downloads_count":500}],"page":1,"total_pages":2,"total":18})");
                const auto m = T3k::parsePage (T3k::mergePages (a1, a2, true));
                juce::StringArray titles;
                for (auto& t : m.tones) titles.add (t.title);
                CHECK (titles.joinIntoString (",") == "New Klon,Old TS9,Fuzz" && m.totalPages == 4 && m.total == 58,
                       "t3k: A1 and A2 results put together, most downloaded first, no repeats (" + titles.joinIntoString (",") + ")");
            }
        }
        ToneLibrary::get().setRoot ({});
        tmp.deleteRecursively();
        irFile.deleteFile();
    }


    // ---- 1.9.5: drum patterns by genre, Groove MIDI Dataset grooves, importing MIDI
    {
        auto& lib = DrumPatterns::get();
        const auto all = lib.all();
        std::set<juce::String> ids; bool lengthsOk = true, unique = true;
        int groove = 0, own = 0;
        for (auto& p : all)
        {
            unique = unique && ids.insert (p.id).second;
            for (auto& l : p.steps) lengthsOk = lengthsOk && (int) l.size() == p.stepsPerBar() * p.bars;
            lengthsOk = lengthsOk && (p.bars == 1 || p.bars == 2 || p.bars == 4) && p.hitCount() > 0;
            groove += p.source == "groove"; own += p.source == "riffforge";
        }
        CHECK (groove >= 150 && own >= 35 && unique && lengthsOk,
               "patterns: " + juce::String (groove) + " Groove MIDI Dataset grooves and " + juce::String (own) + " of RiffForge's own, all well-formed");
        juce::StringArray thin;
        for (auto& g : DrumPatterns::genres())
            if (g != "My Patterns" && lib.count (g, 4) < 3) thin.add (g);
        CHECK (thin.isEmpty(), "patterns: every genre has at least 3 patterns in 4/4 " + thin.joinIntoString (", "));
        bool credited = true;
        for (auto& p : all) if (p.source == "groove") credited = credited && p.credit.contains ("Groove MIDI Dataset") && p.credit.contains ("CC BY 4.0");
        CHECK (credited, "patterns: every Groove MIDI Dataset groove credits the dataset and its licence");
        bool oldNames = true;
        for (auto n : { "Rock", "Hard Rock", "Funk", "Blues Shuffle", "Metal", "Punk", "Half-Time", "Ballad", "Disco", "Reggae", "Country Train" })
            oldNames = oldNames && lib.findByName (n).has_value();
        CHECK (oldNames && lib.count ("Metal", 4) >= 8 && lib.count ("Jazz", 4) >= 10 && lib.count ("Country", 3) >= 1, "patterns: the old styles are still there; Metal, Jazz and 3/4 have patterns");
        CHECK (lib.count ("Metal", 4) >= 28 && lib.count ("Metal", 3) >= 2 && lib.count ("Metal", 5) >= 1 && lib.count ("Metal", 7) >= 1,
               "patterns: 2.0's metal patterns: " + juce::String (lib.count ("Metal", 4)) + " in 4/4, plus 3/4, 5/4 and 7/4");

        // a two-bar pattern loops through a four-bar riff, and comes back after save/load
        {
            Project q = Project::createDemo();
            auto& r = q.riffs[0];
            auto br = lib.find ("rf:breakdown");
            CHECK (br.has_value() && br->bars == 2, "patterns: Breakdown is two bars");
            if (br)
            {
                br->applyTo (r.drums, r.beatsPerBar);
                r.drums.pattern[Lane::snare][1] = Step::ghost;
                auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_patterns.riffforge");
                juce::String err; saveProjectFile (q, f, err);
                Project back; loadProjectFile (back, f, err);
                const auto& d = back.riffs[0].drums;
                CHECK (d.bars == 2 && d.length() == 32 && d.patternId == "rf:breakdown" && d.genre == "Metal" && d.pattern == r.drums.pattern
                       && d.pattern[Lane::snare][1] == Step::ghost, "patterns: two-bar patterns and ghost notes save and load");
                f.deleteFile();
                // the second bar's kicks are heard in bars 2 and 4
                r.bpm = 120; r.bars = 4;
                juce::AudioBuffer<float> b; renderOffline (q, { r.id }, -1, 48000, b);
                CHECK (peakOf (b) > 0.05f && b.getNumSamples() >= 48000 * 8, "patterns: a two-bar pattern plays through a four-bar riff");
                // 3/4: each bar is cut to fit
                resizePattern (r.drums, 12);
                CHECK (r.drums.bars == 2 && r.drums.length() == 24 && r.drums.pattern[Lane::kick][12] == br->steps[Lane::kick][16], "patterns: changing the time signature keeps both bars");
            }
        }

        // round trip: a pattern written as MIDI imports back the same
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-pat-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        tmp.createDirectory();
        auto writeMidi = [&] (const juce::MidiFile& mf, const juce::String& name)
        {
            auto f = tmp.getChildFile (name);
            juce::FileOutputStream out (f);
            mf.writeTo (out);
            return f;
        };
        for (auto id : { "rf:funk", "rf:breakdown", "rf:blues-shuffle", "rf:texas-shuffle", "rf:country-waltz" })
        {
            auto p = lib.find (id);
            if (! p) { CHECK (false, juce::String ("patterns: missing ") + id); continue; }
            p->bpm = 100;
            const auto f = writeMidi (MidiDrums::toMidi (*p, 4 / p->bars), juce::String (id).fromFirstOccurrenceOf (":", false, false) + ".mid");
            juce::String err, note;
            auto back = MidiDrums::importFile (f, err, note);
            bool same = back.has_value() && back->bars == p->bars && back->beats == p->beats && back->unit == p->unit
                        && std::abs (back->swing - p->swing) < 0.15f;
            if (same)
                for (int l = 0; l < Lane::count; ++l)
                    for (int i = 0; i < p->length(); ++i)
                        same = same && (back->steps[(size_t) l][(size_t) i] != 0) == (p->steps[(size_t) l][(size_t) i] != 0);
            CHECK (same, juce::String ("patterns: ") + p->name + " exports to MIDI and imports back the same "
                   + (back ? "(bars " + juce::String (back->bars) + ", swing " + juce::String (back->swing, 2) + "/" + juce::String (back->unit) + ")" : err));
        }

        // a played performance: a bar of silence, humanised timing, fills every 4th bar, played on channel 10
        {
            juce::MidiMessageSequence seq;
            seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
            seq.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
            juce::Random rnd (11);
            const double tpq = 960;
            auto hit = [&] (double beat, int note, int vel)
            {
                const double t = (beat + (rnd.nextDouble() - 0.5) * 0.06) * tpq;   // +-15 ms at 120 BPM
                seq.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) vel), juce::jmax (0.0, t));
                seq.addEvent (juce::MidiMessage::noteOff (10, note), juce::jmax (0.0, t) + 60);
            };
            for (int bar = 1; bar <= 12; ++bar)
            {
                const double b0 = bar * 4.0;
                if (bar % 4 == 0)
                {
                    for (int k = 0; k < 16; ++k) hit (b0 + k * 0.25, k < 8 ? 38 : 45, 90);   // a fill
                    continue;
                }
                for (int e = 0; e < 8; ++e) hit (b0 + e * 0.5, 42, e % 2 == 0 ? 100 : 70);
                hit (b0, 36, 110); hit (b0 + 2.5, 36, 100); hit (b0 + 2.0, 36, 105);
                hit (b0 + 1, 38, 115); hit (b0 + 3, 38, 112);
                hit (b0 + 3.75, 38, 35);   // a ghost note
                hit (b0 + 1, 81, 80);      // a triangle: not a drum we play
            }
            juce::MidiFile mf; mf.setTicksPerQuarterNote ((int) tpq); mf.addTrack (seq);
            juce::String err, note;
            auto p = MidiDrums::importFile (writeMidi (mf, "performance.mid"), err, note);
            const auto lane = [&] (int l) { return p ? PatternText::encode (p->steps[(size_t) l]) : juce::String(); };
            CHECK (p && p->bars == 1 && p->swing == 0 && lane (Lane::kick) == "X.......x.x....." && lane (Lane::chh).removeCharacters ("xXg") == "........"
                   && lane (Lane::snare) == "....X.......X..g" && note.contains ("bars") && note.contains ("weren't drums"),
                   "patterns: a played MIDI groove imports as its main loop (kick " + lane (Lane::kick) + ", snare " + lane (Lane::snare) + ") " + note);
        }
        // a shuffle: off-beats on the last triplet
        {
            juce::MidiMessageSequence seq;
            for (int bar = 0; bar < 4; ++bar)
                for (int beat = 0; beat < 4; ++beat)
                {
                    const double b = (bar * 4 + beat) * 480.0;
                    seq.addEvent (juce::MidiMessage::noteOn (10, 42, (juce::uint8) 100), b);
                    seq.addEvent (juce::MidiMessage::noteOn (10, 42, (juce::uint8) 80), b + 320);   // 2/3 of a beat
                    if (beat % 2 == 0) seq.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), b);
                    else seq.addEvent (juce::MidiMessage::noteOn (10, 38, (juce::uint8) 100), b);
                }
            juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
            juce::String err, note;
            auto p = MidiDrums::importFile (writeMidi (mf, "shuffle.mid"), err, note);
            CHECK (p && p->unit == 8 && p->swing > 0.85f && PatternText::encode (p->steps[Lane::chh]).replaceCharacter ('X', 'x') == "x.x.x.x.x.x.x.x.",
                   "patterns: a shuffle is heard as one (8th shuffle, swing " + (p ? juce::String (p->swing, 2) : err) + ")");
        }
        // what can't be imported says why
        {
            juce::MidiMessageSequence seq;
            seq.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            seq.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 480);
            juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
            juce::String err, note;
            CHECK (! MidiDrums::importFile (writeMidi (mf, "piano.mid"), err, note) && err.contains ("General MIDI"), "patterns: a piano part is refused (" + err + ")");
            juce::MidiMessageSequence s58;
            s58.addEvent (juce::MidiMessage::timeSignatureMetaEvent (5, 8), 0);
            s58.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), 0);
            juce::MidiFile m58; m58.setTicksPerQuarterNote (480); m58.addTrack (s58);
            juce::String e2;
            CHECK (! MidiDrums::importFile (writeMidi (m58, "five-eight.mid"), e2, note) && e2.contains ("5/8"), "patterns: 5/8 is refused (" + e2 + ")");
            juce::String e3;
            CHECK (! MidiDrums::importFile (tmp.getChildFile ("nope.mid"), e3, note) && e3.isNotEmpty(), "patterns: a missing file is refused");

            // 2.4.6: drum maps. The same groove on another plugin's notes is found and read right.
            {
                auto groove = [&] (int kick, int snare, int hat, int extra)
                {
                    juce::MidiMessageSequence seq;
                    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
                    seq.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
                    auto hit = [&] (double beat, int n) { seq.addEvent (juce::MidiMessage::noteOn (10, n, (juce::uint8) 100), beat * 480); seq.addEvent (juce::MidiMessage::noteOff (10, n), beat * 480 + 40); };
                    for (int bar = 0; bar < 2; ++bar)
                    {
                        const double b0 = bar * 4.0;
                        for (int e = 0; e < 8; ++e) hit (b0 + e * 0.5, hat);
                        hit (b0, kick); hit (b0 + 2, kick); hit (b0 + 1, snare); hit (b0 + 3, snare);
                        if (extra >= 0) hit (b0 + 3.5, extra);
                    }
                    juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
                    return mf;
                };
                const juce::String hatsWant = "X.X.X.X.X.X.X.X.";
                auto laneOf = [] (const DrumPattern& p, int l) { return PatternText::encode (p.steps[(size_t) l]).replaceCharacters ("xg", "XX"); };
                // GetGood Drums: hi-hat tip on 49 (a crash in General MIDI), rack tom on 42 (GM's closed hat)
                const auto ggd = groove (36, 38, 49, 42);
                CHECK (DrumMaps::guess (ggd).map.id == "ggd", "drum maps: a GetGood Drums groove is recognised (" + DrumMaps::guess (ggd).map.id + ")");
                juce::String e4, n4;
                auto pg = MidiDrums::importFile (writeMidi (ggd, "ggd.mid"), e4, n4);
                CHECK (pg && laneOf (*pg, Lane::chh) == hatsWant && laneOf (*pg, Lane::crash).containsOnly (".") && laneOf (*pg, Lane::tom).contains ("X") && n4.contains ("GetGood"),
                       "drum maps: ...and read as hats and a tom, not crashes and hats (" + n4 + ")");
                // Toontrack: tight hi-hat tip on 63, which General MIDI doesn't have
                const auto tt = groove (36, 38, 63, -1);
                CHECK (DrumMaps::guess (tt).map.id == "toontrack", "drum maps: an EZdrummer / Superior Drummer groove is recognised");
                juce::String e5, n5;
                auto pt = MidiDrums::importFile (writeMidi (tt, "sd3.mid"), e5, n5);
                CHECK (pt && laneOf (*pt, Lane::chh) == hatsWant, "drum maps: ...its tight hats land on the hi-hat");
                // Addictive Drums 2: closed hi-hat tip on 49 (a crash in General MIDI), side stick on 42
                const auto ad2 = groove (36, 38, 49, 42);
                juce::String e10, n10;
                auto pa = MidiDrums::importFile (writeMidi (ad2, "ad2.mid"), e10, n10, "ad2");
                CHECK (pa && laneOf (*pa, Lane::chh) == hatsWant && laneOf (*pa, Lane::snare).contains ("X") && laneOf (*pa, Lane::crash).containsOnly ("."),
                       "drum maps: Addictive Drums 2's hi-hat notes land on the hi-hat");
                CHECK (DrumMaps::guess (groove (36, 38, 50, -1)).map.id == "ad2", "drum maps: an Addictive Drums 2 groove (hi-hat shaft on 50) is recognised");
                // General MIDI stays General MIDI; a map can be forced
                const auto gm = groove (36, 38, 42, 49);
                CHECK (DrumMaps::guess (gm).map.id == "gm", "drum maps: a General MIDI groove stays General MIDI");
                juce::String e6, n6;
                auto forced = MidiDrums::importFile (writeMidi (gm, "gm-as-ggd.mid"), e6, n6, "ggd");
                CHECK (forced && laneOf (*forced, Lane::tom) == hatsWant, "drum maps: a map picked by hand is used (GM hats read as GetGood toms)");
                // your own map, from JSON
                juce::String e7;
                auto mine = DrumMaps::fromJson ("{\"name\":\"My e-kit\",\"notes\":{\"60\":\"kick\",\"62\":\"snare\",\"64\":\"hi-hat\",\"65\":\"none\"}}", "user:ekit", e7);
                CHECK (mine && mine->laneFor (60) == Lane::kick && mine->laneFor (64) == Lane::chh && mine->laneFor (65) == -1 && mine->laneFor (36) == -1,
                       "drum maps: your own map from a JSON file");
                auto back = mine ? DrumMaps::fromJson (DrumMaps::toJson (*mine), "user:ekit", e7) : std::nullopt;
                CHECK (back && back->name == "My e-kit" && back->lane == mine->lane, "drum maps: saved and read back the same");
                CHECK (! DrumMaps::fromJson ("{\"name\":\"x\",\"notes\":{\"60\":\"cowbell\"}}", "user:x", e7) && e7.isNotEmpty(), "drum maps: a map with no drums is refused");

                // a whole song: 8 bars of verse (hats), 8 of chorus (ride, busier kick), 8 of verse, with a fill
                {
                    juce::MidiMessageSequence seq;
                    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
                    seq.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
                    auto hit = [&] (double beat, int n) { seq.addEvent (juce::MidiMessage::noteOn (10, n, (juce::uint8) 100), beat * 480); seq.addEvent (juce::MidiMessage::noteOff (10, n), beat * 480 + 40); };
                    for (int bar = 0; bar < 24; ++bar)
                    {
                        const double b0 = bar * 4.0;
                        const bool chorus = bar >= 8 && bar < 16;
                        if (bar == 7) { for (int k = 0; k < 16; ++k) hit (b0 + k * 0.25, k < 8 ? 38 : 45); continue; }   // a fill
                        for (int e = 0; e < 8; ++e) hit (b0 + e * 0.5, chorus ? 51 : 42);
                        hit (b0, 36); hit (b0 + 2, 36); hit (b0 + 1, 38); hit (b0 + 3, 38);
                        if (chorus) { hit (b0 + 1.5, 36); hit (b0 + 2.5, 36); }
                    }
                    juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
                    juce::String e8;
                    auto split = MidiDrums::splitSong (writeMidi (mf, "whole song.mid"), e8);
                    juce::String layout;
                    if (split) for (auto& sct : split->sections) layout << juce::String::charToString ((juce::juce_wchar) ('A' + sct.groove)) << sct.fromBar + 1 << "-" << sct.fromBar + sct.bars << " ";
                    CHECK (split && split->grooves.size() == 2 && split->sections.size() == 3 && split->sections[1].fromBar == 8 && split->sections[1].bars == 8
                           && split->sections[2].groove == 0 && split->bpm == 120,
                           "song MIDI: a whole song splits into its grooves, verse / chorus / verse (" + layout + e8 + ")");
                    CHECK (split && laneOf (split->grooves[0], Lane::chh).substring (0, 16) == hatsWant && laneOf (split->grooves[1], Lane::ride).substring (0, 16) == hatsWant
                           && laneOf (split->grooves[0], Lane::tom).containsOnly ("."),
                           "song MIDI: each groove is its main loop (hats for the verse, ride for the chorus, the fill left out)");
                    juce::String e9;
                    CHECK (! MidiDrums::splitSong (writeMidi (groove (36, 38, 42, -1), "short.mid"), e9) && e9.contains ("pattern"), "song MIDI: a short groove is pointed to pattern import");
                }
            }
        }
        // My Patterns: kept next to the settings
        {
            const auto folder = tmp.getChildFile ("Patterns");
            lib.setUserFolder (folder);
            auto p = *lib.find ("rf:rock");
            p.name = "My Beat"; p.genre = "Punk";
            juce::String err;
            const auto id = lib.addUser (p, err);
            CHECK (id.startsWith ("user:") && lib.find (id) && lib.inGenre ("Punk", 4).back().id == id && lib.inGenre ("My Patterns").size() == 1,
                   "patterns: your own show in their genre and in My Patterns");
            lib.setUserFolder (folder);   // as on the next start
            CHECK (lib.find (id) && lib.find (id)->name == "My Beat" && lib.renameUser (id, "Better Beat", "Rock") && lib.find (id)->genre == "Rock",
                   "patterns: your own are saved, renamed and re-filed");
            CHECK (lib.removeUser (id) && ! lib.find (id) && lib.inGenre ("My Patterns").empty(), "patterns: deleting one of yours");
            DrumPattern empty; empty.name = "Nothing";
            for (auto& l : empty.steps) l.assign (16, 0);
            juce::String e;
            CHECK (lib.addUser (empty, e).isEmpty() && e.isNotEmpty(), "patterns: an empty pattern isn't saved");
            lib.setUserFolder ({});
        }
        // 2.4.2: groove packs ("Get more grooves..."): the catalogue, checked downloads, installing and removing
        {
            const auto folder = tmp.getChildFile ("PackPatterns");
            lib.setUserFolder (folder);
            // a pack file: two patterns (one Rock, one Funk)
            auto fill = *lib.find ("rf:rock"); fill.id = "gmdfill:test-1"; fill.name = "Rock Fill 1"; fill.genre = "Rock";
            auto fill2 = *lib.find ("rf:rock"); fill2.id = "gmdfill:test-2"; fill2.name = "Funk Fill 1"; fill2.genre = "Funk";
            juce::Array<juce::var> pats; pats.add (fill.toVar()); pats.add (fill2.toVar());
            auto* po = new juce::DynamicObject(); po->setProperty ("version", 1); po->setProperty ("patterns", pats);
            const auto packJson = juce::JSON::toString (juce::var (po));
            juce::MemoryBlock packData (packJson.toRawUTF8(), packJson.getNumBytesAsUTF8());
            const auto sha = juce::SHA256 (packData).toHexString();

            auto entry = [&] (const char* id, const char* url, const juce::String& s, const char* licence, const char* minApp = "")
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("id", id); o->setProperty ("name", "Test Fills"); o->setProperty ("url", url); o->setProperty ("sha256", s);
                o->setProperty ("licence", licence); o->setProperty ("credit", "Somebody, CC BY 4.0"); o->setProperty ("patterns", 2);
                o->setProperty ("minApp", minApp);
                return juce::var (o);
            };
            juce::Array<juce::var> entries;
            entries.add (entry ("test-fills", "https://example.com/fills.json", sha, "CC BY 4.0"));
            entries.add (entry ("plain-http", "http://example.com/x.json", sha, "CC BY 4.0"));       // not https
            entries.add (entry ("no-licence", "https://example.com/y.json", sha, ""));                // no licence
            entries.add (entry ("no-check", "https://example.com/z.json", "abc", "CC0"));             // no checksum
            entries.add (entry ("future", "https://example.com/f.json", sha, "CC0", "9.0"));
            auto* co = new juce::DynamicObject(); co->setProperty ("packs", entries);
            const auto cat = GroovePacks::parseCatalogue (juce::var (co));
            CHECK (cat.size() == 2 && cat[0].id == "test-fills" && cat[0].patterns == 2 && cat[1].id == "future",
                   "groove packs: the catalogue lists only packs over https, with a checksum and a licence");
            CHECK (GroovePacks::supported (cat[0], "2.4.2") && ! GroovePacks::supported (cat[1], "2.4.2") && GroovePacks::supported (cat[1], "9.0.1"),
                   "groove packs: a pack can ask for a newer RiffForge");
            CHECK (GroovePacks::catalogueUrl().startsWith ("https://raw.githubusercontent.com/WebDevHero2010/RiffForge/grooves/"),
                   "groove packs: the catalogue comes from RiffForge's GitHub");

            juce::String err;
            juce::MemoryBlock tampered (packData); static_cast<char*> (tampered.getData())[10] ^= 1;
            CHECK (! GroovePacks::install (cat[0], tampered, err) && err.contains ("didn't match") && lib.installedPacks().empty(),
                   "groove packs: a download that doesn't match its checksum isn't installed");
            CHECK (GroovePacks::install (cat[0], packData, err), "groove packs: a pack installs (" + err + ")");
            const auto inst = lib.installedPacks();
            CHECK (inst.size() == 1 && inst[0].name == "Test Fills" && inst[0].count == 2 && inst[0].licence == "CC BY 4.0" && lib.inPack ("test-fills").size() == 2
                   && lib.find ("gmdfill:test-2") && lib.find ("gmdfill:test-2")->source == "pack",
                   "groove packs: its patterns are in the library, with its name, credit and licence");
            bool inGenres = false;
            for (auto& g : DrumPatterns::genres()) for (auto& p : lib.inGenre (g)) inGenres = inGenres || p.source == "pack";
            CHECK (! inGenres, "groove packs: their patterns keep to their own menu (not the genre lists)");
            lib.setUserFolder (folder);   // as on the next start
            CHECK (lib.installedPacks().size() == 1 && lib.find ("gmdfill:test-1"), "groove packs: installed packs are there after a restart");
            auto v2 = cat[0]; v2.version = 2; v2.name = "Test Fills II";
            CHECK (GroovePacks::install (v2, packData, err) && lib.installedPacks().size() == 1 && lib.installedPacks()[0].version == 2,
                   "groove packs: an update replaces the pack");
            juce::MemoryBlock notPack ("{\"hello\":1}", 11);
            auto np = cat[0]; np.sha256 = juce::SHA256 (notPack).toHexString();
            CHECK (! GroovePacks::install (np, notPack, err) && err.isNotEmpty(), "groove packs: a file that isn't patterns is refused");
            auto bad = cat[0]; bad.id = "../evil"; bad.sha256 = sha;
            CHECK (! GroovePacks::install (bad, packData, err), "groove packs: a pack id can't reach outside the packs folder");
            CHECK (lib.removePack ("test-fills") && lib.installedPacks().empty() && ! lib.find ("gmdfill:test-1"), "groove packs: removing a pack");
            lib.setUserFolder ({});
        }
        tmp.deleteRecursively();
    }


    // ---- 2.4.6: the 16 drum lanes
    {
        // where each lane plays on a kit, and what stands in when the kit hasn't got that drum
        KitLaneMap gm;
        CHECK (gm.noteFor (Lane::tom1, 0, 0) == 50 && gm.noteFor (Lane::tom5, 0, 0) == 41 && gm.noteFor (Lane::china, 0, 0) == 52
               && gm.noteFor (Lane::splash, 0, 0) == 55 && gm.noteFor (Lane::bell, 0, 0) == 53 && gm.noteFor (Lane::pedal, 0, 0) == 44 && gm.noteFor (Lane::crash2, 0, 0) == 57,
               "lanes: General MIDI notes for the new drums");
        CHECK (gm.noteFor (Lane::crash, 0, 0) == 49 && gm.noteFor (Lane::crash, 0, 1) == 57 && gm.noteFor (Lane::tom, 0.95f, 0) == gm.tomFloor,
               "lanes: the first seven play as before (crashes alternate, the old tom lane walks down the kit)");
        KitLaneMap three = gm;
        three.china = -1; three.rideBell = -1; three.hatPedal = -1;
        three.toms[0] = 48; three.toms[1] = 47; three.toms[2] = -1; three.toms[3] = 43; three.toms[4] = -1;
        CHECK (three.noteFor (Lane::tom3, 0, 0) == 43 && three.noteFor (Lane::tom5, 0, 0) == 43 && three.noteFor (Lane::china, 0, 0) == 57
               && three.noteFor (Lane::bell, 0, 0) == three.ride && three.noteFor (Lane::pedal, 0, 0) == three.hatClosed,
               "lanes: a drum the kit hasn't got plays the nearest one it has");
        CHECK (! three.hasOwn (Lane::tom3) && three.hasOwn (Lane::tom1) && ! three.hasOwn (Lane::china) && three.hasOwn (Lane::kick),
               "lanes: which drums a kit has of its own");
        const auto* croc = KitLibrary::find ("Crocell Kit");
        const auto* aasi = KitLibrary::find ("The Aasimonster");
        CHECK (croc && croc->map.china == 52 && croc->map.splash == 55 && croc->map.toms[4] == 41 && aasi && aasi->map.toms[2] == 45 && ! aasi->map.hasOwn (Lane::splash),
               "lanes: the metal kits' chinas, splashes and toms");
        for (int l = 0; l < Lane::count; ++l)
            CHECK (Lane::family (l) < Lane::legacyCount && (l >= Lane::legacyCount || Lane::family (l) == l), "lanes: every lane has a family among the first seven");

        // saved with the song: the new lanes only when they have hits; songs from before open with them empty
        Project p;
        p.riffs.push_back (p.makeRiff ("Fill"));
        auto& d = p.riffs[0].drums;
        d.pattern[(size_t) Lane::tom3][4] = Step::accent;
        d.pattern[(size_t) Lane::china][0] = Step::hit;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-lanes-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err;
        p.drumNotes.toms[2] = -1; p.drumNotes.china = 77;
        CHECK (saveProjectFile (p, tmp, err), "lanes: song saved");
        Project back;
        CHECK (loadProjectFile (back, tmp, err) && back.riffs[0].drums.pattern[(size_t) Lane::tom3][4] == Step::accent && back.riffs[0].drums.pattern[(size_t) Lane::china][0] == Step::hit
               && back.riffs[0].drums.pattern[(size_t) Lane::splash].size() == back.riffs[0].drums.pattern[(size_t) Lane::kick].size()
               && back.drumNotes.toms[2] == -1 && back.drumNotes.china == 77,
               "lanes: new lanes and the plugin's notes for them come back after saving");
        {
            juce::String json;
            juce::ZipFile zip (tmp);
            for (int i = 0; i < zip.getNumEntries(); ++i)
                if (zip.getEntry (i)->filename.endsWith ("project.json"))
                    if (std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i)); in) json = in->readEntireStreamAsString();
            if (json.isEmpty()) json = tmp.loadFileAsString();
            CHECK (json.contains ("\"tom3\"") && json.contains ("\"china\"") && ! json.contains ("\"splash\":[") && json.contains ("\"kick\""),
                   "lanes: only used new lanes are written (older RiffForge reads the first seven as before)");
        }
        tmp.deleteFile();
        {   // 2.4.6 OLDER VERSIONS: a part with new lanes or a triplet/32nd grid also gets a simplified copy for 2.4.5 ("pattern")
            const auto v = drumsVarForTesting (d);
            const auto* kick = v["pattern"]["kick"].getArray();
            const auto* tom = v["pattern"]["tom"].getArray();
            const auto* crash = v["pattern"]["crash"].getArray();
            CHECK (v.hasProperty ("lanes") && ! v["pattern"].hasProperty ("tom3") && ! v["pattern"].hasProperty ("china") && v["lanes"].hasProperty ("tom3")
                       && kick && tom && crash && (int) (*tom)[4] == Step::accent && (int) (*crash)[0] == Step::hit,
                   "older versions: new lanes saved as they are, and folded into the first seven for 2.4.5 (tom 3 on Tom, china on Crash)");
            DrumPart plain = defaultDrums (4);
            const auto pv = drumsVarForTesting (plain);
            CHECK (! pv.hasProperty ("lanes") && ! needsLegacyCopy (plain), "older versions: a part 2.4.5 can read is saved once, as before");
            DrumPart trip = defaultDrums (4);
            setGridRes (trip, 3);
            for (auto& l : trip.pattern) std::fill (l.begin(), l.end(), (uint8_t) 0);
            trip.pattern[(size_t) Lane::snare][0] = Step::ghost;  // beat 1
            trip.pattern[(size_t) Lane::snare][2] = Step::hit;    // last triplet of beat 1 (2/3 of a beat: nearest 16th is the 3rd)
            trip.pattern[(size_t) Lane::kick][3] = Step::accent;  // beat 2
            trip.pattern[(size_t) Lane::kick][(size_t) trip.pattern[0].size() - 1] = Step::hit;   // the last triplet: nearest 16th past the bar folds onto the last one
            const auto lp = legacyPattern (trip);
            const auto tv = drumsVarForTesting (trip);
            const auto* tk = tv["pattern"]["kick"].getArray();
            CHECK (needsLegacyCopy (trip) && lp[(size_t) Lane::snare].size() == trip.pattern[0].size() / 3 * 4 && lp[(size_t) Lane::snare][0] == Step::ghost
                       && lp[(size_t) Lane::snare][3] == Step::hit && lp[(size_t) Lane::kick][4] == Step::accent && lp[(size_t) Lane::kick].back() == Step::hit
                       && tk && tk->size() == (int) lp[(size_t) Lane::kick].size() && (int) (*tk)[4] == Step::accent,
                   "older versions: a triplet part's copy is on 16ths, each hit on the nearest one");
            // and 2.4.6 opens the full part, not the copy
            Project q; q.riffs.push_back (q.makeRiff ("Trip"));
            q.riffs[0].drums = trip;
            auto f2 = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-legacy-test.riffforge");
            Project qb;
            const bool ok = saveProjectFile (q, f2, err) && loadProjectFile (qb, f2, err);
            f2.deleteFile();
            CHECK (ok && qb.riffs[0].drums.res == 3 && qb.riffs[0].drums.pattern == trip.pattern, "older versions: 2.4.6 opens the full part, not the copy " + err);
        }

        // patterns keep them too; a drum map puts General MIDI toms and cymbals on their own lanes
        auto pat = DrumPattern::fromPart (d, 4);
        pat.id = "user:lanes";
        auto pv = DrumPattern::fromVar (pat.toVar());
        CHECK (pv && pv->steps[(size_t) Lane::tom3][4] == Step::accent && pv->steps[(size_t) Lane::china][0] == Step::hit, "lanes: patterns keep the new lanes");
        const auto& gmMap = DrumMaps::generalMidi();
        CHECK (gmMap.laneFor (50) == Lane::tom1 && gmMap.laneFor (41) == Lane::tom5 && gmMap.laneFor (44) == Lane::pedal && gmMap.laneFor (52) == Lane::china
               && gmMap.laneFor (53) == Lane::bell && gmMap.laneFor (57) == Lane::crash2 && gmMap.laneFor (42) == Lane::chh,
               "lanes: General MIDI notes read onto the 16 lanes");
        CHECK (Hydrogen::laneForName ("Tom Hi") == Lane::tom1 && Hydrogen::laneForName ("Floor Tom") == Lane::tom4 && Hydrogen::laneForName ("China") == Lane::china
               && Hydrogen::laneForName ("Hi-Hat Pedal") == Lane::pedal && Hydrogen::laneForName ("Crash 2") == Lane::crash2,
               "lanes: Hydrogen instruments by name");

        // they play: the classic kit has a sound for every lane, and the hits come out of the riff
        DrumSynth syn; syn.prepare (48000);
        bool allSound = true;
        for (int l = 0; l < Lane::count; ++l)
        {
            syn.reset();
            std::vector<float> L (24000, 0.0f), R (24000, 0.0f);
            syn.trigger (l, 1.0f);
            syn.render (L.data(), R.data(), 24000, 1.0f, 0.0f);
            float pk = 0; for (auto v : L) pk = juce::jmax (pk, std::abs (v));
            allSound &= pk > 0.01f;
        }
        CHECK (allSound, "lanes: the classic kit plays every lane");
        CHECK (riffStep (d, 1, Lane::tom3, 4, 0, false).value == Step::accent && riffStep (d, 1, Lane::china, 0, 0, false).value == Step::hit,
               "lanes: the new lanes' hits are played");
        // a MIDI file of the song sends the toms on their own notes
        {
            auto mf = SongMidi::drums (back, { back.riffs[0].id });
            bool tom45 = false, china52 = false;
            for (int t = 0; t < mf.getNumTracks(); ++t)
                for (auto* e : *mf.getTrack (t))
                    if (e->message.isNoteOn()) { tom45 |= e->message.getNoteNumber() == 45; china52 |= e->message.getNoteNumber() == 52; }
            CHECK (tom45 && china52, "lanes: MIDI export plays the low tom on 45 and the china on 52");
        }
    }

    // ---- 2.4.6: GRID (triplets, 32nds) and a hit's own loudness
    {
        DrumPart d = defaultDrums (4);
        for (auto& p : d.pattern) std::fill (p.begin(), p.end(), (uint8_t) 0);
        d.pattern[(size_t) Lane::kick][0] = Step::hit; d.pattern[(size_t) Lane::kick][8] = Step::accent; d.pattern[(size_t) Lane::snare][6] = Step::hit;
        DrumPart t = d;
        setGridRes (t, 3);
        CHECK (t.res == 3 && t.length() == 12 && t.pattern[(size_t) Lane::kick][0] == Step::hit && t.pattern[(size_t) Lane::kick][6] == Step::accent
               && t.pattern[(size_t) Lane::snare][5] == Step::hit,
               "grid: to triplets, each hit moves to the nearest triplet step (" + PatternText::encode (t.pattern[(size_t) Lane::kick]) + ")");
        DrumPart f = d;
        setGridRes (f, 8);
        CHECK (f.length() == 32 && f.pattern[(size_t) Lane::kick][16] == Step::accent && f.pattern[(size_t) Lane::snare][12] == Step::hit, "grid: to 32nds, every hit keeps its place");
        setGridRes (f, 4);
        CHECK (f == d, "grid: and back to 16ths, as it was");
        // where the steps fall: in a MIDI file of the riff, a triplet's second step is a third of a beat in
        Project p;
        p.riffs.push_back (p.makeRiff ("Shuffle"));
        auto& r = p.riffs[0];
        r.bars = 1;
        r.drums = t; r.drums.crashOnStart = false; r.drums.bars = 1;
        r.drums.pattern[(size_t) Lane::chh][1] = Step::hit;
        auto mf = SongMidi::drums (p, { r.id });
        std::set<int> hatTicks;
        for (int tr = 0; tr < mf.getNumTracks(); ++tr)
            for (auto* e : *mf.getTrack (tr))
                if (e->message.isNoteOn() && e->message.getNoteNumber() == 42) hatTicks.insert ((int) std::lround (e->message.getTimeStamp()));
        CHECK (hatTicks.count (SongMidi::ticksPerQuarter / 3) == 1, "grid: a triplet step plays a third of a beat in");
        // a hit's own loudness, dragged in the grid, is what plays; saved with the song and in patterns
        DrumPart v = d;
        v.vel[(size_t) Lane::kick].assign ((size_t) v.length(), 0);
        v.vel[(size_t) Lane::kick][0] = 40;
        const auto quiet = riffStep (v, 1, Lane::kick, 0, 0, false), plain = riffStep (d, 1, Lane::kick, 0, 0, false);
        CHECK (quiet.value == Step::hit && std::abs (quiet.velocity - 40.0f / 127.0f) < 0.02f && plain.velocity > quiet.velocity + 0.2f,
               "grid: a hit plays at its own loudness (" + juce::String (quiet.velocity, 2) + " against " + juce::String (plain.velocity, 2) + ")");
        r.drums = v; r.drums.res = 4;
        setGridRes (r.drums, 8);
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-grid-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err;
        CHECK (saveProjectFile (p, tmp, err), "grid: song saved");
        Project back;
        CHECK (loadProjectFile (back, tmp, err) && back.riffs[0].drums.res == 8 && back.riffs[0].drums.length() == 32 && back.riffs[0].drums.velAt (Lane::kick, 0) == 40
               && back.riffs[0].drums.pattern[(size_t) Lane::kick][16] == Step::accent,
               "grid: 32nds and loudnesses come back after saving");
        tmp.deleteFile();
        auto pat = DrumPattern::fromPart (back.riffs[0].drums, 4);
        pat.id = "user:grid"; pat.name = "Grid";
        auto pv = DrumPattern::fromVar (pat.toVar());
        DrumPart applied = defaultDrums (4);
        if (pv) pv->applyTo (applied, 4);
        CHECK (pv && pv->res == 8 && applied.res == 8 && applied.length() == 32 && applied.velAt (Lane::kick, 0) == 40, "grid: patterns keep their grid and loudnesses");
        // swing on 32nds follows the 16ths it sits in; triplets aren't swung again
        DrumPart sw = d; setGridRes (sw, 8); sw.swing = 1.0f; sw.unit = 16;
        DrumPart tr3 = t; tr3.swing = 1.0f;
        CHECK (drumSwing (sw, 2, 100.0) > 30.0 && drumSwing (sw, 4, 100.0) == 0.0 && drumSwing (tr3, 1, 100.0) == 0.0, "grid: swing on 32nds, none added to triplets");
    }

    // ---- 2.4.6: hi-hat openness, cymbal chokes, the count-in on sticks
    {
        // energy of the classic kit from `from` to `to` seconds after a hit, with `then` done at `at` seconds
        auto energy = [] (int lane, int art, double from, double to, std::function<void (DrumSynth&)> then = {}, double at = 0)
        {
            DrumSynth syn; syn.prepare (48000);
            syn.trigger (lane, 0.8f, 0.0f, art);
            std::vector<float> L (48000, 0.0f), R (48000, 0.0f);
            const int split = (int) (at * 48000);
            if (split > 0) syn.render (L.data(), R.data(), split, 1.0f, 1.0f);
            if (then) then (syn);
            syn.render (L.data() + split, R.data() + split, 48000 - split, 1.0f, 1.0f);
            double e = 0;
            for (int i = (int) (from * 48000); i < (int) (to * 48000); ++i) e += (double) L[(size_t) i] * L[(size_t) i];
            return e;
        };
        const double open = energy (Lane::ohh, Art::normal, 0.12, 0.3), half = energy (Lane::ohh, Art::half, 0.12, 0.3), crack = energy (Lane::ohh, Art::crack, 0.12, 0.3);
        CHECK (open > half * 4 && half > crack * 4 && energy (Lane::ohh, Art::crack, 0.0, 0.02) > 0.01, "hats: half open rings shorter than open, a crack shorter still");
        const double ring = energy (Lane::crash, Art::normal, 0.3, 0.6);
        const double grabbed = energy (Lane::crash, Art::normal, 0.3, 0.6, [] (DrumSynth& s) { s.choke (Lane::crash); }, 0.1);
        CHECK (ring > 0.1 && grabbed < ring * 0.001, "hats: a choked cymbal stops");
        const double closedOver = energy (Lane::ohh, Art::normal, 0.2, 0.4, [] (DrumSynth& s) { s.trigger (Lane::chh, 0.01f); }, 0.1);
        CHECK (closedOver < open * 0.05, "hats: a closed hat stops the open one ringing");
        const double together = energy (Lane::ohh, Art::normal, 0.12, 0.3, [] (DrumSynth& s) { s.trigger (Lane::chh, 0.01f); }, 0.0);
        CHECK (together > open * 0.5, "hats: but not an open hat struck at the same moment");
        {   // the sticks go where the click goes, not into the drums
            DrumSynth syn; syn.prepare (48000);
            std::vector<float> L (4800, 0.0f), R (4800, 0.0f), cL (4800, 0.0f), cR (4800, 0.0f);
            syn.sticks (true);
            syn.render (L.data(), R.data(), 4800, 1.0f, 1.0f, cL.data(), cR.data());
            float drums = 0, clicks = 0;
            for (int i = 0; i < 4800; ++i) { drums = juce::jmax (drums, std::abs (L[(size_t) i])); clicks = juce::jmax (clicks, std::abs (cL[(size_t) i])); }
            CHECK (drums == 0.0f && clicks > 0.05f, "hats: the count-in on sticks plays where the click does (" + juce::String (clicks, 3) + ")");
        }
        // the part: played as written, kept through the grid, saved, in patterns, in MIDI
        DrumPart d = defaultDrums (4);
        d.crashOnStart = false;
        d.pattern[(size_t) Lane::ohh][6] = Step::hit;
        d.pattern[(size_t) Lane::crash][0] = Step::accent;
        d.art[(size_t) Lane::ohh].assign ((size_t) d.length(), 0); d.art[(size_t) Lane::ohh][6] = Art::half;
        d.art[(size_t) Lane::crash].assign ((size_t) d.length(), 0); d.art[(size_t) Lane::crash][0] = Art::choke;
        CHECK (riffStep (d, 1, Lane::ohh, 6, 0, false).art == Art::half && riffStep (d, 1, Lane::crash, 0, 0, false).art == Art::choke
               && riffStep (d, 1, Lane::kick, 0, 0, false).art == 0, "hats: the drummer plays a hit as it's marked");
        DrumPart g = d; setGridRes (g, 8);
        CHECK (g.artAt (Lane::ohh, 12) == Art::half && g.artAt (Lane::crash, 0) == Art::choke, "hats: marks move with their hits on a finer grid");
        Project p;
        p.riffs.push_back (p.makeRiff ("Grab"));
        p.riffs[0].bars = 1; p.riffs[0].drums = d;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-art-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err;
        Project back;
        CHECK (saveProjectFile (p, tmp, err) && loadProjectFile (back, tmp, err) && back.riffs[0].drums.artAt (Lane::ohh, 6) == Art::half
               && back.riffs[0].drums.artAt (Lane::crash, 0) == Art::choke && back.riffs[0].drums.art[(size_t) Lane::kick].empty(), "hats: marks come back after saving");
        tmp.deleteFile();
        auto pat = DrumPattern::fromPart (d, 4);
        pat.id = "user:art"; pat.name = "Art";
        auto pv = DrumPattern::fromVar (pat.toVar());
        DrumPart applied = defaultDrums (4);
        if (pv) pv->applyTo (applied, 4);
        CHECK (applied.artAt (Lane::ohh, 6) == Art::half && applied.artAt (Lane::crash, 0) == Art::choke, "hats: patterns keep the marks");
        auto mf = SongMidi::drums (p, { p.riffs[0].id });
        int grabAt = -1;
        for (int tr = 0; tr < mf.getNumTracks(); ++tr)
            for (auto* e : *mf.getTrack (tr))
                if (e->message.isAftertouch() && e->message.getNoteNumber() == 49) grabAt = (int) std::lround (e->message.getTimeStamp());
        CHECK (grabAt == SongMidi::ticksPerQuarter / 4, "hats: a choke goes out to MIDI as aftertouch on the next step (at " + juce::String (grabAt) + ")");
    }

    // ---- 2.4.6: the sidestick
    {
        // the first 0.3 s of a snare hit: its loudness and how much of it is left after 0.1 s
        auto hit = [] (const juce::String& kitId, int art, float vel)
        {
            DrumSynth syn; syn.prepare (48000);
            syn.setKit (Kits::get (kitId));
            syn.trigger (Lane::snare, vel, 0.0f, art);
            std::vector<float> L (14400, 0.0f), R (14400, 0.0f);
            syn.render (L.data(), R.data(), 14400, 1.0f, 1.0f);
            return L;
        };
        auto energyOf = [] (const std::vector<float>& x, size_t from) { double e = 0; for (size_t i = from; i < x.size(); ++i) e += (double) x[i] * x[i]; return e; };
        for (auto* kitId : { "Classic", "Black Pearl", "Red Zeppelin" })
        {
            const auto snare = hit (kitId, Art::normal, 0.8f), stick = hit (kitId, Art::stick, 0.8f);
            CHECK (energyOf (stick, 0) > 1.0e-3 && energyOf (stick, 4800) < energyOf (snare, 4800) * 0.5,
                   juce::String ("sidestick: ") + kitId + " plays one, shorter than its snare (" + juce::String (energyOf (stick, 0), 3) + ", tail "
                   + juce::String (energyOf (stick, 4800), 5) + " against " + juce::String (energyOf (snare, 4800), 5) + ")");
        }
        for (auto* kitId : { "Black Pearl", "Red Zeppelin" })
        {
            auto* k = Kits::get (kitId);
            bool all = k != nullptr && k->hasKey (37);
            for (int v : { 10, 40, 60, 90, 120 }) { auto* r = all ? k->find (37, v) : nullptr; all = all && r != nullptr && r->sample != nullptr && ! r->sample->data.empty(); }
            CHECK (all, juce::String ("sidestick: ") + kitId + " has its samples, all five loudnesses");
        }
        // the part: however hard it's played, saved, to MIDI and back
        DrumPart d = defaultDrums (4);
        const size_t len = (size_t) d.length();
        d.pattern[(size_t) Lane::snare].assign (len, 0);
        d.pattern[(size_t) Lane::snare][4] = Step::hit; d.pattern[(size_t) Lane::snare][12] = Step::hit;
        d.art[(size_t) Lane::snare].assign (len, 0); d.art[(size_t) Lane::snare][4] = Art::stick;
        bool always = true;
        for (float in : { 0.0f, 0.2f, 0.5f, 0.8f, 1.0f })
        {
            d.intensity = in;
            const auto s4 = riffStep (d, 1, Lane::snare, 4, 0, false), s12 = riffStep (d, 1, Lane::snare, 12, 0, false);
            always = always && (s4.value == 0 || s4.art == Art::stick) && s12.art == 0;
        }
        d.intensity = 0.5f;
        CHECK (always && riffStep (d, 1, Lane::snare, 4, 0, false).art == Art::stick, "sidestick: stays one at every INTENSITY");
        Project p;
        p.riffs.push_back (p.makeRiff ("Stick"));
        p.riffs[0].bars = 1; p.riffs[0].drums = d;
        p.drumNotes.sidestick = 33;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-stick-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err;
        Project back;
        CHECK (saveProjectFile (p, tmp, err) && loadProjectFile (back, tmp, err) && back.riffs[0].drums.artAt (Lane::snare, 4) == Art::stick
               && back.riffs[0].drums.artAt (Lane::snare, 12) == 0 && back.drumNotes.sidestick == 33, "sidestick: comes back after saving, with the plugin's note for it");
        tmp.deleteFile();
        auto count = [] (const juce::MidiFile& mf, int note)
        {
            int c = 0;
            for (int tr = 0; tr < mf.getNumTracks(); ++tr) for (auto* e : *mf.getTrack (tr)) c += e->message.isNoteOn() && e->message.getNoteNumber() == note;
            return c;
        };
        const auto gm = SongMidi::drums (p, { p.riffs[0].id });
        const auto plug = SongMidi::drums (p, { p.riffs[0].id }, SongMidi::Mapping::drumPlugin);
        CHECK (count (gm, 37) == 1 && count (gm, 38) == 1 && count (plug, 33) == 1, "sidestick: goes out to MIDI on 37, or the plugin's note");
        auto pat = DrumPattern::fromPart (d, 4);
        pat.id = "user:stick"; pat.name = "Stick";
        auto out = MidiDrums::toMidi (pat, 4);
        CHECK (count (out, 37) == 4 && count (out, 38) == 4, "sidestick: in a pattern's MIDI too");
        juce::String note;
        auto in = MidiDrums::importMidi (out, "Stick", err, note, "gm");
        DrumPart played = defaultDrums (4);
        if (in) in->applyTo (played, 4);
        CHECK (in && played.artAt (Lane::snare, 4) == Art::stick && played.artAt (Lane::snare, 12) == 0, "sidestick: and it comes back from that MIDI");
        // drum maps
        const auto tm = DrumMaps::fromJson ("{\"name\":\"Mine\",\"notes\":{\"36\":\"kick\",\"38\":\"snare\",\"40\":\"side stick\"}}", "user:mine", err);
        const auto again = tm ? DrumMaps::fromJson (DrumMaps::toJson (*tm), "user:mine", err) : tm;
        CHECK (again && again->laneFor (40) == Lane::snare && again->isSidestick (40) && ! again->isSidestick (38), "sidestick: a drum map of your own can name one");
        // kits: a real sidestick on 37, one that isn't there, and a rimshot on 37 (a softer snare plays instead)
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-stickkit-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        dir.createDirectory();
        for (auto* name : { "snare.wav", "Side Stick 1.wav" })
        {
            juce::AudioBuffer<float> b (1, 4800);
            for (int i = 0; i < 4800; ++i) b.setSample (0, i, 0.5f * std::sin ((float) i * 0.05f));
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (dir.getChildFile (name).createOutputStream().release());
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000, 1, 16, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, 4800); }
        }
        auto noteOf = [&] (const char* sample)
        {
            dir.getChildFile ("kit.sfz").replaceWithText (juce::String ("<region> key=38 sample=snare.wav\n<group> key=37\n<region> sample=") + sample + " lovel=1\n");
            SfzKitPlayer kit;
            kit.load (dir.getChildFile ("kit.sfz"), KitLaneMap(), err);
            return kit.laneMap().noteFor (Lane::snare, 0, 0, Art::stick);
        };
        const int real = noteOf ("Side Stick 1.wav"), gone = noteOf ("Side Stick 2.wav"), rim = noteOf ("snare.wav");
        CHECK (real == 37 && gone == 38 && rim == 38, "sidestick: a downloaded kit plays its own if it has one (" + juce::String (real) + " " + juce::String (gone) + " " + juce::String (rim) + ")");
        dir.deleteRecursively();
    }

    // ---- 2.4.6: the rimshot
    {
        auto hit = [] (const juce::String& kitId, int art, float vel)
        {
            DrumSynth syn; syn.prepare (48000);
            syn.setKit (Kits::get (kitId));
            syn.trigger (Lane::snare, vel, 0.0f, art);
            std::vector<float> L (14400, 0.0f), R (14400, 0.0f);
            syn.render (L.data(), R.data(), 14400, 1.0f, 1.0f);
            return L;
        };
        // energy above about 900 Hz (a one-pole high-pass, twice) in the first 60 ms, and all of it
        auto crackOf = [] (const std::vector<float>& x)
        {
            double e = 0; float l1 = 0, l2 = 0;
            for (size_t i = 0; i < 2880; ++i) { l1 += 0.111f * (x[i] - l1); const float h = x[i] - l1; l2 += 0.111f * (h - l2); e += (double) (h - l2) * (h - l2); }
            return e;
        };
        auto energyOf = [] (const std::vector<float>& x, size_t from) { double e = 0; for (size_t i = from; i < x.size(); ++i) e += (double) x[i] * x[i]; return e; };
        auto peakOf = [] (const std::vector<float>& x) { float p = 0; for (float v : x) p = juce::jmax (p, std::abs (v)); return p; };
        for (auto* kitId : { "Classic", "Black Pearl", "Red Zeppelin" })
        {
            const auto snare = hit (kitId, Art::normal, 0.7f), rim = hit (kitId, Art::rim, 0.7f), stick = hit (kitId, Art::stick, 0.7f);
            CHECK (crackOf (rim) > crackOf (snare) * 1.3 && energyOf (rim, 4800) > energyOf (stick, 4800) * 2.0 && peakOf (rim) < peakOf (snare) * 2.1f,
                   juce::String ("rimshot: ") + kitId + " cracks more than its snare and rings on as a sidestick doesn't (crack " + juce::String (crackOf (rim) / crackOf (snare), 2)
                   + " times, tail " + juce::String (energyOf (rim, 4800), 4) + " against " + juce::String (energyOf (stick, 4800), 4) + ", peak " + juce::String (peakOf (rim), 2) + " against " + juce::String (peakOf (snare), 2) + ")");
        }
        DrumPart d = defaultDrums (4);
        const size_t len = (size_t) d.length();
        auto& sn = d.pattern[(size_t) Lane::snare];
        auto& sa = d.art[(size_t) Lane::snare];
        sn.assign (len, 0); sa.assign (len, 0);
        sn[0] = sn[4] = sn[12] = Step::hit;
        sa[0] = Art::stick; sa[4] = Art::rim;
        bool always = true;
        for (float in : { 0.0f, 0.2f, 0.5f, 0.8f, 1.0f })
        {
            d.intensity = in;
            const auto s4 = riffStep (d, 1, Lane::snare, 4, 0, false);
            always = always && (s4.value == 0 || s4.art == Art::rim);
        }
        d.intensity = 0.5f;
        CHECK (always && riffStep (d, 1, Lane::snare, 4, 0, false).art == Art::rim, "rimshot: stays one at every INTENSITY");
        Project p;
        p.riffs.push_back (p.makeRiff ("Rim"));
        p.riffs[0].bars = 1; p.riffs[0].drums = d;
        p.drumNotes.rimshot = 34;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-rim-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err, note;
        Project back;
        CHECK (saveProjectFile (p, tmp, err) && loadProjectFile (back, tmp, err) && back.riffs[0].drums.artAt (Lane::snare, 4) == Art::rim
               && back.riffs[0].drums.artAt (Lane::snare, 0) == Art::stick && back.drumNotes.rimshot == 34, "rimshot: comes back after saving, with the plugin's note for it");
        tmp.deleteFile();
        auto count = [] (const juce::MidiFile& mf, int n)
        {
            int c = 0;
            for (int tr = 0; tr < mf.getNumTracks(); ++tr) for (auto* e : *mf.getTrack (tr)) c += e->message.isNoteOn() && e->message.getNoteNumber() == n;
            return c;
        };
        const auto gm = SongMidi::drums (p, { p.riffs[0].id });
        const auto plug = SongMidi::drums (p, { p.riffs[0].id }, SongMidi::Mapping::drumPlugin);
        p.drumNotes.rimshot = -1;
        const auto none = SongMidi::drums (p, { p.riffs[0].id }, SongMidi::Mapping::drumPlugin);
        CHECK (count (gm, 40) == 1 && count (gm, 37) == 1 && count (gm, 38) == 1 && count (plug, 34) == 1 && count (none, 38) == 2, "rimshot: goes out to MIDI on 40, or the plugin's note, or its snare");
        auto pat = DrumPattern::fromPart (d, 4);
        pat.id = "user:rim"; pat.name = "Rim";
        const auto out = MidiDrums::toMidi (pat, 4);
        const auto in = MidiDrums::importMidi (out, "Rim", err, note, "gm");
        DrumPart played = defaultDrums (4);
        if (in) in->applyTo (played, 4);
        CHECK (count (out, 40) == 4 && in && played.artAt (Lane::snare, 0) == Art::stick && played.artAt (Lane::snare, 4) == Art::rim && played.artAt (Lane::snare, 12) == 0,
               "rimshot: a pattern's MIDI has it on 40, and it comes back from that");
        // a file whose only snare is 40 (General MIDI's electric snare): plain snares
        auto only40 = pat;
        only40.art[(size_t) Lane::snare].assign (len, (uint8_t) Art::rim);
        const auto in40 = MidiDrums::importMidi (MidiDrums::toMidi (only40, 4), "Forty", err, note, "gm");
        DrumPart plain = defaultDrums (4);
        if (in40) in40->applyTo (plain, 4);
        CHECK (in40 && plain.pattern[(size_t) Lane::snare][4] != 0 && plain.artAt (Lane::snare, 4) == 0, "rimshot: a MIDI file that only uses 40 plays the snare");
        const auto tm = DrumMaps::fromJson ("{\"name\":\"Mine\",\"notes\":{\"36\":\"kick\",\"38\":\"snare\",\"41\":\"rim shot\"}}", "user:mine", err);
        const auto again = tm ? DrumMaps::fromJson (DrumMaps::toJson (*tm), "user:mine", err) : tm;
        CHECK (again && again->laneFor (41) == Lane::snare && again->isRimshot (41) && ! again->isRimshot (38) && ! again->isSidestick (41), "rimshot: a drum map of your own can name one");
        CHECK (GuitarPro::gp6DrumNote (1, 1) == 40, "rimshot: Guitar Pro's rim shot is one");
        // downloaded kits: a rimshot of their own on 40, or another snare there (then RiffForge adds the crack)
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-rimkit-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        dir.createDirectory();
        for (auto* name : { "snare.wav", "Snare Rim-Shot 1.wav", "1-Snare_rim-top.wav" })
        {
            juce::AudioBuffer<float> b (1, 4800);
            for (int i = 0; i < 4800; ++i) b.setSample (0, i, 0.5f * std::sin ((float) i * 0.02f));
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (dir.getChildFile (name).createOutputStream().release());
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000, 1, 16, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, 4800); }
        }
        auto tryKit = [&] (const char* on40, const char* on37, int& rimNote, int& stickNote, double& crack)
        {
            dir.getChildFile ("kit.sfz").replaceWithText (juce::String ("<region> key=38 sample=snare.wav\n<region> key=40 sample=") + on40 + " lovel=1\n<region> key=37 sample=" + on37 + " lovel=1\n");
            // (two includes on a line and a setting after them, as the DRS Kit has)
            dir.getChildFile ("empty.txt").replaceWithText ("// nothing\n");
            dir.getChildFile ("kit.sfz").copyFileTo (dir.getChildFile ("regions.txt"));
            dir.getChildFile ("kit.sfz").replaceWithText ("#include \"empty.txt\" #include \"regions.txt\"volume=0\n");
            SfzKitPlayer player;
            player.load (dir.getChildFile ("kit.sfz"), KitLaneMap(), err);
            rimNote = player.laneMap().noteFor (Lane::snare, 0, 0, Art::rim);
            stickNote = player.laneMap().noteFor (Lane::snare, 0, 0, Art::stick);
            player.prepare (48000, 512); player.setOffline (true);
            DrumSynth syn; syn.prepare (48000); syn.setSfzKit (&player);
            syn.trigger (Lane::snare, 0.7f, 0.0f, Art::rim);
            std::vector<float> L (4800, 0.0f), R (4800, 0.0f);
            for (int at = 0; at + 480 <= 4800; at += 480) syn.render (L.data() + at, R.data() + at, 480, 1.0f, 1.0f);
            crack = crackOf (L);
        };
        int ownRim = 0, ownStick = 0, madeRim = 0, madeStick = 0; double ownCrack = 0, madeCrack = 0;
        tryKit ("Snare Rim-Shot 1.wav", "Snare Rim-Shot 1.wav", ownRim, ownStick, ownCrack);
        tryKit ("snare.wav", "1-Snare_rim-top.wav", madeRim, madeStick, madeCrack);
        CHECK (ownRim == 40 && ownStick == 38 && madeRim == 38 && madeStick == 37, "rimshot: a downloaded kit plays its own if it has one, and a rimshot isn't a sidestick ("
               + juce::String (ownRim) + " " + juce::String (ownStick) + " " + juce::String (madeRim) + " " + juce::String (madeStick) + ")");
        CHECK (madeCrack > ownCrack * 2.0 + 1.0e-3, "rimshot: a kit without one gets the crack of the rim added (" + juce::String (madeCrack, 4) + " against " + juce::String (ownCrack, 4) + ")");
        dir.deleteRecursively();
    }

    // ---- 2.4.6: KIT MIXER and HUMANIZE
    {
        auto peak = [] (int lane, std::array<float, Lane::mixCount> mix)
        {
            DrumSynth syn; syn.prepare (48000);
            syn.setMix (mix);
            syn.trigger (lane, 0.8f);
            std::vector<float> L (9600, 0.0f), R (9600, 0.0f);
            syn.render (L.data(), R.data(), 9600, 1.0f, 1.0f);
            float p = 0; for (auto s : L) p = juce::jmax (p, std::abs (s));
            return p;
        };
        const float kick = peak (Lane::kick, { 1, 1, 1, 1, 1 });
        CHECK (peak (Lane::kick, { 0, 1, 1, 1, 1 }) == 0.0f && std::abs (peak (Lane::kick, { 2, 1, 1, 1, 1 }) - 2 * kick) < kick * 0.01f
               && std::abs (peak (Lane::snare, { 0, 1, 1, 1, 1 }) - peak (Lane::snare, { 1, 1, 1, 1, 1 })) < 1.0e-6f
               && peak (Lane::tom2, { 1, 1, 1, 0, 1 }) == 0.0f && peak (Lane::china, { 1, 1, 1, 1, 0 }) == 0.0f && peak (Lane::pedal, { 1, 1, 0, 1, 1 }) == 0.0f,
               "kit mixer: each fader moves its own drums only (the classic kit)");
        // a downloaded kit: each drum on its own output, through #define, #include and group keys
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-kitmix-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        dir.createDirectory();
        {
            juce::AudioBuffer<float> b (1, 4800);
            for (int i = 0; i < 4800; ++i) b.setSample (0, i, 0.5f * std::sin ((float) i * 0.05f) * (1.0f - (float) i / 4800.0f));
            juce::WavAudioFormat wav;
            auto f = dir.getChildFile ("hit.wav");
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000, 1, 16, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, 4800); }
        }
        dir.getChildFile ("snare.sfz").replaceWithText ("<group> key=$SNARE // the snare\n<region> sample=hit.wav\n");
        dir.getChildFile ("kit.sfz").replaceWithText ("/* a test kit */\n#define $KICK 36\n#define $SNARE d2\n<control> default_path=./\n<global> amp_veltrack=0\n"
                                                      "<group> key=$KICK\n<region> sample=hit.wav\n#include \"snare.sfz\"\n<region> key=70 sample=hit.wav\n");
        KitLaneMap m;
        int tagged = 0;
        const auto text = SfzKitPlayer::tagOutputs (dir.getChildFile ("kit.sfz"), m, tagged);
        CHECK (tagged == 2 && juce::String (text).contains ("output=1") && juce::String (text).contains ("output=2") && juce::String (text).contains ("output=0"),
               "kit mixer: a downloaded kit's drums get an output each (" + juce::String (tagged) + " tagged)");
        SfzKitPlayer kit;
        juce::String err;
        CHECK (kit.load (dir.getChildFile ("kit.sfz"), m, err) && kit.mixable() && kit.numRegions() == 3, "kit mixer: the test kit loads with its drums apart");
        kit.setOffline (true);
        auto level = [&] (int lane, std::array<float, 5> mix)
        {
            kit.setMix (mix); kit.silence();
            std::vector<float> L (4800, 0.0f), R (4800, 0.0f);
            kit.trigger (lane, 100, 0.0f, 0);
            kit.render (L.data(), R.data(), 4800, 1.0f);
            double e = 0; for (auto s : L) e += (double) s * s;
            return e;
        };
        const double k1 = level (Lane::kick, { 1, 1, 1, 1, 1 }), k0 = level (Lane::kick, { 0, 1, 1, 1, 1 }), s1 = level (Lane::snare, { 0, 1, 1, 1, 1 });
        CHECK (k1 > 1.0 && k0 < k1 * 1.0e-6 && s1 > 1.0, "kit mixer: on a downloaded kit, the kick fader turns down the kick and not the snare");
        dir.deleteRecursively();
        // saved with the song; undo sees it
        Project p;
        p.riffs.push_back (p.makeRiff ("Mix"));
        p.kitMix = { 3.0f, 0.0f, -6.0f, 0.0f, -1.5f };
        p.riffs[0].drums.humanize = 0.7f;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-mix-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        Project back;
        CHECK (saveProjectFile (p, tmp, err) && loadProjectFile (back, tmp, err) && back.kitMix == p.kitMix && std::abs (back.riffs[0].drums.humanize - 0.7f) < 1.0e-4f,
               "kit mixer: the faders and HUMANIZE come back after saving");
        tmp.deleteFile();
        auto snap = buildSnapshot (p, 48000, {}, -1, nullptr, nullptr, false, nullptr, nullptr, 512);
        CHECK (snap && std::abs (snap->kitGain[0] - juce::Decibels::decibelsToGain (3.0f)) < 1.0e-4f && snap->kitGain[1] == 1.0f, "kit mixer: the faders reach the engine");
        // HUMANIZE: off the grid by a few ms, the same each time, different each pass; the kick stays tighter
        DrumPart d = defaultDrums (4);
        CHECK (humanTiming (d, Lane::chh, 3, 1) == 0.0, "humanize: off is right on the grid");
        d.humanize = 1.0f;
        double most = 0, kickMost = 0; int moved = 0, differs = 0;
        for (int k = 0; k < 64; ++k)
        {
            const double t = humanTiming (d, Lane::chh, k, 0);
            most = juce::jmax (most, std::abs (t)); kickMost = juce::jmax (kickMost, std::abs (humanTiming (d, Lane::kick, k, 0)));
            moved += std::abs (t) > 0.0005 ? 1 : 0;
            differs += humanTiming (d, Lane::chh, k, 1) != t ? 1 : 0;
            if (humanTiming (d, Lane::chh, k, 0) != t) differs = -1000;
        }
        CHECK (most <= 0.012 && most > 0.004 && kickMost <= 0.008 && moved > 40 && differs > 60,
               "humanize: hits a few ms off, the same every time, each pass its own (" + juce::String (most * 1000.0, 1) + " ms at most)");
        DrumPart plain = defaultDrums (4);
        const auto a = riffStep (plain, 1, Lane::chh, 2, 0, false), b = riffStep (d, 1, Lane::chh, 2, 0, false);
        CHECK (a.value == b.value && a.velocity != b.velocity && std::abs (a.velocity - b.velocity) < 0.26f, "humanize: and a touch softer or harder");
        Project hp;
        hp.riffs.push_back (hp.makeRiff ("Feel"));
        hp.riffs[0].bars = 1; hp.riffs[0].drums = d; hp.riffs[0].drums.crashOnStart = false;
        auto mf = SongMidi::drums (hp, { hp.riffs[0].id });
        int offGrid = 0;
        for (int tr = 0; tr < mf.getNumTracks(); ++tr)
            for (auto* e : *mf.getTrack (tr))
                if (e->message.isNoteOn() && std::fmod (e->message.getTimeStamp(), SongMidi::ticksPerQuarter / 4.0) != 0.0) ++offGrid;
        CHECK (offGrid > 4, "humanize: exported MIDI plays off the grid too (" + juce::String (offGrid) + " notes)");
    }

    // ---- 2.4.6: x/8 grooves, beat grouping and the 6/8 click
    {
        CHECK (groupingText (defaultGrouping (6)) == "3+3" && groupingText (defaultGrouping (7)) == "2+2+3" && groupingText (defaultGrouping (9)) == "3+3+3"
               && groupingText (defaultGrouping (5)) == "2+3" && groupingText (defaultGrouping (12)) == "3+3+3+3" && groupingText (defaultGrouping (3)) == "3",
               "x/8: the usual groupings (6/8 3+3, 7/8 2+2+3, 9/8 3+3+3)");
        CHECK (groupingText (parseGrouping ("3+2+2", 7)) == "3+2+2" && groupingText (parseGrouping ("3+3", 7)) == "2+2+3" && groupingText (parseGrouping ("junk", 6)) == "3+3",
               "x/8: a grouping that doesn't add up falls back to the usual one");
        const auto ch7 = groupingChoices (7);
        CHECK (ch7.size() >= 3 && groupingText (ch7.front()) == "2+2+3"
               && std::any_of (ch7.begin(), ch7.end(), [] (auto& g) { return groupingText (g) == "3+2+2"; }), "x/8: 7/8 offers 2+2+3, 2+3+2, 3+2+2");

        Project p;
        p.riffs.push_back (p.makeRiff ("Seven"));
        auto& r = p.riffs[0];
        r.beatsPerBar = 7; r.beatUnit = 8; r.grouping = "3+2+2"; r.clickGroups = true;
        const auto gs = r.groupStarts();
        CHECK (gs.size() == 7 && gs[0] && ! gs[1] && ! gs[2] && gs[3] && ! gs[4] && gs[5] && ! gs[6], "x/8: group starts for 3+2+2");
        Riff four = p.makeRiff ("Four");
        CHECK (four.groups() == std::vector<int> (4, 1), "x/8: x/4 riffs: every beat is its own group");
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-x8.riffforge");
        Project back; juce::String err;
        CHECK (saveProjectFile (p, f, err) && loadProjectFile (back, f, err) && back.riffs[0].grouping == "3+2+2" && back.riffs[0].clickGroups,
               "x/8: grouping and the groups-only click are saved with the song");
        f.deleteFile();

        auto& lib = DrumPatterns::get();
        for (int beats : { 5, 6, 7, 9, 12 })
            CHECK (! lib.inGenre ({}, beats, 8).empty(), "x/8: built-in " + juce::String (beats) + "/8 grooves");
        CHECK (lib.inGenre ({}, 6, 8).size() >= 4 && ! lib.inGenre ("Latin", 6, 8).empty() && ! lib.inGenre ("Blues", 12, 8).empty(),
               "x/8: 6/8 has rock, ballad, jazz and Afro-Cuban grooves; 12/8 a slow blues");
        bool listedWrong = false;
        for (auto& q : lib.inGenre ({}, 6, 4)) listedWrong = listedWrong || q.beatUnit != 4;
        for (auto& q : lib.inGenre ({}, 6, 8)) listedWrong = listedWrong || q.beatUnit != 8 || q.res != 2 || q.stepsPerBar() != 12;
        CHECK (! listedWrong, "x/8: 6/4 and 6/8 riffs each list only their own grooves");
        bool shapeOk = true;
        for (auto& q : lib.inGenre ({}, 0, 4))
            if (q.beatUnit == 8)
            {
                const auto g = parseGrouping (q.grouping, q.beats);
                int at = 0; bool kickOrSnareOnOne = q.steps[Lane::kick][0] || q.steps[Lane::snare][0] || q.steps[Lane::bell][0];
                for (int n : g) at += n;
                shapeOk = shapeOk && at == q.beats && kickOrSnareOnOne && (int) q.steps[Lane::kick].size() == q.beats * 2;
            }
        CHECK (shapeOk, "x/8: every groove adds up to its meter and starts on beat one");

        // a 6/8 riff picks up a 6/8 groove; an edited one stays as it is
        Riff six = p.makeRiff ("Six");
        six.beatsPerBar = 6; resizeToBeats (six.drums, 6);
        six.drums.patternId = "rf:rock"; six.drums.style = "Rock"; six.drums.genre = "Rock";
        six.beatUnit = 8;
        CHECK (lib.fitToMeter (six.drums, 6, 8, six.grouping) && six.drums.res == 2 && six.drums.stepsPerBar() == 12 && six.drums.genre == "Rock"
               && six.drums.patternId.startsWith ("rf:x8-"), "x/8: switching to 6/8 swaps the rock beat for a 6/8 rock groove (" + six.drums.style + ")");
        CHECK (! lib.fitToMeter (six.drums, 6, 8, six.grouping), "x/8: and it fits now, so it stays");
        {
            Project sp; sp.riffs.push_back (six);
            const auto sf = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-x8b.riffforge");
            Project sb; juce::String e2;
            CHECK (saveProjectFile (sp, sf, e2) && loadProjectFile (sb, sf, e2) && sb.riffs[0].drums.res == 2 && sb.riffs[0].drums.pattern == six.drums.pattern,
                   "x/8: a 6/8 groove comes back from the song file step for step");
            sf.deleteFile();
        }
        Riff seven = p.makeRiff ("Seven B");
        seven.beatsPerBar = 7; seven.grouping = "3+2+2";
        CHECK (lib.fitToMeter (seven.drums, 7, 8, seven.grouping) && seven.grouping == "3+2+2" && seven.drums.style.contains ("3+2+2"),
               "x/8: a 7/8 riff grouped 3+2+2 gets the 3+2+2 groove (" + seven.drums.style + ")");
        six.drums.style = "Custom";
        CHECK (! lib.fitToMeter (six.drums, 6, 4, six.grouping), "x/8: edited (Custom) drums are never swapped");

        // swing and fills count in quarter notes in x/8 too
        DrumPart sw = six.drums; sw.beatUnit = 8; sw.swing = 0.6f; sw.unit = 16;
        CHECK (drumSwing (sw, 0, 0.1) == 0.0 && drumSwing (sw, 1, 0.1) > 0.0, "x/8: 16th swing pushes the off 16ths (2 steps an eighth)");
        DrumPart fl = six.drums; fl.beatUnit = 8; fl.fill = true;
        int fillHits = 0;
        for (int k = 8; k < 12; ++k) fillHits += riffStep (fl, 1, Lane::snare, k, 0, false).value != 0;
        CHECK (fillHits == 4, "x/8: the fill takes the last quarter note (2 eighths), not just one eighth");
        DrumPattern saved = DrumPattern::fromPart (six.drums, 6, 8);
        saved.grouping = "3+3"; saved.id = "user:x8test"; saved.name = "Mine in 6/8";
        auto again = DrumPattern::fromVar (saved.toVar());
        CHECK (again && again->beatUnit == 8 && again->grouping == "3+3" && again->res == 2 && again->stepsPerBar() == 12, "x/8: a saved pattern remembers it's x/8");
    }

    // ---- 2.4.6: permanent riff and layer ids
    {
        Project p;
        p.riffs.push_back (p.makeRiff ("Verse"));
        auto& r = p.riffs[0];
        Project::addLayer (r, "Rhythm"); Project::addLayer (r, "Lead"); Project::addLayer (r, "Bass");
        CHECK (r.mix[0].id.startsWith ("L") && r.mix[0].id.length() == 33 && r.mix[0].id != r.mix[1].id && r.mix[1].id != r.mix[2].id,
               "ids: every new layer gets its own permanent id (" + r.mix[0].id + ")");
        const auto lead = r.mix[1].id, bass = r.mix[2].id;
        Project::removeLayer (r, 0);
        CHECK (r.mix[0].id == lead && r.mix[1].id == bass, "ids: removing a layer leaves the others' ids alone");
        const int t = Project::addTakeLayer (r, 0, 2, "", false);
        CHECK (t >= 0 && r.mix[(size_t) t].id.isNotEmpty() && r.mix[(size_t) t].id != lead, "ids: a take made into a layer is a layer of its own");
        auto copy = p.duplicateRiff (r, "Verse copy");
        CHECK (copy.id != r.id && copy.mix[0].id != lead && copy.mix[0].id.isNotEmpty(), "ids: a duplicated riff's layers get new ids");
        p.riffs.push_back (copy);
        // saved and opened again: the same ids
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-ids-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)) + ".riffforge");
        juce::String err;
        const auto riffId = p.riffs[0].id, copyLayer = p.riffs[1].mix[0].id;
        CHECK (saveProjectFile (p, tmp, err), "ids: song saved (" + err + ")");
        Project back;
        CHECK (loadProjectFile (back, tmp, err) && back.riffs.size() == 2 && back.riffs[0].id == riffId && back.riffs[0].mix[0].id == lead
               && back.riffs[0].mix[1].id == bass && back.riffs[1].mix[0].id == copyLayer,
               "ids: riff and layer ids are the same after saving and opening the song");
        // a song from before 2.4.6 (no layer ids), and one with the same id twice: fixed when opened
        Project old = back;
        for (auto& rr : old.riffs) for (auto& m : rr.mix) m.id = {};
        old.riffs[1].mix[0].id = "Lsame"; old.riffs[0].mix[0].id = "Lsame";
        old.riffs[1].id = old.riffs[0].id;
        old.normalise();
        std::set<juce::String> layers, riffs;
        bool allSet = true;
        for (auto& rr : old.riffs) { riffs.insert (rr.id); for (auto& m : rr.mix) { allSet &= m.id.isNotEmpty(); layers.insert (m.id); } }
        size_t total = 0; for (auto& rr : old.riffs) total += rr.mix.size();
        CHECK (allSet && layers.size() == total && riffs.size() == old.riffs.size() && old.riffs[0].mix[0].id == "Lsame",
               "ids: older songs get ids, and no two riffs or layers share one (the first keeps it)");
        tmp.deleteFile();
    }

    // ---- 2.4.6: Hydrogen patterns and songs
    {
        auto note = [] (int pos, const char* type, double vel, int inst = 0)
        {
            return juce::String ("<note><position>") + juce::String (pos) + "</position><velocity>" + juce::String (vel) + "</velocity><instrument>" + juce::String (inst)
                   + "</instrument>" + (type[0] ? juce::String ("<type>") + type + "</type>" : juce::String()) + "<note_off>false</note_off></note>";
        };
        juce::String notes;
        for (int e = 0; e < 8; ++e) notes << note (e * 24, "Hi-hat Closed", e % 2 == 0 ? 1.0 : 0.6);
        notes << note (0, "Kick", 0.8) << note (96, "Kick", 0.8) << note (48, "Snare", 0.8) << note (144, "Snare", 0.8) << note (180, "Snare", 0.3)
              << note (176, "Snare", 0.8)   // a flam, between 16ths
              << note (100, "Cowbell", 0.8);
        const juce::String pat = "<?xml version=\"1.0\"?><drumkit_pattern><drumkit_name>GMRockKit</drumkit_name><pattern><name>Test Beat</name><size>192</size><denominator>4</denominator>"
                                 "<tags><tag>Rock</tag></tags><noteList>" + notes + "</noteList></pattern></drumkit_pattern>";
        juce::String err;
        auto h = Hydrogen::parse (pat, "test.h2pattern", err);
        const auto lane = [&] (int l) { return h && ! h->patterns.empty() ? PatternText::encode (h->patterns[0].steps[(size_t) l]) : juce::String(); };
        CHECK (h && h->patterns.size() == 1 && h->patterns[0].name == "Test Beat" && h->patterns[0].beats == 4 && h->patterns[0].bars == 1 && h->patterns[0].genre == "Rock"
               && lane (Lane::kick).toUpperCase() == "X.......X......." && lane (Lane::chh) == "X.x.X.x.X.x.X.x." && lane (Lane::snare).toUpperCase().substring (0, 13) == "....X.......X",
               "hydrogen: a pattern reads (kick " + lane (Lane::kick) + ", hats " + lane (Lane::chh) + ", snare " + lane (Lane::snare) + ") " + err);
        CHECK (h && h->offGrid == 1 && h->unknownNotes == 1 && lane (Lane::snare).substring (15) == "g", "hydrogen: ghost notes, a flam to the nearest 16th, and a cowbell left out");
        // an old file: notes name only the instrument number (the default kit's), and a two-bar pattern
        const juce::String old = "<drumkit_pattern><pattern><name>Old</name><size>384</size><noteList>" + note (0, "", 0.8, 0) + note (192, "", 0.8, 0) + note (48, "", 0.8, 2)
                                 + note (8, "", 0.8, 10) + "</noteList></pattern></drumkit_pattern>";
        auto o = Hydrogen::parse (old, "old.h2pattern", err);
        CHECK (o && o->patterns[0].bars == 2 && PatternText::encode (o->patterns[0].steps[Lane::kick]).toUpperCase() == "X...............X..............." && o->offGrid == 1
               && PatternText::encode (o->patterns[0].steps[Lane::ohh]).toUpperCase().substring (0, 2) == ".X",
               "hydrogen: old files (instrument numbers, the default kit), 2-bar patterns, off-grid notes to the nearest 16th");
        // a song: its own instrument names, patterns, tempo and order
        const juce::String song = "<song><name>Demo</name><bpm>115</bpm><instrumentList><instrument><id>0</id><name>BD Big</name></instrument>"
                                  "<instrument><id>1</id><name>SD Tight</name></instrument><instrument><id>2</id><name>Ride Bell Tip</name></instrument></instrumentList>"
                                  "<patternList><pattern><name>verse</name><size>192</size><noteList>" + note (0, "", 0.8, 0) + note (48, "", 0.8, 1) + "</noteList></pattern>"
                                  "<pattern><name>chorus</name><size>192</size><noteList>" + note (0, "", 0.8, 2) + note (0, "", 0.8, 0) + "</noteList></pattern></patternList>"
                                  "<patternSequence><group><patternID>verse</patternID></group><group><patternID>verse</patternID></group><group><patternID>chorus</patternID></group></patternSequence></song>";
        auto s = Hydrogen::parse (song, "demo.h2song", err);
        CHECK (s && s->name == "Demo" && s->bpm == 115 && s->patterns.size() == 2 && s->patterns[1].name == "chorus" && s->patterns[1].bpm == 115
               && s->patterns[0].steps[Lane::snare][4] != 0 && s->patterns[1].steps[Lane::bell][0] != 0 && s->sequence.joinIntoString (",") == "verse,verse,chorus",
               "hydrogen: a song's patterns, tempo and order, by its own instrument names");
        CHECK (! Hydrogen::parse ("<notxml", "x.h2song", err) && err.isNotEmpty() && ! Hydrogen::parse ("<song><bpm>90</bpm></song>", "e.h2song", err),
               "hydrogen: broken and empty files are refused");
        CHECK (Hydrogen::laneForName ("Hat Pedal") == Lane::pedal && Hydrogen::laneForName ("Hi-hat Open") == Lane::ohh && Hydrogen::laneForName ("China") == Lane::china
               && Hydrogen::laneForName ("Cowbell") == -1 && Hydrogen::laneForName ("BD Big") == Lane::kick && Hydrogen::laneForName ("OH") == Lane::ohh && Hydrogen::laneForName ("Floor Tom") == Lane::tom4
               && Hydrogen::laneForName ("Tom") == Lane::tom && Hydrogen::laneForName ("Stick") == Lane::snare,
               "hydrogen: drums by their names");
    }

    // ---- 2.4.6: Guitar Pro drum tracks (made-up tabs, written here)
    {
        // a GP7-style score: one guitar, one drum kit; bars 1-2 repeat once with alternate endings, bar 4 is the "Chorus"
        auto gpif = [] (int extraBars)
        {
            juce::String mb = "<MasterBar><Time>4/4</Time><Repeat start=\"true\" end=\"false\" count=\"0\"/><Section><Text>Verse</Text></Section><Bars>0 0</Bars></MasterBar>"
                              "<MasterBar><Time>4/4</Time><AlternateEndings>1</AlternateEndings><Repeat start=\"false\" end=\"true\" count=\"2\"/><Bars>0 1</Bars></MasterBar>"
                              "<MasterBar><Time>4/4</Time><AlternateEndings>2</AlternateEndings><Bars>0 2</Bars></MasterBar>"
                              "<MasterBar><Time>3/4</Time><Section><Text>Chorus</Text></Section><Bars>0 3</Bars></MasterBar>";
            for (int i = 0; i < extraBars; ++i) mb << "<MasterBar><Time>4/4</Time><Bars>0 " << (i % 2 == 0 ? 1 : 2) << "</Bars></MasterBar>";
            return juce::String ("<?xml version=\"1.0\" encoding=\"utf-8\"?><GPIF><GPVersion>7.6</GPVersion><Score><Title><![CDATA[Test Song]]></Title><Artist><![CDATA[RiffForge]]></Artist></Score>"
                "<MasterTrack><Automations><Automation><Type>Tempo</Type><Bar>0</Bar><Value>140 2</Value></Automation></Automations></MasterTrack>"
                "<Tracks><Track id=\"0\"><Name>Guitar</Name><InstrumentSet><Type>electricGuitar</Type></InstrumentSet></Track>"
                "<Track id=\"1\"><Name>Drums</Name><InstrumentSet><Type>drumKit</Type><Elements>"
                "<Element><Articulations><Articulation><OutputMidiNumber>36</OutputMidiNumber></Articulation></Articulations></Element>"
                "<Element><Articulations><Articulation><OutputMidiNumber>38</OutputMidiNumber></Articulation><Articulation><OutputMidiNumber>37</OutputMidiNumber></Articulation></Articulations></Element>"
                "<Element><Articulations><Articulation><OutputMidiNumber>42</OutputMidiNumber></Articulation></Articulations></Element>"
                "</Elements></InstrumentSet></Track></Tracks>"
                "<MasterBars>") + mb + "</MasterBars>"
                "<Bars><Bar id=\"0\"><Voices>-1 -1 -1 -1</Voices></Bar><Bar id=\"1\"><Voices>0 -1 -1 -1</Voices></Bar><Bar id=\"2\"><Voices>1 -1 -1 -1</Voices></Bar><Bar id=\"3\"><Voices>2 -1 -1 -1</Voices></Bar></Bars>"
                "<Voices><Voice id=\"0\"><Beats>0 1 0 1 0 1 0 1</Beats></Voice><Voice id=\"1\"><Beats>2 3</Beats></Voice><Voice id=\"2\"><Beats>4 1 1</Beats></Voice></Voices>"
                "<Beats><Beat id=\"0\"><Dynamic>F</Dynamic><Rhythm ref=\"0\"/><Notes>0 2</Notes></Beat><Beat id=\"1\"><Rhythm ref=\"0\"/><Notes>2</Notes></Beat>"
                "<Beat id=\"2\"><Dynamic>FF</Dynamic><Rhythm ref=\"1\"/><Notes>1 3</Notes></Beat><Beat id=\"3\"><Rhythm ref=\"1\"/><Notes>4</Notes></Beat>"
                "<Beat id=\"4\"><Rhythm ref=\"0\"/><Notes>0</Notes></Beat></Beats>"
                "<Notes><Note id=\"0\"><InstrumentArticulation>0</InstrumentArticulation></Note><Note id=\"1\"><InstrumentArticulation>1</InstrumentArticulation></Note>"
                "<Note id=\"2\"><InstrumentArticulation>3</InstrumentArticulation></Note><Note id=\"3\"><InstrumentArticulation>3</InstrumentArticulation><AntiAccent>Normal</AntiAccent></Note>"
                "<Note id=\"4\"><InstrumentArticulation>2</InstrumentArticulation><Tie origin=\"false\" destination=\"true\"/></Note></Notes>"
                "<Rhythms><Rhythm id=\"0\"><NoteValue>Eighth</NoteValue></Rhythm><Rhythm id=\"1\"><NoteValue>Half</NoteValue></Rhythm></Rhythms></GPIF>";
        };
        juce::String err;
        auto s = GuitarPro::readGpif (gpif (0), err);
        CHECK (s && s->title == "Test Song" && s->artist == "RiffForge" && s->bpm == 140 && s->bars.size() == 4 && s->tracks.size() == 2
               && ! s->tracks[0].drums && s->drumTracks() == std::vector<int> { 1 }, "guitar pro: a GP7 score's title, tempo, bars and drum track " + err);
        if (s)
        {
            // bar 2: 4 kicks + 8 hats; bar 3: a loud snare, a ghost hat, a tied snare (left out); bar 4: a kick and 2 hats
            auto& hits = s->tracks[1].hits;
            int kicks = 0, hats = 0, snares = 0, ghost = 0, loud = 0;
            for (auto& h : hits) { kicks += h.note == 36; hats += h.note == 42; snares += h.note == 38; ghost += h.note == 42 && h.velocity < 60; loud += h.note == 38 && h.velocity == 111; }
            CHECK (hits.size() == 4 + 8 + 2 + 1 + 2 && kicks == 5 && hats == 11 && snares == 1 && ghost == 1 && loud == 1,
                   "guitar pro: kit pieces by articulation, dynamics, a ghost note, and the tied note left out (" + juce::String ((int) hits.size()) + " hits)");
            CHECK (GuitarPro::playOrder (s->bars) == std::vector<int> ({ 0, 1, 0, 2, 3 }), "guitar pro: a repeat with first and second endings plays 1 2 1 3 4");
            const auto mf = GuitarPro::drumMidi (*s, 1);
            int ons = 0, sigs = 0, markers = 0; double last = 0;
            for (auto* e : *mf.getTrack (0))
            {
                ons += e->message.isNoteOn() && e->message.getChannel() == 10;
                sigs += e->message.isTimeSignatureMetaEvent();
                markers += e->message.isTextMetaEvent() && e->message.getMetaEventType() == 6;
                if (e->message.isNoteOn()) last = juce::jmax (last, e->message.getTimeStamp());
            }
            // plays bars 1 (empty), 2, 1, 3, then the 3/4 bar from quarter 16: its last hat at 17
            CHECK (ons == 12 + 2 + 3 && sigs == 2 && markers == 3 && std::abs (last - 17.0 * 960) < 1,
                   "guitar pro: drums as General MIDI, repeats played out, with time signatures and section markers (" + juce::String (ons) + " notes)");
            CHECK (GuitarPro::drumMidi (*s, 0).getNumTracks() == 0, "guitar pro: a guitar track gives no drums");

            juce::String note, e2;
            auto p = MidiDrums::importMidi (mf, "Test Song", e2, note, "gm");
            CHECK (p && p->name == "Test Song", "guitar pro: a short drum track imports as a pattern " + e2);
        }
        // a long tab splits into grooves, like a whole song's MIDI
        if (auto big = GuitarPro::readGpif (gpif (16), err))
        {
            juce::String e2;
            auto split = MidiDrums::splitSong (GuitarPro::drumMidi (*big, 1), "big.gp", e2, "gm");
            CHECK (split && ! split->grooves.empty() && split->bpm == 140, "guitar pro: a long drum track splits into grooves " + e2);
        }
        else CHECK (false, "guitar pro: a long tab reads " + err);

        // GP6: score.gpif in the little file system, plain (BCFS) and compressed (BCFZ)
        const auto xml = gpif (0).toStdString();
        std::vector<uint8_t> fsys (3 * 0x1000 + xml.size(), 0);
        auto put32 = [&] (size_t at, int v) { for (int i = 0; i < 4; ++i) fsys[at + (size_t) i] = (uint8_t) ((uint32_t) v >> (8 * i)); };
        put32 (0x1000, 2);
        std::memcpy (&fsys[0x1004], "score.gpif", 10);
        put32 (0x1000 + 0x8c, (int) xml.size());
        put32 (0x1000 + 0x94, 2);
        std::memcpy (&fsys[0x2000], xml.data(), xml.size());
        std::vector<uint8_t> bcfs { 'B', 'C', 'F', 'S' };
        bcfs.insert (bcfs.end(), fsys.begin(), fsys.end());
        auto plain = GuitarPro::unpackGpx (bcfs.data(), bcfs.size(), err);
        CHECK (plain && plain->toString() == gpif (0), "guitar pro: a GP6 file system gives up its score " + err);
        // compress: a copy of the 4 bytes before when they repeat, else up to 3 bytes as they are
        std::vector<uint8_t> z { 'B', 'C', 'F', 'Z', 0, 0, 0, 0 };
        for (int i = 0; i < 4; ++i) z[4 + (size_t) i] = (uint8_t) ((uint32_t) bcfs.size() >> (8 * i));
        int nbits = 0; uint8_t cur = 0;
        auto bit = [&] (int b) { cur = (uint8_t) ((cur << 1) | (b & 1)); if (++nbits == 8) { z.push_back (cur); cur = 0; nbits = 0; } };
        auto bits = [&] (int v, int n) { for (int i = n - 1; i >= 0; --i) bit ((v >> i) & 1); };
        auto reversed = [&] (int v, int n) { for (int i = 0; i < n; ++i) bit ((v >> i) & 1); };
        int copies = 0;
        for (size_t at = 0; at < bcfs.size();)
        {
            if (at >= 4 && at + 4 <= bcfs.size() && std::memcmp (&bcfs[at], &bcfs[at - 4], 4) == 0)
            { bit (1); bits (4, 4); reversed (4, 4); reversed (4, 4); at += 4; ++copies; continue; }
            const int n = (int) juce::jmin ((size_t) 3, bcfs.size() - at);
            bit (0); reversed (n, 2);
            for (int i = 0; i < n; ++i) bits (bcfs[at + (size_t) i], 8);
            at += (size_t) n;
        }
        while (nbits != 0) bit (0);
        auto unz = GuitarPro::unpackGpx (z.data(), z.size(), err);
        CHECK (copies > 100 && unz && unz->toString() == gpif (0), "guitar pro: a compressed GP6 file unpacks " + err);

        // damaged and wrong files say so, and don't crash
        const char cut[] = "\x18" "FICHIER GUITAR PRO v5.00" "\0\0\0\0\0\0\x05\0\0\0\x04" "ab";
        juce::String e3, e4, e5;
        CHECK (! GuitarPro::readBinary (cut, sizeof (cut) - 1, e3) && e3.contains ("damaged"), "guitar pro: a cut-short file is damaged: " + e3);
        CHECK (! GuitarPro::readBinary ("\x05hello and some more bytes here", 30, e4) && e4.isNotEmpty(), "guitar pro: not a tab: " + e4);
        CHECK (! GuitarPro::unpackGpx ("BCFZ\xff\xff\0\0\xff\xff\xff", 11, e5), "guitar pro: a broken GP6 file: " + e5);
        CHECK (GuitarPro::gp6DrumNote (0, 0) == 36 && GuitarPro::gp6DrumNote (1, 2) == 37 && GuitarPro::gp6DrumNote (10, 2) == 46 && GuitarPro::gp6DrumNote (15, 2) == 53
               && GuitarPro::gp6DrumNote (16, 0) == 52, "guitar pro: GP6 drum kit pieces as General MIDI");
    }
    // ---- 2.4.6: Transcribe lyrics (the parts around whisper.cpp; a real model is a download, so it's checked by hand)
    {
        const std::vector<Lyrics::Line> lines { { 12.4, 17.0, "Riding down the highway" }, { 75.255, 80.0, "Forge it in the fire" } };
        const auto lrc = Lyrics::toLrc (lines);
        CHECK (lrc == "[00:12.40] Riding down the highway\n[01:15.26] Forge it in the fire\n", "lyrics: LRC lines with minutes, seconds and hundredths: " + lrc);
        const auto back = Lyrics::fromLrc ("[ti:Song]\n" + lrc + "a line with no time\n\n");
        CHECK (back.size() == 3 && std::abs (back[1].start - 75.26) < 0.001 && back[1].text == "Forge it in the fire" && back[2].start == back[1].start
               && std::abs (back[0].end - back[1].start) < 0.001, "lyrics: LRC read back (song tags skipped, an untimed line kept)");
        CHECK (Lyrics::fromLrc ("Just words\nMore words").size() == 2, "lyrics: plain typed words are lines too");

        CHECK (Lyrics::sha1 ("abc", 3) == "a9993e364706816aba3e25717850c26c9cd0d89d"
               && Lyrics::sha1 ("", 0) == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "lyrics: SHA-1 matches the standard's examples");
        {
            juce::String big; for (int i = 0; i < 1000; ++i) big << "abcdefghij";
            juce::TemporaryFile tf;
            tf.getFile().replaceWithText (big);
            CHECK (Lyrics::sha1 (tf.getFile()) == Lyrics::sha1 (big.toRawUTF8(), (size_t) big.getNumBytesAsUTF8()), "lyrics: SHA-1 of a file, block by block");
        }
        for (auto& m : Lyrics::models()) CHECK (m.url.startsWith ("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/" + m.file) && (m.sha256.length() == 64 || m.sha1.length() == 40),
                                                "lyrics: " + m.id + " downloads from whisper.cpp's page and has a checksum");

        // singing at 2-5 s and 9-10 s, a click at 7 s: two parts, padded, the click left out
        const double sr = 16000;
        std::vector<float> x ((size_t) (14 * sr), 0.0f);
        auto tone = [&] (double a, double b) { for (int i = (int) (a * sr); i < (int) (b * sr); ++i) x[(size_t) i] = 0.3f * std::sin (i * 0.12f); };
        tone (2, 5); tone (9, 10); tone (7, 7.02);
        auto parts = Lyrics::sungParts (x.data(), (int) x.size(), sr);
        CHECK (parts.size() == 2 && std::abs (parts[0].first - 1.75) < 0.06 && std::abs (parts[0].second - 5.35) < 0.08 && std::abs (parts[1].first - 8.75) < 0.06,
               "lyrics: listens only where there's singing (" + juce::String ((int) parts.size()) + " parts)");
        std::vector<float> longer ((size_t) (70 * sr), 0.2f);
        parts = Lyrics::sungParts (longer.data(), (int) longer.size(), sr);
        bool short30 = ! parts.empty();
        for (auto& p : parts) short30 &= p.second - p.first <= 28.01;
        CHECK (parts.size() == 3 && short30, "lyrics: a long sung stretch is cut into pieces whisper can take");
        CHECK (Lyrics::notWords ("[Music]") && Lyrics::notWords (" (applause) ") && Lyrics::notWords ("Thanks for watching!") && Lyrics::notWords (juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xaa \xe2\x99\xaa")))
               && ! Lyrics::notWords ("Music is my life") && ! Lyrics::notWords ("Thanks for the memories"), "lyrics: whisper's sound labels and made-up sign-offs are dropped");

        // vocal layers: by icon or name; saved with the song, with the lyrics
        Project p = Project::createDefault();
        auto& r0 = p.riffs[0];
        r0.names = { "Rhythm", "Lead Vox", "Backing", "Clean" };
        r0.takes.resize (4); r0.mix.resize (4);
        r0.mix[2].icon = "mic";
        p.song = { SongBlock { r0.id } };
        const auto guessed = Lyrics::guessVocals (p);
        CHECK (guessed == juce::StringArray ({ "Lead Vox", "Backing" }), "lyrics: vocal layers guessed from the microphone icon and the name: " + guessed.joinIntoString (", "));
        p.vocalLayers = { "Lead Vox" };
        p.lyrics = lrc.trim();
        juce::TemporaryFile pf (".riffforge");
        juce::String err;
        Project loaded;
        CHECK (saveProjectFile (p, pf.getFile(), err) && loadProjectFile (loaded, pf.getFile(), err) && loaded.vocalLayers == p.vocalLayers && loaded.lyrics == p.lyrics,
               "lyrics: the words and the vocal layers are kept with the song " + err);

        CloudShare::Song song;
        song.title = "Highway";
        song.lyrics = lrc;
        const auto sent = juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 0));
        CHECK (sent["lyrics"].toString() == lrc.trim() && (bool) sent["vocals"], "lyrics: shared with the song (and it's marked as having vocals)");
        song.lyrics.clear();
        CHECK (! juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 0)).hasProperty ("lyrics"), "lyrics: none sent when there are none");
        CHECK (CloudShare::uploadSummary (false, "me", false, false, false, {}, {}, true).contains ("lyrics"), "lyrics: the agreement page says they're sent");

        juce::String why;
        juce::AudioBuffer<float> sung (1, (int) sr * 4);
        for (int i = 0; i < sung.getNumSamples(); ++i) sung.setSample (0, i, 0.3f * std::sin (i * 0.05f));
        auto none = Lyrics::transcribe (sung, sr, juce::File ("/nowhere/model.bin"), "en", {});
        CHECK (none.lines.empty() && none.error.isNotEmpty(), "lyrics: no model, no crash: " + none.error);
       #ifdef RF_WHISPER_TEST_MODEL
        if (Lyrics::available (why))
        {   // whisper.cpp's weightless test model: loads (or says it won't), runs or stops, never crashes; cancelling works
            const juce::File tm (RF_WHISPER_TEST_MODEL);
            auto t = Lyrics::transcribe (sung, 44100.0, tm, "en", [] (double) { return true; }, false);
            CHECK (tm.existsAsFile() && (t.error.isNotEmpty() || ! t.lines.empty()), "lyrics: whisper.cpp runs end to end on the test model (" + t.device + ") " + t.error);
            auto c = Lyrics::transcribe (sung, 44100.0, tm, "en", [] (double) { return false; }, false);
            CHECK (c.lines.empty(), "lyrics: Stop stops it: " + c.error);
        }
       #endif
    }

    // ---- 2.4.6: InstantDrummer export names
    {
        auto part = [] (const char* folder, const char* session) { auto p = InstantDrummer::parsePart (folder, session); return p.label + "|" + juce::String (p.order) + "|" + juce::String (p.bpm); };
        CHECK (part ("120bpm_6CYLINDER_VER7", "6CYLINDER converted") == "Verse|7|120", "instantdrummer: tempo, session, part code and export number are read");
        CHECK (part ("120bpm_BAREBONES_BRE(1)3", "BAREBONES converted") == "Bridge 2|3|120", "instantdrummer: a second part with the same code");
        CHECK (part ("120bpm_BOOMBOOM_ALT 1", "BOOMBOOM converted") == "Alternate|1|120" && part ("120bpm_BOOMBOOM_VERS8", "BOOMBOOM converted") == "Verse|8|120",
               "instantdrummer: spaced export numbers and longer codes");
        CHECK (part ("120bpm_DEMO-MEHANICB9", "DEMO converted") == "Mehanicb|9|120" && part ("120bpm_DEMO_COUNT IN2", "DEMO converted") == "Count In|2|120",
               "instantdrummer: unknown codes are tidied");
        CHECK (part ("120bpm_CHILLFACTOR3_(4)5", "CHILLFACTORY3 converted") == "Groove 5|5|120" && part ("120bpm_CHILLFACTOR3_1", "CHILLFACTORY3 converted") == "Groove|1|120",
               "instantdrummer: a session name cut short, parts with only numbers");
        CHECK (part ("120bpm_Basic-Slow(1)4", "MATTSORUM-BASIC converted") == "Basic Slow 2|4|120", "instantdrummer: mixed-case part names");
        CHECK (InstantDrummer::sessionName ("6CYLINDER converted") == "6Cylinder" && InstantDrummer::sessionName ("AfroIslandGrooves converted") == "AfroIslandGrooves",
               "instantdrummer: session names");
    }

    // ---- 1.9.5: drummer intensity
    {
        auto& lib = DrumPatterns::get();
        DrumPart d;
        lib.find ("rf:funk")->applyTo (d, 4);
        d.pattern[Lane::snare][1] = Step::ghost;
        bool asWritten = true;
        for (int l = 0; l < Lane::count; ++l)
            for (int k = 0; k < d.length(); ++k)
            {
                const auto p = playedStep (d, l, k);
                const int v = d.pattern[(size_t) l][(size_t) k];
                asWritten = asWritten && p.value == v && (v == 0 || std::abs (p.velocity - stepVelocity (v)) < 1e-5f);
            }
        CHECK (asWritten && d.intensity == 0.5f, "intensity: in the middle the pattern plays exactly as written");

        d.intensity = 0.0f;
        int ghosts = 0, oddHats = 0, open = 0, accents = 0; float loudest = 0;
        for (int k = 0; k < d.length(); ++k)
        {
            ghosts += playedStep (d, Lane::snare, k).value == Step::ghost;
            oddHats += k % 2 == 1 && playedStep (d, Lane::chh, k).value != 0;
            open += playedStep (d, Lane::ohh, k).value != 0;
            for (int l = 0; l < Lane::count; ++l) { accents += playedStep (d, l, k).value == Step::accent; loudest = juce::jmax (loudest, playedStep (d, l, k).velocity); }
        }
        CHECK (ghosts == 0 && oddHats == 0 && open == 0 && accents == 0 && playedStep (d, Lane::chh, 14).value != 0 && loudest < 0.71f,
               "intensity: turned down, no ghost notes, 8ths on the hats, open hats closed, softer (loudest " + juce::String (loudest, 2) + ")");

        DrumPart disco;
        lib.find ("rf:disco")->applyTo (disco, 4);
        disco.intensity = 1.0f;
        int hats = 0, onBeatAccents = 0;
        for (int k = 0; k < disco.length(); ++k)
        {
            hats += playedStep (disco, Lane::chh, k).value != 0;
            onBeatAccents += k % 4 == 0 && playedStep (disco, Lane::kick, k).value == Step::accent;
        }
        CHECK (hats == 4 && onBeatAccents == 4 && playedStep (disco, Lane::crash, 0).value == Step::accent,
               "intensity: turned up, accents on the beat and a crash on every bar (disco's open hats stay as they are)");
        DrumPart ballad;
        lib.find ("rf:rock")->applyTo (ballad, 4);
        for (auto& v : ballad.pattern[Lane::chh]) v = 0;
        for (int k = 0; k < 16; k += 4) ballad.pattern[Lane::chh][(size_t) k] = Step::hit;
        ballad.intensity = 1.0f;
        int filled = 0;
        for (int k = 0; k < 16; ++k) filled += playedStep (ballad, Lane::chh, k).value != 0;
        CHECK (filled == 8, "intensity: turned up, quarter-note hats fill in to 8ths");

        // louder overall, and saved with the song
        auto level = [&] (float x)
        {
            Project q = Project::createDemo();
            lib.find ("rf:rock")->applyTo (q.riffs[0].drums, q.riffs[0].beatsPerBar);
            q.riffs[0].drums.intensity = x;
            q.riffs[0].drums.crashOnStart = false;
            juce::AudioBuffer<float> b; renderOffline (q, { q.riffs[0].id }, -1, 48000, b);
            return b.getRMSLevel (0, 0, b.getNumSamples());
        };
        const float soft = level (0.0f), mid = level (0.5f), hard = level (1.0f);
        CHECK (soft < mid * 0.9f && hard > mid * 1.1f, "intensity: the drums get quieter and louder (rms " + juce::String (soft, 3) + " / " + juce::String (mid, 3) + " / " + juce::String (hard, 3) + ")");
        {
            Project q = Project::createDemo();
            q.riffs[1].drums.intensity = 0.8f;
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_intensity.riffforge");
            juce::String err; saveProjectFile (q, f, err);
            Project back; loadProjectFile (back, f, err);
            CHECK (std::abs (back.riffs[1].drums.intensity - 0.8f) < 1e-4f && back.riffs[0].drums.intensity == 0.5f, "intensity: each riff's is saved with the song");
            f.deleteFile();
        }
    }


    // ---- 1.9.5: the room the drummer plays in
    {
        auto rt60 = [] (const juce::AudioBuffer<float>& ir, double sr)
        {
            // Schroeder backward integration, T30 (from -5 to -35 dB) doubled
            std::vector<double> e ((size_t) ir.getNumSamples() + 1, 0.0);
            for (int i = ir.getNumSamples() - 1; i >= 0; --i) e[(size_t) i] = e[(size_t) i + 1] + (double) ir.getSample (0, i) * ir.getSample (0, i);
            int a = -1, b = -1;
            for (int i = 0; i < ir.getNumSamples(); ++i)
            {
                const double db = 10.0 * std::log10 (e[(size_t) i] / e[0] + 1e-30);
                if (a < 0 && db <= -5) a = i;
                if (b < 0 && db <= -35) { b = i; break; }
            }
            return a >= 0 && b > a ? 2.0 * (b - a) / sr : 0.0;
        };
        bool ok = true; double last = 0; juce::String rts;
        for (auto& d : DrumRoom::rooms())
        {
            const auto ir = DrumRoom::impulse (d);
            double energy = 0; bool finite = true;
            for (int i = 0; i < ir.getNumSamples(); ++i) { const float x = ir.getSample (0, i); finite = finite && std::isfinite (x); energy += x * x; }
            ok = ok && finite && std::abs (energy - 1.0) < 1e-3;
            if (juce::String (d.id) == "dry") continue;
            const double t = rt60 (ir, 48000.0);
            rts << d.id << " " << juce::String (t, 2) << "s  ";
            ok = ok && t > d.rtMid * 0.5 && t < d.rtMid * 1.6;
            if (juce::String (d.id) == "booth" || juce::String (d.id) == "bedroom" || juce::String (d.id) == "studio" || juce::String (d.id) == "hall" || juce::String (d.id) == "arena")
            { ok = ok && t > last; last = t; }
        }
        CHECK (ok && DrumRoom::rooms().size() >= 8 && juce::String (DrumRoom::rooms().front().id) == "dry",
               "room: every room's impulse is sound, evened out, and rings about as long as it should (" + rts + ")");
        {
            // the biggest room is cheap enough to play live (256-sample blocks at 48 kHz)
            DrumRoom room;
            room.prepare (48000.0, 256);
            room.setRoom ("arena");
            room.waitUntilLoaded (5000);
            std::vector<float> l (256, 0.1f), r (256, 0.1f);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 48000 * 10 / 256; ++i) room.process (l.data(), r.data(), 256, 0.5f);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            CHECK (ms < 10000.0 * 0.25, "room: the arena takes " + juce::String (ms / 100.0, 2) + "% of one core");
        }
        // dry vs. a hall: the hits ring on after the drummer stops
        auto tail = [] (const juce::String& id, float level, juce::AudioBuffer<float>& b)
        {
            Project q = Project::createDemo();
            q.drumRoom = id; q.drumRoomLevel = level;
            q.drumKit = "Classic";
            auto& r = q.riffs[0];
            r.bars = 1;
            renderOffline (q, { r.id }, -2, 48000, b);
            const int end = (int) (48000.0 * 60.0 / r.bpm * r.beatsPerBar) + 48000 / 4;   // a quarter second after the bar
            return b.getRMSLevel (0, juce::jmin (end, b.getNumSamples() - 1), juce::jmin (24000, b.getNumSamples() - end - 1));
        };
        juce::AudioBuffer<float> dryB, hallB, studioB, offB;
        const float dry = tail ("dry", 0.5f, dryB), hall = tail ("hall", 0.5f, hallB), studio = tail ("studio", 0.5f, studioB), off = tail ("hall", 0.0f, offB);
        CHECK (hall > dry * 4 + 1e-5f && hall > studio && std::abs (off - dry) < 1e-5f,
               "room: a hall rings on after the last hit, more than the studio; at 0 it's dry (" + juce::String (dry, 5) + " / " + juce::String (studio, 5) + " / " + juce::String (hall, 5) + ")");
        CHECK (peakOf (hallB) < 1.2f && peakOf (hallB) > 0.05f, "room: the room adds to the drums without blowing them up (peak " + juce::String (peakOf (hallB), 2) + ")");
        // new songs have a studio; songs from before 1.9.5 stay dry; it's saved
        {
            Project q = Project::createDemo();
            CHECK (q.drumRoom == "studio", "room: new songs start in the studio live room");
            q.drumRoom = "garage"; q.drumRoomLevel = 0.6f;
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_room.riffforge");
            juce::String err; saveProjectFile (q, f, err);
            Project back; loadProjectFile (back, f, err);
            CHECK (back.drumRoom == "garage" && std::abs (back.drumRoomLevel - 0.6f) < 1e-4f, "room: the room and its level are saved with the song");
            // the same song as an older RiffForge would have saved it (no room in it)
            juce::var v;
            {
                juce::ZipFile zf (f);
                if (auto* e = zf.getEntry ("project.json"))
                    if (std::unique_ptr<juce::InputStream> in (zf.createStreamForEntry (*e)); in != nullptr) v = juce::JSON::parse (in->readEntireStreamAsString());
            }
            if (auto* o = v.getDynamicObject()) { o->removeProperty ("drumRoom"); o->removeProperty ("drumRoomLevel"); }
            auto oldFile = f.getSiblingFile ("rf_room_old.riffforge");
            {
                juce::ZipFile::Builder zb;
                const auto json = juce::JSON::toString (v);
                zb.addEntry (new juce::MemoryInputStream (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 6, "project.json", juce::Time::getCurrentTime());
                oldFile.deleteFile();
                juce::FileOutputStream os (oldFile);
                zb.writeToStream (os, nullptr);
            }
            Project oldSong; loadProjectFile (oldSong, oldFile, err);
            oldFile.deleteFile();
            CHECK (oldSong.drumRoom == "dry", "room: songs from before 1.9.5 keep their dry drums");
            f.deleteFile();
        }
    }


    // ---- 1.9.7: more gate, chorus, delay and reverb types
    {
        // the tape delay's echo lands where the TIME knob says
        auto echoAt = [] (RackSettings s, double sr)
        {
            AmpRackProcessor rack; rack.prepareToPlay (sr, 256);
            rack.setSettings (s);
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi;
            std::vector<float> out;
            for (int k = 0; k < (int) (sr * 2.0) / 256; ++k)
            {
                b.clear();
                if (k == 4) for (int i = 0; i < 64; ++i) { b.setSample (0, i, 0.5f * (float) std::sin (i * 0.3)); b.setSample (1, i, b.getSample (0, i)); }
                rack.processBlock (b, midi);
                for (int i = 0; i < 256; ++i) out.push_back (std::abs (b.getSample (0, i)) + std::abs (b.getSample (1, i)));
            }
            // the loudest point well after the dry click
            const int dry = 4 * 256 + rack.getLatencySamples();
            int at = -1; float best = 0;
            for (int i = dry + (int) (sr * 0.03); i < (int) out.size(); ++i) if (out[(size_t) i] > best) { best = out[(size_t) i]; at = i; }
            return at < 0 ? -1.0 : (at - dry) / sr;
        };
        juce::String times; bool tapeOk = true;
        for (float want : { 0.15f, 0.38f, 0.7f })
        {
            RackSettings s; s.delay.on = true; s.delay.type = "tape"; s.delay.time = want * 1000.0f; s.delay.feedback = 0; s.delay.mix = 10;
            const double got = echoAt (s, 48000.0);
            times << juce::String (want, 2) << "s->" << juce::String (got, 3) << "s ";
            tapeOk = tapeOk && std::abs (got - want) < want * 0.12 + 0.01;
        }
        CHECK (tapeOk, "fx: the tape delay's echo comes when TIME says (" + times + ")");
        {
            RackSettings s; s.delay.on = true; s.delay.type = "pingpong"; s.delay.time = 300; s.delay.feedback = 0; s.delay.mix = 10;
            const double got = echoAt (s, 44100.0);
            CHECK (std::abs (got - 0.3) < 0.01, "fx: ping-pong echo at 300 ms (" + juce::String (got, 3) + " s)");
        }

        // every type of every slot sounds, stays sane, and switches mid-stream without trouble
        auto run = [] (RackSettings s, AmpRackProcessor& rack, int blocks, float& rms, float& peak)
        {
            rack.setSettings (s);
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi;
            double sum = 0; int cnt = 0; peak = 0; bool finite = true;
            juce::int64 t = 0;   // (each run starts on a pluck, so adding a type doesn't shift the others)
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < 256; ++i, ++t)
                {
                    // a plucked note every half second
                    const double ph = (double) (t % 24000) / 48000.0;
                    const float v = (float) (0.3 * std::exp (-ph * 6.0) * std::sin (2 * juce::MathConstants<double>::pi * 196.0 * ph));
                    b.setSample (0, i, v); b.setSample (1, i, v);
                }
                rack.processBlock (b, midi);
                rack.collectGarbage();
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 256; ++i) { const float x = b.getSample (c, i); finite = finite && std::isfinite (x); sum += x * x; ++cnt; peak = juce::jmax (peak, std::abs (x)); }
            }
            rms = (float) std::sqrt (sum / juce::jmax (1, cnt));
            return finite;
        };
        AmpRackProcessor rack; rack.prepareToPlay (48000, 256);
        RackSettings base;
        float dryRms = 0, dryPeak = 0;
        run (base, rack, 200, dryRms, dryPeak);
        juce::String report; bool allOk = true;
        auto check = [&] (const char* slot, const std::vector<RackFx::Type>& types, std::function<void (RackSettings&, const char*)> setType)
        {
            for (auto& t : types)
            {
                RackSettings s = base;
                setType (s, t.id);
                float rms = 0, peak = 0;
                const bool finite = run (s, rack, 200, rms, peak);
                const float rel = rms / juce::jmax (1.0e-6f, dryRms);
                const bool ok = finite && peak < 1.0f && rms > 1.0e-4f && (juce::String (slot) == "gate" ? rel < 1.05f : (rel > 0.55f && rel < 3.0f));
                report << slot << "/" << t.id << " " << juce::String (rel, 2) << (ok ? "" : " FAIL") << "  ";
                allOk = allOk && ok;
            }
        };
        check ("gate", RackFx::gateTypes(), [] (RackSettings& s, const char* id) { s.gate.on = true; s.gate.type = id; s.gate.threshold = -40; });
        check ("chorus", RackFx::chorusTypes(), [] (RackSettings& s, const char* id) { s.chorus.on = true; s.chorus.type = id; s.chorus.mix = 6; });
        check ("delay", RackFx::delayTypes(), [] (RackSettings& s, const char* id) { s.delay.on = true; s.delay.type = id; s.delay.mix = 5; s.delay.feedback = 6; });
        check ("reverb", RackFx::reverbTypes(), [] (RackSettings& s, const char* id) { s.reverb.on = true; s.reverb.type = id; s.reverb.mix = 5; s.reverb.size = 8; });
        CHECK (allOk, "fx: every type plays at a sensible level (vs. dry): " + report);

        // the gates really gate: quiet hiss between notes is cut
        {
            juce::String gates; bool cut = true;
            for (auto& t : RackFx::gateTypes())
            {
                AmpRackProcessor g; g.prepareToPlay (48000, 256);
                RackSettings s; s.gate.on = true; s.gate.type = t.id; s.gate.threshold = -50;
                g.setSettings (s);
                juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi; juce::Random rnd (5);
                double tail = 0;
                for (int k = 0; k < 120; ++k)
                {
                    for (int i = 0; i < 256; ++i) { const float v = (k < 20 ? 0.3f : 0.0f) * (float) std::sin (i * 0.2) + 0.0005f * (rnd.nextFloat() - 0.5f); b.setSample (0, i, v); b.setSample (1, i, v); }
                    g.processBlock (b, midi);
                    if (k > 80) tail += b.getRMSLevel (0, 0, 256);
                }
                gates << t.id << " " << juce::String (juce::Decibels::gainToDecibels ((float) (tail / 39.0) + 1e-9f), 0) << "dB  ";
                cut = cut && tail / 39.0 < 0.00006;
            }
            CHECK (cut, "fx: every gate shuts on hiss below the threshold (" + gates + ")");
        }
        // saved with the song; songs from before get the classic ones
        {
            RackSettings s; s.gate.type = "tone"; s.chorus.type = "flanger"; s.delay.type = "tape"; s.reverb.type = "cloud";
            auto back = RackSettings::fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
            auto old = RackSettings::fromVar (juce::JSON::parse (R"({"gate":{"on":true},"reverb":{"on":true,"size":5}})"));
            auto bogus = RackSettings::fromVar (juce::JSON::parse (R"({"reverb":{"on":true,"type":"wormhole"}})"));
            CHECK (back.gate.type == "tone" && back.chorus.type == "flanger" && back.delay.type == "tape" && back.reverb.type == "cloud"
                   && old.gate.type == "classic" && old.reverb.type == "classic" && bogus.reverb.type == "classic",
                   "fx: effect types are saved; older songs (and unknown types) get the classic ones");
        }
        // the whole rack with the heaviest of them is cheap enough to play live
        {
            AmpRackProcessor heavy; heavy.prepareToPlay (48000, 128);
            RackSettings s; s.gate.on = true; s.gate.type = "tone"; s.chorus.on = true; s.chorus.type = "ensemble";
            s.delay.on = true; s.delay.type = "tape"; s.reverb.on = true; s.reverb.type = "cloud"; s.amp.on = true; s.cab.on = true;
            heavy.setSettings (s);
            juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer midi;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 48000 * 5 / 128; ++k) { for (int i = 0; i < 128; ++i) { b.setSample (0, i, 0.1f * (float) std::sin (i * 0.1)); b.setSample (1, i, b.getSample (0, i)); } heavy.processBlock (b, midi); }
            const double pct = (juce::Time::getMillisecondCounterHiRes() - t0) / 5000.0 * 100.0;
            CHECK (pct < 30.0, "fx: the whole rack with Tone gate, Ensemble, Tape and Cloud takes " + juce::String (pct, 1) + "% of one core");
        }
    }

    // ------------------------------------------------------------------ 2.0: AI Drummer
    {
        // A distorted riff with notes on known 16ths, slightly early or late like a real player,
        // each ringing into the next (so it's never quiet between notes).
        auto makeRiff = [] (const std::vector<std::pair<int, float>>& notes, double sr, double step, int steps, bool palmMute)
        {
            juce::AudioBuffer<float> b (2, (int) (sr * step * (steps + 2)));
            b.clear();
            juce::Random rnd (7);
            const float freqs[] = { 82.4f, 98.0f, 110.0f, 123.5f, 146.8f };
            for (size_t k = 0; k < notes.size(); ++k)
            {
                const double t0 = (notes[k].first + notes[k].second) * step;
                const double t1 = k + 1 < notes.size() ? (notes[k + 1].first + notes[k + 1].second) * step : steps * step;
                const float f = freqs[k % 5];
                for (int i = (int) (t0 * sr); i < (int) (t1 * sr) && i < b.getNumSamples(); ++i)
                {
                    const double t = i / sr - t0;
                    float v = 0;
                    for (int h = 1; h <= 6; ++h) v += (float) std::sin (juce::MathConstants<double>::twoPi * f * h * t) / (float) h;
                    const float env = palmMute ? (float) std::exp (-t * 14.0) : (float) (0.35 + 0.65 * std::exp (-t * 4.0));
                    const float pick = t < 0.004 ? (rnd.nextFloat() - 0.5f) * 1.2f * (float) (1.0 - t / 0.004) : 0.0f;   // the pick's attack
                    const float x = std::tanh ((v * env + pick) * 9.0f) * 0.5f + (rnd.nextFloat() - 0.5f) * 0.002f;
                    b.setSample (0, i, x); b.setSample (1, i, x);
                }
            }
            return b;
        };
        const double sr = 48000, step = 60.0 / 120 / 4;   // 120 BPM 16ths
        const std::vector<std::pair<int, float>> notes { {0, 0}, {3, 0.08f}, {6, -0.08f}, {8, 0}, {10, 0.05f}, {12, 0}, {14, -0.05f},
                                                         {16, 0}, {19, 0.06f}, {22, 0}, {24, -0.06f}, {26, 0}, {28, 0.04f}, {29, 0}, {30, 0}, {31, 0} };
        for (bool pm : { false, true })
        {
            const auto riff = makeRiff (notes, sr, step, 32, pm);
            const auto r = AiDrummer::detect (riff, sr, step, 32);
            int found = 0, extra = 0; float worst = 0;
            for (int s = 0; s < 32; ++s)
            {
                auto it = std::find_if (notes.begin(), notes.end(), [&] (auto& n) { return n.first == s; });
                if (r.strength[(size_t) s] > 0) { if (it != notes.end()) { ++found; worst = juce::jmax (worst, std::abs (r.offset[(size_t) s] - it->second)); } else ++extra; }
            }
            CHECK (found >= (int) notes.size() - 1 && extra == 0, juce::String ("ai drummer: hears the notes of a ") + (pm ? "palm-muted" : "ringing") + " distorted riff ("
                   + juce::String (found) + " of " + juce::String ((int) notes.size()) + ", " + juce::String (extra) + " extra)");
            CHECK (worst < 0.15f, "ai drummer: and how early or late each was (worst off by " + juce::String (worst, 2) + " of a 16th)");
        }
        {
            juce::AudioBuffer<float> quiet (2, 48000); quiet.clear();
            CHECK (AiDrummer::detect (quiet, sr, step, 32).numNotes() == 0, "ai drummer: hears nothing in silence");
        }

        // A tiny checkpoint in Magenta.js's format, random weights: checks loading (float32 and
        // uint8-quantised shards, split in two) and that a groove comes out the right shape.
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_ai_test");
        dir.deleteRecursively(); dir.createDirectory();
        {
            juce::Random rnd (3);
            const int depth = 27, He = 8, Z = 4, Hd = 6;
            struct T { juce::String name; int r, c; bool quant; };
            std::vector<T> ts;
            for (auto d : { "fw", "bw" })
            {
                const juce::String pre = juce::String ("encoder/cell_0/bidirectional_rnn/") + d + "/multi_rnn_cell/cell_0/lstm_cell/";
                ts.push_back ({ pre + "kernel", depth + He, 4 * He, false }); ts.push_back ({ pre + "bias", 0, 4 * He, false });
            }
            ts.push_back ({ "encoder/mu/kernel", 2 * He, Z, true }); ts.push_back ({ "encoder/mu/bias", 0, Z, false });
            ts.push_back ({ "decoder/z_to_initial_state/kernel", Z, 4 * Hd, false }); ts.push_back ({ "decoder/z_to_initial_state/bias", 0, 4 * Hd, false });
            for (int l = 0; l < 2; ++l)
            {
                const juce::String pre = "decoder/multi_rnn_cell/cell_" + juce::String (l) + "/lstm_cell/";
                ts.push_back ({ pre + "kernel", (l == 0 ? depth + Z : Hd) + Hd, 4 * Hd, false }); ts.push_back ({ pre + "bias", 0, 4 * Hd, false });
            }
            ts.push_back ({ "decoder/output_projection/kernel", Hd, depth, true }); ts.push_back ({ "decoder/output_projection/bias", 0, depth, false });
            juce::MemoryOutputStream bin;
            juce::Array<juce::var> wl;
            for (auto& t : ts)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("name", t.name); o->setProperty ("dtype", "float32");
                juce::Array<juce::var> shape; if (t.r) shape.add (t.r); shape.add (t.c);
                o->setProperty ("shape", shape);
                const int n = (t.r ? t.r : 1) * t.c;
                if (t.quant)
                {
                    auto* q = new juce::DynamicObject(); q->setProperty ("dtype", "uint8"); q->setProperty ("scale", 0.01); q->setProperty ("min", -1.2);
                    o->setProperty ("quantization", juce::var (q));
                    for (int i = 0; i < n; ++i) bin.writeByte ((char) rnd.nextInt (256));
                }
                else for (int i = 0; i < n; ++i) bin.writeFloat ((rnd.nextFloat() - 0.5f) * 1.6f);
                wl.add (juce::var (o));
            }
            const auto& all = bin.getMemoryBlock();
            const size_t half = all.getSize() / 2;
            dir.getChildFile ("group1-shard1of2").replaceWithData (all.getData(), half);
            dir.getChildFile ("group1-shard2of2").replaceWithData (static_cast<const char*> (all.getData()) + half, all.getSize() - half);
            auto* g = new juce::DynamicObject();
            g->setProperty ("paths", juce::Array<juce::var> { "group1-shard1of2", "group1-shard2of2" });
            g->setProperty ("weights", wl);
            dir.getChildFile ("weights_manifest.json").replaceWithText (juce::JSON::toString (juce::Array<juce::var> { juce::var (g) }));
            dir.getChildFile ("config.json").replaceWithText (R"({"type":"MusicVAE","dataConverter":{"type":"GrooveConverter","args":{"numSteps":32,"tapify":true}}})");
        }
        AiDrummer::Model model;
        juce::String err;
        CHECK (model.load (dir, err) && model.isLoaded() && model.stepsPerChunk() == 32, "ai drummer: loads a Magenta.js checkpoint (split, quantised shards) " + err);
        // 2.4.6: copies for the 4-bar and Humanize models (same layers; their config says what they are)
        const auto dir4 = dir.getSiblingFile (dir.getFileName() + "-4bar"), dirH = dir.getSiblingFile (dir.getFileName() + "-human");
        dir.copyDirectoryTo (dir4); dir.copyDirectoryTo (dirH);
        dir4.getChildFile ("config.json").replaceWithText (R"({"type":"MusicVAE","dataConverter":{"type":"GrooveConverter","args":{"numSteps":64,"tapify":true}}})");
        dirH.getChildFile ("config.json").replaceWithText (R"({"type":"MusicVAE","dataConverter":{"type":"GrooveConverter","args":{"numSteps":32,"humanize":true}}})");
        {
            juce::String e2;
            AiDrummer::Model broken;
            dir.getChildFile ("group1-shard2of2").deleteFile();
            CHECK (! broken.load (dir, e2) && e2.isNotEmpty(), "ai drummer: a damaged download is refused (" + e2 + ")");
        }
        const auto riff = makeRiff (notes, sr, step, 32, false);
        const auto rhythm = AiDrummer::detect (riff, sr, step, 32);
        AiDrummer::Options o;
        const auto exact = model.drumify (rhythm, -1, 1), exact2 = model.drumify (rhythm, -1, 2);
        bool same = exact.size() == 32 && exact2.size() == 32;
        for (size_t k = 0; same && k < exact.size(); ++k) for (int d = 0; d < AiDrummer::Drum::count; ++d) same = same && exact[k][(size_t) d].on == exact2[k][(size_t) d].on;
        auto a = AiDrummer::generate (model, rhythm, 4, 2, o, err);
        CHECK (a && a->bars == 2 && a->length() == 32 && same, "ai drummer: makes a 2-bar part; the model's most likely groove doesn't depend on the seed");
        o.variation = 0.6f; o.seed = 1;
        auto c1 = AiDrummer::generate (model, rhythm, 4, 2, o, err);
        auto c2 = AiDrummer::generate (model, rhythm, 4, 2, o, err);
        o.seed = 2;
        auto c3 = AiDrummer::generate (model, rhythm, 4, 2, o, err);
        CHECK (c1 && c2 && c3 && c1->pattern == c2->pattern && c1->pattern != c3->pattern, "ai drummer: variations change with the seed, and the same seed gives the same part");
        auto one = AiDrummer::generate (model, AiDrummer::detect (riff, sr, step, 16), 4, 1, o, err);
        auto eight = AiDrummer::generate (model, rhythm, 4, 8, o, err);
        auto waltz = AiDrummer::generate (model, AiDrummer::detect (riff, sr, step, 24), 3, 2, o, err);
        CHECK (one && one->length() == 16 && eight && eight->bars == 4 && eight->length() == 64 && waltz && waltz->length() == 24,
               "ai drummer: 1-bar riffs, long riffs (first 4 bars) and 3/4 riffs get parts of the right length");
        CHECK (! AiDrummer::generate (model, AiDrummer::Rhythm { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) }, 4, 2, o, err) && err.isNotEmpty(),
               "ai drummer: says so when there's nothing to listen to");
        {   // ---- 2.4.6: the AI Drummer upgrade
            AiDrummer::Options o2; o2.variation = 0.3f; o2.seed = 5; o2.takes = 2;
            AiDrummer::Rhythm r8 { std::vector<float> (128, 0.0f), std::vector<float> (128, 0.0f) };
            for (int s2 = 0; s2 < 128; ++s2) if (s2 % 4 == 0 || s2 % 8 == 6) r8.strength[(size_t) s2] = s2 % 4 == 0 ? 0.8f : 0.5f;
            o2.maxBars = 64;
            auto whole = AiDrummer::generate (model, r8, 4, 8, o2, err);
            AiDrummer::Model four, human;
            juce::String e4, eh;
            const bool fourOk = four.load (dir4, e4) && four.stepsPerChunk() == 64 && ! four.isHumanizer();
            const bool humanOk = human.load (dirH, eh) && human.isHumanizer() && ! model.isHumanizer();
            o2.phraseModel = &four;
            auto phrased = AiDrummer::generate (model, r8, 4, 8, o2, err);
            CHECK (whole && whole->bars == 8 && whole->length() == 128 && fourOk && humanOk && phrased && phrased->length() == 128,
                   "ai drummer 2.4.6: a whole 8-bar riff in one part, also in 4-bar phrases; the 4-bar and Humanize models load " + e4 + eh);
            // x/8: 16th notes at 2 steps a beat, groups of 2+2+3
            AiDrummer::Rhythm r78 { std::vector<float> (28, 0.0f), std::vector<float> (28, 0.0f) };
            for (int s2 : { 0, 4, 8, 14, 18, 22 }) r78.strength[(size_t) s2] = 0.8f;
            auto o3 = o2; o3.phraseModel = nullptr; o3.stepsPerBeat = 2; o3.grouping = { 2, 2, 3 }; o3.maxBars = 4;
            auto p78 = AiDrummer::generate (model, r78, 7, 2, o3, err);
            CHECK (p78 && p78->res == 2 && p78->length() == 28 && p78->stepsPerBar() == 14, "ai drummer 2.4.6: a 7/8 riff gets a 16th-note part of its own length " + err);
            // pick from several, FEEL kept or not, STYLE
            auto three = AiDrummer::ideas (model, rhythm, 4, 2, o2, 3, err);
            CHECK (three.size() == 3 && ! (three[0].pattern == three[1].pattern && three[1].pattern == three[2].pattern), "ai drummer 2.4.6: three different ideas");
            auto oFeel = o2; oFeel.maxBars = 4; oFeel.phraseModel = nullptr;
            auto withFeel = AiDrummer::generate (model, rhythm, 4, 2, oFeel, err);
            oFeel.feel = false;
            auto noFeel = AiDrummer::generate (model, rhythm, 4, 2, oFeel, err);
            bool velOk = withFeel.has_value();
            if (withFeel) for (int l = 0; l < Lane::count; ++l) for (int k = 0; k < withFeel->length(); ++k)
                velOk = velOk && (withFeel->pattern[(size_t) l][(size_t) k] == 0 ? withFeel->velAt (l, k) == 0 : (withFeel->vel[(size_t) l].empty() || withFeel->velAt (l, k) > 0));
            bool noneKept = noFeel.has_value();
            if (noFeel) for (int l = 0; l < Lane::count; ++l) noneKept = noneKept && noFeel->vel[(size_t) l].empty() && noFeel->feel[(size_t) l].empty();
            CHECK (velOk && noneKept, "ai drummer 2.4.6: FEEL keeps the model's loudness on each hit (and only on hits); off, the part is on the grid");
            auto oStyle = oFeel; oStyle.style = "Rock"; oStyle.styleWeight = 50.0f; oStyle.takes = 6;
            auto oAny = oStyle; oAny.style = {};
            auto rock = AiDrummer::generate (model, rhythm, 4, 2, oStyle, err), any = AiDrummer::generate (model, rhythm, 4, 2, oAny, err);
            const float mRock = rock ? AiDrummer::styleMatch (*rock, "Rock", 4, 4) : 0, mAny = any ? AiDrummer::styleMatch (*any, "Rock", 4, 4) : 1;
            CHECK (rock && any && mRock >= mAny && mRock > 0, "ai drummer 2.4.6: STYLE picks the takes most like the genre (" + juce::String (mRock, 2) + " against " + juce::String (mAny, 2) + ")");
            // AI HUMANIZE: the part's hits get a person's loudness and feel, nothing else changes
            DrumPart hp = defaultDrums (4);
            juce::String he;
            const auto before = hp.pattern;
            const int hits = AiDrummer::humanizePart (human, hp, he);
            int want = 0; bool velSet = true;
            for (int l = 0; l < Lane::count; ++l) for (int k = 0; k < hp.length(); ++k) if (hp.pattern[(size_t) l][(size_t) k]) { ++want; velSet = velSet && hp.velAt (l, k) > 0; }
            DrumPart trip = defaultDrums (4); setGridRes (trip, 3);
            juce::String te;
            CHECK (hits == want && hits > 0 && velSet && hp.pattern == before && AiDrummer::humanizePart (human, trip, te) == 0 && te.isNotEmpty()
                       && AiDrummer::humanizePart (model, hp, te) == 0,
                   "ai drummer 2.4.6: AI HUMANIZE plays every hit (" + juce::String (hits) + ") with its own loudness and feel; 16ths only; needs the Humanize model");
        }
        dir.deleteRecursively(); dir4.deleteRecursively(); dirH.deleteRecursively();

        {
            AiDrummer::Rhythm busy { std::vector<float> (32, 0.5f), std::vector<float> (32, 0.0f) };
            for (int s2 = 0; s2 < 32; s2 += 4) busy.strength[(size_t) s2] = 0.9f;   // accents on the beats
            busy.strength[6] = 0.95f;                                               // and one off the beat
            const auto acc = AiDrummer::accents (busy, 0.45f);
            bool beats = true; for (int s2 = 0; s2 < 32; s2 += 4) beats = beats && acc.strength[(size_t) s2] > 0;
            CHECK (acc.numNotes() == 11 && beats && acc.strength[6] > 0 && acc.strength[1] == 0,
                   "ai drummer: in a busy riff it follows the accents (" + juce::String (acc.numNotes()) + " of 32 notes kept)");
            AiDrummer::Rhythm sparse { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) };
            sparse.strength[0] = sparse.strength[6] = sparse.strength[11] = 0.4f;
            CHECK (AiDrummer::accents (sparse, 0.45f).numNotes() == 3, "ai drummer: a sparse riff is followed note for note");
        }
        // The real model, when it's installed here: the same groove as Magenta.js's own code.
        if (auto modelDir = juce::SystemStats::getEnvironmentVariable ("RF_AI_MODEL", {}); modelDir.isNotEmpty())
        {
            AiDrummer::Model real; juce::String e;
            const auto refDir = juce::File (__FILE__).getSiblingFile ("ai_reference");
            const auto tapsList = juce::JSON::parse (refDir.getChildFile ("taps.json"));
            const auto want = juce::JSON::parse (refDir.getChildFile ("magenta.json"));
            AiDrummer::Rhythm taps { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) };
            if (auto* a = tapsList.getArray()) for (auto& t : *a) { taps.strength[(size_t) (int) t[0]] = 1.0f; taps.offset[(size_t) (int) t[0]] = (float) (double) t[1]; }
            bool ok = real.load (juce::File (modelDir), e) && want.size() == 32 * 27;
            float worst = 0;
            if (ok)
            {
                const auto got = real.drumify (taps, -1, 1);
                for (int s2 = 0; s2 < 32 && ok; ++s2)
                    for (int d = 0; d < 9; ++d)
                    {
                        const auto& h = got[(size_t) s2][(size_t) d];
                        const float w[3] = { (float) (double) want[s2 * 27 + d], (float) (double) want[s2 * 27 + 9 + d], (float) (double) want[s2 * 27 + 18 + d] };
                        ok = ok && h.on == (w[0] > 0.5f);
                        worst = juce::jmax (worst, std::abs (h.velocity - w[1]), std::abs (h.offset - w[2]));
                    }
            }
            CHECK (ok && worst < 1.0e-4f, "ai drummer: the real model writes exactly what Magenta.js does (largest difference " + juce::String (worst, 7) + ") " + e);
        }
        std::vector<AiDrummer::GrooveStep> g (16);
        g[0][AiDrummer::Drum::kick] = { true, 0.9f, 0 };
        g[4][AiDrummer::Drum::snare] = { true, 0.6f, 0 };
        g[5][AiDrummer::Drum::snare] = { true, 0.2f, 0 };
        g[2][AiDrummer::Drum::closedHat] = { true, 0.5f, 0 };
        g[2][AiDrummer::Drum::openHat] = { true, 0.5f, 0 };
        g[8][AiDrummer::Drum::midTom] = { true, 0.5f, 0 };
        const auto part = AiDrummer::toPart (g, 4, 1);
        CHECK (part.pattern[Lane::kick][0] == Step::accent && part.pattern[Lane::snare][4] == Step::hit && part.pattern[Lane::snare][5] == Step::ghost
               && part.pattern[Lane::ohh][2] == Step::hit && part.pattern[Lane::chh][2] == Step::off && part.pattern[Lane::tom2][8] == Step::hit,
               "ai drummer: the groove becomes a pattern (accents, ghost notes, toms, one hi-hat at a time)");
        {   // ---- 2.4.6 rules: FEEL in the part, METAL, LOCK, swing from playing, song sections
            auto gf = g;
            gf[0][AiDrummer::Drum::kick].offset = -0.5f;   // GrooVAE: half a half-step late
            gf[4][AiDrummer::Drum::snare].offset = 0.2f;   // a touch early
            const auto fp = AiDrummer::toPart (gf, 4, 1, 4, true);
            CHECK (std::abs (fp.feelAt (Lane::kick, 0) - 0.25) < 0.01 && std::abs (fp.feelAt (Lane::snare, 4) + 0.1) < 0.01 && fp.velAt (Lane::kick, 0) == 114 && fp.feelAt (Lane::chh, 0) == 0,
                   "ai drummer 2.4.6: the model's timing becomes each hit's feel (" + juce::String (fp.feelAt (Lane::kick, 0), 3) + " of a step late)");
            // saved, and played: in song MIDI the kick sits a quarter of a step late
            Project fpj;
            fpj.riffs.push_back (fpj.makeRiff ("Feel"));
            fpj.riffs[0].drums = fp;
            fpj.riffs[0].drums.crashOnStart = false; fpj.riffs[0].drums.songFills = false;
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_feel_test.riffforge");
            juce::String fe; Project fb;
            const bool saved = saveProjectFile (fpj, file, fe) && loadProjectFile (fb, file, fe);
            file.deleteFile();
            fpj.song = { { fpj.riffs[0].id, 1 } };
            const auto mf = SongMidi::drums (fpj, fpj.songSegments());
            double firstKick = -1;
            const int kickNote = KitLaneMap().noteFor (Lane::kick, 0, 0);
            for (int t = 0; t < mf.getNumTracks() && firstKick < 0; ++t)
                for (int i = 0; i < mf.getTrack (t)->getNumEvents(); ++i)
                    if (const auto& m = mf.getTrack (t)->getEventPointer (i)->message; m.isNoteOn() && m.getNoteNumber() == kickNote) { firstKick = m.getTimeStamp(); break; }
            const double stepTicks = mf.getTimeFormat() / 4.0;
            auto moved = fp; setGridRes (moved, 3);
            CHECK (saved && fb.riffs[0].drums.feel == fp.feel && std::abs (firstKick - 0.25 * stepTicks) < 1.5 && ! moved.hasFeel(),
                   "ai drummer 2.4.6: feel is saved and played (first kick at " + juce::String (firstKick, 1) + " ticks); a new grid takes it off " + fe);

            AiDrummer::Rhythm chug { std::vector<float> (16, 0.0f), std::vector<float> (16, 0.0f) };
            for (int k : { 0, 1, 2, 3, 6, 7, 10, 11 }) chug.strength[(size_t) k] = 0.6f;
            DrumPart mp = defaultDrums (4);
            AiDrummer::applyMetal (mp, chug, AiDrummer::Options::Metal::chugs, 4, {});
            bool kicksOnChugs = true;
            for (int k = 0; k < 16; ++k) kicksOnChugs = kicksOnChugs && ((mp.pattern[Lane::kick][(size_t) k] != 0) == (chug.strength[(size_t) k] > 0 || (k % 4 == 0 && defaultDrums (4).pattern[Lane::kick][(size_t) k] != 0)));
            DrumPart gp = defaultDrums (4), bp = defaultDrums (4);
            AiDrummer::applyMetal (gp, chug, AiDrummer::Options::Metal::gallop, 4, {});
            AiDrummer::applyMetal (bp, chug, AiDrummer::Options::Metal::blast, 4, {});
            CHECK (kicksOnChugs && mp.pattern[Lane::snare][4] && mp.pattern[Lane::snare][12]
                       && gp.pattern[Lane::kick][0] && ! gp.pattern[Lane::kick][1] && gp.pattern[Lane::kick][2] && gp.pattern[Lane::kick][3]
                       && bp.pattern[Lane::kick][0] && bp.pattern[Lane::snare][1] && ! bp.pattern[Lane::snare][0] && bp.pattern[Lane::crash][0],
                   "ai drummer 2.4.6: METAL: double kick on the chugs, a gallop, a blast beat (backbeat kept)");
            DrumPart fresh = defaultDrums (4), old = defaultDrums (4);
            for (auto& l : old.pattern) std::fill (l.begin(), l.end(), (uint8_t) 0);
            old.pattern[Lane::kick][5] = Step::accent;
            std::array<bool, Lane::count> lock {}; lock[Lane::kick] = true;
            const auto snareBefore = fresh.pattern[Lane::snare];
            AiDrummer::keepLocked (fresh, old, lock);
            CHECK (fresh.pattern[Lane::kick][5] == Step::accent && fresh.pattern[Lane::kick][0] == 0 && fresh.pattern[Lane::snare] == snareBefore,
                   "ai drummer 2.4.6: LOCK keeps the locked drums as they were and the rest as written");
            AiDrummer::Rhythm swung { std::vector<float> (32, 0.0f), std::vector<float> (32, 0.0f) }, straight = swung, shuffle = swung;
            for (int k = 0; k < 32; ++k) { swung.strength[(size_t) k] = straight.strength[(size_t) k] = 0.6f; swung.offset[(size_t) k] = k % 2 ? 0.2f : 0.0f; }
            for (int k = 0; k < 32; k += 4) { shuffle.strength[(size_t) k] = 0.6f; shuffle.strength[(size_t) k + 3] = 0.6f; shuffle.offset[(size_t) k + 3] = -0.33f; }
            const auto s16 = AiDrummer::measureSwing (swung), s0 = AiDrummer::measureSwing (straight), s8 = AiDrummer::measureSwing (shuffle);
            CHECK (s16.unit == 16 && std::abs (s16.swing - 0.6f) < 0.06f && s0.swing == 0 && s8.unit == 8 && s8.swing > 0.9f,
                   "ai drummer 2.4.6: swing from the playing (16ths " + juce::String (s16.swing, 2) + ", straight " + juce::String (s0.swing, 2) + ", shuffle " + juce::String (s8.swing, 2) + ")");
            DrumPart chorus = defaultDrums (4), verse = defaultDrums (4);
            AiDrummer::applySection (chorus, AiDrummer::sectionFor ("Chorus 2"));
            AiDrummer::applySection (verse, AiDrummer::sectionFor ("Verse"));
            const bool onRide = std::any_of (chorus.pattern[Lane::ride].begin(), chorus.pattern[Lane::ride].end(), [] (uint8_t v) { return v != 0; })
                             && std::none_of (chorus.pattern[Lane::chh].begin(), chorus.pattern[Lane::chh].end(), [] (uint8_t v) { return v != 0; });
            CHECK (onRide && chorus.intensity > verse.intensity && verse.intensity < 0.5f && chorus.songFills && verse.songFills
                       && AiDrummer::sectionFor ("Pre-chorus") == AiDrummer::Section::normal && AiDrummer::sectionFor ("Guitar solo") == AiDrummer::Section::big,
                   "ai drummer 2.4.6: WHOLE SONG: a bigger chorus on the ride, calmer verses, fills into the next riff");
            AiDrummer::Library::setFolderForTesting (juce::File ("/tmp/rf_models/a"));
            CHECK (AiDrummer::Library::folder (AiDrummer::Library::drumify4).getFileName() == "a-tap2drum_4bar" && AiDrummer::Library::files (AiDrummer::Library::humanizer).size() == 6
                       && AiDrummer::Library::sourceUrl (AiDrummer::Library::humanizer).endsWith ("/groovae_2bar_humanize") && ! AiDrummer::Library::isInstalled (AiDrummer::Library::drumify4),
                   "ai drummer 2.4.6: the two optional models have their own folders and checked files");
            AiDrummer::Library::setFolderForTesting ({});
        }
    }

    // ------------------------------------------------------------------ 2.0: Virtual Bassist
    {
        int sn = 0, sr2 = 0, pn = 0, pr = 0, on = 0, orr = 0;
        for (float drive : { 0.0f, 12.0f })
            for (int seed = 1; seed <= 3; ++seed)
            {
                auto a = bassHearing (testSingleNotes(), drive, false, nullptr, seed); sr2 += a[1]; sn += a[2];
                auto b = bassHearing (testPowerChords(), drive, true, nullptr, seed); pr += b[0]; pn += b[2];
                auto c = bassHearing (testOpenChords(), drive, true, nullptr, seed); orr += c[0]; on += c[2];
            }
        CHECK (sr2 * 100 >= sn * 98, "bassist: hears single notes, clean and distorted (" + juce::String (sr2) + " of " + juce::String (sn) + " exactly right)");
        CHECK (pr * 100 >= pn * 95, "bassist: hears power chords' roots (" + juce::String (pr) + " of " + juce::String (pn) + ")");
        CHECK (orr * 100 >= on * 90, "bassist: hears open chords' roots, drop D too (" + juce::String (orr) + " of " + juce::String (on) + ")");
        {
            std::vector<float> quiet (48000, 0.0f);
            CHECK (Bassist::lowestPitch (quiet.data(), (int) quiet.size(), 48000) == 0, "bassist: hears no pitch in silence");
        }

        // Writing: every style, from the E minor single-note riff and from the power chords.
        const double sr = 48000, step = 60.0 / 110 / 4;
        const auto heardSingle = Bassist::hear (makeGuitarRiff (testSingleNotes(), sr, step, 32, 4.0f), sr, step, 32);
        const auto heardChords = Bassist::hear (makeGuitarRiff (testPowerChords(), sr, step, 32, 4.0f), sr, step, 32);
        juce::String err;
        bool allOk = true;
        juce::String sizes;
        for (auto& st : Bassist::styles())
            for (auto* heard : { &heardSingle, &heardChords })
            {
                Bassist::Options o; o.style = st.style;
                auto part = Bassist::write (*heard, 4, 2, o, err);
                bool ok = part && part->bars == 2 && part->length() == 32 && ! part->notes.empty() && part->style == st.name;
                for (size_t k = 0; ok && k < part->notes.size(); ++k)
                {
                    const auto& n = part->notes[k];
                    ok = n.step >= 0 && n.step + n.length <= 32 && n.length >= 1 && n.pitch >= 28 && n.pitch <= 28 + 36
                         && (k == 0 || n.step >= part->notes[k - 1].step + part->notes[k - 1].length);   // one note at a time
                }
                allOk = allOk && ok;
                if (heard == &heardChords && part) sizes << st.name << " " << (int) part->notes.size() << "  ";
            }
        CHECK (allOk, "bassist: every style writes a playable line: in range, one note at a time (" + sizes + ")");
        {
            Bassist::Options o; o.style = Bassist::Style::followRiff;
            auto part = Bassist::write (heardChords, 4, 2, o, err);
            // E5 G5 A5 C5 D5 B5 F#5 E5 on steps 0, 4 ... 28: the bass doubles the roots an octave down: E1 G1 A1 C2 D2 B1 F#1 E1
            const int want[] = { 28, 31, 33, 36, 38, 35, 30, 28 };
            bool same = part && part->notes.size() == 8;
            for (int k = 0; same && k < 8; ++k) same = part->notes[(size_t) k].step == k * 4 && part->notes[(size_t) k].pitch == want[k];
            CHECK (same, "bassist: Follow the riff doubles the riff's roots an octave down, on its rhythm");
            o.style = Bassist::Style::rootEighths;
            auto eighths = Bassist::write (heardChords, 4, 2, o, err);
            bool driving = eighths && eighths->notes.size() == 16;
            for (int k = 0; driving && k < 16; ++k) driving = eighths->notes[(size_t) k].step == k * 2 && eighths->notes[(size_t) k].pitch % 12 == want[k / 2] % 12;
            CHECK (driving, "bassist: Root eighths plays 8th notes on each chord's root");
            DrumPart drums; drums.bars = 1;
            for (auto& lane : drums.pattern) lane.assign (16, Step::off);
            drums.pattern[Lane::kick][0] = drums.pattern[Lane::kick][7] = drums.pattern[Lane::kick][10] = Step::hit;
            o.style = Bassist::Style::lockToKick; o.drums = &drums;
            auto locked = Bassist::write (heardChords, 4, 2, o, err);
            bool onKicks = locked && ! locked->notes.empty();
            for (auto& n : locked->notes) onKicks = onKicks && (n.step % 16 == 0 || n.step % 16 == 7 || n.step % 16 == 10);
            CHECK (onKicks, "bassist: Lock to the kick plays with the drum part's kicks");
            o = {}; o.lowest = 23;   // a 5-string
            auto five = Bassist::write (heardChords, 4, 2, o, err);
            CHECK (five && five->notes[0].pitch == 28 && five->notes[6].pitch == 30, "bassist: a 5-string keeps the same notes where they fit");
            CHECK (! Bassist::write ({}, 4, 2, o, err) && err.isNotEmpty(), "bassist: says so when there's nothing to listen to");
        }
        // Playing: a known line through the built-in bass, each note's pitch measured in the render.
        {
            Basses::setFolderForTesting (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_bass_test"));
            juce::String e;
            const auto file = Basses::builtInFile (e);
            BassPlayer bp;
            CHECK (file.existsAsFile() && bp.load (file, Basses::builtIn(), e) && bp.numRegions() == 140,
                   "bassist: the built-in bass is written out and loads (" + juce::String (bp.numRegions()) + " regions) " + e);
            Project p = Project::createDefault();
            auto& r = p.riffs.front();
            r.bars = 2; r.bpm = 100; r.beatsPerBar = 4;
            r.drums.enabled = false;
            r.bass.enabled = true; r.bass.bars = 2; r.bass.stepsPerBar = 16;
            const int pitches[] = { 28, 31, 33, 35, 36, 38, 40, 43 };   // E1 G1 A1 B1 C2 D2 E2 G2
            for (int k = 0; k < 8; ++k) r.bass.notes.push_back ({ k * 4, 4, pitches[k], 100 });
            p.song = { SongBlock { r.id, 1 } };
            juce::AudioBuffer<float> out;
            const bool ok = renderOffline (p, p.songSegments(), -3, 48000, out);
            const double stepSec = 60.0 / 100 / 4;
            int right = 0; juce::String heard;
            for (int k = 0; ok && k < 8; ++k)
            {
                const int a = (int) ((k * 4 * stepSec + 0.08) * 48000), b = (int) ((k * 4 * stepSec + 0.5) * 48000);
                std::vector<float> mono ((size_t) (b - a));
                for (int i = a; i < b; ++i) mono[(size_t) (i - a)] = 0.5f * (out.getSample (0, i) + out.getSample (1, i));
                const float hz = Bassist::lowestPitch (mono.data(), (int) mono.size(), 48000, 25.0f, 200.0f);
                const int got = hz > 0 ? (int) std::lround (69 + 12 * std::log2 (hz / 440.0)) : 0;
                right += got == pitches[k];
                heard << Bassist::noteName (got) << " ";
            }
            CHECK (ok && right == 8, "bassist: the bass plays each note at its pitch (" + heard + ")");
            CHECK (out.getMagnitude (0, out.getNumSamples()) > 0.05f && out.getMagnitude (0, out.getNumSamples()) < 1.0f,
                   "bassist: at a sensible level (peak " + juce::String (out.getMagnitude (0, out.getNumSamples()), 2) + ")");
            juce::AudioBuffer<float> muted, drumsOnly;
            r.bassMute = true;
            renderOffline (p, p.songSegments(), -1, 48000, muted);
            r.bassMute = false; r.drums.enabled = true;
            renderOffline (p, p.songSegments(), -2, 48000, drumsOnly);
            CHECK (muted.getMagnitude (0, muted.getNumSamples()) < 1.0e-4f, "bassist: mute silences the bass");
            // the drum stem has no bass in it: compare with drums alone
            Project q = p; q.riffs.front().bass.enabled = false;
            juce::AudioBuffer<float> drumsNoBass;
            renderOffline (q, q.songSegments(), -2, 48000, drumsNoBass);
            float diff = 0;
            for (int i = 0; i < juce::jmin (drumsOnly.getNumSamples(), drumsNoBass.getNumSamples()); ++i) diff = juce::jmax (diff, std::abs (drumsOnly.getSample (0, i) - drumsNoBass.getSample (0, i)));
            CHECK (diff < 1.0e-4f, "bassist: the bass isn't in the drum stem");
            // saved with the song
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_bass_song.riffforge");
            p.bassInstrument = "Black And Blue Basses"; r.bassVolume = 0.55f; r.bassSolo = true; r.bass.style = "Groove";
            Project back; juce::String e2;
            CHECK (saveProjectFile (p, f, e2) && loadProjectFile (back, f, e2) && back.bassInstrument == "Black And Blue Basses"
                   && back.riffs.front().bass.notes == r.bass.notes && back.riffs.front().bass.style == "Groove" && back.riffs.front().bass.bars == 2
                   && std::abs (back.riffs.front().bassVolume - 0.55f) < 0.001f && back.riffs.front().bassSolo,
                   "bassist: the bass part, its lane and the song's bass are saved with the song " + e2);
            f.deleteFile();
            Project old = Project::createDefault();
            CHECK (! old.riffs.front().bass.enabled && old.bassInstrument == "Growlybass Lite", "bassist: new songs (and older ones) start without a bass part, on Growlybass Lite");
            Basses::builtIn();
            juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_bass_test").deleteRecursively();
            Basses::setFolderForTesting ({});
        }
        {
            Riff r;
            r.names = { "Rhythm", "Bass" };
            CHECK (! Bassist::isBassLayer (r, 0) && Bassist::isBassLayer (r, 1), "bassist: \"all layers\" leaves out a layer that's a bass already");
        }
    }

    // 2.3: RiffWorks songs (.rws) open as RiffForge songs
    {
        {
            auto k = RiffWorks::readKeys ("\".app.currentsongname\":\"My \\\"Song\\\"\"\r\n\".riff1.transport.tempo\":180000\r\n\".riff1.layer0.mute\":\"on\"\r\nnot a key\n");
            CHECK (k[".riff1.transport.tempo"] == "180000" && k[".riff1.layer0.mute"] == "on" && k.size() == 3, "riffworks: song and riff files are read as \"key\":value lines");
            CHECK (RiffWorks::layerName ("Guitar_Rhythm.png") == "Rhythm Guitar" && RiffWorks::layerName ("Bass.png") == "Bass", "riffworks: layers are named from RiffWorks' layer icons");
            CHECK (RiffWorks::matchPattern ("Drummerheads.BrandNu-MetalII", "ghost notes too", 4) == "rf:metal"
                   && RiffWorks::matchPattern ("DrumsOnDemand.HabaneroGroove", "Chorus B", 4) == "rf:hard-rock"
                   && RiffWorks::matchPattern ("DrumsOnDemand.HabaneroGroove", "Verse B", 4) == "rf:rock"
                   && RiffWorks::matchPattern ("Somebody.JazzBrushes", "A", 3) == "rf:jazz-waltz"
                   && RiffWorks::matchPattern ("DrumsOnDemand.HeavyCoreToo", "Verse", 4) == "rf:metal"
                   && RiffWorks::matchPattern ("SubmersibleMusic.LonnieWilson-Basic", "A", 4) == "rf:country-train"
                   && RiffWorks::matchPattern ("DrumsOnDemand.SnappyShuffle", "A", 4) == "rf:blues-shuffle"
                   && RiffWorks::matchPattern ("SubmersibleMusic.MattSorum-Snakefoot", "Verse", 4) == "rf:hard-rock"
                   && RiffWorks::matchPattern ("SubmersibleMusic.MattSorum-MetalHead", "170bpm-B", 4) == "rf:metal"
                   && RiffWorks::matchPattern ("DiscreteDrums.HalfTrip", "A", 4) == "rf:half-time-metal",
                   "riffworks: InstantDrummer's drummer and part pick a RiffForge pattern in the same style");
            for (auto id : { "rf:metal", "rf:hard-rock", "rf:rock", "rf:jazz-waltz", "rf:half-time-metal", "rf:blues-shuffle", "rf:country-train", "rf:pop-waltz", "rf:bossa-nova" })
                if (! DrumPatterns::get().find (id)) CHECK (false, juce::String ("riffworks: matched pattern exists: ") + id);
        }

        // A made-up RiffWorks song, built the way RiffWorks lays one out.
        struct RwSong
        {
            std::map<juce::String, juce::String> text;
            std::map<juce::String, juce::MemoryBlock> data;
            juce::MemoryBlock zip() const
            {
                juce::ZipFile::Builder b;
                for (auto& [name, t] : text) b.addEntry (new juce::MemoryInputStream (t.toRawUTF8(), t.getNumBytesAsUTF8(), true), 0, name, juce::Time::getCurrentTime());
                for (auto& [name, d] : data) b.addEntry (new juce::MemoryInputStream (d, true), 0, name, juce::Time::getCurrentTime());
                juce::MemoryOutputStream out;
                b.writeToStream (out, nullptr);
                return out.getMemoryBlock();
            }
        };
        auto int16Stereo = [] (const std::function<float (int, int)>& fn, int frames)
        {
            juce::MemoryOutputStream o;
            for (int i = 0; i < frames; ++i) for (int c = 0; c < 2; ++c) o.writeShort ((short) juce::jlimit (-32767, 32767, (int) std::lround (fn (i, c) * 32767.0f)));
            return o.getMemoryBlock();
        };
        auto floatStereo = [] (const std::function<float (int, int)>& fn, int frames)
        {
            juce::MemoryOutputStream o;
            for (int i = 0; i < frames; ++i) for (int c = 0; c < 2; ++c) o.writeFloat (fn (i, c));
            return o.getMemoryBlock();
        };
        auto riffText = [] (const juce::String& id, int bpm, int bars, int beats, const juce::String& rest)
        {
            const juce::String p = "\"." + id + ".";
            return p + "title\":\"" + id + "\"\r\n" + p + "transport.tempo\":" + juce::String (bpm * 1000) + "\r\n" + p + "transport.length\":" + juce::String (bars) + "\r\n"
                 + p + "transport.samplerate\":44100\r\n" + p + "transport.timesignumerator\":" + juce::String (beats) + "\r\n" + p + "transport.timesigdenominator\":4\r\n"
                 + p + "riffgain.riffgain\":1.000000\r\n" + rest.replace ("@", p);
        };
        constexpr double sr = 44100;
        // 2.4.3: layers keep their RiffWorks names ("Acoustic L", or their take's, "take011"), in slot order
        {
            RwSong s;
            const int len = (int) std::llround (1 * 4 * 60.0 / 120.0 * sr);
            juce::String layers;
            for (int k : { 2, 5, 18, 20 })
            {
                s.data["riffs/riffN/n" + juce::String (k) + ".psi"] = int16Stereo ([k] (int i, int) { return 0.1f * std::sin (i * 0.01f * (float) k); }, len);
                layers << "@recorder.layer" << k << ".fullpath\":\"riffs/riffN/n" << k << ".psi\"\r\n@layer" << k << ".icon\":\"Guitar_Rhythm.png\"\r\n";
            }
            layers << "@layer2.title\":\"Chords L\"\r\n@layer5.title\":\"Chords R\"\r\n@layer18.title\":\"take011\"\r\n@layer20.title\":\"Chords L\"\r\n";
            s.text["riffs/riffN/riffN.rif"] = riffText ("riffN", 120, 1, 4, layers);
            s.text["song.sng"] = "\".app.currentsongname\":\"Names\"\r\n\".app.lb.rs.edit0.riff\":\"riffN\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":"
                + juce::String (len) + "\r\n\".app.lb.rs.edit0.offset\":0\r\n";
            const auto mb = s.zip();
            juce::MemoryInputStream in (mb, false);
            juce::String err;
            auto im = RiffWorks::importSong (in, "Names.rws", err);
            const auto names = im && ! im->project.riffs.empty() ? im->project.riffs[0].names : std::vector<juce::String>();
            const std::vector<juce::String> expected { "Chords L", "Chords R", "take011", "Chords L 2" };
            juce::StringArray got;
            for (auto& n : names) got.add (n);
            CHECK (names == expected, "riffworks: layers keep their RiffWorks names, in slot order (" + got.joinIntoString (", ") + ")");
            CHECK (im && im->project.importedFrom["app"].toString() == "RiffWorks" && im->project.importedFrom["file"].toString() == "Names.rws",
                   "riffworks 2.4.5: an imported song is marked as imported from RiffWorks, with the file's name");
            {   // ...with its report card (no file names), kept through a save
                const auto rep = im ? im->project.importedFrom["report"] : juce::var();
                const auto g = rep["grade"];
                bool saved = false;
                if (im)
                {
                    const auto f = juce::File::createTempFile (".riffforge");
                    Project back; juce::String e;
                    saved = saveProjectFile (im->project, f, e) && loadProjectFile (back, f, e)
                            && back.importedFrom["report"]["grade"]["letter"].toString() == g["letter"].toString()
                            && back.importedFrom["report"]["riffRows"].size() == rep["riffRows"].size();
                    f.deleteFile();
                }
                RiffWorks::Import fake;
                fake.notes.add ("Song layers aren't imported.");
                fake.notes.add ("The song's export, C:\\Music\\Song.wav, wasn't used.");
                fake.notes.add ("Couldn't read take011.wav");
                const auto fakeNotes = RiffWorks::reportVar (fake)["notes"];
                CHECK (im && g["letter"].toString().isNotEmpty() && (int) g["percent"] > 0 && rep["riffRows"].size() == (int) im->riffInfo.size()
                           && rep["riffRows"][0]["meter"].toString().contains ("/") && rep.hasProperty ("drums") && saved
                           && fakeNotes.size() == 1 && ! juce::JSON::toString (rep).contains ("Names.rws"),
                       "riffworks 2.4.5: the import report card is kept with the song (grade, riffs, drums, notes) and survives a save; notes naming files are left out");
            }
        }
        // 2.4.5: RiffWorks' riff gain comes across as RIFF GAIN, and the riff sounds the same as before
        {
            RwSong s;
            const int len = (int) std::llround (1 * 4 * 60.0 / 120.0 * sr);
            s.data["riffs/riffG/g0.psi"] = int16Stereo ([] (int i, int) { return 0.9f * std::sin (i * 0.02f); }, len);
            s.text["riffs/riffG/riffG.rif"] = riffText ("riffG", 120, 1, 4, "@recorder.layer0.fullpath\":\"riffs/riffG/g0.psi\"\r\n@layer0.gain.gain\":0.800000\r\n")
                                                  .replace ("riffgain\":1.000000", "riffgain\":0.500000");
            s.text["song.sng"] = "\".app.currentsongname\":\"Gain\"\r\n\".app.lb.rs.edit0.riff\":\"riffG\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":"
                + juce::String (len) + "\r\n\".app.lb.rs.edit0.offset\":0\r\n";
            const auto mb = s.zip();
            juce::MemoryInputStream in (mb, false);
            juce::String err;
            auto im = RiffWorks::importSong (in, "Gain.rws", err);
            CHECK (im && im->project.riffs.size() == 1, "riffworks: a riff with a riff gain imports (" + err + ")");
            if (im && im->project.riffs.size() == 1)
            {
                const auto& r = im->project.riffs[0];
                const float level = r.gain * r.mix[0].volume;   // what plays, whatever the balancing did
                juce::AudioBuffer<float> out, flat;
                renderOffline (im->project, im->project.songSegments(), -1, sr, out);
                auto q = im->project; q.riffs[0].mix[0].volume = level; q.riffs[0].gain = 1.0f;
                renderOffline (q, q.songSegments(), -1, sr, flat);
                CHECK (std::abs (r.gain - 0.5f) < 1e-4f, "riffworks: the riff gain comes across as RIFF GAIN (" + juce::String (r.gain, 3) + ")");
                CHECK (std::abs (out.getRMSLevel (0, 0, len) - flat.getRMSLevel (0, 0, len)) < 1e-4f * juce::jmax (1e-3f, flat.getRMSLevel (0, 0, len)),
                       "riffworks: with RIFF GAIN the riff plays as loud as with it folded into its layers");
            }
        }
        // 2.4.0: a fractional tempo comes across exactly, so the riff loops as long as its audio
        {
            RwSong s;
            const int len = (int) std::llround (2 * 4 * 60.0 / 117.5 * sr);   // 2 bars of 4 at 117.5
            s.data["riffs/riffF/f0.psi"] = int16Stereo ([] (int i, int) { return 0.2f * std::sin (i * 0.02f); }, len);
            s.text["riffs/riffF/riffF.rif"] = riffText ("riffF", 120, 2, 4, "@recorder.layer0.fullpath\":\"riffs/riffF/f0.psi\"\r\n").replace ("tempo\":120000", "tempo\":117500");
            s.text["song.sng"] = "\".app.currentsongname\":\"Frac\"\r\n\".app.lb.rs.edit0.riff\":\"riffF\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":"
                + juce::String (len) + "\r\n\".app.lb.rs.edit0.offset\":0\r\n\"productversion\":\"2.6.7\"\r\n";
            const auto mb = s.zip();
            juce::MemoryInputStream in (mb, false);
            juce::String err;
            auto im = RiffWorks::importSong (in, "Frac.rws", err);
            CHECK (im.has_value() && im->project.riffs.size() == 1, "riffworks: a song at 117.5 BPM imports (" + err + ")");
            if (im && im->project.riffs.size() == 1)
            {
                const auto& r = im->project.riffs[0];
                CHECK (r.bpm == 117.5, "riffworks: a fractional tempo comes across exactly (" + Project::bpmText (r.bpm) + ")");
                CHECK (std::abs (im->project.riffSeconds (r) * sr - len) < 1.0, "riffworks: the riff is exactly as long as its audio at 117.5 BPM");
                bool warned = false;
                for (auto& n : im->notes) warned = warned || n.contains ("loop slightly off");
                CHECK (! warned, "riffworks: no 'may loop slightly off' note for a tempo that came across exactly");
                CHECK (im->riffInfo.size() == 1 && im->riffInfo[0].rwBpm == 117.5 && im->riffInfo[0].layers == 1 && im->riffInfo[0].rwMeter == "4/4"
                       && im->riffInfo[0].drums == RiffWorks::Import::Drums::off && im->songMap.size() == 1,
                       "import summary: a riff with no drums, its layer and tempo");
                CHECK (! im->exportChosen && ! im->exportRejected && im->exportsTried.isEmpty(), "import summary: no export chosen or found");
            }
            {   // 2.4.1: WavPack takes (RiffWorks 2.6.1 saved them as .wv), stereo and mono, read sample for sample.
                // Tests/wavpack: 0.25 s of sine, made with WavPack 5.7.0 (left 0.25, right 0.125; mono = the left)
                const auto dir = juce::File (__FILE__).getSiblingFile ("wavpack");
                juce::MemoryBlock st, mo;
                const bool have = dir.getChildFile ("sine_stereo.wv").loadFileAsData (st) && dir.getChildFile ("sine_mono.wv").loadFileAsData (mo);
                RwSong w;
                w.data["riffs/riffV/v0.wv"] = st;
                w.data["riffs/riffV/v1.wv"] = mo;
                w.text["riffs/riffV/riffV.rif"] = riffText ("riffV", 240, 1, 1, "@recorder.layer0.fullpath\":\"riffs/riffV/v0.wv\"\r\n@recorder.layer1.fullpath\":\"riffs/riffV/v1.wv\"\r\n");
                w.text["song.sng"] = "\".app.currentsongname\":\"Wv\"\r\n\".app.lb.rs.edit0.riff\":\"riffV\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":11025\r\n\".app.lb.rs.edit0.offset\":0\r\n";
                const auto wb = w.zip();
                juce::MemoryInputStream win (wb, false);
                auto wim = RiffWorks::importSong (win, "Wv.rws", err);
                bool exact = have && wim && wim->project.riffs.size() == 1 && wim->project.riffs[0].numTakes() == 2 && wim->takesMissing == 0;
                if (exact)
                {
                    auto& rv = wim->project.riffs[0];
                    for (int k = 0; k < 2 && exact; ++k)
                    {
                        const auto& a = wim->project.takes.at (rv.takes[(size_t) k]).audio;
                        exact = a != nullptr && a->getNumChannels() == 2 && a->getNumSamples() == 11025;
                        for (int i = 0; exact && i < 11025; ++i)
                        {
                            const float l = (float) std::lround (0.25 * std::sin (i * 0.0314) * 32767) / 32768.0f;
                            const float r = k == 0 ? (float) std::lround (0.125 * std::sin (i * 0.0314) * 32767) / 32768.0f : l;   // (mono: the same on both sides)
                            exact = std::abs (a->getSample (0, i) - l) < 1e-6f && std::abs (a->getSample (1, i) - r) < 1e-6f;
                        }
                    }
                }
                CHECK (exact, "riffworks: WavPack takes (stereo and mono) are read sample for sample");
            }
            {   // 2.4.1: a WavPack take (RiffWorks 2.6.1 saved them as .wv) that's damaged is reported, not a crash
                RwSong w;
                juce::MemoryOutputStream bad;
                bad.write ("wvpk", 4);
                for (int i = 0; i < 400; ++i) bad.writeByte ((char) (i * 37));
                w.data["riffs/riffW/w0.wv"] = bad.getMemoryBlock();
                w.text["riffs/riffW/riffW.rif"] = riffText ("riffW", 120, 2, 4, "@recorder.layer0.fullpath\":\"riffs/riffW/w0.wv\"\r\n");
                w.text["song.sng"] = "\".app.currentsongname\":\"Wv\"\r\n\".app.lb.rs.edit0.riff\":\"riffW\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":176400\r\n\".app.lb.rs.edit0.offset\":0\r\n";
                const auto wb = w.zip();
                juce::MemoryInputStream win (wb, false);
                auto wim = RiffWorks::importSong (win, "Wv.rws", err);
                bool said = false;
                for (auto& n : (wim ? wim->notes : juce::StringArray())) said = said || n.contains ("w0.wv");
                bool logged = false;
                for (auto& l : (wim ? wim->log : juce::StringArray())) logged = logged || l.contains ("WavPack");
                CHECK (wim && wim->takesMissing == 1 && said && logged, "riffworks: a damaged WavPack take is reported (as WavPack), not a crash");
            }
            {   // an export chosen by hand that isn't this song (noise as long as it): read, said so, not used
                juce::AudioBuffer<float> noise (2, len + 2205);
                juce::Random rnd (7);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, 0.3f * (rnd.nextFloat() * 2 - 1));
                auto wrong = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_wrong_export.wav");
                juce::String werr; Export::write (noise, sr, wrong, Export::Format::wav16, werr);
                juce::MemoryInputStream in2 (mb, false);
                auto im2 = RiffWorks::importSong (in2, "Frac.rws", err, {}, wrong);
                CHECK (im2 && im2->exportChosen && im2->exportRejected && ! im2->usedExport && im2->songExport == wrong,
                       "import summary: an export chosen by hand that doesn't match is read, marked as not matching, and not used");
            }
        }
        {
            RwSong s;
            // riff A: 120 BPM, 2 bars of 4 (4 s): a quiet guitar hard left, and a muted float take loud enough to need baking in
            const int aLen = (int) (2 * 4 * 60.0 / 120 * sr);
            s.data["riffs/riffA/a0.psi"] = int16Stereo ([] (int i, int c) { return 0.25f * std::sin (i * 0.0314f) * (c == 0 ? 1.0f : 0.5f); }, aLen);
            s.data["riffs/riffA/a1.psf"] = floatStereo ([] (int i, int) { return 0.2f * std::sin (i * 0.05f); }, aLen);
            s.text["riffs/riffA/riffA.rif"] = riffText ("riffA", 120, 2, 4,
                "@recorder.layer0\":\"a0.psi\"\r\n@recorder.layer0.fullpath\":\"C:\\\\Users\\\\someone\\\\RiffWorks\\\\riffs\\\\riffA\\\\a0.psi\"\r\n"
                "@layer0.gain.gain\":0.500000\r\n@layer0.Panner.pan.pan\":-1.000000\r\n@layer0.icon\":\"Guitar_Rhythm.png\"\r\n@layer0.mute\":\"off\"\r\n"
                "@recorder.layer1\":\"a1.psf\"\r\n@recorder.layer1.fullpath\":\"riffs/riffA/a1.psf\"\r\n@layer1.gain.gain\":1.500000\r\n@layer1.mute\":\"on\"\r\n"
                "@drumbay.drummer.power\":\"on\"\r\n@drumbay.Drummer\":\"SubmersibleMusic.MattSorum-MetalHead\"\r\n@drumbay.Part\":\"Verse\"\r\n@drumbay.drummer.Intensity\":80.000000\r\n@drumbay.drummer.Gain\":0.750000\r\n");
            // riff B: 300 BPM, 66 bars of 1 (longer than RiffForge's 64-bar riffs), no drums
            const int bBar = (int) (60.0 / 300 * sr), bLen = 66 * bBar;
            s.data["riffs/riffB/b0.psi"] = int16Stereo ([bBar] (int i, int) { return (float) (i / bBar) / 100.0f; }, bLen);   // each bar a different level
            s.text["riffs/riffB/riffB.rif"] = riffText ("riffB", 300, 66, 1, "@recorder.layer0.fullpath\":\"riffs/riffB/b0.psi\"\r\n@drumbay.drummer.power\":\"off\"\r\n");
            s.text["riffs/TAPERIFF/TAPERIFF.rif"] = riffText ("TAPERIFF", 120, 960, 4, "");
            s.text["song.sng"] = "\".app.currentsongname\":\"Test Song\"\r\n\".app.lb.mastergain.mastergain\":1.000000\r\n"
                "\".app.lb.rs.edit0.riff\":\"riffA\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":" + juce::String (2 * aLen) + "\r\n\".app.lb.rs.edit0.offset\":0\r\n"
                "\".app.lb.rs.edit1.riff\":\"riffB\"\r\n\".app.lb.rs.edit1.start\":" + juce::String (2 * aLen) + "\r\n\".app.lb.rs.edit1.length\":" + juce::String (bLen) + "\r\n\".app.lb.rs.edit1.offset\":0\r\n"
                "\".app.lb.rs.edit2.riff\":\"riffA\"\r\n\".app.lb.rs.edit2.start\":" + juce::String (2 * aLen + bLen) + "\r\n\".app.lb.rs.edit2.length\":" + juce::String (aLen) + "\r\n\".app.lb.rs.edit2.offset\":0\r\n"
                "\"productversion\":\"2.6.7\"\r\n";
            const auto mb = s.zip();
            juce::MemoryInputStream in (mb, false);
            juce::String err;
            auto im = RiffWorks::importSong (in, "Test Song.rws", err);
            CHECK (im.has_value(), "riffworks: a song imports (" + err + ")");
            if (im)
            {
                auto& p = im->project;
                CHECK (p.name == "Test Song" && p.riffs.size() == 3 && im->riffs == 2, "riffworks: the song's riffs come across (a 66-bar riff as two riffs)");
                const auto& a = p.riffs[0];
                CHECK (a.name == "riffA" && a.bpm == 120 && a.bars == 2 && a.beatsPerBar == 4, "riffworks: a riff's tempo, length and time signature");
                CHECK (im->riffInfo.size() == p.riffs.size() && im->riffInfo[0].drums == RiffWorks::Import::Drums::pattern && im->riffInfo[0].pattern.isNotEmpty()
                       && im->riffInfo[0].drummer.isNotEmpty() && im->riffInfo[1].drums == RiffWorks::Import::Drums::off,
                       "import summary: InstantDrummer with no bounce is a stand-in pattern; drums off are off");
                CHECK (ImportSummary::drumsBadge (RiffWorks::Import::Drums::songExport) == "EXPORT" && ImportSummary::drumsBadge (RiffWorks::Import::Drums::pattern) == "PATTERN",
                       "import summary: drum badges");
                CHECK (im->bounceRiff.isEmpty() && im->takesTotal >= 3 && im->takesMissing == 0, "import summary: no bounce in the song, every take read");
                {
                    using D = RiffWorks::Import::Drums;
                    RiffWorks::Import g;
                    auto add = [&g] (D d, const char* meter, double bpm, double rwBpm, int beats)
                    { RiffWorks::Import::RiffInfo r; r.drums = d; r.rwMeter = meter; r.bpm = bpm; r.rwBpm = rwBpm; r.beats = beats; g.riffInfo.push_back (r); };
                    g.takesTotal = 10;
                    add (D::songExport, "4/4", 120, 120, 4); add (D::stems, "4/4", 120, 120, 4);
                    const auto perfect = g.grade();
                    CHECK (perfect.percent == 100 && perfect.letter == "A+", "import grade: every take, real drums, exact timing is 100% (A+)");
                    add (D::pattern, "7/8", 240, 120, 7); add (D::off, "4/4", 120, 120, 4);
                    g.takesMissing = 2;
                    const auto gr = g.grade();
                    // takes 80, drums (1 + 1 + 0.5) / 3 = 83, timing (1 + 1 + 0.9 + 1) / 4 = 98, no effects (100):
                    // 0.35*80 + 0.35*83 + 0.15*98 + 0.15*100 = 87
                    CHECK (gr.takes == 80 && gr.drums == 83 && gr.timing == 98 && gr.fx == 100 && gr.percent == 87 && gr.letter == "B",
                           "import grade: missing takes, a stand-in pattern and a 7/8 riff (" + juce::String (gr.percent) + "% " + gr.letter + ")");
                    RiffWorks::Import none; none.takesTotal = 4;
                    RiffWorks::Import::RiffInfo off; off.drums = D::off; none.riffInfo.push_back (off);
                    CHECK (none.grade().drums == 100, "import grade: a song with InstantDrummer off loses nothing for its drums");
                    none.fxEffects = 4; none.fxPoints = 3.4;   // (2.4.5: e.g. a delay read by the manual's names and a clamped setting)
                    CHECK (none.grade().fx == 85 && none.grade().percent == 98, "import grade: effects that didn't come across exactly cost a little (" + juce::String (none.grade().percent) + "%)");
                }
                CHECK (a.numLayers() == 2 && a.names[0] == "Rhythm Guitar" && a.names[1] == "Layer 2" && p.riffs[1].numLayers() == 1,
                       "riffworks: each riff gets its own layers, named from their icons");
                CHECK (a.mix[0].icon == "electric" && a.mix[1].icon.isEmpty(), "riffworks: layers keep the instrument of their icon");
                // (the whole song may be turned down for headroom, so volumes are checked against each other)
                CHECK (a.mix[0].volume > 0 && a.mix[0].volume <= 0.5f + 1e-4f && std::abs (a.mix[0].pan + 1.0f) < 1e-4f && ! a.mix[0].mute, "riffworks: a layer's volume and pan");
                CHECK (a.mix[1].mute && std::abs (a.mix[1].volume / a.mix[0].volume - 2.0f) < 1e-3f, "riffworks: a muted layer stays muted; past RiffForge's loudest volume, the level goes into the take");
                bool audioOk = a.takes[0].isNotEmpty() && a.takes[1].isNotEmpty();
                if (audioOk)
                {
                    auto& t0 = p.takes.at (a.takes[0]); auto& t1 = p.takes.at (a.takes[1]);
                    audioOk = t0.sampleRate == 44100 && t0.audio->getNumSamples() == aLen
                           && std::abs (t0.audio->getSample (0, 1000) - 0.25f * std::sin (1000 * 0.0314f)) < 1e-3f
                           && std::abs (t0.audio->getSample (1, 1000) - 0.125f * std::sin (1000 * 0.0314f)) < 1e-3f
                           && std::abs (t1.audio->getSample (0, 777) - 1.5f * 0.2f * std::sin (777 * 0.05f)) < 1e-4f;
                }
                CHECK (audioOk, "riffworks: 16-bit and 32-bit float takes read sample for sample (found by file name when the path is from another computer)");
                CHECK (a.drums.enabled && a.drums.patternId == "rf:metal" && std::abs (a.drums.intensity - (0.35f + 0.3f * 0.8f)) < 1e-4f && a.notes.contains ("MattSorum-MetalHead"),
                       "riffworks: InstantDrummer becomes a pattern in its style (a little harder for a high intensity), and the riff's notes say so");
                CHECK (a.drumVolume / a.mix[0].volume >= 1.1f * 0.75f / 0.5f - 1e-3f, "riffworks: the drums keep InstantDrummer's volume, at least (" + juce::String (a.drumVolume / a.mix[0].volume, 3) + "x the guitar's)");
                CHECK (im->log.joinIntoString ("\n").contains ("Levels: loudest riff"), "riffworks: the import checks the song's levels for headroom");
                CHECK (! p.riffs[1].drums.enabled && p.riffs[1].bars == 64 && p.riffs[2].bars == 2 && p.riffs[1].name == "riffB (1/2)", "riffworks: a riff past 64 bars is split");
                bool splitAudio = p.riffs[2].takes[0].isNotEmpty();
                if (splitAudio) splitAudio = std::abs (p.takes.at (p.riffs[2].takes[0]).audio->getSample (0, 10) - 0.64f) < 1e-3f;
                CHECK (splitAudio, "riffworks: the split riff's second part starts at bar 65 of the take");
                CHECK (p.song.size() == 4 && p.song[0].riffId == a.id && p.song[0].repeats == 2 && p.song[1].riffId == p.riffs[1].id && p.song[2].riffId == p.riffs[2].id && p.song[3].riffId == a.id,
                       "riffworks: the timeline becomes song blocks (a block twice a riff's length plays it twice)");
                CHECK (im->notes.joinIntoString (" ").contains ("split") && im->log.joinIntoString ("\n").contains ("RiffWorks version: 2.6.7"), "riffworks: what changed is noted, and the log has what was read");
                const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_rws_log");
                folder.deleteRecursively(); folder.createDirectory();
                RiffWorks::setLogFolderForTesting (folder);
                const auto logFile = RiffWorks::saveLog (*im, juce::File ("/x/Test Song.rws"), "2.3.0");
                CHECK (logFile.getFileName() == "RiffForge import log - Test Song.txt" && logFile.loadFileAsString().contains ("no audio from the song"), "riffworks: the import log saves as a text file");
                RiffWorks::setLogFolderForTesting ({});
                folder.deleteRecursively();
            }
            {
                // a riff exported on its own (.rwr): its .rif and takes, no song.sng; its path points into the song it came from
                RwSong r;
                r.data["g.psi"] = s.data["riffs/riffA/a0.psi"];
                r.text["My Riff.rif"] = riffText ("My Riff", 120, 2, 4, "@recorder.layer0\":\"g.psi\"\r\n@recorder.layer0.fullpath\":\"riffs/riff7/g.psi\"\r\n@layer0.gain.gain\":0.700000\r\n");
                const auto rb = r.zip();
                juce::MemoryInputStream rin (rb, false);
                auto rim = RiffWorks::importSong (rin, "My Riff.rwr", err);
                CHECK (rim && rim->project.riffs.size() == 1 && rim->project.name == "My Riff" && rim->project.riffs[0].takes[0].isNotEmpty()
                       && rim->project.song.size() == 1 && RiffWorks::isSongFile (juce::File ("/x/My Riff.rwr")),
                       "riffworks: a riff exported on its own (.rwr) opens as a one-riff song");
                {   // 2.4.2: several .rwr riffs put together in one song (the same riff id twice, and a riff at another tempo)
                    RwSong r2;
                    r2.data["h.psi"] = s.data["riffs/riffA/a0.psi"];
                    r2.text["Verse.rif"] = riffText ("Verse", 96, 2, 4, "@recorder.layer0\":\"h.psi\"\r\n@recorder.layer0.fullpath\":\"riffs/riff7/h.psi\"\r\n@layer0.title\":\"Chug\"\r\n");
                    std::vector<RiffWorks::Import> parts;
                    for (auto& [zip, name] : std::vector<std::pair<juce::MemoryBlock, juce::String>> { { rb, "1 Intro.rwr" }, { r2.zip(), "2 Verse.rwr" }, { rb, "3 Outro.rwr" } })
                    {
                        juce::MemoryInputStream pin (zip, false);
                        if (auto p = RiffWorks::importSong (pin, name, err)) parts.push_back (std::move (*p));
                    }
                    const auto all = RiffWorks::combine (std::move (parts), "Riff Folder");
                    const auto& pr = all.project;
                    std::set<juce::String> ids;
                    bool songOk = pr.song.size() == 3, takesOk = true;
                    for (auto& rr : pr.riffs) { ids.insert (rr.id); for (auto& t : rr.takes) takesOk = takesOk && (t.isEmpty() || pr.takes.count (t) == 1); }
                    for (size_t i = 0; songOk && i < 3; ++i) songOk = pr.riffs.size() == 3 && pr.song[i].riffId == pr.riffs[i].id;
                    bool infoOk = all.riffInfo.size() == 3;
                    for (size_t i = 0; infoOk && i < 3; ++i) infoOk = all.riffInfo[i].riffId == pr.riffs[i].id;
                    const bool tempos = pr.riffs.size() == 3 && pr.riffs[0].bpm == 120 && pr.riffs[1].bpm == 96 && pr.riffs[2].bpm == 120;
                    CHECK (pr.riffs.size() == 3 && ids.size() == 3 && songOk && takesOk && infoOk && tempos && pr.name == "Riff Folder"
                           && all.riffs == 3 && all.files.size() == 3 && all.riffFile,
                           "riffworks: several .rwr riffs make one song, each once, in order, with their own tempos (clashing riff ids renewed)");
                    const bool named = pr.riffs.size() == 3 && pr.riffs[1].names.size() == 1 && pr.riffs[1].names[0] == "Chug";
                    CHECK (pr.riffs.size() == 3 && pr.riffs[0].name != pr.riffs[2].name, "riffworks: riffs put together with the same name are told apart (" + (pr.riffs.size() == 3 ? pr.riffs[2].name : juce::String()) + ")");
                    CHECK (named && all.log.joinIntoString ("\n").contains ("2 Verse.rwr"), "riffworks: riffs put together keep their layer names, and the log says which file each came from");
                }
                {   // InstantDrummer's "No Kick" part: the stand-in pattern has no kick either
                    RwSong nk;
                    nk.text["riffs/riffK/riffK.rif"] = riffText ("riffK", 92, 2, 4, "@drumbay.drummer.power\":\"on\"\r\n@drumbay.Drummer\":\"DiscreteDrums.ChillFactor3\"\r\n@drumbay.Part\":\"No Kick\"\r\n");
                    const auto kb = nk.zip();
                    juce::MemoryInputStream kin (kb, false);
                    auto kim = RiffWorks::importSong (kin, "No Kick.rwr", err);
                    bool none = kim && kim->project.riffs.size() == 1 && kim->project.riffs[0].drums.enabled;
                    int otherHits = 0;
                    if (none)
                        for (int l = 0; l < Lane::count; ++l)
                            for (auto v : kim->project.riffs[0].drums.pattern[(size_t) l]) { if (l == Lane::kick) none = none && v == 0; else otherHits += v > 0; }
                    CHECK (none && otherHits > 0 && kim->riffInfo[0].pattern.contains ("no kick") && kim->project.riffs[0].notes.contains ("without the kick"),
                           "riffworks: InstantDrummer's No Kick part gets a stand-in pattern without the kick (the rest of the groove kept)");
                }
                {   // 2.4.1: a song whose every byte is zero (a damaged copy) says so
                    juce::MemoryBlock zeros (300000, true);
                    juce::MemoryInputStream zin (zeros, false);
                    juce::String zerr;
                    auto zim = RiffWorks::importSong (zin, "Sidewinder.rws", zerr);
                    juce::MemoryBlock junk ("not a song at all", 17);
                    juce::MemoryInputStream jin (junk, false);
                    juce::String jerr;
                    auto jim = RiffWorks::importSong (jin, "notes.rws", jerr);
                    CHECK (! zim && zerr.contains ("blank") && zerr.contains ("backup") && ! jim && jerr.contains ("isn't a RiffWorks song"),
                           "riffworks: a blank (all zeros) song file is reported as damaged, other junk as not a song (" + zerr.substring (0, 60) + ")");
                }
                CHECK (rim && rim->riffFile && rim->songMap.size() == 1 && rim->exportsTried.isEmpty(),
                       "import summary: a .rwr is a riff on its own (no song export looked for), in the song map once");
            }
            {
                // 2.4.0: time signatures that aren't x/4, and two riffs with the same id (from "Storm after the Calm")
                RwSong t;
                const int spacerLen = 13926, mainLen = 238140, dLen = 105840, oddLen = 154350;
                auto take = [&] (const juce::String& path, int len) { t.data[path] = int16Stereo ([] (int i, int) { return 0.2f * std::sin (i * 0.02f); }, len); };
                take ("riffs/riff5/s.psi", spacerLen); take ("riffs/riff39/m.psi", mainLen); take ("riffs/riff17/d.psf", dLen); take ("riffs/riff7/o.psi", oddLen);
                t.data["riffs/riff17/d.psf"] = floatStereo ([] (int i, int) { return 0.2f * std::sin (i * 0.02f); }, dLen);
                auto withSig = [&] (const juce::String& id, int bpm, int bars, int num, int den, const juce::String& file, const juce::String& title)
                {
                    return riffText (id, bpm, bars, num, "@recorder.layer0\":\"" + file + "\"\r\n@title\":\"" + title + "\"\r\n")
                               .replace ("timesigdenominator\":4", "timesigdenominator\":" + juce::String (den))
                               .replace ("\"." + id + ".title\":\"" + id + "\"\r\n", "");
                };
                t.text["riffs/riff5/riff5.rif"] = withSig ("riff5", 190, 1, 1, 4, "s.psi", "Spacer");
                t.text["riffs/riff39/riff5.rif"] = withSig ("riff5", 200, 2, 9, 4, "m.psi", "A Main(1)");
                t.text["riffs/riff17/riff17.rif"] = withSig ("riff17", 200, 8, 4, 16, "d.psf", "D Main");
                t.text["riffs/riff7/riff7.rif"] = withSig ("riff7", 120, 2, 7, 8, "o.psi", "Odd");
                juce::String sng = "\".app.currentsongname\":\"Storm\"\r\n";
                juce::int64 at = 0; int n = 0;
                for (auto [id, len] : { std::pair<const char*, int> { "riff5", mainLen }, { "riff5", spacerLen }, { "riff17", dLen }, { "riff7", oddLen } })
                {
                    const auto pre = "\".app.lb.rs.edit" + juce::String (n++) + ".";
                    sng << pre << "riff\":\"" << id << "\"\r\n" << pre << "start\":" << at << "\r\n" << pre << "length\":" << len << "\r\n" << pre << "offset\":0\r\n";
                    at += len;
                }
                t.text["song.sng"] = sng;
                const auto tb = t.zip();
                juce::MemoryInputStream tin (tb, false);
                auto tim = RiffWorks::importSong (tin, "Storm.rws", err);
                CHECK (tim.has_value(), "riffworks meters: imports " + err);
                if (tim)
                {
                    auto& tp = tim->project;
                    juce::StringArray order;
                    for (auto& b : tp.song) order.add (tp.findRiff (b.riffId)->name + (b.repeats > 1 ? " x" + juce::String (b.repeats) : juce::String()));
                    CHECK (order.joinIntoString (", ") == "A Main(1), Spacer, D Main, Odd",
                           "riffworks: two riffs with the same id are both kept, each song block played by the one it fits (" + order.joinIntoString (", ") + ")");
                    auto find = [&] (const juce::String& name) -> const Riff* { for (auto& r : tp.riffs) if (r.name == name) return &r; return nullptr; };
                    const auto* m = find ("A Main(1)"); const auto* sp = find ("Spacer"); const auto* d = find ("D Main"); const auto* o = find ("Odd");
                    CHECK (m && m->beatsPerBar == 9 && m->bars == 2 && sp && sp->beatsPerBar == 1 && sp->bars == 1,
                           "riffworks: 9/4 and 1/4 riffs come across as they are");
                    CHECK (d && d->beatsPerBar == 4 && d->bars == 2 && d->bpm == 200 && d->notes.contains ("4/16"),
                           "riffworks: 8 bars of 4/16 are 2 bars of 4/4 (RiffWorks' tempo is in quarter notes)");
                    CHECK (o && o->beatsPerBar == 7 && o->beatUnit == 8 && o->bpm == 120 && o->bars == 2 && ! o->notes.contains ("7/8"),
                           "riffworks: 7/8 stays 7/8 at its own tempo (2.4.5: real x/8 riffs)");
                    {   // the import summary's details
                        const RiffWorks::Import::RiffInfo* oi = nullptr; const RiffWorks::Import::RiffInfo* di = nullptr;
                        for (auto& ri : tim->riffInfo) { if (ri.name == "Odd") oi = &ri; if (ri.name == "D Main") di = &ri; }
                        CHECK (tim->riffInfo.size() == tp.riffs.size() && oi && oi->rwMeter == "7/8" && oi->rwBpm == 120 && oi->bpm == 120 && oi->beats == 7 && oi->unit == 8
                               && di && di->rwMeter == "4/16" && di->beats == 4,
                               "import summary: each riff's time signature and tempo, as RiffWorks had them and as they are here");
                        CHECK (tim->songMap.size() == 4 && std::abs (tim->songMap[3].second * 44100 - oddLen) < 2,
                               "import summary: the song map has every block, as long as it plays");
                    }
                    bool lengths = true;
                    for (auto [r, len] : { std::pair<const Riff*, int> { m, mainLen }, { sp, spacerLen }, { d, dLen }, { o, oddLen } })
                        if (r) lengths = lengths && std::abs (tp.riffSeconds (*r) * 44100 - len) < 2 && r->numTakes() == 1
                                         && std::abs (tp.takes[r->takes[0]].audio->getNumSamples() - len) < 2;
                    CHECK (lengths, "riffworks: every riff is as long as in RiffWorks, its take read as stereo");
                    if (o)
                    {   // 2.4.5: saved and read back as 7/8; a MIDI export says 7/8, with the riff as long as it plays
                        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_meter_test.riffforge");
                        juce::String e; Project back;
                        const bool ok = saveProjectFile (tp, file, e) && loadProjectFile (back, file, e);
                        file.deleteFile();
                        const Riff* ob = nullptr; for (auto& r : back.riffs) if (r.name == "Odd") ob = &r;
                        CHECK (ok && ob && ob->beatUnit == 8 && ob->beatsPerBar == 7 && ob->meterText() == "7/8", "time signatures: a 7/8 riff is saved as 7/8 " + e);
                        auto mf = SongMidi::drums (tp, { o->id }, SongMidi::Mapping::generalMidi);
                        bool sig = false; double end = 0;
                        if (auto* tr = mf.getTrack (0))
                            for (int i = 0; i < tr->getNumEvents(); ++i)
                            {
                                const auto& m = tr->getEventPointer (i)->message;
                                if (m.isTimeSignatureMetaEvent()) { int nn = 0, dd = 0; m.getTimeSignatureInfo (nn, dd); sig = nn == 7 && dd == 8; }
                                end = juce::jmax (end, m.getTimeStamp());
                            }
                        CHECK (sig && std::abs (end - 2 * 7 * SongMidi::ticksPerQuarter / 2.0) < 1.0, "time signatures: the MIDI export is in 7/8, two bars of seven eighths (" + juce::String (end) + " ticks)");
                    }
                    CHECK (std::abs (tp.songSeconds() * 44100 - (double) at) < 8, "riffworks: the song is as long as in RiffWorks");
                    // and they stay that way when saved
                    auto sf = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_meters.riffforge");
                    saveProjectFile (tp, sf, err);
                    Project back; loadProjectFile (back, sf, err);
                    CHECK (back.riffs.size() == tp.riffs.size() && back.findRiff (m->id)->beatsPerBar == 9 && back.findRiff (sp->id)->beatsPerBar == 1,
                           "riffworks: 9/4 and 1/4 riffs save and load (1 to 16 beats a bar)");
                    sf.deleteFile();
                }
            }
            juce::MemoryBlock junk ("not a zip", 9);
            juce::MemoryInputStream bad (junk, false);
            CHECK (! RiffWorks::importSong (bad, "junk.rws", err) && err.isNotEmpty(), "riffworks: a file that isn't a RiffWorks song says so");
        }

        // Drums from a bounce: a song whose Mix To Riff bounce has a RiffForge rock beat in it.
        {
            Project src = Project::createDefault();
            auto& r = src.riffs[0];
            r.bpm = 120; r.bars = 4; r.beatsPerBar = 4;
            DrumPatterns::get().find ("rf:rock")->applyTo (r.drums, 4);
            r.drums.enabled = true; r.drums.crashOnStart = false;
            src.song = { { r.id, 2 } };
            juce::AudioBuffer<float> drums;
            const bool rendered = renderOffline (src, src.songSegments(), -2, sr, drums);
            const int riffLen = (int) (4 * 4 * 60.0 / 120 * sr), songLen = 2 * riffLen;
            // the guitar: a chugging tone on every 8th, which a drum transcriber could easily mistake for drums
            auto guitar = [] (int i, int c) { const int ph = i % 11025; return (c == 0 ? 0.3f : 0.28f) * std::exp (-ph / 2500.0f) * (std::sin (i * 0.0128f) + 0.4f * std::sin (i * 0.0256f)); };
            RwSong s;
            s.data["riffs/riff1/g.psi"] = int16Stereo (guitar, riffLen);
            s.text["riffs/riff1/riff1.rif"] = riffText ("riff1", 120, 4, 4, "@recorder.layer0.fullpath\":\"riffs/riff1/g.psi\"\r\n@layer0.gain.gain\":1.000000\r\n"
                                                         "@drumbay.drummer.power\":\"on\"\r\n@drumbay.Drummer\":\"DrumsOnDemand.HabaneroGroove\"\r\n@drumbay.Part\":\"Verse B\"\r\n");
            auto quantised = [] (float v) { return (float) juce::jlimit (-32767, 32767, (int) std::lround (v * 32767.0f)) / 32768.0f; };
            s.data["riffs/riff2/MixToRiff.psf"] = floatStereo ([&] (int i, int c) { return quantised (guitar (i % riffLen, c)) + 0.5f * drums.getSample (c, i); }, songLen);
            s.text["riffs/riff2/riff2.rif"] = riffText ("riff2", 120, 8, 4, "@recorder.layer0.fullpath\":\"riffs/riff2/MixToRiff.psf\"\r\n@layer0.title\":\"bounce\"\r\n");
            s.text["song.sng"] = "\".app.currentsongname\":\"Bounced\"\r\n\".app.lb.rs.edit0.riff\":\"riff1\"\r\n\".app.lb.rs.edit0.start\":0\r\n\".app.lb.rs.edit0.length\":" + juce::String (riffLen)
                               + "\r\n\".app.lb.rs.edit1.riff\":\"riff1\"\r\n\".app.lb.rs.edit1.start\":" + juce::String (riffLen) + "\r\n\".app.lb.rs.edit1.length\":" + juce::String (riffLen) + "\r\n";
            const auto mb = s.zip();
            juce::MemoryInputStream in (mb, false);
            juce::String err;
            auto im = rendered ? RiffWorks::importSong (in, "Bounced.rws", err) : std::nullopt;
            CHECK (im && im->drumsFromBounce == 1 && im->project.riffs.size() == 1, "riffworks: a whole-song bounce is found and its drums are used, not imported as a riff");
            if (im)
            {
                const auto& d = im->project.riffs[0].drums;
                const auto rock = *DrumPatterns::get().find ("rf:rock");
                auto agree = [&] (int lane, int asLane)
                {
                    int both = 0, either = 0;
                    for (int i = 0; i < 16; ++i)
                    {
                        const bool want = rock.steps[(size_t) lane][(size_t) i] != 0;
                        bool got = false;
                        for (int b = 0; b < d.bars; ++b) got |= d.pattern[(size_t) asLane][(size_t) (b * 16 + i)] != 0;
                        both += want && got; either += want || got;
                    }
                    return either == 0 ? 1.0f : (float) both / (float) either;
                };
                std::cout << "      transcribed: kick " << PatternText::encode (d.pattern[Lane::kick]) << " snare " << PatternText::encode (d.pattern[Lane::snare])
                          << " hats " << PatternText::encode (d.pattern[Lane::chh]) << " ride " << PatternText::encode (d.pattern[Lane::ride]) << "\n";
                // against the guitars: the import may turn the whole song up or down together (2.3.3)
                float layer = 0;
                for (size_t t = 0; t < im->project.riffs[0].takes.size(); ++t)
                    if (im->project.riffs[0].takes[t].isNotEmpty()) { layer = im->project.riffs[0].mix[t].volume; break; }
                const float rel = layer > 0 ? im->project.riffs[0].drumVolume / layer : 0.0f;
                // (or brought up to 6 dB under the guitars, when they were quieter than that: 2.3.3)
                const bool lifted = im->log.joinIntoString ("\n").contains ("brought up to 6 dB under");
                CHECK (rel > 0 && (std::abs (20.0f * std::log10 (rel / 0.4f)) < 1.5f || (lifted && rel > 0.4f)),
                       "riffworks: transcribed drums play about as loud as they were in the bounce, against the guitars, or 6 dB under them ("
                       + juce::String (rel, 3) + ", played at 0.4" + (lifted ? ", lifted" : "") + ")");
                CHECK (d.wholeRiff && d.bars == 4 && d.length() == 64, "riffworks: transcribed drums are the whole riff as played (WHOLE RIFF)");
                CHECK (d.enabled && d.patternId == "riffworks:drums" && agree (Lane::kick, Lane::kick) >= 0.99f && agree (Lane::snare, Lane::snare) >= 0.99f,
                       "riffworks: the bounce's kick and snare are transcribed exactly, with the guitars taken away");
                const float hats = juce::jmax (agree (Lane::chh, Lane::chh), agree (Lane::chh, Lane::ride));
                CHECK (hats >= 0.75f, "riffworks: the bounce's hi-hat time is transcribed (" + juce::String (hats, 2) + ")");
            }
            // the same song, but the bounce is of something else: not used
            s.data["riffs/riff2/MixToRiff.psf"] = floatStereo ([&] (int i, int c) { return 0.5f * drums.getSample (c, i) + 0.3f * std::sin (i * 0.001f); }, songLen);
            const auto mb2 = s.zip();
            juce::MemoryInputStream in2 (mb2, false);
            auto im2 = RiffWorks::importSong (in2, "Other.rws", err);
            CHECK (im2 && im2->drumsFromBounce == 0 && im2->drumsMatched == 1 && im2->project.riffs[0].drums.patternId == "rf:rock",
                   "riffworks: a bounce that isn't of this song isn't used; the drummer's style is");

            // 2.4.6: the person's own InstantDrummer export of the session, imported first: its part is used,
            // even over a transcription of the bounce
            {
                auto idTmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-id-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
                auto writePart = [&] (const juce::String& session, const juce::String& part, bool fourOnFloor)
                {
                    auto dir = idTmp.getChildFile ("Export/DrumsOnDemand").getChildFile (session + " converted").getChildFile ("120bpm_" + session + "_" + part);
                    dir.createDirectory();
                    juce::MidiMessageSequence seq;
                    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
                    seq.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
                    for (int bar = 0; bar < 2; ++bar)
                        for (int b = 0; b < 4; ++b)
                        {
                            const double t = (bar * 4 + b) * 480.0;
                            if (fourOnFloor || b % 2 == 0) { seq.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 110), t); seq.addEvent (juce::MidiMessage::noteOff (10, 36), t + 60); }
                            if (b % 2 == 1) { seq.addEvent (juce::MidiMessage::noteOn (10, 38, (juce::uint8) 110), t); seq.addEvent (juce::MidiMessage::noteOff (10, 38), t + 60); }
                        }
                    juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
                    auto f = dir.getChildFile ("drums_120bpm_" + session + "_" + part + ".mid");
                    juce::FileOutputStream out (f); out.setPosition (0); out.truncate(); mf.writeTo (out); out.flush();
                    dir.getChildFile ("drums_120bpm_" + session + "_" + part + ".rx2").replaceWithText ("not a real loop");
                };
                writePart ("HABANEROGROOVE", "VER1", true);
                writePart ("HABANEROGROOVE", "CHO2", false);
                writePart ("HABANEROGROOVE", "BRE(1)3", false);
                auto& lib = DrumPatterns::get();
                lib.setUserFolder (idTmp.getChildFile ("Library"));
                const auto r = InstantDrummer::importFolder (idTmp.getChildFile ("Export"));
                CHECK (r.sessions == 1 && r.parts == 3 && r.loops == 3 && lib.find ("id-drumsondemand-habanerogroove:verse") && lib.find ("id-drumsondemand-habanerogroove:bridge-2")
                       && InstantDrummer::loopFor ("id-drumsondemand-habanerogroove:chorus").existsAsFile(),
                       "instantdrummer: a converted session imports as a pack, its RX2 loops kept (" + juce::String (r.sessions) + " sessions, " + juce::String (r.parts) + " parts)");
                const auto again = InstantDrummer::importFolder (idTmp.getChildFile ("Export"));
                CHECK (again.sessions == 1 && lib.installedPacks().size() == 1, "instantdrummer: importing the same session again replaces it");
                const auto m = InstantDrummer::find ("DrumsOnDemand.HabaneroGroove", "Verse B");
                CHECK (m && m->exactPart && m->patternId == "id-drumsondemand-habanerogroove:verse", "instantdrummer: a song's drummer and part find the imported part");
                const auto fallback = InstantDrummer::find ("DrumsOnDemand.HabaneroGroove", "Outro Big");
                CHECK (fallback && ! fallback->exactPart && fallback->patternId.endsWith (":verse"), "instantdrummer: a part not imported falls back to the session's verse");
                CHECK (! InstantDrummer::find ("SomeoneElse.Polka", "Verse"), "instantdrummer: another session isn't used");

                juce::MemoryInputStream in3 (mb2, false);
                auto im3 = RiffWorks::importSong (in3, "Other.rws", err);
                CHECK (im3 && im3->drumsFromImported == 1 && im3->drumsMatched == 0 && im3->project.riffs[0].drums.patternId == "id-drumsondemand-habanerogroove:verse"
                       && im3->riffInfo[0].drums == RiffWorks::Import::Drums::imported && im3->grade().drums == 100 && im3->summary().contains ("your own imported InstantDrummer"),
                       "riffworks: the imported InstantDrummer part plays instead of a stand-in, and counts as the real drums");
                juce::MemoryInputStream in4 (mb, false);
                auto im4 = RiffWorks::importSong (in4, "Bounced.rws", err);
                CHECK (im4 && im4->drumsFromImported == 1 && im4->drumsFromBounce == 0 && im4->project.riffs[0].drums.patternId.startsWith ("id-"),
                       "riffworks: the imported part beats transcribing the bounce");
                lib.setUserFolder ({});
                idTmp.deleteRecursively();
            }

            // 2.3.3: no bounce in the file, but RiffWorks' export of the song next to it (30 ms late, quieter
            // through RiffWorks' master), and a decoy with the song's name that's the wrong length
            s.data.erase ("riffs/riff2/MixToRiff.psf");
            s.text.erase ("riffs/riff2/riff2.rif");
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_export_test");
            dir.deleteRecursively(); dir.createDirectory();
            const auto song = dir.getChildFile ("Bounced Song.rws");
            song.replaceWithData (s.zip().getData(), s.zip().getSize());
            auto writeWav = [&] (const juce::File& f, const juce::AudioBuffer<float>& b)
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            };
            const int lead = (int) (0.03 * sr);
            juce::AudioBuffer<float> ex (2, songLen + lead);
            ex.clear();
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < songLen; ++i)
                    ex.setSample (c, lead + i, 0.65f * (guitar (i % riffLen, c) + 0.5f * drums.getSample (c, i)));
            writeWav (dir.getChildFile ("bounced song final mix.wav"), ex);
            juce::AudioBuffer<float> decoy (2, (int) sr * 3);
            decoy.clear();
            writeWav (dir.getChildFile ("Bounced Song.wav"), decoy);
            const auto cands = RiffWorks::exportCandidates (dir, songLen / sr, { "Bounced Song" });
            CHECK (cands.size() == 1 && cands[0].getFileName() == "bounced song final mix.wav", "riffworks: an export is looked for by length, then by name");
            auto im3 = RiffWorks::importSong (song, err);
            CHECK (im3 && im3->usedExport && im3->drumsFromBounce == 1 && im3->songExport.getFileName() == "bounced song final mix.wav"
                   && im3->summary().contains ("from the song's export (bounced song final mix.wav)"),
                   "riffworks: with no bounce, the song's export next to it is used for the drums");
            CHECK (im3 && im3->log.joinIntoString ("\n").contains ("the song starts 30 ms in"), "riffworks: a late start in the export is found (30 ms)");
            if (im3)
            {
                const auto& d = im3->project.riffs[0].drums;
                const auto rock = *DrumPatterns::get().find ("rf:rock");
                int both = 0, either = 0;
                for (int lane : { (int) Lane::kick, (int) Lane::snare })
                    for (int i = 0; i < 16; ++i)
                    {
                        const bool want = rock.steps[(size_t) lane][(size_t) i] != 0;
                        bool got = false;
                        for (int b = 0; b < d.bars; ++b) got |= d.pattern[(size_t) lane][(size_t) (b * 16 + i)] != 0;
                        both += want && got; either += want || got;
                    }
                CHECK (either > 0 && both == either, "riffworks: the export's kick and snare are transcribed exactly");
            }
            const auto mb3 = s.zip();
            juce::MemoryInputStream in3 (mb3, false);
            auto im4 = RiffWorks::importSong (in3, "Bounced Song.rws", err);
            CHECK (im4 && ! im4->usedExport && im4->drumsMatched == 1, "riffworks: without an export, the drummer's style is used");
            dir.deleteRecursively();

            // 2.3.3: a song that's one riff and no timeline (RiffWorks exports the riff once), with its
            // export next to it, then also RiffWorks' Layers export with the drums on their own
            s.text["song.sng"] = "\".app.currentsongname\":\"Solo\"\r\n\".app.lb.mastergain.mastergain\":1.000000\r\n";
            const auto dir2 = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_stem_test");
            dir2.deleteRecursively(); dir2.createDirectory();
            const auto solo = dir2.getChildFile ("Solo.rws");
            solo.replaceWithData (s.zip().getData(), s.zip().getSize());
            juce::AudioBuffer<float> once (2, riffLen + (int) sr);   // one pass, and a second of tail
            once.clear();
            for (int c = 0; c < 2; ++c) for (int i = 0; i < riffLen; ++i) once.setSample (c, i, 0.7f * (guitar (i, c) + 0.5f * drums.getSample (c, i)));
            writeWav (dir2.getChildFile ("Solo.wav"), once);
            auto im5 = RiffWorks::importSong (solo, err);
            CHECK (im5 && im5->usedExport && im5->drumsFromBounce == 1 && im5->project.song.size() == 1 && im5->log.joinIntoString ("\n").contains ("No timeline: the song is its one riff"),
                   "riffworks: a one-riff song with no timeline uses its export (the riff played once)");
            const auto stemDir = dir2.getChildFile ("Layers").getChildFile ("120bpm_riff1");
            stemDir.createDirectory();
            juce::AudioBuffer<float> stem (2, riffLen), take (2, riffLen);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < riffLen; ++i) { stem.setSample (c, i, 0.35f * drums.getSample (c, i)); take.setSample (c, i, 0.7f * guitar (i, c)); }
            writeWav (stemDir.getChildFile ("drums_120bpm_riff1.wav"), stem);
            writeWav (stemDir.getChildFile ("take001.wav"), take);
            auto im6 = RiffWorks::importSong (solo, err);
            CHECK (im6 && im6->drumsFromStems == 1 && im6->drumsFromBounce == 0 && im6->summary().contains ("from RiffWorks' drum stems"),
                   "riffworks: RiffWorks' drum stem (Layers folder) is used over the export");
            if (im6)
            {
                const auto& d = im6->project.riffs[0].drums;
                const auto rock = *DrumPatterns::get().find ("rf:rock");
                int both = 0, either = 0;
                for (int lane : { (int) Lane::kick, (int) Lane::snare })
                    for (int i = 0; i < 16; ++i)
                    {
                        const bool want = rock.steps[(size_t) lane][(size_t) i] != 0;
                        bool got = false;
                        for (int b = 0; b < d.bars; ++b) got |= d.pattern[(size_t) lane][(size_t) (b * 16 + i)] != 0;
                        both += want && got; either += want || got;
                    }
                CHECK (either > 0 && both == either, "riffworks: the drum stem's kick and snare are transcribed exactly");
            }
            dir2.deleteRecursively();
        }
    }

    // 2.3.1: WHOLE RIFF drum parts
    {
        DrumPart d;
        DrumPatterns::get().find ("rf:rock")->applyTo (d, 4);
        d.wholeRiff = true;
        // make it 6 bars, each bar marked by a kick on step (bar number)
        d.bars = 6;
        for (auto& lane : d.pattern) lane.assign (6 * 16, 0);
        for (int b = 0; b < 6; ++b) d.pattern[Lane::kick][(size_t) (b * 16 + b)] = Step::hit;
        auto markOf = [] (const DrumPart& p, int bar) { for (int i = 0; i < 16; ++i) if (p.pattern[Lane::kick][(size_t) (bar * 16 + i)]) return i; return -1; };
        auto longer = d; fitWholeRiff (longer, 9);
        CHECK (longer.bars == 9 && longer.length() == 144 && markOf (longer, 5) == 5 && markOf (longer, 6) == 2 && markOf (longer, 8) == 4,
               "whole riff: a longer riff repeats the part's last 4 bars (not bar 1)");
        auto shorter = d; fitWholeRiff (shorter, 3);
        CHECK (shorter.bars == 3 && shorter.length() == 48 && markOf (shorter, 2) == 2, "whole riff: a shorter riff cuts the part");
        auto looping = d; looping.wholeRiff = false; fitWholeRiff (looping, 9);
        CHECK (looping.bars == 6, "whole riff: a looping pattern keeps its length when the riff changes");
        // saved and read back, longer than the 8 bars older versions allowed
        Project p = Project::createDefault();
        p.riffs[0].bars = 12; p.riffs[0].drums = d; fitWholeRiff (p.riffs[0].drums, 12);
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_whole_riff.riffforge");
        juce::String err; Project q;
        const bool ok = saveProjectFile (p, f, err) && loadProjectFile (q, f, err);
        f.deleteFile();
        CHECK (ok && q.riffs[0].drums.wholeRiff && q.riffs[0].drums.bars == 12 && q.riffs[0].drums.pattern[Lane::kick] == p.riffs[0].drums.pattern[Lane::kick],
               "whole riff: a 12-bar part saves and loads as it was");
        DrumPart picked = d;
        DrumPatterns::get().find ("rf:metal")->applyTo (picked, 4);
        CHECK (! picked.wholeRiff && picked.bars == 1, "whole riff: picking a pattern goes back to a looping pattern");
    }

    // 2.4.3: undo and redo for the whole song (History.h)
    {
        AudioEngine eng;
        juce::ApplicationProperties props;
        juce::PropertiesFile::Options o; o.applicationName = "rf_history"; o.filenameSuffix = ".settings";
        o.folderName = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_history").getFullPathName();
        props.setStorageParameters (o);
        AppState st (eng, props);
        auto& h = st.history;
        auto& p = st.project;
        auto fresh = [&]
        {
            p = Project::createDemo();
            p.riffs[0].name = "Verse"; p.riffs[1].name = "Chorus";
            st.selRiff = p.riffs[0].id; st.armed = 0;
            h.reset (st);
        };
        auto edit = [&] (std::function<void()> f) { f(); st.changed (0, false); h.settle (st); };
        auto go = [&] (bool redo) { auto s = h.step (st, redo); if (s) { s->state.applyTo (p); h.restored (st); } return s; };
        auto same = [] (const Project& a, const Project& b)
        {
            return a.riffs == b.riffs && a.song == b.song && a.songParts == b.songParts && a.versionName == b.versionName && a.versions == b.versions && a.drumKit == b.drumKit && a.bassInstrument == b.bassInstrument && a.drumRoom == b.drumRoom
                && a.drumRoomLevel == b.drumRoomLevel && a.drumNotes == b.drumNotes && a.drumMidiChannel == b.drumMidiChannel;
        };

        // ---- every kind of edit: one step, with its name, and there and back again
        const std::vector<std::pair<juce::String, std::function<void()>>> edits {
            { "Volume Lead",               [&] { p.riffs[0].mix[1].volume = 0.2f; } },
            { "Pan Lead",                  [&] { p.riffs[0].mix[1].pan = -0.5f; } },
            { "Mute Lead",                 [&] { p.riffs[0].mix[1].mute = true; } },
            { "Solo Rhythm",               [&] { p.riffs[0].mix[0].solo = true; } },
            { "Volume Drums",              [&] { p.riffs[0].drumVolume = 0.1f; } },
            { "Mute Bass",                 [&] { p.riffs[0].bassMute = true; } },
            { "Add layer Solo",            [&] { Project::addLayer (p.riffs[0], "Solo"); } },
            { "Delete layer Lead",         [&] { Project::removeLayer (p.riffs[0], 1); } },
            { "Rename layer Lead",         [&] { p.riffs[0].names[1] = "Melody"; } },
            { "Change the take of Rhythm", [&] { p.riffs[0].takes[0] = "another"; } },
            { "Rename Verse",              [&] { p.riffs[0].name = "Opening"; } },
            { "Tempo of Verse",            [&] { p.riffs[0].bpm = 97.5; } },
            { "RIFF GAIN of Verse",        [&] { p.riffs[0].gain = 0.5f; } },
            { "New song part Intro",       [&] { p.songParts.push_back ({ "sp1", "Intro", 0 }); p.song[0].part = "sp1"; } },
            { "New version Radio edit",    [&] { p.versions.insert (p.versions.begin(), { p.versionName, p.song }); p.versionName = "Radio edit"; } },
            { "Volume envelope of Lead",   [&] { p.riffs[0].mix[1].env.add (2.0, 0.3f); } },
            { "Fades of Lead",             [&] { p.riffs[0].mix[1].fadeIn = 1.0f; p.riffs[0].mix[1].fadeShape = FadeShape::fast; } },
            { "Filter envelope of Lead",   [&] { p.riffs[0].mix[1].filter.env.add (0.0, 0.2f); } },
            { "RIFF FX filter of Verse",   [&] { p.riffs[0].riffFilter.env.add (0.0, 0.2f); } },
            { "MASTER FX filter of Verse", [&] { p.riffs[0].masterFilter.type = FilterEnv::highPass; p.riffs[0].masterFilter.env.add (0.0, 0.2f); } },
            { "Length of Verse",           [&] { p.riffs[0].bars = 7; fitWholeRiff (p.riffs[0].drums, 7); } },
            { "Time signature of Verse",   [&] { p.riffs[0].beatsPerBar = 3; resizePattern (p.riffs[0].drums, 12); } },
            { "Time signature of Verse",   [&] { p.riffs[0].beatUnit = 8; } },
            { "Notes of Verse",            [&] { p.riffs[0].notes = "palm-mute"; } },
            { "Edit the drums in Verse",   [&] { auto& v = p.riffs[0].drums.pattern[Lane::snare][3]; v = v == Step::off ? Step::hit : Step::off; p.riffs[0].drums.style = "Custom"; } },
            { "Drum intensity in Verse",   [&] { p.riffs[0].drums.intensity = 0.9f; } },
            { "Drums off in Verse",        [&] { p.riffs[0].drums.enabled = false; } },
            { "Edit the bass line in Verse", [&] { p.riffs[0].bass.notes.push_back ({ 0, 2, 40, 100 }); p.riffs[0].bass.style = "Edited"; } },
            { "Tone of Verse",             [&] { p.riffs[0].rack.amp.gain = 9; } },
            { "Tone of Verse",             [&] { p.riffs[0].rack.delay.on = ! p.riffs[0].rack.delay.on; } },
            { "Create Outro",              [&] { p.riffs.push_back (p.makeRiff ("Outro")); } },
            { "Add Verse to the song",     [&] { p.song.push_back ({ p.riffs[0].id, 1 }); } },
            { "Take Verse out of the song", [&] { p.song.erase (p.song.begin()); } },
            { "Repeats of Verse",          [&] { p.song[0].repeats = 5; } },
            { "Drum kit Red Zeppelin",     [&] { p.drumKit = "Red Zeppelin"; } },
            { "Drum room level",           [&] { p.drumRoomLevel = 0.9f; } },
            { "Drum plugin notes",         [&] { p.drumNotes.kick = 24; } },
        };
        for (auto& [name, change] : edits)
        {
            fresh();
            const Project before = p;
            edit (change);
            const Project after = p;
            const auto label = h.undoLabel();
            const bool one = h.position() == 1 && ! same (before, after);
            go (false);
            const bool undone = same (p, before) && ! h.canUndo() && h.redoLabel() == label;
            go (true);
            CHECK (one && label == name && undone && same (p, after) && h.canUndo() && ! h.canRedo(), "history: " + name + (label != name ? " (said \"" + label + "\")" : juce::String()));
        }

        // ---- what isn't the song's music isn't a step
        fresh();
        edit ([&] { p.metronome = ! p.metronome; p.countInBars = 3; p.loopTakes = ! p.loopTakes; p.latencyOffsetMs = 12; p.referenceFile = "/music/ref.wav"; });
        edit ([&] { p.riffs[0].name = "Verse"; });   // (the name field says changed() whenever it's left)
        CHECK (h.position() == 0, "history: the metronome, count-in, TAKES, latency and the reference track aren't steps, nor is no change");

        // ---- a deleted riff comes back with its blocks in the song, and is the riff to show
        fresh();
        {
            const auto id = p.riffs[1].id;
            const Project before = p;
            edit ([&]
            {
                p.riffs.erase (p.riffs.begin() + 1);
                p.song.erase (std::remove_if (p.song.begin(), p.song.end(), [&] (auto& b) { return b.riffId == id; }), p.song.end());
            });
            const auto label = h.undoLabel();
            const auto s = go (false);
            CHECK (label == "Delete Chorus" && same (p, before) && s && s->riffId == id, "history: a deleted riff comes back, with its place in the song");
        }

        // ---- the riff to show is the one that was edited, not the one selected at the step before
        fresh();
        edit ([&] { p.riffs[0].mix[0].volume = 0.1f; });
        st.selRiff = p.riffs[1].id; h.settle (st);
        edit ([&] { p.riffs[1].mix[0].volume = 0.1f; });
        {
            const auto s = go (false);
            CHECK (s && s->riffId == p.riffs[1].id && s->selRiff == p.riffs[1].id, "history: undo goes to the riff the edit was made in");
        }

        // ---- steps share the riffs that didn't change, and never hold audio
        fresh();
        {
            edit ([&] { p.riffs[0].mix[0].volume = 0.1f; });
            edit ([&] { p.riffs[0].mix[0].pan = 0.1f; });
            const auto b = h.step (st, false), a = h.step (st, false);
            CHECK (a && b && a->state.riffs[1] == b->state.riffs[1] && a->state.riffs[0] != b->state.riffs[0], "history: steps share the riffs that didn't change");
        }
        fresh();
        edit ([&] { p.takes["new"] = { std::make_shared<juce::AudioBuffer<float>> (2, 64), 48000.0, nullptr }; p.riffs[0].takes[0] = "new"; });
        go (false);
        CHECK (p.takes.count ("new") == 1 && p.riffs[0].takes[0] != "new", "history: an undone take is still there");
        go (true);
        CHECK (p.riffs[0].takes[0] == "new", "history: ...to be brought back");

        // ---- one knob turned is one step; two things done are two
        fresh();
        for (int k = 0; k < 5; ++k) edit ([&] { p.riffs[0].mix[0].volume = 0.1f + 0.1f * (float) k; });
        const int turned = h.position();
        edit ([&] { p.riffs[0].mix[0].mute = true; });
        edit ([&] { p.riffs[0].mix[1].mute = true; });
        edit ([&] { p.riffs[0].mix[0].volume = 0.9f; });
        CHECK (turned == 1 && h.position() == 4, "history: turning one knob is one step (" + juce::String (turned) + ", then " + juce::String (h.position()) + ")");
        fresh();
        for (int k = 0; k < 3; ++k) edit ([&] { p.riffs[0].drums.style = "Custom"; p.riffs[0].drums.pattern[Lane::tom][(size_t) k] = Step::accent; });
        CHECK (h.position() == 3, "history: each drum hit is a step of its own");
        fresh();
        {
            const float v = p.riffs[0].mix[0].volume;
            edit ([&] { p.riffs[0].mix[0].volume = 0.11f; });
            edit ([&] { p.riffs[0].mix[0].volume = v; });
            CHECK (h.position() == 0 && h.atSaved (st), "history: a knob turned back to where it was is no step");
        }
        fresh();
        for (int k = 0; k < 4; ++k)
        {   // typing, with the knob of another layer in the middle
            if (k == 2) edit ([&] { p.riffs[0].mix[0].volume = 0.3f; });
            p.riffs[0].notes << "x"; st.changed (0, false); h.settle (st, true);
        }
        CHECK (h.labels().joinIntoString ("|") == "Notes of Verse|Volume Rhythm|Notes of Verse", "history: typing is one step, until something else is done (" + h.labels().joinIntoString ("|") + ")");

        // ---- names given by the edit
        fresh();
        h.name ("Record Rhythm");
        edit ([&] { p.riffs[0].takes[0] = "t1"; });
        edit ([&] { p.riffs[0].takes[0] = "t2"; });
        CHECK (h.labels().joinIntoString ("|") == "Record Rhythm|Change the take of Rhythm", "history: a name an edit gives is for that step only");
        fresh();
        h.name ("Left over"); h.settle (st);
        edit ([&] { p.riffs[0].mix[0].volume = 0.1f; });
        CHECK (h.undoLabel() == "Volume Rhythm", "history: a name with no edit is forgotten");

        // ---- held: one step for everything meanwhile
        fresh();
        {
            {
                History::Hold hold (h);
                edit ([&] { p.riffs[0].takes[0] = "a"; });
                edit ([&] { p.riffs[0].takes[0] = "b"; });
                CHECK (h.held() && h.position() == 0 && h.pending (st), "history: no steps while it's held");
            }
            h.settle (st);
            CHECK (! h.held() && h.position() == 1, "history: then one for all of it");
        }

        // ---- a new edit after an undo; jumping; the limit
        fresh();
        for (int k = 0; k < 6; ++k) edit ([&] { p.riffs[0].names[0] = "n" + juce::String (k); p.riffs[0].mix[0].mute = ! p.riffs[0].mix[0].mute; });
        {
            auto jump = [&] (int to) { if (auto s = h.jumpTo (st, to)) { s->state.applyTo (p); h.restored (st); } };
            jump (1); const auto at1 = p.riffs[0].names[0];
            jump (5); const auto at5 = p.riffs[0].names[0];
            jump (0); const auto at0 = p.riffs[0].names[0];
            jump (3);
            CHECK (at1 == "n0" && at5 == "n4" && at0 == "Rhythm" && p.riffs[0].names[0] == "n2" && h.position() == 3 && h.labels().size() == 6, "history: straight to any step");
        }
        edit ([&] { p.riffs[0].mix[1].mute = true; });
        CHECK (! h.canRedo() && h.position() == 4, "history: a new edit clears what could be redone");
        fresh();
        for (int k = 0; k < History::kMaxSteps + 20; ++k) edit ([&] { p.riffs[0].mix[0].mute = ! p.riffs[0].mix[0].mute; });
        CHECK (h.position() == History::kMaxSteps && h.hasForgotten(), "history: keeps the last " + juce::String (History::kMaxSteps) + " steps");

        // ---- saved or not
        fresh();
        CHECK (h.atSaved (st), "history: a song just opened is as saved");
        edit ([&] { p.riffs[0].mix[0].volume = 0.1f; });
        const bool unsaved = ! h.atSaved (st);
        h.markSaved (st);
        edit ([&] { p.riffs[0].mix[0].mute = true; });
        go (false);
        const bool backAtSaved = h.atSaved (st);
        go (false);
        const bool before = ! h.atSaved (st);
        go (true);
        CHECK (unsaved && backAtSaved && before && h.atSaved (st), "history: knows when it's back at the saved song");
        edit ([&] { p.metronome = ! p.metronome; });
        CHECK (! h.atSaved (st), "history: ...also when something that isn't a step was changed");
        fresh(); h.neverSaved();
        edit ([&] { p.riffs[0].mix[0].mute = true; });
        go (false);
        CHECK (! h.atSaved (st), "history: a recovered or imported song isn't saved until it's saved");

        // ---- plugins no step can bring back are forgotten
        fresh();
        {
            PluginSlotState gone; gone.uid = "u1"; gone.name = "Amp"; gone.descriptionXml = "<x/>";
            p.drumPlugin = gone; p.drumPlugin.uid = "d1"; p.drumKit = Kits::pluginKit;
            h.reset (st);
            h.park (gone); h.park (p.drumPlugin);
            edit ([&] { p.drumPlugin = {}; p.drumKit = Kits::defaultKit(); });
            CHECK (h.undoLabel() == "Drum kit " + juce::String (Kits::defaultKit()) && h.parked ("d1") != nullptr && h.parked ("u1") == nullptr, "history: keeps the plugins a step can bring back, not the others");
            const auto s = h.step (st, false);
            CHECK (s && s->state.drumPluginUid == "d1" && s->state.drumKit == Kits::pluginKit, "history: ...and says which");
        }

        // ---- a layer's FX and plugins alone, onto another layer (its menu: Copy / Paste FX and plugins)
        fresh();
        {
            auto& r = st.riff();
            r.mix[0].fx.drive.on = true; r.mix[0].fx.drive.amount = 7;
            r.mix[0].plugins = { { "<PLUGIN name=\"Echo\"/>", "Echo", "c3RhdGU=", false, "a" }, { "<PLUGIN name=\"Comp\"/>", "Comp", "", true, "b" } };
            r.mix[1].plugins = { { "<PLUGIN name=\"Amp\"/>", "Amp", "YW1w", false, "c" } };
            const auto take1 = r.takes[1];
            const float vol1 = r.mix[1].volume;
            h.reset (st);
            st.copyLaneFx (0);
            r.mix[0].fx.drive.amount = 2;   // (copied as it was: later changes don't come along)
            st.pasteLaneFx (1, true, false);
            h.settle (st);
            CHECK (r.mix[1].fx.drive.on && r.mix[1].fx.drive.amount == 7 && r.mix[1].plugins.size() == 1 && r.mix[1].plugins[0].name == "Amp",
                   "copy FX: FX only leaves the plugins as they were");
            CHECK (r.takes[1] == take1 && r.mix[1].volume == vol1 && h.undoLabel() == "Paste FX onto " + r.names[1], "copy FX: ...not the recording or the mix, one step (" + h.undoLabel() + ")");
            st.pasteLaneFx (1, false, true);
            h.settle (st);
            const auto& lp = r.mix[1].plugins;
            CHECK (lp.size() == 2 && lp[0].name == "Echo" && lp[0].stateBase64 == "c3RhdGU=" && lp[1].bypassed
                   && lp[0].uid.isNotEmpty() && lp[0].uid != "a" && lp[1].uid != "b" && lp[0].uid != lp[1].uid,
                   "copy FX: plugins with their settings and on or off, each a plugin of its own");
            CHECK (h.parked ("c") != nullptr && h.parked ("c")->stateBase64 == "YW1w", "copy FX: the plugin it replaces can come back with undo");
            go (false);
            const auto& back = st.riff().mix[1];
            CHECK (back.plugins.size() == 1 && back.plugins[0].uid == "c" && back.fx.drive.amount == 7, "copy FX: undo brings the old plugins back");
            go (false);
            CHECK (! st.riff().mix[1].fx.drive.on, "copy FX: ...and the old FX");

            // the drums' and the bass's own FX and plugins: from a layer, onto one another, onto a layer
            auto& v = st.riff();
            const auto notes = v.bass.notes.size();
            st.pasteLaneFx (AppState::laneBass, true, true);
            h.settle (st);
            CHECK (v.bassFx.drive.on && v.bassFx.drive.amount == 7 && v.bassPlugins.size() == 2 && v.bassPlugins[0].name == "Echo"
                   && v.bassPlugins[0].uid != "a" && v.bass.notes.size() == notes && h.undoLabel() == "Paste FX and plugins onto Bass",
                   "copy FX: a layer's onto the bass, not its notes (" + h.undoLabel() + ")");
            v.drumFx.reverb.on = true; v.drumFxOff = true;
            v.drumPlugins = { { "<PLUGIN name=\"Gate\"/>", "Gate", "Z2F0ZQ==", false, "g" } };
            CHECK (st.laneHasFx (AppState::laneDrums) && ! st.laneHasFx (2) && ! st.laneHasFx (99), "copy FX: knows which lanes have something to copy");
            st.copyLaneFx (AppState::laneDrums);
            st.pasteLaneFx (AppState::laneBass, false, true);
            h.settle (st);
            CHECK (v.bassPlugins.size() == 1 && v.bassPlugins[0].stateBase64 == "Z2F0ZQ==" && v.bassFx.drive.on && ! v.bassFxOff,
                   "copy FX: the drums' plugins onto the bass, its FX stay");
            st.pasteLaneFx (0, true, false);
            h.settle (st);
            CHECK (v.mix[0].fx.reverb.on && ! v.mix[0].fx.drive.on && v.mix[0].fxOff && v.mix[0].plugins.size() == 2,
                   "copy FX: the drums' FX onto a layer, switched off as they were");
        }
        // ---- 2.4.5: Duplicate layer (its menu): a copy right below, the same recording, mix, FX and plugins
        fresh();
        {
            auto& r = st.riff();
            const int n = r.numLayers();
            r.mix[0].volume = 0.55f; r.mix[0].pan = -0.3f; r.mix[0].solo = true; r.mix[0].icon = "bass";
            r.mix[0].fx.drive.on = true; r.mix[0].env.add (2.0, 0.5f);
            r.mix[0].plugins = { { "<PLUGIN name=\"Echo\"/>", "Echo", "c3RhdGU=", false, "a" } };
            const auto name0 = r.names[0], name1 = r.names[1], take0 = r.takes[0];
            h.reset (st);
            st.duplicateLayer (0);
            h.settle (st);
            const auto& c = r.mix[1];
            CHECK (r.numLayers() == n + 1 && r.names[1] == name0 + " copy" && r.names[2] == name1 && r.takes[1] == take0
                   && c.volume == 0.55f && c.pan == -0.3f && ! c.solo && c.icon == "bass" && c.fx.drive.on && c.env.points.size() == 1,
                   "duplicate layer: a copy right below it, with its recording, mix, icon, envelope and FX");
            CHECK (c.id.isNotEmpty() && c.id != r.mix[0].id, "duplicate layer: the copy has its own layer id");
            CHECK (c.plugins.size() == 1 && c.plugins[0].stateBase64 == "c3RhdGU=" && c.plugins[0].uid.isNotEmpty() && c.plugins[0].uid != "a",
                   "duplicate layer: its plugins, as plugins of its own");
            CHECK (h.undoLabel() == "Duplicate layer " + name0, "duplicate layer: one undo step (" + h.undoLabel() + ")");
            st.duplicateLayer (0);
            CHECK (r.names[1] == name0 + " copy 2", "duplicate layer: copies get their own names");
            go (false);
            go (false);
            CHECK (st.riff().numLayers() == n && st.riff().names[1] == name1, "duplicate layer: undo takes the copies away");
        }
        // ---- moving a riff in the bank: to any slot, free or not; the colours go with the riffs, the song stays,
        // one undo step, saved
        fresh();
        {
            while (p.riffs.size() < 4) p.riffs.push_back (p.makeRiff ("Riff " + juce::String ((int) p.riffs.size() + 1)));
            h.reset (st);
            const auto ids = [&] { juce::StringArray a; for (auto& r : p.riffs) a.add (r.id); return a; };
            const auto before = ids();
            std::map<juce::String, juce::uint32> colour;
            for (auto& r : p.riffs) colour[r.id] = st.riffColour (r.id).getARGB();
            const auto song = p.song;
            CHECK (p.riffSlots() == std::vector<int> ({ 0, 1, 2, 3 }) && p.riffAtSlot (4) == -1 && p.lastRiffSlot() == 3, "move riff: a song from before has its riffs in a row");
            // onto a taken slot: it goes there, that riff and the ones right after it move along, its old slot is free
            h.name ("Move riff " + p.riffs[3].name);
            bool moved = false;
            edit ([&] { moved = p.moveRiff (3, 1); });   // (AppState::moveRiff does the same, then tells the engine)
            CHECK (moved && ids()[0] == before[0] && ids()[1] == before[3] && ids()[2] == before[1] && ids()[3] == before[2] && p.riffSlots() == std::vector<int> ({ 0, 1, 2, 3 }) && p.song == song,
                   "move riff: onto a taken slot, the riffs after it move along, the song stays");
            bool kept = true;
            for (auto& r : p.riffs) kept = kept && st.riffColour (r.id).getARGB() == colour[r.id];
            CHECK (kept, "move riff: every riff keeps its colour");
            CHECK (h.undoLabel() == "Move riff " + st.project.findRiff (before[3])->name, "move riff: one undo step (" + h.undoLabel() + ")");
            go (false);
            CHECK (ids() == before, "move riff: undo puts it back");
            // onto a free slot: it goes there, and the slot it left stays free
            CHECK (p.moveRiff (0, 7) && p.riffAtSlot (0) == -1 && p.riffAtSlot (7) == 3 && ids()[3] == before[0] && p.lastRiffSlot() == 7,
                   "move riff: onto a free slot, leaving its old one free");
            CHECK (p.moveRiff (3, 5) && p.riffAtSlot (7) == -1 && p.riffAtSlot (5) == 3, "move riff: from one free slot to another");
            // onto a taken slot with a free one after the run: only the run moves along
            CHECK (p.moveRiff (3, 1) && p.riffSlots() == std::vector<int> ({ 1, 2, 3, 4 }) && ids()[0] == before[0], "move riff: only the riffs up to the next free slot move along");
            CHECK (! p.moveRiff (0, 1) && ! p.moveRiff (-1, 0) && ! p.moveRiff (99, 0) && ! p.moveRiff (0, -1), "move riff: nowhere to go, nothing happens");
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_moveriff.riffforge");
            juce::String err; saveProjectFile (p, f, err);
            Project q; loadProjectFile (q, f, err);
            bool same = q.riffs.size() == p.riffs.size() && q.riffSlots() == p.riffSlots();
            for (size_t i = 0; same && i < q.riffs.size(); ++i) same = q.riffs[i].id == p.riffs[i].id && q.riffs[i].colour == p.riffs[i].colour && q.riffs[i].colour >= 0;
            CHECK (same, "move riff: the slots, the order and the colours are saved with the song");
            auto copy = p.duplicateRiff (p.riffs[0], "copy");
            CHECK (copy.colour == -1 && copy.slot == -1, "move riff: a duplicate takes the slot after its riff and that slot's colour, as before");
            f.deleteFile();
        }
        // ---- 2.4.5: SORT in the riff bank: by name (naturally), in song order, or just closing gaps; colours go with
        // the riffs, the song stays, one undo step
        fresh();
        {
            p.riffs.clear();
            for (auto n : { "Riff 10", "Chorus", "Riff 2", "Bridge" }) p.riffs.push_back (p.makeRiff (n));
            p.song.clear();
            p.song.push_back ({ p.riffs[2].id, 1 });   // Riff 2, Riff 10, Riff 2, then Chorus
            p.song.push_back ({ p.riffs[0].id, 2 });
            p.song.push_back ({ p.riffs[2].id, 1 });
            p.song.push_back ({ p.riffs[1].id, 1 });
            h.reset (st);
            p.moveRiff (3, 9);   // gaps: Bridge far away
            const auto song = p.song;
            std::map<juce::String, juce::uint32> colour;
            for (auto& r : p.riffs) colour[r.id] = st.riffColour (r.id).getARGB();
            auto names = [&] { juce::StringArray a; for (auto& r : p.riffs) a.add (r.name); return a.joinIntoString (","); };
            const bool gaps = p.sortRiffs (Project::RiffSort::closeGaps) && names() == "Riff 10,Chorus,Riff 2,Bridge" && p.riffSlots() == std::vector<int> ({ 0, 1, 2, 3 });
            const bool again = ! p.sortRiffs (Project::RiffSort::closeGaps);
            const bool byName = p.sortRiffs (Project::RiffSort::byName) && names() == "Bridge,Chorus,Riff 2,Riff 10";
            const bool bySong = p.sortRiffs (Project::RiffSort::bySong) && names() == "Riff 2,Riff 10,Chorus,Bridge";
            bool kept = p.song == song;
            for (auto& r : p.riffs) kept = kept && st.riffColour (r.id).getARGB() == colour[r.id];
            CHECK (gaps && again && byName && bySong && kept && p.riffSlots() == std::vector<int> ({ 0, 1, 2, 3 }),
                   "sort riffs 2.4.5: close gaps, by name (Riff 2 before Riff 10), by song order (unused last); colours and the song stay (" + names() + ")");
            h.reset (st);   // (the sorts above weren't undo steps)
            h.name ("Sort riffs by name");
            edit ([&] { p.sortRiffs (Project::RiffSort::byName); });
            CHECK (h.undoLabel() == "Sort riffs by name" && names() == "Bridge,Chorus,Riff 2,Riff 10", "sort riffs 2.4.5: one undo step");
            go (false);
            CHECK (names() == "Riff 2,Riff 10,Chorus,Bridge", "sort riffs 2.4.5: undo puts the order back (" + names() + ")");
        }

        // ---- the AMP RACK's and AMP FORGE's edits are steps like any other
        fresh();
        {
            auto& R = st.riff().rack;
            const float gain0 = R.amp.gain;
            for (int k = 1; k <= 5; ++k) { h.name ("Amp gain"); edit ([&] { R.amp.gain = gain0 + (float) k * 0.5f; }); }
            h.name ("Delay on"); edit ([&] { R.delay.on = true; });
            h.name ("Moved Reverb"); edit ([&] { R.moveBlock ("reverb", R.chain().indexOf ("chorus")); });
            CHECK (h.labels().joinIntoString ("|") == "Amp gain|Delay on|Moved Reverb", "tone undo: turning one knob is one step (" + h.labels().joinIntoString ("|") + ")");
            go (false);
            const bool orderBack = st.riff().rack.isStandard() && st.riff().rack.delay.on;
            go (false); const bool delayBack = ! st.riff().rack.delay.on;
            go (false);
            CHECK (orderBack && delayBack && st.riff().rack.amp.gain == gain0 && ! h.canUndo(), "tone undo: each edit undone in turn, back to how it was");
            go (true);
            CHECK (st.riff().rack.amp.gain == gain0 + 2.5f && h.labels().size() == 3, "tone undo: and redone");
        }
        p = Project::createDefault();
    }

    // 2.4.3: the instrument shown on each layer (LayerIcons.h)
    {
        using namespace LayerIcons;
        struct Guess { const char* name; const char* icon; };
        const Guess guesses[] = { { "Rhythm", "electric" }, { "Lead Take 2", "electric" }, { "Guitar_Rhythm.png", "electric" }, { "Bass", "bass" }, { "Bass.png", "bass" },
                                  { "Acoustic L", "acoustic" }, { "Acoustic Bass", "bass" }, { "Bass Drum", "drums" }, { "Backing Vocals", "mic" }, { "Vox 2", "mic" }, { "Grand Piano", "piano" },
                                  { "Synth pad", "synth" }, { "Violins", "strings" }, { "Horns", "brass" }, { "Tenor Sax", "sax" }, { "Shaker", "percussion" }, { "Loop 120", "loop" },
                                  { "Layer 3", "" }, { "take011", "" }, { "Bridge", "" }, { "Embassy", "" }, { "", "" } };
        juce::StringArray wrong;
        for (auto& x : guesses) if (fromWords (x.name) != x.icon) wrong.add (juce::String (x.name) + ": " + fromWords (x.name));
        CHECK (wrong.isEmpty(), "layer icons: guessed from the name " + wrong.joinIntoString (", "));
        CHECK (shown ({}, "Bass") == "bass" && shown ("sax", "Bass") == "sax" && shown ({}, "Layer 3") == "electric" && shown ("from-a-later-version", "Vox") == "mic",
               "layer icons: the picked one, else the name's, else a guitar");

        // every one draws something, inside its area, and no two are the same
        std::vector<juce::Image> drawn;
        juce::StringArray bad;
        for (auto& i : all())
        {
            juce::Image img (juce::Image::ARGB, 40, 40, true);
            { juce::Graphics g (img); draw (g, { 8, 8, 24, 24 }, i.id, juce::Colours::white, juce::Colours::black); }
            int ink = 0, outside = 0;
            for (int y = 0; y < 40; ++y)
                for (int x = 0; x < 40; ++x)
                    if (const auto p = img.getPixelAt (x, y); p.getAlpha() > 8) { if (x < 7 || y < 7 || x > 32 || y > 32) ++outside; else ink += p.getBrightness() > 0.5f; }
            if (ink < 50 || outside > 0) bad.add (juce::String (i.id) + " (" + juce::String (ink) + ", " + juce::String (outside) + ")");
            for (size_t k = 0; k < drawn.size(); ++k)
            {
                int differ = 0;
                for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) differ += std::abs (img.getPixelAt (x, y).getBrightness() - drawn[k].getPixelAt (x, y).getBrightness()) > 0.3f;
                if (differ < 12) bad.add (juce::String (i.id) + " looks like " + all()[k].id);
            }
            drawn.push_back (img);
        }
        CHECK (bad.isEmpty() && drawn.size() == all().size(), "layer icons: " + juce::String ((int) drawn.size()) + " drawings, each its own " + bad.joinIntoString (", "));

        // an icon goes where its layer goes, and is saved with the song
        Project p = Project::createDemo();
        auto& r = p.riffs[0];
        r.mix[1].icon = "acoustic";
        const int take = Project::addTakeLayer (r, 1, 2, "t2");
        CHECK (r.mix[(size_t) take].icon == "acoustic", "layer icons: loop takes have their layer's");
        CHECK (p.duplicateRiff (r, "copy").mix[1].icon == "acoustic", "layer icons: kept when a riff's duplicated");
        Project::removeLayer (r, 0);
        CHECK (r.names[0] == "Lead" && r.mix[0].icon == "acoustic", "layer icons: stay with their layer when another's deleted");
        p.riffs[1].mix[1].icon = "vguitar"; r.mix[0].volume = 0.33f;
        Project::copyMixByName (r, p.riffs[1]);
        CHECK (p.riffs[1].mix[1].volume == 0.33f && p.riffs[1].mix[1].icon == "vguitar", "layer icons: MIX TO ALL RIFFS copies the mix, not the icon");
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_icons.riffforge");
        juce::String err; Project back;
        const bool ok = saveProjectFile (p, f, err) && loadProjectFile (back, f, err);
        CHECK (ok && back.riffs.size() == p.riffs.size() && back.riffs[0].mix[0].icon == "acoustic" && back.riffs[0].mix[1].icon.isEmpty() && back.riffs[1].mix[1].icon == "vguitar",
               "layer icons: saved and opened again " + err);
        f.deleteFile();

        // the picker: every icon and "by its name", and the same for layers of that name elsewhere
        juce::String chosen = "none"; bool every = false;
        {
            LayerIconPicker picker ("Lead", "acoustic", 3);
            picker.onChoose = [&] (const juce::String& i, bool e) { chosen = i; every = e; };
            int buttons = 0; juce::Button* sax = nullptr; juce::ToggleButton* toggle = nullptr;
            for (auto* c : picker.getChildren())
                if (auto* t = dynamic_cast<juce::ToggleButton*> (c)) toggle = t;
                else if (auto* b = dynamic_cast<juce::Button*> (c)) { ++buttons; if (b->getName() == "Sax") sax = b; }
            if (sax != nullptr && sax->onClick) sax->onClick();
            CHECK (buttons == (int) all().size() + 1 && toggle != nullptr && toggle->getButtonText().contains ("3 layers called Lead") && chosen == "sax" && every, "layer icons: the picker");
            LayerIconPicker alone ("Lead", {}, 0);
            int toggles = 0; for (auto* c : alone.getChildren()) toggles += dynamic_cast<juce::ToggleButton*> (c) != nullptr;
            CHECK (toggles == 0, "layer icons: nothing to ask when no other layer has the name");
        }
    }

    // 2.3.3: COMP TAKES with the keyboard: arrows move, Shift stretches, up/down and 1-9 pick the take
    {
        AudioEngine eng;
        juce::ApplicationProperties props;
        juce::PropertiesFile::Options o; o.applicationName = "rf_comp_keys"; o.filenameSuffix = ".settings";
        o.folderName = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_comp_keys").getFullPathName();
        props.setStorageParameters (o);
        AppState st (eng, props);
        st.project = Project::createDefault();
        auto& r = st.project.riffs[0];
        r.bars = 4; r.beatsPerBar = 4; r.bpm = 120;
        r.names = { "Gtr", "Gtr Take 2", "Gtr Take 3" };
        Project::normalise (r);
        const int len = 48000 * 8;
        for (int t = 0; t < 3; ++t)
        {
            auto b = std::make_shared<juce::AudioBuffer<float>> (2, len);
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b->getWritePointer (c), 0.1f * (float) (t + 1), len);
            const auto id = juce::String ("take") + juce::String (t);
            st.project.takes[id] = { b, 48000.0, nullptr };
            r.takes[(size_t) t] = id;
        }
        st.selRiff = r.id;
        {
            CompEditor ed (st, r.id, 0);   // snap: beats, 16 cells
            CHECK (ed.numSources() == 3 && ed.compText() == "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0", "comp keys: three takes, the layer's own everywhere at first");
            const juce::KeyPress right (juce::KeyPress::rightKey), shiftRight (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0);
            ed.keyPressed (right);
            ed.keyPressed (juce::KeyPress ('2'));
            CHECK (ed.compText().startsWith ("0 1 0"), "comp keys: right arrow then 2 puts take 2 on beat 2 (" + ed.compText() + ")");
            ed.keyPressed (shiftRight); ed.keyPressed (shiftRight);
            ed.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            CHECK (ed.compText().startsWith ("0 2 2 2 0"), "comp keys: Shift+right stretches, down picks the next take (" + ed.compText() + ")");
            ed.keyPressed (juce::KeyPress (juce::KeyPress::endKey));
            ed.keyPressed (juce::KeyPress ('3'));
            CHECK (ed.compText().endsWith ("0 2"), "comp keys: End goes to the last beat (" + ed.compText() + ")");
            ed.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            CHECK (ed.compText().endsWith ("0 1"), "comp keys: up picks the take above (" + ed.compText() + ")");
            ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            CHECK (st.riff().takes[0] == "take0", "comp keys: Esc cancels: the layer is as it was");
        }
        {
            CompEditor ed (st, r.id, 0);
            ed.keyPressed (juce::KeyPress ('3'));
            ed.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
            CHECK (st.riff().takes[0] != "take0" && st.project.comps.count (st.riff().takes[0]), "comp keys: Enter keeps the comp on the layer");
        }
        {   // listening to one take on its own, then back to the comp
            st.riff().takes[0] = "take0";
            CompEditor ed (st, r.id, 0);
            ed.keyPressed (juce::KeyPress ('2'));            // a comp: take 2 on beat 1
            const auto comp = ed.layerTakeForTesting();
            ed.listenForTesting (2);
            CHECK (ed.listeningTo() == 2 && ed.layerTakeForTesting() == "take2", "comp listen: the layer plays take 3 on its own");
            ed.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
            CHECK (ed.listeningTo() == -1 && ed.layerTakeForTesting() == comp, "comp listen: Space goes back to the comp");
            ed.keyPressed (juce::KeyPress ('@', juce::ModifierKeys::shiftModifier, '@'));
            CHECK (ed.listeningTo() == 1 && ed.layerTakeForTesting() == "take1", "comp listen: Shift+2 hears take 2");
            ed.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
            ed.keyPressed (juce::KeyPress ('3'));
            CHECK (ed.listeningTo() == -1 && ed.compText().startsWith ("1 2 0") && ed.layerTakeForTesting() != "take1",
                   "comp listen: editing the comp goes back to hearing it (" + ed.compText() + ")");
            ed.listenForTesting (0);
            ed.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
            CHECK (st.riff().takes[0] != "take0" && st.project.comps.count (st.riff().takes[0]), "comp listen: Enter while listening keeps the comp, not the take");
            st.engine.stop();
        }
        juce::File (o.folderName).deleteRecursively();
    }

    // 2.3.3: the safety limiter on the master and exports only touches peaks over -1 dB
    {
        const double sr = 44100; const int n = 44100 * 2;
        const float ceil = juce::Decibels::decibelsToGain (-1.0f);
        auto make = [&] (float quiet, float loud)
        {
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i)
            {
                const float a = (i >= 44100 && i < 44100 + 2205) ? loud : quiet;   // a 50 ms burst at 1 s
                const float v = a * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / (float) sr);
                b.setSample (0, i, v); b.setSample (1, i, -0.8f * v);
            }
            return b;
        };
        auto quiet = make (0.5f, 0.5f), orig = quiet;
        PeakLimiter::processOffline (quiet, sr);
        bool same = true;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) same &= quiet.getSample (c, i) == orig.getSample (c, i);
        CHECK (same, "limiter: audio under -1 dB is left exactly as it is (no compression, no make-up gain)");
        auto loud = make (0.3f, 1.6f), before = loud;
        PeakLimiter::processOffline (loud, sr);
        CHECK (loud.getMagnitude (0, n) <= ceil * 1.0001f, "limiter (export): peaks stay at or under -1 dB (" + juce::String (juce::Decibels::gainToDecibels (loud.getMagnitude (0, n)), 2) + " dB)");
        CHECK (loud.getMagnitude (0, 44100 - 2000) == before.getMagnitude (0, 44100 - 2000), "limiter (export): nothing changes well before a peak");
        CHECK (std::abs (loud.getRMSLevel (0, 44100 + 2205 + 44100 / 2, 4410) - before.getRMSLevel (0, 44100 + 2205 + 44100 / 2, 4410)) < 0.001f,
               "limiter (export): the level comes back after a peak");
        auto live = make (0.3f, 1.6f);
        PeakLimiter lim; lim.prepare (sr);
        for (int s = 0; s < n; s += 512) lim.process (live.getWritePointer (0, s), live.getWritePointer (1, s), juce::jmin (512, n - s));
        CHECK (live.getMagnitude (0, n) <= ceil * 1.0001f, "limiter (live): peaks stay at or under -1 dB");
    }

    // 2.3.3: SETTINGS > FOLDERS
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_folders");
        dir.deleteRecursively(); dir.createDirectory();
        juce::PropertiesFile::Options o; o.applicationName = "rf_folders_test"; o.filenameSuffix = ".settings"; o.folderName = dir.getFullPathName();
        juce::PropertiesFile settings (dir.getChildFile ("t.settings"), o);
        const auto proj = dir.getChildFile ("My Songs"), exp = dir.getChildFile ("Mixes");
        proj.createDirectory(); exp.createDirectory();
        CHECK (Folders::projects (&settings) == Folders::defaultProjects(), "folders: projects default to Documents/RiffForge");
        CHECK (Folders::exports (&settings) == Folders::defaultProjects(), "folders: exports default to the projects folder");
        Folders::choose (&settings, Folders::projectsKey, proj);
        CHECK (Folders::projects (&settings) == proj && Folders::exports (&settings) == proj, "folders: a chosen projects folder is used, and exports follow it");
        Folders::choose (&settings, Folders::exportsKey, exp);
        CHECK (Folders::exports (&settings) == exp && Folders::projects (&settings) == proj, "folders: a chosen exports folder is used on its own");
        exp.deleteRecursively();                                     // e.g. a drive that's unplugged
        CHECK (Folders::isMissing (&settings, Folders::exportsKey) && Folders::exports (&settings) == proj, "folders: a missing exports folder falls back to the projects folder");
        CHECK (Folders::chosen (&settings, Folders::exportsKey) == exp, "folders: ...and is remembered for when it's back");
        settings.setValue (Folders::projectsKey, "relative/path");
        CHECK (Folders::chosen (&settings, Folders::projectsKey) == juce::File() && Folders::projects (&settings) == Folders::defaultProjects(), "folders: a setting that isn't a full path is ignored");
        Folders::choose (&settings, Folders::projectsKey, {});
        CHECK (settings.getValue (Folders::projectsKey).isEmpty(), "folders: RESET clears the choice");
        const auto longPath = juce::File (dir.getFullPathName() + "/a very long folder name/with another long folder name/and the songs");
        const auto sp = Folders::shortPath (longPath, 30);
        CHECK (sp.length() <= 30 && sp.endsWith ("and the songs"), "folders: long paths are shortened, keeping the end");
        dir.deleteRecursively();
    }

    // 2.3.3: the recent projects list (start window and the RECENTS window)
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_recents");
        dir.deleteRecursively(); dir.createDirectory();
        auto a = dir.getChildFile ("A.riffforge"), b = dir.getChildFile ("B.riffforge"), gone = dir.getChildFile ("Gone.riffforge"), c = dir.getChildFile ("C.riffforge");
        a.replaceWithText ("x"); b.replaceWithText ("x"); c.replaceWithText ("x");
        RecentsScreen rs (juce::StringArray { a.getFullPathName(), gone.getFullPathName(), b.getFullPathName(), c.getFullPathName(), "not/absolute" });
        auto& list = rs.list;
        juce::Array<juce::File> opened, removed;
        list.onOpen = [&] (const juce::File& f) { opened.add (f); };
        list.onRemove = [&] (const juce::File& f) { removed.add (f); };
        CHECK (list.numListed() == 4 && list.numMissing() == 1 && list.firstMissing() == 1, "recents: lists absolute paths and flags the missing one");
        list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        list.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        CHECK (opened.size() == 1 && opened[0] == a, "recents: down + Enter opens the first song");
        list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        list.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        CHECK (opened.size() == 1 && list.numListed() == 4, "recents: Enter on a missing song doesn't open it (it asks instead)");
        list.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        list.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        CHECK (list.numListed() == 3 && removed.size() == 1 && removed[0] == b && b.existsAsFile(), "recents: Delete takes a song off the list and leaves the file");
        c.deleteFile();                       // moved away while the window is open
        list.recheckFiles();
        CHECK (list.numMissing() == 2, "recents: a song moved away while the window is open shows as missing");
        CHECK (list.clearMissing() == 2 && list.numListed() == 1 && removed.size() == 3, "recents: CLEAR MISSING removes every missing song from the list");
        CHECK (list.clearMissing() == 0 && list.numListed() == 1, "recents: CLEAR MISSING again does nothing");
        RecentList empty (juce::StringArray {});
        CHECK (empty.numListed() == 0 && ! empty.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "recents: an empty list ignores Enter");
        dir.deleteRecursively();
    }

    // Bloom in the Window writes the labels its own way; every other theme keeps them as they are
    {
        const auto before = Theme::style;
        Theme::apply (Theme::Style::light);
        CHECK (Theme::label ("SAVE AS...") == "SAVE AS...", "bloom theme: other themes keep their capitals");
        Theme::apply (Theme::Style::bloom);
        CHECK (Theme::label ("SAVE AS...") == "Save as..." && Theme::label ("+ ADD LAYER") == "+ Add layer", "bloom theme: labels are in sentence case");
        CHECK (Theme::label ("AMP RACK", true) == "Amp Rack", "bloom theme: tabs capitalise every word");
        CHECK (Theme::label ("TEMPO (BPM)") == "Tempo (BPM)" && Theme::label ("IMPORT MIDI...") == "Import MIDI...", "bloom theme: abbreviations stay in capitals");
        CHECK (Theme::label ("LOAD A") == "Load A" && Theme::label ("USE AS A CAB") == "Use as a cab" && Theme::label ("DOWNLOAD  165 MB") == "Download  165 MB", "bloom theme: a letter on its own, and units");
        CHECK (Theme::label ("1 BAR COUNT-IN") == "1 bar count-in" && Theme::label ("1  RHYTHM") == "1  Rhythm", "bloom theme: numbers and the names after them");
        CHECK (Theme::label ("Modern Dark") == "Modern Dark" && Theme::label ("M") == "M" && Theme::label ("4 / 4") == "4 / 4", "bloom theme: anything else is left alone");
        CHECK (Theme::soft() && Theme::modern() && Theme::isLight && ! Theme::animated(), "bloom theme: a flat, light, still theme");
        Theme::apply (before);
    }
    {   // the file keys' icons: each one parses whole and fills most of its 24-unit grid without leaving it
        for (auto* name : { "new", "recents", "open", "save", "saveAs", "mixDown", "reference", "versions", "help", "guide", "discord" })
        {
            const auto r = Skin::keyIcon (name).path.getBounds();
            CHECK (r.getX() >= -0.5f && r.getY() >= -0.5f && r.getRight() <= 24.5f && r.getBottom() <= 24.5f && r.getWidth() >= 6.0f && r.getHeight() >= 10.0f,
                   "file keys: the " << name << " icon fits its grid (" << r.toString() << ")");
        }
        // the Discord mark is 24 wide and about 18 tall (a little more with its curves' control points);
        // read wrongly (".0741.0741" as one number) its shape falls apart
        const auto d = Skin::keyIcon ("discord").path.getBounds();
        CHECK (Skin::keyIcon ("discord").filled && d.getWidth() > 23.5f && d.getWidth() < 25.0f && d.getHeight() > 17.5f && d.getHeight() < 19.0f,
               "file keys: the Discord mark is whole and filled (" << d.toString() << ")");
        CHECK (! Skin::keyIcon ("save").filled && Skin::keyIcon ("nope").path.isEmpty(), "file keys: the others are lines, and an unknown name draws nothing");
    }
    {   // messages: one look for all of them (Skin::Message); what a note is comes from its words, and an error stays until it is answered
        CHECK (Toast::kindOf ("Couldn't save: the disk is full") == Skin::Message::error && Toast::kindOf ("RiffForge couldn't reopen your audio device") == Skin::Message::error
               && Toast::kindOf ("Export failed: check the folder is writable") == Skin::Message::error
               && Toast::kindOf ("Microphone access is off, so RiffForge can't hear your guitar") == Skin::Message::error
               && Toast::kindOf ("Added Guitar Rig 5") == Skin::Message::done && Toast::kindOf ("Deleted layer Lead") == Skin::Message::done,
               "messages: a note that something couldn't be done or failed is an error, the others aren't");
        bool icons = true;
        for (auto m : { Skin::Message::done, Skin::Message::working, Skin::Message::ask, Skin::Message::error, Skin::Message::info })
        {
            const auto b = Skin::messageIcon (m).getBounds();
            icons = icons && ! Skin::messageIcon (m).isEmpty() && b.getX() >= 0 && b.getY() >= 0 && b.getRight() <= 24.5f && b.getBottom() <= 24.5f && b.getHeight() >= 9.0f;
        }
        CHECK (icons, "messages: every kind has its badge icon, inside its grid");
        CHECK (! Brand::wave().isEmpty() && Brand::pick().getBounds().contains (Brand::wave().getBounds()) && Brand::wave().getLength() > 400.0f,
               "messages: the busy note's badge is the pick with its wave inside");
        juce::Component window;
        window.setSize (1200, 800);
        Toast toast;
        window.addChildComponent (toast);
        toast.show ("Couldn't save: the disk is full");
        const bool errorStays = toast.kind() == Skin::Message::error && toast.staysUntilAnswered();
        toast.show ("Added Guitar Rig 5");
        CHECK (errorStays && toast.kind() == Skin::Message::done && toast.isVisible() && ! toast.staysUntilAnswered(), "messages: an error stays until it is answered, a note goes by itself");
        CHECK (RFLook::takesAway ("Delete") && RFLook::takesAway ("Don't save") && RFLook::takesAway ("Replace") && ! RFLook::takesAway ("Save") && ! RFLook::takesAway ("OK"),
               "messages: a key that takes something away is red in a question, the others aren't");
        BusyNote note;
        note.show (window, "Loading plugins", "Guitar Rig 5", 0.25f, "3 of 23");
        const auto withBar = note.card();
        note.show (window, "Opening My Song...");
        CHECK (note.isVisible() && note.getBounds() == window.getLocalBounds() && withBar.getHeight() > note.card().getHeight() && note.card().getBottom() < 800.0f && note.card().getCentreX() == 600.0f,
               "messages: the busy note is a card at the foot of the window, taller when it has a bar");
    }
    {   // the app icon in the header: made smaller without leaving pixels out (that gave it jagged edges)
        juce::Image board (juce::Image::ARGB, 1024, 1024, true);
        {
            juce::Image::BitmapData d (board, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < 1024; ++y)
                for (int x = 0; x < 1024; ++x) d.setPixelColour (x, y, (x + y) % 2 ? juce::Colours::white : juce::Colours::black);
        }
        for (int size : { 50, 64, 75, 100 })
        {
            const auto small = Brand::shrink (board, size, size);
            int lo = 255, hi = 0, alpha = 255;
            for (int y = 0; y < small.getHeight(); ++y)
                for (int x = 0; x < small.getWidth(); ++x)
                {
                    const auto c = small.getPixelAt (x, y);
                    lo = juce::jmin (lo, (int) c.getRed()); hi = juce::jmax (hi, (int) c.getRed()); alpha = juce::jmin (alpha, (int) c.getAlpha());
                }
            CHECK (small.getWidth() == size && small.getHeight() == size && lo >= 122 && hi <= 133 && alpha == 255,
                   "icon: a fine pattern at " << size << " px becomes an even grey (" << lo << " to " << hi << ")");
        }
        const auto mark = Brand::projectMark().bold.getBounds().getUnion (Brand::projectMark().light.getBounds());
        CHECK (mark.getX() >= 0 && mark.getY() >= 0 && mark.getRight() <= 220 && mark.getRight() > 215 && mark.getBottom() <= 34, "header: the project lettering fits above the transport keys");
    }

    // 2.4.5: Share to CloudForge (hidden for now): the waveform file, the song details, the account
    {
        const double sr = 1000;
        juce::AudioBuffer<float> b (2, 2000);
        b.clear();
        b.setSample (0, 10, 0.5f);       // first slice
        b.setSample (1, 1999, -0.8f);    // last slice, right channel, negative
        b.setSample (0, 1000, 1.7f);     // over full scale: shown as 1
        const auto j = juce::JSON::parse (CloudShare::peaksJson (b, sr, 4));
        const auto* peaks = j.getProperty ("peaks", {}).getArray();
        CHECK ((int) j.getProperty ("version", 0) == 1 && std::abs ((double) j.getProperty ("duration", 0) - 2.0) < 1e-6,
               "cloudforge: the waveform file has its version and the song's length");
        CHECK (peaks != nullptr && peaks->size() == 4 && std::abs ((double) (*peaks)[0] - 0.5) < 1e-3 && (double) (*peaks)[1] == 0.0
                   && std::abs ((double) (*peaks)[2] - 1.0) < 1e-3 && std::abs ((double) (*peaks)[3] - 0.8) < 1e-3,
               "cloudforge: each peak is the loudest sample of its slice, either channel, 0 to 1");
        const auto big = juce::JSON::parse (CloudShare::peaksJson (juce::AudioBuffer<float> (2, 44100 * 600), 44100.0));
        CHECK (big.getProperty ("peaks", {}).size() == CloudShare::peakCount
                   && juce::JSON::toString (big, true).getNumBytesAsUTF8() < (size_t) CloudShare::maxPeaksBytes,
               "cloudforge: a 10-minute song's waveform fits the site's limit");

        CloudShare::Song song;
        song.title = "  My Song  ";
        song.genre = "Metal";
        song.tempoBpm = 120.456;
        song.durationSec = 184.23;
        const auto withProject = juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 9000));
        const auto without = juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 0));
        CHECK (withProject.getProperty ("title", {}).toString() == "My Song" && withProject.getProperty ("genre", {}).toString() == "Metal"
                   && std::abs ((double) withProject.getProperty ("tempo_bpm", 0) - 120.46) < 1e-9
                   && ! withProject.hasProperty ("description") && ! withProject.hasProperty ("musical_key"),
               "cloudforge: the song details are trimmed and empty ones left out");
        CHECK ((int) withProject.getProperty ("files", {}).getProperty ("project", 0) == 9000 && (int) without.getProperty ("files", {}).getProperty ("ogg", 0) == 4000
                   && ! without.getProperty ("files", {}).hasProperty ("project"),
               "cloudforge: the project is only declared when it's shared");

        // 2.4.5: what CloudForge shows about the song: kit and bass credits, TONE3000 sources, app version; project_info
        {
            const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-cf-details-" + juce::String (juce::Random().nextInt64()));
            ToneLibrary::get().setRoot (tmp);
            ToneInfo meta; meta.source = "tone3000"; meta.creator = "amp_guy"; meta.license = "cc-by"; meta.t3kTone = "101";
            meta.url = "https://www.tone3000.com/tones/plexi-crunch-101";
            juce::MemoryBlock fake; fake.setSize (64, true); fake[0] = 'x';
            juce::String err;
            const auto toneId = ToneLibrary::get().addData (fake, "Plexi.nam", meta, err);
            Project pr;
            pr.riffs.push_back (Riff {});
            pr.riffs[0].id = "r1";
            pr.riffs[0].rack.amp.source = "nam"; pr.riffs[0].rack.amp.nam = toneId; pr.riffs[0].rack.amp.namName = "Plexi";
            pr.riffs[0].rack.cab.source = "ir"; pr.riffs[0].rack.cab.ir = "tffffffffffffffff"; pr.riffs[0].rack.cab.irName = "Mine";   // (not from TONE3000)
            PluginSlotState ps; ps.name = "Big Plugin"; ps.stateBase64 = "SECRETSTATE";
            pr.plugins.push_back (ps);   // (the guitar's chain)
            pr.drumKit = "Black Pearl"; pr.bassInstrument = Basses::defaultBass();
            const auto v = projectJson (pr);
            const auto credits = v.getProperty ("credits", {});
            const auto amp = v["riffs"][0]["rack"]["amp"], cab = v["riffs"][0]["rack"]["cab"];
            const auto t = amp.getProperty ("tone3000", {});
            CHECK (v.getProperty ("appVersion", "").toString().isNotEmpty()
                       && credits["drumKit"]["licence"].toString() == "CC BY-SA 3.0" && credits["drumKit"]["licenceUrl"].toString().startsWith ("https://")
                       && credits["bassInstrument"]["credit"].toString().contains ("Karoryfer") && credits["bassInstrument"]["homepage"].toString().startsWith ("https://"),
                   "cloudforge 2.4.5: project.json credits the drum kit and the bass, and says which RiffForge made it");
            CHECK (toneId.isNotEmpty() && t["id"].toString() == "101" && t["author"].toString() == "amp_guy" && t["licence"].toString() == "CC BY 4.0"
                       && t["url"].toString() == meta.url && ! cab.hasProperty ("tone3000"),
                   "cloudforge 2.4.5: an amp with a TONE3000 capture says where it came from (author, licence, link); your own IR doesn't");
            pr.drumKit = Kits::classic;
            CHECK (! projectJson (pr).getProperty ("credits", {}).hasProperty ("drumKit"), "cloudforge 2.4.5: the synthesized kit has nothing to credit");
            // the details sent when the project isn't shared: no plugin settings, and only when the project isn't uploaded
            const auto info = projectJson (pr, nullptr, true);
            CHECK (juce::JSON::toString (info).contains ("Big Plugin") && ! juce::JSON::toString (info).contains ("SECRETSTATE")
                       && juce::JSON::toString (projectJson (pr)).contains ("SECRETSTATE"),
                   "cloudforge 2.4.5: project_info keeps which plugins are used but not their saved settings");
            CloudShare::Song withInfo = song; withInfo.projectInfo = info;
            const auto noProject = juce::JSON::parse (CloudShare::songJson (withInfo, 4000, 200, 0));
            const auto shared = juce::JSON::parse (CloudShare::songJson (withInfo, 4000, 200, 9000));
            CHECK (noProject["project_info"]["riffs"].size() == 1 && ! shared.hasProperty ("project_info") && ! without.hasProperty ("project_info"),
                   "cloudforge 2.4.5: the song's details go with the upload when the project file isn't shared");
            {   // sharing: nothing about this computer's folders goes along, and the song itself isn't changed
                juce::PluginDescription d;
                d.name = "Big Plugin"; d.pluginFormatName = "VST3"; d.uniqueId = 77; d.manufacturerName = "Maker";
                d.fileOrIdentifier = "C:\\Users\\Someone\\Plugins\\Big Plugin.vst3";
                Project mine = pr;
                mine.plugins[0].descriptionXml = d.createXml()->toString();
                mine.drumPlugin = mine.plugins[0];
                mine.riffs[0].fxPlugins.push_back (mine.plugins[0]);
                d.pluginFormatName = "AudioUnit"; d.fileOrIdentifier = "AudioUnit:Effects/aufx,abcd,Mfgr";
                mine.riffs[0].drumPlugins.push_back ({ d.createXml()->toString(), d.name, {}, false });
                mine.referenceFile = "/home/someone/Music/ref.wav";
                mine.importedFrom = importMark ("RiffWorks", "Secret Song.rws");
                Project sent = mine;
                prepareForSharing (sent);
                const auto text = juce::JSON::toString (projectJson (sent)), infoText = juce::JSON::toString (projectJson (sent, nullptr, true));
                juce::PluginDescription back;
                const auto xml = juce::parseXML (sent.riffs[0].fxPlugins[0].descriptionXml);
                CHECK (! text.containsIgnoreCase ("someone") && ! infoText.containsIgnoreCase ("someone") && ! text.contains ("Secret Song") && ! text.contains ("ref.wav")
                           && text.contains ("SECRETSTATE") && text.contains ("AudioUnit:Effects/aufx,abcd,Mfgr"),
                       "cloudforge 2.4.5: a shared project and its details leave out this computer's folders, the reference track and the RiffWorks file's name");
                CHECK (xml != nullptr && back.loadFromXml (*xml) && back.fileOrIdentifier == "Big Plugin.vst3" && back.uniqueId == 77 && back.name == "Big Plugin"
                           && mine.plugins[0].descriptionXml.contains ("Someone") && mine.referenceFile.isNotEmpty(),
                       "cloudforge 2.4.5: the plugins keep their names and ids, and the song on this computer stays as it was");
            }
            // songs imported from RiffWorks keep that mark through saves
            pr.importedFrom = importMark ("RiffWorks", "Nov - Ants Bass.rws");
            const auto saved = tmp.getChildFile ("imported.riffforge");
            Project back;
            juce::String e2;
            const bool ok = saveProjectFile (pr, saved, e2) && loadProjectFile (back, saved, e2);
            const auto mark = projectJson (back).getProperty ("importedFrom", {});
            CHECK (ok && mark["app"].toString() == "RiffWorks" && mark["file"].toString() == "Nov - Ants Bass.rws"
                       && mark["importedAt"].toString().length() == 10 && mark["appVersion"].toString().isNotEmpty()
                       && ! projectJson (Project {}).hasProperty ("importedFrom"),
                   "cloudforge 2.4.5: a song imported from RiffWorks keeps an importedFrom mark through saves; others have none");
            ToneLibrary::get().setRoot ({});
            tmp.deleteRecursively();
        }

        {
            const auto with = CloudShare::uploadSummary (true, "@marcus"), without = CloudShare::uploadSummary (false, {});
            CHECK (with.contains ("@marcus") && with.contains ("every recording") && with.contains ("rules") && with.contains ("public")
                       && without.contains ("not uploaded") && without.contains ("Remixing is off") && with.contains ("allow remixing") && ! without.contains ("every recording") && without.contains ("your account"),
                   "cloudforge 2.4.5: the box before every upload says what's sent (the recordings only when the project is included) and links the rules");
            const auto riffBox = CloudShare::uploadSummary (true, {}, false, true);
            CloudShare::Song riffSong = song; riffSong.riff = true; riffSong.durationSec = 24.0; riffSong.riffBars = 8; riffSong.riffMeter = "7/8";
            const auto riffJson = juce::JSON::parse (CloudShare::songJson (riffSong, 4000, 200, 0));
            CHECK (riffBox.contains ("This riff") && riffBox.contains ("not the rest of the song") && ! riffBox.contains ("The whole song")
                       && riffJson["kind"].toString() == "riff" && ! juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 0)).hasProperty ("kind") && (double) riffJson["duration_seconds"] == 24.0 && (int) riffJson["riff_bars"] == 8 && riffJson["riff_meter"].toString() == "7/8",
                   "cloudforge 2.4.5: sharing one riff says so in the box and sends kind riff (songs send no kind, as before)");
            {   // tunings and guitars: CloudForge's lists (built-in copy until the site answers), sent only when picked
                const auto site = CloudShare::parseInstruments (juce::JSON::parse (R"({"tunings":["E Standard","Drop D","New One"],"max_tunings":4})"));
                const auto none = CloudShare::parseInstruments ({});
                CloudShare::Song picked = song; picked.tunings = { "Drop D", "E Standard" }; picked.guitars = { "Electric 7 String" };
                const auto pj = juce::JSON::parse (CloudShare::songJson (picked, 4000, 200, 0));
                CHECK (site.tunings.size() == 3 && site.tunings.contains ("New One") && site.maxTunings == 4 && site.guitars.contains ("Bass 5 String")
                           && none.tunings.contains ("DADGAD") && none.maxTunings == 6
                           && pj["tunings"].size() == 2 && pj["guitars"][0].toString() == "Electric 7 String"
                           && ! juce::JSON::parse (CloudShare::songJson (song, 4000, 200, 0)).hasProperty ("tunings"),
                       "cloudforge 2.4.5: tunings and guitars come from the site's lists (the app's copy until then) and are sent only when picked");
            }
            const auto imported = CloudShare::uploadSummary (false, {}, true);
            const auto mark = importMarkForSharing (importMark ("RiffWorks", "Secret Song.rws"));
            CHECK (imported.contains ("report card") && ! with.contains ("report card") && mark["app"].toString() == "RiffWorks" && ! mark.hasProperty ("file"),
                   "cloudforge 2.4.5: for a RiffWorks import the box also names the import report card; the RiffWorks file's name isn't uploaded");
        }
        CHECK (CloudShare::genres().size() == 51 && CloudShare::genres()[0] == "Rock" && CloudShare::genres()[50] == "Other"
                   && CloudShare::matchGenre ("  hip hop ") == "Hip Hop" && CloudShare::matchGenre ("r&b") == "R&B" && CloudShare::matchGenre ("Rock, metal").isEmpty(),
               "cloudforge 2.4.5: the Share window offers CloudForge's 51 genres; an old typed-in genre is kept only if it's one of them");

        {   // explicit songs: sent only when ticked, with the site's names for the topics
            CloudShare::Song s; s.title = "T"; s.explicitTopics = { "Suicide or self-harm", "Alcohol or drugs", "nope" };
            const auto off = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 0));
            s.explicitSong = true;
            const auto on = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 0));
            CHECK (! off.hasProperty ("explicit") && ! off.hasProperty ("explicit_topics") && (bool) on["explicit"] && on["explicit_topics"].size() == 2
                       && on["explicit_topics"][0].toString() == "drugs" && on["explicit_topics"][1].toString() == "self_harm",
                   "cloudforge 2.4.5: Explicit and its topics are sent only when it's ticked, under the site's names");
            const auto clean = CloudShare::uploadSummary (false, {}), marked = CloudShare::uploadSummary (true, {}, false, true, true, { "Violence" });
            CHECK (clean.contains ("tick Explicit") && ! clean.contains ("already downloaded") && ! marked.contains ("tick Explicit")
                       && marked.contains ("explicit (Violence)") && marked.contains ("everything in this riff") && marked.contains ("already downloaded"),
                   "cloudforge 2.4.5: the box before an upload covers explicit songs, and says downloaded projects stay with people");
        }
        {   // the silent end of a render is cut, but not the music or an echo that's still fading
            auto ends = [] (double music, double echo)
            {
                juce::AudioBuffer<float> b (2, (int) (44100 * (music + 2.0)));
                b.clear();
                for (int i = 0; i < (int) (44100 * echo); ++i) b.setSample (1, (int) (44100 * music) + i, 0.01f);
                CloudShare::trimSilentEnd (b, 44100.0, (juce::int64) (44100 * music));
                return b.getNumSamples() / 44100.0;
            };
            CHECK (std::abs (ends (3.0, 0.0) - 4.0) < 0.001 && std::abs (ends (3.0, 0.5) - 4.5) < 0.001 && std::abs (ends (3.0, 2.0) - 5.0) < 0.001,
                   "cloudforge 2.4.5: a shared song ends with the music, not with silence");
            juce::AudioBuffer<float> riff (2, 44100 * 70);
            riff.clear();
            for (int i = 0; i < 44100 * 70; ++i) riff.setSample (0, i, 0.01f);   // (a riff ringing past the site's limit)
            CloudShare::trimSilentEnd (riff, 44100.0, 44100 * 60, 60.9);
            CHECK (riff.getNumSamples() == (int) (60.9 * 44100) && riff.getSample (0, riff.getNumSamples() - 1) == 0.0f,
                   "cloudforge 2.4.5: a riff's ring-out stays within the site's riff limit, and fades at the end");
        }
        {   // MIX DOWN: a second of quiet kept after the last sound, a quiet tail (-70 dB) counts, and never past the render
            juce::AudioBuffer<float> b (2, 44100 * 6);
            b.clear();
            for (int i = 0; i < 22050; ++i) b.setSample (0, 44100 * 4 + i, 0.01f);      // an echo ringing 0.5 s past the music
            for (int i = 0; i < 22050; ++i) b.setSample (1, 44100 * 4 + 22050 + i, 0.0003f);   // ...fading to -70 dB for 0.5 s more
            juce::AudioBuffer<float> quiet (2, 44100 * 6);
            quiet.clear();
            CHECK (Export::soundEnds (b, 44100.0, 44100 * 4) == 44100 * 6 && Export::soundEnds (quiet, 44100.0, 44100 * 4) == 44100 * 5
                       && Export::soundEnds (b, 44100.0, 44100 * 4, 0.25) == 44100 * 5 + 11025,
                   "mixdown 2.4.5: an export ends a second after the last sound, quiet tails included, not with 2 seconds of silence");
            juce::AudioBuffer<float> faded (b);
            Export::cutTo (faded, 44100 * 5, 44100.0, true);
            CHECK (Export::endingLength (quiet, 44100.0, 44100 * 4, Export::Ending::ringOut) == 44100 * 5
                       && Export::endingLength (b, 44100.0, 44100 * 4, Export::Ending::exactLength) == 44100 * 4 && Export::endingNames().size() == 3
                       && (int) Export::Ending::exactLength == 0 && Export::endingNames()[0].startsWith ("Exact length")
                       && faded.getNumSamples() == 44100 * 5 && faded.getSample (1, 44100 * 5 - 1) == 0.0f && faded.getSample (1, 44100 * 4 + 30000) > 0.0f,
                   "mixdown 2.4.5: the Ending menu rings out (with a tiny fade) or stops at the last bar");
        }
        {   // uploads: each file's fingerprint, which failures are sent again, and a publish whose answer was lost
            const auto f = juce::File::createTempFile (".bin");
            f.replaceWithText ("abc");
            auto resp = [] (int status, const char* body) { Http::Response r; r.status = status; r.body.append (body, strlen (body)); return r; };
            CHECK (CloudShare::sha256Hex (f) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
                       && CloudShare::worthRetrying (resp (0, "")) && CloudShare::worthRetrying (resp (503, "{}"))
                       && CloudShare::worthRetrying (resp (422, R"({"code":"checksum_mismatch"})"))
                       && ! CloudShare::worthRetrying (resp (415, R"({"code":"wrong_file_type"})")) && ! CloudShare::worthRetrying (resp (413, "{}"))
                       && ! CloudShare::worthRetrying (resp (401, "{}"))
                       && CloudShare::alreadyPublished (resp (409, R"({"code":"already_published"})")) && ! CloudShare::alreadyPublished (resp (409, "{}")),
                   "cloudforge 2.4.5: uploads carry a fingerprint, send a failed file again, and count an already-published song as shared");
            f.deleteFile();
        }
        {   // connecting says which computer it is
            const auto r = CloudShare::linkRequest (" STUDIO-PC ");
            CHECK (r["app"].toString() == CloudShare::appName() && CloudShare::appName().startsWith ("RiffForge ") && CloudShare::appName().contains (" on ")
                       && r["device"].toString() == "STUDIO-PC" && ! CloudShare::linkRequest ({}).hasProperty ("device"),
                   "cloudforge 2.4.5: connecting sends the computer's name and system");
        }
        {   // remixes: the original is sent with the song, and a shared project carries an id that finds it again
            const auto found = CloudShare::parseRemixSources (juce::JSON::parse (R"({"songs":[{"id":"abc","title":"Copper Sky","artist":"Ben R","username":"benr","genre":"Blues","play_count":1,"explicit":true},{"title":"no id"}]})"));
            CHECK (found.songs.size() == 1 && found.songs[0].isExplicit && found.songs[0].info.contains ("Blues") && found.songs[0].info.endsWith ("1 listen")
                       && CloudShare::parseRemixSources ({}).songs.empty(),
                   "cloudforge 2.4.5: the songs a remix can be of are read from the site's answer");
            CloudShare::Song s; s.title = "T"; s.sharedId = "11111111-2222-3333-4444-555555555555";
            const auto plain = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 0));
            s.remixOf = found.songs[0].id;
            const auto remix = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 10));
            const auto box = CloudShare::uploadSummary (true, {}, false, false, false, {}, found.songs[0]);
            CHECK (! plain.hasProperty ("remix_of") && ! plain.hasProperty ("share_id") && remix["remix_of"].toString() == "abc" && remix["share_id"].toString() == s.sharedId
                       && box.contains ("remix of \"Copper Sky\" by Ben R") && ! CloudShare::uploadSummary (true, {}).contains ("a remix of"),
                   "cloudforge 2.4.5: a remix names its original, in the upload and in the box before it");
            Project p = Project::createDefault(), back;
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf-shared-id.riffforge");
            juce::String err;
            p.sharedId = s.sharedId;
            const bool kept = saveProjectFile (p, file, err) && loadProjectFile (back, file, err) && back.sharedId == s.sharedId;
            p.sharedId = "not an id";
            const bool dropped = saveProjectFile (p, file, err) && loadProjectFile (back, file, err) && back.sharedId.isEmpty();
            file.deleteFile();
            p.sharedId = s.sharedId;
            prepareForSharing (p);
            CHECK (kept && dropped && p.sharedId.isEmpty(), "cloudforge 2.4.5: a downloaded project keeps its CloudForge id through saves, and sharing starts a new one");
        }
        {   // Allow remixing goes with the project; Cancel stops before anything is sent
            CloudShare::Song s; s.title = "T"; s.allowRemix = true;
            const auto on = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 10)), noFile = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 0));
            s.allowRemix = false;
            const auto off = juce::JSON::parse (CloudShare::songJson (s, 10, 10, 0));
            CHECK ((bool) on["allow_remix"] && off.hasProperty ("allow_remix") && ! (bool) off["allow_remix"] && ! (bool) noFile["allow_remix"],
                   "cloudforge 2.4.5: Allow remixing is sent with the song, on only when the project goes too");
            int steps = 0;
            const auto r = CloudShare::share ({ "rfk_x", "me", {} }, s, {}, [&] (const juce::String&, double) { ++steps; }, [] { return true; });
            CHECK (! r.ok && ! r.signedOut && steps == 0 && r.error.startsWith ("Cancelled"), "cloudforge 2.4.5: Cancel stops an upload, and nothing is published");
        }

       #if JUCE_WINDOWS
        {   // the real one, under a name of its own (Windows only: macOS and Linux may ask to unlock theirs)
            auto& real = SecretStore::store();
            const std::string name = "RiffForgeTest", value = "rfk_" + std::string (64, 'a');
            real.remove (name);
            const bool wrote = real.write (name, "first") && real.write (name, value) && real.read (name) == value;
            real.remove (name);
            CHECK (wrote && real.read (name).empty(), "cloudforge 2.4.5: Windows Credential Manager keeps the key, and forgets it");
        }
       #endif
        // (from here on, never the computer's real password store: a pretend one, which can be missing)
        std::map<std::string, std::string> secrets;
        bool haveStore = false;
        SecretStore::store() = { [&] (const std::string& n, const std::string& v) { if (haveStore) secrets[n] = v; return haveStore; },
                                 [&] (const std::string& n) { return secrets.count (n) ? secrets[n] : std::string(); },
                                 [&] (const std::string& n) { secrets.erase (n); } };
        juce::PropertySet settings;
        CHECK (! CloudShare::loadAccount (settings).connected(), "cloudforge: not connected to start with");
        CloudShare::saveAccount (settings, { "rfk_abc", "marcus", "Marcus" });
        const auto acc = CloudShare::loadAccount (settings);
        CHECK (acc.connected() && acc.username == "marcus" && acc.shownName() == "Marcus (@marcus)", "cloudforge: the connection is remembered");
        CloudShare::saveAccount (settings, {});
        CHECK (! CloudShare::loadAccount (settings).connected() && ! settings.containsKey ("cloudForgeUser"), "cloudforge: disconnecting forgets the key");
        {   // 2.4.5: the key in the system's password store
            CloudShare::saveAccount (settings, { "rfk_old", "marcus", "Marcus" });
            CHECK (settings.getValue ("cloudForgeKey") == "rfk_old" && secrets.empty(), "cloudforge 2.4.5: with no password store the key stays in the settings");
            haveStore = true;
            const auto moved = CloudShare::loadAccount (settings);
            CHECK (moved.key == "rfk_old" && moved.username == "marcus" && ! settings.containsKey ("cloudForgeKey") && secrets["cloudForgeKey"] == "rfk_old"
                       && CloudShare::loadAccount (settings).key == "rfk_old", "cloudforge 2.4.5: a key in the settings moves to the password store");
            const juce::int64 now = juce::Time::currentTimeMillis(), day = 24 * 60 * 60 * 1000;
            auto aged = moved;
            aged.keyTimeMs = now - 29 * day;
            const bool fresh = ! CloudShare::renewalDue (aged, now) && ! CloudShare::renewalDue ({}, now);
            aged.keyTimeMs = now - 31 * day;
            CHECK (fresh && CloudShare::renewalDue (aged, now) && CloudShare::renewalDue (moved, now), "cloudforge 2.4.5: a key is renewed after 30 days, or when its age isn't known");
            CloudShare::saveAccount (settings, { "rfk_mine", "marcus", "Marcus", now });
            CHECK (CloudShare::loadAccount (settings).keyTimeMs == now, "cloudforge 2.4.5: the key's age is remembered");
            secrets["cloudForgeKey"] = "rfk_newer";   // (another copy of RiffForge renewed it)
            CloudShare::forgetAccount (settings, "rfk_mine");
            const bool kept = CloudShare::loadAccount (settings).key == "rfk_newer";
            CloudShare::forgetAccount (settings, "rfk_newer");
            CHECK (kept && ! CloudShare::loadAccount (settings).connected() && secrets.empty() && ! settings.containsKey ("cloudForgeKeyStored"),
                   "cloudforge 2.4.5: a refused key is forgotten, but not a newer one saved by another copy of RiffForge");
        }
        CHECK (CloudShare::siteUrl() == "https://thecloudforge.io", "cloudforge: points at the live site");
    }

    // 2.4.5: Send feedback: what's sent, the email check, the log's end
    {
        Feedback::Items items { { "audio_driver", "Audio driver", "ASIO" }, { "sample_rate", "Sample rate (Hz)", 48000.0 },
                                { "latency_calibrated", "Latency calibrated", true } };
        const auto j = juce::JSON::parse (Feedback::requestJson (Feedback::Kind::idea, "  More amps please  ", "", "2.4.5-beta.2", "Windows 11 (64-bit)", items, {}));
        CHECK (j.getProperty ("kind", {}).toString() == "idea" && j.getProperty ("message", {}).toString() == "More amps please"
                   && j.getProperty ("app_version", {}).toString() == "2.4.5-beta.2" && j.getProperty ("os", {}).toString() == "Windows 11 (64-bit)",
               "feedback: the kind, message, version and system are sent");
        const auto d = j.getProperty ("diagnostics", {});
        CHECK (d.getProperty ("audio_driver", {}).toString() == "ASIO" && (double) d.getProperty ("sample_rate", 0) == 48000.0
                   && (bool) d.getProperty ("latency_calibrated", false) && ! j.hasProperty ("email") && ! j.hasProperty ("log"),
               "feedback: audio settings go along; no email or log unless given");
        const auto withMail = juce::JSON::parse (Feedback::requestJson (Feedback::Kind::bug, "x", " me@example.com ", "2.4.5", "Linux", {}, "line"));
        CHECK (withMail.getProperty ("email", {}).toString() == "me@example.com" && withMail.getProperty ("log", {}).toString() == "line"
                   && withMail.getProperty ("kind", {}).toString() == "bug",
               "feedback: an email address and the log go when given");
        CHECK (Feedback::describe (items) == "Audio driver: ASIO\nSample rate (Hz): 48000\nLatency calibrated: yes", "feedback: the window lists what's sent in plain words");
        CHECK (Feedback::validEmail ("a@b.co") && ! Feedback::validEmail ("nope") && ! Feedback::validEmail ("a b@c.com")
                   && ! Feedback::validEmail ("a@b") && ! Feedback::validEmail ("a@@b.com"),
               "feedback: email addresses are checked before sending");

        juce::TemporaryFile tmp (".txt");
        juce::String log;
        for (int i = 0; i < 3000; ++i) log << "line " << i << " of the diagnostic log\n";
        tmp.getFile().replaceWithText (log);
        const auto tail = Feedback::logTail (tmp.getFile(), 1000);
        CHECK (tail.length() <= 1000 && tail.startsWith ("line ") && tail.trimEnd().endsWith ("line 2999 of the diagnostic log"),
               "feedback: the log's end is sent, starting at a whole line");
        CHECK (Feedback::logTail (juce::File()).isEmpty(), "feedback: no log file, nothing added");
        juce::AudioDeviceManager dm;
        const auto none = Feedback::collect (dm, 12, false);
        CHECK (! none.empty() && none.front().key == "audio_driver"
                   && std::any_of (none.begin(), none.end(), [] (auto& i) { return i.key == "latency_offset_ms" && (int) i.value == 12; }),
               "feedback: settings are collected even with no device open");
    }

    // 1.9.7: quitting crashed on macOS because the TONE3000 threads were only stopped by exit()
    {
        auto& t3k = T3k::Session::get();
        const auto t0 = juce::Time::getMillisecondCounter();
        t3k.shutdown();
        CHECK (juce::Time::getMillisecondCounter() - t0 < 5000, "quit: TONE3000's background threads stop when the app shuts down");
        bool called = false;
        t3k.image ("https://example.invalid/x.png", [&] (juce::Image) { called = true; });
        juce::Thread::sleep (100);
        CHECK (! called, "quit: nothing new starts after shutdown");
        t3k.shutdown();   // twice is fine
    }

    // ---- 2.4.6: a riff with nothing on it: the metronome and the count-in are heard, and Space plays it
    {
        std::cout << "\nBlank riff\n";
        auto proj = Project::createDefault();
        proj.riffs[0].drums.enabled = false;
        proj.metronome = true; proj.countInBars = 1;
        const auto id = proj.riffs[0].id;
        // how many of the first beats start a click (with nothing else playing)
        auto clicks = [&] (bool record, int beats)
        {
            const double beatDur = 48000.0 * 60.0 / proj.riffs[0].beatBpm();
            const int beat = (int) beatDur;
            AudioEngine eng; FakeDevice dev;
            eng.setProject (&proj);
            eng.audioDeviceAboutToStart (&dev);
            eng.setInputEnabled (true);
            eng.projectChanged();
            juce::String err;
            if (! (record ? eng.record (0, id, err) : eng.play (PlayMode::loop, id))) return -1;
            std::vector<float> in (256, 0.0f), l (256), r (256), heard;
            const float* ins[] = { in.data(), in.data() };
            float* outs[] = { l.data(), r.data() };
            while ((double) heard.size() < beats * beatDur + 1) { eng.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, 256, {}); heard.insert (heard.end(), l.begin(), l.end()); }
            eng.stop();
            eng.audioDeviceStopped();
            int n = 0;
            for (int b = 0; b < beats; ++b)
            {
                float on = 0, rest = 0;
                for (int i = 0; i < beat; ++i) (i < beat / 4 ? on : rest) = juce::jmax (i < beat / 4 ? on : rest, std::abs (heard[(size_t) (std::llround (b * beatDur) + i)]));
                n += on > 0.05f && rest < 0.01f ? 1 : 0;
            }
            return n;
        };
        CHECK (clicks (false, 8) == 8, "blank riff: the metronome clicks on every beat while it plays");
        Project::addLayer (proj.riffs[0]);
        CHECK (clicks (true, 12) == 12, "blank riff: the count-in and the metronome click while its first take records");
        proj.metronome = false;
        CHECK (clicks (false, 8) == 0 && clicks (true, 12) == 4, "blank riff: with the metronome off, only the count-in clicks");
        // at 84 BPM with a 256 buffer, beat 15 lands (rounded up) on the first sample of a block
        proj.metronome = true;
        proj.bpm = proj.riffs[0].bpm = 84;
        CHECK (clicks (false, 16) == 16, "the metronome doesn't skip a beat that falls on the edge of a block");
        proj.countInBars = 4;
        CHECK (clicks (true, 20) == 20, "nor does the count-in");

        AudioEngine eng;
        juce::ApplicationProperties props;
        AppState st (eng, props);
        st.project = Project::createDefault();
        CHECK (! st.playsSong(), "Space plays the riff to begin with");
        st.mode = PlayMode::song;
        CHECK (! st.playsSong(), "after the song's PLAY key on an empty song, Space still plays the riff");
        st.project.song.push_back (SongBlock { st.project.riffs[0].id, 1 });
        CHECK (st.playsSong(), "a song with riffs in it plays with Space");
    }

    std::cout << (failures ? "\nSOME TESTS FAILED\n" : "\nALL TESTS PASSED\n");
    return failures ? 1 : 0;
}
