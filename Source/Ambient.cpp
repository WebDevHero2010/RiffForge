// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Ambient.h"

static constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

void Ambient::setKind (Kind k, const Colours& c)
{
    kind = k;
    col = c;
    parts.clear();
    backdropCache = {};
    setSize (width, height);
}

void Ambient::setSize (int w, int h)
{
    const bool changed = w != width || h != height;
    width = w; height = h;
    if (changed) backdropCache = {};
    if (width <= 0 || height <= 0) return;
    if (kind == Kind::snow)
    {
        const size_t n = (size_t) juce::jlimit (80, 420, width * height / 4200);
        if (parts.size() != n) { parts.resize (n); for (auto& p : parts) spawnSnow (p, true); }
    }
    else if (kind == Kind::fire)
    {
        const size_t flames = (size_t) juce::jlimit (150, 520, width / 3);
        const size_t embers = (size_t) juce::jlimit (40, 150, width / 11);
        if (parts.size() != flames + embers)
        {
            parts.resize (flames + embers);
            for (size_t i = 0; i < parts.size(); ++i) { if (i < flames) spawnFlame (parts[i], true); else spawnEmber (parts[i], true); }
        }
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

void Ambient::step (float dt)
{
    if (! isAnimated() || width <= 0) return;
    dt = juce::jlimit (0.0f, 0.1f, dt);   // after a stall, don't jump
    time += dt;
    for (auto& p : parts)
    {
        if (kind == Kind::snow)
        {
            p.y += p.vy * dt;
            p.x += (p.vx + std::cos (time * p.freq * kTwoPi * 0.5f + p.phase) * p.amp * p.freq) * dt;
            if (p.y > (float) height + 10.0f) spawnSnow (p, false);
            if (p.x > (float) width + 10.0f) p.x -= (float) width + 20.0f;
            if (p.x < -10.0f) p.x += (float) width + 20.0f;
        }
        else if (p.ember)
        {
            p.age += dt;
            p.y += p.vy * dt;
            p.x += std::sin (time * p.freq * kTwoPi * 0.5f + p.phase) * p.amp * dt;
            if (p.age > p.life || p.y < -10.0f) spawnEmber (p, false);
        }
        else
        {
            p.age += dt;
            p.vy -= 22.0f * dt;                                  // hot air speeds up
            p.y += p.vy * dt;
            p.x += (p.vx + std::sin (time * 2.4f + p.phase + p.y * 0.016f) * 20.0f) * dt;
            if (p.age > p.life) spawnFlame (p, false);
        }
    }
}

// ------------------------------------------------------------------ drawing
// Soft light is accumulated additively in a small float buffer (cheap, and additive is how
// fire and moonlit snow actually look), then scaled up. Only the small crisp centres of
// snowflakes and embers are drawn at full resolution.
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

static juce::Colour flameColour (float t)
{
    struct Stop { float at; juce::uint32 c; };
    static const Stop stops[] = { { 0.0f, 0xfffff0c0 }, { 0.16f, 0xffffc04a }, { 0.42f, 0xffff6a14 }, { 0.7f, 0xffc8280a }, { 1.0f, 0xff3a1810 } };
    for (int i = 1; i < 5; ++i)
        if (t <= stops[i].at)
            return juce::Colour (stops[i - 1].c).interpolatedWith (juce::Colour (stops[i].c), (t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return juce::Colour (stops[4].c);
}

void Ambient::renderSoft (bool frosted)
{
    // Snow is drawn at 1/3 size (sharp centres go on top); fire is all soft, so 1/4 is plenty.
    loScale = kind == Kind::fire ? 0.25f : 0.34f;
    const int w = juce::jmax (1, (int) ((float) width * loScale)), h = juce::jmax (1, (int) ((float) height * loScale));
    if (w != loW || h != loH || lo.isNull())
    {
        loW = w; loH = h;
        lo = juce::Image (juce::Image::RGB, loW, loH, false);
        acc.assign ((size_t) (loW * loH * 3), 0.0f);
    }
    const float grow = frosted ? 2.2f : 1.0f, bright = frosted ? 1.3f : 1.0f;

    // background gradient
    juce::Colour top, bottom;
    if (kind == Kind::snow) { top = col.bg.darker (0.35f); bottom = col.bg.interpolatedWith (col.accent, 0.14f); }
    else                    { top = col.bg.darker (0.4f);  bottom = juce::Colour (0xff3d0f05); }
    for (int y = 0; y < loH; ++y)
    {
        const auto c = top.interpolatedWith (bottom, (float) y / (float) juce::jmax (1, loH - 1));
        const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
        float* row = acc.data() + (size_t) (y * loW) * 3;
        for (int x = 0; x < loW; ++x) { row[x * 3] = r; row[x * 3 + 1] = g; row[x * 3 + 2] = b; }
    }

    const float s = loScale;
    if (kind == Kind::snow)
    {
        // moonlight
        const auto m = col.accent2;
        splat ((float) loW * 0.82f, (float) loH * 0.08f, (float) loW * 0.42f, m.getFloatRed() * 0.13f, m.getFloatGreen() * 0.13f, m.getFloatBlue() * 0.13f);
        for (auto& p : parts)
        {
            const float a = juce::jmin (1.0f, (0.22f + 0.55f * p.depth) * bright) * (frosted ? 0.55f : 0.32f);
            splat (p.x * s, p.y * s, p.size * 1.5f * grow * s, a, a, a);
        }
    }
    else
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
                const auto c = juce::Colour (0xffffd27a).interpolatedWith (juce::Colour (0xffff6a1a), t);
                splat (p.x * s, p.y * s, p.size * 2.2f * grow * s + 0.6f, c.getFloatRed() * a, c.getFloatGreen() * a, c.getFloatBlue() * a);
                continue;
            }
            const float t = juce::jlimit (0.0f, 1.0f, p.age / p.life);
            const float rad = p.size * (1.0f - 0.55f * t) * 0.5f;
            const float a = std::pow (1.0f - t, 1.3f) * (t < 0.08f ? t / 0.08f : 1.0f) * 0.30f * bright;
            const auto c = flameColour (t);
            splat (p.x * s, p.y * s, rad * s, c.getFloatRed() * a, c.getFloatGreen() * a, c.getFloatBlue() * a);
        }
    }

    // into the image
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

void Ambient::drawSharp (juce::Graphics& g)
{
    for (auto& p : parts)
    {
        if (kind == Kind::snow)
        {
            if (p.depth < 0.25f) { g.setColour (juce::Colours::white.withAlpha (0.35f + 0.6f * p.depth)); g.fillRect (p.x - 0.75f, p.y - 0.75f, 1.5f, 1.5f); continue; }
            const float d = p.size * 0.85f;
            g.setColour (juce::Colours::white.withAlpha (0.4f + 0.55f * p.depth));
            g.fillEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d);
        }
        else if (p.ember)
        {
            const float t = p.age / p.life;
            const float tw = 0.55f + 0.45f * std::sin (time * 9.0f + p.phase);
            const float a = juce::jlimit (0.0f, 1.0f, (1.0f - t) * tw * (t < 0.1f ? t / 0.1f : 1.0f));
            g.setColour (juce::Colour (0xffffd27a).interpolatedWith (juce::Colour (0xffff6a1a), t).withAlpha (a));
            g.fillEllipse (p.x - p.size * 0.5f, p.y - p.size * 0.5f, p.size, p.size);
        }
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
    const int w = bd.width, h = bd.height, ps = bd.pixelStride;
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
                for (int i = 0; i < len; ++i) std::memcpy (&line[(size_t) i * 4], px (i), 4);
                for (int c = 0; c < juce::jmin (ps, 4); ++c)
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
