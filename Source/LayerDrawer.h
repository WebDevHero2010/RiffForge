// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"

// REC on a layer and ON on the RIFF FX lane: a key with a lamp. Lit, it's dark with its edge, lettering and lamp
// glowing in its colour; unlit, it's matt grey with the lamp off.
class LampKey : public juce::Button
{
public:
    LampKey (const juce::String& text, juce::Colour glow) : juce::Button (text), colour (glow) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Colour colour;
};

// Drawers under a layer (proposal for 2.4.5, as in RiffWorks): FX and PLUGINS open under the layer's lane
// instead of in a box over the lanes, and RIFF FX opens the same way under its own lane (the last one).
//
// - The FX drawer edits the same FX strip as the box did (LayerMix::fx, or Riff::fx for RIFF FX): nothing
//   about the sound changes. Its seven slots are shown as three devices, in the strip's order:
//   FILTER + DRIVE, EQ + COMP, MOD + DELAY + REVERB, each effect with a picture that follows its knobs.
// - The PLUGINS drawer is the layer's own plugins (LayerMix::plugins), after its FX, as rack units.
//
// The lanes keep a drawer while it's open and call refresh() after every change to the song, so a knob
// being turned is never pulled out from under the mouse.
class LayerDrawer : public juce::Component
{
public:
    enum class Kind { fx, plugins };
    // layer -1 with Kind::fx: RIFF FX; -2 the Virtual Drummer's lane, -3 the Virtual Bassist's. device: which of
    // the three devices shows (kept by the caller).
    static constexpr int riffFx = -1, drums = -2, bass = -3;
    static std::unique_ptr<LayerDrawer> make (AppState&, Kind, const juce::String& riffId, int layer, int& device);

    LayerDrawer (AppState& s, Kind k, const juce::String& rid, int l) : st (s), kind (k), riffId (rid), layer (l) {}
    virtual void refresh() = 0;              // show the song as it is now
    virtual int preferredHeight() const = 0;
    virtual juce::Rectangle<int> closeArea() const = 0;   // where the lanes put CLOSE (in the drawer's own coordinates)
    bool shows (Kind k, const juce::String& rid, int l) const { return kind == k && riffId == rid && layer == l; }
    bool stillThere() const;                 // its riff and layer still exist
    juce::Colour colour() const;             // the layer's (cyan for RIFF FX)
    std::function<void()> onHeightChanged;

    AppState& st;
    const Kind kind;
    const juce::String riffId;
    const int layer;

    // How many of a strip's effects are on, and how many plugins of a layer are playing (for the keys on the lane)
    static int pluginsOn (const LayerMix&);
    static int pluginsOn (const std::vector<PluginSlotState>&);
    juce::String laneName() const;           // "Rhythm", "Drums", "Bass"

protected:
    void paintDrawer (juce::Graphics&);     // the drawer itself: dark wood, or a flat panel on Bloom in the Window
};
