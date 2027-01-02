// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <set>
#include "AmpRack.h"
#include "FxStrip.h"
#include "SfzKit.h"

constexpr int kMaxLayers = 99;   // layers per riff (2.4.0; was 16 for the whole song)

// Drum lanes. The first seven are the lanes every song before 2.4.6 has (and keep their place in
// the file); 2.4.6 adds a second crash, china, splash, ride bell, hat pedal and five toms of their own.
// "tom" stays: it is the old single tom lane, which spreads its hits round the kit's toms in fills.
namespace Lane
{
    enum { crash, ride, ohh, chh, tom, snare, kick,
           crash2, china, splash, bell, pedal, tom1, tom2, tom3, tom4, tom5, count };
    constexpr int legacyCount = 7;     // the lanes before 2.4.6 (COMPACT shows these)
    // the family a lane belongs to, among the first seven: where it folds in COMPACT, and what a
    // kit without that drum plays instead
    constexpr int family (int l)
    {
        return l == crash2 || l == china || l == splash ? crash : l == bell ? ride : l == pedal ? chh
             : l >= tom1 && l <= tom5 ? tom : l;
    }
    constexpr bool isTom (int l) { return l == tom || (l >= tom1 && l <= tom5); }
    constexpr bool isCrash (int l) { return family (l) == crash; }
    // 2.4.6: the KIT MIXER's faders: kick, snare, hats, toms, cymbals
    enum { mixKick, mixSnare, mixHats, mixToms, mixCymbals, mixCount };
    constexpr int mixGroup (int l)
    {
        const int f = family (l);
        return f == kick ? mixKick : f == snare ? mixSnare : (f == chh || f == ohh) ? mixHats : f == tom ? mixToms : mixCymbals;
    }
    // the 16 lanes top to bottom in the full grid (the old tom lane goes under them when it has hits)
    inline constexpr int fullOrder[] = { china, splash, crash, crash2, ride, bell, ohh, chh, pedal,
                                         tom1, tom2, tom3, tom4, tom5, snare, kick };
    inline constexpr int compactOrder[] = { crash, ride, ohh, chh, tom, snare, kick };
    // the key in song and pattern files, and the General MIDI note it plays (the old tom lane: none of its own)
    inline constexpr const char* keys[] = { "crash", "ride", "ohh", "chh", "tom", "snare", "kick",
                                            "crash2", "china", "splash", "bell", "pedal", "tom1", "tom2", "tom3", "tom4", "tom5" };
    inline constexpr int gmNote[] = { 49, 51, 46, 42, -1, 38, 36, 57, 52, 55, 53, 44, 50, 48, 45, 43, 41 };
    static_assert (sizeof (keys) / sizeof (keys[0]) == count && sizeof (gmNote) / sizeof (gmNote[0]) == count);
}

// Drum steps: off, hit, accent, ghost (a quiet hit)
namespace Step { enum : uint8_t { off = 0, hit = 1, accent = 2, ghost = 3 }; }
// 2.4.6: how a hit is played. Open hat: open (as before), half open, just a crack. Cymbals: let it
// ring (as before), choked (grabbed on the next step).
namespace Art { enum : uint8_t { normal = 0, half = 1, crack = 2, choke = 3, stick = 4, rim = 5, last = rim }; }   // a snare played as a sidestick (cross-stick) or a rimshot (rim and head at once)

struct DrumPart
{
    bool enabled = true;
    juce::String style = "Rock";        // the pattern's name, as shown ("Custom" once edited)
    juce::String patternId = "rf:rock"; // where it came from in the pattern library (see DrumPatterns.h)
    juce::String genre = "Rock";
    float swing = 0.0f;
    int unit = 16;             // 16 = 16th swing, 8 = 8th-note shuffle
    bool crashOnStart = true;
    bool fill = false;
    // 2.4.6: FILL INTO NEXT RIFF: in the song, a fill on the last bar before a different riff (not on every repeat), and
    // the crash on beat one of the new riff. On for new parts; songs from before 2.4.6 open with it off (they sound as they did).
    bool songFills = true;
    int bars = 1;              // the pattern's length: 1, 2 or 4 bars looped through the riff, or the whole riff (up to 64)
    bool wholeRiff = false;    // WHOLE RIFF: the part is as long as its riff, and follows the riff's length
    float intensity = 0.5f;    // how hard the drummer plays it: 0 calm, 0.5 as written, 1 all-out
    int beatUnit = 4;          // 2.4.6: the riff's bottom number, filled in where it's played (not saved; the riff has it)
    float humanize = 0.0f;     // HUMANIZE (2.4.6): 0 on the grid; up to 1, hits a little early or late and a little softer or harder (Drums.h humanTiming)
    float variation = 0.0f;    // VARIATION (2.4.0): 0 the same every pass; up to 1, each pass a little different (Drums.h riffStep)
    juce::String part;         // PART (2.4.0): Intro, Verse, Chorus... of the session (the pattern), made by DrumParts::make; empty = the pattern as it is
    std::array<std::vector<uint8_t>, Lane::count> pattern;  // steps for all its bars (Step::), res to a beat
    // 2.4.6: GRID: steps to a beat. 4 = 16ths (every song before 2.4.6), 3 = 8th-note triplets,
    // 6 = 16th-note triplets, 8 = 32nds
    int res = 4;
    // 2.4.6: a hit's own loudness (1-127, dragged in the grid; 0 = as its step says). Empty, or as long as the lane.
    std::array<std::vector<uint8_t>, Lane::count> vel;
    int velAt (int lane, int k) const { const auto& v = vel[(size_t) lane]; return k >= 0 && k < (int) v.size() ? v[(size_t) k] : 0; }
    // 2.4.6: how each hit is played (Art::; open hat and cymbal lanes). Empty, or as long as the lane.
    std::array<std::vector<uint8_t>, Lane::count> art;
    int artAt (int lane, int k) const { const auto& v = art[(size_t) lane]; return k >= 0 && k < (int) v.size() ? v[(size_t) k] : 0; }
    // 2.4.6: FEEL: how early or late each hit sits off the grid, as the AI Drummer (or its Humanize
    // model) heard a player put it. 0 = on the grid, else (value - 128) / 256 of a step (about +-half
    // a step). Empty, or as long as the lane. Plays always; HUMANIZE adds its own on top.
    std::array<std::vector<uint8_t>, Lane::count> feel;
    double feelAt (int lane, int k) const
    {
        const auto& v = feel[(size_t) lane];
        if (v.empty()) return 0;
        const auto x = v[(size_t) (k % (int) v.size())];
        return x == 0 ? 0.0 : (x - 128) / 256.0;
    }
    bool hasFeel() const { for (auto& v : feel) for (auto x : v) if (x) return true; return false; }
    static uint8_t feelValue (double steps) { const int x = juce::jlimit (1, 255, 128 + (int) std::lround (steps * 256.0)); return (uint8_t) (x == 128 ? 0 : x); }
    int length() const { return (int) pattern[0].size(); }
    int stepsPerBar() const { return bars > 0 ? length() / bars : length(); }
    bool operator== (const DrumPart&) const = default;   // (undo compares the song with how it was: History.h)
};

// The Virtual Bassist's part in one riff: notes on a 16th grid, looped through the riff.
struct BassNote
{
    int step = 0;          // where it starts, in 16ths from the start of the part
    int length = 2;        // how long it's held, in 16ths
    int pitch = 28;        // concert pitch as a MIDI note (the low E string is E1 = 28)
    uint8_t velocity = 100;
    bool operator== (const BassNote& o) const { return step == o.step && length == o.length && pitch == o.pitch && velocity == o.velocity; }
};

struct BassPart
{
    bool enabled = false;
    juce::String style;            // how it was written ("Follow the riff", "Root eighths", ...)
    int bars = 1;                  // its length (1 to 8 bars), looped through the riff
    int stepsPerBar = 16;          // the riff's beats per bar x 4
    std::vector<BassNote> notes;
    int length() const { return bars * stepsPerBar; }
    bool operator== (const BassPart&) const = default;
};

struct PluginSlotState
{
    juce::String descriptionXml;   // PluginDescription as XML
    juce::String name;
    juce::String stateBase64;
    bool bypassed = false;
    juce::String uid;              // which plugin this is while the song is open (not saved), so undo can bring it back
    // The same plugin in the same place, on or off alike (its settings aside: see LayerMix::plugins)
    bool sameSlot (const PluginSlotState& o) const { return uid == o.uid && name == o.name && bypassed == o.bypassed && descriptionXml == o.descriptionXml; }
    bool operator== (const PluginSlotState& o) const { return sameSlot (o); }
};

// 2.4.5: a point on a layer's volume envelope: where (in the riff's beats, from its start) and how loud
// (0 = silent, 1 = as the take is). Between points the level glides in a straight line; before the first
// and after the last it holds. No points: no envelope.
struct EnvPoint
{
    double beat = 0;
    float gain = 1.0f;
    bool operator== (const EnvPoint&) const = default;
};
struct Envelope
{
    std::vector<EnvPoint> points;   // sorted by beat
    bool active() const { return ! points.empty(); }
    float at (double beat) const;   // the level at that beat
    void add (double beat, float gain);   // a point (replacing one on the same beat); returns nothing, keeps them sorted
    // A section silent, with short fades either side so it doesn't click (fade in beats)
    void silence (double from, double to, double fade);
    bool operator== (const Envelope&) const = default;
};

// 2.4.6: a FILTER ENVELOPE (Riff Editor): a one-shot sweep. The line (0 closed .. 1 open) sets how open a filter
// is across the riff: low-pass (opens up to bright), high-pass (opens down to full) or band-pass, with resonance.
// On a layer, on the RIFF FX (the whole riff, after its FX) or on the MASTER FX (the whole mix in this riff).
struct FilterEnv
{
    enum Type { lowPass = 0, highPass = 1, bandPass = 2, numTypes = 3 };
    int type = lowPass;
    float resonance = 0.25f;   // 0..1
    Envelope env;
    bool active() const { return env.active(); }
    bool operator== (const FilterEnv&) const = default;
    juce::var toVar() const;   // {type, res, points: [[beat, open], ...]}
    static FilterEnv fromVar (const juce::var&);
    // where the filter sits for an openness: low/high-pass cutoff or band-pass centre, in Hz
    static float frequency (int type, float open);
    static juce::StringArray typeNames();
};

// 2.4.6: a lane's BALANCE stage. No controls of its own: it is the place 2.4.7's Auto Balance writes its
// level, low cut and narrow EQ cuts to, so a lane's own FX and EQ stay as the user set them. It plays
// first on the lane, before its FX and plugins (in the engine and in every export). It's saved only when
// it does something, so songs without it are written exactly as before.
struct Balance
{
    static constexpr int numDips = 2;
    struct Dip
    {
        float freq = 0.0f;     // Hz, 0: none
        float gainDb = 0.0f;   // a cut (-24..0 dB)
        float q = 2.0f;        // narrow: 0.3..12
        bool active() const { return freq > 0.0f && gainDb < 0.0f; }
        bool operator== (const Dip&) const = default;
    };
    float trimDb = 0.0f;       // -24..+12 dB
    float lowCut = 0.0f;       // high-pass, Hz (0: none; 20..1000)
    Dip dips[numDips];
    float shelfDb = 0.0f;      // a gentle high shelf, -6..+6 dB (0: none)...
    float shelfFreq = 4000.0f; // ...from this corner, 2..8 kHz
    bool active() const;
    bool operator== (const Balance&) const = default;
    juce::var toVar() const;   // {trim, lowCut, dips: [[freq, gain, q], ...], shelf: [freq, gain]}
    static Balance fromVar (const juce::var&);
};

// A layer's mix in one riff. Every riff has its own (so a guitar can sit left in the verse
// and right in the chorus).
// 2.4.6: the shapes a fade can have (LayerMix::fadeShape). x runs 0 (silent) to 1 (full).
namespace FadeShape
{
    enum { equalPower = 0, linear = 1, slow = 2, fast = 3, count = 4 };
    inline float gain (int shape, float x)
    {
        x = juce::jlimit (0.0f, 1.0f, x);
        switch (shape)
        {
            case linear: return x;
            case slow:   return x * x;                                // (stays quiet, then comes up)
            case fast:   return 1.0f - (1.0f - x) * (1.0f - x);       // (comes up quickly)
            default:     return std::sin (x * juce::MathConstants<float>::halfPi);
        }
    }
}

struct LayerMix
{
    // 2.4.6: the layer's permanent id. It never changes once made, goes with the layer wherever it
    // moves, and a copy of the layer gets a new one (Project::newLayerId). Saved with the song, so
    // 3.0's shared songs can tell layers apart (and credit who played them). Not compared below:
    // it isn't an edit.
    juce::String id;
    juce::String icon;   // its instrument (LayerIcons.h); empty: the one its name suggests. Kept here so it goes wherever the layer does.
    // 2.4.6: the audio input it records from: an index into the device's inputs that are on, or one of these. A new layer
    // has the default: whatever INPUT is set to.
    static constexpr int defaultInput = -2, mixInput = -1;   // (mixInput: the mix of the first two)
    int input = defaultInput;
    float volume = 0.8f, pan = 0.0f;
    bool mute = false, solo = false;
    FxStrip fx;          // 2.4.4: Layer FX, on this layer's recorded sound (goes with the layer, like its icon)
    Envelope env;        // 2.4.5: its volume envelope in this riff (before its FX, so echoes ring on)
    bool fxOff = false;  // its FX switched off as a whole (each effect keeps its settings and whether it's on)
    // 2.4.6: FADES (Riff Editor): a fade in at the layer's start and out at its end in this riff, in beats (0: none),
    // and their shape. Without them every take still gets a 2 ms ramp at the riff's edges (AudioEngine), so a
    // riff change or a loop never clicks.
    float fadeIn = 0.0f, fadeOut = 0.0f;
    int fadeShape = 0;   // FadeShape::
    FilterEnv filter;    // 2.4.6: its filter envelope in this riff (after its FX and plugins)
    Balance balance;     // 2.4.6: its balance stage (Auto Balance's; before its FX)
    // The layer's own plugins (PLUGINS on its lane), after its FX and before its volume and pan. They play in
    // the engine (AudioEngine::syncLayerPlugins). stateBase64 is brought up to date when the song is saved or
    // a plugin leaves, so it isn't compared: an edit inside a plugin isn't an undo step.
    std::vector<PluginSlotState> plugins;
    bool operator== (const LayerMix& o) const
    {
        return icon == o.icon && input == o.input && volume == o.volume && pan == o.pan && mute == o.mute && solo == o.solo && fx == o.fx && env == o.env && fxOff == o.fxOff && fadeIn == o.fadeIn && fadeOut == o.fadeOut && fadeShape == o.fadeShape && filter == o.filter && balance == o.balance
            && std::equal (plugins.begin(), plugins.end(), o.plugins.begin(), o.plugins.end(), [] (const PluginSlotState& a, const PluginSlotState& b) { return a.sameSlot (b); });
    }
};

struct Riff
{
    juce::String id, name;
    // Its colour in the riff bank and the song (Theme::trackColour 0..5). -1: by its place in the bank, as before;
    // moving a riff gives every riff its colour for good, so each keeps it wherever it goes (AppState::moveRiff).
    int colour = -1;
    // Its place in the riff bank (0 = top left, row by row). -1: right after the riff before it, as before; moving a
    // riff gives every riff its place for good, so the bank can have free slots between riffs (Project::riffSlots).
    int slot = -1;
    // 2.4.6: filter envelopes on the RIFF FX (this riff's layers, after its FX) and the MASTER FX (the whole mix while it plays)
    FilterEnv riffFilter, masterFilter;
    int bars = 4;
    double bpm = 120;   // each riff has its own tempo (2.4.0: to 0.01 BPM, so RiffWorks tempos come across exactly)
    int beatsPerBar = 4;   // and time signature: beatsPerBar / beatUnit
    // 2.4.5: real x/8 and x/16 time signatures. The tempo still counts quarter notes (like RiffWorks and every
    // DAW); a beat is the bottom number's note, so 7/8 at 120 is seven eighths at 240 eighths a minute. The
    // drums, bass and metronome play beats of that note (as 7/8 imports did before, as 7/4 at double tempo).
    int beatUnit = 4;      // 4, 8 or 16
    double beatBpm() const { return bpm * beatUnit / 4.0; }   // beats of the bottom number a minute
    juce::String meterText() const { return juce::String (beatsPerBar) + "/" + juce::String (beatUnit); }
    static int validUnit (int u) { return u == 8 || u == 16 ? u : 4; }
    // 2.4.6: beat grouping for x/8 and x/16: how the beats bunch up, "2+2+3" for a 7/8 (empty: the usual
    // one, beatGroups). The click accents each group's first beat, the drum grid shades them, and x/8
    // grooves are written to them. clickGroups: click only on each group's first beat (a 6/8 in two).
    juce::String grouping;
    bool clickGroups = false;
    std::vector<int> groups() const;   // the group lengths, adding up to beatsPerBar (x/4: one beat each)
    // which beats start a group (true for every beat in x/4)
    std::vector<bool> groupStarts() const;
    // 2.4.5: RIFF GAIN, the riff's own master (like RiffWorks): the whole riff louder or softer, after its
    // RIFF FX, without changing its mix. 1 = 0 dB; minGainDb..maxGainDb.
    float gain = 1.0f;
    static constexpr float minGainDb = -24.0f, maxGainDb = 6.0f;
    juce::String notes;
    DrumPart drums;
    // The riff's own layers (2.4.0: each riff has its own, like RiffWorks). These three always
    // have the same length: a layer's name, its take (id, empty = no take yet) and its mix.
    std::vector<juce::String> names;
    std::vector<juce::String> takes;
    std::vector<LayerMix> mix;
    int numLayers() const { return (int) names.size(); }
    juce::String layerName (int i) const { return i >= 0 && i < numLayers() ? names[(size_t) i] : juce::String(); }
    float drumVolume = 0.8f;           // the Virtual Drummer's lane in this riff (0 .. maxDrumVolume)
    static constexpr float maxDrumVolume = 2.0f;   // +6 dB (2.3.3; was 1.2): loud InstantDrummer settings in RiffWorks songs need it
    bool drumMute = false, drumSolo = false;
    BassPart bass;                     // the Virtual Bassist
    float bassVolume = 0.8f;           // its lane in this riff
    bool bassMute = false, bassSolo = false;
    RackSettings rack;                 // AMP RACK: the guitar tone for this riff
    FxStrip fx;                        // 2.4.4: Riff FX, on the riff's mix
    bool fxDrums = true, fxBass = true;  // ...with the drums, and the bass, in it too (D and B on the RIFF FX lane)
    bool fxOff = false;                // RIFF FX switched off as a whole (ON on its lane): the effects keep their settings
    bool fxMute = false;               // ...or muted for a moment (M on its lane), to hear the riff without them
    // RIFF FX's own plugins (PLUGINS on its lane): after its FX, on the same mix; ON and M switch them too
    std::vector<PluginSlotState> fxPlugins;
    // The Virtual Drummer's and Bassist's own FX and plugins in this riff (FX and PLUGINS on their lanes), on
    // their sound before it joins the riff's (and RIFF FX)
    FxStrip drumFx, bassFx;
    bool drumFxOff = false, bassFxOff = false;
    Balance drumBalance, bassBalance;  // 2.4.6: their balance stages (before their FX)
    std::vector<PluginSlotState> drumPlugins, bassPlugins;
    // every list of plugins in the riff: each layer's, the drums', the bass's and RIFF FX's
    template <typename F> void forEachPluginList (F&& f) { for (auto& m : mix) f (m.plugins); f (drumPlugins); f (bassPlugins); f (fxPlugins); }
    template <typename F> void forEachPluginList (F&& f) const { for (auto& m : mix) f (m.plugins); f (drumPlugins); f (bassPlugins); f (fxPlugins); }
    int numTakes() const { int n = 0; for (auto& t : takes) n += t.isNotEmpty(); return n; }
    // Is anything in this riff soloed? The drum and bass lanes' solo counts only while the Virtual Drummer or
    // Bassist is on: switched off, its lane isn't shown, so nothing would tell why the layers went quiet.
    bool anySolo() const
    {
        bool any = (drumSolo && drums.enabled) || (bassSolo && bass.enabled);
        for (auto& m : mix) any |= m.solo;
        return any;
    }
    bool operator== (const Riff&) const = default;
};

// 2.4.6: beat groupings. The usual grouping of n beats of x/8 (or x/16): threes when n divides by 3
// (6/8 = 3+3, 12/8 = 3+3+3+3), else twos with a three at the end (5/8 = 2+3, 7/8 = 2+2+3).
std::vector<int> defaultGrouping (int beats);
// "2+2+3" read for n beats (empty or not adding up to n: the default)
std::vector<int> parseGrouping (const juce::String&, int beats);
juce::String groupingText (const std::vector<int>&);
// the groupings to offer for n beats (2s and 3s; the default first), at most `most`
std::vector<std::vector<int>> groupingChoices (int beats, int most = 12);

struct SongBlock
{
    juce::String riffId; int repeats = 1;
    juce::String part;   // 2.4.6: the song part (SongPart::id) this block is in; empty: none
    bool plain = false;  // 2.4.6: no fill and no crash going from this block into the next (the drummer just carries on)
    bool operator== (const SongBlock&) const = default;
};

// 2.4.6: SONG PARTS (the Song lane's parts row): your own names over the song (INTRO, VERSE, GUITAR SOLO...).
// A part is the blocks tagged with its id, so it moves with them; the blocks next to each other with the
// same part are drawn as one.
struct SongPart
{
    juce::String id, name;
    int colour = 0;   // one of SongPart::colours()
    bool operator== (const SongPart&) const = default;
    static const std::vector<juce::Colour>& colours();
    static juce::StringArray usualNames();   // Intro, Verse, Pre-chorus, Chorus, Bridge, Guitar solo, Outro
};

// 2.4.5: SONG VERSIONS: other arrangements of the same riffs (a radio edit, a live version, a long intro...).
// The one playing is always Project::song; the others wait here, each with its own name and blocks.
struct SongVersion
{
    juce::String name;
    std::vector<SongBlock> song;
    bool operator== (const SongVersion&) const = default;
};

struct Take
{
    std::shared_ptr<const juce::AudioBuffer<float>> audio;   // stereo
    double sampleRate = 48000.0;
    // Re-amping: the guitar as it came in, before the AMP RACK and PLUGINS (mono, same length and
    // timing as audio). Takes recorded before 2.2 don't have one.
    std::shared_ptr<const juce::AudioBuffer<float>> dry;
};

// Take comping (Comp.h): [start, end) of a layer's comp comes from `take` (samples at the take's rate).
struct CompPiece
{
    juce::String take;
    juce::int64 start = 0, end = 0;
    bool operator== (const CompPiece& o) const { return take == o.take && start == o.start && end == o.end; }
};

// A plugin in the PLUGINS chain, as undo sees it (History.h)
struct PluginRef
{
    juce::String uid, name;
    bool bypassed = false;
    bool operator== (const PluginRef&) const = default;
};

struct Project
{
    juce::String name = "Untitled Song";
    juce::String drumKit = "Black Pearl"; // Virtual Drummer kit for the whole song (see Kits::names)
    juce::String bassInstrument = "Growlybass Lite";   // Virtual Bassist sound for the whole song (see Bass.h)
    double bpm = 120;                     // defaults for new riffs (and for files saved before riffs had their own)
    int beatsPerBar = 4;
    // Tempos are kept to 0.01 BPM, between 40 and 300.
    static double clampBpm (double v) { return juce::jlimit (40.0, 300.0, std::round (v * 100.0) / 100.0); }
    // "120", "117.5" or "93.25": no trailing zeros.
    static juce::String bpmText (double v)
    {
        auto s = juce::String (clampBpm (v), 2);
        if (s.containsChar ('.')) s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        return s;
    }
    bool metronome = true;
    int countInBars = 1;         // LEAD IN: 0 (none) to 4 bars of count-in before recording
    bool loopTakes = false;      // TAKES: LOOP keeps recording pass after pass, each extra take on a new layer
    bool loopMuteTakes = true;   // LOOP mutes the extra take layers; LOOP (NO MUTE) leaves them playing
    int latencyOffsetMs = 0;            // added on top of the driver-reported latency
    juce::String referenceFile;         // 2.4.5: REFERENCE TRACK: a mix to compare the song with (the file's full path; not undone)
    std::vector<Riff> riffs;
    std::vector<SongBlock> song;
    juce::String versionName = "Main";     // 2.4.5: the name of the arrangement in `song`
    // 2.4.5: when the song began as a RiffWorks import: {"app": "RiffWorks", "file": "Song.rws", "importedAt": "2026-12-24",
    // "appVersion": "2.4.5"}. Kept through every save (CloudForge shows these songs as started in RiffWorks).
    juce::var importedFrom;
    // 2.4.5: the id a project shared on CloudForge carries, so a song made from the download finds its original
    // (CloudShare::findRemixSource). Empty for songs that weren't downloaded.
    juce::String sharedId;
    // 2.4.6: the layer names that are singing (Transcribe lyrics listens to only these). Empty: not picked yet.
    juce::StringArray vocalLayers;
    juce::String lyrics;   // 2.4.6: the song's words, as LRC lines when they're timed (Transcribe lyrics, or typed)
    std::vector<SongVersion> versions;     // and the song's other arrangements (SongVersion)
    std::vector<SongPart> songParts;       // 2.4.6: the parts the song's blocks are tagged with (for all its versions)
    const SongPart* findPart (const juce::String& id) const { for (auto& sp : songParts) if (sp.id == id) return &sp; return nullptr; }
    void dropUnusedParts();               // parts no block of any version uses any more
    // Switches to versions[i] (the one playing now takes its place in the list). False if there's no such version.
    bool switchVersion (int i);
    // A riff that's deleted leaves every arrangement
    void removeFromSongs (const juce::String& riffId);
    std::vector<PluginSlotState> plugins; // the PLUGINS chain is the same for the whole song
    // When drumKit is Kits::pluginKit, the Virtual Drummer plays this instrument plugin over MIDI,
    // with these note numbers (General MIDI drums by default).
    PluginSlotState drumPlugin;
    KitLaneMap drumNotes;
    int drumMidiChannel = 1;              // 1-16; the channel the drum plugin listens on
    // The room the Virtual Drummer plays in (DrumRoom.h) and how much of it is heard (0..1).
    // Not added to a drum plugin, which has rooms of its own.
    juce::String drumRoom = "studio";
    float drumRoomLevel = 0.35f;
    std::array<float, Lane::mixCount> kitMix {};   // 2.4.6: KIT MIXER, dB per group (Lane::mix*): kick, snare, hats, toms, cymbals
    FxStrip songFx;                       // 2.4.4: Song FX (MASTER FX), on everything that plays, before the master limiter
    bool songFxDrums = true, songFxBass = true;   // MASTER FX on the Virtual Drummer / Virtual Bassist too
    std::map<juce::String, Take> takes;
    int loadedVersion = 3;   // the file format it was opened from (not saved): before 3, its layers were the song's and were moved into each riff
    // A comped take's pieces, by the comp take's id, so it can be edited again (Comp.h). Their
    // takes are saved with the song even when no layer plays them.
    std::map<juce::String, std::vector<CompPiece>> comps;
    // 2.4.5: time-stretched takes (TakeStretch.h): by the stretched take's id, the take it was stretched from and how
    // much longer it is (new length / original length). The originals are saved with the song, so stretching again
    // always starts from them (no loss from stretching a stretch).
    struct Stretched { juce::String from; double ratio = 1.0; bool operator== (const Stretched&) const = default; };
    std::map<juce::String, Stretched> stretches;
    // The takes a song (or just the riffs in `only`) needs: what its layers play, and what their comps are made of.
    std::set<juce::String> takesUsed (const juce::StringArray* only = nullptr) const;

    Riff* findRiff (const juce::String& id);
    const Riff* findRiff (const juce::String& id) const;
    double riffSeconds (const Riff& r) const { return r.bars * r.beatsPerBar * 60.0 / r.beatBpm(); }
    double songSeconds() const;
    std::vector<juce::String> songSegments() const;   // riff ids, repeats expanded
    std::vector<bool> songPlainSegments() const;      // 2.4.6: lined up with songSegments(): no fill or crash after this one (SongBlock::plain)
    std::vector<bool> songBlockEnds() const;          // 2.4.6: lined up with songSegments(): the last pass of its song block
    // A new riff, with no layers yet (like RiffWorks: recording makes the first). With 'like', it
    // has that riff's drum and bass lane levels and tone.
    Riff makeRiff (const juce::String& name, const Riff* like = nullptr) const;
    // DUPLICATE: a copy of the riff with its own id, layers and takes included (they share audio).
    Riff duplicateRiff (const Riff&, const juce::String& name) const;
    // Where each riff is in the bank (riffs are kept in that order): its own slot, or the one after the riff
    // before it; always after the one before
    std::vector<int> riffSlots() const;
    int riffAtSlot (int slot) const;   // the riff in that slot, -1 if it's free
    int lastRiffSlot() const;          // the last slot with a riff (-1: none)
    // The riff at `from` to slot `toSlot` of the bank: a free slot takes it as it is (its old slot is left free); in a
    // taken one, that riff and the ones right after it move along by one, up to the next free slot. Every riff first
    // keeps the slot and colour it has now, so the colours go with the riffs. The song's blocks stay. False if
    // nothing moved.
    bool moveRiff (int from, int toSlot);
    // 2.4.5: SORT in the riff bank. The riffs fill the bank from the first slot with no gaps, in this order:
    // byName (natural: Riff 2 before Riff 10), bySong (the order they first play in the song; the rest after, as they
    // were) or closeGaps (as they are). Each keeps its colour; layers and the song's blocks stay. False if nothing moved.
    enum class RiffSort { byName, bySong, closeGaps };
    bool sortRiffs (RiffSort);

    static void normalise (Riff&);                     // names, takes and mix the same length (a riff can have none)
    void normalise();                                  // every riff
    static juce::String nextLayerName (const Riff&);
    static int addLayer (Riff&, const juce::String& name = {});   // returns the new index, -1 at the limit
    // Loop recording: a new layer for take number `takeNumber` (2, 3...) of layer `fromLayer` in `riff`,
    // named "<layer> Take N", with that layer's volume and pan, muted so the takes don't all play at
    // once (unless mute is false). Returns its index, -1 at the layer limit.
    static int addTakeLayer (Riff& riff, int fromLayer, int takeNumber, const juce::String& takeId, bool mute = true);
    static void removeLayer (Riff&, int index);
    // MIX TO ALL RIFFS: each of `to`'s layers gets the mix of `from`'s layer with the same name (the
    // second "Rhythm" the second's); layers `from` doesn't have keep theirs. Icons stay as they are.
    static void copyMixByName (const Riff& from, Riff& to);
    // Layer FX: `from`'s layer's FX onto every layer of `to` with that name. Returns how many got them.
    static int copyFxByName (const Riff& from, int layer, Riff& to);
    // Layer names across the song, in order of first use (stems: one per name)
    juce::StringArray layerNamesInSong() const;
    juce::int64 audioBytes() const;   // the takes (and their dry guitars) in memory
    double nativeRate() const;        // the rate most of the song's takes were recorded at (48 kHz with none): lossless exports keep it
    // Dry stems: a copy whose takes play their clean guitar (as recorded, before the amp and effects),
    // each layer at full volume in the centre. Takes without one (before 2.2, imports) are left out.
    Project withDryTakes() const;

    static Project createDefault();   // clean start: empty song, one "Riff 1" with no layers yet
    static Project createDemo();      // two riffs, a song and 8 layers in each (used by tests)
};

// 2.4.6: where the song is at a moment: which block, which bar and beat of it, and of the whole song.
struct SongPosition
{
    int block = -1;              // the song block playing (-1: no song)
    int barInBlock = 0;          // 0-based, counting repeats
    int barsInBlock = 0;
    int songBar = 0;             // 0-based, from the start of the song
    int beat = 0, sixteenth = 0; // 0-based
    int songBars = 0;
    double seconds = 0, total = 0;
    static SongPosition at (const Project&, double seconds);
};

juce::String newId();
DrumPart drumsFromVarForTesting (const juce::var&);   // (tests: a drum part as the song file has it)
// 2.4.6: a layer's permanent id ("L" + 32 hex digits: unique across songs and computers)
juce::String newLayerId();

// .riffforge files are zip archives: project.json + takes/<id>.flac
// 2.4.6: the new file is read back and checked before it replaces the old one (a bad disk write is caught while
// the song is still in memory). keepBackup: the file it replaces stays beside it as "<name>.riffforge.bak".
bool saveProjectFile (const Project&, const juce::File&, juce::String& error, const juce::StringArray* onlyRiffs = nullptr, bool keepBackup = false);
// 2.4.6: is every file inside this song file as it was written? (sizes and checksums)
bool songFileIntact (const juce::File&);
// 2.4.5: the song's project.json, as saved in a .riffforge, with what CloudForge shows: "appVersion", "credits"
// for the drum kit and bass ({credit, licence, licenceUrl, homepage}), and "tone3000" {id, url, author, licence}
// on each amp, cab or pedal whose capture came from TONE3000. withoutPluginState leaves out plugins' saved settings
// (CloudForge's project_info, sent when the project file itself isn't shared).
juce::String riffForgeVersion();   // e.g. "2.4.5-beta"
juce::var importMark (const juce::String& app, const juce::String& file);   // a new importedFrom (today, this version)
// 2.4.5: takes out what only means something on this computer, before a song is shared: the folders its plugins are in
// (another computer finds them by their ids), its reference track, and the name of the RiffWorks file it came from.
void prepareForSharing (Project&);
juce::var importMarkForSharing (const juce::var& importedFrom);   // a copy without the RiffWorks file's name (for CloudForge)
juce::var projectJson (const Project&, const juce::StringArray* onlyRiffs = nullptr, bool withoutPluginState = false);
// 2.4.6: a recording inside a song file that didn't come back as it was saved (its checksum in the file doesn't
// match, or it can't be read at all). The song still opens; this says which ones, so the user can be told.
struct DamagedRecording { juce::String takeId; bool dry = false; };
bool loadProjectFile (Project&, const juce::File&, juce::String& error, std::vector<DamagedRecording>* damaged = nullptr);
// where each damaged recording plays, for the warning: "Chorus, layer 5 (wokal 1)", "... (its re-amp copy)"
juce::StringArray describeDamaged (const Project&, const std::vector<DamagedRecording>&);
// 2.4.6 repair: drops the damaged re-amp (dry) copies (their layers play as before, they just can't be re-amped).
// Returns how many it dropped; damaged takes stay as they are.
int dropDamagedDry (Project&, const std::vector<DamagedRecording>&);   // also reads files from the Electron version
// 2.4.6: OLDER VERSIONS: whether a drum part is saved with a simplified copy that 2.4.5 and before understand, and that copy
bool needsLegacyCopy (const DrumPart&);
std::array<std::vector<uint8_t>, Lane::count> legacyPattern (const DrumPart&);
juce::var drumsVarForTesting (const DrumPart&);   // (tests: a drum part as the song file has it)

// Where a tone (NAM capture or IR id) plays in the song: "Verse · amp", "Solo · pedal 1"... (Tones window)
juce::StringArray toneUsesInSong (const Project& p, const juce::String& toneId);
