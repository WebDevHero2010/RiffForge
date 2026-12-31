// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// VST2 plugins, through the helper program RiffForge-vsthost.exe (see VstBridge.h). Windows only; without the
// helper next to RiffForge, nothing changes and RiffForge has no VST2 support.
namespace VstFormat
{
    // The plugin formats RiffForge hosts: JUCE's own, and VST2 when its helper program is there.
    void addFormats (juce::AudioPluginFormatManager&);

    bool isAvailable();

    // The folder with the helper program(s). Normally the one RiffForge runs from; the tests set their own.
    void setHelperFolder (const juce::File&);

    // What a DLL is, read from the file without loading it.
    struct DllInfo { bool isPlugin = false, is64Bit = false; };
    DllInfo inspectDll (const juce::File&);

    // Is this a 32-bit Legacy VST plugin (one that runs in RiffForge-vsthost32.exe)? Read from its file, and
    // remembered until the file changes, so menus can ask about every plugin each time they open.
    bool is32Bit (const juce::PluginDescription&);
}
