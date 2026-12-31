// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"

// The FX strip editor (2.4.4): the seven slots side by side, each switched on by its name, with its
// few knobs. It edits one strip: a layer's, a riff's or the song's. Every change is live and undoable.
class FxStripEditor : public juce::Component
{
public:
    enum class Kind { layer, riff, song };
    FxStripEditor (AppState&, Kind, const juce::String& riffId, int layer);
    ~FxStripEditor() override;

    // Opens it in a box pointing at `anchor` (an FX button)
    static void open (AppState&, Kind, const juce::String& riffId, int layer, juce::Component& anchor);
    // The FX button's look: lit when the strip has anything on, its tooltip says what
    static void styleButton (juce::TextButton&, const FxStrip&, const juce::String& what);
    // 2.4.5: the PRESETS menu, under anchor: RiffForge's and your own to load (apply), and saving or deleting your own.
    // strip: the FX it's for, now (nullptr: gone). Nothing happens once anchor is gone. The lanes' FX drawers use it too.
    static void presetMenu (AppState&, juce::Component& anchor, std::function<FxStrip* ()> strip, std::function<void (const FxPresets::Preset&)> apply);

    void paint (juce::Graphics&) override;
    void resized() override;

    FxStrip* strip();      // null if its layer or riff has gone
    juce::String title() const;

private:
    struct Card;
    void edited (bool onOff);   // after a change: undo, the sound, the buttons
    AppState& st;
    Kind kind;
    juce::String riffId;
    int layer;
    juce::OwnedArray<Card> cards;
    juce::TextButton copyAll, allOff, presets { "PRESETS" };   // (2.4.5: FxPresets)
    void showPresets();
    void applyPreset (const FxPresets::Preset&);
    juce::ToggleButton drumsBass { "Drums and bass too" };
    juce::ToggleButton songDrums { "Virtual Drummer" }, songBass { "Virtual Bassist" };   // MASTER FX
    juce::String subtitle;
    static constexpr int cardW = 132, cardH = 330, gap = 8;
};

// An FX button (2.4.4). While MASTER FX (the song's FX) has anything on, every FX button glows in
// MASTER FX's colour around its edges, so it's clear that more than this riff's FX are playing.
class FxButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    bool isFx4All = false;    // a tab beside the others: MASTER FX (or RIFF FX)
    juce::Colour tabColour = Theme::fx4all;   // its colour when it's on (on the OG theme)
    bool layerFxOn = false;   // a layer's FX button: its riff's RIFF FX is on (set by the lanes)
    bool masterRing = true;   // glows while MASTER FX is on (not the PLUGINS key)
    enum class Drawer { none, closed, open } drawer = Drawer::none;   // a key that opens a drawer under the lane: a small arrow

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float rad = Theme::corner (Theme::modern() ? 7.0f : 3.0f, r.getHeight());
        if (isFx4All)
        {   // a tab: its light at the right like the other tabs' (off: unlit; on: in its colour, or the colour
            // that reads on its filled key in the flat themes). "lamp" keeps the words clear of it.
            const bool on = getToggleState();
            getProperties().set ("lamp", true);
            getProperties().set ("engaged", on);
            getProperties().set ("engagedColour", (juce::int64) (Theme::modern() ? Theme::textOn (tabColour) : tabColour).getARGB());
        }
        if (isFx4All && ! Theme::modern()) paintOgTab (g, over, down);
        else juce::TextButton::paintButton (g, over, down);
        if (isFx4All && Theme::modern())
        {
            const auto t = getLocalBounds().toFloat().reduced (0.5f);
            if (getToggleState())
            {   // on its filled key: a plain dot in the colour that reads there (a halo of it only smudges)
                g.setColour (Theme::textOn (tabColour));
                g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre ({ t.getRight() - 12, t.getCentreY() }));
            }
            else RFLook::tabLight (g, *this, t);
        }
        if (drawer != Drawer::none)
        {
            const auto c = juce::Point<float> (r.getRight() - 8.0f, r.getCentreY());
            juce::Path p;
            if (drawer == Drawer::open) p.addTriangle (c.x - 4.0f, c.y - 2.5f, c.x + 4.0f, c.y - 2.5f, c.x, c.y + 3.0f);
            else p.addTriangle (c.x - 2.5f, c.y - 4.0f, c.x - 2.5f, c.y + 4.0f, c.x + 3.0f, c.y);
            g.setColour (findColour (getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId));
            g.fillPath (p);
        }

        if (layerFxOn)
        {   // RIFF FX: a cyan bar along the bottom and a corner lamp, inside the button
            auto bar = r.reduced (juce::jmax (4.0f, rad), 0).withTop (r.getBottom() - 3.5f).withBottom (r.getBottom() - 1.0f);
            g.setColour (Theme::layerFx.withAlpha (0.35f)); g.fillRoundedRectangle (bar.expanded (1.5f), 2.0f);
            g.setColour (Theme::layerFx); g.fillRoundedRectangle (bar, 1.5f);
            auto dot = juce::Rectangle<float> (5, 5).withCentre ({ r.getX() + 5.5f, r.getY() + 5.5f });
            g.setColour (Theme::layerFx.withAlpha (0.35f)); g.fillEllipse (dot.expanded (2.0f));
            g.setColour (Theme::layerFx); g.fillEllipse (dot);
        }
        if (Theme::fx4allOn && masterRing)
        {   // MASTER FX: a bold, hot-orange ring around the outside
            g.setColour (Theme::fx4all.withAlpha (0.25f)); g.drawRoundedRectangle (r.expanded (0.5f), rad + 0.5f, 3.0f);
            g.setColour (Theme::fx4all); g.drawRoundedRectangle (r.reduced (0.5f), juce::jmax (0.0f, rad - 0.5f), 2.2f);
        }
    }

private:
    // On the OG theme MASTER FX is drawn like the tabs beside it; it lights up in its colour when on
    void paintOgTab (juce::Graphics& g, bool over, bool down)
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float tr = Theme::corner (3.0f, r.getHeight());
        const bool on = getToggleState();
        g.setGradientFill (juce::ColourGradient (over || down ? juce::Colour (0xff3d3e46) : juce::Colour (0xff35363d), 0, r.getY(),
                                                 juce::Colour (0xff222328), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, tr);
        if (on)
        {
            g.setGradientFill (juce::ColourGradient (tabColour.withAlpha (0.38f), 0, r.getY(), tabColour.withAlpha (0.12f), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, tr);
        }
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, tr, 1);
        g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRect (r.reduced (2, 1).withHeight (1));
        if (on) { g.setColour (tabColour); g.fillRoundedRectangle (r.withTop (r.getBottom() - 5).reduced (4, 1), 1.5f); }
        g.setColour (on ? juce::Colours::white : juce::Colour (0xffd9d4c7));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (getButtonText(), r.reduced (4, 0).withTrimmedRight (14.0f), juce::Justification::centred);
        RFLook::tabLight (g, *this, r);   // the LED the other tabs have: unlit while off, in its colour while on
    }
};
