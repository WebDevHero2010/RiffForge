// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "AiDrummer.h"

// The AI DRUMMER pop-up in the Virtual Drummer tab: the one-time download, then which layers
// to listen to, how adventurous to be, and WRITE DRUMS / TRY ANOTHER.
class AiDrummerBox : public juce::Component
{
public:
    explicit AiDrummerBox (AppState&);
    ~AiDrummerBox() override;
    std::function<void()> onWritten;   // the riff's drums changed
    void resized() override;
    void paint (juce::Graphics&) override;

    // Writes drums for the current riff (background thread; the result lands on the message thread).
    void write();

private:
    void update();
    void fillLayers();
    AppState& st;
    juce::Label title, info, status, listenLabel, variationLabel, steady, wild;
    juce::TextButton downloadBtn, writeBtn { "WRITE DRUMS" };
    juce::ComboBox listen;
    juce::Slider variation;
    juce::HyperlinkButton credit;
    bool busy = false, wroteOnce = false;
    juce::int64 seed;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
