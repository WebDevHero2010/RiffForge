// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Widgets.h"
#include "TapTempo.h"

// Contents of the Tap Tempo window: instructions, a big tap pad, the measured tempo,
// and "Use new tempo" / "Keep current" buttons.
class TapTempoPanel : public juce::Component, private juce::Timer
{
public:
    explicit TapTempoPanel (int currentBpm);

    std::function<void (int newBpm)> onUse;
    std::function<void()> onKeep;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

    void tapForTesting (double ms) { registerTap (ms); }

private:
    void timerCallback() override;
    void registerTap (double ms);
    void updateButtons();
    int newBpm() const { return juce::jlimit (40, 300, (int) std::lround (taps.bpm())); }

    int current;
    TapTempo taps;
    float flash = 0;
    juce::Rectangle<int> pad;
    juce::TextButton resetBtn { "RESET" }, keepBtn { "KEEP CURRENT" }, useBtn { "USE NEW TEMPO" };
};
