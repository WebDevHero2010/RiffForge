// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Engine.h"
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
    int armed = 0;
    PlayMode mode = PlayMode::loop;
    bool dirty = false;
    juce::File file;

    // Layer clipboard (holds a take id; takes are immutable, so slots can share one)
    juce::String layerClipboard, layerClipboardLabel;

    // wired up by MainComponent
    std::function<void()> onDirty;
    std::function<void (int)> refresh;
    std::function<void (const juce::String&, const juce::String&, std::function<void()>)> toast;
    std::function<void (const juce::String&)> selectRiff;
    std::function<void (int)> playSong;
    std::function<void (const juce::String&)> showTab;

    // Call after editing the project. playback=false for edits that don't affect audio (names etc.)
    void changed (int flags, bool playback = true)
    {
        dirty = true;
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

    // ---- layers
    void addLayer()
    {
        engine.stop();
        const int i = project.addTrack ({});
        if (i < 0) { say ("RiffForge supports up to " + juce::String (kMaxTracks) + " layers"); return; }
        armed = i;
        changed (R_EDITOR | R_RIFFS);
    }

    // Removes a whole layer (the track row and its recordings in every riff), with undo.
    void deleteLayer (int index, bool confirmIfRecorded = true)
    {
        if (index < 0 || index >= project.numTracks()) return;
        if (project.numTracks() <= 1) { say ("A project needs at least one layer"); return; }
        int recorded = 0;
        for (auto& r : project.riffs) recorded += index < (int) r.takes.size() && r.takes[(size_t) index].isNotEmpty();
        const auto name = project.tracks[(size_t) index].name;
        if (recorded > 0 && confirmIfRecorded)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete layer",
                "Delete the layer \"" + name + "\" and its recordings in " + juce::String (recorded) + (recorded == 1 ? " riff?" : " riffs?"), "Delete", "Cancel"),
                [this, index] (int r) { if (r == 1) deleteLayer (index, false); });
            return;
        }
        engine.stop();
        const auto track = project.tracks[(size_t) index];
        std::map<juce::String, juce::String> column;
        for (auto& r : project.riffs) column[r.id] = r.takes[(size_t) index];
        project.removeTrack (index);
        armed = juce::jlimit (0, project.numTracks() - 1, armed > index ? armed - 1 : armed);
        changed (R_EDITOR | R_RIFFS);
        if (toast) toast ("Deleted layer " + name, "Undo", [this, index, track, column]
        {
            if (project.numTracks() >= kMaxTracks) return;
            const int at = juce::jmin (index, project.numTracks());
            project.tracks.insert (project.tracks.begin() + at, track);
            for (auto& r : project.riffs)
            {
                auto it = column.find (r.id);
                r.takes.insert (r.takes.begin() + juce::jmin (at, (int) r.takes.size()), it != column.end() ? it->second : juce::String());
            }
            project.normalise();
            changed (R_EDITOR | R_RIFFS);
        });
    }
};

inline juce::String fmtTime (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); }
