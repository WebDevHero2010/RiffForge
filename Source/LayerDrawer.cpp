// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "LayerDrawer.h"
#include "FxChoices.h"
#include "FxEditor.h"

namespace
{
const juce::Colour lightText { 0xfff2ede2 };
// The flat themes (everything but the OG theme) draw the drawers like the AMP RACK's rig: the theme's own panels
// and lines, with each effect's colour as a tint and a stripe, instead of wood and coloured metal. OG is unchanged.
bool flat() { return Theme::modern(); }
juce::Colour drawerText() { return flat() ? Theme::text : lightText; }
juce::Colour drawerMuted() { return flat() ? Theme::muted : juce::Colour (0xffd8ccb8); }
juce::Colour inkOn (juce::Colour fill) { return fill.getPerceivedBrightness() > 0.6f ? juce::Colour (0xff15161a) : juce::Colours::white; }

// ---- the seven slots: their look, choices and knobs (the same ranges as the FX box, FxEditor.cpp)
juce::String hz (double v) { return v >= 1000 ? juce::String (v / 1000.0, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
juce::String db (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
juce::String pct (double v) { return juce::String (juce::roundToInt (v)) + "%"; }
juce::String ms (double v) { return v >= 1000 ? juce::String (v / 1000.0, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; }
juce::String tenth (double v) { return juce::String (v, 1); }

using FxUi::choicesFor;
using FxUi::typeOf;

struct KnobSpec
{
    const char* name; double lo, hi, step, def;
    std::function<juce::String (double)> fmt;
    std::function<float& (FxStrip&)> field;
    double mid = 0;
};

std::vector<KnobSpec> knobsFor (const juce::String& slot)
{
    if (slot == "filter") return { { "Cutoff", 40, 18000, 1, 4000, hz, [] (FxStrip& s) -> float& { return s.filter.cutoff; }, 1000 },
                                   { "Reso", 0, 10, 0.1, 1, tenth, [] (FxStrip& s) -> float& { return s.filter.resonance; } },
                                   { "Sense", 0, 10, 0.1, 5, tenth, [] (FxStrip& s) -> float& { return s.filter.sensitivity; } } };
    if (slot == "drive") return { { "Amount", 0, 10, 0.1, 4, tenth, [] (FxStrip& s) -> float& { return s.drive.amount; } },
                                  { "Tone", 0, 10, 0.1, 6, tenth, [] (FxStrip& s) -> float& { return s.drive.tone; } },
                                  // 2.4.5: 3 bands: the band picked in the menu
                                  { "Level", -24, 12, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].level; } },
                                  { "Drive", 0, 36, 0.5, 12, db, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].drive; } },
                                  { "Comp", 0, 10, 0.1, 0, tenth, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].comp; } },
                                  { "Lo X", 60, 2000, 1, 400, hz, [] (FxStrip& s) -> float& { return s.drive.lowX; }, 400 },
                                  { "Hi X", 800, 12000, 1, 4000, hz, [] (FxStrip& s) -> float& { return s.drive.highX; }, 3000 },
                                  { "Mix", 0, 100, 1, 100, pct, [] (FxStrip& s) -> float& { return s.drive.mix; } } };
    if (slot == "eq") return { { "Low", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.low; } },
                               { "Lo freq", 40, 500, 1, 120, hz, [] (FxStrip& s) -> float& { return s.eq.lowFreq; }, 120 },
                               { "Mid", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.mid; } },
                               { "Freq", 200, 5000, 1, 1000, hz, [] (FxStrip& s) -> float& { return s.eq.midFreq; }, 1000 },
                               { "High", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.high; } },
                               { "Hi freq", 1500, 12000, 1, 6000, hz, [] (FxStrip& s) -> float& { return s.eq.highFreq; }, 4000 } };
    if (slot == "comp") return { { "Thresh", -50, 0, 0.5, -18, db, [] (FxStrip& s) -> float& { return s.comp.threshold; } },
                                 { "Ratio", 1, 20, 0.1, 4, [] (double v) { return juce::String (v, 1) + ":1"; }, [] (FxStrip& s) -> float& { return s.comp.ratio; }, 4 },
                                 { "Attack", 0.5, 100, 0.1, 10, ms, [] (FxStrip& s) -> float& { return s.comp.attack; }, 10 },
                                 { "Release", 20, 1000, 1, 150, ms, [] (FxStrip& s) -> float& { return s.comp.release; }, 150 },
                                 { "Makeup", 0, 24, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.comp.makeup; } } };
    if (slot == "mod") return { { "Rate", 0.05, 10, 0.01, 1, [] (double v) { return juce::String (v, 2) + " Hz"; }, [] (FxStrip& s) -> float& { return s.mod.rate; }, 1 },
                                { "Depth", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.mod.depth; } },
                                { "Mix", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.mod.mix; } } };
    if (slot == "delay") return { { "Time", 20, 2000, 1, 375, ms, [] (FxStrip& s) -> float& { return s.delay.time; }, 400 },
                                  { "Feedback", 0, 95, 1, 35, pct, [] (FxStrip& s) -> float& { return s.delay.feedback; } },
                                  { "Damping", 0, 100, 1, 48, pct, [] (FxStrip& s) -> float& { return s.delay.damping; } },
                                  { "Mix", 0, 100, 1, 25, pct, [] (FxStrip& s) -> float& { return s.delay.mix; } } };
    if (slot == "reverb") return { { "Size", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.reverb.size; } },
                                   { "Damping", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.reverb.damping; } },
                                   { "Mix", 0, 100, 1, 25, pct, [] (FxStrip& s) -> float& { return s.reverb.mix; } } };
    return {};
}

struct Look { juce::uint32 a, b, ink; const char* about; };
Look lookOf (const juce::String& slot)
{
    if (slot == "filter") return { 0xff2f9c95, 0xff14524e, 0xff7ff5ec, "Takes away the lows (high-pass), the highs (low-pass) or both (band-pass); resonance adds a peak at the cutoff. Envelope makes it an auto-wah." };
    if (slot == "drive")  return { 0xffb8352a, 0xff5e130e, 0xffff8f7a, "Adds grit: warm saturation, hard clipping, a buzzy fuzz, or a lo-fi bit crusher." };
    if (slot == "eq")     return { 0xffb59a3a, 0xff62500f, 0xffffe27a, "Low and high shelves and a mid band, each at a frequency you set, and a low cut and a high cut." };
    if (slot == "comp")   return { 0xffb0623a, 0xff5c2a12, 0xffffb38a, "Evens out the level: louder than the threshold is turned down by the ratio." };
    if (slot == "mod")    return { 0xff2b8ab0, 0xff134c64, 0xff4fd0ff, "Chorus, flanger, phaser and vibrato move the pitch a little; tremolo moves the volume, auto-pan the side, and the sweeps a filter. Free, or in time with the riff." };
    if (slot == "delay")  return { 0xffc97f2a, 0xff75440d, 0xffffc56b, "Echoes, free or in time with the riff; ping-pong bounces them left and right." };
    return { 0xff7c69bf, 0xff3f3174, 0xffc3b6ff, "A space around the sound: a room, a hall, a plate, a spring, or shiny." };
}

juce::String shortName (const juce::String& slot)
{
    return slot == "mod" ? juce::String ("MOD") : slot == "comp" ? juce::String ("COMP") : FxStrip::slotName (slot).toUpperCase();
}

const std::array<juce::StringArray, 3>& devices()
{
    static const std::array<juce::StringArray, 3> d { juce::StringArray { "filter", "drive" }, juce::StringArray { "eq", "comp" },
                                                      juce::StringArray { "mod", "delay", "reverb" } };
    return d;
}

// ---- a pill-shaped on/off switch
struct Switch : juce::Button
{
    Switch() : juce::Button ("switch") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (38.0f, 22.0f);
        const bool on = getToggleState();
        if (on && flat()) g.setColour (Theme::accent);
        else if (on) g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffe24a), r.getX(), r.getY(), juce::Colour (0xffd9b800), r.getX(), r.getBottom(), false));
        else if (flat()) g.setColour (over ? Theme::hover : Theme::fieldBg);
        else g.setColour (over ? juce::Colour (0xff1a1d24) : juce::Colour (0xff0d0f13));
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (flat() ? Theme::line2 : juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 11.0f, 1.0f);
        const auto dot = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ on ? r.getRight() - 11.0f : r.getX() + 11.0f, r.getCentreY() });
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillEllipse (dot.translated (0, 1.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffffdf6), dot.getX(), dot.getY(), juce::Colour (0xffcfc4ad), dot.getX(), dot.getBottom(), false));
        g.fillEllipse (dot);
    }
};

// ---- the drawer's background
void paintWood (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour edge)
{
    const auto r = area.toFloat();
    if (flat())
    {   // the theme's panel, a step darker than the lanes (see-through themes show through it)
        g.setColour (Theme::mix (Theme::panel, Theme::bg, 0.5f).withAlpha (Theme::glassy() ? 0.8f : 1.0f)); g.fillRect (r);
        g.setColour (Theme::line2); g.fillRect (r.withHeight (1.0f)); g.fillRect (r.withTop (r.getBottom() - 1.0f));
        g.setColour (edge); g.fillRect (r.withWidth (4.0f));
        return;
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a2f1e), r.getX(), 0, juce::Colour (0xff3d2617), r.getRight(), 0, false));
        g.fillRect (r);
        g.setColour (juce::Colour (0xff7a5236).withAlpha (0.55f));
        g.fillRect (r.withWidth (12.0f).translated (4.0f, 0)); g.fillRect (r.withLeft (r.getRight() - 12.0f));
        g.setColour (juce::Colour (0xff5d3d28)); g.fillRect (r.reduced (16.0f, 0));
        juce::Random rng (7);
        for (float y = r.getY() + 2.0f; y < r.getBottom(); y += 5.0f + rng.nextFloat() * 3.0f)   // the grain
        {
            g.setColour (juce::Colours::black.withAlpha (0.06f + rng.nextFloat() * 0.08f));
            g.fillRect (r.getX() + 16.0f, y, r.getWidth() - 32.0f, 1.0f);
        }
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 12.0f, false));
    g.fillRect (r.withHeight (12.0f));
    g.setColour (edge); g.fillRect (r.withWidth (4.0f));
}

// ---- the picture of an effect, drawn from its settings
void paintPicture (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& id, const FxStrip& s, double bpm, juce::Colour ink, bool on)
{
    g.setColour (juce::Colour (0xff0d0e12)); g.fillRoundedRectangle (r, 6.0f);
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    const float w = r.getWidth(), h = r.getHeight(), x0 = r.getX(), y0 = r.getY();
    const int steps = juce::jmax (40, (int) w / 2);
    auto logX = [&] (float t) { return 20.0f * std::pow (1000.0f, t); };   // 20 Hz .. 20 kHz across
    auto grid = [&]
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        for (float f : { 100.0f, 1000.0f, 10000.0f }) g.fillRect (x0 + w * std::log (f / 20.0f) / std::log (1000.0f), y0, 1.0f, h);
    };
    auto curve = [&] (std::function<float (float)> dbAt, float zeroY, float pxPerDb)
    {
        grid();
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (x0, zeroY, w, 1.0f);
        juce::Path p;
        for (int i = 0; i <= steps; ++i)
        {
            const float t = (float) i / (float) steps;
            const float y = zeroY - juce::jlimit (-40.0f, 30.0f, dbAt (logX (t))) * pxPerDb;
            if (i == 0) p.startNewSubPath (x0 + t * w, y); else p.lineTo (x0 + t * w, y);
        }
        juce::Path fill (p);
        fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (x0, r.getBottom()); fill.closeSubPath();
        g.setColour (ink.withAlpha (0.15f)); g.fillPath (fill);
        g.setColour (ink); g.strokePath (p, juce::PathStrokeType (2.4f));
    };
    if (id == "filter")
    {
        const float fc = s.filter.cutoff, q = 0.6f + s.filter.resonance * 0.55f;
        curve ([&] (float f)
        {
            const float rr = f / fc, den = std::sqrt ((1 - rr * rr) * (1 - rr * rr) + (rr / q) * (rr / q));
            const float mag = s.filter.type == "high" ? rr * rr / den : s.filter.type == "band" ? (rr / q) / den : 1.0f / den;
            return 20.0f * std::log10 (juce::jmax (1.0e-4f, mag));
        }, y0 + h * 0.36f, h * 0.0175f);
    }
    else if (id == "eq")
    {
        const auto l2 = [] (float f) { return std::log2 (f); };
        curve ([&] (float f)
        {
            float db = s.eq.low / (1 + std::exp ((l2 (f) - l2 (s.eq.lowFreq)) * 2.2f)) + s.eq.mid * std::exp (-std::pow (l2 (f) - l2 (s.eq.midFreq), 2.0f) / 0.9f)
                     + s.eq.high / (1 + std::exp (-(l2 (f) - l2 (s.eq.highFreq)) * 2.2f));
            if (s.eq.lowCut >= 20 && f < s.eq.lowCut) db -= 12.0f * (l2 (s.eq.lowCut) - l2 (f));     // 12 dB an octave
            if (s.eq.highCut >= 1000 && f > s.eq.highCut) db -= 12.0f * (l2 (f) - l2 (s.eq.highCut));
            return juce::jmax (-15.0f, db);
        }, y0 + h * 0.5f, h * 0.026f);
    }
    else if (id == "drive")
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (int k = 1; k < 4; ++k) g.fillRect (x0 + w * k / 4.0f, y0, 1.0f, h);
        g.fillRect (x0, y0 + h * 0.5f, w, 1.0f);
        const float d = 1.0f + s.drive.amount * 1.2f, mixAmt = s.drive.mix / 100.0f;
        auto shape = [&] (float in)
        {
            float out = in;
            if (s.drive.type == "hard") out = juce::jlimit (-1.0f, 1.0f, in * d) * 0.9f;
            else if (s.drive.type == "fuzz") out = (std::tanh (in * d + 0.5f) - std::tanh (0.5f)) * 0.85f;
            else if (s.drive.type == "crush") { const float lv = juce::jmax (2.0f, 16.0f - s.drive.amount * 1.4f); out = std::round (in * lv) / lv; }
            else out = std::tanh (in * d) / std::tanh (d);
            return mixAmt * out + (1 - mixAmt) * in;
        };
        juce::Path dry, wet;
        for (int i = 0; i <= steps; ++i)
        {
            const float t = (float) i / (float) steps, in = std::sin (t * juce::MathConstants<float>::twoPi * 2.5f);
            const float x = x0 + t * w;
            if (i == 0) { dry.startNewSubPath (x, y0 + h * 0.5f - in * h * 0.38f); wet.startNewSubPath (x, y0 + h * 0.5f - shape (in) * h * 0.38f); }
            else { dry.lineTo (x, y0 + h * 0.5f - in * h * 0.38f); wet.lineTo (x, y0 + h * 0.5f - shape (in) * h * 0.38f); }
        }
        g.setColour (ink.withAlpha (0.3f)); g.strokePath (dry, juce::PathStrokeType (1.6f));
        g.setColour (ink); g.strokePath (wet, juce::PathStrokeType (2.6f));
    }
    else if (id == "comp")
    {   // what goes in (across) and what comes out (up), -60 .. 0 dB
        const float T = s.comp.threshold, ratio = juce::jmax (1.0f, s.comp.ratio), makeup = s.comp.makeup;
        auto toX = [&] (float dbIn) { return x0 + (dbIn + 60.0f) / 60.0f * w; };
        auto toY = [&] (float dbOut) { return y0 + h - (dbOut + 60.0f) / 66.0f * h; };
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawLine (toX (-60), toY (-60), toX (0), toY (0), 1.0f);
        g.setColour (ink.withAlpha (0.35f));
        for (float y = y0; y < y0 + h; y += 6.0f) g.fillRect (toX (T), y, 1.0f, 3.0f);
        juce::Path p;
        for (int i = 0; i <= steps; ++i)
        {
            const float in = -60.0f + 60.0f * (float) i / (float) steps;
            const float out = (in < T ? in : T + (in - T) / ratio) + makeup;
            if (i == 0) p.startNewSubPath (toX (in), toY (out)); else p.lineTo (toX (in), toY (out));
        }
        g.setColour (ink); g.strokePath (p, juce::PathStrokeType (2.6f));
    }
    else if (id == "mod")
    {
        const float cycles = 1.0f + juce::jmin (10.0f, FxStrip::modHz (s.mod, bpm)) * 0.6f, depth = s.mod.depth / 100.0f, mixAmt = s.mod.mix / 100.0f;
        // the sweep's shape (2.4.5), drawn as the sound has it: x in radians
        const auto wave = [shape = s.mod.shape] (float x)
        {
            const float two = juce::MathConstants<float>::twoPi;
            const float t = x / two - std::floor (x / two);
            if (shape == "triangle") return t < 0.5f ? 4 * t - 1 : 3 - 4 * t;
            if (shape == "square") return std::tanh (std::sin (x) * 6.0f) / std::tanh (6.0f);
            if (shape == "saw") return 2 * t - 1;
            if (shape == "random") { const int k = (int) std::floor (x / two); return std::sin ((float) k * 12.9898f) * 0.9f; }
            return std::sin (x);
        };
        if (s.mod.type == "tremolo")
        {
            juce::Path p;
            for (int i = 0; i <= steps * 2; ++i)
            {
                const float t = (float) i / (float) (steps * 2);
                const float env = 1.0f - depth * (0.5f + 0.5f * wave (t * juce::MathConstants<float>::twoPi * cycles));
                const float y = y0 + h * 0.5f - std::sin (t * juce::MathConstants<float>::twoPi * 22.0f) * env * h * 0.4f;
                if (i == 0) p.startNewSubPath (x0 + t * w, y); else p.lineTo (x0 + t * w, y);
            }
            g.setColour (ink); g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        else
        {
            const juce::Colour cols[] = { ink, juce::Colours::white, juce::Colour (0xffb59cff) };
            for (int j = 0; j < 3; ++j)
            {
                juce::Path p;
                for (int i = 0; i <= steps; ++i)
                {
                    const float t = (float) i / (float) steps;
                    const float y = y0 + h * 0.5f + (float) (j - 1) * depth * h * 0.12f - wave (t * juce::MathConstants<float>::twoPi * cycles + (float) j * 1.1f) * h * 0.24f;
                    if (i == 0) p.startNewSubPath (x0 + t * w, y); else p.lineTo (x0 + t * w, y);
                }
                g.setColour (cols[j].withAlpha (j == 1 ? 1.0f : 0.25f + mixAmt * 0.75f));
                g.strokePath (p, juce::PathStrokeType (2.4f));
            }
        }
    }
    else if (id == "delay")
    {
        const float time = FxStrip::delayMs (s.delay, bpm), fb = s.delay.feedback / 100.0f, mixAmt = s.delay.mix / 100.0f;
        const float gap = juce::jmax (8.0f, time / 2000.0f * w);
        g.setColour (ink.withAlpha (0.25f)); g.fillRect (x0, y0 + h * 0.5f, w, 1.0f);
        for (int k = 0; k < 24; ++k)
        {
            const float level = k == 0 ? 1.0f : (0.25f + mixAmt * 0.75f) * std::pow (fb, (float) (k - 1));
            const float x = x0 + 8.0f + (float) k * gap, bh = h * 0.8f * level;
            if (x > r.getRight() - 6 || bh < 1.5f) break;
            const float shift = s.delay.pingPong && k > 0 ? (k % 2 ? -h * 0.12f : h * 0.12f) : 0.0f;
            g.setColour (ink.withAlpha (0.35f + 0.65f * level));
            g.fillRoundedRectangle (x, y0 + h * 0.5f - bh * 0.5f + shift, 7.0f, bh, 3.0f);
        }
        if (s.delay.pingPong) { g.setColour (ink); g.setFont (juce::FontOptions (9.0f, juce::Font::bold)); g.drawText ("L / R", r.reduced (6, 3), juce::Justification::topRight); }
    }
    else
    {   // reverb: the room
        const float size = s.reverb.size / 100.0f, damp = s.reverb.damping / 100.0f, mixAmt = s.reverb.mix / 100.0f;
        const auto c = r.getCentre();
        for (int k = 0; k < 7; ++k)
        {
            const float sc = 1.0f - (float) k * (0.06f + (1.0f - size) * 0.085f);
            if (sc < 0.05f) break;
            const auto box = juce::Rectangle<float> ((w - 8) * sc, (h - 6) * sc).withCentre (c);
            g.setColour (ink.withAlpha (0.03f + mixAmt * 0.16f)); g.fillRoundedRectangle (box, 2.0f);
            g.setColour (ink.withAlpha ((1.0f - (float) k * 0.11f) * (1.0f - damp * 0.6f))); g.drawRoundedRectangle (box, 2.0f, 1.4f);
        }
        g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (c));
    }
    if (! on) { g.setColour (juce::Colour (0xff0d0e12).withAlpha (0.55f)); g.fillRoundedRectangle (r, 6.0f); }
}
}

// ===================================================================================== FX
namespace
{
class FxDrawer;

struct Module : juce::Component
{
    Module (FxDrawer& o, const juce::String& slotId);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    FxDrawer& owner;
    juce::String id;
    Look look;
    Switch power;
    juce::ComboBox choice;
    juce::OwnedArray<juce::ComboBox> extras;   // 2.4.5: the EQ's cuts, the modulation's shape and sync, the filter's mode...
    FxUi::StepPad stepPad;                     // 2.4.5: the sequence's steps and the four taps, over the picture
    FxUi::TapPad tapPad;
    juce::StringArray names;                   // the knobs'
    float lastWeight = 0;
    int shownKnobs() const { int n = 0; for (auto* k : knobs) n += k->isVisible() ? 1 : 0; return n; }
    float weight() const   // its share of the drawer's width: its knobs, or its menus when there are a lot of them
    {
        int boxes = choice.getNumItems() > 0 ? 1 : 0;
        for (auto* x : extras) boxes += x->isVisible() ? 1 : 0;
        return juce::jmax ((float) shownKnobs(), boxes * 1.4f, 1.7f);
    }
    juce::ToggleButton pingPong { "Ping-pong" };
    juce::OwnedArray<Knob> knobs;
    std::vector<std::function<float& (FxStrip&)>> fields;
    juce::Rectangle<float> pic;
};

// One of the three devices at the top: its effects' names, lit when they're on
struct DeviceKey : juce::Button
{
    DeviceKey (FxDrawer& o, int i) : juce::Button ("device"), owner (o), index (i) {}
    void paintButton (juce::Graphics& g, bool over, bool) override;
    FxDrawer& owner; int index;
};

class FxDrawer : public LayerDrawer
{
public:
    FxDrawer (AppState& s, const juce::String& rid, int l, int& d) : LayerDrawer (s, Kind::fx, rid, l), device (d)
    {
        device = juce::jlimit (0, 2, device);
        for (int i = 0; i < 3; ++i)
        {
            auto* k = keys.add (new DeviceKey (*this, i));
            juce::StringArray names;
            for (auto& id : devices()[(size_t) i]) names.add (shortName (id));
            k->setTooltip ("Show " + names.joinIntoString (", "));
            k->onClick = [this, i] { showDevice (i); };
            addAndMakeVisible (k);
        }
        allOff.setButtonText ("ALL OFF");
        allOff.setTooltip (layer == riffFx ? "Switch off every effect in this riff: these RIFF FX and each layer's own FX (their settings are kept)"
                                     : "Switch every effect here off (their settings are kept)");
        allOff.onClick = [this] { switchAllOff(); };
        addAndMakeVisible (allOff);
        // 2.4.5: FX presets, as in MASTER FX's window
        presets.setTooltip ("FX presets: load one, or save these FX to use on any layer, riff or song");
        presets.onClick = [this] { FxStripEditor::presetMenu (st, presets, [this] { return strip(); }, [this] (const FxPresets::Preset& p) { applyPreset (p); }); };
        addAndMakeVisible (presets);
        if (layer >= 0)
        {
            copyAll.setButtonText ("COPY TO ALL LAYERS");
            copyAll.onClick = [this] { copyToAllLayers(); };
            addAndMakeVisible (copyAll);
        }
        // ON: all of them off for now, or on again as they were (each keeps its settings)
        onKey.setTooltip (layer == riffFx ? "RIFF FX on or off. Off, the riff plays without them; they keep their settings"
                                    : "These FX on or off. Off, the layer plays without them; they keep their settings");
        onKey.onClick = [this]
        {
            if (bool* off = offFlag()) { *off = ! *off; st.changed (R_EDITOR); }
        };
        addAndMakeVisible (onKey);
        if (layer == riffFx)
        {   // the drums and the bass through RIFF FX too
            drumsKey.setTooltip ("The Virtual Drummer through RIFF FX too");
            bassKey.setTooltip ("The Virtual Bassist through RIFF FX too");
            for (auto* b : { &drumsKey, &bassKey })
            {
                b->setClickingTogglesState (false);
                b->getProperties().set ("onColour", (juce::int64) Theme::layerFx.getARGB());
                addAndMakeVisible (b);
            }
            drumsKey.onClick = [this] { if (auto* r = st.project.findRiff (riffId)) { r->fxDrums = ! r->fxDrums; st.changed (R_EDITOR); } };
            bassKey.onClick = [this] { if (auto* r = st.project.findRiff (riffId)) { r->fxBass = ! r->fxBass; st.changed (R_EDITOR); } };
        }
        showDevice (device);
    }

    FxStrip* strip()
    {
        auto* r = st.project.findRiff (riffId);
        if (r == nullptr) return nullptr;
        if (layer == riffFx) return &r->fx;
        if (layer == drums) return &r->drumFx;
        if (layer == bass) return &r->bassFx;
        return layer < (int) r->mix.size() ? &r->mix[(size_t) layer].fx : nullptr;
    }
    double bpm() const { auto* r = st.project.findRiff (riffId); return r != nullptr ? r->bpm : 120.0; }
    bool* offFlag()   // the strip switched off as a whole (ON)
    {
        auto* r = st.project.findRiff (riffId);
        if (r == nullptr) return nullptr;
        if (layer == riffFx) return &r->fxOff;
        if (layer == drums) return &r->drumFxOff;
        if (layer == bass) return &r->bassFxOff;
        return layer < (int) r->mix.size() ? &r->mix[(size_t) layer].fxOff : nullptr;
    }
    bool isOff() { auto* f = offFlag(); return f != nullptr && *f; }

    // after a change: the sound now; switching one on or off shows on the lane's keys too
    void edited (bool onOff)
    {
        st.changed (onOff ? R_EDITOR : 0);
        for (auto* k : keys) k->repaint();
        repaint();
    }

    void showDevice (int d)
    {
        device = juce::jlimit (0, 2, d);
        modules.clear();
        for (auto& id : devices()[(size_t) device]) addAndMakeVisible (modules.add (new Module (*this, id)));
        for (int i = 0; i < keys.size(); ++i) keys[i]->setToggleState (i == device, juce::dontSendNotification);
        resized();
        repaint();
    }

    void refresh() override
    {
        for (auto* m : modules) m->refresh();
        for (auto* k : keys) k->repaint();
        onKey.setToggleState (! isOff(), juce::dontSendNotification);
        if (auto* r = st.project.findRiff (riffId); r != nullptr && layer == riffFx)
        {
            drumsKey.setToggleState (r->fxDrums, juce::dontSendNotification);
            bassKey.setToggleState (r->fxBass, juce::dontSendNotification);
        }
        for (auto* m : modules) m->setAlpha (isOff() ? 0.55f : 1.0f);
        if (layer >= 0)
            if (auto* r = st.project.findRiff (riffId))
            {
                const int others = juce::jmax (0, juce::jmin (r->numLayers(), (int) r->mix.size()) - 1);
                copyAll.setEnabled (others > 0);
                copyAll.setTooltip (others > 0 ? "Give these FX to every other layer in this riff (" + juce::String (others) + " more)" : "This riff has no other layers yet");
            }
        repaint();
    }
    int preferredHeight() const override { return 330; }

    void paint (juce::Graphics& g) override
    {
        paintDrawer (g);
        auto* r = st.project.findRiff (riffId);
        auto title = titleArea;
        g.setColour (drawerText());
        g.setFont (Skin::font (14.0f, true));
        g.drawText (layer == riffFx ? "RIFF FX" : "FX", title.removeFromTop (18), juce::Justification::bottomLeft);
        g.setColour (drawerMuted());
        g.setFont (Skin::font (11.5f));
        g.drawText (layer == riffFx ? juce::String ("on every layer of the riff") : "on " + laneName(),
                    title.removeFromTop (16), juce::Justification::topLeft);
        int on = 0;
        if (auto* s = strip()) on = s->numOn();
        g.setColour (drawerText());
        g.setFont (Skin::font (12.5f, true));
        g.drawText (isOff() ? juce::String ("Off (they keep their settings)") : on > 0 ? juce::String (on) + " of 7 on" : juce::String ("All off"),
                    countArea, juce::Justification::centredLeft, true);
        // the device: one front, several effects
        if (! unit.isEmpty())
        {
            if (flat())
            {
                g.setColour (Theme::bg.withAlpha (0.5f)); g.fillRoundedRectangle (unit.toFloat().expanded (3.0f), 10.0f);
                g.setColour (Theme::line2); g.drawRoundedRectangle (unit.toFloat().expanded (3.5f), 10.0f, 1.0f);
                return;
            }
            g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (unit.toFloat().translated (0, 5).expanded (2), 10.0f);
            g.setColour (juce::Colour (0xff1c1410)); g.fillRoundedRectangle (unit.toFloat().expanded (3.0f), 10.0f);
            g.setColour (juce::Colour (0xff9a7352)); g.drawRoundedRectangle (unit.toFloat().expanded (3.5f), 10.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (26, 14).withTrimmedLeft (4);
        auto top = r.removeFromTop (34);
        closeAt = top.removeFromRight (80).withSizeKeepingCentre (80, 26); top.removeFromRight (12);
        auto left = top.removeFromLeft (164);
        titleArea = left;
        top.removeFromLeft (18);
        const int kw = (top.getWidth() - 20) / 3;
        for (auto* k : keys) { k->setBounds (top.removeFromLeft (kw)); top.removeFromLeft (10); }
        r.removeFromTop (14);
        auto col = r.removeFromLeft (164);
        r.removeFromLeft (18);
        onKey.setBounds (col.removeFromTop (30).withWidth (56));
        col.removeFromTop (6);
        countArea = col.removeFromTop (22);
        col.removeFromTop (8);
        if (layer >= 0) { copyAll.setBounds (col.removeFromTop (28)); col.removeFromTop (8); }
        if (layer == riffFx)
        {
            auto row = col.removeFromTop (28);
            drumsKey.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3)); row.removeFromLeft (6);
            bassKey.setBounds (row);
            col.removeFromTop (8);
        }
        presets.setBounds (col.removeFromTop (28)); col.removeFromTop (8);
        allOff.setBounds (col.removeFromTop (28));
        unit = r.withHeight (juce::jmin (r.getHeight(), 240));
        float total = 0;
        for (auto* m : modules) total += m->weight();
        auto u = unit;
        for (int i = 0; i < modules.size(); ++i)
        {
            const float wgt = modules[i]->weight();
            const int w = i == modules.size() - 1 ? u.getWidth() : juce::roundToInt ((float) unit.getWidth() * wgt / total);
            modules[i]->setBounds (u.removeFromLeft (w));
        }
    }

    void switchAllOff()
    {
        if (auto* s = strip()) for (auto& id : FxStrip::slotIds()) s->setOn (id, false);
        auto* r = st.project.findRiff (riffId);
        if (layer == riffFx && r != nullptr)   // RIFF FX: everything in this riff, so nothing a COPY TO ALL LAYERS gave out stays on
            for (auto& m : r->mix) for (auto& id : FxStrip::slotIds()) m.fx.setOn (id, false);
        st.history.name (layer == riffFx ? "All RIFF FX off in " + (r != nullptr ? r->name : juce::String()) : "All FX off on " + laneName());
        st.changed (R_EDITOR);
    }

    // 2.4.5: a preset is the whole strip at once (one undo step); ON stays as it is
    void applyPreset (const FxPresets::Preset& p)
    {
        auto* x = strip();
        if (x == nullptr) return;
        *x = p.fx;
        st.history.name ("FX preset " + p.name + " on " + (layer == riffFx ? juce::String ("RIFF FX") : laneName()));
        st.changed (R_EDITOR);
    }

    void copyToAllLayers()
    {
        auto* rf = st.project.findRiff (riffId);
        if (rf == nullptr || layer < 0 || layer >= (int) rf->mix.size()) return;
        const auto fx = rf->mix[(size_t) layer].fx;
        const auto name = rf->layerName (layer);
        int n = 0;
        for (int i = 0; i < juce::jmin (rf->numLayers(), (int) rf->mix.size()); ++i)
            if (i != layer) { rf->mix[(size_t) i].fx = fx; ++n; }
        st.history.name ("Copy FX of " + name + " to every layer in " + rf->name);
        st.changed (R_EDITOR);
        st.sayWithUndo ("Copied the FX of " + name + " to " + juce::String (n) + (n == 1 ? " layer" : " layers") + " in " + rf->name);
    }

    int& device;
    juce::OwnedArray<DeviceKey> keys;
    juce::OwnedArray<Module> modules;
    juce::TextButton copyAll, allOff, presets { "PRESETS" }, drumsKey { "DRUMS" }, bassKey { "BASS" };
    LampKey onKey { "ON", juce::Colour (0xff3fe05a) };
    juce::Rectangle<int> titleArea, countArea, unit, closeAt;
    juce::Rectangle<int> closeArea() const override { return closeAt; }
};

void DeviceKey::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool sel = getToggleState();
    auto* s = owner.strip();
    if (flat())
    {   // the theme's keys: the shown device in its accent
        g.setColour (sel ? Theme::accent : over ? Theme::hover : Theme::panel2);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (sel ? Theme::accent.darker (0.2f) : Theme::line2); g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }
    else if (sel)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff27a), 0, r.getY(), juce::Colour (0xffd9be0c), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (over ? juce::Colour (0xff4a433d) : juce::Colour (0xff3a342f), 0, r.getY(), juce::Colour (0xff1b1714), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
    }
    if (! flat()) { g.setColour (juce::Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (r, 6.0f, 1.2f); }
    const auto& ids = devices()[(size_t) index];
    juce::Font f (juce::FontOptions (11.5f, juce::Font::bold));
    g.setFont (f);
    float total = 0;
    for (auto& id : ids) total += (float) juce::GlyphArrangement::getStringWidthInt (f, shortName (id)) + 18.0f;
    float x = r.getCentreX() - (total - 18.0f) * 0.5f;
    for (auto& id : ids)
    {
        const auto text = shortName (id);
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (f, text);
        const bool on = s != nullptr && s->isOn (id);
        if (flat()) { const auto t = sel ? inkOn (Theme::accent) : Theme::text; g.setColour (on ? t : t.withAlpha (0.5f)); }
        else g.setColour (sel ? (on ? juce::Colour (0xff1f1b02) : juce::Colour (0xff6b5d10)) : (on ? juce::Colours::white : juce::Colour (0xff9b9790)));
        g.drawText (text, juce::Rectangle<float> (x, r.getY(), w + 2, r.getHeight() - 4), juce::Justification::centred);
        const auto line = juce::Rectangle<float> (x, r.getBottom() - 8.0f, w, 2.0f);
        const auto c = juce::Colour (lookOf (id).ink);
        if (flat()) g.setColour (on ? (sel ? inkOn (Theme::accent) : c) : Theme::muted.withAlpha (0.35f));
        else g.setColour (on ? (sel ? c.darker (0.5f) : c) : juce::Colours::black.withAlpha (sel ? 0.2f : 0.5f));
        g.fillRoundedRectangle (line, 1.0f);
        x += w + 18.0f;
    }
}

Module::Module (FxDrawer& o, const juce::String& slotId) : owner (o), id (slotId), look (lookOf (slotId))
{
    power.setTooltip (juce::String (look.about) + " Click to switch it on or off.");
    power.onClick = [this]
    {
        if (auto* s = owner.strip()) { s->setOn (id, power.getToggleState()); owner.edited (true); }
        refresh();
    };
    addAndMakeVisible (power);
    const auto& cs = choicesFor (id);
    for (size_t i = 0; i < cs.size(); ++i) choice.addItem (cs[i].label, (int) i + 1);
    if (! cs.empty())
    {
        choice.onChange = [this]
        {
            auto* s = owner.strip();
            const int i = choice.getSelectedId() - 1;
            if (s == nullptr || i < 0 || i >= (int) choicesFor (id).size()) return;
            if (auto* t = typeOf (*s, id)) *t = choicesFor (id)[(size_t) i].id;
            const bool switched = ! s->isOn (id);
            if (switched) s->setOn (id, true);   // picking one means you want it
            owner.edited (switched);
            refresh();
        };
        addAndMakeVisible (choice);
    }
    for (auto& x : FxUi::extrasFor (id))
    {
        auto* box = extras.add (new juce::ComboBox());
        for (size_t i = 0; i < x.items.size(); ++i) box->addItem (x.items[i].label, (int) i + 1);
        box->setTooltip (x.tip);
        const int which = extras.size() - 1;
        box->onChange = [this, which, box]
        {
            auto* s = owner.strip();
            const auto& ex = FxUi::extrasFor (id)[(size_t) which];
            const int i = box->getSelectedId() - 1;
            if (s == nullptr || i < 0 || i >= (int) ex.items.size()) return;
            ex.set (*s, ex.items[(size_t) i].id);
            if (! ex.view)
            {
                const bool switched = ! s->isOn (id);
                if (switched) s->setOn (id, true);
                owner.edited (switched);
            }
            refresh();
        };
        addAndMakeVisible (box);
    }
    for (auto& k : knobsFor (id))
    {
        auto* kn = knobs.add (new Knob (k.name, k.lo, k.hi, k.step, k.def, k.fmt));
        if (k.mid > 0) kn->slider.setSkewFactorFromMidPoint (k.mid);
        kn->slider.getProperties().set ("knob", "satin");
        kn->setOnDark (! (flat() && Theme::isLight));
        auto field = k.field;
        kn->onChange = [this, field] (double v)
        {
            if (auto* s = owner.strip())
            {
                field (*s) = (float) v;
                const bool switched = ! s->isOn (id);
                if (switched) { s->setOn (id, true); power.setToggleState (true, juce::dontSendNotification); }   // turning a knob means you want it
                owner.edited (switched);
            }
            repaint();
        };
        fields.push_back (field);
        names.add (k.name);
        addAndMakeVisible (kn);
    }
    if (id == "filter" || id == "delay")
    {
        stepPad.strip = tapPad.strip = [this] { return owner.strip(); };
        tapPad.bpm = [this] { return owner.bpm(); };
        stepPad.onEdit = tapPad.onEdit = [this]
        {
            if (auto* s = owner.strip())
            {
                const bool switched = ! s->isOn (id);
                if (switched) { s->setOn (id, true); power.setToggleState (true, juce::dontSendNotification); }
                owner.edited (switched);
            }
        };
        stepPad.ink = juce::Colour (look.ink);
        addChildComponent (id == "filter" ? (juce::Component&) stepPad : (juce::Component&) tapPad);
    }
    if (id == "delay")
    {
        pingPong.setTooltip ("Echoes bounce from left to right");
        pingPong.onClick = [this] { if (auto* s = owner.strip()) { s->delay.pingPong = pingPong.getToggleState(); owner.edited (false); } repaint(); };
        addAndMakeVisible (pingPong);
    }
    refresh();
}

void Module::refresh()
{
    // (in refresh, so a theme change reaches an open drawer)
    const bool og = ! flat();
    choice.setColour (juce::ComboBox::backgroundColourId, og ? juce::Colour (0xffe9d330) : Theme::fieldBg);
    choice.setColour (juce::ComboBox::textColourId, og ? juce::Colour (0xff1f1b02) : Theme::text);
    choice.setColour (juce::ComboBox::outlineColourId, og ? juce::Colours::black : Theme::line2);
    choice.setColour (juce::ComboBox::arrowColourId, og ? juce::Colour (0xff1f1b02) : Theme::muted);
    for (auto* x : extras)
        for (auto cid : { juce::ComboBox::backgroundColourId, juce::ComboBox::textColourId, juce::ComboBox::outlineColourId, juce::ComboBox::arrowColourId })
            x->setColour (cid, choice.findColour (cid));
    pingPong.setColour (juce::ToggleButton::textColourId, og ? juce::Colours::white : Theme::text);
    pingPong.setColour (juce::ToggleButton::tickColourId, og ? juce::Colours::white : Theme::text);
    for (auto* k : knobs) k->setOnDark (! (flat() && Theme::isLight));
    auto* s = owner.strip();
    if (s == nullptr) return;
    const bool on = s->isOn (id);
    power.setToggleState (on, juce::dontSendNotification);
    for (size_t i = 0; i < fields.size(); ++i) knobs[(int) i]->setValue (fields[i] (*s));
    if (auto* t = typeOf (*s, id))
    {
        const auto& cs = choicesFor (id);
        for (size_t i = 0; i < cs.size(); ++i) if (*t == cs[i].id) choice.setSelectedId ((int) i + 1, juce::dontSendNotification);
    }
    pingPong.setToggleState (s->delay.pingPong, juce::dontSendNotification);
    for (int e = 0; e < extras.size(); ++e)
    {
        const auto& ex = FxUi::extrasFor (id)[(size_t) e];
        const auto v = ex.get (*s);
        for (size_t i = 0; i < ex.items.size(); ++i) if (v == ex.items[i].id) extras[e]->setSelectedId ((int) i + 1, juce::dontSendNotification);
        extras[e]->setAlpha (on ? 1.0f : 0.6f);
        extras[e]->setVisible (FxUi::extraShown (ex, *s));
    }
    {
        const int before = shownKnobs();
        for (int i = 0; i < knobs.size(); ++i) knobs[i]->setVisible (FxUi::knobShown (id, names[i], *s));
        stepPad.setVisible (id == "filter" && s->filter.mode == "sequence");
        tapPad.setVisible (id == "delay" && s->delay.mode == "taps");
        pingPong.setVisible (id == "delay" && s->delay.mode != "taps");
        stepPad.repaint(); tapPad.repaint();
        if (before != shownKnobs() || lastWeight != weight()) if (auto* p = getParentComponent()) p->resized();   // (a module's width goes by its knobs and menus)
        lastWeight = weight();
        resized();
    }
    if (id == "mod" && ! knobs.isEmpty())   // a synced modulation: the rate comes from the riff's tempo
    {
        knobs[0]->setEnabled (s->mod.sync == "off");
        knobs[0]->slider.setTooltip (s->mod.sync == "off" ? juce::String() : "In time with the riff (pick Free to set the rate yourself)");
    }
    for (auto* k : knobs) k->setAlpha (on ? 1.0f : 0.55f);
    choice.setAlpha (on ? 1.0f : 0.6f);
    pingPong.setAlpha (on ? 1.0f : 0.6f);
    if (id == "delay" && ! knobs.isEmpty())   // a synced delay: the time comes from the riff's tempo
    {
        knobs[0]->setEnabled (s->delay.sync == "off");
        knobs[0]->slider.setTooltip (s->delay.sync == "off" ? juce::String() : "In time with the riff: " + s->delay.sync + " (pick Free to set the time yourself)");
    }
    repaint();
}

void Module::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    if (flat())
    {   // the effect's colour as a tint of the theme's panel, with a stripe of it along the top (as the AMP RACK's amp)
        const auto c = juce::Colour (look.a), tint = c.interpolatedWith (Theme::panel2, 0.8f);
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.85f), 0, b.getY(), tint.withAlpha (0.6f), 0, b.getBottom(), false));
        g.fillRect (b);
        g.setColour (c.withAlpha (0.9f)); g.fillRect (b.withHeight (3.0f));
        g.setColour (Theme::line2); g.fillRect (b.withLeft (b.getRight() - 1.0f));
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold | juce::Font::italic));
        g.drawText (shortName (id), getLocalBounds().reduced (16, 12).removeFromTop (28), juce::Justification::centredLeft);
        if (auto* s = owner.strip(); s != nullptr && ! stepPad.isVisible() && ! tapPad.isVisible()) paintPicture (g, pic, id, *s, owner.bpm(), juce::Colour (look.ink), s->isOn (id));
        g.setColour (Theme::line2); g.drawRoundedRectangle (pic.expanded (1.0f), 6.0f, 1.0f);
        return;
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (look.a), b.getX(), b.getY(), juce::Colour (look.b), b.getX() + b.getWidth() * 0.2f, b.getBottom(), false));
    g.fillRect (b);
    g.setColour (juce::Colours::white.withAlpha (0.05f));   // brushed
    for (float x = b.getX(); x < b.getRight(); x += 3.0f) g.fillRect (x, b.getY(), 1.0f, b.getHeight());
    g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRect (b.withHeight (1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (b.withLeft (b.getRight() - 2.0f));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold | juce::Font::italic));
    g.drawText (shortName (id), getLocalBounds().reduced (16, 12).removeFromTop (28), juce::Justification::centredLeft);
    auto* s = owner.strip();
    if (s != nullptr && ! stepPad.isVisible() && ! tapPad.isVisible()) paintPicture (g, pic, id, *s, owner.bpm(), juce::Colour (look.ink), s->isOn (id));
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (pic.expanded (1.0f), 6.0f, 1.5f);
}

void Module::resized()
{
    auto r = getLocalBounds().reduced (14, 12);
    auto head = r.removeFromTop (28);
    power.setBounds (head.removeFromRight (42));
    r.removeFromTop (8);
    auto row = r.removeFromTop (26);
    if (pingPong.isVisible()) { pingPong.setBounds (row.removeFromRight (96)); row.removeFromRight (6); }
    juce::Array<juce::ComboBox*> boxes;
    if (choice.getNumItems() > 0) boxes.add (&choice);
    for (auto* x : extras) if (x->isVisible()) boxes.add (x);
    if (! boxes.isEmpty())
    {
        const int bw = (row.getWidth() - 6 * (boxes.size() - 1)) / boxes.size();
        for (auto* b : boxes) { b->setBounds (row.removeFromLeft (bw)); row.removeFromLeft (6); }
    }
    r.removeFromTop (8);
    pic = r.removeFromTop (68).toFloat();
    stepPad.setBounds (pic.toNearestInt());
    tapPad.setBounds (pic.toNearestInt());
    r.removeFromTop (6);
    const int n = shownKnobs();
    if (n == 0) return;
    const int kw = r.getWidth() / n;
    for (auto* k : knobs) if (k->isVisible()) k->setBounds (r.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 76), juce::jmin (r.getHeight(), 76)));
}
}

// ===================================================================================== PLUGINS
namespace
{
class PluginDrawer;

struct PlugRow : juce::Component
{
    PlugRow (PluginDrawer& o, int i);
    void paint (juce::Graphics&) override;
    void resized() override;
    PluginDrawer& owner; int index;
    Switch power;
    juce::TextButton editBtn { "OPEN EDITOR" }, upBtn { "UP" }, downBtn { "DOWN" }, removeBtn { "REMOVE" };
    juce::String name, about;
    bool problem = false;
};

class PluginDrawer : public LayerDrawer
{
public:
    PluginDrawer (AppState& s, const juce::String& rid, int l) : LayerDrawer (s, Kind::plugins, rid, l)
    {
        addBtn.setButtonText ("+ ADD PLUGIN");
        addBtn.setTooltip (layer == riffFx ? "A plugin on RIFF FX: it plays after its FX, on every layer of the riff (and its drums and bass, if they go through RIFF FX)"
                                             : "A plugin for this layer only: it plays after the layer's FX");
        addBtn.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (addBtn);
        refresh();
    }

    std::vector<PluginSlotState>* list()
    {
        auto* r = st.project.findRiff (riffId);
        if (r == nullptr) return nullptr;
        if (layer == riffFx) return &r->fxPlugins;
        if (layer == drums) return &r->drumPlugins;
        if (layer == bass) return &r->bassPlugins;
        return layer >= 0 && layer < (int) r->mix.size() ? &r->mix[(size_t) layer].plugins : nullptr;
    }
    juce::String layerName() const { return laneName(); }

    void refresh() override
    {
        auto* m = list();
        std::vector<juce::String> now;
        if (m != nullptr) for (auto& p : (*m)) now.push_back (p.uid + (p.bypassed ? "-" : "+"));
        if (now != shown)
        {   // (only when the list changed: a click on a row isn't pulled away mid-click)
            rows.clear();
            if (m != nullptr) for (int i = 0; i < (int) (*m).size(); ++i) addAndMakeVisible (rows.add (new PlugRow (*this, i)));
            shown = now;
            const int before = getHeight();
            if (onHeightChanged && before != preferredHeight()) onHeightChanged();
            resized();
        }
        else for (auto* r : rows) { r->resized(); r->repaint(); }
        for (auto* r : rows) r->repaint();
        if (openWhenLoaded.isNotEmpty())
        {
            if (auto* p = st.engine.layerPlugin (openWhenLoaded)) { if (st.openPluginEditor) st.openPluginEditor (p); openWhenLoaded = {}; }
            else if (auto why = st.engine.layerPluginProblem (openWhenLoaded); why.isNotEmpty()) { st.say (why); openWhenLoaded = {}; }
        }
        repaint();
    }
    int preferredHeight() const override { return 28 + rows.size() * 58 + 44 + 14; }

    void paint (juce::Graphics& g) override
    {
        paintDrawer (g);
        const auto slot = addBtn.getBounds().toFloat().withX ((float) inner.getX()).withWidth ((float) inner.getWidth()).expanded (0, 6);
        g.setColour (drawerMuted().withAlpha (0.6f));
        const float dashes[] = { 6.0f, 4.0f };
        juce::Path p; p.addRoundedRectangle (slot, 6.0f);
        juce::Path d; juce::PathStrokeType (1.5f).createDashedStroke (d, p, dashes, 2);
        g.fillPath (d);
        if (rows.isEmpty())
        {
            g.setColour (drawerMuted());
            g.setFont (Skin::font (12.0f));
            g.drawText (layer == riffFx ? juce::String ("No plugins on RIFF FX yet. They play after its FX, on every layer of the riff.")
                                         : "No plugins on " + layerName() + " yet. They play after its FX, on this layer only.", slot.withTrimmedLeft (12).withRight (addBtn.getX() - 8.0f),
                        juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        inner = getLocalBounds().reduced (26, 14).withTrimmedLeft (4);
        auto r = inner;
        for (auto* row : rows) { row->setBounds (r.removeFromTop (50)); r.removeFromTop (8); }
        r.removeFromTop (6);
        addBtn.setBounds (r.removeFromTop (30).withSizeKeepingCentre (150, 30).withX (inner.getCentreX() - 75));
    }
    juce::Rectangle<int> closeArea() const override { return addBtn.getBounds().withWidth (80).withSizeKeepingCentre (80, 26).withX (inner.getRight() - 92); }

    void showAddMenu()
    {
        if (st.choosePlugin)
        {
            st.choosePlugin (addBtn, [sp = juce::Component::SafePointer<PluginDrawer> (this)] (const juce::PluginDescription& desc) { if (sp != nullptr) sp->addPlugin (desc); });
            return;
        }
        menuPlugins.clear();
        for (auto& d : st.engine.knownPlugins.getTypes()) if (! d.isInstrument) menuPlugins.add (d);
        if (menuPlugins.isEmpty()) { if (st.scanPlugins) st.scanPlugins(); st.say ("Scan for plugins first"); return; }
        juce::PopupMenu m;
        juce::KnownPluginList::addToMenu (m, menuPlugins, juce::KnownPluginList::sortByManufacturer);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn),
                         [sp = juce::Component::SafePointer<PluginDrawer> (this)] (int result) { if (sp != nullptr) sp->add (result); });
    }

    void add (int menuResult)
    {
        const int idx = juce::KnownPluginList::getIndexChosenByMenu (menuPlugins, menuResult);
        if (idx >= 0) addPlugin (menuPlugins[idx]);
    }

    void addPlugin (const juce::PluginDescription& desc)
    {
        auto* m = list();
        if (m == nullptr) return;
        PluginSlotState ps;
        if (auto xml = desc.createXml()) ps.descriptionXml = xml->toString();
        ps.name = desc.name;
        ps.uid = newId();
        (*m).push_back (ps);
        openWhenLoaded = ps.uid;
        st.history.name ("Add plugin " + desc.name + " on " + layerName());
        st.changed (R_EDITOR);   // (the engine starts loading it)
        st.say ("Loading " + desc.name + "...");
    }

    void setOn (int i, bool on)
    {
        auto* m = list();
        if (m == nullptr || i >= (int) (*m).size()) return;
        (*m)[(size_t) i].bypassed = ! on;
        st.changed (R_EDITOR);
    }

    void move (int i, int by)
    {
        auto* m = list();
        if (m == nullptr || i + by < 0 || i + by >= (int) (*m).size()) return;
        std::swap ((*m)[(size_t) i], (*m)[(size_t) (i + by)]);
        st.changed (R_EDITOR);
    }

    void remove (int i)
    {
        auto* m = list();
        if (m == nullptr || i >= (int) (*m).size()) return;
        const auto ps = (*m)[(size_t) i];
        if (auto* p = st.engine.layerPlugin (ps.uid)) if (st.closePluginEditor) st.closePluginEditor (p);
        st.history.park (st.engine.layerPluginState (ps));   // (so undo can load it again as it was)
        (*m).erase ((*m).begin() + i);
        st.history.name ("Remove plugin " + ps.name + " from " + layerName());
        st.changed (R_EDITOR);
        st.sayWithUndo ("Removed " + ps.name + " from " + layerName());
    }

    void openEditor (int i)
    {
        auto* m = list();
        if (m == nullptr || i >= (int) (*m).size()) return;
        const auto& ps = (*m)[(size_t) i];
        if (auto* p = st.engine.layerPlugin (ps.uid)) { if (st.openPluginEditor) st.openPluginEditor (p); }
        else if (st.engine.isLayerPluginLoading (ps.uid)) { openWhenLoaded = ps.uid; st.say (ps.name + " is still loading"); }
        else st.say (st.engine.layerPluginProblem (ps.uid));
    }

    juce::OwnedArray<PlugRow> rows;
    std::vector<juce::String> shown;
    juce::TextButton addBtn;
    juce::Array<juce::PluginDescription> menuPlugins;
    juce::String openWhenLoaded;
    juce::Rectangle<int> inner;
};

PlugRow::PlugRow (PluginDrawer& o, int i) : owner (o), index (i)
{
    auto* m = owner.list();
    const auto ps = m != nullptr && i < (int) (*m).size() ? (*m)[(size_t) i] : PluginSlotState();
    name = ps.name;
    juce::PluginDescription d;
    if (auto xml = juce::parseXML (ps.descriptionXml)) d.loadFromXml (*xml);
    about = d.pluginFormatName + (d.manufacturerName.isNotEmpty() ? ", " + d.manufacturerName : juce::String());
    power.setToggleState (! ps.bypassed, juce::dontSendNotification);
    power.setTooltip ("On / off");
    power.onClick = [this] { owner.setOn (index, power.getToggleState()); };
    editBtn.onClick = [this] { owner.openEditor (index); };
    upBtn.onClick = [this] { owner.move (index, -1); };
    downBtn.onClick = [this] { owner.move (index, 1); };
    removeBtn.onClick = [this] { owner.remove (index); };
    upBtn.setEnabled (i > 0);
    downBtn.setEnabled (m != nullptr && i + 1 < (int) (*m).size());
    for (auto* b : { &editBtn, &upBtn, &downBtn, &removeBtn }) addAndMakeVisible (b);
    addAndMakeVisible (power);
}

void PlugRow::paint (juce::Graphics& g)
{
    auto* m = owner.list();
    const auto uid = m != nullptr && index < (int) (*m).size() ? (*m)[(size_t) index].uid : juce::String();
    const bool on = power.getToggleState();
    const auto b = getLocalBounds().toFloat();
    if (flat())
    {   // a card of the theme's panel
        g.setColour (Theme::panel2.withAlpha (0.85f)); g.fillRoundedRectangle (b, 6.0f);
        g.setColour (Theme::line2); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (owner.colour()); g.fillRoundedRectangle (b.withWidth (4.0f).reduced (0, 8.0f), 2.0f);
    }
    else
    {
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5d67), 0, b.getY(), juce::Colour (0xff2a2c33), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    for (float x = b.getX(); x < b.getRight(); x += 3.0f) g.fillRect (x, b.getY(), 1.0f, b.getHeight());
    g.setColour (juce::Colours::white.withAlpha (0.33f)); g.fillRect (b.reduced (4, 0).withHeight (1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
    for (float x : { b.getX() + 13.0f, b.getRight() - 13.0f })   // the rack screws
    {
        const auto sc = juce::Rectangle<float> (9, 9).withCentre ({ x, b.getCentreY() });
        g.setColour (juce::Colour (0xff77756f)); g.fillEllipse (sc);
        g.setColour (juce::Colour (0xffefece6)); g.fillEllipse (sc.reduced (3.0f));
    }
    }
    auto text = getLocalBounds().withTrimmedLeft (80).withRight (editBtn.getX() - 10);
    g.setColour ((flat() ? Theme::text : juce::Colours::white).withAlpha (on ? 1.0f : 0.55f));
    g.setFont (Skin::font (14.0f, true));
    const int nw = juce::jmin (text.getWidth() / 2, juce::GlyphArrangement::getStringWidthInt (Skin::font (14.0f, true), name) + 4);
    g.drawText (name, text.removeFromLeft (nw), juce::Justification::centredLeft, true);
    text.removeFromLeft (10);
    juce::String sub = about;
    juce::Colour subCol = (flat() ? Theme::muted : juce::Colour (0xffdad6e0)).withAlpha (on ? 1.0f : 0.55f);
    if (owner.st.engine.isLayerPluginLoading (uid)) sub = "loading...";
    else if (auto why = owner.st.engine.layerPluginProblem (uid); why.isNotEmpty()) { sub = why; subCol = juce::Colour (0xffffb38a); }
    g.setColour (subCol);
    g.setFont (Skin::font (12.0f));
    g.drawText (sub, text, juce::Justification::centredLeft, true);
}

void PlugRow::resized()
{
    auto r = getLocalBounds().reduced (30, 11);
    power.setBounds (r.removeFromLeft (42));
    removeBtn.setBounds (r.removeFromRight (78)); r.removeFromRight (6);
    downBtn.setBounds (r.removeFromRight (58)); r.removeFromRight (6);
    upBtn.setBounds (r.removeFromRight (44)); r.removeFromRight (6);
    editBtn.setBounds (r.removeFromRight (106));
}
}

// ===================================================================================== keys
void LampKey::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (2.5f);
    const float rad = 4.0f;
    const bool on = getToggleState();
    g.setColour (juce::Colour (0xff120e0b)); g.fillRoundedRectangle (r.expanded (2.0f), rad + 2.0f);   // its recess
    if (on)
    {
        for (int i = 3; i >= 1; --i) { g.setColour (colour.withAlpha (0.16f / (float) i)); g.drawRoundedRectangle (r.expanded ((float) i * 1.6f), rad + (float) i, 2.0f); }
        g.setGradientFill (juce::ColourGradient (colour.interpolatedWith (juce::Colours::black, over ? 0.62f : 0.68f), 0, r.getY(),
                                                 colour.interpolatedWith (juce::Colours::black, 0.84f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        g.setColour (colour); g.drawRoundedRectangle (r, rad, 1.2f);
    }
    else
    {
        g.setColour (juce::Colour (down ? 0xff8f8d88 : over ? 0xffa8a6a1 : 0xff9c9a95)); g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRect (r.reduced (rad, 0).withHeight (1.0f).translated (0, 1.0f));
        g.setColour (juce::Colour (0xff3d3c39)); g.drawRoundedRectangle (r, rad, 1.0f);
    }
    const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getX() + 10.0f, r.getCentreY() });
    if (on)
    {
        g.setColour (colour.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (2.5f));
        g.setColour (colour.brighter (0.3f)); g.fillEllipse (lamp);
    }
    else
    {
        g.setColour (juce::Colour (0xff34322f)); g.fillEllipse (lamp);
        g.setColour (juce::Colours::white.withAlpha (0.3f)); g.drawEllipse (lamp.translated (0, 0.5f), 0.6f);
    }
    g.setColour (on ? colour.interpolatedWith (juce::Colours::white, 0.45f) : juce::Colour (0xff1c1b19));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (getButtonText(), r.withTrimmedLeft (15.0f), juce::Justification::centred);
}

// ===================================================================================== the drawer
std::unique_ptr<LayerDrawer> LayerDrawer::make (AppState& st, Kind k, const juce::String& riffId, int layer, int& device)
{
    if (k == Kind::fx) return std::make_unique<FxDrawer> (st, riffId, layer, device);
    return std::make_unique<PluginDrawer> (st, riffId, layer);
}

bool LayerDrawer::stillThere() const
{
    auto* r = st.project.findRiff (riffId);
    if (r == nullptr) return false;
    if (layer >= 0) return layer < r->numLayers();
    if (layer == drums) return r->drums.enabled;
    if (layer == bass) return r->bass.enabled;
    return layer == riffFx;   // (RIFF FX: its FX and its plugins)
}

juce::Colour LayerDrawer::colour() const
{
    return layer == riffFx ? Theme::layerFx : layer == drums ? Theme::accent : layer == bass ? juce::Colour (0xff4fc3f7) : Theme::trackColour (layer);
}

juce::String LayerDrawer::laneName() const
{
    if (layer == riffFx) return "RIFF FX";
    if (layer == drums) return "Drums";
    if (layer == bass) return "Bass";
    auto* r = st.project.findRiff (riffId);
    return r != nullptr ? r->layerName (layer) : juce::String();
}

int LayerDrawer::pluginsOn (const std::vector<PluginSlotState>& list)
{
    int n = 0;
    for (auto& p : list) n += ! p.bypassed;
    return n;
}

int LayerDrawer::pluginsOn (const LayerMix& m) { return pluginsOn (m.plugins); }

void LayerDrawer::paintDrawer (juce::Graphics& g) { paintWood (g, getLocalBounds(), colour()); }
