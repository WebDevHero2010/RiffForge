// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// Headless checks for the engine: rendering, drums, amp rack, save/load round trip.
#include <JuceHeader.h>
#include "Project.h"
#include "Drums.h"
#include "AmpRack.h"
#include "Engine.h"

static int failures = 0;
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

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto p = Project::createDefault();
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

    // stems
    juce::AudioBuffer<float> drums, t1, t2;
    renderOffline (p, p.songSegments(), -2, 48000, drums);
    renderOffline (p, p.songSegments(), 0, 48000, t1);
    renderOffline (p, p.songSegments(), 1, 48000, t2);
    CHECK (peakOf (drums) > 0.1f, "drum stem has audio (" + juce::String (peakOf (drums), 3) + ")");
    CHECK (std::abs (peakOf (t1) - 0.3f * 0.8f) < 0.02f, "track 1 stem at its volume (" + juce::String (peakOf (t1), 3) + ")");
    CHECK (peakOf (t2) == 0.0f, "empty track stem is silent");

    {
        const RackSettings d;
        CHECK (! d.gate.on && ! d.comp.on && ! d.amp.on && ! d.cab.on && ! d.chorus.on && ! d.delay.on && ! d.reverb.on, "all riff effects off by default");
        CHECK (peakOf (drums) < 0.9f, "drum stem stays under full scale (" + juce::String (peakOf (drums), 3) + ")");
    }

    // kick lands on beat one: energy in first 20ms of the drum stem
    CHECK (drums.getMagnitude (0, 0, 960) > 0.2f, "first downbeat hits");

    // mute + solo
    p.tracks[0].mute = true;
    juce::AudioBuffer<float> muted; renderOffline (p, { p.riffs[0].id }, -1, 48000, muted);
    p.tracks[0].mute = false; p.drumMute = true;
    juce::AudioBuffer<float> noDrums; renderOffline (p, { p.riffs[1].id }, -1, 48000, noDrums);
    CHECK (peakOf (noDrums) == 0.0f, "drum mute silences riff with no takes");
    p.drumMute = false;

    // every drum style renders
    for (auto& st : drumStyles())
    {
        Project q = Project::createDefault();
        setPatternFromStyle (q.riffs[0].drums, st.name, q.beatsPerBar * 4);
        juce::AudioBuffer<float> b; renderOffline (q, { q.riffs[0].id }, -1, 48000, b);
        CHECK (peakOf (b) > 0.05f, juce::String ("style ") + st.name);
    }
    // 3/4 time
    {
        Project q = Project::createDefault();
        q.beatsPerBar = 3;
        for (auto& r : q.riffs) resizePattern (r.drums, 12);
        juce::AudioBuffer<float> b; renderOffline (q, { q.riffs[0].id }, -1, 48000, b);
        CHECK (std::abs (b.getNumSamples() / 48000.0 - (4 * 3 * 0.5 + 2)) < 0.01, "3/4 riff length");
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
    CHECK (saveProjectFile (p, f, err), "save project " + err);
    Project q;
    CHECK (loadProjectFile (q, f, err), "load project " + err);
    CHECK (q.riffs.size() == p.riffs.size() && q.song.size() == p.song.size(), "riffs + song restored");
    CHECK (q.takes.count ("take1") && std::abs (q.takes["take1"].audio->getSample (0, 1000) - buf->getSample (0, 1000)) < 1.0e-4f, "take audio restored (FLAC 24-bit)");
    CHECK (q.takes["take1"].sampleRate == takeSr, "take sample rate restored");
    CHECK (q.plugins.size() == 1 && q.plugins[0].bypassed, "plugin slot state restored");
    CHECK (q.rack.amp.model == p.rack.amp.model, "rack settings restored");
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
        CHECK (l.name == "Old Song" && l.bpm == 100 && l.riffs.size() == 1 && l.rack.amp.model == "lead", "legacy fields");
        CHECK (l.takes.count ("t1") && l.takes["t1"].audio->getNumSamples() == 3 && l.takes["t1"].audio->getSample (0, 1) > 0.99f, "legacy take decoded");
    }

    // ---- realtime record path with latency compensation (simulated device)
    {
        AudioEngine eng;
        FakeDevice dev;
        Project proj = Project::createDefault();
        proj.countIn = false; proj.metronome = false;
        proj.riffs[0].bars = 1;                       // 2 s at 120 BPM
        proj.riffs[0].drums.enabled = false;
        proj.rack = factoryPresets().back().second;   // DI: input passes through unchanged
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
        // The player "hears" beat 2 (sample 24000 of the riff) and plays a click that arrives rt samples later at the input.
        const juce::int64 hitAt = 24000 + rt;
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
            Project proj = Project::createDefault();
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
                AudioEngine eng2; eng2.setProject (&back);
                bool restored = false; juce::StringArray miss;
                eng2.restorePlugins ([&] (juce::StringArray m) { restored = true; miss = m; });
                for (int i = 0; i < 50 && ! restored; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                CHECK (restored && miss.isEmpty() && eng2.numPlugins() == 1 && eng2.isPluginBypassed (0), "plugin restored from saved project");
                if (auto* p = eng2.plugin (0)) CHECK (std::abs (p->getParameters()[0]->getValue() - 0.25f) < 1e-3f, "plugin parameter state restored");
                eng2.shutdown();
            }
            eng.shutdown();
        }
    }
   #endif

    std::cout << (failures ? "\nSOME TESTS FAILED\n" : "\nALL TESTS PASSED\n");
    return failures ? 1 : 0;
}
