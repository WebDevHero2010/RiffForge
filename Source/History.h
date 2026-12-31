// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <optional>
#include "Project.h"

struct AppState;

// Undo and redo for the whole song (2.4.3). It keeps states, not commands: after an edit, the song's
// riffs (layers, mix, drums, bass, tone, tempo...), the song order, the drum and bass sounds and the
// plugin chain are compared with how they were before, and what changed names the step. So an edit only
// has to call AppState::changed(), as it always did, to be undoable.
//
// States share the riffs that didn't change, and hold take ids rather than audio (takes are immutable and
// stay in Project::takes), so a step costs about one riff's settings. Plugins live in the engine: a state
// only lists them, and one that leaves the chain is "parked" here with its settings, to be loaded again.
//
// Not in here: the metronome, count-in, TAKES mode and latency, and anything that's the app's rather than
// the song's. Message thread only.
class History
{
public:
    static constexpr int kMaxSteps = 100;

    struct State
    {
        std::vector<std::shared_ptr<const Riff>> riffs;
        std::vector<SongBlock> song;
        juce::String versionName;            // 2.4.5: song versions
        std::vector<SongVersion> versions;
        juce::String drumKit, bassInstrument, drumRoom;
        float drumRoomLevel = 0;
        FxStrip songFx;
        bool songFxDrums = true, songFxBass = true;
        KitLaneMap drumNotes;
        int drumMidiChannel = 1;
        double bpm = 120;                   // what new riffs start from (moves with a riff's own)
        int beatsPerBar = 4;
        std::vector<PluginRef> plugins;     // the PLUGINS chain, in order
        juce::String drumPluginUid;         // the drum plugin ({}: none)
        int serial = 0;                     // which state this is (for atSaved)

        bool sameAs (const State&) const;   // (apart from the serial)
        // Everything but the plugins, which take a while to load: MainComponent::applyPlugins does those.
        void applyTo (Project&) const;
    };
    struct Step
    {
        State state;                        // what to go to
        juce::String label;                 // what the edit was: "Volume Lead"
        juce::String riffId;                // the riff it was made in ({}: none, or several)
        juce::String selRiff;               // the riff and the armed layer at the time
        int armed = -1;
    };

    void reset (AppState&);                 // another song: nothing to undo, and as saved
    // Makes a step of what changed since the last call, if anything did. Called between edits: not while a
    // knob is being turned or a take recorded, so those are one step. typing: a text field has the
    // keyboard (what's typed in one go is one step).
    void settle (AppState&, bool typing = false);
    // The next step's name, where the change alone doesn't say it (a take was recorded, pasted, re-amped...).
    // Call it along with changed().
    void name (const juce::String& label) { hint = label; }

    bool canUndo() const { return ! undoSteps.empty(); }
    bool canRedo() const { return ! redoSteps.empty(); }
    juce::String undoLabel() const { return canUndo() ? undoSteps.back().label : juce::String(); }
    juce::String redoLabel() const { return canRedo() ? redoSteps.back().label : juce::String(); }
    juce::String undoTip (bool redo) const  // for the buttons
    {
        const auto keys = redo ? " (Shift+Ctrl/Cmd+Z)" : " (Ctrl/Cmd+Z)";
        if (redo) return canRedo() ? "Redo: " + redoLabel() + keys : juce::String ("Nothing to redo");
        return canUndo() ? "Undo: " + undoLabel() + keys : juce::String ("Nothing to undo");
    }
    // Moves one step back or forward and returns what to restore. (settle() first.)
    std::optional<Step> step (AppState&, bool redo);
    // Straight to a place in the list: 0 is the song as it was opened, position() is now.
    std::optional<Step> jumpTo (AppState&, int position);
    void restored (AppState&);              // the step's state is in the project now: that's no new edit
    void notePlugins (AppState&);           // ...nor is the plugin chain, once it has loaded

    int position() const { return (int) undoSteps.size(); }
    bool hasForgotten() const { return forgotten; }   // there were more than kMaxSteps
    juce::StringArray labels() const;       // every step, oldest first (the ones after position() can be redone)
    int serial() const { return base.serial; }
    bool pending (const AppState&) const;   // an edit hasn't been made a step yet

    // While one of these is alive no steps are made: what happens meanwhile becomes one step.
    class Hold
    {
    public:
        explicit Hold (History& h) : count (h.holds) { ++*count; }
        ~Hold() { --*count; }
    private:
        std::shared_ptr<int> count;
        JUCE_DECLARE_NON_COPYABLE (Hold)
    };
    bool held() const { return *holds > 0; }

    // A plugin that's about to be unloaded, with its settings, so undo can bring it back.
    void park (const PluginSlotState&);
    const PluginSlotState* parked (const juce::String& uid) const;

    // The title's "unsaved" star: back at the state that was saved, there's nothing to save.
    void markSaved (AppState&);
    void neverSaved() { savedSerial = -1; }  // (a recovered or imported song)
    bool atSaved (const AppState&) const;

private:
    struct What { juce::String label, riffId; bool run = false; };   // run: a value that moves (the same again is the same step)
    static What describe (const State& before, const State& after);
    static What describeRiff (const Riff& before, const Riff& after);
    State capture (AppState&) const;
    void forgetUnusedPlugins();
    static juce::String settingsOf (const Project&);

    std::vector<Step> undoSteps, redoSteps;
    State base;                             // the song as of the last settle()
    bool started = false, forgotten = false;
    int seen = 0;                           // AppState::changeCount then
    int lastSerial = 0, savedSerial = -1;
    juce::String savedSettings;
    juce::String selRiff;
    int armed = -1;
    juce::String hint;
    juce::uint32 lastAt = 0;
    bool lastRun = false, lastTyping = false;
    std::map<juce::String, PluginSlotState> parkedPlugins;
    std::shared_ptr<int> holds = std::make_shared<int> (0);
};
