// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

namespace nam { class DSP; }

// =====================================================================================
// A Neural Amp Modeler capture (.nam, architecture A1 or A2), ready to play.
//
// Captures are trained at a fixed sample rate (almost always 48 kHz). When the audio
// device runs at another rate, the guitar is resampled to the capture's rate, played
// through it, and resampled back, so the tone is the same at 44.1 or 96 kHz.
//
// Loading parses and builds the network, which takes a moment: do it off the audio
// thread, then hand the finished capture over (see AmpRackProcessor).
// =====================================================================================
class NamCapture
{
public:
    ~NamCapture();

    // Reads a .nam file. Returns null (with a reason) if it isn't a capture this version can play.
    static std::shared_ptr<NamCapture> load (const juce::File& file, juce::String& error);

    // Allocates everything for this device rate and block size. Not on the audio thread.
    void prepare (double deviceRate, int maxBlock);

    // Audio thread: plays n mono samples through the capture, in place (n <= maxBlock).
    void process (float* io, int n) noexcept;

    // The delay resampling adds when the device runs at another rate than the capture (0 if it doesn't).
    static int resampleLatency (double deviceRate, double modelRate);

    double modelRate() const { return rate; }
    int latencySamples() const { return latency; }     // at the device rate
    float levelGain() const { return level; }           // brings the capture to a common loudness
    juce::String architecture() const { return arch; }  // "A1" or "A2"
    juce::File getFile() const { return file; }

private:
    NamCapture() = default;
    void runModel (float* io, int n) noexcept;

    std::unique_ptr<nam::DSP> dsp;
    juce::File file;
    juce::String arch = "A1";
    double rate = 48000.0, device = 48000.0;
    int maxDevBlock = 512, maxModelBlock = 512, latency = 0;
    float level = 1.0f;
    bool resample = false;

    // device rate -> model rate -> device rate
    juce::WindowedSincInterpolator down, up;
    std::vector<float> inFifo, midFifo, outFifo, scratch;
    int inCount = 0, outCount = 0;
};
