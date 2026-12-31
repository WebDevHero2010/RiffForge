// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// 2.4.5: "Send feedback..." (the ? key's menu and SETTINGS > APP & HELP). A bug report, idea or
// anything else goes to CloudForge, where the RiffForge team reads it on the staff dashboard.
// No account is needed. It carries RiffForge's version, the operating system and the audio
// settings (shown to the person before sending), and if they choose, the end of their diagnostic
// log and an email address for a reply. A connected CloudForge account is linked.
namespace Feedback
{
    enum class Kind { bug, idea, other };
    juce::String kindId (Kind);                    // "bug", "idea", "other" (what CloudForge expects)

    constexpr int maxMessage = 5000;
    constexpr int maxLogChars = 60000;             // the end of the log (CloudForge keeps 64 KB)

    // One line of the settings that get sent: a key for CloudForge and a label for the window
    struct Item { juce::String key, label; juce::var value; };
    using Items = std::vector<Item>;

    juce::String osName();                         // e.g. "Windows 11 (64-bit)"
    juce::String appVersion();                     // e.g. "2.4.5-beta.2"

    // The audio settings and a little about the computer. offsetMs: the extra latency offset in use;
    // calibrated: whether it came from CALIBRATE...
    Items collect (juce::AudioDeviceManager&, int offsetMs, bool calibrated);
    juce::String describe (const Items&);          // the lines shown in the window

    juce::String logTail (const juce::File&, int maxChars = maxLogChars);
    bool validEmail (const juce::String&);

    juce::String requestJson (Kind, const juce::String& message, const juce::String& email,
                              const juce::String& version, const juce::String& os, const Items&, const juce::String& log);

    // Sends it (call from a background thread). appKey: CloudForge key if connected, else empty.
    struct Result { bool ok = false; juce::String error; };
    Result send (const juce::String& json, const juce::String& appKey);
}
