// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// The window background behind the panels: one of the animated scenes (snow, fire, rain,
// a lightning storm, cherry petals, autumn leaves, the Earth seen from the Moon, a neon city,
// a starry sky with meteors) or, for the still themes with glass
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
    enum class Kind { none, backdrop, snow, fire, rain, storm, petals, leaves, moon, city, meteors, aurora, synthwave };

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
    // Test aid: start a meteor shower now.
    void meteorShowerForTesting() { nextShower = 0.0f; for (int i = 0; i < 18; ++i) step (1.0f / 30.0f); }
    int numMeteors() const { return (int) meteors.size(); }
    juce::Image stripForTesting() const { return strip; }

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

    // the sky scenes (moon, city, meteors)
    struct Star { float x = 0, y = 0, size = 1, phase = 0, freq = 1, bright = 1; int tint = 0; };
    struct Meteor { float x = 0, y = 0, vx = 0, vy = 0, age = 0, life = 1, len = 100, bright = 1; };
    struct Car { float x = 0, y = 0, vx = 0, size = 3, depth = 0; int tint = 0; };
    struct Light { juce::Rectangle<float> r; float phase = 0, freq = 1, timer = 0; int tint = 0, type = 0; bool on = true; };
    struct Blob { float lon = 0, lat = 0, size = 0.2f, stretch = 1; int tint = 0; bool cloud = false; };
    void buildSky();
    void buildMoonScene();
    void buildCityScene();
    void buildHills();
    void buildLakeScene();
    void buildSynthScene();
    bool isSky() const { return kind == Kind::moon || kind == Kind::city || kind == Kind::meteors || kind == Kind::aurora || kind == Kind::synthwave; }
    void addAurora (bool frosted);
    void drawSun (juce::Graphics&);
    void drawGrid (juce::Graphics&);
    juce::Colour synthSky (float y) const;
    void makeStars (int count, float maxY, float sizeBias);
    void spawnMeteor (bool inShower);
    void spawnCar (Car&, bool anywhere);
    void paintSky (juce::Graphics&, bool frosted);
    void drawStars (juce::Graphics&);
    void drawMeteors (juce::Graphics&);
    void drawEarth (juce::Graphics&);
    void drawCityLife (juce::Graphics&);

    std::vector<Star> stars;
    std::vector<Meteor> meteors;
    std::vector<Car> cars;
    std::vector<Light> lights;
    std::vector<Blob> earthBlobs;
    std::vector<P> haze;                  // big soft blobs: nebula, milky way, city glow
    juce::Image strip;                    // the still foreground (ground, skyline, hills)
    float stripY = 0, lakeY = 0, horizonY = 0, sunR = 0;
    juce::Point<float> sunC;
    juce::Point<float> earthC;
    float earthR = 100, earthRot = 0, cloudRot = 0, starDrift = 0;
    float nextMeteor = 3.0f, nextShower = 12.0f, showerClock = 0, showerAngle = 0.6f;
    int showerLeft = 0;
    P satellite;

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
    std::vector<float> acc, skyBase;
    bool skyBaseFrosted = false;
    juce::Path petalPath, maplePath, ovalLeafPath;
};
