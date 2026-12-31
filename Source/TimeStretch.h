// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <vector>

// 2.4.5: time-stretching without changing pitch (Signalsmith Stretch, MIT, see ThirdParty/signalsmith-stretch).
// Built on its own, without JUCE, so the library's headers stay out of the rest of the app.
namespace TimeStretch
{
    // `in`: one pointer per channel, inLen samples each. Returns the channels at outLen samples (empty if it couldn't).
    // loop: the sound repeats (a riff's take), so its end runs into its start and the stretch has no seam there.
    std::vector<std::vector<float>> stretch (const std::vector<const float*>& in, int inLen, int outLen, double sampleRate, bool loop);
}
