// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// The window background behind the panels: one of the animated scenes (snow, fire, rain,
// a lightning storm, cherry petals, autumn leaves) or, for the still themes with glass
// panels, a soft backdrop of the theme's colours.
//
// Soft light (backgrounds, glows, mist, ripples) is added into a small float buffer and
// scaled up - cheap, and additive is how light actually mixes. Small crisp things (flakes,
// raindrops, petals, leaves, lightning cores) are drawn at full size on top. With frosted
// panels only the soft, blurred layer is drawn.
// =====================================================================================
class Ambient
{
public:
    enum class Kind { none, backdrop, snow, fire, rain, storm, petals, leaves };

    struct Colours { juce::Colour bg, accent, accent2, extra; };

    void setKind (Kind k, const Colours& c);
    Kind getKind() const { return kind; }
    bool isAnimated() const { return kind != Kind::none && kind != Kind::backdrop; }

    void setSize (int w, int h);
    void step (float seconds);
    void paint (juce::Graphics&, bool frosted);

    // Moves the scene on so a still capture looks like a running one.
    void warmUp (float seconds) { for (float t = 0; t < seconds; t += 1.0f / 30.0f) step (1.0f / 30.0f); }
    // Test aid: start a lightning strike now.
    void strikeForTesting() { nextStrike = 0.0f; step (1.0f / 30.0f); step (1.0f / 30.0f); }

    static void boxBlur (juce::Image&, int radius, int passes);

private:
    struct P
    {
        float x = 0, y = 0, vx = 0, vy = 0, size = 0, age = 0, life = 1, depth = 0, phase = 0, freq = 0, amp = 0;
        float rot = 0, vrot = 0, flip = 0, vflip = 0;
        int tint = 0, shape = 0;
        bool ember = false;
    };
    struct Ripple { float x = 0, y = 0, age = 0, life = 1, maxR = 20; };
    struct Cloud { float x = 0, y = 0, r = 100, v = 10; };
    struct Bolt { std::vector<std::vector<juce::Point<float>>> lines; float age = 0, life = 0.55f; };

    void renderSoft (bool frosted);
    void drawSharp (juce::Graphics&);
    void drawBackdrop (juce::Graphics&);
    void splat (float cx, float cy, float radius, float r, float g, float b);
    void lineSplat (juce::Point<float> a, juce::Point<float> b, float radius, float r, float g, float bl);
    void ringSplat (float cx, float cy, float radius, float width, float r, float g, float b);
    void spawnSnow (P&, bool anywhere);
    void spawnFlame (P&, bool anywhere);
    void spawnEmber (P&, bool anywhere);
    void spawnDrop (P&, bool anywhere);
    void spawnPetal (P&, bool anywhere);
    void spawnLeaf (P&, bool anywhere);
    void makeBolt();
    float boltBrightness() const;

    Kind kind = Kind::none;
    Colours col;
    int width = 0, height = 0;
    float time = 0;
    std::vector<P> parts;
    std::vector<Ripple> ripples;
    std::vector<Cloud> clouds;
    std::vector<P> bokeh;
    Bolt bolt;
    bool boltActive = false;
    float nextStrike = 1.2f, rippleClock = 0;
    juce::Random rng { 1234 };
    juce::Image lo, backdropCache;
    bool backdropFrosted = false;
    int loW = 0, loH = 0;
    float loScale = 1.0f;
    std::vector<float> acc;
    juce::Path petalPath, maplePath, ovalLeafPath;
};
