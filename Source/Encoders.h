// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// Writes rendered audio (stereo float) to every export format RiffForge supports.
namespace Export
{
    enum class Format { wav24 = 0, wav16, flac, ogg, mp3, opus, aac };

    struct Info
    {
        Format format;
        const char* label;     // shown in the Export dialog
        const char* ext;       // file extension including the dot
        double sampleRate;     // rate the mix is rendered at for this format
    };

    // Formats available on this platform, in menu order (AAC/M4A needs macOS or Windows).
    const std::vector<Info>& formats();
    const Info* find (Format);
    bool aacAvailable();

    bool write (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file, Format, juce::String& error);
}

// Platform AAC encoders (AacEncoder_mac.mm / AacEncoder_win.cpp)
bool writeAacPlatform (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file, juce::String& error);
