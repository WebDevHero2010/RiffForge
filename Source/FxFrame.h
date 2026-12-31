// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Widgets.h"

// 2.4.5: FX FRAME. A light around the layers while the shown riff's RIFF FX (cyan) or MASTER FX (orange)
// is on: only the colours of what is on. With both on, the two colours flow round the edge into each other.
// Styles (LOOK window): Halo (a soft glow), Rails (lines along the top and bottom), Electric (one live wire
// with surges of current running round it) and Patrol (a light circling the edge). Drawn by the main window
// around the LAYERS box, and by the LOOK window's preview.
namespace FxFrame
{
    struct Frame
    {
        Theme::FrameStyle style = Theme::FrameStyle::halo;
        bool riff = false, master = false;   // what is on (and shown)
        float strength = 0.5f;               // 0.1 .. 1 (the LOOK window's 1 .. 10)
        float bright = 1.0f;                 // the pulse: 1 = steady
        double seconds = 0;                  // the animation's clock
        bool any() const { return style != Theme::FrameStyle::off && (riff || master); }
    };

    inline const juce::Colour riffColour { 0xff1fd2ff }, masterColour { 0xffff5a00 };   // (Theme::layerFx and Theme::fx4all)

    // How bright the frame is at this moment: steady, or pulsing. Playing, it flashes on every beat and fades
    // through the beat (beatPhase 0..1); stopped, it breathes slowly.
    inline float pulse (bool on, bool playing, double beatPhase, double seconds)
    {
        if (! on) return 1.0f;
        if (playing) { const float f = 1.0f - (float) beatPhase; return 0.62f + 0.38f * f * f; }
        return 0.78f + 0.22f * (float) std::sin (seconds * juce::MathConstants<double>::twoPi * 0.25);
    }

    // Points every few pixels round a rounded box, each with the way out of the box
    struct Edge
    {
        std::vector<juce::Point<float>> at, out;
        float spacing = 5.0f;
        int size() const { return (int) at.size(); }
    };
    inline Edge edgeOf (juce::Rectangle<float> box, float corner, float spacing)
    {
        Edge e; e.spacing = spacing;
        juce::Path p; p.addRoundedRectangle (box, corner);
        const float len = p.getLength();
        const int n = juce::jmax (8, (int) (len / spacing));
        const auto c = box.getCentre();
        for (int i = 0; i < n; ++i)
        {
            const auto a = p.getPointAlongPath (len * (float) i / (float) n), b = p.getPointAlongPath (len * (float) (i + 1) / (float) n);
            auto d = b - a;
            const float l = juce::jmax (0.001f, d.getDistanceFromOrigin());
            juce::Point<float> o (d.y / l, -d.x / l);
            if ((a + o - c).getDistanceFromOrigin() < (a - c).getDistanceFromOrigin()) o = -o;   // (whichever way the path runs)
            e.at.push_back (a); e.out.push_back (o);
        }
        return e;
    }

    // The colours' fill: one colour, or (both on) cyan and orange on opposite sides, turning slowly round
    inline juce::ColourGradient fillFor (const Frame& f, juce::Rectangle<float> box, float alpha)
    {
        alpha = juce::jlimit (0.0f, 1.0f, alpha);
        if (! (f.riff && f.master))
        {
            const auto c = (f.riff ? riffColour : masterColour).withAlpha (alpha);
            return juce::ColourGradient (c, box.getX(), box.getY(), c, box.getRight(), box.getBottom(), false);
        }
        const auto centre = box.getCentre();
        const double a = f.seconds * 0.35;   // a turn every 18 s
        const float rx = box.getWidth() * 0.5f, ry = box.getHeight() * 0.5f;
        const juce::Point<float> d ((float) std::cos (a) * rx, (float) std::sin (a) * ry);
        return juce::ColourGradient (riffColour.withAlpha (alpha), centre - d, masterColour.withAlpha (alpha), centre + d, false);
    }

    inline void paint (juce::Graphics& g, juce::Rectangle<float> box, float corner, const Frame& f, const Edge* cached = nullptr)
    {
        if (! f.any()) return;
        const float s = juce::jlimit (0.1f, 1.0f, f.strength), level = (0.2f + 1.6f * s) * f.bright;   // 5 of 10: 1.0
        juce::Path edge; edge.addRoundedRectangle (box, corner);
        juce::Graphics::ScopedSaveState keep (g);
        switch (f.style)
        {
            case Theme::FrameStyle::halo:
            {
                const float reach = 4.0f + 12.0f * s;
                for (int w = 6; w >= 1; --w)
                {
                    g.setGradientFill (fillFor (f, box, level * 0.32f / (float) w));
                    g.strokePath (edge, juce::PathStrokeType (reach * (float) w / 6.0f * 2.0f));
                }
                g.setGradientFill (fillFor (f, box, level * 0.9f));
                g.strokePath (edge, juce::PathStrokeType (1.2f));
                break;
            }
            case Theme::FrameStyle::rails:
            {
                const float y[] = { box.getY(), box.getBottom() };
                for (int i = 0; i < 2; ++i)
                {
                    const auto c = f.riff && f.master ? (i == 0 ? riffColour : masterColour) : f.riff ? riffColour : masterColour;
                    const float x0 = box.getX() + corner, x1 = box.getRight() - corner;
                    for (int w = 4; w >= 1; --w)
                    {
                        g.setColour (c.withAlpha (juce::jlimit (0.0f, 1.0f, level * 0.3f / (float) w)));
                        g.drawLine (x0, y[i], x1, y[i], (2.0f + 6.0f * s) * (float) w / 2.0f);
                    }
                    g.setColour (c.withAlpha (juce::jlimit (0.0f, 1.0f, level)));
                    g.drawLine (x0, y[i], x1, y[i], 2.0f);
                    // a brighter spot gliding along each rail, the other way on the bottom
                    const float u = (float) std::fmod (f.seconds * 0.12 + (i ? 0.5 : 0.0), 1.0), x = i ? x1 - u * (x1 - x0) : x0 + u * (x1 - x0);
                    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, level * 0.7f)), x, y[i],
                                                             c.withAlpha (0.0f), x + 60.0f, y[i], true));
                    g.fillRect (juce::Rectangle<float> (x - 60.0f, y[i] - 1.5f, 120.0f, 3.0f));
                }
                break;
            }
            case Theme::FrameStyle::electric:
            {
                const Edge own = cached != nullptr ? Edge() : edgeOf (box, corner, 5.0f);
                const Edge& e = cached != nullptr ? *cached : own;
                const int n = e.size();
                if (n < 8) break;
                // one wire, a little outside the edge, rippling in slow waves that flow along it
                const double t = f.seconds * 11.0;
                juce::Path wire;
                std::vector<juce::Point<float>> pts ((size_t) n);
                for (int k = 0; k < n; ++k)
                {
                    const double off = 2.0 + 0.75 * std::sin (k * 0.35 + t) + 0.45 * std::sin (k * 0.83 - t * 0.69) + 0.2 * std::sin (k * 1.9 + t * 2.0);
                    pts[(size_t) k] = e.at[(size_t) k] + e.out[(size_t) k] * (float) off;
                    if (k == 0) wire.startNewSubPath (pts[0]); else wire.lineTo (pts[(size_t) k]);
                }
                wire.closeSubPath();
                g.setGradientFill (fillFor (f, box, level * 0.3f));
                g.strokePath (wire, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setGradientFill (fillFor (f, box, level));
                g.strokePath (wire, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                // three surges of current running round it
                const int tail = 22;
                for (int sIdx = 0; sIdx < 3; ++sIdx)
                {
                    const int head = (int) std::fmod (f.seconds * 75.0 / e.spacing + sIdx * n / 3.0, (double) n);
                    for (int i = 0; i < tail; ++i)
                    {
                        const int a = ((head - i) % n + n) % n, b = (a + 1) % n;
                        const float fade = std::pow (1.0f - (float) i / (float) tail, 1.5f);
                        g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, fade * level * 0.9f)));
                        g.drawLine ({ pts[(size_t) a], pts[(size_t) b] }, 1.8f);
                    }
                }
                break;
            }
            case Theme::FrameStyle::patrol:
            {
                const Edge own = cached != nullptr ? Edge() : edgeOf (box, corner, 5.0f);
                const Edge& e = cached != nullptr ? *cached : own;
                const int n = e.size();
                if (n < 8) break;
                g.setGradientFill (fillFor (f, box, level * 0.22f));
                g.strokePath (edge, juce::PathStrokeType (1.2f));
                // a light circling the edge (both on: one of each colour, on opposite sides), a lap every 7 s
                const int lights = f.riff && f.master ? 2 : 1, tail = juce::jmax (12, n / 6);
                for (int li = 0; li < lights; ++li)
                {
                    const auto c = lights == 2 ? (li == 0 ? riffColour : masterColour) : f.riff ? riffColour : masterColour;
                    const int head = (int) std::fmod (f.seconds / 7.0 * n + li * n / 2.0, (double) n);
                    for (int i = tail - 1; i >= 0; --i)
                    {
                        const int a = ((head - i) % n + n) % n, b = (a + 1) % n;
                        const float fade = 1.0f - (float) i / (float) tail;
                        g.setColour (c.withAlpha (juce::jlimit (0.0f, 1.0f, fade * fade * level * 0.35f)));
                        g.drawLine ({ e.at[(size_t) a], e.at[(size_t) b] }, 4.0f + 8.0f * s * fade);
                        g.setColour (c.withAlpha (juce::jlimit (0.0f, 1.0f, fade * level)));
                        g.drawLine ({ e.at[(size_t) a], e.at[(size_t) b] }, 2.2f);
                    }
                    const auto p = e.at[(size_t) head];
                    g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, level)));
                    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (p));
                }
                break;
            }
            case Theme::FrameStyle::off: break;
        }
    }

    // How far outside the box the frame can draw (to repaint)
    inline int reach() { return 22; }
}
