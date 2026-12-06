// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// The window background behind the panels: falling snow, a fire, or (for the other flat
// themes with glass panels) a soft still backdrop of the theme's colours. With frosted
// panels the scene is drawn small, blurred and scaled up, which is both the frosted look
// and cheap enough to animate at 30 fps.
// =====================================================================================
class Ambient
{
public:
    enum class Kind { none, backdrop, snow, fire };

    struct Colours { juce::Colour bg, accent, accent2, extra; };

    void setKind (Kind k, const Colours& c);
    Kind getKind() const { return kind; }
    bool isAnimated() const { return kind == Kind::snow || kind == Kind::fire; }

    void setSize (int w, int h);
    void step (float seconds);
    void paint (juce::Graphics&, bool frosted);

    // Moves the scene on by a few seconds so a still capture looks like a running one.
    void warmUp (float seconds) { for (float t = 0; t < seconds; t += 1.0f / 30.0f) step (1.0f / 30.0f); }

    static void boxBlur (juce::Image&, int radius, int passes);

private:
    struct P
    {
        float x = 0, y = 0, vx = 0, vy = 0, size = 0, age = 0, life = 1, depth = 0, phase = 0, freq = 0, amp = 0;
        bool ember = false;
    };
    void renderSoft (bool frosted);                       // background + glows into 'lo' (low resolution)
    void drawSharp (juce::Graphics&);                     // crisp flake / ember centres at full size
    void drawBackdrop (juce::Graphics&);
    void splat (float cx, float cy, float radius, float r, float g, float b);   // additive soft dot, in lo pixels
    void spawnSnow (P&, bool anywhere);
    void spawnFlame (P&, bool anywhere);
    void spawnEmber (P&, bool anywhere);

    Kind kind = Kind::none;
    Colours col;
    int width = 0, height = 0;
    float time = 0;
    std::vector<P> parts;
    juce::Random rng { 1234 };
    juce::Image lo, backdropCache;
    int loW = 0, loH = 0;
    float loScale = 1.0f;                                  // lo pixels per window pixel
    std::vector<float> acc;                                // RGB accumulation buffer for lo
    bool backdropFrosted = false;
};
