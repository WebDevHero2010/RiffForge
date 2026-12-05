// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Turns a series of taps (timestamps in milliseconds) into a tempo.
// - Uses the most recent 12 intervals.
// - Ignores intervals more than 30% away from the median (a missed or doubled tap).
// - A pause longer than `resetAfterMs` starts a new measurement.
class TapTempo
{
public:
    static constexpr int kMinTaps = 4;

    void tap (double ms)
    {
        if (! times.empty() && ms - times.back() > resetAfterMs) times.clear();
        times.push_back (ms);
        if (times.size() > 13) times.erase (times.begin());
    }
    void reset() { times.clear(); }
    int count() const { return (int) times.size(); }
    bool ready() const { return count() >= kMinTaps && bpm() > 0; }
    bool expired (double nowMs) const { return ! times.empty() && nowMs - times.back() > resetAfterMs; }

    double bpm() const
    {
        if (times.size() < 2) return 0;
        std::vector<double> iv;
        for (size_t i = 1; i < times.size(); ++i) iv.push_back (times[i] - times[i - 1]);
        auto sorted = iv;
        std::sort (sorted.begin(), sorted.end());
        const double median = sorted[sorted.size() / 2];
        double sum = 0; int n = 0;
        for (double v : iv) if (std::abs (v - median) <= 0.3 * median) { sum += v; ++n; }
        if (n == 0 || sum <= 0) return 0;
        return 60000.0 / (sum / n);
    }

    // 0..1: how evenly spaced the kept taps are (1 = perfectly steady)
    double steadiness() const
    {
        if (times.size() < 3) return 0;
        std::vector<double> iv;
        for (size_t i = 1; i < times.size(); ++i) iv.push_back (times[i] - times[i - 1]);
        double mean = 0; for (double v : iv) mean += v; mean /= (double) iv.size();
        double var = 0; for (double v : iv) var += (v - mean) * (v - mean); var /= (double) iv.size();
        return std::max (0.0, 1.0 - std::sqrt (var) / mean * 4.0);
    }

    double resetAfterMs = 2000.0;

private:
    std::vector<double> times;
};
