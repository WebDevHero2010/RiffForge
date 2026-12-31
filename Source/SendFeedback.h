// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "Feedback.h"

struct AppState;
class AudioEngine;

// 2.4.5: the Send feedback window. Bug, idea or other; what happened; an email address for a reply
// (optional); whether to add the end of the diagnostic log; and, so nothing is a surprise, the exact
// settings that go with it.
class SendFeedback : public juce::Component
{
public:
    SendFeedback (AppState&, AudioEngine&);
    ~SendFeedback() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;

private:
    void kindChanged();
    void send();
    void setStatus (const juce::String&, bool error = false);
    void setBusy (bool);

    AppState& st;
    Feedback::Items items;
    juce::String version, os;

    juce::Label heading, note, kindLbl, msgLbl, emailLbl, sentLbl, status;
    juce::ComboBox kind;
    juce::TextEditor message, email, sentWith;
    juce::ToggleButton includeLog { "Add the end of my diagnostic log" };
    juce::TextButton sendBtn { "SEND" }, closeBtn { "CANCEL" };
    bool busy = false, sent = false;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
