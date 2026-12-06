// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "KitLibrary.h"

// The "Drum Kits" window (VIRTUAL DRUMMER > MORE KITS...): the built-in kits, plus the
// optional kits, which can be downloaded, used, and deleted again.
class KitManagerPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit KitManagerPanel (AppState&);
    ~KitManagerPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;

    struct Row;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();
    void use (const juce::String& id);
    void askToDelete (const juce::String& id);

    AppState& st;
    juce::OwnedArray<Row> builtIn, extra;
    juce::TextButton openFolder { "OPEN FOLDER" }, close { "CLOSE" };
    juce::Rectangle<int> builtInHeader, extraHeader, footer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KitManagerPanel)
};
