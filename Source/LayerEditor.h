// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "Lanes.h"
#include "SongViews.h"
#include "FxEditor.h"

// 2.4.5: the LAYER EDITOR, over the main window (right-click a layer: Open the layer editor). The riff bank stands
// down its left side (the same pads, two wide), the selected riff's layers fill the middle, taller and zoomable,
// with the editing buttons above them: cut, copy, paste, silence, volume, fades, crossfade, snap, undo and zoom.
// RIFF FX, MASTER FX and each layer's FX and VOL (volume envelope) are there too. Below: the song, to jump between
// riffs, with play keys for the song (back a block, play/pause, on a block) and, above the layers, one that plays
// and stops the riff being edited (Beta 2). Edits go into the song as they're made, with undo, like everything else.
class LayerEditor : public juce::Component, private juce::ScrollBar::Listener
{
public:
    explicit LayerEditor (AppState&);
    ~LayerEditor() override;
    LanesComponent lanes;
    RiffGrid bank;
    std::function<void()> onClose;

    void refresh (int flags);                   // after st.changed / refresh (R_EDITOR, R_RIFFS, R_SONG)
    void setPlayhead (double progress, bool recording) { lanes.setPlayhead (progress, recording); }
    void setTransport (bool songPlaying, bool riffPlaying);   // the play keys' play/pause icons
    void showLayer (int layer);                 // scrolled so that layer shows
    void zoomBy (double factor, double aroundBeat = -1);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    struct Ruler : juce::Component
    {
        explicit Ruler (LayerEditor& e) : ed (e) {}
        LayerEditor& ed;
        void paint (juce::Graphics&) override;
    };
    struct SongStrip : juce::Component, juce::SettableTooltipClient
    {
        explicit SongStrip (LayerEditor& e) : ed (e) {}
        LayerEditor& ed;
        std::vector<std::pair<juce::Rectangle<float>, juce::String>> blocks;   // (as last painted)
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
    };

private:
    AppState& st;
    juce::Rectangle<int> frame;   // the window, inside the dimmed main screen
    juce::TextButton close { "X" }, cut { "CUT" }, copy { "COPY" }, paste { "PASTE" }, silence { "SILENCE" }, volume { "VOLUME" },
                     fadeIn { "FADE IN" }, fadeOut { "FADE OUT" }, xfade, snap, undo { "UNDO" }, fit { "FIT RIFF" },
                     zoomOut { "-" }, zoomIn { "+" }, create { "CREATE" }, prev, next;
    FxButton layerFx { "RIFF FX" }, fx4all { "MASTER FX" };
    // 2.4.5 Beta 2: play keys. The song's (back a block, play/pause, on a block) by the song strip;
    // the riff's (play/stop the riff being edited, looping) above the layers
    RoundButton songBack { RoundButton::rewind }, songPlay { RoundButton::play }, songNext { RoundButton::forward }, riffPlay { RoundButton::play };
    juce::Slider zoom;
    juce::Label title, zoomLabel, fxLabel, saveNote, riffsLabel, songLabel, status, layersLabel;
    juce::Viewport view;
    juce::ScrollBar hbar { false };
    Ruler ruler { *this };
    SongStrip song { *this };
    juce::String lastRiff;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void syncView();      // the scroll bar, zoom slider and ruler from lanes.viewFrom / viewBeats
    void setZoom (double beats, double keepBeat);
    void updateStatus();
    void updateButtons();
    void stepRiff (int by);
};
