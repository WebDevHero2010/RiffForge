// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Project.h"
#include <functional>

// 2.4.5: when a riff's tempo changes, its recorded takes follow it: they're time-stretched to the new tempo without
// changing pitch (TimeStretch.h). Every stretch starts from the take as it was recorded (Project::stretches), so
// going 120 > 132 > 110 > 120 ends with the recording itself, not a copy of a copy. Back at the tempo it was recorded
// at, a layer plays its original again. The dry guitar (for re-amping) is stretched with it, so they stay together.
//
// In three steps, so the slow one can run on a background thread:
//   plan()   message thread: what to stretch (a copy of what it needs from the song)
//   render() any thread: the stretching
//   apply()  message thread: puts the stretched takes in the riff, if its takes and tempo haven't changed meanwhile
namespace TakeStretch
{
    struct Item
    {
        int layer = 0;
        juce::String takeId;     // what the layer plays now
        juce::String original;   // the recording it comes from
        double ratio = 1.0;      // the length it's to be, against the original's
        bool loop = true;        // a full-length take (its end runs into its start)
        Take source;             // the original
        Take result;             // render(): the stretched take (no audio: the layer goes back to the original)
    };
    struct Plan
    {
        juce::String riffId;
        double fromBpm = 0, toBpm = 0;
        std::vector<Item> items;
        bool empty() const { return items.empty(); }
    };

    Plan plan (const Project&, const juce::String& riffId, double fromBpm, double toBpm);
    // progress (optional): 0..1; returning false stops it (render then returns false)
    bool render (Plan&, juce::String& error, const std::function<bool (double)>& progress = {});
    // How many layers changed; 0 if the riff, its tempo or its takes changed since the plan was made.
    int apply (Project&, const Plan&);
}
