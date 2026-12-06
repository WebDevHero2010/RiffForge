// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Updater.h"
#include "Widgets.h"

// The "Software Update" window: checks GitHub, shows what's new, downloads and verifies
// the new version, then hands the installer script to the main window, which quits
// RiffForge (asking to save first) so the script can swap the new version in.
class UpdatePanel : public juce::Component, private juce::Timer
{
public:
    // Starts by checking GitHub.
    UpdatePanel (juce::PropertiesFile& settings, juce::String currentVersion);
    // Starts with a release already found (launch-time check).
    UpdatePanel (juce::PropertiesFile& settings, juce::String currentVersion, Update::Release found);
    ~UpdatePanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (const juce::File& script, const juce::String& version)> onReadyToInstall;
    std::function<void()> onClose;
    std::function<void()> onAutoCheckChanged;

    void startCheck();   // ask GitHub (manual "Check now")
    void installForTesting() { if (state == State::available && plan.canInstall) startDownload(); }
    // Screenshot/test aid: show the downloading screen without downloading.
    void showProgressForTesting (double p, const juce::String& text) { setState (State::downloading); progress = p; progressText = text; repaint(); }

    enum class State { checking, upToDate, available, downloading, installing, error };
    State getState() const { return state; }

private:
    void timerCallback() override;
    void showRelease (Update::Release);
    void startDownload();
    void setState (State, const juce::String& message = {});
    void layoutButtons();

    juce::PropertiesFile& props;
    juce::String current;
    Update::Release release;
    Update::Kind kind = Update::currentKind();
    Update::Plan plan;
    State state = State::checking;
    juce::String heading, message;

    juce::TextEditor notes;
    juce::TextButton primary, secondary, tertiary;
    juce::ToggleButton autoCheck { "Check for updates when RiffForge starts" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    juce::String progressText;
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>> (false);
    int spin = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdatePanel)
};
