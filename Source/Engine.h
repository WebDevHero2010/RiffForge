// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "PeakLimiter.h"
#include <limits>
#include "Project.h"
#include "Drums.h"
#include "DrumRoom.h"
#include "AmpRack.h"
#include "Bass.h"
#include "FxProcessor.h"
#include "LaneWorkers.h"
#include <deque>
#include <cstring>

// Immutable, audio-thread-friendly copy of everything playback needs.
// 2.4.6: a filter envelope as the engine plays it: its line in samples from the riff's start
struct FilterSnap
{
    int type = 0;
    float resonance = 0.25f;
    std::vector<std::pair<double, float>> points;
    bool active() const { return ! points.empty(); }
};

// 2.4.6: the filter a filter envelope sweeps: a state-variable filter (topology-preserving), its cutoff
// following the line every 32 samples. Stereo.
struct SweepFilter
{
    float ic1[2] {}, ic2[2] {};
    bool on = false;
    void reset() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; on = false; }
    // [pos, pos + n) of the riff, in place
    void process (const FilterSnap&, juce::int64 pos, double sampleRate, float* L, float* R, int n);
};

// 2.4.6: a lane's balance stage (Project.h Balance) as the engine plays it: a gain, a 12 dB/oct low cut,
// up to two peaking cuts and a high shelf, their coefficients worked out for the snapshot's rate. Stereo, in place.
struct BalanceSnap
{
    struct Biquad { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    bool on = false;
    float gain = 1.0f;
    int numFilters = 0;
    Biquad f[2 + Balance::numDips];
    static BalanceSnap make (const Balance&, double sampleRate);
};

struct BalanceProc
{
    float z[2 + Balance::numDips][2][2] {};   // [filter][channel][state]
    bool on = false;
    void reset() { std::memset (z, 0, sizeof (z)); on = false; }
    void process (const BalanceSnap&, float* L, float* R, int n);
};

struct RiffSnap
{
    juce::String id;
    juce::int64 key = 0;   // id as a number (never 0): the renderer's way to find a riff again after an edit
    int length = 0;   // samples
    int bars = 4;
    double bpm = 120;      // beats of the bottom number a minute (Riff::beatBpm): the grid the drums, bass and clicks play on
    double tempo = 120;    // quarter notes a minute (the riff's TEMPO): tempo-synced FX
    int beatsPerBar = 4;
    int beatUnit = 4;
    std::vector<bool> groupStarts;   // 2.4.6: beat grouping (the click accents these)
    bool clickGroups = false;        // ...and clicks only on them
    DrumPart drums;
    std::vector<std::shared_ptr<const juce::AudioBuffer<float>>> takes;
    std::vector<std::shared_ptr<const juce::AudioBuffer<float>>> dries;   // the dry guitar of each take (re-amping), if it has one
    std::vector<float> gainL, gainR;   // this riff's layer mix
    std::vector<float> faderL, faderR; // each layer's volume and pan alone, without mute and solo (the live guitar)
    float drumGain = 0.8f;
    BassPart bass;                     // the Virtual Bassist's part
    float bassGain = 0.0f;
    RackSettings rack;                 // this riff's guitar tone
    AmpRackProcessor::Plan rackPlan; int rackAmpsOn = 0;   // (worked out here, so switching tones mid-song doesn't allocate)
    std::vector<FxStrip> layerFx;      // 2.4.4: each layer's FX
    std::vector<std::vector<std::pair<double, float>>> env;   // 2.4.5: each layer's volume envelope, in samples (empty: none)
    std::vector<FilterSnap> filters;   // 2.4.6: each layer's filter envelope
    std::vector<BalanceSnap> balance;  // 2.4.6: each layer's balance stage (before its FX)
    BalanceSnap drumBalance, bassBalance;
    FilterSnap riffFilter, masterFilter;
    // 2.4.6: each layer's fades at the take's start and end, in samples (at least the 2 ms declick ramp), and their shape
    struct Fade { juce::int64 in = 0, out = 0; int shape = 0; };
    std::vector<Fade> fades;
    static constexpr double declickSeconds = 0.002;
    // the take's level at [pos, pos + n) multiplied into g (len: the take's length)
    static void fadeInto (const Fade&, juce::int64 len, juce::int64 pos, int n, float* g);
    FxStrip fx;                        // the riff's FX...
    bool fxDrums = true, fxBass = true; // ...on the drums, and the bass, too
    // Each layer's own plugins that are loaded, in order (after its FX). Snapshot::plugKeep keeps them alive.
    struct LayerPlug { juce::AudioPluginInstance* p = nullptr; bool bypassed = false; };
    std::vector<std::vector<LayerPlug>> layerPlugins;
    FxStrip drumFx, bassFx;                        // the drums' and the bass's own FX...
    std::vector<LayerPlug> drumPlugins, bassPlugins;   // ...and plugins
    std::vector<LayerPlug> fxPlugins;                  // RIFF FX's own plugins, after its FX (none while it's off or muted)
    float gain = 1.0f;                 // 2.4.5: RIFF GAIN, after the riff's FX
};

// Each layer's own plugins by their id (PluginSlotState::uid), as the engine has them loaded.
using LayerPluginMap = std::map<juce::String, std::shared_ptr<juce::AudioPluginInstance>>;

struct Snapshot
{
    double sr = 48000;
    const SampleKit* drumKit = nullptr;   // Virtual Drummer kit (null = classic synth); lives for the app's lifetime
    std::shared_ptr<SfzKitPlayer> sfzKit; // a downloaded kit, when the song uses one and it's loaded
    std::shared_ptr<BassPlayer> bass;     // the Virtual Bassist's bass, once loaded
    bool metronome = true;
    float roomLevel = 0.0f;               // how much of the drum room to add (the room itself: SongRenderer::room)
    std::array<float, Lane::mixCount> kitGain { 1, 1, 1, 1, 1 };   // 2.4.6: KIT MIXER (built-in and downloaded kits; plugins mix themselves)
    bool drumPlugin = false;              // the drums go out as MIDI to the instrument plugin
    KitLaneMap drumNotes;
    int drumChannel = 1;
    std::vector<RiffSnap> riffs;
    std::vector<int> song;   // riff indices, repeats expanded
    std::vector<bool> songPlain;   // 2.4.6: lined up with song: no fill or crash after this one
    std::vector<bool> songEnds;    // 2.4.6: lined up with song: the last pass of its song block
    FxStrip songFx;          // 2.4.4: on everything (not on stems)
    bool songFxDrums = true, songFxBass = true;
    int ringFx = 0;          // 2.4.6: spare FX processors, for riffs whose effects still ring in the next one (SongRenderer::ensureLayerFx)
    int fxLayers = 0;        // how many layer FX processors it needs (SongRenderer::ensureLayerFx)
    std::vector<std::shared_ptr<juce::AudioPluginInstance>> plugKeep;   // the layer plugins its riffs play
    int plugBlock = 512;     // the block size they were prepared for (they're never given more)
    // Lanes that could play at the same time (SongRenderer::ensureWorkers): a riff has plugins on two layers or
    // more, or on its drums and its bass. plugLayers: how many layers may have plugins (the highest one + 1).
    bool parallel = false;
    int plugLayers = 0;
    // The layer the live guitar is heard through, its FX and plugins: liveOf (riff index, layer), or -1. Unlike the
    // rest it can change while the snapshot plays (AudioEngine::setMonitorLayer).
    std::atomic<int> live { -1 };
    // 2.4.6: the same for the other inputs that record along (AudioEngine::setAlsoInputs), each through its own layer
    std::array<std::atomic<int>, 2> liveAlso { { { -1 }, { -1 } } };
    static int liveOf (int riff, int layer) { return riff < 0 || layer < 0 || layer >= kMaxLayers ? -1 : riff * kMaxLayers + layer; }
    int indexOf (const juce::String& id) const
    {
        for (size_t i = 0; i < riffs.size(); ++i) if (riffs[i].id == id) return (int) i;
        return -1;
    }
};

using ResampleCache = std::map<juce::String, std::pair<double, std::shared_ptr<const juce::AudioBuffer<float>>>>;

// only: -1 full mix, -2 drums only, -3 bass only, >= 0 one layer name only (an index into Project::layerNamesInSong)
// player: the loaded downloadable kit to use if the song asks for it (else Black Pearl stands in).
// drumPluginReady: the song's drum instrument plugin is loaded (else Black Pearl stands in for it).
// layerPlugins: the layers' own plugins that are loaded (prepared for plugBlock); layers play without the rest.
std::shared_ptr<Snapshot> buildSnapshot (const Project&, double sampleRate, const std::vector<juce::String>& songSegments,
                                         int only = -1, ResampleCache* cache = nullptr, std::shared_ptr<SfzKitPlayer> player = {},
                                         bool drumPluginReady = false, std::shared_ptr<BassPlayer> bass = {},
                                         const LayerPluginMap* layerPlugins = nullptr, int plugBlock = 512);

enum class PlayMode { loop, song, recordOnce };

struct Transport
{
    PlayMode mode = PlayMode::loop;
    int segIndex = 0, curRiff = -1, prevRiff = -1, loopRiff = 0;
    juce::int64 pos = 0, preroll = 0, prerollTotal = 0;
    juce::int64 startAt = 0;   // resuming from pause: the first riff starts this many samples in
    juce::int64 loopFrom = 0, loopTo = 0;   // 2.4.6: a riff loop plays only [loopFrom, loopTo) round and round (loopTo 0: the whole riff)
    bool ended = false;
};

class SongRenderer
{
public:
    SongRenderer() { scratch[0] = std::make_unique<PlugScratch>(); }
    void prepare (double sr)
    {
        renderSr = sr; songClock = {};
        drums.prepare (sr);
        room.prepare (sr, busSize);
        busL.assign ((size_t) busSize, 0.0f); busR.assign ((size_t) busSize, 0.0f);
        for (auto* v : { &layL, &layR, &basL, &basR, &tmpL, &tmpR }) v->assign ((size_t) busSize, 0.0f);
        for (auto& sc : scratch) if (sc != nullptr) { sc->buf.setSize (kPlugChannels, busSize); sc->midi.ensureSize (256); }
        for (auto* v : { &sumL, &sumR, &postL, &postR, &ringL, &ringR }) v->assign ((size_t) busSize, 0.0f);
        dropRings();
        const juce::ScopedLock sl (fxLock);
        fxSr = sr;
        if (riffFx == nullptr)
        {
            songFx = std::make_unique<FxProcessor>();
            for (auto& p : stageOwned) p = std::make_unique<FxProcessor>();
            riffFx = stageOwned[0].get(); drumFx = stageOwned[1].get(); bassFx = stageOwned[2].get();
            liveFx = std::make_unique<FxProcessor>();
            for (auto& v : alsoLive) v.fx = std::make_unique<FxProcessor>();
        }
        for (auto* p : { riffFx, songFx.get(), drumFx, bassFx, liveFx.get(), alsoLive[0].fx.get(), alsoLive[1].fx.get() }) p->prepare (sr, busSize);
        for (auto* v : { &layerFxOwned, &spareOwned }) for (auto& p : *v) if (p != nullptr) p->prepare (sr, busSize);
    }
    void reset()
    {
        drums.reset(); room.reset(); bassReset = true;
        songClock = {};
        dropRings();
        // FX: whatever's on starts clean (cheap: see FxProcessor::idle)
        if (riffFx != nullptr) for (auto* p : { riffFx, songFx.get(), drumFx, bassFx, liveFx.get(), alsoLive[0].fx.get(), alsoLive[1].fx.get() }) p->idle();
        for (auto& p : layerFx) if (auto* f = p.load()) f->idle();
        for (auto& f : layerFilter) f.reset();
        for (auto& b : layerBalance) b.reset();
        drumBalance.reset(); bassBalance.reset();
        riffFilter.reset(); masterFilter.reset();
    }
    // FX processors for the first `layers` layers (2.4.4). Message thread, before a snapshot that needs
    // them is played (it allocates). spares (2.4.6: Snapshot::ringFx): for riffs that ring on into the next one; without
    // them layer FX, RIFF FX and the drums' and bass's own stop with their riff.
    void ensureLayerFx (int layers, int spares = 0);
    // 2.4.6: is a riff that's over still ringing (its effects' tails, or drums or bass the next riff doesn't play)?
    bool ringing() const { for (auto& g : rings) if (g.on) return true; return false; }
    static constexpr double maxRing = 20.0;   // seconds that riffs ring on past the last bar at most (the last 4 fading), however long their echoes
    static constexpr double maxRingInSong = 60.0;   // ...and while the song plays on (an echo set close to feedback hardly dies away)
    // Threads that play the lanes' FX and plugins at the same time (LaneWorkers.h), and a buffer for each of the
    // first `layers` layers. Message thread, before a snapshot that can use them (Snapshot::parallel) is played: it
    // allocates and starts the threads, once. Without it (an offline render) lanes play one after another.
    // threads: how many (default: by the computer's cores).
    void ensureWorkers (int layers, int threads = -1);
    int numWorkers() const { auto* w = workers.load(); return w != nullptr ? w->numThreads() : 0; }
    // Lanes play at the same time when this many of them have plugins (FX alone are quick enough in turn). Tests: 0.
    int parallelFrom = 2;
    // The room the drummer plays in (set from the message thread: room.setRoom).
    DrumRoom room;
    // Adds n samples of playback into L/R and advances the transport.
    void render (const Snapshot&, Transport&, float* L, float* R, int n, int muteTrack = -1, bool clicks = false);
    float clickGain = 0.5f;
    bool countOnSticks = false;   // 2.4.6: the count-in on the drummer's sticks instead of the click
    // Drum plugin: the hits of this render() go here as MIDI (sample positions within the block),
    // and pluginGain is the drum volume to apply to the plugin's output.
    juce::MidiBuffer* midiOut = nullptr;
    float pluginGain = 0.0f;
    // Re-amp preview (HEAR IT): layer previewTrack of the riff playing doesn't play its take; its dry
    // guitar goes to dryOut instead (dryLead samples early, to make up for the rack's latency).
    int previewTrack = -1, dryLead = 0;
    float* dryOut = nullptr;
    // Punch-in: the muted layer is only silent in [punchFrom, punchTo) of the riff (-1: all of it)
    juce::int64 punchFrom = -1, punchTo = -1;
    // 2.4.6: more layers that are silent, all through (they record at the same time as muteTrack; -1: none)
    std::array<int, 2> muteAlso { -1, -1 };
    // The live guitar (after the rack), for as many samples as render() gets: heard through the FX and plugins of the
    // layer in Snapshot::live, then its fader. If that layer's take is playing they go through together. Null: none.
    const float* liveL = nullptr; const float* liveR = nullptr;
    static bool hasLiveChain (const Snapshot&);   // does that layer have FX or plugins on?
    // 2.4.6: the other inputs that record along (each after a rack of its own), heard the same way through the layers
    // in Snapshot::liveAlso
    std::array<const float*, 2> alsoL { nullptr, nullptr }, alsoR { nullptr, nullptr };
    static bool hasLiveChain (const Snapshot&, int at);   // (at: as Snapshot::live)
    void renderLive (const Snapshot&, float* L, float* R, int n);   // the same while nothing plays: adds it into L/R
    void allNotesOff();     // next render() starts with all notes off (after stopping)
    void idle (int n);      // a block without playback: just sends the note-offs that are due
    // Plays one drum through the plugin now (the TEST button), at the start of the next block.
    void audition (const Snapshot& s, int lane) { chunkBase = 0; addHit (s, lane, 1.0f, 0.0f, 0); }
    std::atomic<int> notesSent { 0 };      // drum notes sent to the plugin so far
    // The layers' own plugins are only played while this can be taken (a mixdown holds it while it uses
    // them). Null: no lock (an offline render).
    juce::CriticalSection* plugLock = nullptr;
private:
    // ---- 2.4.6: riffs that are over but still sound. When the song moves on (or ends), a riff's FX and plugins (its
    // layers', the drums' and the bass's, RIFF FX) go on with silence, at its own levels, until they're quiet. The next
    // riff's part gets FX processors of its own meanwhile (spares), so neither changes the other's sound.
    struct RingStage { FxProcessor* fx = nullptr; int home = -1; };   // home: the place in `spares` it goes back to
    struct RingLayer { int layer = 0; RingStage stage; SweepFilter filter; bool plugs = true; };
    struct Ring
    {
        bool on = false;
        juce::int64 key = 0, age = 0, quiet = 0, hold = 0, least = 0;   // (samples) quiet for `hold`, after `least`: done
        bool drums = false, bass = false;                              // it played them: their last notes are its own if the next riff has none
        RingStage riffFx, drumFx, bassFx;
        bool riffPlugs = true, drumPlugs = true, bassPlugs = true;
        SweepFilter riffFilter;
        juce::int64 limit = 0, faint = 0;                              // (age) it's silent by here, after a fade of 4 s; how long it has been under -60 dB
        double quarter = 0, seconds = 0;                               // when it ended, on the plugins' clock (PlugTime)
        juce::int64 cutAt = -1;                                        // (age) three newer riffs ring already: it fades out from here (-1: no)
        int liveLayer = -1;                                            // you're playing through this layer's plugins right now: they ring on there
        std::array<int, 2> liveAlso { -1, -1 };                        // (2.4.6: and so are the other inputs, through these)
        bool isLive (int layer) const { return layer == liveLayer || layer == liveAlso[0] || layer == liveAlso[1]; }
        int numLayers = 0;
        std::array<RingLayer, kMaxLayers> layers;
    };
    std::array<Ring, 6> rings;          // three at most, one more while changing over, and what's fading out to make room
    std::array<std::atomic<FxProcessor*>, 64> spares {};
    std::vector<std::unique_ptr<FxProcessor>> spareOwned;
    juce::int64 soundingKey = 0;        // the riff that plays (0: none yet)
    int drumsTo = -1, bassTo = -1;      // the ring the drums' and the bass's last notes belong to in this part (-1: the riff that plays)
    float drumLevel = 0.0f, bassLevel = -1.0f;   // the drums' fader in this part; the bass's (-1: the riff's own)
    std::vector<float> sumL, sumR, postL, postR, ringL, ringR;   // all rings (post: not through MASTER FX), and one ring's bus
    int partBase = 0;                   // where in render()'s block the part being rendered starts
    static bool drumsOff (const RiffSnap& r) { return ! r.drums.enabled || r.drumGain <= 0.0f; }
    static bool bassOff (const RiffSnap& r) { return ! r.bass.enabled || r.bassGain <= 0.0f; }
    static int findRiff (const Snapshot& s, juce::int64 key) { for (size_t i = 0; i < s.riffs.size(); ++i) if (s.riffs[i].key == key) return (int) i; return -1; }
    int nextPart (const Snapshot&, Transport&, int most);        // how much can be rendered in one go: it never runs over a riff's end
    static void enterRiff (const Snapshot&, Transport&);
    void renderPart (const Snapshot&, Transport&, float* L, float* R, int n, int muteTrack, bool clicks);
    void moveTo (const Snapshot&, int riff);                     // the riff that plays from here on (-1: the song is over)
    FxProcessor* takeSpare (int& home, bool onlyClear = false);
    void handOver (FxProcessor*& live, const FxStrip* leaving, RingStage& out, RingStage* in, const FxStrip* next);
    void playRing (const Snapshot&, Ring&, const RiffSnap&, bool withDrums, bool withBass, bool plugsOpen, int n);
    void dropRing (Ring&);
    void dropRings() { for (auto& g : rings) if (g.on) dropRing (g); soundingKey = 0; }
    static constexpr int kPlugChannels = 8;   // (a plugin that wants more is left out)
    // What a thread needs to play plugins: [0] is the audio thread's, then one for each worker
    // 2.4.6: what plugins are told about the time (their "host tempo"). It runs on from riff to riff, and a riff that
    // rings on keeps its own tempo, so an echo in time with the song stays there and is never pulled to another tempo.
    struct PlugTime
    {
        double bpm = 120.0, quarter = 0, bar = 0, seconds = 0;   // quarter notes a minute; since play started: quarters, the last bar line, seconds
        int beats = 4, unit = 4;
        bool playing = false;
    };
    struct SongClock { bool on = false; double quarter = 0, bar = 0, seconds = 0, bpm = 120.0; int at = 0; double end = 0, endSeconds = 0; } songClock;
    void tick (const RiffSnap&, juce::int64 pos, int n);         // the next n samples are r's from pos on (at chunkBase in this part)
    PlugTime timeIn (const RiffSnap*, int offset) const;         // the riff that plays, `offset` samples into this part
    PlugTime timeIn (const Ring&, const RiffSnap&) const;        // a riff that rings on
    struct PlugHead final : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override { return info; }
        void set (const PlugTime&, int samplesOn, double sampleRate);
        PositionInfo info;
    };
    struct PlugScratch { juce::AudioBuffer<float> buf; juce::MidiBuffer midi; PlugHead head; };
    std::array<std::unique_ptr<PlugScratch>, LaneWorkers::maxThreads + 1> scratch;
    // The lanes' plugins are only played while plugLock can be taken: see there
    struct PlugGate
    {
        explicit PlugGate (juce::CriticalSection* l) : lock (l), open (l == nullptr || l->tryEnter()) {}
        ~PlugGate() { if (lock != nullptr && open) lock->exit(); }
        juce::CriticalSection* const lock;
        const bool open;
    };
    static bool anyPlaying (const std::vector<RiffSnap::LayerPlug>& plugs) { for (auto& p : plugs) if (p.p != nullptr && ! p.bypassed) return true; return false; }
    // Plugins on L/R, one after another, in blocks of at most `block`
    static void runPlugins (const std::vector<RiffSnap::LayerPlug>&, float* L, float* R, int n, const PlugTime&, double sampleRate, int block, PlugScratch&);
    // a lane's own FX and plugins on its bus (the drums', the bass's, RIFF FX's)
    void laneFx (FxProcessor*, const FxStrip*, const std::vector<RiffSnap::LayerPlug>* plugs, float* L, float* R, int n, const PlugTime&, int block, PlugScratch&) const;
    // Layer i's take from pos on, through its FX and its plugins, into L/R (not mixed in yet)
    void playLane (const RiffSnap&, juce::int64 pos, int i, FxProcessor* fx, bool plugs, float* L, float* R, int n, int block, PlugScratch&);
    // The live guitar: the riff and layer it goes through (null: neither), and how much of this block is done
    const RiffSnap* liveRiff = nullptr;
    int liveLayer = -1, livePos = 0;
    std::unique_ptr<FxProcessor> liveFx;   // the layer's FX while its take isn't playing
    struct AlsoLive { const RiffSnap* riff = nullptr; int layer = -1, pos = 0; std::unique_ptr<FxProcessor> fx; };
    std::array<AlsoLive, 2> alsoLive;      // 2.4.6: the same for alsoL/R
    void startLive (const Snapshot&);
    void liveUpTo (const Snapshot&, int end);   // on its own, from livePos to end, into blockL/R
    std::unique_ptr<LaneWorkers> workersOwned;
    std::atomic<LaneWorkers*> workers { nullptr };
    std::array<std::atomic<float*>, kMaxLayers> laneBuf {};   // a layer's own L, then R (busSize each), while lanes play at the same time
    std::vector<std::unique_ptr<float[]>> laneBufOwned;
    void addHit (const Snapshot&, int lane, float vel, float barPos, int offset, int art = 0);
    void chokeHit (const Snapshot&, int lane, int offset);   // 2.4.6: a cymbal grabbed (polyphonic aftertouch, as Toontrack and others read it)
    std::array<int, Lane::count> lastPluginNote {};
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
    // 2.4.4 FX: the layers, the bass and a scratch pair get their own buses; clicks go straight out
    std::vector<float> layL, layR, basL, basR, tmpL, tmpR;
    float* outL = nullptr; float* outR = nullptr;
    int blockRiff = -1;   // the riff this block's riff FX come from (the first one in it)
    juce::int64 blockPos = 0;   // 2.4.6: where in that riff the block starts (its filter envelopes)
    std::array<SweepFilter, kMaxLayers> layerFilter;   // 2.4.6: filter envelopes
    std::array<BalanceProc, kMaxLayers> layerBalance;  // 2.4.6: balance stages
    BalanceProc drumBalance, bassBalance;
    SweepFilter riffFilter, masterFilter;
    double renderSr = 48000.0;
    std::array<std::atomic<FxProcessor*>, kMaxLayers> layerFx {};
    std::array<bool, kMaxLayers> fxUsed {};
    std::vector<std::unique_ptr<FxProcessor>> layerFxOwned;
    std::unique_ptr<FxProcessor> songFx;
    FxProcessor* riffFx = nullptr; FxProcessor* drumFx = nullptr; FxProcessor* bassFx = nullptr;   // (they change places with `spares`: handOver)
    std::array<std::unique_ptr<FxProcessor>, 3> stageOwned;
    float lastRiffGain = -1.0f;   // RIFF GAIN on the last block (it glides to the new one; -1: none yet)
    juce::CriticalSection fxLock;   // (prepare and ensureLayerFx: never the audio thread)
    double fxSr = 0;
    bool useBus = false;
    DrumSynth drums;
};

// drumPlugin: the song's drum instrument, if it uses one (the caller owns it for the render).
// progress (optional): told how far it is (0..1) as it goes; returning false stops the render, which then returns false.
using RenderProgress = std::function<bool (double)>;
// layerPlugins: the layers' own plugins, prepared at sr for blocks of up to 1024 (the caller owns them for the render).
// tail (optional, 2.4.5): how long it runs past the last bar. Without one it's 2 seconds, for echoes and reverb.
struct RenderTail
{
    bool untilQuiet = false;          // run on until the sound has died away (under -80 dB for half a second)...
    double quietSeconds = 0.5;        // (that half a second: longer when an echo may still come after a gap)
    double maxSeconds = 2.0;          // ...but no longer than this past the last bar (Marcus: 1 or 2 s at most;
                                      // amp captures and room reverbs can hiss above -80 dB for ever)
    // 2.4.6: for long echoes (Export::Ending::ringOutFull): as long as they last, as playback does; an echo can come after 2 s of quiet
    void ringOutInFull() { maxSeconds = SongRenderer::maxRing; quietSeconds = 2.2; }
    juce::int64 totalSamples = -1;    // or exactly this long in all (stems: as long as their mix), when > 0
    juce::int64 musicEnds = 0;        // set by the render: where the last bar ends (samples)
};
bool renderOffline (const Project&, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out,
                    juce::AudioPluginInstance* drumPlugin = nullptr, const RenderProgress& progress = {},
                    const LayerPluginMap* layerPlugins = nullptr, RenderTail* tail = nullptr);

// 2.4.5: BOUNCE: the layers of a riff mixed into one stereo take, exactly as they play in it: each with its volume,
// pan, volume envelope and layer FX (mute and solo don't count; the layers are the ones chosen). Not the riff's
// RIFF FX, RIFF GAIN, MASTER FX, drums or bass: the bounced layer still goes through those, so with the layers it
// came from muted the riff sounds the same. The riff's length, as it plays looping: tails from the end (echoes,
// reverb) come round into the start. At the rate of the song's takes.
// render: what plays it (renderOffline's first five arguments). The layers' own plugins are in the bounce when
// it's the engine's renderSong, which has them; without one it's renderOffline, and the layers play without them.
using BounceRender = std::function<bool (const Project&, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out)>;
bool bounceLayers (const Project&, const juce::String& riffId, const std::vector<int>& layers, Take& out, juce::String& error,
                   const BounceRender& render = {});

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
    // startAt: samples into the first riff (the song play button resuming after a pause)
    bool play (PlayMode mode, const juce::String& riffId, int startSegment = 0, juce::int64 startAt = 0);
    void stop();
    // loop=false: one pass, the take replaces the armed layer's (onTakeRecorded).
    // loop=true: the riff loops until stop(); each finished pass is a take (onLoopTake, pass 0 first),
    // and stop() ends with onLoopFinished. A pass cut short by stop() is dropped.
    // hearTakes (loop only): earlier takes play back while the next ones record, instead of the armed layer staying silent.
    // punchFrom/punchTo (samples into the riff, single takes only): the armed layer's take keeps
    // playing outside [punchFrom, punchTo) while you record; the whole pass is still recorded.
    // 2.4.6, punch-in: startAt (samples into the riff) is where playing starts after the count-in (a bar or two
    // before the punch), stopAt where recording stops (a beat after it; -1: the riff's end). The take is still
    // the riff's whole length, silent outside what was played.
    bool record (int track, const juce::String& riffId, juce::String& error, bool loop = false, bool hearTakes = false,
                 juce::int64 punchFrom = -1, juce::int64 punchTo = -1, juce::int64 startAt = 0, juce::int64 stopAt = -1, bool along = true);   // (along: with the layers of setAlsoInputs)
    bool isLoopRecording() const { return recLoop && recActive.load(); }
    // MUTE flipped during loop recording: whether the takes already recorded play under the next.
    void setLoopHearTakes (bool hear);

    // ---- re-amping
    // HEAR IT: while the riff loops, layer `track` plays its dry guitar through the AMP RACK and
    // PLUGINS, live, in place of your guitar (-1 turns it off). Recording turns it off.
    void setReampPreview (int track) { reampTrack.store (track); }
    int reampPreview() const { return reampTrack.load(); }
    // PRINT TONE (message thread): copies of the PLUGINS chain as it is now (active plugins only, with
    // their settings), for an offline re-amp. Empty if there are none; error says which couldn't load.
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> copyPluginChain (double sampleRate, int blockSize, juce::String& error);
    // PRINT TONE (any thread): plays a take's dry guitar through `rack` (and then `plugins`, already
    // prepared at the take's rate) into a new take that keeps the same dry guitar. The riff loops, so
    // the end's reverb and delay tails carry round into the start, as when it plays.
    static bool reamp (const Take& in, const RackSettings& rack, double bpm, const std::vector<juce::AudioPluginInstance*>& plugins,
                       Take& out, juce::String& error);
    int loopTakesSoFar() const { return recLoopPasses; }
    void setLoopRiff (const juce::String& id);
    // 2.4.6 Riff Editor LOOP: riff loops play just [from, to) seconds into the riff, round and round (to <= from: the whole
    // riff). Not while recording. Kept until changed, also across play/stop.
    void setLoopRange (double fromSeconds, double toSeconds);
    bool isPlaying() const { return playing.load(); }
    bool isRecording() const { return recActive.load() || recDone.load(); }
    PlayMode mode() const { return currentMode; }

    struct Position
    {
        bool playing = false, countIn = false;
        int countBeat = 0, segIndex = 0, bar = 1, beat = 1, step = 0;
        juce::String riffId;
        double progress = 0, seconds = 0;
        juce::int64 samples = 0;   // samples into the riff (for pausing)
    };
    Position getPosition();

    // ---- input / monitoring
    void setInputEnabled (bool b) { inputOn.store (b); }
    bool isInputEnabled() const { return inputOn.load(); }
    void setInputChannel (int c) { inputChannel.store (c); }   // index into active inputs, -1 = mix of first two
    int getInputChannel() const { return inputChannel.load(); }
    // 2.4.6: the armed layer's own input, in place of inputChannel (LayerMix::input; its defaultInput: it has none)
    void setArmedInput (int c) { armedInput.store (c); }
    void setMonitor (bool b) { monitor.store (b); }
    bool getMonitor() const { return monitor.load(); }
    // The layer you hear yourself through while monitoring (the armed one): after the rack and PLUGINS, the guitar goes
    // through its FX, its plugins and its fader. Takes are recorded without them: they're on the layer when it plays.
    void setMonitorLayer (const juce::String& riffId, int layer);   // (layer -1: none)
    // 2.4.6: more layers that record at the same time as the armed one (maxAlso more at most), each from an input of its
    // own (as setInputChannel's: an index into the active inputs, or -1) and through an AMP RACK of its own, with the riff's
    // tone like the first. Not through PLUGINS: there's one of each of those. While monitoring you hear them too, each
    // through the FX, the plugins and the fader of its own layer, like the first (setMonitorLayer has the riff).
    // record() takes them along on single takes (not TAKES: LOOP, not a punch-in): each gets a take of its own, and
    // onTakeRecorded comes once, for the armed layer (alsoRecorded() has the others). Message thread; while a
    // recording runs it changes nothing.
    struct AlsoInput { int layer = -1, input = 0; };
    static constexpr int maxAlso = 2;
    void setAlsoInputs (const std::vector<AlsoInput>&);
    const std::vector<int>& alsoRecorded() const { return recAlsoLayers; }   // the layers the last take was recorded on as well
    float takeAlsoPeak (int i) { return i >= 0 && i < maxAlso ? also[(size_t) i].peak.exchange (0.0f) : 0.0f; }
    void playDropSound (int style = 0) { dropGo.store (juce::jlimit (0, 1, style)); }   // 2.4.6: when a riff block drops into the song (0 Click-in, 1 Chirp)
    void setInputGain (float g) { inputGain.store (g); }
    void setMasterMute (bool b) { masterMute.store (b); }
    float takeInputPeak() { return inPeak.exchange (0.0f); }
    float takeOutputPeak() { return outPeak.exchange (0.0f); }
    float takeOutputPeakL() { return outPeakL.exchange (0.0f); }
    float takeOutputPeakR() { return outPeakR.exchange (0.0f); }
    // The output's mean square per channel since the last call (the LEVELS meter's Peak + RMS style)
    std::pair<float, float> takeOutputMeanSquare()
    {
        const float l = outSquaresL.exchange (0.0f), r = outSquaresR.exchange (0.0f);
        const int k = outSquaresN.exchange (0);
        return k > 0 ? std::pair<float, float> { l / (float) k, r / (float) k } : std::pair<float, float> { 0.0f, 0.0f };
    }
    void setMasterGain (float g) { masterGain.store (g); }
    // 2.4.5: REFERENCE TRACK: a finished mix to compare the song with. While it's on (A/B), it plays instead of the
    // song, from the same place in the song (from the top in a riff loop), at `gain` (loudness matched), through
    // MASTER. Not while recording. audio: stereo at `rate` (any: it's read at the device's rate); null: none.
    void setReference (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate);
    bool hasReference() const { const juce::SpinLock::ScopedLockType l (refLock); return refAudio != nullptr; }
    void setReferenceOn (bool on) { refOn.store (on); }
    bool referenceOn() const { return refOn.load(); }
    void setReferenceGain (float g) { refGain.store (g); }
    float getMasterGain() const { return masterGain.load(); }
    void setClickLevel (float g) { clickLevel.store (g); }
    void setCountOnSticks (bool on) { countSticks.store (on); }   // 2.4.6
    bool getCountOnSticks() const { return countSticks.load(); }
    float getClickLevel() const { return clickLevel.load(); }
    float getInputGain() const { return inputGain.load(); }
    int readTuner (float* dest, int max);
    int roundTripLatency() const;    // samples, as reported by the driver + plugins
    // For the diagnostic log: each part of the delay (driver, buffer, amp rack, every plugin), how
    // late you hear yourself, how far takes are moved, and anything in that likely to cause trouble.
    juce::String latencyReport (int extraOffsetMs, juce::AudioIODevice* device = nullptr);   // (default: the open device)
    double getSampleRate() const { return sampleRate.load(); }
    juce::StringArray activeInputNames();
    std::function<juce::StringArray()> inputNamesForTesting;   // (in place of the audio device's)

    // ---- 2.4.5: latency calibration. Clicks go out and come back in (a loopback cable, or the guitar
    // cable held to a headphone), and the time they take is measured. While it runs nothing else plays.
    struct Calibration
    {
        bool ok = false;
        int measured = 0;        // samples, out and back in (the median of the clicks that agree)
        int reported = 0;        // what the driver says the same trip takes
        int heard = 0, sent = 0; // clicks found, and agreeing with each other
        int offsetMs = 0;        // what the extra offset should be: measured - reported
        juce::String why;        // when it failed
    };
    static constexpr int calClicks = 8;
    bool startCalibration();          // false: no device open
    bool calibrationRunning() const { return calActive.load(); }
    bool calibrationFinished() const { return calDone.load(); }
    Calibration finishCalibration();  // after calibrationFinished()
    void cancelCalibration() { calActive.store (false); calDone.store (false); }
    // The analysis on its own (tests): rec is what came in, the clicks went out at clickAt
    static Calibration analyseCalibration (const float* rec, int len, const std::vector<int>& clickAt, const std::vector<float>& click,
                                           double sr, int reported);
    static std::vector<float> calibrationClick (double sr);
    // A calibrated device's own extra offset (ms) takes the place of the song's; none: INT_MIN
    std::atomic<int> deviceOffsetMs { std::numeric_limits<int>::min() };
    bool hasDeviceOffset() const { return deviceOffsetMs.load() != std::numeric_limits<int>::min(); }
    int effectiveOffsetMs (int songMs) const { return hasDeviceOffset() ? deviceOffsetMs.load() : songMs; }
    static juce::String calibrationKey (juce::AudioIODevice& d) { return "latencyCal." + d.getTypeName() + "." + d.getName(); }

    // ---- plugins
    int numPlugins() const { return (int) slots.size(); }
    juce::AudioPluginInstance* plugin (int i);
    bool isPluginBypassed (int i) const { return slots[(size_t) i].bypassed; }
    void setPluginBypassed (int i, bool b);
    void addPlugin (const juce::PluginDescription&, std::function<void (juce::String error)> done);   // (done isn't called if another song is opened meanwhile)
    void removePlugin (int i);
    void movePlugin (int from, int to);
    // For undo (History.h): each plugin in the chain has an id of its own while the song is open.
    std::vector<PluginRef> pluginChain() const;
    PluginSlotState pluginState (int i);            // plugin i with its settings as they are now
    // Loads a plugin with its settings (and its id) into the chain at that place. done isn't called if another song is opened meanwhile.
    void insertPlugin (const PluginSlotState&, int index, std::function<void (juce::String error)> done);
    void arrangePlugins (const std::vector<PluginRef>&);   // the loaded plugins in this order, on or bypassed as it says
    void storePluginStates();   // (the layers' plugins too)
    void restorePlugins (std::function<void (juce::StringArray missing)> done);
    std::function<void()> onPluginsChanged;

    // ---- each layer's own plugins (PLUGINS on its lane). They're in the song (LayerMix::plugins): the
    // engine loads what's there, by uid, whenever the song changes, and lets go of what isn't. Message thread.
    juce::AudioPluginInstance* layerPlugin (const juce::String& uid);   // null while it loads, or if it couldn't
    bool isLayerPluginLoading (const juce::String& uid) const { return layerPlugsLoading.count (uid) > 0; }
    juce::String layerPluginProblem (const juce::String& uid) const;   // why it couldn't load ({}: it could)
    void storeLayerPluginStates();                          // their settings into the song, as they are now
    PluginSlotState layerPluginState (const PluginSlotState&);   // one of them, with its settings as they are now
    std::function<void()> onLayerPluginsChanged;            // one finished loading, or couldn't
    // A plugin is made on the message thread, which holds the window up while it loads. So they load one at a
    // time, with a moment between them for the window to say how far it is: onLayerPluginLoad is called before
    // each one loads, and once more when the last one has (total is 0 then).
    struct LayerPluginLoad { int done = 0, total = 0; juce::String name; };   // name: the one about to load
    LayerPluginLoad layerPluginLoad() const { return { layerPlugsDone, layerPlugsTotal, layerPlugNow }; }
    std::function<void()> onLayerPluginLoad;
    std::function<void (juce::AudioPluginInstance*)> onLayerPluginGone;   // about to be let go: close its editor
    // 2.4.5 (issue #23): closing a song's plugins (another song, a new one, quitting). They're taken out of the
    // sound at once, then closed one at a time with a moment between, as they load, so the window can say how far
    // it is: onPluginClose is called before each one closes, and once more when the last has (total is 0 then).
    // then() runs once they're all gone; at once when the song has none.
    void closePlugins (std::function<void()> then);
    bool isClosingPlugins() const { return ! closing.empty() || closingBusy; }
    struct PluginClose { int done = 0, total = 0; juce::String name; };   // name: the one about to close
    PluginClose pluginClose() const { return { closingDone, closingTotal, closing.empty() ? juce::String() : closing.front().name }; }
    std::function<void()> onPluginClose;
    // Undo's copy of a plugin that left a layer (History::parked), so it comes back as it was
    std::function<const PluginSlotState* (const juce::String& uid)> parkedPlugin;

    // ---- drum instrument plugin (VIRTUAL DRUMMER > KIT > Drum Plugin): Kontakt, EZdrummer and the like,
    // played over MIDI by the Virtual Drummer. Message thread.
    // uid: its id for undo (the same as Project::drumPlugin's).
    void setDrumPlugin (const juce::PluginDescription&, const juce::String& stateBase64, std::function<void (juce::String error)> done, const juce::String& uid = {});
    PluginSlotState drumPluginState();              // the song's drum plugin with its settings as they are now (empty: it has none)
    void clearDrumPlugin();
    juce::AudioPluginInstance* getDrumPlugin() { return drumInst.get(); }
    bool hasDrumPlugin() const { return drumInstReady.load(); }
    // TEST button: kick, snare and hi-hat through the drum plugin, even while stopped.
    void testDrumPlugin() { drumTest.store (1); }
    // 2.4.6: can the drummer's kit play a sidestick? (message thread; a kit that's still loading: yes)
    bool kitHasSidestick (const Project& p) const
    {
        if (p.drumKit == Kits::pluginKit) return p.drumNotes.sidestick >= 0;
        return livePlayer == nullptr || livePlayer->getKitId() != p.drumKit || livePlayer->laneMap().sidestick >= 0;
    }
    int drumNotesSent() const { return renderer.notesSent.load(); }
    juce::String drumPluginName() const { return drumInstReady.load() ? drumInstDesc.name : juce::String(); }
    // Like renderOffline, but plays the song's drum plugin when it has one (the live drum plugin
    // pauses meanwhile). Any thread.
    bool renderSong (const Project&, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out,
                     const RenderProgress& progress = {}, RenderTail* tail = nullptr);

    // test aids
    RackSettings rackForTesting() const { return rackProc->getSettings(); }
    void tickForTesting() { timerCallback(); }

    // ---- notifications (message thread)
    std::function<void (juce::String riffId, int track, juce::String newId, juce::String oldId)> onTakeRecorded;
    // loop recording (message thread): pass = 0, 1, 2...; takeId is already in project->takes
    std::function<void (juce::String riffId, int track, int pass, juce::String takeId)> onLoopTake;
    std::function<void (juce::String riffId, int track, int takes)> onLoopFinished;
    std::function<void()> onTransportChanged;
    // beta 4: the device runs at another rate than its driver says (measured from the audio callbacks over the
    // first seconds). Recordings made like that play at the wrong pitch everywhere else. Called on the message thread.
    std::function<void (double reportedRate, double measuredRate)> onClockMismatch;   // (only once a restart of the device didn't fix it)
    // Beta 3: restart the audio device at the rate it's set to. With viaRate, it goes through that rate first, so a
    // driver that started its hardware at the wrong speed (the iRig HD 2's at 44100 while it says 48000) sets it again.
    void restartDevice (double viaRate = 0.0);
    // Beta 3: what a confirmed wrong speed leads to: the first time, a restart of the device (no warning); if it's still wrong, the warning
    enum class ClockFix { restartDevice, warn };
    static ClockFix clockFix (bool restartedAlready) noexcept { return restartedAlready ? ClockFix::warn : ClockFix::restartDevice; }
    std::function<void (const juce::String&)> onDeviceError;   // beta 4: the driver reported an error (message thread)
    // The standard rate (32000...192000) within 1.5% of 'measured', or 0 if none is: for checking the device's clock.
    static double nearestStandardRate (double measured);
    // 2.4.5: what one measurement of the device's real speed means. A mismatch is only reported when the next
    // measurement agrees: a device that was just plugged in can run at another rate for a few seconds while it settles.
    enum class ClockStep { ok, measureAgain, mismatch };
    static ClockStep clockStep (double reported, double measured, double suspectedBefore)
    {
        const double real = nearestStandardRate (measured);
        if (real <= 0.0 || std::abs (real - reported) <= 0.5) return ClockStep::ok;
        return suspectedBefore == real ? ClockStep::mismatch : ClockStep::measureAgain;
    }

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String&) override;

private:
    void timerCallback() override;
    void rewire();
    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int offset, int n);
    void restoreNext (std::shared_ptr<std::vector<PluginSlotState>> list, size_t idx, std::shared_ptr<juce::StringArray> missing,
                      std::function<void (juce::StringArray)> done);
    void restoreDrumPlugin (std::shared_ptr<juce::StringArray> missing, std::function<void (juce::StringArray)> done);

    std::unique_ptr<juce::AudioPluginInstance> drumInst;
    juce::PluginDescription drumInstDesc;
    juce::String drumInstUid;
    int drumGeneration = 0;                  // moves with every setDrumPlugin and clearDrumPlugin: the last one asked for wins
    juce::CriticalSection drumInstLock;      // the audio thread only try-locks it
    std::atomic<bool> drumInstReady { false }, drumAllOff { false };
    std::atomic<int> drumTest { 0 };
    std::vector<float> dropSnds[2];     // 2.4.6: Click-in, Chirp
    const std::vector<float>* dropSnd = nullptr;          // 2.4.6: made when the device starts (audio thread only reads it)
    std::atomic<int> dropGo { -1 };
    int dropPos = -1;
    juce::int64 drumTestAt = 0;
    juce::MidiBuffer drumMidi;
    juce::AudioBuffer<float> drumScratch;

    Project* project = nullptr;
    juce::PropertiesFile* settings = nullptr;
    bool audioOpened = false;

    std::unique_ptr<juce::AudioProcessorGraph> graph;
    juce::AudioProcessorGraph::Node::Ptr inNode, outNode, rackNode;
    struct Slot { juce::AudioProcessorGraph::Node::Ptr node; bool bypassed = false; juce::PluginDescription desc; juce::String uid; };
    std::vector<Slot> slots;
    int chainGeneration = 0;                 // moves when a song's chain is loaded: a plugin still loading for the one before is dropped

    // the layers' own plugins (see layerPlugin)
    void syncLayerPlugins();
    static void prepareLayerPlugin (juce::AudioPluginInstance&, double sr, int block);
    LayerPluginMap layerPlugs;                         // message thread (renderSong copies it under layerPlugMapLock)
    juce::CriticalSection layerPlugMapLock;            // changes to layerPlugs
    juce::CriticalSection layerPlugLock;               // playing them: the audio thread only try-locks it; a mixdown holds it
    std::set<juce::String> layerPlugsLoading;
    struct LayerPlugJob { juce::String uid, name, state; juce::PluginDescription desc; };
    std::deque<LayerPlugJob> layerPlugQueue;           // the ones waiting to load (see onLayerPluginLoad)
    bool layerPlugBusy = false;                        // one of them is loading, or about to
    int layerPlugsDone = 0, layerPlugsTotal = 0;
    juce::String layerPlugNow;
    void loadNextLayerPlugin();
    std::map<juce::String, juce::String> layerPlugProblems;   // uid: why it couldn't load
    double layerPlugSr = 0;
    int layerPlugBlock = 0, layerPlugGeneration = 0;
    AmpRackProcessor* rackProc = nullptr;

    // snapshot handoff
    juce::SpinLock snapLock;
    std::shared_ptr<Snapshot> snap;
    std::vector<std::shared_ptr<Snapshot>> graveyard;
    void updateKitPlayer();
    std::shared_ptr<SfzKitPlayer> livePlayer;
    void updateBassPlayer();
    std::shared_ptr<BassPlayer> liveBass;
    // 2.4.6: the song is over (not playing) but still ringing out: samples since, and since it was last heard. (transportLock)
    bool ringOut = false;
    juce::int64 ringAge = 0, ringQuiet = 0;
    juce::String loadingBass, missingBassReported;
    juce::String loadingKit, missingKitReported;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool> (true);
    struct Closing   // one plugin on its way out (already out of the sound)
    {
        juce::String name;
        juce::AudioProcessorGraph::Node::Ptr node;
        std::unique_ptr<juce::AudioPluginInstance> own;
        std::shared_ptr<juce::AudioPluginInstance> shared;   // (a lane's: a snapshot may hold it a moment longer)
        int waited = 0;
    };
    std::deque<Closing> closing;
    std::vector<std::function<void()>> closingThen;
    int closingDone = 0, closingTotal = 0;
    bool closingBusy = false;
    void closeNextPlugin();
    ResampleCache resampleCache;

    // transport (guarded by transportLock)
    juce::SpinLock transportLock;
    Transport transport;
    SongRenderer renderer;
    std::atomic<bool> playing { false }, transportEnded { false };
    PlayMode currentMode = PlayMode::loop;
    juce::String loopRiffId;
    double loopRangeFrom = 0, loopRangeTo = 0;   // (setLoopRange)

    // recording
    juce::AudioBuffer<float> recBuffer;
    std::atomic<bool> recActive { false }, recDone { false };
    juce::int64 recPos = 0, recTarget = 0;
    int recTrack = -1;
    double rackTempo = 0;   // audio thread: tempo last given to the rack (for synced delay)
    juce::String rackRiffId, appliedRackRiff;   // message thread
    int rackRiffIdx = -1;                       // audio thread: the riff whose tone the rack has while playing
    std::atomic<bool> rackFollowsPlayback { false };
    void applyRackFor (const juce::String& riffId, bool force);
    juce::String recRiffId;
    juce::int64 recOffset = 0, recLength = 0;
    juce::int64 recDryOffset = 0;                  // the dry guitar (recBuffer channel 2) skips the rack's latency
    std::atomic<int> reampTrack { -1 };
    juce::String monitorRiffId; int monitorLayer = -1;   // message thread (the audio thread has Snapshot::live)
    void liveInto (Snapshot&) const;                     // ...and liveAlso: the layers you hear yourself through
    std::atomic<int> rackLatencyNow { 0 };          // processingLatency(), for the audio thread (updated by the timer)
    int processingLatency() const { return juce::jmax (0, roundTripLatency() - deviceLatency.load()); }   // rack + plugins
    juce::AudioBuffer<float> dryIn, previewIn;     // audio thread: the guitar before the rack; HEAR IT's dry guitar
    // loop recording: the input goes round a ring buffer; the message thread copies out each pass
    bool recLoop = false;                          // set before recActive, while stopped
    std::atomic<juce::int64> recWritten { 0 };     // samples written to the ring so far
    juce::int64 recLat = 0;
    int recLoopPasses = 0;                         // message thread: passes handed over
    std::atomic<bool> recHearTakes { false };
    std::atomic<int> recMuted { -1 };              // the layer kept silent while recording (-1: none)
    void harvestLoop (bool final);
    // 2.4.6: the other inputs that record along (setAlsoInputs)
    struct AlsoChain
    {
        std::unique_ptr<AmpRackProcessor> rack;    // made the first time it's needed, then kept (message thread)
        std::atomic<bool> on { false };            // the audio thread plays it (set once the rack is ready)
        std::atomic<int> input { 0 };
        std::atomic<float> peak { 0.0f };
        int layer = -1;                            // message thread
        juce::AudioBuffer<float> io;               // audio thread: left and right (through the rack), and the input as it came
        juce::AudioBuffer<float> rec;              // as recBuffer: wet left, wet right, dry
        bool recording = false;                    // set before recActive, while stopped
        int recTrack = -1;
        juce::int64 recOffset = 0, recDryOffset = 0;
    };
    std::array<AlsoChain, maxAlso> also;
    std::vector<int> recAlsoLayers;                // message thread
    template <typename Fn> void eachRack (Fn&& fn)   // the AMP RACK and the other inputs' own (message thread)
    {
        fn (*rackProc);
        for (auto& c : also) if (c.rack != nullptr) fn (*c.rack);
    }

    // 2.4.5: the RECORDINGS folder (SETTINGS > FOLDERS): while recording, the take (after the rack, stereo) and the dry
    // guitar (mono) also go to WAV files there as they come in, written by a background thread so the audio thread
    // never waits for the disk. The audio thread uses the writers only under transportLock; the timer closes them.
    std::unique_ptr<juce::TimeSliceThread> diskThread;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> diskWet, diskDry;
    juce::int64 diskWetSkip = 0, diskDrySkip = 0;   // audio thread: count-in and latency still to leave out
    juce::int64 diskWetLeft = -1, diskDryLeft = -1; // audio thread: samples still to write (-1: until recording stops)
    void openRecordingFiles (const juce::String& riffName, const juce::String& layerName);
    void writeRecordingFiles (const float* l, const float* r, const float* dry, int n);   // audio thread, transportLock held
    void closeRecordingFiles();
public:
    juce::File lastRecordingFile;     // message thread: the WAV of the last take started (empty: none)
    juce::String recordingsProblem;   // message thread: why the last take couldn't be written to the folder (empty: fine)
private:

    // audio state
    std::atomic<double> sampleRate { 48000.0 };
    int maxBlock = 512;
    std::atomic<int> deviceLatency { 0 };
    std::atomic<bool> deviceRunning { false };
    std::atomic<bool> deviceUsable { true };   // 2.4.6: false while the device reports a nonsense sample rate (unplugged)
    // beta 4: the device's real speed (see onClockMismatch): when its first callback came, and samples since
    std::atomic<double> clockFirstMs { 0.0 };
    std::atomic<juce::int64> clockSamples { 0 };
    bool clockChecked = false; double clockFromMs = 0.0; juce::int64 clockFromSamples = 0;
    double clockSuspect = 0.0;
    bool clockRestarted = false;   // (Beta 3: a wrong speed was found and the device restarted once, by itself, to fix it)   // (the rate the first measurement suggested, waiting for the second to agree)
    std::atomic<bool> inputOn { false }, monitor { true }, masterMute { false };
    std::atomic<int> inputChannel { 0 };
    std::atomic<int> armedInput { LayerMix::defaultInput };
    std::atomic<bool> calActive { false }, calDone { false };
    juce::AudioBuffer<float> calBuf;   // what came in (one channel)
    std::vector<float> calClick;
    std::vector<int> calAt;            // where each click starts
    juce::int64 calPos = 0;            // (audio thread)
    int calReported = 0;
    double calSr = 0;
    std::shared_ptr<const juce::AudioBuffer<float>> refAudio;   // the reference track (under refLock)
    std::shared_ptr<const juce::AudioBuffer<float>> refRetired; // the one before (so the audio thread never frees it)
    double refRate = 48000;
    mutable juce::SpinLock refLock;
    std::atomic<bool> refOn { false }, refRestart { false };
    std::atomic<float> refGain { 1.0f };
    std::atomic<double> refStartSec { 0.0 };
    double refPos = 0;   // where it is in the reference, in its samples (audio thread)
    std::atomic<float> inputGain { 1.0f }, inPeak { 0 }, outPeak { 0 }, outPeakL { 0 }, outPeakR { 0 }, masterGain { 1.0f }, clickLevel { 0.5f };
    std::atomic<bool> countSticks { false };
    std::atomic<float> outSquaresL { 0 }, outSquaresR { 0 };   // sums of squares since takeOutputMeanSquare, over outSquaresN samples
    std::atomic<int> outSquaresN { 0 };
    juce::AudioBuffer<float> fx, mix;
    juce::MidiBuffer midi;
    PeakLimiter limiter;

    juce::AbstractFifo tunerFifo { 16384 };
    std::vector<float> tunerData = std::vector<float> (16384);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
