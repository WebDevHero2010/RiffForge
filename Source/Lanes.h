// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "FxEditor.h"

// Track lanes for the selected riff: the Virtual Drummer's and Bassist's lanes (only while they're on in
// this riff), then the recorded layers, with a playhead overlay.
class LanesComponent : public juce::Component
{
public:
    static constexpr int headW = 452;   // (2.4.4: room for the FX button)
    static int rowH() { return Theme::soft() ? 60 : 50; }   // (Bloom in the Window's waveforms are a little taller)
    explicit LanesComponent (AppState&);
    void rebuild();
    void setPlayhead (double progress, bool recording);   // progress < 0 hides it
    void resized() override;
    void paint (juce::Graphics&) override;   // (a riff with no layers yet says how to start)
    int getNumLayers() const { return juce::jmax (0, rows.size() - virtualRows); }   // rows = drums, bass (when on), then one per layer
    int firstLayerRow() const { return virtualRows; }   // how many lanes come before the first layer's (0 to 2)
    int preferredHeight() const { return rowH() * (st.riff().numLayers() + virtualRows) + 46; }
    double playProgress() const { return overlay.progress; }   // 0..1 through the riff, < 0 while it isn't playing
    const std::vector<std::pair<float, float>>& peaksFor (const juce::String& takeId);
    void openComp (int layer);   // COMP TAKES next to that layer's lane
    void pickIcon (int layer);   // the instrument shown on it (LayerIcons.h)
    // Import audio: a WAV/AIFF/FLAC/OGG/MP3 as it is, or a REX loop at the riff's tempo, into a
    // layer of the selected riff (-1: its first empty layer, or a new one), with undo.
    void chooseAudioFor (int layer);
    void importAudio (const juce::File&, int layer);

private:
    struct Overlay : juce::Component
    {
        double progress = -1; bool rec = false;
        void paint (juce::Graphics&) override;
    };
    AppState& st;
    juce::OwnedArray<juce::Component> rows;
    juce::TextButton addLayerBtn { "+ ADD LAYER" };
    FxButton riffFxBtn;   // 2.4.4: LAYER FX (this riff's layers)
    juce::TextButton addDrumsBtn { "+ DRUMMER" }, addBassBtn { "+ BASSIST" };   // shown while that one is off in this riff
    int virtualRows = 0;   // the drum and bass lanes shown (they come first)
    Overlay overlay;
    std::map<juce::String, std::vector<std::pair<float, float>>> peakCache;
    std::unique_ptr<juce::FileChooser> chooser;
    void setIcon (const juce::String& riffId, int layer, const juce::String& icon, bool everyRiff);
};
