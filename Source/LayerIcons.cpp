// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "LayerIcons.h"
#include "Widgets.h"
#include "Project.h"

namespace LayerIcons
{
const std::vector<Info>& all()
{
    static const std::vector<Info> icons {
        { "electric",   "Electric" },   { "singlecut", "Single-cut" }, { "vguitar", "V guitar" }, { "acoustic", "Acoustic" },
        { "bass",       "Bass" },       { "amp",       "Amp" },        { "mic",     "Vocals" },   { "piano",    "Piano" },
        { "synth",      "Synth" },      { "strings",   "Strings" },    { "brass",   "Brass" },    { "sax",      "Sax" },
        { "drums",      "Drums" },      { "percussion", "Percussion" }, { "loop",   "Loop" },     { "fx",       "Effects" },
        { "note",       "Other" },
    };
    return icons;
}

bool known (const juce::String& id) { return std::any_of (all().begin(), all().end(), [&] (auto& i) { return id == i.id; }); }

juce::String label (const juce::String& id)
{
    for (auto& i : all()) if (id == i.id) return i.label;
    return {};
}

juce::String fromWords (const juce::String& words)
{
    // Looked for in this order, as the start of a word: "Acoustic Bass" is a bass, "Bass Drum" isn't.
    struct Rule { const char* icon; std::vector<const char*> starts; };
    static const std::vector<Rule> rules {
        { "drums",      { "drum", "kick", "snare", "hihat", "cymbal", "beat" } },
        { "percussion", { "perc", "shaker", "tamb", "conga", "bongo", "cajon", "clap", "cowbell" } },
        { "bass",       { "bass" } },
        { "mic",        { "voc", "vox", "voice", "sing", "choir", "mic", "scream" } },
        { "piano",      { "piano", "keys", "keyboard", "rhodes", "organ", "wurli", "clav" } },
        { "synth",      { "synth", "pad", "arp", "moog" } },
        { "strings",    { "string", "violin", "viola", "cello", "fiddle", "orchestra" } },
        { "brass",      { "brass", "horn", "trumpet", "trombone", "tuba" } },
        { "sax",        { "sax", "clarinet", "flute", "woodwind" } },
        { "loop",       { "loop", "sample" } },
        { "fx",         { "fx", "effect", "noise", "ambien", "reverse", "riser" } },
        { "acoustic",   { "acoustic", "nylon", "classical", "ukulele", "banjo", "mandolin" } },
        { "electric",   { "guitar", "gtr", "electric", "rhythm", "lead", "solo", "riff", "crunch", "distort", "clean" } },
    };
    auto tokens = juce::StringArray::fromTokens (words.toLowerCase(), " _-./()", {});
    for (auto& r : rules)
        for (auto& t : tokens)
            for (auto* s : r.starts)
                if (t.startsWith (s)) return r.icon;
    return {};
}

juce::String shown (const juce::String& icon, const juce::String& layerName)
{
    if (known (icon)) return icon;
    const auto guess = fromWords (layerName);
    return guess.isNotEmpty() ? guess : juce::String ("electric");
}

// ---------------------------------------------------------------- the drawings
namespace
{
// Shapes painted one over the other, in ink or in paper. Any size: they're fitted to the area.
struct Picture
{
    struct Shape { juce::Path path; bool ink; };
    std::vector<Shape> shapes;
    Picture& ink (juce::Path p)   { shapes.push_back ({ std::move (p), true });  return *this; }
    Picture& paper (juce::Path p) { shapes.push_back ({ std::move (p), false }); return *this; }
    Picture& turn (float degrees) { for (auto& s : shapes) s.path.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (degrees))); return *this; }
};

juce::Path rect (float x, float y, float w, float h, float round = 0)
{
    juce::Path p;
    if (round > 0) p.addRoundedRectangle (x, y, w, h, round); else p.addRectangle (x, y, w, h);
    return p;
}
juce::Path circle (float x, float y, float r) { juce::Path p; p.addEllipse (x - r, y - r, 2 * r, 2 * r); return p; }
juce::Path through (std::initializer_list<juce::Point<float>> points)
{
    juce::Path p;
    p.startNewSubPath (*points.begin());
    for (auto* pt = points.begin() + 1; pt != points.end(); ++pt) p.lineTo (*pt);
    return p;
}
juce::Path stroked (const juce::Path& p, float thick)
{
    juce::Path out;
    juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (out, p);
    return out;
}
juce::Path line (std::initializer_list<juce::Point<float>> points, float thick) { return stroked (through (points), thick); }
juce::Path shape (std::initializer_list<juce::Point<float>> points, float round = 0)
{
    auto p = through (points);
    p.closeSubPath();
    return round > 0 ? p.createPathWithRoundedCorners (round) : p;
}

// Guitars stand upright with the neck's end of the body at 0, and are turned afterwards.
void neck (Picture& p, float length, int pegs, bool bothSides)
{
    p.ink (rect (-1.25f, -length, 2.5f, length + 3));
    p.ink (shape ({ { -1.5f, -length + 0.5f }, { -2.3f, -length - 5.5f }, { 2.0f, -length - 6.5f }, { 1.5f, -length + 0.5f } }, 0.6f));
    for (int i = 0; i < pegs; ++i)
    {
        const float y = -length - 1.2f - (float) i * 1.9f;
        p.ink (rect (-4.2f, y, 2.4f, 1.1f, 0.4f));
        if (bothSides) p.ink (rect (1.8f, y, 2.4f, 1.1f, 0.4f));
    }
}

Picture electric()
{
    Picture p;
    juce::Path b;
    b.startNewSubPath (-1.6f, 0.6f);
    b.cubicTo (-2.2f, -2.4f, -5.2f, -4.4f, -6.2f, -2.6f);     // the long horn
    b.cubicTo (-7.2f, -0.4f, -4.8f, 1.8f, -4.9f, 4.0f);
    b.cubicTo (-5.1f, 6.0f, -7.4f, 7.0f, -7.0f, 10.0f);
    b.cubicTo (-6.3f, 14.0f, 6.3f, 14.0f, 7.0f, 10.0f);
    b.cubicTo (7.4f, 7.0f, 5.1f, 6.0f, 4.9f, 4.0f);
    b.cubicTo (4.8f, 2.2f, 6.4f, 0.6f, 5.4f, -0.8f);          // the short one
    b.cubicTo (4.4f, -2.0f, 2.4f, -0.6f, 1.6f, 0.6f);
    b.closeSubPath();
    p.ink (b);
    neck (p, 14, 3, false);
    p.paper (rect (-2.7f, 3.4f, 5.4f, 1.3f)).paper (rect (-2.7f, 6.4f, 5.4f, 1.3f)).paper (rect (-2.1f, 9.6f, 4.2f, 1.1f));
    return p.turn (42);
}

Picture singlecut()
{
    Picture p;
    juce::Path b;
    b.startNewSubPath (-1.6f, 0.2f);
    b.cubicTo (-5.8f, -1.8f, -7.6f, 1.8f, -5.4f, 4.4f);
    b.cubicTo (-4.8f, 5.4f, -8.0f, 6.8f, -7.4f, 10.0f);
    b.cubicTo (-6.4f, 14.6f, 6.4f, 14.6f, 7.4f, 10.0f);
    b.cubicTo (8.0f, 6.8f, 5.0f, 5.6f, 5.2f, 4.2f);
    b.cubicTo (5.5f, 2.8f, 7.0f, 1.4f, 6.2f, -0.2f);          // the one horn
    b.cubicTo (5.2f, -1.2f, 4.0f, 2.2f, 1.6f, 2.4f);
    b.closeSubPath();
    p.ink (b);
    neck (p, 13, 2, true);
    p.paper (rect (-2.5f, 4.0f, 5.0f, 2.0f, 0.3f)).paper (rect (-2.5f, 7.6f, 5.0f, 2.0f, 0.3f)).paper (rect (-2.6f, 11.0f, 5.2f, 0.9f));
    return p.turn (42);
}

Picture vguitar()
{
    Picture p;
    p.ink (shape ({ { -2.0f, -0.5f }, { -8.6f, 14.0f }, { -4.6f, 15.4f }, { 0.0f, 8.4f }, { 4.6f, 15.4f }, { 8.6f, 14.0f }, { 2.0f, -0.5f } }, 1.2f));
    neck (p, 13, 3, false);
    p.paper (rect (-2.0f, 2.6f, 4.0f, 1.2f)).paper (rect (-2.0f, 5.2f, 4.0f, 1.2f));
    return p.turn (42);
}

Picture acoustic()
{
    Picture p;
    juce::Path b;
    b.startNewSubPath (0, -1.2f);
    b.cubicTo (-6.6f, -1.6f, -6.6f, 3.0f, -5.0f, 5.2f);
    b.cubicTo (-9.4f, 7.4f, -8.8f, 15.4f, 0, 15.4f);
    b.cubicTo (8.8f, 15.4f, 9.4f, 7.4f, 5.0f, 5.2f);
    b.cubicTo (6.6f, 3.0f, 6.6f, -1.6f, 0, -1.2f);
    b.closeSubPath();
    p.ink (b);
    neck (p, 12, 2, true);
    p.paper (circle (0, 5.4f, 2.3f)).paper (rect (-2.8f, 10.6f, 5.6f, 1.3f, 0.4f));
    return p.turn (42);
}

Picture bass()
{
    Picture p;
    juce::Path b;
    b.startNewSubPath (-1.4f, 0.8f);
    b.cubicTo (-1.8f, -3.2f, -4.8f, -5.6f, -5.6f, -3.8f);     // a longer horn and neck, a slimmer body
    b.cubicTo (-6.4f, -1.4f, -4.0f, 1.4f, -4.1f, 3.6f);
    b.cubicTo (-4.3f, 5.4f, -5.9f, 6.2f, -5.6f, 8.6f);
    b.cubicTo (-5.0f, 12.0f, 5.0f, 12.0f, 5.6f, 8.6f);
    b.cubicTo (5.9f, 6.2f, 4.3f, 5.4f, 4.1f, 3.6f);
    b.cubicTo (4.0f, 1.8f, 5.4f, 0.0f, 4.4f, -1.4f);
    b.cubicTo (3.4f, -2.4f, 2.0f, -0.6f, 1.4f, 0.8f);
    b.closeSubPath();
    p.ink (b);
    p.ink (rect (-1.3f, -20, 2.6f, 23));
    p.ink (shape ({ { -1.6f, -19.4f }, { -2.8f, -27 }, { 2.0f, -27.6f }, { 1.6f, -19.4f } }, 0.8f));
    for (int i = 0; i < 4; ++i) p.ink (rect (-5.6f, -21.8f - (float) i * 1.75f, 3.4f, 1.15f, 0.4f));   // four big pegs
    p.paper (rect (-2.3f, 4.2f, 4.6f, 1.7f));
    return p.turn (42);
}

Picture amp()
{
    Picture p;
    p.ink (line ({ { 8, 3 }, { 8, 1 }, { 16, 1 }, { 16, 3 } }, 1.5f));
    p.ink (rect (1, 3, 22, 19, 2.2f));
    p.paper (rect (3, 5, 18, 2.6f, 0.8f));
    for (float x : { 5.4f, 8.6f, 11.8f, 18.6f }) p.ink (circle (x, 6.3f, 0.85f));
    p.paper (circle (12, 14.8f, 5.7f)).ink (circle (12, 14.8f, 4.5f)).paper (circle (12, 14.8f, 1.9f));
    return p;
}

Picture mic()
{
    Picture p;
    p.ink (circle (0, -8, 5.4f));
    p.paper (rect (-6, -5.4f, 12, 1.2f));
    p.ink (rect (-4.4f, -4.2f, 8.8f, 2.6f, 0.8f));
    p.ink (shape ({ { -3.5f, -0.9f }, { 3.5f, -0.9f }, { 1.9f, 13 }, { -1.9f, 13 } }, 0.8f));
    p.paper (rect (-0.8f, 1.6f, 1.6f, 3.0f, 0.7f));
    return p.turn (40);
}

void keys (Picture& p, float x, float y, float w, float h, int whites, std::initializer_list<int> blacksAfter)
{
    const float gap = 0.9f, kw = (w - gap * (float) (whites - 1)) / (float) whites;
    for (int i = 0; i < whites; ++i) p.paper (rect (x + (float) i * (kw + gap), y, kw, h, 0.4f));
    for (int i : blacksAfter) p.ink (rect (x + (float) i * (kw + gap) - gap * 0.5f - 1.35f, y - 0.2f, 2.7f, h * 0.6f, 0.3f));
}

Picture piano()
{
    Picture p;
    p.ink (rect (0, 3, 24, 18, 2));
    keys (p, 1.8f, 5, 20.4f, 14.2f, 5, { 1, 2, 4 });
    return p;
}

Picture synth()
{
    Picture p;
    p.ink (rect (0, 4, 26, 16, 2));
    p.paper (rect (2, 6, 7.4f, 3.6f, 0.6f));
    for (float x : { 12.2f, 16.0f, 19.8f, 23.0f }) p.paper (circle (x, 7.8f, 1.15f));
    keys (p, 2, 11.6f, 22, 6.6f, 8, { 1, 2, 4, 5, 6 });
    return p;
}

Picture strings()
{
    Picture p;
    juce::Path b;
    b.startNewSubPath (0, -1.4f);
    b.cubicTo (-5.8f, -1.8f, -6.0f, 2.2f, -4.6f, 3.6f);
    b.cubicTo (-2.6f, 4.4f, -2.6f, 6.6f, -4.8f, 7.4f);
    b.cubicTo (-7.6f, 9.2f, -6.8f, 14.4f, 0, 14.4f);
    b.cubicTo (6.8f, 14.4f, 7.6f, 9.2f, 4.8f, 7.4f);
    b.cubicTo (2.6f, 6.6f, 2.6f, 4.4f, 4.6f, 3.6f);
    b.cubicTo (6.0f, 2.2f, 5.8f, -1.8f, 0, -1.4f);
    b.closeSubPath();
    p.ink (b);
    p.ink (rect (-1.0f, -10, 2, 11)).ink (circle (0, -11, 1.9f));
    p.paper (line ({ { -2.5f, 4.2f }, { -2.8f, 7.6f } }, 0.9f)).paper (line ({ { 2.5f, 4.2f }, { 2.8f, 7.6f } }, 0.9f));
    p.paper (rect (-1.1f, 9.0f, 2.2f, 3.6f, 0.5f));
    p.ink (line ({ { 9.4f, -11 }, { 9.4f, 13 } }, 1.25f)).ink (rect (9.0f, 9.4f, 2.6f, 3.0f, 0.5f));   // the bow
    return p.turn (32);
}

Picture brass()
{
    Picture p;
    juce::Path bell;
    bell.startNewSubPath (14, 8.2f);
    bell.cubicTo (19, 8.2f, 21.6f, 6.4f, 23.6f, 2.6f);
    bell.lineTo (25.2f, 2.6f); bell.lineTo (25.2f, 16.4f); bell.lineTo (23.6f, 16.4f);
    bell.cubicTo (21.6f, 12.6f, 19, 10.8f, 14, 10.8f);
    bell.closeSubPath();
    p.ink (bell);
    p.ink (rect (0.4f, 8.6f, 15, 1.9f)).ink (rect (-1.2f, 7.4f, 2.0f, 4.3f, 0.6f));
    juce::Path loop; loop.addRoundedRectangle (4.6f, 9.6f, 12.6f, 6.6f, 3.2f);
    p.ink (stroked (loop, 1.9f));
    for (float x : { 7.4f, 10.6f, 13.8f }) p.ink (rect (x - 1.0f, 5.0f, 2.0f, 12.0f, 0.5f)).ink (rect (x - 1.4f, 3.2f, 2.8f, 1.2f, 0.5f));
    return p.turn (-14);
}

Picture sax()
{
    Picture p;
    juce::Path tube;   // the body widens on its way down and round into the bell
    tube.startNewSubPath (5.4f, 2.6f);
    tube.lineTo (7.4f, 2.6f);
    tube.cubicTo (8.2f, 8, 8.6f, 13, 9.4f, 16.4f);
    tube.cubicTo (10.0f, 19.4f, 13.6f, 19.2f, 13.8f, 16.0f);
    tube.lineTo (13.6f, 10.4f);
    tube.lineTo (11.8f, 7.8f);
    tube.lineTo (20.8f, 7.2f);
    tube.lineTo (19.2f, 10.2f);
    tube.lineTo (19.4f, 16.6f);
    tube.cubicTo (19.0f, 25.4f, 6.8f, 26.0f, 5.4f, 17.6f);
    tube.closeSubPath();
    p.ink (tube);
    p.ink (line ({ { 6.4f, 3.2f }, { 5.6f, 0.9f }, { 2.6f, 0.5f }, { 0.4f, 2.4f } }, 1.8f));   // the neck and mouthpiece
    for (float y : { 7.0f, 10.4f, 13.8f }) p.paper (circle (6.9f + (y - 7.0f) * 0.07f, y, 0.85f));
    p.paper (circle (12.6f, 21.2f, 1.0f)).paper (circle (16.4f, 18.8f, 1.0f));
    return p;
}

Picture drums()
{
    Picture p;
    p.ink (line ({ { 2, 0.8f }, { 13, 9 } }, 1.7f)).ink (line ({ { 22, 0.8f }, { 11, 9 } }, 1.7f));
    p.ink (circle (2, 0.8f, 1.35f)).ink (circle (22, 0.8f, 1.35f));
    juce::Path shell;
    shell.startNewSubPath (2, 11); shell.lineTo (22, 11); shell.lineTo (22, 18.6f);
    shell.cubicTo (22, 23.2f, 2, 23.2f, 2, 18.6f); shell.closeSubPath();
    p.ink (shell);
    juce::Path skin; skin.addEllipse (2, 7.4f, 20, 7.2f);
    p.ink (skin);
    juce::Path inner; inner.addEllipse (4, 8.7f, 16, 4.6f);
    p.paper (inner);
    p.ink (line ({ { 7.5f, 5 }, { 12.5f, 10.8f } }, 1.5f)).ink (line ({ { 16.5f, 5 }, { 11.5f, 10.8f } }, 1.5f));
    for (float x : { 5.2f, 12.0f, 18.8f }) p.paper (rect (x - 0.6f, x == 12.0f ? 16.2f : 15.2f, 1.2f, 4.0f, 0.5f));
    return p;
}

Picture percussion()
{
    Picture p;   // a pair of congas
    auto conga = [&p] (float x, float top, float w, float h)
    {
        juce::Path body;
        body.startNewSubPath (x - w * 0.5f, top);
        body.cubicTo (x - w * 0.66f, top + h * 0.4f, x - w * 0.5f, top + h * 0.75f, x - w * 0.32f, top + h);
        body.lineTo (x + w * 0.32f, top + h);
        body.cubicTo (x + w * 0.5f, top + h * 0.75f, x + w * 0.66f, top + h * 0.4f, x + w * 0.5f, top);
        body.closeSubPath();
        juce::Path rim, skin;
        rim.addEllipse (x - w * 0.5f, top - 2.2f, w, 4.4f);
        skin.addEllipse (x - w * 0.36f, top - 1.2f, w * 0.72f, 2.4f);
        p.ink (body).ink (rim).paper (skin);
        p.paper (rect (x - w * 0.52f, top + 4.4f, w * 1.04f, 1.2f));
    };
    conga (6.6f, 6.0f, 10.0f, 17.0f);
    conga (18.2f, 3.0f, 11.0f, 20.0f);
    return p;
}

Picture loopArrows()
{
    Picture p;
    for (int half = 0; half < 2; ++half)
    {
        juce::Path arc; arc.addCentredArc (0, 0, 9, 9, 0, juce::degreesToRadians (-70.0f), juce::degreesToRadians (62.0f), true);
        auto ring = stroked (arc, 2.7f);
        const float a = juce::degreesToRadians (62.0f), x = 9 * std::sin (a), y = -9 * std::cos (a);
        juce::Path head = shape ({ { -4.6f, -0.8f }, { 4.6f, -0.8f }, { 0, 5.6f } }, 0.5f);
        head.applyTransform (juce::AffineTransform::rotation (a - juce::MathConstants<float>::halfPi * 0.28f).translated (x, y));
        const auto turn = juce::AffineTransform::rotation ((float) half * juce::MathConstants<float>::pi);
        ring.applyTransform (turn); head.applyTransform (turn);
        p.ink (ring).ink (head);
    }
    return p;
}

Picture fx()
{
    auto star = [] (float x, float y, float r)
    {
        juce::Path s;
        s.startNewSubPath (x, y - r);
        for (int i = 1; i <= 4; ++i)
        {
            const float a = juce::MathConstants<float>::halfPi * (float) i;
            s.quadraticTo (x + std::sin (a - juce::MathConstants<float>::pi * 0.25f) * r * 0.16f, y - std::cos (a - juce::MathConstants<float>::pi * 0.25f) * r * 0.16f,
                           x + std::sin (a) * r, y - std::cos (a) * r);
        }
        s.closeSubPath();
        return s;
    };
    Picture p;
    p.ink (star (9.5f, 13.5f, 10)).ink (star (19.6f, 5.2f, 5.2f)).ink (star (20.4f, 20.0f, 3.6f));
    return p;
}

Picture note()
{
    Picture p;
    for (float x : { 4.4f, 17.0f })
    {
        juce::Path head; head.addEllipse (-4.2f, -3.1f, 8.4f, 6.2f);
        head.applyTransform (juce::AffineTransform::rotation (-0.35f).translated (x, x < 10 ? 20.0f : 17.6f));
        p.ink (head);
    }
    p.ink (rect (6.4f, 4.4f, 1.9f, 15.4f)).ink (rect (19.0f, 2.0f, 1.9f, 15.4f));
    p.ink (shape ({ { 6.4f, 3.4f }, { 20.9f, 0.4f }, { 20.9f, 5.4f }, { 6.4f, 8.4f } }));
    return p;
}

const Picture& picture (const juce::String& id)
{
    static const std::map<juce::String, Picture> pictures {
        { "electric", electric() }, { "singlecut", singlecut() }, { "vguitar", vguitar() }, { "acoustic", acoustic() }, { "bass", bass() }, { "amp", amp() },
        { "mic", mic() }, { "piano", piano() }, { "synth", synth() }, { "strings", strings() }, { "brass", brass() }, { "sax", sax() }, { "drums", drums() },
        { "percussion", percussion() }, { "loop", loopArrows() }, { "fx", fx() }, { "note", note() },
    };
    const auto it = pictures.find (id);
    return it != pictures.end() ? it->second : pictures.at ("note");
}
}

void draw (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& id, juce::Colour ink, juce::Colour paper)
{
    const auto& p = picture (id);
    juce::Rectangle<float> all;
    for (auto& s : p.shapes) all = all.isEmpty() ? s.path.getBounds() : all.getUnion (s.path.getBounds());
    if (all.isEmpty() || area.isEmpty()) return;
    const float scale = juce::jmin (area.getWidth() / all.getWidth(), area.getHeight() / all.getHeight());
    const auto fit = juce::AffineTransform::translation (-all.getCentreX(), -all.getCentreY()).scaled (scale).translated (area.getCentreX(), area.getCentreY());
    for (auto& s : p.shapes) { g.setColour (s.ink ? ink : paper); g.fillPath (s.path, fit); }
}
}

// ================================================================ in the lane
void LayerIconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const auto paper = over ? Theme::panel2.contrasting (down ? 0.16f : 0.08f) : Theme::panel2;
    g.setColour (paper); g.fillRoundedRectangle (r, 5);
    g.setColour (over ? Theme::accent : Theme::line2); g.drawRoundedRectangle (r, 5, 1);
    LayerIcons::draw (g, r.reduced (2.5f), id, Theme::text, paper.withAlpha (1.0f));
}

// ================================================================ the picker
struct LayerIconPicker::Cell : juce::Button
{
    Cell (const juce::String& iconId, const juce::String& drawn, const juce::String& text, bool isCurrent) : juce::Button (text), id (iconId), picture (drawn), current (isCurrent) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2);
        const auto paper = over ? Theme::panel2.contrasting (down ? 0.16f : 0.08f) : Theme::panel2;
        g.setColour (paper); g.fillRoundedRectangle (r, 6);
        g.setColour (current || over ? Theme::accent : Theme::line2); g.drawRoundedRectangle (r, 6, current ? 2.0f : 1.0f);
        auto area = getLocalBounds().reduced (6, 5);
        const auto words = area.removeFromBottom (15);
        LayerIcons::draw (g, area.toFloat().withSizeKeepingCentre (30, 30), picture, Theme::text, paper.withAlpha (1.0f));
        g.setColour (current ? Theme::text : Theme::muted);
        g.setFont (juce::FontOptions (11.0f, current ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (getName(), words, juce::Justification::centred, 1, 0.8f);
    }
    juce::String id, picture; bool current;
};

// An input the layer can record from (2.4.6)
struct LayerIconPicker::InputCell : juce::Button
{
    InputCell (const juce::String& text, bool isCurrent) : juce::Button (text), current (isCurrent) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2);
        const auto paper = over ? Theme::panel2.contrasting (down ? 0.16f : 0.08f) : Theme::panel2;
        g.setColour (paper); g.fillRoundedRectangle (r, 5);
        g.setColour (current || over ? Theme::accent : Theme::line2); g.drawRoundedRectangle (r, 5, current ? 2.0f : 1.0f);
        g.setColour (current ? Theme::text : Theme::muted);
        g.setFont (juce::FontOptions (12.0f, current ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (getName(), getLocalBounds().reduced (8, 2), juce::Justification::centred, 1, 0.8f);
    }
    bool current;
};

void LayerIconPicker::setInputs (const juce::StringArray& names, int current, const juce::String& standard, const juce::String& device)
{
    inputs.clear();
    inputDevice.setText (device, juce::dontSendNotification);
    inputDevice.setFont (juce::FontOptions (12.0f));
    inputDevice.setColour (juce::Label::textColourId, Theme::muted);
    inputDevice.setJustificationType (juce::Justification::centredRight);
    inputDevice.setMinimumHorizontalScale (0.7f);
    inputDevice.setTooltip (TRANS ("The audio interface these inputs are on (SETTINGS has it)"));
    addAndMakeVisible (inputDevice);
    inputTitle.setText (names.isEmpty() ? TRANS ("No inputs enabled") : TRANS ("Record LAYER from").replace ("LAYER", layer), juce::dontSendNotification);
    inputTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    inputTitle.setColour (juce::Label::textColourId, names.isEmpty() ? Theme::muted : Theme::text);
    addAndMakeVisible (inputTitle);
    auto add = [&] (int input, const juce::String& text, const juce::String& tip)
    {
        auto* c = inputs.add (new InputCell (text, input == current));
        c->setTooltip (tip);
        c->onClick = [this, input]
        {
            const auto choose = onInput;
            const bool every = everyRiff.isVisible() && everyRiff.getToggleState();
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
            if (choose) choose (input, every);
        };
        addAndMakeVisible (c);
    };
    const auto own = TRANS ("The layer has this input from now on, and is armed");
    if (! names.isEmpty()) add (LayerMix::defaultInput, TRANS ("Default (INPUT)"), TRANS ("The input chosen under INPUT at the bottom, now NAME").replace ("NAME", standard));
    for (int i = 0; i < names.size(); ++i) add (i, names[i], own);
    if (names.size() > 1) add (LayerMix::mixInput, TRANS ("Mix of first two"), own);
    if (current >= names.size()) add (current, TRANS ("input NUM (not switched on)").replace ("NUM", juce::String (current + 1)), TRANS ("The layer's input, but it isn't on: SETTINGS has the inputs"));
    const int was = inputHeight;
    inputHeight = 8 + 24 + ((inputs.size() + inputColumns - 1) / inputColumns) * inputH;
    setSize (getWidth(), getHeight() - was + inputHeight);
}

LayerIconPicker::LayerIconPicker (const juce::String& layerName, const juce::String& current, int others) : layer (layerName)
{
    title.setText ("Icon for " + layerName, juce::dontSendNotification);
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (title);
    auto add = [&] (const juce::String& id, const juce::String& drawn, const juce::String& text)
    {
        auto* c = cells.add (new Cell (id, drawn, text, id == current));
        c->onClick = [this, id]
        {
            const auto choose = onChoose;
            const bool every = everyRiff.isVisible() && everyRiff.getToggleState();
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
            if (choose) choose (id, every);
        };
        addAndMakeVisible (c);
    };
    add ({}, LayerIcons::shown ({}, layerName), "By its name");
    cells[0]->setTooltip ("Goes by the layer's name: \"Bass\" gets a bass, \"Vox\" a microphone, and so on");
    for (auto& i : LayerIcons::all()) add (i.id, i.id, i.label);
    const int rows = (cells.size() + columns - 1) / columns;
    everyRiff.setButtonText (others == 1 ? "Also on the other layer called " + layerName : "Also on the other " + juce::String (others) + " layers called " + layerName);
    everyRiff.setTooltip ("Every riff has its own layers: this gives the ones with this name the same icon or input, in every riff");
    everyRiff.setToggleState (true, juce::dontSendNotification);
    everyRiff.setColour (juce::ToggleButton::textColourId, Theme::text);
    if (others > 0) addAndMakeVisible (everyRiff);
    setSize (columns * cellW + 16, 8 + 24 + rows * cellH + (others > 0 ? 34 : 6));
}

LayerIconPicker::~LayerIconPicker() = default;

void LayerIconPicker::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    if (inputHeight > 0)
    {   // 2.4.6: the inputs, under the rest
        auto in = r.removeFromBottom (inputHeight).withTrimmedTop (8);
        auto head = in.removeFromTop (24);
        const int titleW = juce::jmin (head.getWidth(), juce::GlyphArrangement::getStringWidthInt (inputTitle.getFont(), inputTitle.getText()) + 14);
        inputTitle.setBounds (head.removeFromLeft (titleW));
        inputDevice.setBounds (head);
        const int w = in.getWidth() / inputColumns;
        for (int i = 0; i < inputs.size(); ++i)
            inputs[i]->setBounds (in.getX() + (i % inputColumns) * w, in.getY() + (i / inputColumns) * inputH, w, inputH);
    }
    title.setBounds (r.removeFromTop (24));
    for (int i = 0; i < cells.size(); ++i)
        cells[i]->setBounds (r.getX() + (i % columns) * cellW, r.getY() + (i / columns) * cellH, cellW, cellH);
    everyRiff.setBounds (r.removeFromBottom (26));
}
