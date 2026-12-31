// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "PeakLimiter.h"
#include <cmath>
#include <limits>
#include <vector>

// 2.4.5: loudness in LUFS (ITU-R BS.1770-4 / EBU R128 integrated loudness), and loudness normalising for
// exports. Streaming sites play every song at about the same loudness (Spotify and YouTube about -14 LUFS),
// so a song exported to that level sounds as its writer heard it there.
//
// How it's measured: each channel through the K-weighting filter (a high shelf for how the head hears, then
// a high-pass), the mean square of 400 ms blocks every 100 ms, then the blocks gated: those under -70 LUFS
// (silence) are left out, then those 10 LU under the average of the rest (quiet passages).
namespace Loudness
{
    constexpr double silence = -std::numeric_limits<double>::infinity();

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // The K-weighting filter at any sample rate (the standard's 48 kHz coefficients, derived for the rate)
    inline void kWeighting (double sr, Biquad& shelf, Biquad& highPass)
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            highPass.b0 = 1.0; highPass.b1 = -2.0; highPass.b2 = 1.0;
            highPass.a1 = 2.0 * (K * K - 1.0) / a0;
            highPass.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    // Integrated loudness of the whole buffer, in LUFS (silence: -infinity)
    inline double integrated (const juce::AudioBuffer<float>& b, double sr)
    {
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        const int step = (int) std::lround (sr * 0.1);   // blocks of 400 ms, 75% overlapped: a 100 ms step
        if (n < step * 4 || chans == 0 || sr <= 0) return silence;
        // the mean square of each 100 ms piece (summed over the channels); a block is four pieces
        std::vector<double> piece ((size_t) (n / step), 0.0);
        for (int c = 0; c < chans; ++c)
        {
            Biquad shelf, hp;
            kWeighting (sr, shelf, hp);
            const float* x = b.getReadPointer (c);
            for (size_t p = 0; p < piece.size(); ++p)
            {
                double sum = 0;
                for (int i = (int) p * step, end = i + step; i < end; ++i)
                {
                    const double y = hp.process (shelf.process (x[i]));
                    sum += y * y;
                }
                piece[p] += sum / step;
            }
        }
        std::vector<double> blocks;
        for (size_t p = 0; p + 4 <= piece.size(); ++p)
            blocks.push_back ((piece[p] + piece[p + 1] + piece[p + 2] + piece[p + 3]) / 4.0);
        auto lufs = [] (double ms) { return ms > 0 ? -0.691 + 10.0 * std::log10 (ms) : silence; };
        auto gatedMean = [&] (double gate)
        {
            double sum = 0; int count = 0;
            for (double z : blocks) if (lufs (z) > gate) { sum += z; ++count; }
            return count > 0 ? sum / count : 0.0;
        };
        const double absGated = gatedMean (-70.0);
        if (absGated <= 0) return silence;
        const double rel = gatedMean (lufs (absGated) - 10.0);
        return rel > 0 ? lufs (rel) : lufs (absGated);
    }

    // The export loudness choices. 0 = as mixed.
    struct Target { double lufs; const char* label; };
    inline const std::vector<Target>& targets()
    {
        static const std::vector<Target> t {
            { 0.0,   "As mixed (no change)" },
            { -14.0, "-14 LUFS: streaming (Spotify, YouTube, CloudForge)" },
            { -16.0, "-16 LUFS: Apple Music, podcasts" },
            { -11.0, "-11 LUFS: loud (rock, metal)" },
            { -23.0, "-23 LUFS: broadcast (EBU R128)" },
        };
        return t;
    }

    struct Result
    {
        double before = silence, after = silence;   // LUFS
        float gainDb = 0;                          // what it was turned up (+) or down (-)
        bool limited = false;                      // turning it up pushed peaks over -1 dB: the limiter caught them
    };

    // Turns the buffer up or down to `target` LUFS. Turning up can push peaks over -1 dB; the export limiter
    // (PeakLimiter, -1 dB, peaks only) catches those, which can leave it a little under the target.
    inline Result normalise (juce::AudioBuffer<float>& b, double sr, double target)
    {
        Result r;
        r.before = r.after = integrated (b, sr);
        if (! std::isfinite (r.before)) return r;   // silence: nothing to normalise
        r.gainDb = (float) (target - r.before);
        b.applyGain (juce::Decibels::decibelsToGain (r.gainDb));
        if (b.getMagnitude (0, b.getNumSamples()) > juce::Decibels::decibelsToGain (-1.0f))
        {
            PeakLimiter::processOffline (b, sr);
            r.limited = true;
        }
        r.after = integrated (b, sr);
        return r;
    }

    inline juce::String text (double lufs) { return std::isfinite (lufs) ? juce::String (lufs, 1) + " LUFS" : juce::String ("silent"); }
}
