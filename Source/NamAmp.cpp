// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "NamAmp.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"

NamCapture::~NamCapture() = default;

std::shared_ptr<NamCapture> NamCapture::load (const juce::File& f, juce::String& error)
{
    if (! f.existsAsFile()) { error = "The capture file is missing: " + f.getFileName(); return nullptr; }
    std::shared_ptr<NamCapture> c (new NamCapture());
    c->file = f;
    try
    {
        nam::dspData data;
        nam::DspLoadOptions opts;
        opts.prewarm = false;                 // done in prepare(), once the rate is known
        c->dsp = nam::get_dsp (std::filesystem::path (f.getFullPathName().toStdString()), data, opts);
        if (c->dsp == nullptr) { error = "Not a capture RiffForge can play: " + f.getFileName(); return nullptr; }
        c->rate = data.expected_sample_rate > 0 ? data.expected_sample_rate : 48000.0;
        // A2 captures are slimmable networks (one file that can run full-size or lite)
        c->arch = juce::String (data.architecture).containsIgnoreCase ("Slimmable") ? "A2" : "A1";
        // Captures report how loud they are for a typical guitar: bring them all to about -18 dB.
        if (c->dsp->HasLoudness()) c->level = juce::Decibels::decibelsToGain ((float) (-18.0 - c->dsp->GetLoudness()));
        else c->level = 1.0f;
        c->level = juce::jlimit (0.05f, 8.0f, c->level);
    }
    catch (const std::exception& e)
    {
        error = "Couldn't read " + f.getFileName() + ": " + juce::String (e.what());
        return nullptr;
    }
    return c;
}

void NamCapture::prepare (double deviceRate, int maxBlock)
{
    device = deviceRate > 0 ? deviceRate : 48000.0;
    maxDevBlock = juce::jmax (16, maxBlock);
    // Models that adapt to any rate (and ones trained at this rate) need no resampling.
    resample = std::abs (device - rate) > 1.0 && ! dsp->SupportsArbitrarySampleRate();
    const double ratio = resample ? rate / device : 1.0;
    maxModelBlock = (int) std::ceil (maxDevBlock * ratio) + 64;
    dsp->Reset (resample ? rate : device, maxModelBlock);
    scratch.assign ((size_t) maxModelBlock * 2, 0.0f);
    latency = 0;
    if (resample)
    {
        down.reset(); up.reset();
        inFifo.assign ((size_t) maxDevBlock * 4 + 64, 0.0f);
        midFifo.assign ((size_t) maxModelBlock * 2, 0.0f);
        // Start the output side with a little silence, so it never runs dry between blocks.
        const int pad = 48;
        outFifo.assign ((size_t) maxModelBlock * 4 + 256, 0.0f);
        inCount = 0;
        outCount = pad;
        latency = resampleLatency (device, rate);
    }
}

int NamCapture::resampleLatency (double deviceRate, double modelRate)
{
    if (std::abs (deviceRate - modelRate) <= 1.0 || modelRate <= 0) return 0;
    const double pad = 48.0;   // the output side's head start (see prepare)
    return (int) std::lround ((pad + juce::WindowedSincInterpolator::getBaseLatency()) * deviceRate / modelRate
                              + juce::WindowedSincInterpolator::getBaseLatency());
}

void NamCapture::runModel (float* io, int n) noexcept
{
    for (int done = 0; done < n;)
    {
        const int k = juce::jmin (n - done, maxModelBlock);
        float* in[] = { io + done };
        float* out[] = { scratch.data() };
        dsp->process (in, out, k);
        juce::FloatVectorOperations::copy (io + done, scratch.data(), k);
        done += k;
    }
}

void NamCapture::process (float* io, int n) noexcept
{
    if (! resample) { runModel (io, n); juce::FloatVectorOperations::multiply (io, level, n); return; }

    // 1. device rate -> capture rate
    std::memcpy (inFifo.data() + inCount, io, sizeof (float) * (size_t) n);
    inCount += n;
    const double inPerOut = device / rate;
    int produce = (int) std::floor ((inCount - 2) / inPerOut);
    produce = juce::jlimit (0, (int) midFifo.size(), produce);
    const int used = down.process (inPerOut, inFifo.data(), midFifo.data(), produce, inCount, 0);
    inCount -= used;
    if (inCount > 0) std::memmove (inFifo.data(), inFifo.data() + used, sizeof (float) * (size_t) inCount);

    // 2. the capture
    runModel (midFifo.data(), produce);
    const int room = (int) outFifo.size() - outCount;
    const int add = juce::jmin (produce, room);
    std::memcpy (outFifo.data() + outCount, midFifo.data(), sizeof (float) * (size_t) add);
    outCount += add;

    // 3. capture rate -> device rate, exactly n samples
    const double outPerIn = rate / device;
    const int took = up.process (outPerIn, outFifo.data(), io, n, outCount, 0);
    const int consumed = juce::jmin (took, outCount);
    outCount -= consumed;
    if (outCount > 0) std::memmove (outFifo.data(), outFifo.data() + consumed, sizeof (float) * (size_t) outCount);
    juce::FloatVectorOperations::multiply (io, level, n);
}
