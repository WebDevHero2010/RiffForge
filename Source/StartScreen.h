// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Widgets.h"

// The window shown when RiffForge starts: New Project, Open Project..., and recent projects.
class StartScreen : public juce::Component
{
public:
    StartScreen (const juce::StringArray& recentPaths, juce::Image icon);

    std::function<void()> onNew, onBrowse;
    std::function<void (const juce::File&)> onOpenRecent;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> rowBounds (int i) const;
    int rowAt (juce::Point<int>) const;

    juce::Image icon;
    juce::Array<juce::File> recent;
    juce::TextButton newBtn { "NEW PROJECT" }, openBtn { "OPEN PROJECT..." };
    juce::Rectangle<int> listArea;
    int hover = -1;
};
