// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

// Where RiffForge's save and export dialogs start (SETTINGS > FOLDERS).
//   Projects: save, open, share a riff, import riffs, and RiffWorks imports ("From RiffWorks" inside it).
//             Default: Documents/RiffForge.
//   Exports:  audio exports, stems and MIDI exports (drum patterns, bass). Default: the projects folder.
//   Crash recovery: where the copy of unsaved work goes (Recovery.h). Default: <app data>/RiffForge/Recovery.
//   Recordings (2.4.5): where every take is also written as a WAV while it's recorded (a scratch disk, e.g. an
//             external drive). Default: none (takes are kept in the song only, as before).
// A chosen folder that can't be found (a drive that's unplugged, say) falls back to the default
// without forgetting the choice, so it's used again once the folder is back.
namespace Folders
{
    inline const char* projectsKey = "projectsFolder";
    inline const char* exportsKey = "exportsFolder";
    inline const char* recoveryKey = "recoveryFolder";
    inline const char* recordingsKey = "recordingsFolder";

    inline juce::File defaultRecovery()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("RiffForge").getChildFile ("Recovery");
    }

    inline juce::File defaultProjects()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RiffForge");
    }

    // the folder chosen in SETTINGS, or none (empty setting, or not a full path)
    inline juce::File chosen (juce::PropertiesFile* settings, const char* key)
    {
        const auto path = settings != nullptr ? settings->getValue (key).trim() : juce::String();
        return path.isNotEmpty() && juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    }

    inline bool isMissing (juce::PropertiesFile* settings, const char* key)
    {
        const auto f = chosen (settings, key);
        return f != juce::File() && ! f.isDirectory();
    }

    inline juce::File projects (juce::PropertiesFile* settings)
    {
        const auto c = chosen (settings, projectsKey);
        if (c != juce::File() && c.isDirectory()) return c;
        auto d = defaultProjects();
        d.createDirectory();
        return d;
    }

    inline juce::File exports (juce::PropertiesFile* settings)
    {
        const auto c = chosen (settings, exportsKey);
        return c != juce::File() && c.isDirectory() ? c : projects (settings);
    }

    inline void choose (juce::PropertiesFile* settings, const char* key, const juce::File& folder)
    {
        if (settings == nullptr) return;
        settings->setValue (key, folder == juce::File() ? juce::String() : folder.getFullPathName());
        settings->saveIfNeeded();
    }

    // "~/Music/My Songs" style, for showing a path in a narrow space: keeps the start and the end
    inline juce::String shortPath (const juce::File& f, int maxChars)
    {
        auto p = f.getFullPathName();
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        if (home.isNotEmpty() && p.startsWith (home)) p = "~" + p.substring (home.length());
        if (p.length() <= maxChars || maxChars < 8) return p;
        const int keepEnd = (maxChars - 1) * 2 / 3, keepStart = maxChars - 1 - keepEnd;
        return p.substring (0, keepStart) + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) + p.substring (p.length() - keepEnd);
    }
}
