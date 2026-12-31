// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "TimeStretch.h"
#include "signalsmith-stretch.h"
#include <algorithm>
#include <cmath>

std::vector<std::vector<float>> TimeStretch::stretch (const std::vector<const float*>& in, int inLen, int outLen, double sampleRate, bool loop)
{
    const int chans = (int) in.size();
    if (chans == 0 || inLen <= 0 || outLen <= 0 || sampleRate <= 0) return {};
    const double ratio = (double) outLen / inLen;
    // Padding on both sides (its own end and start when it loops, else silence), so the stretcher has run in
    // before the first sample and runs on past the last; the padding is cut off afterwards.
    const int pad = std::min (inLen, (int) std::lround (0.25 * sampleRate));
    const int padLen = inLen + 2 * pad;
    std::vector<std::vector<float>> src ((size_t) chans, std::vector<float> ((size_t) padLen, 0.0f));
    for (int c = 0; c < chans; ++c)
    {
        auto& d = src[(size_t) c];
        std::copy (in[(size_t) c], in[(size_t) c] + inLen, d.begin() + pad);
        if (loop)
        {
            std::copy (in[(size_t) c] + inLen - pad, in[(size_t) c] + inLen, d.begin());
            std::copy (in[(size_t) c], in[(size_t) c] + pad, d.begin() + pad + inLen);
        }
    }
    const int outPad = (int) std::lround (pad * ratio);
    const int outTotal = outLen + 2 * outPad;
    std::vector<std::vector<float>> dst ((size_t) chans, std::vector<float> ((size_t) outTotal, 0.0f));
    std::vector<float*> ip ((size_t) chans), op ((size_t) chans);
    for (int c = 0; c < chans; ++c) { ip[(size_t) c] = src[(size_t) c].data(); op[(size_t) c] = dst[(size_t) c].data(); }

    signalsmith::stretch::SignalsmithStretch<float> s;
    s.presetDefault (chans, (float) sampleRate);
    if (! s.exact (ip.data(), padLen, op.data(), outTotal)) return {};

    std::vector<std::vector<float>> out ((size_t) chans);
    for (int c = 0; c < chans; ++c)
        out[(size_t) c].assign (dst[(size_t) c].begin() + outPad, dst[(size_t) c].begin() + outPad + outLen);
    return out;
}
