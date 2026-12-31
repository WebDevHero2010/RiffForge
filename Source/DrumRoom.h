// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// The room the Virtual Drummer plays in: a booth, a bedroom, a garage, a studio live room,
// a club, a concert hall... Drums sound as much like the room as like the kit, so the
// drummer's output goes through the room's impulse response (convolution), mixed in at the
// ROOM level. The kit's own sound stays as it is; the room is added on top.
//
// The rooms' impulse responses are made by RiffForge (early reflections from the walls, then
// a diffuse tail that dies away faster in the highs than the lows, with each room's own size,
// liveliness and character: a garage's flutter, a basement's boom), so they're part of
// RiffForge and need no downloads.
// =====================================================================================
class DrumRoom
{
public:
    struct Def
    {
        const char* id;
        const char* name;
        const char* about;
        float rtLow, rtMid, rtHigh;   // reverb time (RT60, seconds) in the lows, mids, highs
        float preDelayMs;             // before the first reflection
        float earlyMs;                // how long the early reflections last
        int earlyTaps;
        float flutterMs;              // parallel hard walls: a fast repeating echo (0: none)
        float brightness;             // air/wall damping: the top end's cutoff, in Hz
        float width;                  // 0 mono .. 1 wide
        float earlyLevel, tailLevel;
    };
    static const std::vector<Def>& rooms();          // in menu order; the first is "dry" (no room)
    static const Def* find (const juce::String& id);

    // The room's impulse response (stereo), with an energy of 1 per channel.
    static juce::AudioBuffer<float> impulse (const Def&, double sampleRate = 48000.0);

    // ---- playing it
    void prepare (double sampleRate, int maxBlock);
    // Message thread: switch rooms (the impulse loads in the background; playback goes on).
    void setRoom (const juce::String& id);
    juce::String getRoom() const { return current; }
    // For offline renders: waits until the room has loaded. False if it didn't in time.
    bool waitUntilLoaded (int timeoutMs);
    // Audio thread: adds the room to the drums in L/R (in place), at level 0..1.
    void process (float* L, float* R, int n, float level) noexcept;
    void reset();

private:
    // zero latency; a short head with longer partitions behind it keeps long rooms cheap
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 1024 } };
    // The convolution runs in pieces of at most this. Its first partition is as big as its largest block,
    // and it transforms that whole partition on every call: prepared for the engine's 16384-sample bus,
    // each 256-sample callback cost two 32768-point FFTs (about nine-tenths of the audio thread's time).
    static constexpr int convBlock = 512;
    juce::AudioBuffer<float> wet;
    juce::String current = "dry";
    std::atomic<bool> active { false };
    double sr = 48000.0;
    int maxBlock = 4096;
    bool prepared = false;
};
