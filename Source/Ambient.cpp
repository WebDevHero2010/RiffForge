// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Ambient.h"

static constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

// ------------------------------------------------------------------ set-up
void Ambient::setKind (Kind k, const Colours& c)
{
    kind = k;
    col = c;
    parts.clear(); ripples.clear(); clouds.clear(); bokeh.clear();
    stars.clear(); meteors.clear(); cars.clear(); lights.clear(); earthBlobs.clear(); haze.clear();
    strip = {};
    boltActive = false; nextStrike = 1.2f;
    backdropCache = {};
    if (petalPath.isEmpty())
    {
        // cherry petal: a soft teardrop with the little notch at its tip (unit size, base at the bottom)
        petalPath.startNewSubPath (0.0f, 0.55f);
        petalPath.cubicTo (-0.62f, 0.2f, -0.5f, -0.75f, -0.14f, -0.95f);
        petalPath.lineTo (0.0f, -0.74f);
        petalPath.lineTo (0.14f, -0.95f);
        petalPath.cubicTo (0.5f, -0.75f, 0.62f, 0.2f, 0.0f, 0.55f);
        petalPath.closeSubPath();
        // maple leaf (simplified) with a short stem
        const float m[][2] = { { 0.0f, -1.0f }, { 0.13f, -0.56f }, { 0.46f, -0.72f }, { 0.38f, -0.32f }, { 0.88f, -0.4f }, { 0.63f, -0.06f },
                               { 0.78f, 0.17f }, { 0.33f, 0.11f }, { 0.13f, 0.38f }, { 0.05f, 0.38f }, { 0.04f, 0.8f }, { -0.04f, 0.8f },
                               { -0.05f, 0.38f }, { -0.13f, 0.38f }, { -0.33f, 0.11f }, { -0.78f, 0.17f }, { -0.63f, -0.06f }, { -0.88f, -0.4f },
                               { -0.38f, -0.32f }, { -0.46f, -0.72f }, { -0.13f, -0.56f } };
        maplePath.startNewSubPath (m[0][0], m[0][1]);
        for (size_t i = 1; i < std::size (m); ++i) maplePath.lineTo (m[i][0], m[i][1]);
        maplePath.closeSubPath();
        // plain oval leaf
        ovalLeafPath.startNewSubPath (0.0f, -1.0f);
        ovalLeafPath.cubicTo (0.55f, -0.55f, 0.5f, 0.45f, 0.0f, 0.8f);
        ovalLeafPath.cubicTo (-0.5f, 0.45f, -0.55f, -0.55f, 0.0f, -1.0f);
        ovalLeafPath.closeSubPath();
    }
    const int w = width, h = height;
    width = height = 0;
    setSize (w, h);
}

void Ambient::setSize (int w, int h)
{
    const bool changed = w != width || h != height;
    width = w; height = h;
    if (changed) backdropCache = {};
    if (width <= 0 || height <= 0) return;
    const int area = width * height;
    auto fill = [this] (size_t n, void (Ambient::*spawn) (P&, bool)) { if (parts.size() != n) { parts.resize (n); for (auto& p : parts) (this->*spawn) (p, true); } };
    switch (kind)
    {
        case Kind::snow:   fill ((size_t) juce::jlimit (80, 420, area / 4200), &Ambient::spawnSnow); break;
        case Kind::rain:   fill ((size_t) juce::jlimit (120, 520, area / 3200), &Ambient::spawnDrop); break;
        case Kind::storm:  fill ((size_t) juce::jlimit (60, 260, area / 7000), &Ambient::spawnDrop); break;
        case Kind::petals: fill ((size_t) juce::jlimit (40, 150, area / 12000), &Ambient::spawnPetal); break;
        case Kind::leaves: fill ((size_t) juce::jlimit (22, 70, area / 24000), &Ambient::spawnLeaf); break;
        case Kind::fire:
        {
            const size_t flames = (size_t) juce::jlimit (150, 520, width / 3);
            const size_t embers = (size_t) juce::jlimit (40, 150, width / 11);
            if (parts.size() != flames + embers)
            {
                parts.resize (flames + embers);
                for (size_t i = 0; i < parts.size(); ++i) { if (i < flames) spawnFlame (parts[i], true); else spawnEmber (parts[i], true); }
            }
            break;
        }
        case Kind::moon: case Kind::city: case Kind::meteors: case Kind::aurora: case Kind::synthwave:
            if (changed || stars.empty()) buildSky();
            break;
        case Kind::none: case Kind::backdrop: break;
    }
    if (kind == Kind::storm && clouds.empty())
        for (int i = 0; i < 9; ++i)
            clouds.push_back ({ rng.nextFloat() * (float) width, (float) height * (0.02f + rng.nextFloat() * 0.38f),
                                (float) width * (0.14f + rng.nextFloat() * 0.16f), 5.0f + rng.nextFloat() * 12.0f });
    if ((kind == Kind::petals || kind == Kind::leaves) && bokeh.empty())
        for (int i = 0; i < 8; ++i)
        {
            P b; b.x = rng.nextFloat() * (float) width; b.y = rng.nextFloat() * (float) height;
            b.size = (float) juce::jmin (width, height) * (0.08f + rng.nextFloat() * 0.12f);
            b.vx = (rng.nextFloat() - 0.5f) * 8.0f; b.vy = (rng.nextFloat() - 0.5f) * 5.0f; b.phase = rng.nextFloat() * kTwoPi;
            bokeh.push_back (b);
        }
}

// ------------------------------------------------------------------ particles
void Ambient::spawnSnow (P& p, bool anywhere)
{
    p = {};
    p.depth = std::pow (rng.nextFloat(), 1.6f);             // most flakes far away, a few close
    p.size = 1.4f + p.depth * 4.4f;
    p.vy = 14.0f + p.depth * 52.0f;
    p.vx = 4.0f + p.depth * 10.0f;                           // a light breeze to the right
    p.amp = 3.0f + p.depth * 14.0f;
    p.freq = 0.35f + rng.nextFloat() * 0.8f;
    p.phase = rng.nextFloat() * kTwoPi;
    p.x = rng.nextFloat() * (float) width;
    p.y = anywhere ? rng.nextFloat() * (float) height : -8.0f - rng.nextFloat() * 30.0f;
}

void Ambient::spawnFlame (P& p, bool anywhere)
{
    p = {};
    p.x = rng.nextFloat() * (float) width;
    p.size = 36.0f + rng.nextFloat() * 80.0f;
    p.vy = -(70.0f + rng.nextFloat() * 170.0f);
    p.vx = (rng.nextFloat() - 0.5f) * 22.0f;
    p.life = 1.1f + rng.nextFloat() * 2.0f;
    p.phase = rng.nextFloat() * kTwoPi;
    p.y = (float) height + 12.0f + rng.nextFloat() * 24.0f;
    if (anywhere) { p.age = rng.nextFloat() * p.life; p.y += p.vy * p.age; }
}

void Ambient::spawnEmber (P& p, bool anywhere)
{
    p = {};
    p.ember = true;
    p.x = rng.nextFloat() * (float) width;
    p.size = 1.3f + rng.nextFloat() * 2.2f;
    p.vy = -(35.0f + rng.nextFloat() * 95.0f);
    p.amp = 10.0f + rng.nextFloat() * 30.0f;
    p.freq = 0.5f + rng.nextFloat() * 1.5f;
    p.phase = rng.nextFloat() * kTwoPi;
    p.life = 3.0f + rng.nextFloat() * 4.5f;
    p.y = (float) height + 4.0f;
    if (anywhere) { p.age = rng.nextFloat() * p.life; p.y += p.vy * p.age; }
}

void Ambient::spawnDrop (P& p, bool anywhere)
{
    p = {};
    p.depth = rng.nextFloat();
    const bool heavy = kind == Kind::storm;
    p.vy = (heavy ? 900.0f : 700.0f) + p.depth * 700.0f;
    p.vx = (heavy ? 90.0f : 35.0f) * (0.6f + p.depth * 0.4f);         // slant from the wind
    p.size = 10.0f + p.depth * 22.0f;                                    // streak length
    p.x = rng.nextFloat() * (float) (width + 80) - 40.0f;
    p.y = anywhere ? rng.nextFloat() * (float) height : -p.size - rng.nextFloat() * 120.0f;
    p.life = (float) height * (0.55f + rng.nextFloat() * 0.5f);         // where this drop lands
}

void Ambient::spawnPetal (P& p, bool anywhere)
{
    p = {};
    p.depth = std::pow (rng.nextFloat(), 1.3f);
    p.size = 6.0f + p.depth * 9.0f;
    p.vy = 28.0f + p.depth * 46.0f;                       // drifting, not dropping
    p.vx = 14.0f + p.depth * 18.0f;
    p.amp = 18.0f + rng.nextFloat() * 34.0f;
    p.freq = 0.25f + rng.nextFloat() * 0.5f;
    p.phase = rng.nextFloat() * kTwoPi;
    p.rot = rng.nextFloat() * kTwoPi; p.vrot = (rng.nextFloat() - 0.5f) * 2.4f;
    p.flip = rng.nextFloat() * kTwoPi; p.vflip = 1.0f + rng.nextFloat() * 2.5f;
    p.tint = rng.nextInt (5);
    p.x = rng.nextFloat() * (float) width - 40.0f;
    p.y = anywhere ? rng.nextFloat() * (float) height : -20.0f - rng.nextFloat() * 60.0f;
}

void Ambient::spawnLeaf (P& p, bool anywhere)
{
    p = {};
    p.depth = std::pow (rng.nextFloat(), 1.2f);
    p.size = 10.0f + p.depth * 14.0f;
    p.vy = 34.0f + p.depth * 44.0f;
    p.vx = 6.0f + p.depth * 10.0f;
    p.amp = 40.0f + rng.nextFloat() * 60.0f;              // pendulum swing
    p.freq = 0.18f + rng.nextFloat() * 0.25f;
    p.phase = rng.nextFloat() * kTwoPi;
    p.rot = (rng.nextFloat() - 0.5f) * 1.2f;
    p.flip = rng.nextFloat() * kTwoPi; p.vflip = 0.6f + rng.nextFloat() * 1.8f;
    p.tint = rng.nextInt (6);
    p.shape = rng.nextFloat() < 0.6f ? 0 : 1;
    p.x = rng.nextFloat() * (float) width;
    p.y = anywhere ? rng.nextFloat() * (float) height : -30.0f - rng.nextFloat() * 80.0f;
}

void Ambient::makeBolt()
{
    bolt = {};
    bolt.life = 0.5f + rng.nextFloat() * 0.25f;
    std::vector<juce::Point<float>> main;
    juce::Point<float> p { (float) width * (0.12f + rng.nextFloat() * 0.76f), -10.0f };
    const float bottom = (float) height * (0.55f + rng.nextFloat() * 0.4f);
    const float seg = (float) height * 0.035f;
    main.push_back (p);
    while (p.y < bottom)
    {
        p += { (rng.nextFloat() - 0.5f) * seg * 1.6f, seg * (0.6f + rng.nextFloat() * 0.8f) };
        main.push_back (p);
        // branches fork off now and then
        if (rng.nextFloat() < 0.16f && bolt.lines.size() < 5)
        {
            std::vector<juce::Point<float>> br { p };
            auto q = p;
            const float dir = rng.nextBool() ? 1.0f : -1.0f;
            const int n = 3 + rng.nextInt (6);
            for (int i = 0; i < n; ++i) { q += { dir * seg * (0.4f + rng.nextFloat() * 0.9f), seg * (0.3f + rng.nextFloat() * 0.7f) }; br.push_back (q); }
            bolt.lines.push_back (br);
        }
    }
    bolt.lines.insert (bolt.lines.begin(), main);
    boltActive = true;
}

float Ambient::boltBrightness() const
{
    if (! boltActive) return 0.0f;
    const float a = bolt.age;
    // strike, dip, re-strike, then fade
    if (a < 0.05f) return 1.0f;
    if (a < 0.09f) return 0.25f;
    if (a < 0.15f) return 0.9f;
    return juce::jmax (0.0f, 0.9f * (1.0f - (a - 0.15f) / (bolt.life - 0.15f)));
}

void Ambient::step (float dt)
{
    if (! isAnimated() || width <= 0) return;
    dt = juce::jlimit (0.0f, 0.1f, dt);   // after a stall, don't jump
    time += dt;
    const float w = (float) width, h = (float) height;
    for (auto& p : parts)
    {
        switch (kind)
        {
            case Kind::snow: case Kind::aurora:
                p.y += p.vy * dt;
                p.x += (p.vx + std::cos (time * p.freq * kTwoPi * 0.5f + p.phase) * p.amp * p.freq) * dt;
                if (p.y > h + 10.0f) spawnSnow (p, false);
                if (p.x > w + 10.0f) p.x -= w + 20.0f;
                if (p.x < -10.0f) p.x += w + 20.0f;
                break;
            case Kind::fire:
                if (p.ember)
                {
                    p.age += dt; p.y += p.vy * dt;
                    p.x += std::sin (time * p.freq * kTwoPi * 0.5f + p.phase) * p.amp * dt;
                    if (p.age > p.life || p.y < -10.0f) spawnEmber (p, false);
                }
                else
                {
                    p.age += dt; p.vy -= 22.0f * dt; p.y += p.vy * dt;           // hot air speeds up
                    p.x += (p.vx + std::sin (time * 2.4f + p.phase + p.y * 0.016f) * 20.0f) * dt;
                    if (p.age > p.life) spawnFlame (p, false);
                }
                break;
            case Kind::rain: case Kind::storm: case Kind::city:
                p.y += p.vy * dt; p.x += p.vx * dt;
                if (p.y > p.life)
                {
                    if (kind == Kind::rain && ripples.size() < 60 && rng.nextFloat() < 0.35f)
                        ripples.push_back ({ p.x, p.y, 0.0f, 0.7f + rng.nextFloat() * 0.6f, 10.0f + p.depth * 22.0f });
                    spawnDrop (p, false);
                }
                break;
            case Kind::petals: case Kind::leaves:
            {
                p.y += p.vy * dt;
                const float sway = std::sin (time * p.freq * kTwoPi + p.phase);
                p.x += (p.vx + std::cos (time * p.freq * kTwoPi + p.phase) * p.amp * p.freq * kTwoPi * 0.5f) * dt;
                if (kind == Kind::petals) p.rot += p.vrot * dt;
                else p.rot = sway * 0.9f + std::sin (time * 0.7f + p.phase) * 0.3f;     // leaves rock like a pendulum
                p.flip += p.vflip * dt;
                if (p.y > h + 30.0f || p.x > w + 60.0f)
                { if (kind == Kind::petals) spawnPetal (p, false); else spawnLeaf (p, false); }
                break;
            }
            case Kind::moon: case Kind::meteors: case Kind::synthwave: case Kind::none: case Kind::backdrop: break;
        }
    }
    for (auto& r : ripples) r.age += dt;
    ripples.erase (std::remove_if (ripples.begin(), ripples.end(), [] (const Ripple& r) { return r.age > r.life; }), ripples.end());
    if (kind == Kind::rain)
    {
        // drops landing on the pond behind the glass
        rippleClock += dt;
        while (rippleClock > 0.06f && ripples.size() < 60)
        {
            rippleClock -= 0.06f;
            ripples.push_back ({ rng.nextFloat() * w, h * (0.25f + rng.nextFloat() * 0.75f), 0.0f, 0.8f + rng.nextFloat() * 0.7f, 12.0f + rng.nextFloat() * 26.0f });
        }
        if (rippleClock > 0.06f) rippleClock = 0.0f;
    }
    for (auto& c : clouds) { c.x += c.v * dt; if (c.x - c.r > w) c.x = -c.r; }
    for (auto& b : bokeh)
    {
        b.x += b.vx * dt; b.y += b.vy * dt;
        if (b.x < -b.size) b.x = w + b.size;
        if (b.x > w + b.size) b.x = -b.size;
        if (b.y < -b.size) b.y = h + b.size;
        if (b.y > h + b.size) b.y = -b.size;
    }
    if (kind == Kind::moon)
    {
        earthRot += dt * kTwoPi / 90.0f;            // one turn every 90 s
        cloudRot += dt * kTwoPi / 70.0f;
        starDrift += dt * 0.6f;
        if (! satellite.ember)
        {
            satellite.age -= dt;
            if (satellite.age <= 0.0f)
            {
                const bool right = rng.nextBool();
                satellite.x = right ? -10.0f : w + 10.0f;
                satellite.y = h * (0.06f + rng.nextFloat() * 0.3f);
                satellite.vx = (right ? 1.0f : -1.0f) * (28.0f + rng.nextFloat() * 22.0f);
                satellite.vy = (rng.nextFloat() - 0.5f) * 8.0f;
                satellite.ember = true;          // (ember = "passing now")
            }
        }
        else
        {
            satellite.x += satellite.vx * dt; satellite.y += satellite.vy * dt;
            if (satellite.x < -20.0f || satellite.x > w + 20.0f) { satellite.ember = false; satellite.age = 14.0f + rng.nextFloat() * 16.0f; }
        }
    }
    if (kind == Kind::meteors)
    {
        for (auto& m : meteors) { m.age += dt; m.x += m.vx * dt; m.y += m.vy * dt; }
        meteors.erase (std::remove_if (meteors.begin(), meteors.end(), [] (const Meteor& m) { return m.age > m.life; }), meteors.end());
        nextMeteor -= dt;
        if (nextMeteor <= 0.0f) { spawnMeteor (false); nextMeteor = 2.5f + rng.nextFloat() * 4.5f; }
        nextShower -= dt;
        if (nextShower <= 0.0f)
        {
            showerLeft = 5 + rng.nextInt (7);
            showerAngle = (rng.nextBool() ? 1.0f : -1.0f) * (0.45f + rng.nextFloat() * 0.5f);
            showerClock = 0.0f;
            nextShower = 14.0f + rng.nextFloat() * 14.0f;
        }
        if (showerLeft > 0)
        {
            showerClock -= dt;
            if (showerClock <= 0.0f) { spawnMeteor (true); --showerLeft; showerClock = 0.1f + rng.nextFloat() * 0.35f; }
        }
    }
    if (kind == Kind::city)
    {
        for (auto& c : cars)
        {
            c.x += c.vx * dt;
            if ((c.vx > 0 && c.x > w + 60.0f) || (c.vx < 0 && c.x < -60.0f)) spawnCar (c, false);
        }
        for (auto& l : lights)
            if (l.type == 0)
            {
                l.timer -= dt;
                if (l.timer <= 0.0f) { l.on = ! l.on; l.timer = l.on ? 2.0f + rng.nextFloat() * 9.0f : 0.5f + rng.nextFloat() * 5.0f; }
            }
    }
    if (kind == Kind::storm)
    {
        if (boltActive) { bolt.age += dt; if (bolt.age > bolt.life) boltActive = false; }
        nextStrike -= dt;
        if (nextStrike <= 0.0f) { makeBolt(); nextStrike = 2.5f + rng.nextFloat() * 5.5f; }
    }
}

// ------------------------------------------------------------------ soft layer
void Ambient::splat (float cx, float cy, float radius, float r, float g, float b)
{
    if (radius < 0.5f) radius = 0.5f;
    const int x0 = juce::jmax (0, (int) (cx - radius)), x1 = juce::jmin (loW - 1, (int) (cx + radius) + 1);
    const int y0 = juce::jmax (0, (int) (cy - radius)), y1 = juce::jmin (loH - 1, (int) (cy + radius) + 1);
    const float inv = 1.0f / (radius * radius);
    for (int y = y0; y <= y1; ++y)
    {
        const float dy = (float) y + 0.5f - cy;
        float* row = acc.data() + (size_t) (y * loW) * 3;
        for (int x = x0; x <= x1; ++x)
        {
            const float dx = (float) x + 0.5f - cx;
            float f = 1.0f - (dx * dx + dy * dy) * inv;
            if (f <= 0.0f) continue;
            f *= f;
            float* px = row + x * 3;
            px[0] += r * f; px[1] += g * f; px[2] += b * f;
        }
    }
}

void Ambient::lineSplat (juce::Point<float> a, juce::Point<float> b, float radius, float r, float g, float bl)
{
    const float len = a.getDistanceFrom (b);
    const int n = juce::jmax (1, (int) (len / juce::jmax (0.6f, radius * 0.6f)));
    const float k = 1.0f / juce::jmax (1.0f, (float) n * 0.35f);   // keep brightness about even along the line
    for (int i = 0; i <= n; ++i)
    {
        const auto p = a + (b - a) * ((float) i / (float) n);
        splat (p.x, p.y, radius, r * k, g * k, bl * k);
    }
}

void Ambient::ringSplat (float cx, float cy, float radius, float width_, float r, float g, float b)
{
    const float outer = radius + width_;
    const int x0 = juce::jmax (0, (int) (cx - outer)), x1 = juce::jmin (loW - 1, (int) (cx + outer) + 1);
    const int y0 = juce::jmax (0, (int) (cy - outer * 0.45f)), y1 = juce::jmin (loH - 1, (int) (cy + outer * 0.45f) + 1);
    for (int y = y0; y <= y1; ++y)
    {
        const float dy = ((float) y + 0.5f - cy) / 0.45f;             // flattened: seen across the water
        float* row = acc.data() + (size_t) (y * loW) * 3;
        for (int x = x0; x <= x1; ++x)
        {
            const float dx = (float) x + 0.5f - cx;
            const float d = std::abs (std::sqrt (dx * dx + dy * dy) - radius);
            if (d >= width_) continue;
            const float f = 1.0f - d / width_;
            float* px = row + x * 3;
            px[0] += r * f; px[1] += g * f; px[2] += b * f;
        }
    }
}

static juce::Colour flameColour (float t)
{
    struct Stop { float at; juce::uint32 c; };
    static const Stop stops[] = { { 0.0f, 0xfffff0c0 }, { 0.16f, 0xffffc04a }, { 0.42f, 0xffff6a14 }, { 0.7f, 0xffc8280a }, { 1.0f, 0xff3a1810 } };
    for (int i = 1; i < 5; ++i)
        if (t <= stops[i].at)
            return juce::Colour (stops[i - 1].c).interpolatedWith (juce::Colour (stops[i].c), (t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return juce::Colour (stops[4].c);
}

static juce::Colour petalColour (int i)
{
    static const juce::uint32 c[] = { 0xffffc4d4, 0xffffb0c6, 0xffffdbe6, 0xfff7a1bb, 0xfffff0f4 };
    return juce::Colour (c[(size_t) juce::jlimit (0, 4, i)]);
}

static juce::Colour leafColour (int i)
{
    static const juce::uint32 c[] = { 0xffe2702a, 0xffc8401c, 0xfff2b440, 0xff9c4a1e, 0xffd9902c, 0xffb3261e };
    return juce::Colour (c[(size_t) juce::jlimit (0, 5, i)]);
}

void Ambient::renderSoft (bool frosted)
{
    loScale = kind == Kind::fire ? 0.25f : 0.34f;
    const int w = juce::jmax (1, (int) ((float) width * loScale)), h = juce::jmax (1, (int) ((float) height * loScale));
    if (w != loW || h != loH || lo.isNull())
    {
        loW = w; loH = h;
        lo = juce::Image (juce::Image::RGB, loW, loH, false);
        acc.assign ((size_t) (loW * loH * 3), 0.0f);
    }
    const float grow = frosted ? 2.2f : 1.0f, bright = frosted ? 1.3f : 1.0f;
    const float flash = kind == Kind::storm ? boltBrightness() : 0.0f;

    // background gradient
    juce::Colour top, bottom;
    switch (kind)
    {
        case Kind::snow:   top = col.bg.darker (0.35f); bottom = col.bg.interpolatedWith (col.accent, 0.14f); break;
        case Kind::fire:   top = col.bg.darker (0.4f);  bottom = juce::Colour (0xff3d0f05); break;
        case Kind::rain:   top = col.bg.darker (0.3f);  bottom = col.bg.interpolatedWith (col.accent, 0.12f); break;
        case Kind::storm:  top = col.bg.interpolatedWith (col.accent2, 0.04f + flash * 0.22f); bottom = col.bg.darker (0.45f).interpolatedWith (col.accent, flash * 0.12f); break;
        case Kind::petals: top = col.bg.darker (0.25f); bottom = col.bg.interpolatedWith (col.accent, 0.18f); break;
        case Kind::leaves: top = col.bg.darker (0.3f);  bottom = juce::Colour (0xff3a1d0e); break;
        case Kind::moon:   top = juce::Colour (0xff030111); bottom = juce::Colour (0xff1a0d4a); break;
        case Kind::city:   top = juce::Colour (0xff040b11); bottom = juce::Colour (0xff12404f); break;
        case Kind::meteors: top = juce::Colour (0xff000105); bottom = juce::Colour (0xff0b132b); break;
        case Kind::aurora: top = juce::Colour (0xff02060f); bottom = juce::Colour (0xff0d2236); break;
        case Kind::synthwave: top = juce::Colour (0xff10012a); bottom = juce::Colour (0xffff4f8b); break;
        case Kind::none: case Kind::backdrop: break;
    }
    const float s = loScale;
    auto rgb = [] (juce::Colour c, float a) { return std::array<float, 3> { c.getFloatRed() * a, c.getFloatGreen() * a, c.getFloatBlue() * a }; };
    // The sky scenes' gradient and big soft glows don't move: work them out once per size.
    const bool sky = isSky();
    if (sky && skyBase.size() == acc.size() && skyBaseFrosted == frosted)
        std::copy (skyBase.begin(), skyBase.end(), acc.begin());
    else
    {
        for (int y = 0; y < loH; ++y)
        {
            const auto c = kind == Kind::synthwave ? synthSky ((float) y / s)
                                                   : top.interpolatedWith (bottom, (float) y / (float) juce::jmax (1, loH - 1));
            const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
            float* row = acc.data() + (size_t) (y * loW) * 3;
            for (int x = 0; x < loW; ++x) { row[x * 3] = r; row[x * 3 + 1] = g; row[x * 3 + 2] = b; }
        }
        if (sky)
        {
            if (kind == Kind::moon)
            {
                for (auto& b : haze)
                {
                    const auto c = rgb (juce::Colour (b.tint == 0 ? 0xff952dab : 0xff18099c), 0.07f * b.amp);
                    splat (b.x * s, b.y * s, b.size * s, c[0], c[1], c[2]);
                }
                const auto halo = rgb (juce::Colour (0xffb16fc6), 0.22f);
                splat (earthC.x * s, earthC.y * s, earthR * 1.45f * s, halo[0], halo[1], halo[2]);
                const auto shine = rgb (juce::Colour (0xffe1c4eb), 0.07f);       // earthshine over the horizon
                splat (earthC.x * s, (float) loH * 0.8f, (float) loW * 0.4f, shine[0], shine[1], shine[2]);
                if (frosted)
                {
                    const auto ocean = rgb (juce::Colour (0xff3a2be0), 0.75f);
                    splat (earthC.x * s, earthC.y * s, earthR * s, ocean[0], ocean[1], ocean[2]);
                    for (auto& st : stars) if (st.size > 1.8f) splat (st.x * s, st.y * s, 1.2f, 0.25f * st.bright, 0.25f * st.bright, 0.3f * st.bright);
                }
            }
            else if (kind == Kind::meteors)
            {
                for (auto& b : haze)
                {
                    const auto c = rgb (juce::Colour (0xff3a506b), (frosted ? 0.14f : 0.06f) * b.amp);
                    splat (b.x * s, b.y * s, b.size * s, c[0], c[1], c[2]);
                }
                const auto glow = rgb (juce::Colour (0xff1c2541), 0.5f);         // last light low on the horizon
                splat ((float) loW * 0.3f, (float) loH * 1.05f, (float) loW * 0.5f, glow[0], glow[1], glow[2]);
                if (frosted)
                    for (auto& st : stars) if (st.size > 1.6f) splat (st.x * s, st.y * s, 1.8f, 0.7f * st.bright, 0.7f * st.bright, 0.8f * st.bright);
            }
            else if (kind == Kind::aurora)
            {
                const auto glow = rgb (juce::Colour (0xff1d5a52), 0.35f);         // the auroras' light on the horizon
                splat ((float) loW * 0.5f, lakeY * s, (float) loW * 0.6f, glow[0], glow[1], glow[2]);
                if (frosted)
                    for (auto& st : stars) if (st.size > 1.6f) splat (st.x * s, st.y * s, 1.8f, 0.7f * st.bright, 0.7f * st.bright, 0.8f * st.bright);
            }
            else if (kind == Kind::synthwave)
            {
                const auto glow = rgb (juce::Colour (0xffff4fa0), 0.30f);         // the sun's glow
                splat (sunC.x * s, sunC.y * s, sunR * 2.1f * s, glow[0], glow[1], glow[2]);
                const auto haze2 = rgb (juce::Colour (0xffff7a59), 0.18f);        // warm haze along the horizon
                splat ((float) loW * 0.5f, horizonY * s, (float) loW * 0.55f, haze2[0], haze2[1], haze2[2]);
                if (frosted)
                {
                    const auto disc = rgb (juce::Colour (0xffffa03c), 0.85f);
                    splat (sunC.x * s, sunC.y * s, sunR * s, disc[0], disc[1], disc[2]);
                }
            }
            else
            {
                static const juce::uint32 tints[] = { 0xff258ea7, 0xff4abdb5, 0xffe9ce24 };
                for (auto& b : haze)
                {
                    const auto c = rgb (juce::Colour (tints[b.tint % 3]), (b.tint == 2 ? 0.05f : 0.10f) * b.amp);
                    splat (b.x * s, b.y * s, b.size * s, c[0], c[1], c[2]);
                }
            }
            if (frosted && strip.isValid())
            {   // frosted: the foreground goes into the soft layer too, and gets blurred with it
                const int y0 = (int) (stripY * s), sh = juce::jmax (1, loH - y0);
                const auto small = strip.rescaled (loW, sh, juce::Graphics::mediumResamplingQuality);
                const juce::Image::BitmapData bd (small, juce::Image::BitmapData::readOnly);
                for (int y = 0; y < sh && y + y0 < loH; ++y)
                {
                    float* row = acc.data() + (size_t) ((y + y0) * loW) * 3;
                    for (int x = 0; x < loW; ++x)
                    {
                        const auto c = bd.getPixelColour (x, y);
                        const float a = c.getFloatAlpha();
                        if (a <= 0.0f) continue;
                        float* px = row + x * 3;
                        px[0] = px[0] * (1.0f - a) + c.getFloatRed() * a;
                        px[1] = px[1] * (1.0f - a) + c.getFloatGreen() * a;
                        px[2] = px[2] * (1.0f - a) + c.getFloatBlue() * a;
                    }
                }
            }
            skyBase = acc;
            skyBaseFrosted = frosted;
        }
    }
    switch (kind)
    {
        case Kind::snow:
        {
            const auto m = rgb (col.accent2, 0.13f);
            splat ((float) loW * 0.82f, (float) loH * 0.08f, (float) loW * 0.42f, m[0], m[1], m[2]);   // moonlight
            for (auto& p : parts)
            {
                const float a = juce::jmin (1.0f, (0.22f + 0.55f * p.depth) * bright) * (frosted ? 0.55f : 0.32f);
                splat (p.x * s, p.y * s, p.size * 1.5f * grow * s, a, a, a);
            }
            break;
        }
        case Kind::fire:
        {
            const float flicker = 0.30f + 0.05f * std::sin (time * 7.1f) + 0.04f * std::sin (time * 13.3f + 1.0f) + 0.03f * std::sin (time * 23.0f);
            splat ((float) loW * 0.5f, (float) loH * 1.08f, (float) loW * 0.62f, 1.0f * flicker, 0.48f * flicker, 0.10f * flicker);
            for (auto& p : parts)
            {
                if (p.ember)
                {
                    const float t = p.age / p.life;
                    const float tw = 0.55f + 0.45f * std::sin (time * 9.0f + p.phase);
                    const float a = juce::jlimit (0.0f, 1.0f, (1.0f - t) * tw * (t < 0.1f ? t / 0.1f : 1.0f)) * 0.35f * bright;
                    const auto c = rgb (juce::Colour (0xffffd27a).interpolatedWith (juce::Colour (0xffff6a1a), t), a);
                    splat (p.x * s, p.y * s, p.size * 2.2f * grow * s + 0.6f, c[0], c[1], c[2]);
                    continue;
                }
                const float t = juce::jlimit (0.0f, 1.0f, p.age / p.life);
                const float rad = p.size * (1.0f - 0.55f * t) * 0.5f;
                const float a = std::pow (1.0f - t, 1.3f) * (t < 0.08f ? t / 0.08f : 1.0f) * 0.30f * bright;
                const auto c = rgb (flameColour (t), a);
                splat (p.x * s, p.y * s, rad * s, c[0], c[1], c[2]);
            }
            break;
        }
        case Kind::rain:
        {
            // mist low over the garden, then ripples on the water
            const auto mist = rgb (col.accent, 0.06f);
            splat ((float) loW * 0.3f, (float) loH * 0.95f, (float) loW * 0.5f, mist[0], mist[1], mist[2]);
            splat ((float) loW * 0.78f, (float) loH * 0.9f, (float) loW * 0.45f, mist[0], mist[1], mist[2]);
            for (auto& r : ripples)
            {
                const float t = r.age / r.life;
                const auto c = rgb (col.accent2, (1.0f - t) * (frosted ? 0.5f : 0.42f));
                ringSplat (r.x * s, r.y * s, (2.0f + r.maxR * t) * s, frosted ? 1.8f : 1.2f, c[0], c[1], c[2]);
            }
            if (frosted)
                for (auto& p : parts)
                {
                    const float a = 0.05f + 0.08f * p.depth;
                    lineSplat ({ p.x * s, p.y * s }, { (p.x - p.vx * 0.03f) * s, (p.y - p.size * 1.6f) * s }, 1.6f, a, a * 1.05f, a * 1.1f);
                }
            break;
        }
        case Kind::storm:
        {
            for (auto& c : clouds)
            {
                const float lit = 0.05f + flash * 0.22f;
                const auto cc = rgb (col.accent2, lit);
                splat (c.x * s, c.y * s, c.r * s, cc[0], cc[1], cc[2]);
            }
            if (boltActive)
            {
                const float b = boltBrightness() * bright;
                const auto glow = rgb (col.accent, 0.55f * b);
                for (size_t li = 0; li < bolt.lines.size(); ++li)
                {
                    const auto& L = bolt.lines[li];
                    const float rad = (li == 0 ? 7.0f : 4.0f) * grow * 0.6f + 2.0f;
                    for (size_t i = 1; i < L.size(); ++i)
                        lineSplat (L[i - 1] * s, L[i] * s, rad, glow[0], glow[1], glow[2]);
                }
            }
            if (frosted)
                for (auto& p : parts)
                {
                    const float a = 0.05f + 0.07f * p.depth;
                    lineSplat ({ p.x * s, p.y * s }, { (p.x - p.vx * 0.03f) * s, (p.y - p.size * 1.6f) * s }, 1.6f, a, a, a * 1.1f);
                }
            break;
        }
        case Kind::petals: case Kind::leaves:
        {
            const bool pet = kind == Kind::petals;
            if (! pet)
            {
                const auto sun = rgb (juce::Colour (0xffff9a3c), 0.22f);   // low evening sun
                splat ((float) loW * 0.85f, (float) loH * 1.02f, (float) loW * 0.55f, sun[0], sun[1], sun[2]);
            }
            for (auto& b : bokeh)
            {
                const float pulse = 0.75f + 0.25f * std::sin (time * 0.6f + b.phase);
                const auto c = rgb (pet ? col.accent : juce::Colour (0xffffb347), (pet ? 0.07f : 0.06f) * pulse);
                splat (b.x * s, b.y * s, b.size * s, c[0], c[1], c[2]);
            }
            if (frosted)
                for (auto& p : parts)
                {
                    const auto c = rgb (pet ? petalColour (p.tint) : leafColour (p.tint), 0.30f + 0.25f * p.depth);
                    splat (p.x * s, p.y * s, p.size * 1.3f * s + 1.0f, c[0], c[1], c[2]);
                }
            break;
        }
        case Kind::moon: break;
        case Kind::meteors:
        {
            for (auto& m : meteors)
            {
                const float t = m.age / m.life;
                const float env = juce::jmin (1.0f, t / 0.12f) * (1.0f - t * t) * m.bright;
                const auto dir = juce::Point<float> (m.vx, m.vy) / std::hypot (m.vx, m.vy);
                const juce::Point<float> head (m.x * s, m.y * s);
                const auto c = rgb (juce::Colour (0xff5bc0be), (frosted ? 0.5f : 0.22f) * env);
                lineSplat (head, head - dir * m.len * s * juce::jmin (1.0f, t * 3.0f), frosted ? 2.4f : 1.6f, c[0], c[1], c[2]);
            }
            break;
        }
        case Kind::aurora:
            addAurora (frosted);
            if (frosted)
                for (auto& p : parts)
                {
                    const float a = (0.2f + 0.4f * p.depth) * 0.5f;
                    splat (p.x * s, p.y * s, p.size * 0.8f * s + 0.8f, a, a, a);
                }
            break;
        case Kind::synthwave:
            if (frosted)
            {   // the grid, softly, rolling toward you
                const auto c = rgb (juce::Colour (0xffff3bd4), 0.22f);
                const float phase = std::fmod (time * 0.9f, 1.0f), gh = (float) height - horizonY;
                for (int k = 0; k < 14; ++k)
                {
                    const float z = ((float) k + phase) / 14.0f, y = (horizonY + gh * z * z) * s;
                    lineSplat ({ 0.0f, y }, { (float) loW, y }, 1.6f, c[0] * z, c[1] * z, c[2] * z);
                }
            }
            break;
        case Kind::city:
        {
            static const juce::uint32 tints[] = { 0xff258ea7, 0xff4abdb5, 0xffe9ce24 };
            if (frosted)
            {
                for (auto& l : lights)
                    if (l.type == 2) { const auto c = rgb (juce::Colour (tints[(l.tint + 1) % 3]), 0.35f); splat (l.r.getCentreX() * s, l.r.getCentreY() * s, l.r.getHeight() * 0.4f * s + 1.0f, c[0], c[1], c[2]); }
                for (auto& c : cars) { const auto cc = rgb (juce::Colour (0xfffdf6d0), 0.25f); splat (c.x * s, c.y * s, c.size * s + 1.0f, cc[0], cc[1], cc[2]); }
            }
            break;
        }
        case Kind::none: case Kind::backdrop: break;
    }

    {
        juce::Image::BitmapData bd (lo, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < loH; ++y)
        {
            const float* row = acc.data() + (size_t) (y * loW) * 3;
            for (int x = 0; x < loW; ++x)
            {
                auto to8 = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v * 255.0f + 0.5f)); };
                bd.setPixelColour (x, y, juce::Colour (to8 (row[x * 3]), to8 (row[x * 3 + 1]), to8 (row[x * 3 + 2])));
            }
        }
    }
    if (frosted) boxBlur (lo, kind == Kind::fire ? 2 : 3, 2);
}

// ------------------------------------------------------------------ sharp layer
void Ambient::drawSharp (juce::Graphics& g)
{
    switch (kind)
    {
        case Kind::snow:
            for (auto& p : parts)
            {
                if (p.depth < 0.25f) { g.setColour (juce::Colours::white.withAlpha (0.35f + 0.6f * p.depth)); g.fillRect (p.x - 0.75f, p.y - 0.75f, 1.5f, 1.5f); continue; }
                const float d = p.size * 0.85f;
                g.setColour (juce::Colours::white.withAlpha (0.4f + 0.55f * p.depth));
                g.fillEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d);
            }
            break;
        case Kind::fire:
            for (auto& p : parts)
            {
                if (! p.ember) continue;
                const float t = p.age / p.life;
                const float tw = 0.55f + 0.45f * std::sin (time * 9.0f + p.phase);
                const float a = juce::jlimit (0.0f, 1.0f, (1.0f - t) * tw * (t < 0.1f ? t / 0.1f : 1.0f));
                g.setColour (juce::Colour (0xffffd27a).interpolatedWith (juce::Colour (0xffff6a1a), t).withAlpha (a));
                g.fillEllipse (p.x - p.size * 0.5f, p.y - p.size * 0.5f, p.size, p.size);
            }
            break;
        case Kind::rain: case Kind::storm:
        {
            const auto tint = col.accent2.interpolatedWith (juce::Colours::white, 0.5f);
            for (auto& p : parts)
            {
                g.setColour (tint.withAlpha ((kind == Kind::rain ? 0.18f : 0.12f) + 0.3f * p.depth));
                const float k = p.size / p.vy;
                g.drawLine (p.x, p.y, p.x - p.vx * k, p.y - p.size, 0.8f + p.depth * 0.7f);
            }
            if (kind == Kind::storm && boltActive)
            {
                const float b = boltBrightness();
                if (b > 0.02f)
                    for (size_t li = 0; li < bolt.lines.size(); ++li)
                    {
                        juce::Path path;
                        const auto& L = bolt.lines[li];
                        path.startNewSubPath (L[0]);
                        for (size_t i = 1; i < L.size(); ++i) path.lineTo (L[i]);
                        const float wdt = li == 0 ? 2.6f : 1.4f;
                        g.setColour (col.accent.withAlpha (0.55f * b));
                        g.strokePath (path, juce::PathStrokeType (wdt * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        g.setColour (juce::Colours::white.withAlpha (b));
                        g.strokePath (path, juce::PathStrokeType (wdt, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }
            }
            break;
        }
        case Kind::petals: case Kind::leaves:
        {
            const bool pet = kind == Kind::petals;
            for (auto& p : parts)
            {
                const float fx = 0.25f + 0.75f * std::abs (std::cos (p.flip));      // turning over in the air
                const auto t = juce::AffineTransform::scale (p.size * fx, p.size).rotated (p.rot).translated (p.x, p.y);
                auto c = pet ? petalColour (p.tint) : leafColour (p.tint);
                if (std::cos (p.flip) < 0) c = c.darker (pet ? 0.12f : 0.25f);    // the side facing away is a little darker
                g.setColour (c.withAlpha (pet ? 0.62f + 0.33f * p.depth : 0.75f + 0.25f * p.depth));
                g.fillPath (pet ? petalPath : (p.shape == 0 ? maplePath : ovalLeafPath), t);
            }
            break;
        }
        case Kind::moon: case Kind::city: case Kind::meteors: case Kind::aurora: case Kind::synthwave: case Kind::none: case Kind::backdrop: break;
    }
}

void Ambient::drawBackdrop (juce::Graphics& g)
{
    // still backdrop: soft pools of the theme's colours for the glass to pick up
    const float w = (float) width, h = (float) height;
    g.setColour (col.bg);
    g.fillRect (0.0f, 0.0f, w, h);
    auto blob = [&g, w, h] (juce::Colour c, float cx, float cy, float r, float a)
    {
        g.setGradientFill (juce::ColourGradient (c.withAlpha (a), cx * w, cy * h, c.withAlpha (0.0f), cx * w + r * w, cy * h, true));
        g.fillRect (0.0f, 0.0f, w, h);
    };
    blob (col.accent, 0.16f, 0.30f, 0.46f, 0.26f);
    blob (col.accent2, 0.86f, 0.78f, 0.50f, 0.20f);
    blob (col.extra, 0.58f, 0.06f, 0.34f, 0.18f);
}

void Ambient::paint (juce::Graphics& g, bool frosted)
{
    if (kind == Kind::none || width <= 0 || height <= 0) return;

    if (kind == Kind::backdrop)
    {
        if (backdropCache.isNull() || backdropFrosted != frosted)
        {
            backdropFrosted = frosted;
            backdropCache = juce::Image (juce::Image::RGB, width, height, true);
            juce::Graphics bg (backdropCache);
            drawBackdrop (bg);
        }
        g.drawImageAt (backdropCache, 0, 0);
        return;
    }

    if (isSky()) { paintSky (g, frosted); return; }

    renderSoft (frosted);
    g.saveState();
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImage (lo, 0, 0, width, height, 0, 0, loW, loH);
    g.restoreState();
    if (! frosted) drawSharp (g);
}

// Separable box blur, repeated: a quick stand-in for a Gaussian blur.
void Ambient::boxBlur (juce::Image& img, int radius, int passes)
{
    if (radius < 1 || img.isNull()) return;
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    const int w = bd.width, h = bd.height, ps = juce::jmin (bd.pixelStride, 4);
    const int span = radius * 2 + 1;
    std::vector<juce::uint8> line ((size_t) juce::jmax (w, h) * 4);
    for (int pass = 0; pass < passes; ++pass)
    {
        for (int dir = 0; dir < 2; ++dir)
        {
            const int len = dir == 0 ? w : h, count = dir == 0 ? h : w;
            for (int k = 0; k < count; ++k)
            {
                auto px = [&] (int i) { return dir == 0 ? bd.getPixelPointer (i, k) : bd.getPixelPointer (k, i); };
                for (int i = 0; i < len; ++i) std::memcpy (&line[(size_t) i * 4], px (i), (size_t) ps);
                for (int c = 0; c < ps; ++c)
                {
                    int sum = 0;
                    for (int i = -radius; i <= radius; ++i) sum += line[(size_t) juce::jlimit (0, len - 1, i) * 4 + (size_t) c];
                    for (int i = 0; i < len; ++i)
                    {
                        px (i)[c] = (juce::uint8) (sum / span);
                        sum += line[(size_t) juce::jlimit (0, len - 1, i + radius + 1) * 4 + (size_t) c]
                             - line[(size_t) juce::jlimit (0, len - 1, i - radius) * 4 + (size_t) c];
                    }
                }
            }
        }
    }
}
