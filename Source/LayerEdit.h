// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "Project.h"

// 2.4.5: editing a layer like a DAW. Select part of a layer's take, then cut, copy, paste, silence, make it
// louder or softer, or fade it. Every edit makes a new take (the old one stays, so undo brings it back), with
// short ramps at its edges so nothing clicks, and equal-power crossfades where pasted audio meets the take.
// Positions are samples of the take. Each edit is done to the take's dry guitar too, so re-amping matches.
namespace LayerEdit
{
    // The ramp at the edges of a silence or gain change (5 ms).
    int edgeSamples (double sampleRate);
    // Crossfade lengths offered for pastes, in ms; and the one used, from the user's setting.
    const std::vector<int>& crossfadeChoices();

    // The audio of [from, to) (a clip for the edit clipboard). Empty audio if the range is empty.
    Take copy (const Take&, juce::int64 from, juce::int64 to);
    // [from, to) silent, fading out into it and in from it.
    Take silence (const Take&, juce::int64 from, juce::int64 to);
    // [from, to) changed by `db` (ramped at its edges). Peaks over full scale are left for the limiter.
    Take gain (const Take&, juce::int64 from, juce::int64 to, float db);
    // A fade over [from, to): in (from silence) or out (to silence), equal power.
    Take fade (const Take&, juce::int64 from, juce::int64 to, bool in);
    // `clip` laid over the take from `at` on (replacing what was there), crossfading over `xfadeSamples` at
    // each end. The take grows if the clip runs past its end, up to `maxLength` samples; the clip is cut off
    // there. `into` may have no audio (an empty layer): then it's silence `maxLength` long underneath.
    // False if the sample rates differ.
    bool paste (const Take& into, const Take& clip, juce::int64 at, int xfadeSamples, juce::int64 maxLength, Take& out, juce::String& error);
}
