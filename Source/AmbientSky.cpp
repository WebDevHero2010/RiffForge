// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// The sky scenes of the animated backgrounds:
//   moon    - "I really want to stay at your house": the Earth turning slowly above the Moon
//   city    - "The Edgerunner": a neon city at night, flying cars, flickering windows, light rain
//   meteors - "Starry Night": a black, starry sky over dark hills, with meteors and the odd shower
//   aurora  - "Northern Lights": green and violet auroras over snowy pines and a frozen lake, light snow
//   synthwave - "Synthwave Sunset": a striped retro sun behind neon-edged mountains, a grid rolling toward you
// Each draws a still foreground strip once per window size (ground, skyline or hills) and
// animates the rest.

#include "Ambient.h"

static constexpr float kPi2 = juce::MathConstants<float>::twoPi;
using C = juce::Colour;

// ------------------------------------------------------------------ building the scene
void Ambient::makeStars (int count, float maxY, float sizeBias)
{
    stars.resize ((size_t) juce::jmax (0, count));
    for (auto& s : stars)
    {
        s.x = rng.nextFloat() * (float) width;
        s.y = std::pow (rng.nextFloat(), 1.15f) * maxY;
        s.size = 0.6f + std::pow (rng.nextFloat(), sizeBias) * 2.3f;
        s.bright = 0.3f + rng.nextFloat() * 0.7f;
        s.freq = 0.2f + rng.nextFloat() * 1.6f;
        s.phase = rng.nextFloat() * kPi2;
        const float t = rng.nextFloat();
        s.tint = t < 0.7f ? 0 : t < 0.88f ? 1 : 2;
    }
}

void Ambient::buildSky()
{
    stars.clear(); meteors.clear(); cars.clear(); lights.clear(); earthBlobs.clear(); haze.clear();
    strip = {};
    skyBase.clear();
    if (width <= 0 || height <= 0) return;
    const int area = width * height;
    if (kind == Kind::moon)
    {
        makeStars (juce::jlimit (160, 650, area / 2600), (float) height * 0.86f, 3.0f);
        buildMoonScene();
    }
    else if (kind == Kind::meteors)
    {
        makeStars (juce::jlimit (200, 900, area / 2000), (float) height * 0.9f, 3.4f);
        // a faint band of the Milky Way, corner to corner
        for (int i = 0; i < 70; ++i)
        {
            P b;
            const float t = rng.nextFloat();
            b.x = (float) width * (-0.05f + 1.1f * t);
            b.y = (float) height * (0.75f - 0.7f * t) + (rng.nextFloat() - 0.5f) * (float) height * 0.16f;
            b.size = (float) juce::jmin (width, height) * (0.05f + rng.nextFloat() * 0.1f);
            b.amp = 0.4f + rng.nextFloat() * 0.6f;
            haze.push_back (b);
        }
        // extra small stars along the band
        const auto n = stars.size();
        stars.resize (n + (size_t) juce::jlimit (60, 300, area / 6000));
        for (size_t i = n; i < stars.size(); ++i)
        {
            auto& s = stars[i];
            const float t = rng.nextFloat();
            s.x = (float) width * t; s.y = (float) height * (0.75f - 0.7f * t) + (rng.nextFloat() - 0.5f) * (float) height * 0.12f;
            s.size = 0.6f + rng.nextFloat() * 0.7f; s.bright = 0.25f + rng.nextFloat() * 0.45f;
            s.freq = 0.3f + rng.nextFloat() * 1.5f; s.phase = rng.nextFloat() * kPi2; s.tint = 1;
        }
        buildHills();
        nextMeteor = 1.5f + rng.nextFloat() * 3.0f;
        nextShower = 9.0f + rng.nextFloat() * 8.0f;
    }
    else if (kind == Kind::aurora)
    {
        makeStars (juce::jlimit (160, 700, area / 2400), (float) height * 0.66f, 3.6f);
        buildLakeScene();
        parts.resize ((size_t) juce::jlimit (30, 140, area / 11000));     // light snow
        for (auto& p : parts) spawnSnow (p, true);
    }
    else if (kind == Kind::synthwave)
    {
        makeStars (juce::jlimit (60, 260, area / 6000), (float) height * 0.42f, 4.0f);
        buildSynthScene();
    }
    else if (kind == Kind::city)
    {
        makeStars (juce::jlimit (20, 70, area / 25000), (float) height * 0.3f, 4.0f);
        for (auto& s : stars) s.bright *= 0.45f;          // the city washes most of them out
        buildCityScene();
        cars.resize ((size_t) juce::jlimit (7, 18, width / 110));
        for (auto& c : cars) spawnCar (c, true);
        parts.resize ((size_t) juce::jlimit (60, 260, area / 9000));
        for (auto& p : parts) spawnDrop (p, true);
    }
}

void Ambient::buildMoonScene()
{
    const float w = (float) width, h = (float) height;
    earthR = juce::jmin (w, h) * 0.165f;
    earthC = { w * 0.70f, h * 0.33f };

    // continents and clouds, as patches on a globe (longitude, latitude)
    const int groups = 5;
    for (int gi = 0; gi < groups; ++gi)
    {
        const float lon0 = (float) gi / groups * kPi2 + rng.nextFloat() * 0.6f, lat0 = (rng.nextFloat() - 0.5f) * 1.6f;
        const int tint = rng.nextInt (3);
        for (int i = 0; i < 11; ++i)
            earthBlobs.push_back ({ lon0 + (rng.nextFloat() - 0.5f) * 1.0f, juce::jlimit (-1.3f, 1.3f, lat0 + (rng.nextFloat() - 0.5f) * 0.8f),
                                    0.06f + rng.nextFloat() * 0.13f, 0.8f + rng.nextFloat() * 0.9f, (i % 4 == 0) ? (tint + 1) % 3 : tint, false });
    }
    for (int i = 0; i < 26; ++i)
        earthBlobs.push_back ({ rng.nextFloat() * kPi2, (rng.nextFloat() - 0.5f) * 2.2f, 0.06f + rng.nextFloat() * 0.13f,
                                2.0f + rng.nextFloat() * 2.0f, 0, true });

    // nebula clouds far behind
    for (int i = 0; i < 6; ++i)
    {
        P b; b.x = rng.nextFloat() * w; b.y = rng.nextFloat() * h * 0.7f;
        b.size = juce::jmin (w, h) * (0.18f + rng.nextFloat() * 0.25f); b.amp = 0.5f + rng.nextFloat() * 0.5f; b.tint = rng.nextInt (2);
        haze.push_back (b);
    }

    // the lunar ground: a gently curved horizon, craters getting bigger towards us
    stripY = h * 0.74f;
    const int sh = juce::jmax (1, height - (int) stripY);
    strip = juce::Image (juce::Image::ARGB, width, sh, true);
    {
        juce::Graphics g (strip);
        auto horizon = [w, h] (float x) { const float u = (x - w * 0.5f) / (w * 0.5f); return h * 0.06f + u * u * h * 0.045f; };
        juce::Path ground;
        ground.startNewSubPath (0, horizon (0));
        for (float x = 0; x <= w + 8; x += 8) ground.lineTo (x, horizon (x));
        ground.lineTo (w + 8, (float) sh); ground.lineTo (0, (float) sh); ground.closeSubPath();
        g.setGradientFill (juce::ColourGradient (C (0xff6b5a70), 0, h * 0.05f, C (0xff120d18), 0, (float) sh, false));
        g.fillPath (ground);
        // earthshine on the near ground, a lilac sheen on the right
        g.setGradientFill (juce::ColourGradient (C (0xffe1c4eb).withAlpha (0.16f), w * 0.72f, h * 0.05f, C (0xffe1c4eb).withAlpha (0.0f), w * 0.2f, (float) sh, true));
        g.fillPath (ground);
        // craters
        for (int i = 0; i < 26; ++i)
        {
            const float x = rng.nextFloat() * w;
            const float d = std::pow (rng.nextFloat(), 0.8f);                     // 0 = far, 1 = near
            const float y = horizon (x) + 6.0f + d * ((float) sh - horizon (x) - 10.0f);
            const float r = (4.0f + d * 46.0f) * (0.6f + rng.nextFloat() * 0.6f);
            const juce::Rectangle<float> e (x - r, y - r * 0.28f, r * 2.0f, r * 0.56f);
            g.setColour (C (0xff120c17).withAlpha (0.55f)); g.fillEllipse (e);
            g.setColour (C (0xffb7a3be).withAlpha (0.35f));
            juce::Path rim; rim.addCentredArc (e.getCentreX(), e.getCentreY(), r, r * 0.28f, 0, juce::MathConstants<float>::pi * 0.55f,
                                               juce::MathConstants<float>::pi * 1.45f, true);
            g.strokePath (rim, juce::PathStrokeType (1.0f + d * 1.5f));
        }
        // a lit rim along the horizon
        juce::Path edge; edge.startNewSubPath (0, horizon (0));
        for (float x = 0; x <= w + 8; x += 8) edge.lineTo (x, horizon (x));
        g.setColour (C (0xffe1c4eb).withAlpha (0.35f));
        g.strokePath (edge, juce::PathStrokeType (1.2f));
    }
    satellite = {};
    satellite.age = 4.0f;            // first pass a few seconds in
}

void Ambient::buildHills()
{
    const float w = (float) width, h = (float) height;
    stripY = h * 0.76f;
    const int sh = juce::jmax (1, height - (int) stripY);
    strip = juce::Image (juce::Image::ARGB, width, sh, true);
    juce::Graphics g (strip);
    const float p1 = rng.nextFloat() * kPi2, p2 = rng.nextFloat() * kPi2, p3 = rng.nextFloat() * kPi2;
    auto ridge = [&] (float x, float base, float a)
    {
        return base - a * (0.55f * std::sin (x / w * 5.1f + p1) + 0.3f * std::sin (x / w * 11.3f + p2) + 0.15f * std::sin (x / w * 23.0f + p3));
    };
    for (int layer = 0; layer < 2; ++layer)
    {
        const float base = (float) sh * (layer == 0 ? 0.42f : 0.68f), amp = (float) sh * (layer == 0 ? 0.32f : 0.22f);
        juce::Path hill; hill.startNewSubPath (0, (float) sh);
        std::vector<juce::Point<float>> top;
        for (float x = 0; x <= w + 6; x += 6) { const float y = ridge (x + layer * 400.0f, base, amp); hill.lineTo (x, y); top.push_back ({ x, y }); }
        hill.lineTo (w + 6, (float) sh); hill.closeSubPath();
        g.setColour (layer == 0 ? C (0xff0a1224) : C (0xff03060c));
        g.fillPath (hill);
        if (layer == 0)
        {   // starlight catching the far ridge
            juce::Path edge; edge.startNewSubPath (top[0]);
            for (auto& q : top) edge.lineTo (q);
            g.setColour (C (0xff3a506b).withAlpha (0.55f));
            g.strokePath (edge, juce::PathStrokeType (1.0f));
        }
        else
        {   // pines along the near ridge
            for (size_t i = 2; i < top.size(); i += 2)
            {
                if (rng.nextFloat() > 0.32f) continue;
                const auto at = top[i];
                const float th = (float) sh * (0.1f + rng.nextFloat() * 0.22f), tw = th * 0.36f;
                juce::Path tree;
                for (int k = 0; k < 3; ++k)
                {
                    const float y0 = at.y - th * (0.35f + 0.3f * k), wk = tw * (1.0f - 0.25f * k);
                    tree.addTriangle (at.x - wk, y0 + th * 0.38f, at.x + wk, y0 + th * 0.38f, at.x, y0 - th * 0.05f);
                }
                tree.addRectangle (at.x - 1.0f, at.y - th * 0.1f, 2.0f, th * 0.2f);
                g.fillPath (tree);
            }
        }
    }
}

void Ambient::buildLakeScene()
{
    // Northern Lights: a far shore of pines on snow, then the frozen lake. The lake is see-through
    // so the auroras' reflection (in the soft layer) shows in it.
    const float w = (float) width, h = (float) height;
    stripY = h * 0.66f;
    const int sh = juce::jmax (1, height - (int) stripY);
    lakeY = stripY + (float) sh * 0.42f;
    const float shore = lakeY - stripY;
    strip = juce::Image (juce::Image::ARGB, width, sh, true);
    juce::Graphics g (strip);
    auto pine = [&g] (float x, float base, float th)
    {
        const float tw = th * 0.3f;
        juce::Path tree;
        for (int k = 0; k < 4; ++k)
        {
            const float y0 = base - th * (0.28f + 0.22f * (float) k), wk = tw * (1.0f - 0.2f * (float) k);
            tree.addTriangle (x - wk, y0 + th * 0.3f, x + wk, y0 + th * 0.3f, x, y0 - th * 0.06f);
        }
        tree.addRectangle (x - 1.0f, base - th * 0.08f, 2.0f, th * 0.1f);
        g.fillPath (tree);
    };
    // far row (lit a little by the sky), then the near row
    g.setColour (C (0xff0d1b29));
    for (float x = -8.0f; x < w + 10.0f; x += 7.0f + rng.nextFloat() * 12.0f)
        pine (x, shore - 1.0f, shore * (0.35f + rng.nextFloat() * 0.35f));
    g.setColour (C (0xff04090f));
    for (float x = -8.0f; x < w + 10.0f; x += 10.0f + rng.nextFloat() * 22.0f)
        if (rng.nextFloat() < 0.75f) pine (x, shore + 1.0f, shore * (0.5f + rng.nextFloat() * 0.48f));
    // snow along the shore
    g.setColour (C (0xff1d3142));
    g.fillRect (0.0f, shore - 1.0f, w, 3.0f);
    g.setColour (C (0xff3c5a6e).withAlpha (0.7f));
    g.fillRect (0.0f, shore - 1.0f, w, 1.0f);
    // the lake: dark ice, see-through, with faint streaks
    juce::ColourGradient ice (C (0xff07131f).withAlpha (0.62f), 0.0f, shore + 2.0f, C (0xff030810).withAlpha (0.9f), 0.0f, (float) sh, false);
    g.setGradientFill (ice);
    g.fillRect (0.0f, shore + 2.0f, w, (float) sh - shore - 2.0f);
    for (int i = 0; i < 9; ++i)
    {
        const float y = shore + 6.0f + ((float) sh - shore - 8.0f) * (float) i / 9.0f + rng.nextFloat() * 4.0f;
        const float x0 = rng.nextFloat() * w * 0.6f, len = w * (0.15f + rng.nextFloat() * 0.4f);
        g.setColour (C (0xffb8e0ff).withAlpha (0.04f + rng.nextFloat() * 0.05f));
        g.fillRect (x0, y, len, 1.0f);
    }
}

void Ambient::buildSynthScene()
{
    // Synthwave Sunset: mountains with neon edges on the horizon, and the ground the grid runs over
    const float w = (float) width, h = (float) height;
    horizonY = h * 0.62f;
    sunR = juce::jmin (w, h) * 0.2f;
    sunC = { w * 0.5f, horizonY - sunR * 0.55f };
    const float mh = h * 0.2f;
    stripY = horizonY - mh;
    const int sh = juce::jmax (1, height - (int) stripY);
    strip = juce::Image (juce::Image::ARGB, width, sh, true);
    juce::Graphics g (strip);
    // ridge: peaks either side, low in the middle so the sun shows
    std::vector<juce::Point<float>> ridge;
    for (float x = 0; x <= w + 1.0f; x += w / 16.0f)
    {
        const float mid = std::abs (x / w - 0.5f) * 2.0f;               // 0 in the middle, 1 at the edges
        const float hgt = mh * (0.12f + 0.75f * std::pow (mid, 0.8f)) * (0.55f + rng.nextFloat() * 0.45f);
        ridge.push_back ({ x, mh - hgt });
    }
    juce::Path m; m.startNewSubPath (0.0f, mh);
    for (auto& q : ridge) m.lineTo (q);
    m.lineTo (w + 1.0f, mh); m.closeSubPath();
    g.setColour (C (0xff1c0333));
    g.fillPath (m);
    juce::Path edge; edge.startNewSubPath (ridge[0]);
    for (auto& q : ridge) edge.lineTo (q);
    g.setColour (C (0xff2ee6ff).withAlpha (0.25f));
    g.strokePath (edge, juce::PathStrokeType (4.0f, juce::PathStrokeType::mitered));
    g.setColour (C (0xff2ee6ff).withAlpha (0.75f));
    g.strokePath (edge, juce::PathStrokeType (1.4f, juce::PathStrokeType::mitered));
    // the ground below the horizon
    juce::ColourGradient ground (C (0xff2a0045), 0.0f, mh, C (0xff06000e), 0.0f, (float) sh, false);
    g.setGradientFill (ground);
    g.fillRect (0.0f, mh, w, (float) sh - mh);
    g.setColour (C (0xff2ee6ff).withAlpha (0.35f));
    g.fillRect (0.0f, mh - 0.5f, w, 1.5f);
}

juce::Colour Ambient::synthSky (float y) const
{
    // deep purple at the top, magenta, then sunset pink at the horizon
    const float t = juce::jlimit (0.0f, 1.0f, y / juce::jmax (1.0f, horizonY));
    if (t < 0.55f) return C (0xff10012a).interpolatedWith (C (0xff4a0a5e), t / 0.55f);
    return C (0xff4a0a5e).interpolatedWith (C (0xffff4f8b), (t - 0.55f) / 0.45f);
}

void Ambient::addAurora (bool frosted)
{
    // Curtains of light: for each column, a band that fades in from above, peaks at its lower edge and
    // drops off fast below, waving slowly. The lake below mirrors it, dimmer.
    struct Band { float r, g, b, y, a, f; };
    static const Band bands[] = { { 0.24f, 1.0f, 0.6f, 0.25f, 0.85f, 0.9f }, { 0.35f, 0.78f, 1.0f, 0.33f, 0.4f, 1.3f }, { 0.72f, 0.38f, 1.0f, 0.19f, 0.5f, 0.7f } };
    const float s = loScale, h = (float) height;
    const float boost = frosted ? 1.2f : 1.0f;
    const int lake = (int) (lakeY * s);
    for (const auto& b : bands)
        for (int x = 0; x < loW; ++x)
        {
            const float X = (float) x / s;
            const float wave = std::sin (X * 0.008f * 480.0f / h + time * b.f) * h * 0.07f + std::sin (X * 0.021f * 480.0f / h - time * b.f * 1.7f) * h * 0.03f;
            const float lower = (b.y * h + wave) * s;
            const float len = (h * (0.23f + 0.1f * std::sin (X * 0.013f * 480.0f / h + time))) * s;
            const float inten = b.a * (0.55f + 0.45f * std::sin (X * 0.03f * 480.0f / h + time * 2.2f * b.f)) * 0.75f * boost;
            const int y0 = juce::jmax (0, (int) (lower - len)), y1 = juce::jmin (loH - 1, (int) (lower + 6.0f * s + 2.0f));
            for (int y = y0; y <= y1; ++y)
            {
                const float fy = (float) y;
                const float k = fy <= lower ? std::pow ((fy - (lower - len)) / len, 2.2f) : juce::jmax (0.0f, 1.0f - (fy - lower) / (6.0f * s + 2.0f));
                const float a = inten * k;
                float* px = acc.data() + (size_t) (y * loW + x) * 3;
                px[0] += b.r * a; px[1] += b.g * a; px[2] += b.b * a;
                const int ry = 2 * lake - y;                       // its reflection in the ice
                if (ry > lake && ry < loH)
                {
                    float* rp = acc.data() + (size_t) (ry * loW + x) * 3;
                    rp[0] += b.r * a * 0.3f; rp[1] += b.g * a * 0.3f; rp[2] += b.b * a * 0.3f;
                }
            }
        }
}

void Ambient::buildCityScene()
{
    const float w = (float) width, h = (float) height;
    stripY = h * 0.30f;
    const int sh = juce::jmax (1, height - (int) stripY);
    const float H = (float) sh;
    strip = juce::Image (juce::Image::ARGB, width, sh, true);
    juce::Graphics g (strip);
    const C yellow (0xffe9ce24), teal (0xff4abdb5), blue (0xff258ea7);
    struct Layer { float minH, maxH, minW, maxW, win, lit; juce::uint32 body; float winAlpha; };
    const Layer layers[] = { { 0.25f, 0.62f, 28, 70, 2.0f, 0.22f, 0xff0e2633, 0.35f },
                             { 0.35f, 0.88f, 40, 100, 3.0f, 0.24f, 0xff0a1b25, 0.65f },
                             { 0.18f, 0.55f, 60, 150, 4.0f, 0.18f, 0xff040c12, 0.85f } };
    for (int li = 0; li < 3; ++li)
    {
        const auto& L = layers[li];
        float x = -rng.nextFloat() * 40.0f;
        while (x < w)
        {
            const float bw = L.minW + rng.nextFloat() * (L.maxW - L.minW);
            const float bh = H * (L.minH + rng.nextFloat() * (L.maxH - L.minH));
            const float top = H - bh;
            const juce::Rectangle<float> b (x, top, bw, bh);
            g.setColour (C (L.body));
            g.fillRect (b);
            // a stepped crown on some towers
            if (rng.nextFloat() < 0.35f) g.fillRect (b.getX() + bw * 0.2f, top - bh * 0.06f, bw * 0.6f, bh * 0.06f + 1.0f);
            // a light edge on the side facing the city glow
            g.setColour (blue.withAlpha (li == 2 ? 0.12f : 0.18f));
            g.fillRect (b.getRight() - 1.5f, top, 1.5f, bh);
            // windows
            const float wsz = L.win, gap = wsz * 2.2f;
            for (float wy = top + gap; wy < H - gap; wy += gap)
                for (float wx = b.getX() + gap * 0.7f; wx < b.getRight() - gap * 0.7f; wx += gap)
                {
                    const float r = rng.nextFloat();
                    if (r > L.lit) continue;
                    const auto c = (rng.nextFloat() < 0.6f ? yellow : teal).withAlpha (L.winAlpha * (0.5f + rng.nextFloat() * 0.5f));
                    if (li > 0 && r < L.lit * 0.05f && lights.size() < 90)
                    {   // this one flickers: drawn live instead
                        Light lt; lt.r = { wx, wy + stripY, wsz, wsz * 1.3f }; lt.tint = c == yellow ? 0 : 1; lt.type = 0;
                        lt.timer = rng.nextFloat() * 6.0f; lt.on = rng.nextBool();
                        lights.push_back (lt);
                        continue;
                    }
                    g.setColour (c);
                    g.fillRect (wx, wy, wsz, wsz * 1.3f);
                }
            // antenna with a blinking light
            if (li > 0 && rng.nextFloat() < 0.3f)
            {
                const float ah = 10.0f + rng.nextFloat() * 30.0f, ax = b.getCentreX();
                g.setColour (C (L.body)); g.fillRect (ax - 0.75f, top - ah, 1.5f, ah);
                Light lt; lt.r = { ax - 2.0f, top - ah - 2.0f + stripY, 4.0f, 4.0f }; lt.type = 1; lt.tint = rng.nextFloat() < 0.5f ? 2 : 0;
                lt.phase = rng.nextFloat() * kPi2; lt.freq = 0.5f + rng.nextFloat() * 0.6f;
                lights.push_back (lt);
            }
            // a vertical neon sign
            if (li > 0 && rng.nextFloat() < 0.22f && bh > H * 0.3f)
            {
                const float sw = 6.0f + rng.nextFloat() * 6.0f, shh = bh * (0.18f + rng.nextFloat() * 0.25f);
                Light lt; lt.r = { rng.nextBool() ? b.getX() - sw * 0.3f : b.getRight() - sw * 0.7f, top + bh * 0.12f + stripY, sw, shh };
                lt.type = 2; lt.tint = rng.nextInt (3); lt.phase = rng.nextFloat() * kPi2; lt.freq = 0.15f + rng.nextFloat() * 0.3f;
                lights.push_back (lt);
            }
            x += bw + (li == 2 ? rng.nextFloat() * 30.0f : rng.nextFloat() * 8.0f - 2.0f);
        }
        // haze between the layers
        g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.0f), 0, H * 0.3f, blue.withAlpha (li == 2 ? 0.10f : 0.16f), 0, H, false));
        g.fillRect (0.0f, 0.0f, w, H);
    }
    // city glow on the clouds
    for (int i = 0; i < 7; ++i)
    {
        P b; b.x = rng.nextFloat() * w; b.y = h * (0.25f + rng.nextFloat() * 0.25f);
        b.size = juce::jmin (w, h) * (0.2f + rng.nextFloat() * 0.25f); b.amp = 0.5f + rng.nextFloat() * 0.5f; b.tint = rng.nextInt (3);
        haze.push_back (b);
    }
}

// ------------------------------------------------------------------ moving things
void Ambient::spawnCar (Car& c, bool anywhere)
{
    c = {};
    c.depth = rng.nextFloat();
    c.size = 2.0f + c.depth * 4.0f;
    const float dir = rng.nextBool() ? 1.0f : -1.0f;
    c.vx = dir * (60.0f + c.depth * 200.0f + rng.nextFloat() * 40.0f);
    const int lane = rng.nextInt (4);
    c.y = (float) height * (0.18f + 0.09f * (float) lane) + (rng.nextFloat() - 0.5f) * 10.0f + c.depth * (float) height * 0.08f;
    c.tint = rng.nextInt (3);
    c.x = anywhere ? rng.nextFloat() * (float) width : (dir > 0 ? -40.0f - rng.nextFloat() * 200.0f : (float) width + 40.0f + rng.nextFloat() * 200.0f);
}

void Ambient::spawnMeteor (bool inShower)
{
    Meteor m;
    const float a = inShower ? showerAngle + (rng.nextFloat() - 0.5f) * 0.18f
                             : (rng.nextBool() ? 1.0f : -1.0f) * (0.35f + rng.nextFloat() * 0.6f);
    const float speed = 650.0f + rng.nextFloat() * 750.0f;
    // angle measured from straight down; positive heads right
    m.vx = std::sin (a) * speed; m.vy = std::cos (a) * speed * 0.55f + speed * 0.25f;
    m.x = (float) width * (0.1f + rng.nextFloat() * 0.8f);
    m.y = (float) height * (0.02f + rng.nextFloat() * 0.45f);
    m.life = 0.45f + rng.nextFloat() * 0.6f;
    m.len = 90.0f + rng.nextFloat() * 200.0f;
    m.bright = 0.55f + rng.nextFloat() * 0.45f;
    meteors.push_back (m);
}

// ------------------------------------------------------------------ drawing
void Ambient::drawStars (juce::Graphics& g)
{
    const bool still = kind == Kind::moon;        // no air on the Moon: the stars don't twinkle
    for (auto& s : stars)
    {
        const float tw = still ? 0.92f + 0.08f * std::sin (time * 0.2f + s.phase) : 0.6f + 0.4f * std::sin (time * s.freq * kPi2 + s.phase);
        const float a = juce::jlimit (0.0f, 1.0f, s.bright * tw);
        const C c = s.tint == 0 ? C (0xffffffff) : s.tint == 1 ? C (0xffcfe0ff) : C (0xffffe3c4);
        const float x = std::fmod (s.x + starDrift + (float) width * 4.0f, (float) width), y = s.y;
        if (s.size < 1.3f) { g.setColour (c.withAlpha (a * 0.85f)); g.fillRect (x, y, 1.0f, 1.0f); continue; }
        if (s.size > 2.3f)
        {   // the brightest get a soft halo and a little glint
            g.setColour (c.withAlpha (a * 0.12f)); g.fillEllipse (x - s.size * 2.0f, y - s.size * 2.0f, s.size * 4.0f, s.size * 4.0f);
            g.setColour (c.withAlpha (a * 0.35f));
            g.fillRect (x - s.size * 2.2f, y - 0.4f, s.size * 4.4f, 0.8f);
            g.fillRect (x - 0.4f, y - s.size * 2.2f, 0.8f, s.size * 4.4f);
        }
        g.setColour (c.withAlpha (a));
        g.fillEllipse (x - s.size * 0.5f, y - s.size * 0.5f, s.size, s.size);
    }
}

void Ambient::drawMeteors (juce::Graphics& g)
{
    for (auto& m : meteors)
    {
        const float t = m.age / m.life;
        const float env = juce::jmin (1.0f, t / 0.12f) * (1.0f - std::pow (t, 2.0f)) * m.bright;
        if (env <= 0.01f) continue;
        const juce::Point<float> head (m.x, m.y);
        const auto dir = juce::Point<float> (m.vx, m.vy) / std::hypot (m.vx, m.vy);
        const auto tail = head - dir * m.len * juce::jmin (1.0f, t * 3.0f);
        juce::ColourGradient grad (C (0xfff2fbff).withAlpha (env), head.x, head.y, C (0xff5bc0be).withAlpha (0.0f), tail.x, tail.y, false);
        grad.addColour (0.25, C (0xffaee8ea).withAlpha (env * 0.6f));
        g.setGradientFill (grad);
        juce::Path p; p.startNewSubPath (tail); p.lineTo (head);
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (C (0xffffffff).withAlpha (env));
        g.fillEllipse (head.x - 1.6f, head.y - 1.6f, 3.2f, 3.2f);
    }
}

void Ambient::drawEarth (juce::Graphics& g)
{
    const auto disc = juce::Rectangle<float> (earthR * 2.0f, earthR * 2.0f).withCentre (earthC);
    // oceans
    g.setGradientFill (juce::ColourGradient (C (0xff3a2be0), earthC.x + earthR * 0.35f, earthC.y - earthR * 0.3f,
                                             C (0xff0c0560), earthC.x - earthR, earthC.y + earthR * 0.6f, true));
    g.fillEllipse (disc);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addEllipse (disc);
        g.reduceClipRegion (clip);
        static const juce::uint32 land[] = { 0xff952dab, 0xffb16fc6, 0xff726074 };
        for (auto& b : earthBlobs)
        {
            const float d = b.lon - (b.cloud ? cloudRot : earthRot);
            const float facing = std::cos (d);
            if (facing < -0.1f) continue;                       // round the back of the globe
            const float x = earthC.x + earthR * std::cos (b.lat) * std::sin (d);
            const float y = earthC.y - earthR * std::sin (b.lat) * 0.95f;
            const float fw = juce::jmax (0.12f, facing) * std::cos (b.lat * 0.8f);
            const float rw = earthR * b.size * b.stretch * fw, rh = earthR * b.size * (b.cloud ? 0.45f : 0.9f);
            const float a = juce::jlimit (0.0f, 1.0f, (facing + 0.1f) * 2.0f);
            g.setColour (b.cloud ? C (0xffe1c4eb).withAlpha (0.55f * a) : C (land[b.tint % 3]).withAlpha (0.85f * a));
            g.fillEllipse (x - rw, y - rh, rw * 2.0f, rh * 2.0f);
        }
        // the globe darkens towards its edge
        g.setGradientFill (juce::ColourGradient (C (0xff05021a).withAlpha (0.0f), earthC.x + earthR * 0.2f, earthC.y - earthR * 0.15f,
                                                 C (0xff05021a).withAlpha (0.55f), earthC.x + earthR * 1.2f, earthC.y - earthR * 0.15f, true));
        g.fillEllipse (disc);
        // night side on the left, a soft sun glint on the right
        g.setGradientFill (juce::ColourGradient (C (0xff05021a).withAlpha (0.82f), disc.getX(), earthC.y,
                                                 C (0xff05021a).withAlpha (0.0f), earthC.x + earthR * 0.15f, earthC.y, false));
        g.fillEllipse (disc);
        g.setGradientFill (juce::ColourGradient (C (0xffffffff).withAlpha (0.18f), earthC.x + earthR * 0.45f, earthC.y - earthR * 0.35f,
                                                 C (0xffffffff).withAlpha (0.0f), earthC.x + earthR * 0.95f, earthC.y - earthR * 0.35f, true));
        g.fillEllipse (disc);
    }
    // thin atmosphere
    g.setColour (C (0xffe1c4eb).withAlpha (0.55f));
    g.drawEllipse (disc.expanded (0.5f), 1.6f);
    g.setColour (C (0xffb16fc6).withAlpha (0.25f));
    g.drawEllipse (disc.expanded (2.5f), 3.0f);
}

void Ambient::drawCityLife (juce::Graphics& g)
{
    const C yellow (0xffe9ce24), teal (0xff4abdb5), pink (0xffff4f8b);
    auto tintOf = [&] (int t) { return t == 0 ? yellow : t == 1 ? teal : pink; };
    for (auto& l : lights)
    {
        if (l.type == 0)
        {   // a window going on and off
            if (! l.on) continue;
            g.setColour (tintOf (l.tint).withAlpha (0.8f));
            g.fillRect (l.r);
        }
        else if (l.type == 1)
        {   // antenna beacon
            const float a = std::pow (juce::jmax (0.0f, std::sin (time * l.freq * kPi2 + l.phase)), 6.0f);
            const auto c = l.tint == 2 ? pink : yellow;
            g.setColour (c.withAlpha (a * 0.25f)); g.fillEllipse (l.r.expanded (4.0f));
            g.setColour (c.withAlpha (0.25f + a * 0.75f)); g.fillEllipse (l.r);
        }
        else
        {   // neon sign: buzzes now and then
            const float cyc = std::fmod (time * l.freq + l.phase, 1.0f);
            const bool buzz = cyc > 0.93f && std::sin (time * 60.0f + l.phase) > 0.0f;
            const float a = buzz ? 0.35f : 0.9f;
            const auto c = tintOf (l.tint);
            g.setColour (c.withAlpha (a * 0.10f)); g.fillRoundedRectangle (l.r.expanded (10.0f, 14.0f), 8.0f);
            g.setColour (c.withAlpha (a * 0.22f)); g.fillRoundedRectangle (l.r.expanded (4.0f, 6.0f), 5.0f);
            g.setColour (c.withAlpha (a)); g.drawRoundedRectangle (l.r, 2.5f, 1.6f);
            g.setColour (c.withAlpha (a * 0.55f));
            const int bars = juce::jmax (2, (int) (l.r.getHeight() / 12.0f));
            for (int i = 0; i < bars; ++i)
                g.fillRect (l.r.getX() + 2.0f, l.r.getY() + 4.0f + (float) i * (l.r.getHeight() - 8.0f) / (float) bars, l.r.getWidth() - 4.0f, 2.0f);
        }
    }
    // flying cars: a dark body, a light streak behind, head and tail lights
    for (auto& c : cars)
    {
        const float dir = c.vx > 0 ? 1.0f : -1.0f, len = c.size * 3.2f;
        const auto body = juce::Rectangle<float> (len, c.size).withCentre ({ c.x, c.y });
        const auto trail = tintOf (c.tint);
        g.setGradientFill (juce::ColourGradient (trail.withAlpha (0.45f * (0.4f + c.depth * 0.6f)), c.x - dir * len * 0.5f, c.y,
                                                 trail.withAlpha (0.0f), c.x - dir * (len * 0.5f + 40.0f + c.depth * 80.0f), c.y, false));
        g.fillRect (juce::Rectangle<float> (40.0f + c.depth * 80.0f, c.size * 0.35f)
                        .withPosition (dir > 0 ? c.x - len * 0.5f - 40.0f - c.depth * 80.0f : c.x + len * 0.5f, c.y - c.size * 0.17f));
        g.setColour (C (0xff0a1820)); g.fillRoundedRectangle (body, c.size * 0.45f);
        g.setColour (C (0xfffdf6d0).withAlpha (0.95f));
        g.fillEllipse (dir > 0 ? body.getRight() - c.size * 0.5f : body.getX() - c.size * 0.3f, c.y - c.size * 0.3f, c.size * 0.8f, c.size * 0.6f);
        g.setColour (pink.withAlpha (0.9f));
        g.fillEllipse (dir > 0 ? body.getX() - c.size * 0.2f : body.getRight() - c.size * 0.4f, c.y - c.size * 0.25f, c.size * 0.6f, c.size * 0.5f);
    }
    // light rain
    for (auto& p : parts)
    {
        g.setColour (teal.interpolatedWith (C (0xffffffff), 0.4f).withAlpha (0.10f + 0.22f * p.depth));
        const float k = p.size / p.vy;
        g.drawLine (p.x, p.y, p.x - p.vx * k, p.y - p.size, 0.7f + p.depth * 0.6f);
    }
}

void Ambient::drawSun (juce::Graphics& g)
{
    // a striped sun: the stripes drift down and grow thicker toward the horizon
    juce::Graphics::ScopedSaveState ss (g);
    const float gap = sunR * 0.13f, drift = std::fmod (time * sunR * 0.11f, gap);
    for (int i = 0; i < 8; ++i)
    {
        const float y = sunC.y + sunR * 0.02f + (float) i * gap + drift, th = sunR * (0.012f + 0.011f * (float) i);
        g.excludeClipRegion (juce::Rectangle<float> (sunC.x - sunR - 2.0f, y, sunR * 2.0f + 4.0f, th).getSmallestIntegerContainer());
    }
    juce::Path disc; disc.addEllipse (sunC.x - sunR, sunC.y - sunR, sunR * 2.0f, sunR * 2.0f);
    juce::ColourGradient sun (C (0xffffe66b), 0.0f, sunC.y - sunR, C (0xffff2f7a), 0.0f, sunC.y + sunR, false);
    sun.addColour (0.5, C (0xffff9a3c));
    g.setGradientFill (sun);
    g.fillPath (disc);
}

void Ambient::drawGrid (juce::Graphics& g)
{
    const float w = (float) width, h = (float) height, gh = h - horizonY;
    const C neon (0xffff3bd4);
    auto glowLine = [&] (juce::Line<float> l, float a)
    {
        g.setColour (neon.withAlpha (0.14f * a)); g.drawLine (l, 4.5f);
        g.setColour (neon.withAlpha (0.65f * a)); g.drawLine (l, 1.4f);
    };
    const float topGap = w / 64.0f, bottomGap = w / 6.5f;
    for (int i = -22; i <= 22; ++i)
        glowLine ({ w * 0.5f + (float) i * topGap, horizonY + 1.0f, w * 0.5f + (float) i * bottomGap, h }, 1.0f);
    const float phase = std::fmod (time * 0.9f, 1.0f);
    for (int k = 0; k < 14; ++k)
    {
        const float z = ((float) k + phase) / 14.0f, y = horizonY + gh * z * z;
        glowLine ({ 0.0f, y, w, y }, juce::jmin (1.0f, z * 2.0f));
    }
}

void Ambient::paintSky (juce::Graphics& g, bool frosted)
{
    renderSoft (frosted);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.setOpacity (1.0f);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (lo, 0, 0, width, height, 0, 0, loW, loH);
    }
    if (frosted) return;              // the foreground is already in the blurred soft layer
    drawStars (g);
    if (kind == Kind::meteors) drawMeteors (g);
    if (kind == Kind::synthwave) drawSun (g);
    if (kind == Kind::moon)
    {
        if (satellite.ember)
        {
            const float blink = std::fmod (time, 1.4f) < 0.12f ? 1.0f : 0.55f;
            g.setColour (C (0xffffffff).withAlpha (0.7f * blink));
            g.fillEllipse (satellite.x - 1.2f, satellite.y - 1.2f, 2.4f, 2.4f);
        }
        drawEarth (g);
    }
    g.setOpacity (1.0f);              // drawImage uses the current colour's alpha
    if (strip.isValid()) g.drawImageAt (strip, 0, (int) stripY);
    if (kind == Kind::city) drawCityLife (g);
    if (kind == Kind::synthwave) drawGrid (g);
    if (kind == Kind::aurora)
        for (auto& p : parts)
        {   // light snow, small
            g.setColour (C (0xffffffff).withAlpha (0.3f + 0.55f * p.depth));
            const float d = 1.0f + p.depth * 2.2f;
            g.fillEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d);
        }
}
