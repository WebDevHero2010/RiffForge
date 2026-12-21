// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Engine.h"
#include "FootSwitch.h"
#include "History.h"
#include "Widgets.h"

enum RefreshFlags
{
    R_RIFFS = 1, R_SONG = 2, R_EDITOR = 4, R_AMP = 8, R_DRUMS = 16, R_SETUP = 32,
    R_TRANSPORT = 64, R_PLUGINS = 128, R_ALL = 0xffff
};

// Shared state + actions that every panel can reach.
struct AppState
{
    AppState (AudioEngine& e, juce::ApplicationProperties& p) : engine (e), props (p) {}

    AudioEngine& engine;
    juce::ApplicationProperties& props;
    Project project;
    juce::String selRiff;
    int armed = -1;                // the layer that records next; -1 when none is armed
    PlayMode mode = PlayMode::loop;
    bool dirty = false;
    juce::File file;

    // Punch-in: drag across the riff tape to record only these beats of a riff (the rest of the take stays)
    struct Punch
    {
        juce::String riffId;
        double fromBeat = 0, toBeat = 0;
        bool activeFor (const juce::String& id) const { return id == riffId && toBeat > fromBeat; }
    } punch;

    FootSwitch* footSwitch = nullptr;   // MIDI pedals (owned by MainComponent)
    float meterIn = 0, meterOut = 0;    // the latest input and output peaks (MainComponent's meters; AMP FORGE shows them too)

    // Layer clipboard (holds a take id; takes are immutable, so slots can share one)
    juce::String layerClipboard, layerClipboardLabel;

    // wired up by MainComponent
    std::function<void()> onDirty;
    std::function<void (int)> refresh;
    std::function<void (const juce::String&, const juce::String&, std::function<void()>)> toast;
    std::function<void (const juce::String&)> toastWithUndo;   // sayWithUndo
    std::function<void (bool redo)> undo;                      // one step back (or forward again) in the song's history
    std::function<void (const juce::String&)> selectRiff;
    std::function<void (int)> playSong;
    std::function<void (const juce::String&)> showTab;
    std::function<void (const juce::String&)> switchOn;   // "drums" or "bass": the Virtual Drummer or Bassist on in the selected riff (+ DRUMMER, + BASSIST)
    std::function<void (const juce::File&, int)> importAudio;   // an audio file or REX loop into a layer of the selected riff (-1: the first empty one)
    std::function<void (int)> openComp;   // COMP TAKES for a layer of the selected riff (the lane's COMP, C, the loop toast)

    // Undo and redo. An edit needs nothing more than changed(): what changed becomes a step, named after it.
    // history.name ("Record Lead") says it better where the change alone can't.
    History history;

    // Call after editing the project. playback=false for edits that don't affect audio (names etc.)
    int changeCount = 0;   // counts changes (the background copy for crash recovery saves when it moves)
    void changed (int flags, bool playback = true)
    {
        dirty = true;
        ++changeCount;
        if (playback) engine.projectChanged();
        if (onDirty) onDirty();
        if (refresh && flags) refresh (flags);
    }

    Riff& riff()
    {
        if (auto* r = project.findRiff (selRiff)) return *r;
        selRiff = project.riffs.front().id;
        return project.riffs.front();
    }

    juce::Colour riffColour (const juce::String& id) const
    {
        for (size_t i = 0; i < project.riffs.size(); ++i)
            if (project.riffs[i].id == id) return Theme::trackColour ((int) (i % 6));
        return Theme::muted;
    }

    void say (const juce::String& m) { if (toast) toast (m, {}, {}); }
    // Says what an edit did, with an UNDO button, while that edit is the last one. Call it right after changed().
    void sayWithUndo (const juce::String& m) { if (toastWithUndo) toastWithUndo (m); }

    // ---- layers (each riff has its own: these act on the selected riff)
    void addLayer()
    {
        engine.stop();
        const int i = Project::addLayer (riff());
        if (i < 0) { say ("A riff can have up to " + juce::String (kMaxLayers) + " layers"); return; }
        armed = i;
        changed (R_EDITOR | R_RIFFS);
    }

    // Removes a layer from the selected riff (with its recording), with undo.
    void deleteLayer (int index, bool confirmIfRecorded = true)
    {
        auto& r = riff();
        if (index < 0 || index >= r.numLayers()) return;
        const auto name = r.names[(size_t) index];
        if (r.takes[(size_t) index].isNotEmpty() && confirmIfRecorded)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete layer",
                "Delete the layer \"" + name + "\" and its recording in " + r.name + "?", "Delete", "Cancel"),
                [this, index] (int res) { if (res == 1) deleteLayer (index, false); });
            return;
        }
        engine.stop();
        Project::removeLayer (r, index);
        if (armed >= 0) armed = r.numLayers() == 0 ? -1 : juce::jlimit (0, r.numLayers() - 1, armed > index ? armed - 1 : armed);   // -1: nothing armed
        changed (R_EDITOR | R_RIFFS);
        sayWithUndo ("Deleted layer " + name);
    }
};

inline juce::String fmtTime (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); }
