// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// riffforge:// links: TONE3000 sends people back to RiffForge with one after they sign in.
//
// The system starts a new copy of RiffForge with the link. If RiffForge is already open, that
// copy drops the link into an inbox file and quits, and the open RiffForge picks it up (JUCE
// can't pass a second launch's command line along on Linux, so the inbox is used everywhere).
// On macOS links arrive in the running app directly.
namespace AppLinks
{
    constexpr const char* scheme = "riffforge";

    // Tells the system that riffforge:// links open this RiffForge (Windows registry for the
    // current user; a .desktop handler on Linux; the app's Info.plist on macOS). Quietly
    // does nothing if it can't.
    void registerScheme();

    // The first riffforge:// link on a command line, or {}.
    juce::String findLink (const juce::String& commandLine);

    void postToInbox (const juce::File& inbox, const juce::String& link);
    juce::StringArray takeFromInbox (const juce::File& inbox);
}
