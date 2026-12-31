// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "CloudShare.h"

// 2.4.5: "Which song is it a remix of?", over the Share to CloudForge window: search CloudForge by song or artist (or
// paste a song's link), or pick from the artist's favorites. CloudForge only lists songs whose artist allows remixing.
class RemixPicker : public juce::Component, private juce::Timer
{
public:
    explicit RemixPicker (CloudShare::Account);
    ~RemixPicker() override;

    std::function<void (const CloudShare::RemixSource&)> onPick;
    std::function<void()> onClose;
    void search();
    void show (const CloudShare::RemixSearch&);   // (the search calls this; screenshots too)

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

private:
    struct Row;
    void timerCallback() override;   // a moment after the last key typed
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (540, getWidth() - 24), juce::jmin (500, getHeight() - 24)); }

    CloudShare::Account account;
    juce::Label heading, hint, note;
    juce::TextEditor query;
    juce::ToggleButton favorites { "Only my favorites" };
    juce::TextButton cancelBtn;
    juce::Viewport view;
    juce::Component list;
    std::vector<std::unique_ptr<Row>> rows;
    int latest = 0;   // the newest search: answers to older ones are dropped
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
