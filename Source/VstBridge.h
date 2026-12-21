// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cstddef>

// What RiffForge and RiffForge-vsthost.exe say to each other (Windows only).
//
// VST2 plugins never run inside RiffForge. Each one gets its own RiffForge-vsthost process:
//  - audio, MIDI, the song position and parameter values go through shared memory, one block at a time, with
//    two events ("request" and "reply") to wake the other side;
//  - everything else (loading, settings, the plugin's window) goes through a pipe, one command and one answer
//    at a time.
// The layout is the same for 32- and 64-bit programs.
namespace VstBridge
{
constexpr juce::uint32 version = 1;
constexpr int maxChannels = 64, maxBlock = 8192, maxParams = 4096, midiBytes = 65536;

enum Command : juce::uint32 { cmdLoad = 1, cmdPrepare, cmdRelease, cmdGetState, cmdSetState, cmdParamText, cmdOpenEditor, cmdCloseEditor, cmdQuit };

struct MessageHeader { juce::uint32 code, size; };          // code: the command, or 1 (done) / 0 (failed) in an answer
constexpr juce::uint32 maxMessage = 512u * 1024u * 1024u;

enum PositionFlags : juce::int32 { hasBpm = 1, hasPpq = 2, hasBar = 4, hasSeconds = 8, hasSamples = 16, hasTimeSig = 32, isPlaying = 64, isRecording = 128 };

struct Param
{
    std::atomic<float> value;
    std::atomic<juce::uint32> fromApp, fromHost;            // go up by one each time that side changes the value
};

struct Shared
{
    juce::uint32 version, size;
    std::atomic<juce::uint32> request, done;                // the block asked for, and the last one finished
    juce::int32 numSamples, numChannels, nonRealtime, positionFlags;
    juce::int32 timeSigNumerator, timeSigDenominator;
    double bpm, ppq, barPpq, seconds;
    juce::int64 samplePosition;
    juce::int32 midiInBytes, midiOutBytes;
    std::atomic<juce::uint32> resets, paramsFromApp, paramsFromHost;
    std::atomic<juce::int32> latency, editorWidth, editorHeight;   // the window's size in real pixels
    juce::int32 spare[2];
    Param params[maxParams];
    juce::uint8 midiIn[midiBytes], midiOut[midiBytes];
    float audio[maxChannels][maxBlock];
};
static_assert (std::atomic<float>::is_always_lock_free && std::atomic<juce::uint32>::is_always_lock_free && sizeof (Param) == 12);
static_assert (offsetof (Shared, bpm) == 40 && offsetof (Shared, samplePosition) == 72 && offsetof (Shared, params) == 120,
               "the 32- and 64-bit programs must agree on this");

// MIDI in shared memory: position, length, then the bytes, one event after another.
inline juce::int32 writeMidi (const juce::MidiBuffer& in, juce::uint8* dest, int from, int num)
{
    juce::int32 used = 0;
    for (const auto m : in)
    {
        if (m.samplePosition < from || m.samplePosition >= from + num) continue;
        const juce::int32 head[2] { m.samplePosition - from, m.numBytes };
        if (used + (int) sizeof (head) + m.numBytes > midiBytes) break;
        std::memcpy (dest + used, head, sizeof (head));
        std::memcpy (dest + used + sizeof (head), m.data, (size_t) m.numBytes);
        used += (int) sizeof (head) + m.numBytes;
    }
    return used;
}

inline void readMidi (const juce::uint8* src, juce::int32 used, juce::MidiBuffer& out, int offset, int num)
{
    used = juce::jlimit (0, midiBytes, used);
    for (juce::int32 at = 0; at + 8 <= used;)
    {
        juce::int32 head[2];
        std::memcpy (head, src + at, sizeof (head));
        at += (int) sizeof (head);
        if (head[1] <= 0 || head[1] > used - at) return;
        out.addEvent (src + at, head[1], offset + juce::jlimit (0, juce::jmax (0, num - 1), head[0]));
        at += head[1];
    }
}

// The scan's answer is between these, as a plugin may print things of its own.
constexpr const char* scanStart = "<<<RiffForge-vsthost:";
constexpr const char* scanEnd = ":RiffForge-vsthost>>>";
}
