// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "CloudShare.h"

struct AppState;
class AudioEngine;

// 2.4.5 (hidden until a later release: CloudShare::enabled()): the Share to CloudForge window.
// Connect (once, through the website), then title, genre, a few words, whether to include the project,
// and SHARE: RiffForge renders the whole song, turns it to -14 LUFS, writes an OGG and its waveform,
// uploads them and opens the song's page.
class ShareCloudForge : public juce::Component, private juce::Timer
{
public:
    ShareCloudForge (AppState&, AudioEngine&);
    ~ShareCloudForge() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;

private:
    void timerCallback() override;
    void refreshAccount();
    void connect();
    void disconnect();
    void share();    // checks, then the box saying what's uploaded (agreed to every time), then upload()
    void upload();
    void setBusy (bool, const juce::String& status = {});
    void setStatus (const juce::String&, bool error = false);

    AppState& st;
    AudioEngine& engine;
    CloudShare::Account account;

    juce::Label heading, accountLabel, codeLabel, note, status;
    juce::TextButton connectBtn, disconnectBtn, openPageBtn, shareBtn, closeBtn;
    juce::Label titleLbl, genreLbl, descLbl;
    juce::TextEditor title, desc;
    juce::ComboBox genre;   // 2.4.5: CloudForge's genres only (CloudShare::genres)
    juce::ToggleButton includeProject { "Include the RiffForge project, so others can download it and remix (25 MB at most)" };
    double progress = 0;
    juce::ProgressBar bar { progress };

    // a sign-in under way: polled from the message thread every few seconds, each ask on a worker
    std::optional<CloudShare::Link> link;
    juce::int64 linkStartedMs = 0, lastPollMs = 0;
    bool polling = false;

    // tells workers that finish after the window has gone to keep quiet
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>> (false);
    bool busy = false;
};
