// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// Plugin scanning in a separate process.
//
// Some plugins crash, hang or pop up dialogs while they're being examined (big samplers
// like Kontakt are slow; a few are just buggy). Scanning them inside RiffForge took the
// whole app down. Instead, RiffForge starts a second copy of itself as a "scanner" and
// asks it about one plugin at a time. If the scanner crashes, only that plugin is marked
// as failed, a fresh scanner is started, and the scan carries on.
// =====================================================================================
namespace PluginScan
{
    // The command-line flag that turns a RiffForge process into a scanner.
    inline const char* processId = "riffforge-plugin-scanner";

    // Call from JUCEApplication::initialise. Returns true if this process is a scanner (it
    // then runs until the main app disconnects; don't open any windows).
    bool startWorkerIfAsked (const juce::String& commandLine);
    bool isWorker();

    // The scanner used by the plugin list: asks a scanner process about each plugin.
    // 'executable' is the app to launch as the scanner (normally this app).
    std::unique_ptr<juce::KnownPluginList::CustomScanner> makeOutOfProcessScanner (const juce::File& executable);

    // The plugins as menus show them: when a maker has two with the same name, each gets what tells it
    // apart in brackets: its format ("Legacy VST" for VST2), and for copies of one plugin in different
    // places, the folder it's in ("Guitar Rig 5 (C:\Program Files\VstPlugins)"). Only the names change,
    // in the same order, so getIndexChosenByMenu still takes the original list.
    // A 32-bit Legacy VST plugin says so ("Guitar Rig 5 (32-bit)"), which also tells it from its 64-bit copy.
    // is32Bit: VstFormat::is32Bit unless the tests give their own.
    using Is32Bit = std::function<bool (const juce::PluginDescription&)>;
    juce::Array<juce::PluginDescription> withMenuNames (const juce::Array<juce::PluginDescription>&, Is32Bit is32Bit = {});

    // The plugins a menu offers: 64-bit plugins are preferred. The 32-bit copy of a plugin that's also there in
    // 64 bits (the same name, maker, format and id) is left out, so nobody picks it by mistake: it would run
    // in the 32-bit helper program for no reason. A plugin that only exists in 32 bits stays. Use this list
    // for the menu and for getIndexChosenByMenu alike.
    juce::Array<juce::PluginDescription> forMenus (const juce::Array<juce::PluginDescription>&, Is32Bit is32Bit = {});

    // 2.4.5: the plugin a song asks for, as this computer's own plugin list has it (the same plugin can be in another
    // folder on another computer). False if it isn't in the list: songs only load plugins that were scanned here.
    bool findInList (const juce::KnownPluginList& list, juce::PluginDescription& wanted);

    // Test hook: a format name that makes the scanner process crash, to check recovery.
    inline const char* crashForTesting = "__riffforge_crash__";
}
