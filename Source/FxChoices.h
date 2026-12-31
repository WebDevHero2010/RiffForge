// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "FxStrip.h"

// 2.4.5: the menus of the FX slots, shared by the FX box (FxEditor) and the layer drawer (LayerDrawer):
// each slot's main menu (its type), and its extra menus (the EQ's cuts, the modulation's shape and sync,
// the filter's mode).
namespace FxUi
{
struct Choice { const char* id; const char* label; };

inline const std::vector<Choice>& choicesFor (const juce::String& slot)
{
    static const std::vector<Choice> filter { { "low", "Low-pass" }, { "high", "High-pass" }, { "band", "Band-pass" } };
    static const std::vector<Choice> drive { { "soft", "Soft" }, { "hard", "Hard clip" }, { "fuzz", "Fuzz" }, { "crush", "Bit crush" }, { "bands", "3 bands" } };
    static const std::vector<Choice> mod { { "chorus", "Chorus" }, { "flanger", "Flanger" }, { "phaser", "Phaser" }, { "tremolo", "Tremolo" },
                                           { "vibrato", "Vibrato" }, { "autopan", "Auto-pan" }, { "lowpass", "Low-pass sweep" },
                                           { "bandpass", "Band-pass sweep" }, { "highpass", "High-pass sweep" } };
    static const std::vector<Choice> sync { { "off", "Free (ms)" }, { "1/4", "1/4" }, { "1/8", "1/8" }, { "1/8d", "Dotted 1/8" }, { "1/16", "1/16" }, { "1/4t", "1/4 triplet" }, { "1/8t", "1/8 triplet" }, { "1/16t", "1/16 triplet" } };
    static const std::vector<Choice> reverb { { "room", "Room" }, { "hall", "Hall" }, { "plate", "Plate" }, { "spring", "Spring" }, { "shiny", "Shiny" } };
    static const std::vector<Choice> none;
    if (slot == "filter") return filter;
    if (slot == "drive") return drive;
    if (slot == "mod") return mod;
    if (slot == "delay") return sync;
    if (slot == "reverb") return reverb;
    return none;
}

// the setting a slot's main menu picks
inline juce::String* typeOf (FxStrip& s, const juce::String& slot)
{
    if (slot == "filter") return &s.filter.type;
    if (slot == "drive") return &s.drive.type;
    if (slot == "mod") return &s.mod.type;
    if (slot == "delay") return &s.delay.sync;
    if (slot == "reverb") return &s.reverb.type;
    return nullptr;
}

struct Extra
{
    const char* tip;
    std::vector<Choice> items;
    std::function<juce::String (const FxStrip&)> get;           // the id of the item that's picked
    std::function<void (FxStrip&, const juce::String&)> set;
    std::function<bool (const FxStrip&)> shown = {};   // (empty: always)
    bool view = false;    // only changes what the knobs show (not the sound: not an edit)
};

namespace detail
{
    // a frequency in Hz as the nearest item of a menu of frequencies ("0" = off)
    inline juce::String nearest (float hz, const std::vector<Choice>& items)
    {
        if (hz <= 0) return "0";
        juce::String best = "0";
        float bestD = 1e9f;
        for (auto& c : items)
        {
            const float f = juce::String (c.id).getFloatValue();
            if (f <= 0) continue;
            const float d = std::abs (std::log2 (f / hz));
            if (d < bestD) { bestD = d; best = c.id; }
        }
        return best;
    }
}

inline const std::vector<Extra>& extrasFor (const juce::String& slot)
{
    static const std::vector<Extra> filter {
        { "Fixed: the filter stays where you set it. Envelope: an auto-wah, it opens up as you play harder (Sensitivity sets how far)",
          { { "fixed", "Fixed" }, { "envelope", "Envelope (auto-wah)" }, { "sequence", "Sequence" } },
          [] (const FxStrip& s) { return s.filter.mode; }, [] (FxStrip& s, const juce::String& v) { s.filter.mode = v; } },
        { "How many steps the sequence has", { { "4", "4 steps" }, { "6", "6 steps" }, { "8", "8 steps" } },
          [] (const FxStrip& s) { return juce::String (s.filter.numSteps); }, [] (FxStrip& s, const juce::String& v) { s.filter.numSteps = v.getIntValue(); },
          [] (const FxStrip& s) { return s.filter.mode == "sequence"; } },
        { "How long a step is, in time with the riff", { { "1/4", "1/4" }, { "1/8", "1/8" }, { "1/16", "1/16" } },
          [] (const FxStrip& s) { return s.filter.stepLength; }, [] (FxStrip& s, const juce::String& v) { s.filter.stepLength = v; },
          [] (const FxStrip& s) { return s.filter.mode == "sequence"; } } };
    static const std::vector<Extra> drive {
        { "The band the knobs show: low, mid or high (the crossovers split them)", { { "0", "Low band" }, { "1", "Mid band" }, { "2", "High band" } },
          [] (const FxStrip& s) { return juce::String (s.drive.editBand); }, [] (FxStrip& s, const juce::String& v) { s.drive.editBand = juce::jlimit (0, 2, v.getIntValue()); },
          [] (const FxStrip& s) { return s.drive.type == "bands"; }, true },
        { "This band's distortion: off (only its level and compression), soft, hard clip or fuzz",
          { { "off", "No distortion" }, { "soft", "Soft" }, { "hard", "Hard clip" }, { "fuzz", "Fuzz" } },
          [] (const FxStrip& s) { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].shape; },
          [] (FxStrip& s, const juce::String& v) { s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].shape = v; },
          [] (const FxStrip& s) { return s.drive.type == "bands"; } } };
    static const std::vector<Extra> delay {
        { "Single: one echo (and ping-pong). 4 taps: four echoes with their own level and time; drag them in the picture",
          { { "single", "Single" }, { "taps", "4 taps" } },
          [] (const FxStrip& s) { return s.delay.mode; }, [] (FxStrip& s, const juce::String& v) { s.delay.mode = v; } } };
    static const std::vector<Choice> lowCuts { { "0", "No low cut" }, { "40", "Low cut 40 Hz" }, { "60", "Low cut 60 Hz" }, { "80", "Low cut 80 Hz" },
                                               { "100", "Low cut 100 Hz" }, { "150", "Low cut 150 Hz" }, { "200", "Low cut 200 Hz" }, { "300", "Low cut 300 Hz" } };
    static const std::vector<Choice> highCuts { { "0", "No high cut" }, { "16000", "High cut 16 kHz" }, { "12000", "High cut 12 kHz" }, { "10000", "High cut 10 kHz" },
                                                { "8000", "High cut 8 kHz" }, { "6000", "High cut 6 kHz" }, { "4000", "High cut 4 kHz" }, { "2500", "High cut 2.5 kHz" } };
    static const std::vector<Extra> eq {
        { "Low cut: takes away everything below this (rumble, boom)", lowCuts,
          [] (const FxStrip& s) { return detail::nearest (s.eq.lowCut, lowCuts); }, [] (FxStrip& s, const juce::String& v) { s.eq.lowCut = v.getFloatValue(); } },
        { "High cut: takes away everything above this (hiss, fizz)", highCuts,
          [] (const FxStrip& s) { return detail::nearest (s.eq.highCut, highCuts); }, [] (FxStrip& s, const juce::String& v) { s.eq.highCut = v.getFloatValue(); } } };
    static const std::vector<Extra> mod {
        { "The shape of the sweep: smooth (sine, triangle), on-off (square), a ramp (saw) or random steps",
          { { "sine", "Sine" }, { "triangle", "Triangle" }, { "square", "Square" }, { "saw", "Saw" }, { "random", "Random" } },
          [] (const FxStrip& s) { return s.mod.shape; }, [] (FxStrip& s, const juce::String& v) { s.mod.shape = v; } },
        { "Free: the Rate knob sets the speed. Or one sweep every bar, half bar, beat... in time with the riff",
          { { "off", "Free (Hz)" }, { "2/1", "2 bars" }, { "1/1", "1 bar" }, { "1/2", "1/2" }, { "1/4", "1/4" }, { "1/8", "1/8" }, { "1/16", "1/16" },
            { "1/4t", "1/4 triplet" }, { "1/8t", "1/8 triplet" }, { "1/16t", "1/16 triplet" } },
          [] (const FxStrip& s) { return s.mod.sync; }, [] (FxStrip& s, const juce::String& v) { s.mod.sync = v; } } };
    static const std::vector<Extra> none;
    if (slot == "filter") return filter;
    if (slot == "drive") return drive;
    if (slot == "delay") return delay;
    if (slot == "eq") return eq;
    if (slot == "mod") return mod;
    return none;
}

// whether a knob shows for these settings (by its name, as either editor calls it)
inline bool knobShown (const juce::String& slot, const juce::String& name, const FxStrip& s)
{
    if (slot == "filter" && (name == "Sensitivity" || name == "Sense")) return s.filter.mode != "fixed";
    if (slot == "drive")
    {
        const bool bands = s.drive.type == "bands";
        if (name == "Amount" || name == "Tone") return ! bands;
        if (name == "Level" || name == "Drive" || name == "Comp" || name == "Lo X" || name == "Hi X") return bands;
    }
    if (slot == "delay" && name == "Time") return s.delay.mode != "taps";
    return true;
}
inline bool extraShown (const Extra& x, const FxStrip& s) { return ! x.shown || x.shown (s); }

// ---- 2.4.5: the sequence's steps, drawn as bars: drag up and down on them
class StepPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<FxStrip* ()> strip;
    std::function<void()> onEdit;
    juce::Colour ink { 0xff7ff5ec };
    StepPad() { setTooltip ("The sequence: each bar is a step, how far the filter opens on it. Drag up and down"); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (b, 5.0f);
        auto* s = strip ? strip() : nullptr;
        if (s == nullptr) return;
        const int n = s->filter.numSteps;
        const float w = (b.getWidth() - 4.0f) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float v = s->filter.steps[(size_t) i];
            auto bar = juce::Rectangle<float> (b.getX() + 2.0f + (float) i * w, b.getY() + 3.0f, w, b.getHeight() - 6.0f).reduced (1.5f, 0.0f);
            g.setColour (ink.withAlpha (0.15f)); g.fillRoundedRectangle (bar, 2.0f);
            g.setColour (ink.withAlpha (0.85f)); g.fillRoundedRectangle (bar.withTop (bar.getBottom() - juce::jmax (2.0f, bar.getHeight() * v)), 2.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
private:
    void set (const juce::MouseEvent& e)
    {
        auto* s = strip ? strip() : nullptr;
        if (s == nullptr) return;
        const auto b = getLocalBounds().toFloat().reduced (3.0f, 4.0f);
        const int n = s->filter.numSteps;
        const int i = juce::jlimit (0, n - 1, (int) ((e.position.x - b.getX()) / b.getWidth() * (float) n));
        s->filter.steps[(size_t) i] = juce::jlimit (0.0f, 1.0f, (b.getBottom() - e.position.y) / b.getHeight());
        if (onEdit) onEdit();
        repaint();
    }
};

// ---- 2.4.5: the four taps of a 4-tap delay: across is the time, up the level. Drag one
class TapPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<FxStrip* ()> strip;
    std::function<double()> bpm;
    std::function<void()> onEdit;
    TapPad() { setTooltip ("The four taps: across is when each echo comes, up how loud. Tap 1 echoes on the left, 4 on the right; 2 starts left and 3 starts right, and they bounce across. Drag one"); }
    static juce::Colour colourOf (int t) { static const juce::uint32 c[] { 0xffff8f5a, 0xffffd84a, 0xff6bd6ff, 0xffb48cff }; return juce::Colour (c[t & 3]); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (b, 5.0f);
        auto* s = strip ? strip() : nullptr;
        if (s == nullptr) return;
        const auto area = b.reduced (8.0f, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        if (s->delay.sync != "off")
            for (int k = 1; k < 16; ++k) g.fillRect (area.getX() + area.getWidth() * (float) k / 16.0f, area.getY(), 1.0f, area.getHeight());
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        for (int t = 0; t < 4; ++t)
        {
            const auto p = handle (*s, t, area);
            const auto c = colourOf (t);
            g.setColour (c.withAlpha (0.8f)); g.fillRect (p.x - 1.5f, p.y, 3.0f, area.getBottom() - p.y);
            g.setColour (c); g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
            g.setColour (juce::Colours::black);   // its number in its dot
            g.drawText (juce::String (t + 1), juce::Rectangle<float> (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* s = strip ? strip() : nullptr;
        dragging = -1;
        if (s == nullptr) return;
        const auto area = getLocalBounds().toFloat().reduced (9.0f, 7.0f);
        float best = 1e9f;
        for (int t = 0; t < 4; ++t) { const float d = handle (*s, t, area).getDistanceFrom (e.position); if (d < best) { best = d; dragging = t; } }
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* s = strip ? strip() : nullptr;
        if (s == nullptr || dragging < 0) return;
        const auto area = getLocalBounds().toFloat().reduced (9.0f, 7.0f);
        auto& tap = s->delay.taps[(size_t) dragging];
        const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - area.getX()) / area.getWidth());
        if (s->delay.sync != "off") tap.steps = juce::jlimit (1, 16, juce::roundToInt (x * 16.0f));
        else tap.time = juce::jlimit (20.0f, 2000.0f, x * x * 2000.0f);   // (across: the square root of the time, so short echoes spread out)
        tap.level = juce::jlimit (0.0f, 100.0f, (area.getBottom() - e.position.y) / area.getHeight() * 100.0f);
        if (onEdit) onEdit();
        repaint();
    }
private:
    int dragging = -1;
    juce::Point<float> handle (const FxStrip& s, int t, juce::Rectangle<float> area) const
    {
        const auto& tap = s.delay.taps[(size_t) t];
        const float x = s.delay.sync != "off" ? (float) tap.steps / 16.0f : std::sqrt (tap.time / 2000.0f);
        return { area.getX() + area.getWidth() * juce::jlimit (0.0f, 1.0f, x), area.getBottom() - area.getHeight() * tap.level / 100.0f };
    }
};
}
