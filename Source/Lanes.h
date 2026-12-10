// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"

// Track lanes for the selected riff: drum lane + 8 recorded tracks, with a playhead overlay.
class LanesComponent : public juce::Component
{
public:
    static constexpr int headW = 420, rowH = 50;
    explicit LanesComponent (AppState&);
    void rebuild();
    void setPlayhead (double progress, bool recording);   // progress < 0 hides it
    void resized() override;
    int getNumLayers() const { return juce::jmax (0, rows.size() - 2); }   // rows = drums, bass, then one per layer
    int preferredHeight() const { return rowH * (st.project.numTracks() + 2) + 46; }
    const std::vector<std::pair<float, float>>& peaksFor (const juce::String& takeId);

private:
    struct Overlay : juce::Component
    {
        double progress = -1; bool rec = false;
        void paint (juce::Graphics&) override;
    };
    AppState& st;
    juce::OwnedArray<juce::Component> rows;
    juce::TextButton addLayerBtn { "+ ADD LAYER" };
    Overlay overlay;
    std::map<juce::String, std::vector<std::pair<float, float>>> peakCache;
};
