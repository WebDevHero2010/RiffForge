// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// Writes rendered audio (stereo float) to every export format RiffForge supports.
namespace Export
{
    enum class Format { wav24 = 0, wav16, flac, ogg, mp3, opus, aac, wav32 };

    struct Info
    {
        Format format;
        const char* label;     // shown in the Export dialog
        const char* ext;       // file extension including the dot
        double sampleRate;     // rate the mix is rendered at for this format (0: the song's own, Project::nativeRate)
    };

    // Formats available on this platform, in menu order (AAC/M4A needs macOS or Windows).
    const std::vector<Info>& formats();
    const Info* find (Format);
    bool aacAvailable();

    bool write (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file, Format, juce::String& error);
    // 2.4.5: OGG Vorbis at a chosen bit rate (Share to CloudForge keeps files small)
    bool writeOgg (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file, int kbps, juce::String& error);

    // 2.4.5: a render runs on past the last bar (musicEnds) while echoes and reverb ring (RenderTail). Where the sound
    // really ends: after the last sample over tailSilenceDb (never before musicEnds), plus `room` seconds of quiet, at
    // most the whole buffer. Share to CloudForge and MIX DOWN cut there; stems are all cut where the mix is.
    // (Marcus found -60 dB and a quarter second too keen: the end of a riff's last ring was lost.)
    constexpr float tailSilenceDb = -80.0f;
    constexpr double tailRoomSeconds = 1.0, tailFadeSeconds = 0.25;   // (the fade: in case a tail still rings at the 2 s cap)
    int soundEnds (const juce::AudioBuffer<float>&, double sampleRate, juce::int64 musicEnds, double room = tailRoomSeconds);
    // MIX DOWN's "Ending" menu, in its order: stop exactly at the end of the last bar (the default: what's in the song,
    // and riffs loop cleanly; no fade), or let it ring out (up to 2 s past the last bar, cut at soundEnds, with a short
    // fade at the very end so there's never a click). Saved as "exportEnding" (the older "exportEndingIndex" had them
    // the other way round and isn't read, so everyone starts on exact length).
    enum class Ending { exactLength = 0, ringOut };
    const juce::StringArray& endingNames();
    int endingLength (const juce::AudioBuffer<float>&, double sampleRate, juce::int64 musicEnds, Ending);
    // cuts the buffer to `length` samples; with `fade`, the last tailFadeSeconds fade to nothing
    void cutTo (juce::AudioBuffer<float>&, int length, double sampleRate, bool fade);
}

// Platform AAC encoders (AacEncoder_mac.mm / AacEncoder_win.cpp)
bool writeAacPlatform (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file, juce::String& error);
