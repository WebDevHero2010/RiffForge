// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Project.h"
#include "Drums.h"
#include "DrumRoom.h"
#include "AmpRack.h"
#include "Bass.h"

// Immutable, audio-thread-friendly copy of everything playback needs.
struct RiffSnap
{
    juce::String id;
    int length = 0;   // samples
    int bars = 4;
    int bpm = 120, beatsPerBar = 4;
    DrumPart drums;
    std::vector<std::shared_ptr<const juce::AudioBuffer<float>>> takes;
    std::vector<float> gainL, gainR;   // this riff's layer mix
    float drumGain = 0.8f;
    BassPart bass;                     // the Virtual Bassist's part
    float bassGain = 0.0f;
    RackSettings rack;                 // this riff's guitar tone
};

struct Snapshot
{
    double sr = 48000;
    const SampleKit* drumKit = nullptr;   // Virtual Drummer kit (null = classic synth); lives for the app's lifetime
    std::shared_ptr<SfzKitPlayer> sfzKit; // a downloaded kit, when the song uses one and it's loaded
    std::shared_ptr<BassPlayer> bass;     // the Virtual Bassist's bass, once loaded
    bool metronome = true;
    float roomLevel = 0.0f;               // how much of the drum room to add (the room itself: SongRenderer::room)
    bool drumPlugin = false;              // the drums go out as MIDI to the instrument plugin
    KitLaneMap drumNotes;
    int drumChannel = 1;
    std::vector<RiffSnap> riffs;
    std::vector<int> song;   // riff indices, repeats expanded
    int indexOf (const juce::String& id) const
    {
        for (size_t i = 0; i < riffs.size(); ++i) if (riffs[i].id == id) return (int) i;
        return -1;
    }
};

using ResampleCache = std::map<juce::String, std::pair<double, std::shared_ptr<const juce::AudioBuffer<float>>>>;

// only: -1 full mix, -2 drums only, -3 bass only, >= 0 that track only
// player: the loaded downloadable kit to use if the song asks for it (else Black Pearl stands in).
// drumPluginReady: the song's drum instrument plugin is loaded (else Black Pearl stands in for it).
std::shared_ptr<Snapshot> buildSnapshot (const Project&, double sampleRate, const std::vector<juce::String>& songSegments,
                                         int only = -1, ResampleCache* cache = nullptr, std::shared_ptr<SfzKitPlayer> player = {},
                                         bool drumPluginReady = false, std::shared_ptr<BassPlayer> bass = {});

enum class PlayMode { loop, song, recordOnce };

struct Transport
{
    PlayMode mode = PlayMode::loop;
    int segIndex = 0, curRiff = -1, prevRiff = -1, loopRiff = 0;
    juce::int64 pos = 0, preroll = 0, prerollTotal = 0;
    bool ended = false;
};

class SongRenderer
{
public:
    void prepare (double sr)
    {
        drums.prepare (sr);
        room.prepare (sr, busSize);
        busL.assign ((size_t) busSize, 0.0f); busR.assign ((size_t) busSize, 0.0f);
    }
    void reset() { drums.reset(); room.reset(); bassReset = true; }
    // The room the drummer plays in (set from the message thread: room.setRoom).
    DrumRoom room;
    // Adds n samples of playback into L/R and advances the transport.
    void render (const Snapshot&, Transport&, float* L, float* R, int n, int muteTrack = -1, bool clicks = false);
    float clickGain = 0.5f;
    // Drum plugin: the hits of this render() go here as MIDI (sample positions within the block),
    // and pluginGain is the drum volume to apply to the plugin's output.
    juce::MidiBuffer* midiOut = nullptr;
    float pluginGain = 0.0f;
    void allNotesOff();     // next render() starts with all notes off (after stopping)
    void idle (int n);      // a block without playback: just sends the note-offs that are due
    // Plays one drum through the plugin now (the TEST button), at the start of the next block.
    void audition (const Snapshot& s, int lane) { chunkBase = 0; addHit (s, lane, 1.0f, 0.0f, 0); }
    std::atomic<int> notesSent { 0 };      // drum notes sent to the plugin so far
private:
    void addHit (const Snapshot&, int lane, float vel, float barPos, int offset);
    void renderBlock (const Snapshot&, Transport&, float* L, float* R, int n, int muteTrack, bool clicks);
    struct NoteOff { juce::int64 at = 0; int note = 0, channel = 1; };
    std::array<NoteOff, 256> noteOffs {};
    int numNoteOffs = 0, chunkBase = 0;
    juce::int64 clock = 0;
    juce::uint32 hits = 0;
    bool pendingAllOff = false;
    juce::Random rng;
    void renderSegmentChunk (const Snapshot&, Transport&, const RiffSnap&, float* L, float* R, int n, int muteTrack, bool clicks);
    // The drums go to a bus (for the room); the metronome goes straight to L/R.
    void renderDrums (float* L, float* R, int n, float gain);
    static constexpr int busSize = 16384;
    std::vector<float> busL, busR;
    // the bass's sounding notes, and when they end (on the renderer's clock)
    struct BassNoteOn { int pitch = 0; juce::int64 offAt = 0; };
    std::array<BassNoteOn, 16> bassOn {};
    int numBassOn = 0;
    std::atomic<bool> bassReset { false };
    float lastBassGain = 0.0f;
    void renderBass (const Snapshot&, const RiffSnap*, const Transport&, float* L, float* R, int n);
    float* blockL = nullptr; float* blockR = nullptr;
    bool useBus = false;
    DrumSynth drums;
};

// drumPlugin: the song's drum instrument, if it uses one (the caller owns it for the render).
bool renderOffline (const Project&, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out,
                    juce::AudioPluginInstance* drumPlugin = nullptr);

class AudioEngine : public juce::AudioIODeviceCallback, private juce::Timer
{
public:
    AudioEngine();
    ~AudioEngine() override;

    void initialise (juce::PropertiesFile* settings) { loadSettings (settings); openAudio(); }
    void loadSettings (juce::PropertiesFile* settings);   // prefs + plugin list (no audio device yet)
    void openAudio();                                     // opens the saved/default audio device
    bool isAudioOpen() const { return audioOpened; }
    void shutdown();

    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    // ---- project
    void setProject (Project* p);
    void projectChanged();       // call after any edit that affects playback
    // AMP RACK tones belong to each riff. While stopped, the guitar goes through the tone of the
    // riff selected on screen; while playing, through the tone of the riff that's playing.
    void setRackRiff (const juce::String& riffId);
    void rackChanged();          // the shown riff's tone was edited: apply it now
    // Stop using a downloaded kit (before deleting its files).
    void releaseKit (const juce::String& kitId);
    void releaseBass (const juce::String& id);   // before its files are deleted
    bool bassReady() const;                     // the bass is loaded (the Virtual Bassist can play)
    // Kit loading progress / problems, for a toast. Message thread.
    std::function<void (const juce::String&)> onKitMessage;
    bool isKitLoading() const { return loadingKit.isNotEmpty(); }
    Project* getProject() { return project; }

    // ---- transport
    bool play (PlayMode mode, const juce::String& riffId, int startSegment = 0);
    void stop();
    bool record (int track, const juce::String& riffId, juce::String& error);
    void setLoopRiff (const juce::String& id);
    bool isPlaying() const { return playing.load(); }
    bool isRecording() const { return recActive.load() || recDone.load(); }
    PlayMode mode() const { return currentMode; }

    struct Position
    {
        bool playing = false, countIn = false;
        int countBeat = 0, segIndex = 0, bar = 1, beat = 1, step = 0;
        juce::String riffId;
        double progress = 0, seconds = 0;
    };
    Position getPosition();

    // ---- input / monitoring
    void setInputEnabled (bool b) { inputOn.store (b); }
    bool isInputEnabled() const { return inputOn.load(); }
    void setInputChannel (int c) { inputChannel.store (c); }   // index into active inputs, -1 = mix of first two
    int getInputChannel() const { return inputChannel.load(); }
    void setMonitor (bool b) { monitor.store (b); }
    bool getMonitor() const { return monitor.load(); }
    void setInputGain (float g) { inputGain.store (g); }
    void setMasterMute (bool b) { masterMute.store (b); }
    float takeInputPeak() { return inPeak.exchange (0.0f); }
    float takeOutputPeak() { return outPeak.exchange (0.0f); }
    float takeOutputPeakL() { return outPeakL.exchange (0.0f); }
    float takeOutputPeakR() { return outPeakR.exchange (0.0f); }
    void setMasterGain (float g) { masterGain.store (g); }
    float getMasterGain() const { return masterGain.load(); }
    void setClickLevel (float g) { clickLevel.store (g); }
    float getClickLevel() const { return clickLevel.load(); }
    float getInputGain() const { return inputGain.load(); }
    int readTuner (float* dest, int max);
    int roundTripLatency() const;    // samples, as reported by the driver + plugins
    double getSampleRate() const { return sampleRate.load(); }
    juce::StringArray activeInputNames();

    // ---- plugins
    int numPlugins() const { return (int) slots.size(); }
    juce::AudioPluginInstance* plugin (int i);
    bool isPluginBypassed (int i) const { return slots[(size_t) i].bypassed; }
    void setPluginBypassed (int i, bool b);
    void addPlugin (const juce::PluginDescription&, std::function<void (juce::String error)> done);
    void removePlugin (int i);
    void movePlugin (int from, int to);
    void storePluginStates();
    void restorePlugins (std::function<void (juce::StringArray missing)> done);
    std::function<void()> onPluginsChanged;

    // ---- drum instrument plugin (VIRTUAL DRUMMER > KIT > Drum Plugin): Kontakt, EZdrummer and the like,
    // played over MIDI by the Virtual Drummer. Message thread.
    void setDrumPlugin (const juce::PluginDescription&, const juce::String& stateBase64, std::function<void (juce::String error)> done);
    void clearDrumPlugin();
    juce::AudioPluginInstance* getDrumPlugin() { return drumInst.get(); }
    bool hasDrumPlugin() const { return drumInstReady.load(); }
    // TEST button: kick, snare and hi-hat through the drum plugin, even while stopped.
    void testDrumPlugin() { drumTest.store (1); }
    int drumNotesSent() const { return renderer.notesSent.load(); }
    juce::String drumPluginName() const { return drumInstReady.load() ? drumInstDesc.name : juce::String(); }
    // Like renderOffline, but plays the song's drum plugin when it has one (the live drum plugin
    // pauses meanwhile). Any thread.
    bool renderSong (const Project&, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out);

    // test aids
    RackSettings rackForTesting() const { return rackProc->getSettings(); }
    void tickForTesting() { timerCallback(); }

    // ---- notifications (message thread)
    std::function<void (juce::String riffId, int track, juce::String newId, juce::String oldId)> onTakeRecorded;
    std::function<void()> onTransportChanged;

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

private:
    void timerCallback() override;
    void rewire();
    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int offset, int n);
    void restoreNext (std::shared_ptr<std::vector<PluginSlotState>> list, size_t idx, std::shared_ptr<juce::StringArray> missing,
                      std::function<void (juce::StringArray)> done);
    void restoreDrumPlugin (std::shared_ptr<juce::StringArray> missing, std::function<void (juce::StringArray)> done);

    std::unique_ptr<juce::AudioPluginInstance> drumInst;
    juce::PluginDescription drumInstDesc;
    juce::CriticalSection drumInstLock;      // the audio thread only try-locks it
    std::atomic<bool> drumInstReady { false }, drumAllOff { false };
    std::atomic<int> drumTest { 0 };
    juce::int64 drumTestAt = 0;
    juce::MidiBuffer drumMidi;
    juce::AudioBuffer<float> drumScratch;

    Project* project = nullptr;
    juce::PropertiesFile* settings = nullptr;
    bool audioOpened = false;

    std::unique_ptr<juce::AudioProcessorGraph> graph;
    juce::AudioProcessorGraph::Node::Ptr inNode, outNode, rackNode;
    struct Slot { juce::AudioProcessorGraph::Node::Ptr node; bool bypassed = false; juce::PluginDescription desc; };
    std::vector<Slot> slots;
    AmpRackProcessor* rackProc = nullptr;

    // snapshot handoff
    juce::SpinLock snapLock;
    std::shared_ptr<Snapshot> snap;
    std::vector<std::shared_ptr<Snapshot>> graveyard;
    void updateKitPlayer();
    std::shared_ptr<SfzKitPlayer> livePlayer;
    void updateBassPlayer();
    std::shared_ptr<BassPlayer> liveBass;
    juce::String loadingBass, missingBassReported;
    juce::String loadingKit, missingKitReported;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool> (true);
    ResampleCache resampleCache;

    // transport (guarded by transportLock)
    juce::SpinLock transportLock;
    Transport transport;
    SongRenderer renderer;
    std::atomic<bool> playing { false }, transportEnded { false };
    PlayMode currentMode = PlayMode::loop;
    juce::String loopRiffId;

    // recording
    juce::AudioBuffer<float> recBuffer;
    std::atomic<bool> recActive { false }, recDone { false };
    juce::int64 recPos = 0, recTarget = 0;
    int recTrack = -1;
    int rackTempo = 0;   // audio thread: tempo last given to the rack (for synced delay)
    juce::String rackRiffId, appliedRackRiff;   // message thread
    int rackRiffIdx = -1;                       // audio thread: the riff whose tone the rack has while playing
    std::atomic<bool> rackFollowsPlayback { false };
    void applyRackFor (const juce::String& riffId, bool force);
    juce::String recRiffId;
    juce::int64 recOffset = 0, recLength = 0;

    // audio state
    std::atomic<double> sampleRate { 48000.0 };
    int maxBlock = 512;
    std::atomic<int> deviceLatency { 0 };
    std::atomic<bool> deviceRunning { false };
    std::atomic<bool> inputOn { false }, monitor { true }, masterMute { false };
    std::atomic<int> inputChannel { 0 };
    std::atomic<float> inputGain { 1.0f }, inPeak { 0 }, outPeak { 0 }, outPeakL { 0 }, outPeakR { 0 }, masterGain { 0.5623f }, clickLevel { 0.5f };
    juce::AudioBuffer<float> fx, mix;
    juce::MidiBuffer midi;
    juce::dsp::Limiter<float> limiter;

    juce::AbstractFifo tunerFifo { 16384 };
    std::vector<float> tunerData = std::vector<float> (16384);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
