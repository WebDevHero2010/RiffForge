// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "DrumRoom.h"

const std::vector<DrumRoom::Def>& DrumRoom::rooms()
{
    //            id          name               about
    //            rt low/mid/high    pre   early taps flutter  bright   width  early tail
    static const std::vector<Def> r {
        { "dry",      "Dry",            "No room: just the kit",
          0, 0, 0,             0,    0,    0,   0,     20000,   0,     0,    0 },
        { "booth",    "Drum Booth",     "A small, deadened booth: tight and close",
          0.16f, 0.13f, 0.08f, 1.0f,  8,   6,   0,     9000,    0.5f,  1.0f, 0.35f },
        { "bedroom",  "Bedroom",        "Carpet, a bed and curtains: small and soft",
          0.35f, 0.28f, 0.16f, 2.0f,  14,  10,  0,     7000,    0.6f,  0.9f, 0.5f },
        { "studio",   "Studio Live Room", "A treated live room: open, even and controlled",
          0.75f, 0.62f, 0.45f, 6.0f,  32,  16,  0,     11000,   0.85f, 0.8f, 0.7f },
        { "garage",   "Garage",         "Concrete and a metal door: bright, ringing and loud",
          1.1f, 1.15f, 0.95f, 3.0f,   26,  14,  11.0f, 14000,   0.75f, 1.0f, 0.85f },
        { "basement", "Basement",       "Low ceiling, concrete floor: boomy and close",
          1.3f, 0.75f, 0.35f, 2.5f,   20,  12,  7.5f,  6500,    0.6f,  1.0f, 0.75f },
        { "club",     "Club",           "A bar stage: warm, medium and a bit loose",
          1.35f, 1.05f, 0.6f, 12.0f,  45,  18,  0,     8500,    0.9f,  0.8f, 0.8f },
        { "hall",     "Concert Hall",   "A big hall: smooth, long and wide",
          2.5f, 2.1f, 1.4f, 24.0f,    80,  24,  0,     7500,    1.0f,  0.7f, 0.95f },
        { "arena",    "Arena",          "A stadium: huge, distant and echoing",
          3.3f, 2.7f, 1.6f, 45.0f,    140, 20,  0,     6000,    1.0f,  0.6f, 1.0f },
    };
    return r;
}

const DrumRoom::Def* DrumRoom::find (const juce::String& id)
{
    for (auto& d : rooms()) if (id == d.id) return &d;
    return nullptr;
}

juce::AudioBuffer<float> DrumRoom::impulse (const Def& d, double rate)
{
    const float rtMax = juce::jmax (d.rtLow, d.rtMid, d.rtHigh);
    const int len = juce::jmax (64, (int) (rate * juce::jmin (4.0, rtMax * 1.25 + (d.preDelayMs + d.earlyMs) / 1000.0)));
    juce::AudioBuffer<float> ir (2, len);
    ir.clear();
    if (rtMax <= 0) { ir.setSample (0, 0, 1.0f); ir.setSample (1, 0, 1.0f); return ir; }

    const int seed = juce::String (d.id).hashCode();
    const double pre = d.preDelayMs / 1000.0 * rate, early = d.earlyMs / 1000.0 * rate;
    using Coefs = juce::dsp::IIR::Coefficients<float>;
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random rnd (seed * 2 + ch);
        auto* x = ir.getWritePointer (ch);
        // early reflections: off the walls, floor and ceiling, getting denser and quieter
        for (int k = 0; k < d.earlyTaps; ++k)
        {
            const double pos = pre + early * std::pow ((k + 1.0) / d.earlyTaps, 0.75) * (0.75 + 0.5 * rnd.nextDouble());
            const int i = (int) pos;
            if (i + 2 >= len) continue;
            const float a = d.earlyLevel * (1.0f - 0.65f * (float) k / (float) d.earlyTaps) * (0.5f + 0.5f * rnd.nextFloat()) * (rnd.nextBool() ? 1.0f : -1.0f);
            x[i] += a * 0.6f; x[i + 1] += a; x[i + 2] += a * 0.4f;   // a little smeared, as real walls do
        }
        // parallel hard walls: a fast, ringing flutter echo
        if (d.flutterMs > 0)
        {
            const double period = d.flutterMs / 1000.0 * rate * (ch == 0 ? 1.0 : 1.07);
            float a = d.earlyLevel * 0.55f;
            for (double pos = pre + period * 0.5; pos < len - 2 && a > 0.01f; pos += period, a *= 0.82f)
            {
                const int i = (int) pos;
                x[i] += a * 0.5f; x[i + 1] += a;
            }
        }
        // the diffuse tail, in three bands that die away at their own rates
        struct Band { float rt; juce::dsp::IIR::Filter<float> f; };
        Band bands[3];
        bands[0].rt = d.rtLow;  *bands[0].f.coefficients = *Coefs::makeLowPass (rate, 300.0f);
        bands[1].rt = d.rtMid;  *bands[1].f.coefficients = *Coefs::makeBandPass (rate, 1200.0f, 0.5f);
        bands[2].rt = d.rtHigh; *bands[2].f.coefficients = *Coefs::makeHighPass (rate, 3500.0f);
        const double start = pre + early * 0.25, fadeIn = juce::jmax (1.0, early);
        for (auto& b : bands)
        {
            if (b.rt <= 0) continue;
            const double k = -6.907755 / (b.rt * rate);   // e^(k t): -60 dB at RT60
            for (int i = (int) start; i < len; ++i)
            {
                const double t = i - start;
                const float env = (float) (std::exp (k * t) * (t < fadeIn ? 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t / fadeIn) : 1.0));
                x[i] += b.f.processSample (rnd.nextFloat() * 2.0f - 1.0f) * env * d.tailLevel;
            }
        }
        // air and soft surfaces take the top end
        juce::dsp::IIR::Filter<float> air;
        *air.coefficients = *Coefs::makeLowPass (rate, juce::jmin (d.brightness, (float) (rate * 0.45)));
        for (int i = 0; i < len; ++i) x[i] = air.processSample (x[i]);
    }
    // width: from mono (0) to fully decorrelated (1)
    {
        auto* l = ir.getWritePointer (0); auto* r = ir.getWritePointer (1);
        const float w = juce::jlimit (0.0f, 1.0f, d.width), same = (1.0f - w) * 0.5f;
        for (int i = 0; i < len; ++i)
        {
            const float a = l[i], b = r[i];
            l[i] = a * (1.0f - same) + b * same;
            r[i] = b * (1.0f - same) + a * same;
        }
    }
    // the same energy for every room, so ROOM means the same amount everywhere
    for (int ch = 0; ch < 2; ++ch)
    {
        double e = 0;
        for (int i = 0; i < len; ++i) e += (double) ir.getSample (ch, i) * ir.getSample (ch, i);
        if (e > 0) ir.applyGain (ch, 0, len, (float) (1.0 / std::sqrt (e)));
    }
    return ir;
}

void DrumRoom::prepare (double rate, int block)
{
    sr = rate; maxBlock = juce::jlimit (16, convBlock, block);
    conv.prepare ({ sr, (juce::uint32) maxBlock, 2 });
    wet.setSize (2, maxBlock, false, false, true);
    prepared = true;
    if (active.load())
    {
        // load the room again for the new rate (not the audio thread: prepare comes before playback)
        const auto id = current;
        current = "dry"; active.store (false);
        setRoom (id);
    }
}

void DrumRoom::setRoom (const juce::String& id)
{
    const auto* d = find (id);
    if (d == nullptr) d = &rooms().front();
    if (current == d->id && (active.load() || current == "dry")) return;
    current = d->id;
    if (current == "dry") { active.store (false); return; }
    // made at 48 kHz; the convolution resamples it to the device's rate
    auto ir = impulse (*d, 48000.0);
    conv.loadImpulseResponse (std::move (ir), 48000.0, juce::dsp::Convolution::Stereo::yes,
                              juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    active.store (true);
}

bool DrumRoom::waitUntilLoaded (int timeoutMs)
{
    if (! active.load() || ! prepared) return true;
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    juce::AudioBuffer<float> silence (2, 64);
    while (conv.getCurrentIRSize() <= 1 && juce::Time::getMillisecondCounter() < end)
    {
        silence.clear();
        juce::dsp::AudioBlock<float> b (silence);
        conv.process (juce::dsp::ProcessContextReplacing<float> (b));   // lets the new room in
        juce::Thread::sleep (2);
    }
    conv.reset();
    return conv.getCurrentIRSize() > 1;
}

void DrumRoom::process (float* L, float* R, int n, float level) noexcept
{
    if (! active.load() || ! prepared || level <= 0.0f) return;
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (maxBlock, n - done);
        wet.copyFrom (0, 0, L + done, m);
        wet.copyFrom (1, 0, R + done, m);
        juce::dsp::AudioBlock<float> b (wet);
        auto sub = b.getSubBlock (0, (size_t) m);
        conv.process (juce::dsp::ProcessContextReplacing<float> (sub));
        juce::FloatVectorOperations::addWithMultiply (L + done, wet.getReadPointer (0), level, m);
        juce::FloatVectorOperations::addWithMultiply (R + done, wet.getReadPointer (1), level, m);
        done += m;
    }
}

void DrumRoom::reset() { conv.reset(); }
