// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// Hardware-style skin: brushed metal, wood/leather trim, chrome knobs, cream keycaps,
// yellow LCD readouts, analog VU meters and LED ladders. Everything is drawn in code.
// =====================================================================================
namespace Theme
{
    // One layout, many looks. THE OG THEME is the hardware-rack skin; every other theme is a
    // flat palette (see apply()). modern() means "draw flat" and is true for all of them.
    enum class Style { og = 1, modernDark = 2, dracula = 3, neonTide = 4, neonArcade = 5, night = 6, light = 7, cherryBlossom = 8, snow = 9, fire = 10,
                       gardenOfWords = 11, godOfThunder = 12, fiveCm = 13, september = 14, stayAtYourHouse = 15, edgerunner = 16,
                       starryNight = 17 };
    inline Style style = Style::og;
    inline int version = 0;                    // bumps on every theme change (invalidates caches)
    inline bool modern() { return style != Style::og; }
    inline bool isLight = false;
    // Snow and Fire animate the window background.
    inline bool animated() { return style == Style::snow || style == Style::fire || style == Style::gardenOfWords
                                    || style == Style::godOfThunder || style == Style::fiveCm || style == Style::september
                                    || style == Style::stayAtYourHouse || style == Style::edgerunner || style == Style::starryNight; }

    // Panel style for the flat themes: solid, see-through glass, or frosted (blurred) glass.
    enum class PanelStyle { solid = 0, glass = 1, frosted = 2 };
    inline PanelStyle panelStyle = PanelStyle::solid;
    inline int seeThrough = 55;                               // percent, 10-80
    inline bool glassy() { return modern() && panelStyle != PanelStyle::solid; }

    // Glow: an optional halo around the riff bank, meters, monitor and input (1-10).
    inline bool glowOn = true;
    inline int glowLevel = 5;
    inline float glow() { return glowOn ? juce::jlimit (1, 10, glowLevel) / 10.0f : 0.0f; }
    inline int glowReach() { return 4 + juce::jlimit (1, 10, glowLevel) * 2; }   // halo size in px
    inline juce::String nameOf (Style s)
    {
        switch (s)
        {
            case Style::modernDark: return "Modern Dark";
            case Style::dracula:    return "Dracula";
            case Style::neonTide:   return "Neon Tide";
            case Style::neonArcade: return "Neon Arcade";
            case Style::night:      return "Night";
            case Style::light:      return "Light";
            case Style::cherryBlossom: return "Cherry Blossom";
            case Style::snow:       return "Snow";
            case Style::fire:       return "Fire";
            case Style::gardenOfWords: return "Garden of Words";
            case Style::godOfThunder:  return "God of Thunder!";
            case Style::fiveCm:        return "5cm per Second";
            case Style::september:     return "Wake me Up When September Ends";
            case Style::stayAtYourHouse: return "I really want to stay at your house";
            case Style::edgerunner:    return "The Edgerunner";
            case Style::starryNight:   return "Starry Night";
            case Style::og:
            default:                return "THE OG THEME";
        }
    }
    inline const std::vector<Style>& allStyles()
    {
        static const std::vector<Style> v { Style::og, Style::modernDark, Style::dracula, Style::neonTide, Style::neonArcade, Style::night, Style::cherryBlossom, Style::snow, Style::fire,
                                                     Style::gardenOfWords, Style::godOfThunder, Style::fiveCm, Style::september,
                                                     Style::stayAtYourHouse, Style::edgerunner, Style::starryNight, Style::light };
        return v;
    }

    // content displays
    inline juce::Colour bg { 0xff15171f }, panel { 0xff1b1e2b }, panel2 { 0xff23273a }, line { 0xff2e3348 }, line2 { 0xff454b66 };
    inline juce::Colour text { 0xffece6d6 }, muted { 0xff9b98a8 }, accent { 0xfff5c518 }, accent2 { 0xfff2d48a }, rec { 0xffff3b30 }, ok { 0xff57e36c };
    inline juce::Colour solo { 0xfff5c518 }, mute { 0xff6b8cff };
    // hardware surfaces (become flat panels in the flat themes)
    inline juce::Colour leather { 0xff2b1d15 }, bronzeHi { 0xff6b4e3a }, bronzeLo { 0xff3c2a1f }, steelHi { 0xffb9b6b0 }, steelLo { 0xff7c7974 };
    inline juce::Colour beigeHi { 0xffddd4c3 }, beigeLo { 0xffbcb19c }, keyHi { 0xffefe9dc }, keyLo { 0xffcfc6b3 }, keyText { 0xff1d1b18 };
    inline juce::Colour lcd { 0xfff2dc1b }, lcdText { 0xff1f1b02 }, ink { 0xff2a2520 };
    // views
    inline juce::Colour screen { 0xff07080c }, rulerBg { 0xffe9e6df }, rulerInk { 0xff1a1a1a }, trackBg { 0xff111420 };
    inline juce::Colour cellEmpty { 0xfff1efe9 }, cellFill { 0xfffbfaf6 }, cellText { 0xff141414 }, blockText { 0xff111111 };
    inline juce::Colour notesBg { 0xfff2e24a }, notesText { 0xff1d1a10 }, sidePanelHi { 0xff20243a }, sidePanelLo { 0xff15182a }, sidePanelLine { 0xff5d6070 };
    // flat-theme details (all derived from the palette in apply())
    inline juce::Colour fieldBg { 0xff0d0d0f }, hover { 0xff2a2a30 }, onAccent { 0xff1a1205 }, thumb { 0xff9ec5ff }, labelStrip { 0xff141416 };
    inline juce::Colour knobHi { 0xff4a4a52 }, knobLo { 0xff1b1b1f }, knobRim { 0xff55555e };
    inline juce::Colour goldHi { 0xfff2d48a }, goldLo { 0xff9a7428 }, goldRim { 0xffc9a24a }, goldInk { 0xff1a1205 };
    inline juce::Colour ampHi { 0xff2a2520 }, ampLo { 0xff1d1a17 }, ampBorder { 0xff4a3d2c }, ampTitle { 0xffffcf70 };
    inline juce::Colour stepSoft { 0xffb37a14 }, stepOff { 0xff2a2a30 }, stepOffBeat { 0xff313139 }, gridBar { 0xff34343c }, gridBeat { 0xff222227 };
    inline juce::Colour toggleOff { 0xff333333 }, toggleOffRim { 0xff444444 }, toggleKnob { 0xff777777 }, meterBg { 0xff0a0b0d }, vuFace { 0xff0b0b0c };
    inline std::array<juce::uint32, 8> tracks { 0xff59c96b, 0xffff8a3d, 0xffa07cff, 0xfff0d43a, 0xff4ec9e6, 0xffff6b9a, 0xff9fd356, 0xffe8e6e3 };

    inline juce::Colour trackColour (int i) { return juce::Colour (tracks[(size_t) (i % 8)]); }
    // readable text on top of a coloured fill
    inline juce::Colour textOn (juce::Colour fill) { return fill.getPerceivedBrightness() > 0.58f ? juce::Colour (0xff141414) : juce::Colours::white; }

    struct Palette
    {
        juce::uint32 bg, panel, panel2, line, line2, text, muted, accent, accent2, rec, ok, thumb;
        bool light;
        std::array<juce::uint32, 8> tracks;
    };

    inline Palette paletteFor (Style s)
    {
        switch (s)
        {
            case Style::dracula:     // https://draculatheme.com: background, current line, comment, purple, pink...
                return { 0xff21222c, 0xff282a36, 0xff343746, 0xff3b3e51, 0xff6272a4, 0xfff8f8f2, 0xffa4acd4, 0xffbd93f9, 0xffff79c6,
                         0xffff5555, 0xff50fa7b, 0xff8be9fd, false,
                         { 0xff8be9fd, 0xff50fa7b, 0xffffb86c, 0xffff79c6, 0xffbd93f9, 0xffff5555, 0xfff1fa8c, 0xfff8f8f2 } };
            case Style::neonTide:    // colorhunt 0b132b 1c2541 3a506b 5bc0be
                return { 0xff0b132b, 0xff1c2541, 0xff233054, 0xff2a3a5e, 0xff3a506b, 0xffe8f1f5, 0xff8ea3b8, 0xff5bc0be, 0xff6fffe9,
                         0xffff5d73, 0xff3ddc97, 0xff6fffe9, false,
                         { 0xff5bc0be, 0xff6fffe9, 0xffffd166, 0xffef476f, 0xff9b8cff, 0xffff9f1c, 0xff3ddc97, 0xffe8f1f5 } };
            case Style::neonArcade:  // colorhunt 16115e 3730aa ff653f ffc85c
                return { 0xff0e0a3f, 0xff16115e, 0xff221a80, 0xff2a2391, 0xff3730aa, 0xfff5f3ff, 0xffaaa5dc, 0xffff653f, 0xffffc85c,
                         0xffff3b5c, 0xff5cffb0, 0xffffc85c, false,
                         { 0xffff653f, 0xffffc85c, 0xff5ce1ff, 0xffff5cc8, 0xff9b8cff, 0xff5cffb0, 0xffff9f5c, 0xfff5f3ff } };
            case Style::night:       // colorhunt 1d356d 52366f 86396e c23e73
                return { 0xff0f1934, 0xff15234a, 0xff1d356d, 0xff243f78, 0xff52366f, 0xffe9e6f5, 0xff9d97bd, 0xffc23e73, 0xffe0789f,
                         0xffff4d6d, 0xff4ade80, 0xffc9a7e8, false,
                         { 0xffc23e73, 0xff7aa2ff, 0xffe0789f, 0xff86c5da, 0xffb48cff, 0xffffb86b, 0xff6ee7b7, 0xffe9e6f5 } };
            case Style::cherryBlossom:   // colorhunt f4f0eb d5b0b0 3b3b5e 1a1d46: navy dusk, cream text, blossom-pink accents
                return { 0xff141738, 0xff1a1d46, 0xff252957, 0xff2c3060, 0xff3b3b5e, 0xfff4f0eb, 0xffb7adbd, 0xffd5b0b0, 0xfff4f0eb,
                         0xffff6f86, 0xff8fd8b0, 0xffd5b0b0, false,
                         { 0xffeaa6bb, 0xff9fb6ea, 0xfff4f0eb, 0xffd5b0b0, 0xffb8a2dd, 0xff8fd1c1, 0xfff2c48d, 0xffc7a3d6 } };
            case Style::snow:            // winter night: deep blue, ice and white
                return { 0xff0b1424, 0xff13213a, 0xff1b2c4a, 0xff253a5c, 0xff35507a, 0xffeef6ff, 0xff9fb3cc, 0xff9fdcff, 0xffe6f4ff,
                         0xffff6b81, 0xff7ee0b8, 0xffcfeaff, false,
                         { 0xff9fdcff, 0xffc9b8ff, 0xff8fe3d0, 0xffffc6d9, 0xfff4e3a1, 0xff7fb4ff, 0xffe6f4ff, 0xffa8c5e0 } };
            case Style::fire:            // embers: near-black, flame orange and gold
                return { 0xff0f0705, 0xff1a0d09, 0xff26130c, 0xff3a1d12, 0xff5a2c18, 0xfffff1e0, 0xffc9a48c, 0xffff7a1a, 0xffffc24a,
                         0xffff3b30, 0xff9be15d, 0xffffb36b, false,
                         { 0xffff7a1a, 0xffffc24a, 0xffff5a4d, 0xffffe08a, 0xffe85d9c, 0xffb8e05d, 0xff5dc8e0, 0xfffff1e0 } };
            case Style::gardenOfWords:   // rain on a garden pond: deep jade, mist and pale green
                return { 0xff09161a, 0xff0f2126, 0xff152d33, 0xff1d3a40, 0xff2c5158, 0xffe6f2ef, 0xff95b2ad, 0xff7fd1b4, 0xffcfe9df,
                         0xffff6b6b, 0xff8be08b, 0xffa8e6cf,  false,
                         { 0xff7fd1b4, 0xff9fc6ff, 0xffd6e8a0, 0xffffb7a1, 0xffb9a7f0, 0xff6fc3d6, 0xffcfe9df, 0xffe0c98b } };
            case Style::godOfThunder:    // storm night: indigo dark, electric blue and violet light
                return { 0xff0b0a18, 0xff131226, 0xff1b1a35, 0xff282645, 0xff3b3863, 0xffeeeaff, 0xffa29ec6, 0xff8fb8ff, 0xffd8ccff,
                         0xffff5470, 0xff7ee0b8, 0xffb9cfff, false,
                         { 0xff8fb8ff, 0xffd8ccff, 0xfff4d35e, 0xffff8fb1, 0xff7ee0d0, 0xffb18cff, 0xffffb26b, 0xffeeeaff } };
            case Style::fiveCm:          // twilight lavender with falling cherry petals
                return { 0xff1a1430, 0xff231b3c, 0xff2d244f, 0xff382f5f, 0xff504580, 0xfffff0f5, 0xffbfb0cc, 0xffffb7c9, 0xffffe1ea,
                         0xffff6b81, 0xff8fd8b0, 0xffffc8d6, false,
                         { 0xffffb7c9, 0xffa9c4ff, 0xffffe1ea, 0xffc9b3ff, 0xff9ee3d2, 0xffffd59e, 0xfff7a1bb, 0xffe8e0ff } };
            case Style::september:       // autumn dusk: dark walnut, maple orange and gold
                return { 0xff19110b, 0xff221711, 0xff2d1f17, 0xff3c2a1e, 0xff58402c, 0xfffff3e6, 0xffc4a88f, 0xffe8833a, 0xfff2c14e,
                         0xffff5a4d, 0xffa8d672, 0xfff0b27a, false,
                         { 0xffe8833a, 0xfff2c14e, 0xffc8401c, 0xffa8d672, 0xffd9902c, 0xff8fb8d9, 0xffe2a37a, 0xfffff3e6 } };
            case Style::stayAtYourHouse: // 18099c e1c4eb 952dab b16fc6 726074: the Earth seen from the Moon
                return { 0xff0a0624, 0xff110b33, 0xff191045, 0xff241757, 0xff18099c, 0xfff6ecf9, 0xffad9db3, 0xffb16fc6, 0xffe1c4eb,
                         0xffff5c8a, 0xff7ee0b8, 0xffe1c4eb, false,
                         { 0xffb16fc6, 0xff8fa2ff, 0xffe1c4eb, 0xffd06ae6, 0xff9ee3d2, 0xffffd59e, 0xff6f7cff, 0xfff6ecf9 } };
            case Style::edgerunner:      // 102a38 e9ce24 4abdb5 258ea7: night city, neon yellow and teal
                return { 0xff07141c, 0xff0c1f2a, 0xff102a38, 0xff16384a, 0xff258ea7, 0xffeaf7f6, 0xff8fb0b6, 0xffe9ce24, 0xff4abdb5,
                         0xffff3b5c, 0xff5ee6a0, 0xff4abdb5, false,
                         { 0xffe9ce24, 0xff4abdb5, 0xffff4f8b, 0xff3fb5d6, 0xffb98cff, 0xffff9f3d, 0xff7ee0a0, 0xffeaf7f6 } };
            case Style::starryNight:     // colorhunt 0b132b 1c2541 3a506b 5bc0be under a black, starry sky
                return { 0xff04070f, 0xff0b132b, 0xff141d38, 0xff1c2541, 0xff3a506b, 0xffeef4f8, 0xff8ea3b8, 0xff5bc0be, 0xffcfe8ef,
                         0xffff5d73, 0xff3ddc97, 0xff5bc0be, false,
                         { 0xff5bc0be, 0xffcfe8ef, 0xffffd166, 0xffef476f, 0xff9b8cff, 0xffff9f1c, 0xff3ddc97, 0xff7fa7d9 } };
            case Style::light:
                return { 0xfff3f4f7, 0xffffffff, 0xffeef0f4, 0xffe1e4ea, 0xffc9ced8, 0xff1f2430, 0xff6b7280, 0xff2563eb, 0xffd97706,
                         0xffdc2626, 0xff16a34a, 0xff2563eb, true,
                         { 0xff2563eb, 0xffd97706, 0xffdb2777, 0xff16a34a, 0xff7c3aed, 0xffea580c, 0xff0891b2, 0xff475569 } };
            case Style::modernDark:
            case Style::og:
            default:                 // RiffForge's first design
                return { 0xff111113, 0xff18181b, 0xff1f1f23, 0xff2b2b31, 0xff3a3a42, 0xffecebe8, 0xff8d8c93, 0xffffb020, 0xfff2d48a,
                         0xffff4f4f, 0xff4ade80, 0xff9ec5ff, false,
                         { 0xffffb020, 0xff5ec8ff, 0xffff6b9a, 0xff8bd450, 0xffb48cff, 0xffff8a3d, 0xff3ee0c0, 0xffe8e6e3 } };
        }
    }

    inline void apply (Style s)
    {
        style = s; ++version;
        using C = juce::Colour;
        if (s == Style::og)
        {
            isLight = false;
            bg = C (0xff15171f); panel = C (0xff1b1e2b); panel2 = C (0xff23273a); line = C (0xff2e3348); line2 = C (0xff454b66);
            text = C (0xffece6d6); muted = C (0xff9b98a8); accent = C (0xfff5c518); accent2 = C (0xfff2d48a); rec = C (0xffff3b30); ok = C (0xff57e36c);
            solo = C (0xfff5c518); mute = C (0xff6b8cff);
            leather = C (0xff2b1d15); bronzeHi = C (0xff6b4e3a); bronzeLo = C (0xff3c2a1f); steelHi = C (0xffb9b6b0); steelLo = C (0xff7c7974);
            beigeHi = C (0xffddd4c3); beigeLo = C (0xffbcb19c); keyHi = C (0xffefe9dc); keyLo = C (0xffcfc6b3); keyText = C (0xff1d1b18);
            lcd = C (0xfff2dc1b); lcdText = C (0xff1f1b02); ink = C (0xff2a2520);
            screen = C (0xff07080c); rulerBg = C (0xffe9e6df); rulerInk = C (0xff1a1a1a); trackBg = C (0xff111420);
            cellEmpty = C (0xfff1efe9); cellFill = C (0xfffbfaf6); cellText = C (0xff141414); blockText = C (0xff111111);
            notesBg = C (0xfff2e24a); notesText = C (0xff1d1a10); sidePanelHi = C (0xff20243a); sidePanelLo = C (0xff15182a); sidePanelLine = C (0xff5d6070);
            gridBar = C (0xff34343c); gridBeat = C (0xff222227); meterBg = C (0xff0a0b0d); thumb = C (0xffe9e4d8);
            tracks = { 0xff59c96b, 0xffff8a3d, 0xffa07cff, 0xfff0d43a, 0xff4ec9e6, 0xffff6b9a, 0xff9fd356, 0xffe8e6e3 };
            return;
        }
        const auto p = paletteFor (s);
        isLight = p.light;
        bg = C (p.bg); panel = C (p.panel); panel2 = C (p.panel2); line = C (p.line); line2 = C (p.line2);
        text = C (p.text); muted = C (p.muted); accent = C (p.accent); accent2 = C (p.accent2); rec = C (p.rec); ok = C (p.ok);
        solo = accent; mute = isLight ? C (0xff4f46e5) : C (0xff6b7cff); thumb = C (p.thumb);
        tracks = p.tracks;
        fieldBg   = isLight ? C (0xffffffff) : bg.darker (0.35f);
        hover     = isLight ? panel2.darker (0.04f) : panel2.brighter (0.08f);
        onAccent  = textOn (accent);
        labelStrip = isLight ? panel2 : bg.brighter (0.03f);
        // surfaces
        leather = bg; bronzeHi = bronzeLo = isLight ? panel : bg.brighter (0.02f);
        steelHi = steelLo = line; beigeHi = beigeLo = panel; keyHi = keyLo = panel2; keyText = text;
        lcd = fieldBg; lcdText = isLight ? accent.darker (0.15f) : accent; ink = muted;
        screen = isLight ? C (0xffe9ecf1) : bg.darker (0.3f);
        rulerBg = isLight ? C (0xfff7f8fa) : panel; rulerInk = muted; trackBg = isLight ? C (0xffffffff) : bg;
        cellEmpty = isLight ? C (0xfff4f5f8) : panel; cellFill = panel2; cellText = text; blockText = C (0xff111111);
        notesBg = panel2; notesText = text; sidePanelHi = sidePanelLo = panel; sidePanelLine = line;
        // knobs: dark caps for effects, accent2 caps for the amp
        knobHi = isLight ? C (0xffffffff) : panel2.brighter (0.25f);
        knobLo = isLight ? C (0xffc9ced6) : bg.darker (0.3f);
        knobRim = line2;
        goldHi = accent2.brighter (0.35f); goldLo = accent2.darker (0.45f); goldRim = accent2; goldInk = textOn (accent2);
        ampHi = panel.interpolatedWith (accent2, 0.10f); ampLo = bg.interpolatedWith (accent2, 0.05f);
        ampBorder = line2.interpolatedWith (accent2, 0.35f); ampTitle = isLight ? accent2.darker (0.2f) : accent2.brighter (0.15f);
        stepSoft = accent.interpolatedWith (panel2, 0.45f); stepOff = panel2; stepOffBeat = isLight ? panel2.darker (0.06f) : panel2.brighter (0.07f);
        gridBar = isLight ? C (0xffc5cad3) : line2; gridBeat = isLight ? C (0xffe6e9ee) : line;
        toggleOff = isLight ? C (0xffd5d9e0) : C (0xff333333); toggleOffRim = isLight ? C (0xffb8bec8) : C (0xff444444);
        toggleKnob = isLight ? C (0xffffffff) : C (0xff777777);
        meterBg = isLight ? C (0xff2a2f3a) : bg.darker (0.4f);
        vuFace = isLight ? C (0xffffffff) : bg.darker (0.35f);

        // Glass: the surfaces let the background through. Sections are the outer layer, the
        // panels and screens inside them a second, lighter layer, so the two together still
        // read as one pane. Buttons, fields, meters and knobs stay solid for readability.
        if (panelStyle != PanelStyle::solid)
        {
            const float o = 1.0f - juce::jlimit (10, 80, seeThrough) / 100.0f;
            const float inner = o * 0.45f;
            for (auto* c : { &bronzeHi, &bronzeLo, &beigeHi, &beigeLo }) *c = c->withAlpha (o);
            for (auto* c : { &panel, &panel2, &screen, &sidePanelHi, &sidePanelLo, &notesBg, &ampHi, &ampLo, &labelStrip, &cellEmpty, &rulerBg })
                *c = c->withAlpha (inner);
            trackBg = trackBg.withAlpha (inner * 0.6f);
        }
    }
}

namespace Skin
{
    // Brushed texture between two colours. Cached by the caller (see Texture).
    inline juce::Image brushed (int w, int h, juce::Colour top, juce::Colour bottom, juce::uint32 seed, float grain = 0.06f)
    {
        juce::Image img (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
        juce::Graphics g (img);
        g.setGradientFill (juce::ColourGradient (top, 0, 0, bottom, 0, (float) h, false));
        g.fillAll();
        juce::Random r ((juce::int64) seed);
        for (int y = 0; y < h; ++y)
        {
            const float a = r.nextFloat() * grain;
            g.setColour ((r.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
            const int x0 = r.nextInt (juce::jmax (1, w / 3));
            g.fillRect (x0, y, w - x0 - r.nextInt (juce::jmax (1, w / 4)), 1);
        }
        return img;
    }

    struct Texture
    {
        juce::Image img; int w = 0, h = 0;
        int ver = -1;
        void draw (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour top, juce::Colour bottom, juce::uint32 seed, float grain = 0.06f)
        {
            if (Theme::modern()) { g.setColour (top); g.fillRect (r); return; }
            if (r.getWidth() != w || r.getHeight() != h || ver != Theme::version)
            { img = brushed (r.getWidth(), r.getHeight(), top, bottom, seed, grain); w = r.getWidth(); h = r.getHeight(); ver = Theme::version; }
            g.drawImageAt (img, r.getX(), r.getY());
        }
    };

    inline void screw (juce::Graphics& g, juce::Point<float> c, float r = 5.0f, float angle = 0.6f)
    {
        if (Theme::modern()) return;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - r + 0.8f, c.y - r + 1.2f, r * 2, r * 2);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe4e2dc), c.x - r, c.y - r, juce::Colour (0xff6e6b66), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (juce::Colour (0xff4a4844));
        g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 0.8f);
        juce::Path slot; slot.addRectangle (-r * 0.75f, -0.7f, r * 1.5f, 1.4f);
        g.setColour (juce::Colour (0xff3a3834));
        g.fillPath (slot, juce::AffineTransform::rotation (angle).translated (c));
    }

    // Recessed "screen" with a chrome bezel, like the displays on a rack unit.
    inline void bezel (juce::Graphics& g, juce::Rectangle<float> r, float rad = 8.0f, juce::Colour fill = Theme::panel)
    {
        if (Theme::modern())
        {
            g.setColour (fill.getBrightness() < 0.06f ? Theme::screen : Theme::panel); g.fillRoundedRectangle (r, juce::jmin (rad, 10.0f));
            g.setColour (Theme::line); g.drawRoundedRectangle (r.reduced (0.5f), juce::jmin (rad, 10.0f), 1.0f);
            return;
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 1.5f).expanded (1), rad + 1);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd7d4ce), r.getX(), r.getY(), juce::Colour (0xff55534f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        auto in = r.reduced (3.0f);
        g.setColour (juce::Colour (0xff0c0d12));
        g.fillRoundedRectangle (in, rad - 2);
        g.setColour (fill);
        g.fillRoundedRectangle (in.reduced (1.5f), rad - 3);
    }

    // Dark strip with vertical engraved lettering at the left of each section.
    inline void sectionLabel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
    {
        if (Theme::modern())
        {
            g.setColour (Theme::labelStrip); g.fillRect (r);
            g.setColour (Theme::line); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
            juce::Graphics::ScopedSaveState s (g);
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, (float) r.getCentreX(), (float) r.getCentreY()));
            auto t = juce::Rectangle<float> ((float) r.getCentreX() - r.getHeight() / 2.0f, (float) r.getCentreY() - r.getWidth() / 2.0f, (float) r.getHeight(), (float) r.getWidth());
            const float fs = juce::jlimit (8.0f, 11.0f, r.getHeight() / (text.length() * 0.95f + 1.0f));
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (fs, juce::Font::bold).withKerningFactor (0.18f));
            g.drawText (text.toUpperCase(), t.toNearestInt(), juce::Justification::centred);
            return;
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff34353a), (float) r.getX(), 0, juce::Colour (0xff1f2024), (float) r.getRight(), 0, false));
        g.fillRect (r);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, (float) r.getCentreX(), (float) r.getCentreY()));
        auto t = juce::Rectangle<float> ((float) r.getCentreX() - r.getHeight() / 2.0f, (float) r.getCentreY() - r.getWidth() / 2.0f, (float) r.getHeight(), (float) r.getWidth());
        g.setColour (juce::Colour (0xff8d8a84));
        const float fs = juce::jlimit (8.0f, 12.0f, r.getHeight() / (text.length() * 0.95f + 1.0f));
        g.setFont (juce::FontOptions (fs, juce::Font::bold).withKerningFactor (0.15f));
        g.drawText (text.toUpperCase(), t.toNearestInt(), juce::Justification::centred);
    }

    // Steel rail between sections, with rivets.
    inline void rail (juce::Graphics& g, juce::Rectangle<int> r)
    {
        if (Theme::modern()) { g.setColour (Theme::bg); g.fillRect (r); g.setColour (Theme::line); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1); return; }
        g.setGradientFill (juce::ColourGradient (Theme::steelHi, 0, (float) r.getY(), Theme::steelLo, 0, (float) r.getBottom(), false));
        g.fillRect (r);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
        g.setColour (juce::Colours::white.withAlpha (0.4f)); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1);
        for (int x = r.getX() + 24; x < r.getRight() - 10; x += 90)
            screw (g, { (float) x, (float) r.getCentreY() }, juce::jmin (3.5f, r.getHeight() * 0.32f), (float) (x % 7));
    }

    // Engraved label for printing on metal.
    inline void engrave (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, juce::Justification j, float size = 12.0f,
                         juce::Colour c = Theme::ink, bool bold = true)
    {
        g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain).withKerningFactor (0.06f));
        g.setColour (juce::Colours::white.withAlpha (c.getBrightness() < 0.5f ? 0.35f : 0.0f));
        g.drawText (t, r.translated (0, 1), j);
        g.setColour (c);
        g.drawText (t, r, j);
    }

    inline void lcdBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (Theme::modern())
        {
            g.setColour (Theme::lcd); g.fillRoundedRectangle (r, 6);
            g.setColour (Theme::line2); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
            return;
        }
        g.setColour (juce::Colour (0xff1a1a1a)); g.fillRoundedRectangle (r, 3);
        auto in = r.reduced (1.5f);
        g.setGradientFill (juce::ColourGradient (Theme::lcd.brighter (0.15f), 0, in.getY(), Theme::lcd.darker (0.12f), 0, in.getBottom(), false));
        g.fillRoundedRectangle (in, 2);
        g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillRect (in.withHeight (1.5f));
    }

    inline void led (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour c = Theme::rec)
    {
        g.setColour (juce::Colour (0xff141414)); g.fillRoundedRectangle (r.expanded (1), 2);
        g.setColour (on ? c : c.darker (0.85f).withSaturation (0.4f)); g.fillRoundedRectangle (r, 1.5f);
        if (on) { g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (2.5f), 3); g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillRect (r.reduced (1).withHeight (1.5f)); }
    }

    // Soft halo around r (drawn behind or around a component). strength 0..1 scales with the
    // user's glow level; nothing is drawn when glow is off.
    inline void glow (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float strength, float corner = 4.0f)
    {
        const float a = Theme::glow() * juce::jlimit (0.0f, 1.0f, strength);
        if (a <= 0.005f) return;
        const int steps = 7;
        const float reach = (float) Theme::glowReach();
        // Light themes need a stronger, darker-edged glow to show at all.
        const float base = (Theme::isLight ? 0.17f : 0.13f) * a;
        for (int i = steps; i >= 1; --i)
        {
            const float t = (float) i / steps;
            const float e = reach * t;
            g.setColour (c.withAlpha (juce::jmin (1.0f, base * (1.15f - t))));
            g.fillRoundedRectangle (r.expanded (e), corner + e);
        }
    }

    // Outline-only glow (rings outside r) for things drawn on top of their neighbours.
    inline void glowRing (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float strength, float corner = 3.0f)
    {
        const float a = Theme::glow() * juce::jlimit (0.0f, 1.0f, strength);
        if (a <= 0.005f) return;
        const float reach = juce::jmin (8.0f, 2.0f + Theme::glowReach() * 0.3f);
        for (float e = 1.0f; e <= reach; e += 1.0f)
        {
            g.setColour (c.withAlpha (0.55f * a * (1.0f - e / (reach + 1.0f))));
            g.drawRoundedRectangle (r.expanded (e), corner + e, 1.2f);
        }
    }

    inline juce::Font mono (float size) { return juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold); }
}

// ---------------------------------------------------------------- look and feel
class RFLook : public juce::LookAndFeel_V4
{
public:
    RFLook() { refresh(); }

    // Re-read the palette (call after Theme::apply).
    void refresh()
    {
        using namespace Theme;
        setColour (juce::ResizableWindow::backgroundColourId, modern() ? bg : leather);
        setColour (juce::DocumentWindow::backgroundColourId, leather);
        setColour (juce::TextButton::buttonColourId, keyLo);
        setColour (juce::TextButton::buttonOnColourId, lcd);
        setColour (juce::TextButton::textColourOffId, keyText);
        setColour (juce::TextButton::textColourOnId, keyText);
        setColour (juce::ComboBox::backgroundColourId, modern() ? fieldBg : juce::Colour (0xff0e0f16));
        setColour (juce::ComboBox::outlineColourId, line2);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, muted);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff23252e));
        setColour (juce::PopupMenu::backgroundColourId, modern() ? panel.withAlpha (1.0f) : juce::Colour (0xff23252e));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, modern() ? accent.withAlpha (isLight ? 0.18f : 0.25f) : lcd);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedTextColourId, modern() ? text : lcdText);
        setColour (juce::PopupMenu::headerTextColourId, muted);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.4f));
        setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::black);
        setColour (juce::CaretComponent::caretColourId, modern() ? accent : juce::Colours::black);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::thumbColourId, thumb);
        setColour (juce::Slider::trackColourId, line2);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff0d0d0f));
        setColour (juce::Slider::textBoxTextColourId, lcdText);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff1a1a1a));
        setColour (juce::Slider::textBoxBackgroundColourId, lcd);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, lcd);
        setColour (juce::ToggleButton::tickDisabledColourId, line2);
        setColour (juce::ListBox::backgroundColourId, panel.withAlpha (1.0f));
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff6d6a66));
        setColour (juce::AlertWindow::backgroundColourId, modern() ? panel.withAlpha (1.0f) : juce::Colour (0xff23252e));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, steelLo);
        setColour (juce::TableHeaderComponent::backgroundColourId, panel2.withAlpha (1.0f));
        setColour (juce::TableHeaderComponent::textColourId, text);
        setColour (juce::TableListBox::backgroundColourId, panel.withAlpha (1.0f));
        setColour (juce::DirectoryContentsDisplayComponent::highlightColourId, accent.withAlpha (0.3f));
        auto& cs = getCurrentColourScheme();
        cs.setUIColour (ColourScheme::UIColour::windowBackground, juce::Colour (0xff23252e));
        cs.setUIColour (ColourScheme::UIColour::widgetBackground, panel2.withAlpha (1.0f));
        cs.setUIColour (ColourScheme::UIColour::menuBackground, juce::Colour (0xff23252e));
        cs.setUIColour (ColourScheme::UIColour::outline, line2);
        cs.setUIColour (ColourScheme::UIColour::defaultText, text);
        cs.setUIColour (ColourScheme::UIColour::defaultFill, keyLo);
        cs.setUIColour (ColourScheme::UIColour::highlightedFill, accent.withAlpha (0.3f));
        cs.setUIColour (ColourScheme::UIColour::highlightedText, juce::Colours::black);
        cs.setUIColour (ColourScheme::UIColour::menuText, text);
    }

    // Keycap buttons (cream), optional LED, metal tabs, colour-on mini buttons.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto& p = b.getProperties();
        if (Theme::modern())
        {
            if (p["tab"])
            {
                if (on) { g.setColour (Theme::panel2); g.fillRoundedRectangle (r, 7); g.setColour (Theme::accent); g.fillRect (r.withHeight (2).reduced (6, 0)); }
                else if (over) { g.setColour (Theme::hover.withAlpha (0.6f)); g.fillRoundedRectangle (r, 7); }
                tabLight (g, b, r);
                return;
            }
            juce::Colour fill = Theme::panel2, border = over ? Theme::line2.contrasting (0.15f) : Theme::line2;
            const float rad = p["round"] ? juce::jmin (r.getWidth(), r.getHeight()) / 2 : 7.0f;
            if (on && p["led"]) { fill = Theme::accent.withAlpha (0.08f); border = Theme::accent; }
            else if (on && p.contains ("onColour")) fill = border = juce::Colour ((juce::uint32) (juce::int64) p["onColour"]);
            else if (on) fill = border = Theme::accent;
            if (over && ! on) fill = fill.brighter (0.06f);
            if (down) fill = fill.brighter (0.12f);
            g.setColour (fill); g.fillRoundedRectangle (r, rad);
            g.setColour (border); g.drawRoundedRectangle (r, rad, 1.0f);
            return;
        }
        if (p["tab"])
        {
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xff4a4c55) : juce::Colour (0xff35363d), 0, r.getY(),
                                                     on ? juce::Colour (0xff2d2e34) : juce::Colour (0xff222328), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 3);
            g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, 3, 1);
            g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRect (r.reduced (2, 1).withHeight (1));
            tabLight (g, b, r);
            return;
        }
        if (p["round"])
        {
            const float d = juce::jmin (r.getWidth(), r.getHeight());
            auto c = r.withSizeKeepingCentre (d, d);
            g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillEllipse (c.translated (0, 1));
            auto fill = on ? juce::Colour ((juce::uint32) (juce::int64) p.getWithDefault ("onColour", (juce::int64) Theme::rec.getARGB())) : Theme::keyLo;
            g.setGradientFill (juce::ColourGradient (fill.brighter (0.3f), c.getX(), c.getY(), fill.darker (0.2f), c.getX(), c.getBottom(), false));
            g.fillEllipse (c.reduced (1));
            g.setColour (juce::Colour (0xff3a3630)); g.drawEllipse (c.reduced (1), 1);
            return;
        }
        juce::Colour hi = Theme::keyHi, lo = Theme::keyLo;
        if (on && p.contains ("onColour")) { auto c = juce::Colour ((juce::uint32) (juce::int64) p["onColour"]); hi = c.brighter (0.25f); lo = c.darker (0.1f); }
        else if (on && ! p["led"]) { hi = Theme::lcd.brighter (0.2f); lo = Theme::lcd.darker (0.1f); }
        if (p["dark"]) { hi = juce::Colour (0xff3a3c45); lo = juce::Colour (0xff25262c); }
        if (over) { hi = hi.brighter (0.06f); lo = lo.brighter (0.06f); }
        if (down) std::swap (hi, lo);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (0, 1.2f), 3);
        g.setGradientFill (juce::ColourGradient (hi, 0, r.getY(), lo, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3);
        g.setColour (juce::Colour (0xff4f4a40)); g.drawRoundedRectangle (r, 3, 1);
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillRect (r.reduced (3, 1).withHeight (1));
        if (p["led"]) Skin::led (g, juce::Rectangle<float> (r.getRight() - 14, r.getCentreY() - 5, 7, 10), on,
                                 p.contains ("ledColour") ? juce::Colour ((juce::uint32) (juce::int64) p["ledColour"]) : Theme::rec);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto& p = b.getProperties();
        const bool tab = p["tab"];
        auto col = tab ? (engaged (b) || b.getToggleState() ? Theme::text : Theme::text.withAlpha (0.38f)) : (p["dark"] ? Theme::text : Theme::keyText);
        if (Theme::modern())
        {
            const bool on = b.getToggleState();
            col = tab ? (engaged (b) || on ? Theme::text : Theme::muted.withAlpha (0.6f)) : on ? (p["led"] ? Theme::accent : Theme::onAccent) : Theme::text;
            if (on && p.contains ("onColour") && ! p["led"]) col = Theme::textOn (juce::Colour ((juce::uint32) (juce::int64) p["onColour"]));
            if (p.contains ("textColour") && ! on) col = juce::Colour ((juce::uint32) (juce::int64) p["textColour"]);
            if (! b.isEnabled()) col = col.withAlpha (0.35f);
            g.setColour (col);
            g.setFont (juce::FontOptions (tab ? 14.0f : (float) juce::jmin (13, b.getHeight() - 8), juce::Font::bold));
            g.drawFittedText (b.getButtonText(), tab ? b.getLocalBounds().reduced (4, 0).withTrimmedRight (16) : b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
            return;
        }
        if (p.contains ("textColour") && ! b.getToggleState()) col = juce::Colour ((juce::uint32) (juce::int64) p["textColour"]);
        if (! b.isEnabled()) col = col.withAlpha (0.35f);
        g.setColour (col);
        const float size = tab ? 14.0f : (float) juce::jmin (13, b.getHeight() - 7);
        g.setFont (juce::FontOptions (size, juce::Font::bold).withKerningFactor (0.04f));
        auto area = b.getLocalBounds().reduced (4, 0);
        if (p["led"] || tab) area.removeFromRight (14);
        g.drawFittedText (b.getButtonText(), area, juce::Justification::centred, 1);
    }

    // Tabs carry an "engaged" status light, separate from which tab is selected:
    // lit (and glowing, if glow is on) when that feature is in use, grey when it isn't.
    static bool engaged (const juce::Button& b) { return (bool) b.getProperties()["engaged"]; }
    static void tabLight (juce::Graphics& g, juce::Button& b, juce::Rectangle<float> r)
    {
        auto& p = b.getProperties();
        const bool on = engaged (b);
        const auto c = p.contains ("engagedColour") ? juce::Colour ((juce::uint32) (juce::int64) p["engagedColour"]) : Theme::ok;
        if (Theme::modern())
        {
            auto dot = juce::Rectangle<float> (7, 7).withCentre ({ r.getRight() - 12, r.getCentreY() });
            if (on)
            {
                for (int i = 3; i >= 1; --i) { g.setColour (c.withAlpha ((0.10f + 0.22f * Theme::glow()) / i)); g.fillEllipse (dot.expanded (i * (1.5f + 1.5f * Theme::glow()))); }
                g.setColour (c); g.fillEllipse (dot);
            }
            else { g.setColour (Theme::muted.withAlpha (0.35f)); g.fillEllipse (dot); }
            return;
        }
        auto led = juce::Rectangle<float> (r.getRight() - 13, r.getCentreY() - 5, 6, 10);
        if (on && Theme::glow() > 0)
            for (int i = 3; i >= 1; --i) { g.setColour (c.withAlpha (0.16f * Theme::glow() / i)); g.fillRoundedRectangle (led.expanded (i * 2.0f), 3.0f + i); }
        Skin::led (g, led, on, on ? c : juce::Colour (0xff8a8a8a));
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::FontOptions ((float) juce::jmin (13, h - 7), juce::Font::bold); }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto box = juce::Rectangle<float> (2, (b.getHeight() - 14) / 2.0f, 14, 14);
        g.setColour (Theme::modern() ? Theme::fieldBg : juce::Colour (0xff111218)); g.fillRoundedRectangle (box, 3);
        g.setColour (over ? Theme::steelHi : Theme::steelLo); g.drawRoundedRectangle (box, 3, 1);
        if (b.getToggleState()) { if (Theme::modern()) { g.setColour (Theme::accent); g.fillRoundedRectangle (box.reduced (3.5f), 1.5f); } else Skin::led (g, box.reduced (3.5f), true, Theme::lcd); }
        g.setColour (b.findColour (juce::ToggleButton::textColourId));
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (22), juce::Justification::centredLeft, 1);
    }

    // Knob styles via slider property "knob": chrome (default), red, black
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto style = s.getProperties()["knob"].toString();
        auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        if (Theme::modern())
        {
            const bool gold = style == "black";
            auto rr = area.reduced (3);
            const float dd = juce::jmin (rr.getWidth(), rr.getHeight());
            auto c = rr.withSizeKeepingCentre (dd, dd);
            juce::Path track; track.addCentredArc (c.getCentreX(), c.getCentreY(), dd / 2, dd / 2, 0, a0, a1, true);
            g.setColour (Theme::line); g.strokePath (track, juce::PathStrokeType (2.0f));
            juce::Path val; val.addCentredArc (c.getCentreX(), c.getCentreY(), dd / 2, dd / 2, 0, a0, a0 + pos * (a1 - a0), true);
            g.setColour (gold ? Theme::accent2 : Theme::accent.withAlpha (0.85f)); g.strokePath (val, juce::PathStrokeType (2.0f));
            auto cap = c.reduced (5);
            g.setGradientFill (juce::ColourGradient (gold ? Theme::goldHi : Theme::knobHi, cap.getX() + cap.getWidth() * 0.35f, cap.getY() + cap.getHeight() * 0.3f,
                                                     gold ? Theme::goldLo : Theme::knobLo, cap.getRight(), cap.getBottom(), true));
            g.fillEllipse (cap);
            g.setColour (gold ? Theme::goldRim : Theme::knobRim); g.drawEllipse (cap, 1.0f);
            const float ang = a0 + pos * (a1 - a0);
            juce::Path p; p.addRoundedRectangle (-1.5f, -cap.getHeight() / 2 + 3, 3.0f, cap.getHeight() * 0.32f, 1.5f);
            g.setColour (gold ? Theme::goldInk : Theme::text);
            g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cap.getCentreX(), cap.getCentreY()));
            return;
        }
        const float d = juce::jmin (area.getWidth(), area.getHeight());
        auto c = area.withSizeKeepingCentre (d, d);
        const auto ctr = c.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        // tick dots
        if (s.getProperties()["ticks"])
            for (int i = 0; i <= 10; ++i)
            {
                const float a = a0 + i / 10.0f * (a1 - a0);
                const float rr = d / 2 - 1.5f;
                g.setColour (style == "red" || style == "black" ? juce::Colours::white.withAlpha (0.85f) : juce::Colour (0xff2a2520));
                g.fillEllipse (ctr.x + std::sin (a) * rr - 1.3f, ctr.y - std::cos (a) * rr - 1.3f, 2.6f, 2.6f);
            }
        auto body = c.reduced (d * (s.getProperties()["ticks"] ? 0.16f : 0.06f));
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (body.translated (1.0f, 2.0f));
        if (style == "red")
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff505050), body.getX(), body.getY(), juce::Colour (0xff111111), body.getRight(), body.getBottom(), false));
            g.fillEllipse (body);
            auto cap = body.reduced (body.getWidth() * 0.2f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff5a4a), cap.getX(), cap.getY(), juce::Colour (0xff9a1208), cap.getRight(), cap.getBottom(), true));
            g.fillEllipse (cap);
            juce::Path p; p.addRoundedRectangle (-1.6f, -body.getHeight() / 2 + 2, 3.2f, body.getHeight() * 0.36f, 1.5f);
            g.setColour (juce::Colours::white);
            g.fillPath (p, juce::AffineTransform::rotation (ang).translated (ctr));
        }
        else if (style == "black")
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4a), body.getX(), body.getY(), juce::Colour (0xff0d0d0d), body.getRight(), body.getBottom(), false));
            g.fillEllipse (body);
            g.setColour (juce::Colour (0xff6a6a6a)); g.drawEllipse (body.reduced (body.getWidth() * 0.12f), 1.0f);
            juce::Path p; p.addRoundedRectangle (-1.8f, -body.getHeight() / 2 + 2, 3.6f, body.getHeight() * 0.42f, 1.5f);
            g.setColour (juce::Colours::white);
            g.fillPath (p, juce::AffineTransform::rotation (ang).translated (ctr));
        }
        else   // chrome ring, black centre
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f0ea), body.getX(), body.getY(), juce::Colour (0xff6a6762), body.getRight(), body.getBottom(), false));
            g.fillEllipse (body);
            g.setColour (juce::Colour (0xff3d3a36)); g.drawEllipse (body, 1.0f);
            auto cap = body.reduced (body.getWidth() * 0.17f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3e), cap.getX(), cap.getY(), juce::Colour (0xff0b0b0d), cap.getRight(), cap.getBottom(), false));
            g.fillEllipse (cap);
            juce::Path p; p.addRoundedRectangle (-1.5f, -cap.getHeight() / 2 + 1.5f, 3.0f, cap.getHeight() * 0.42f, 1.5f);
            g.setColour (juce::Colours::white);
            g.fillPath (p, juce::AffineTransform::rotation (ang).translated (ctr));
        }
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }
        const float cy = (float) y + (float) h * 0.5f;
        if (Theme::modern())
        {
            g.setColour (Theme::line2); g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
            const bool bip = s.getMinimum() < 0;
            const float z = bip ? (float) x + (float) w * 0.5f : (float) x;
            if (bip) { g.setColour (Theme::muted.withAlpha (0.8f)); g.fillRect (z - 0.75f, cy - 6, 1.5f, 12.0f); }   // centre mark
            g.setColour (Theme::thumb.withAlpha (0.6f)); g.fillRoundedRectangle (juce::jmin (z, pos), cy - 2, std::abs (pos - z), 4, 2);
            g.setColour (Theme::thumb); g.fillEllipse (pos - 6, cy - 6, 12, 12);
            if (Theme::isLight) { g.setColour (juce::Colours::white); g.fillEllipse (pos - 3, cy - 3, 6, 6); }
            return;
        }
        g.setColour (juce::Colour (0xff07080b));
        g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5, 2.5f);
        const bool bipolar = s.getMinimum() < 0;
        const float zero = bipolar ? (float) x + (float) w * 0.5f : (float) x;
        if (bipolar) { g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillRect (zero - 0.75f, cy - 7, 1.5f, 14.0f); }   // centre mark
        g.setColour (Theme::lcd.withAlpha (0.7f));
        g.fillRoundedRectangle (juce::jmin (zero, pos), cy - 1.5f, std::abs (pos - zero), 3, 1.5f);
        // fader cap
        auto cap = juce::Rectangle<float> (pos - 5, cy - 8, 10, 16);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (cap.translated (0, 1), 2);
        g.setGradientFill (juce::ColourGradient (Theme::keyHi, 0, cap.getY(), Theme::keyLo.darker (0.2f), 0, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2);
        g.setColour (juce::Colour (0xff2a2520)); g.fillRect (cap.getCentreX() - 0.5f, cap.getY() + 3, 1.0f, cap.getHeight() - 6);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        if (Theme::modern())
        {
            g.setColour (Theme::fieldBg); g.fillRoundedRectangle (r.reduced (0.5f), 6);
            g.setColour (box.hasKeyboardFocus (true) ? Theme::accent : Theme::line2); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
            juce::Path a; const float ax = (float) w - 13, ay = (float) h * 0.5f;
            a.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
            g.setColour (Theme::muted); g.fillPath (a);
            return;
        }
        if (box.getProperties()["lcd"])
        {
            Skin::lcdBox (g, r);
            juce::Path a; const float ax = (float) w - 11, ay = (float) h * 0.5f;
            a.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
            g.setColour (Theme::lcdText); g.fillPath (a);
            return;
        }
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r.reduced (0.5f), 4);
        g.setColour (Theme::steelLo); g.drawRoundedRectangle (r.reduced (0.5f), 4, 1);
        juce::Path a; const float ax = (float) w - 12, ay = (float) h * 0.5f;
        a.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (Theme::muted); g.fillPath (a);
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 22, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setColour (juce::Label::textColourId, box.getProperties()["lcd"] ? Theme::lcdText : Theme::text);
    }
    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override
    {
        g.setColour (box.getProperties()["lcd"] ? Theme::lcdText.withAlpha (0.6f) : Theme::muted);
        g.setFont (getComboBoxFont (box));
        g.drawFittedText (box.getTextWhenNothingSelected(), label.getBounds().reduced (2, 1), label.getJustificationType(), 1);
    }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return b.getProperties()["lcd"] ? Skin::mono (12.5f) : juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (e.getProperties()["lcd"]) { Skin::lcdBox (g, { 0, 0, (float) w, (float) h }); return; }
        if (e.getProperties()["notes"])
        {
            if (Theme::modern()) { g.setColour (Theme::notesBg); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6); g.setColour (Theme::line2); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1); return; }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff7ec5e), 0, 0, juce::Colour (0xffe9d93a), 0, (float) h, false));
            g.fillRoundedRectangle (0, 0, (float) w, (float) h, 3);
            return;
        }
        LookAndFeel_V4::fillTextEditorBackground (g, w, h, e);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (e.getProperties()["lcd"] || e.getProperties()["notes"]) return;
        if (e.hasKeyboardFocus (true)) { g.setColour (Theme::lcd); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 3, 1); }
    }
};

// ---------------------------------------------------------------- knob with label + value
class Knob : public juce::Component
{
public:
    enum Style { chrome, red, black };
    Knob (const juce::String& name, double mn, double mx, double step, double def,
          std::function<juce::String (double)> fmt = {}, Style st = chrome, bool onLightPanel = false)
        : formatter (std::move (fmt))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange (mn, mx, step);
        slider.setDoubleClickReturnValue (true, def);
        slider.setMouseDragSensitivity (180);
        slider.getProperties().set ("knob", st == red ? "red" : st == black ? "black" : "chrome");
        slider.getProperties().set ("ticks", st != chrome);
        slider.setTooltip (name + " - drag up/down, double-click to reset");
        slider.onValueChange = [this] { updateText(); if (onChange) onChange (slider.getValue()); };
        label.setText (name.toUpperCase(), juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        const auto txt = onLightPanel ? Theme::ink : Theme::text;
        label.setColour (juce::Label::textColourId, txt.withAlpha (0.9f));
        label.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        value.setJustificationType (juce::Justification::centred);
        value.setFont (Skin::mono (10.0f));
        value.setColour (juce::Label::textColourId, txt.withAlpha (0.65f));
        for (auto* c : std::initializer_list<juce::Component*> { &slider, &label, &value }) addAndMakeVisible (c);
        label.setInterceptsMouseClicks (false, false);
        value.setInterceptsMouseClicks (false, false);
        updateText();
    }
    void setValue (double v) { slider.setValue (v, juce::dontSendNotification); updateText(); }
    double getValue() const { return slider.getValue(); }
    void lookAndFeelChanged() override
    {
        label.setColour (juce::Label::textColourId, Theme::text.withAlpha (0.9f));
        value.setColour (juce::Label::textColourId, Theme::text.withAlpha (0.65f));
    }
    void resized() override
    {
        auto r = getLocalBounds();
        const int d = juce::jmin (r.getWidth(), r.getHeight() - 26);
        slider.setBounds (r.removeFromTop (d).withSizeKeepingCentre (d, d));
        label.setBounds (r.removeFromTop (13));
        value.setBounds (r.removeFromTop (12));
    }
    std::function<void (double)> onChange;
    juce::Slider slider;
private:
    void updateText() { value.setText (formatter ? formatter (slider.getValue()) : juce::String (slider.getValue(), 1), juce::dontSendNotification); }
    std::function<juce::String (double)> formatter;
    juce::Label label, value;
};

// ---------------------------------------------------------------- red rocker LED toggle
class LedToggle : public juce::Button
{
public:
    LedToggle() : juce::Button ("toggle") { setClickingTogglesState (true); setSize (26, 16); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        if (Theme::modern())
        {
            auto m = getLocalBounds().toFloat().withSizeKeepingCentre (26, 14);
            const bool on = getToggleState();
            g.setColour (on ? Theme::accent.withAlpha (0.25f) : Theme::toggleOff); g.fillRoundedRectangle (m, 7);
            g.setColour (on ? Theme::accent : (over ? Theme::toggleOffRim.contrasting (0.2f) : Theme::toggleOffRim)); g.drawRoundedRectangle (m, 7, 1);
            g.setColour (on ? Theme::accent : Theme::toggleKnob);
            g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ on ? m.getRight() - 7 : m.getX() + 7, m.getCentreY() }));
            return;
        }
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (24, 15);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 1), 3);
        g.setGradientFill (juce::ColourGradient (Theme::keyHi, 0, r.getY(), Theme::keyLo, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3);
        g.setColour (over ? juce::Colour (0xff2a2520) : juce::Colour (0xff4f4a40)); g.drawRoundedRectangle (r, 3, 1);
        Skin::led (g, r.reduced (6, 3.5f), getToggleState());
    }
};

// ---------------------------------------------------------------- LED ladder meter
class LedMeter : public juce::Component
{
public:
    explicit LedMeter (int channels = 1, int segs = 20) : nch (channels), segments (segs) { levels.resize ((size_t) channels, 0.0f); }
    void push (float peak, int ch = 0)
    {
        const float db = 20.0f * std::log10 (juce::jmax (peak, 1.0e-5f));
        const float v = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto& l = levels[(size_t) juce::jlimit (0, nch - 1, ch)];
        l = juce::jmax (v, l - 0.035f);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Theme::modern() ? Theme::meterBg : juce::Colour (0xff0a0b0d)); g.fillRoundedRectangle (r, 3);
        g.setColour (juce::Colour (0xff3a3a3e)); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
        auto in = r.reduced (3);
        const float rowH = in.getHeight() / nch;
        const float segW = in.getWidth() / segments;
        for (int c = 0; c < nch; ++c)
            for (int s = 0; s < segments; ++s)
            {
                const float frac = (s + 1.0f) / segments;
                const auto col = frac > 0.92f ? Theme::rec : frac > 0.75f ? juce::Colour (0xfff5c518) : Theme::ok;
                const bool lit = levels[(size_t) c] >= frac - 0.5f / segments;
                juce::Rectangle<float> seg (in.getX() + s * segW + 0.8f, in.getY() + c * rowH + 0.8f, segW - 1.6f, rowH - 1.6f);
                if (lit && Theme::glow() > 0) { g.setColour (col.withAlpha (0.28f * Theme::glow())); g.fillRoundedRectangle (seg.expanded (1.2f), 2.0f); }
                g.setColour (lit ? col : col.darker (0.9f).withSaturation (0.35f));
                g.fillRoundedRectangle (seg, 1.0f);
            }
    }
    float level() const { float m = 0; for (auto l : levels) m = juce::jmax (m, l); return m; }   // 0..1
    juce::Colour levelColour() const { const float l = level(); return l > 0.92f ? Theme::rec : l > 0.75f ? juce::Colour (0xfff5c518) : Theme::ok; }
private:
    int nch, segments;
    std::vector<float> levels;
};

// ---------------------------------------------------------------- analog VU meter
class VUMeter : public juce::Component
{
public:
    explicit VUMeter (const juce::String& ch) : channel (ch) {}
    void push (float peak)
    {
        const float db = 20.0f * std::log10 (juce::jmax (peak, 1.0e-5f)) + 14.0f;   // ~ -14 dBFS = 0 VU
        const float target = juce::jlimit (-20.0f, 3.0f, db);
        vu += (target > vu ? 0.35f : 0.12f) * (target - vu);
        clip = peak > 0.89f ? 12 : juce::jmax (0, clip - 1);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        const float rad = r.getHeight() * 0.5f;
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (r.translated (1, 2));
        if (Theme::modern()) g.setColour (Theme::line);
        else g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3c), r.getX(), r.getY(), juce::Colour (0xff0c0c0d), r.getRight(), r.getBottom(), false));
        g.fillEllipse (r);
        auto face = r.reduced (r.getWidth() * 0.08f);
        const bool md = Theme::modern();
        if (md) g.setColour (Theme::vuFace);
        else g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff7f0b0), face.getCentreX(), face.getY(), juce::Colour (0xffbfae4e), face.getCentreX(), face.getBottom(), false));
        g.fillEllipse (face);
        if (Theme::glow() > 0)   // backlight that swells with the signal
        {
            const auto lamp = md ? Theme::accent : juce::Colour (0xffffd36a);
            const float k = Theme::glow() * (0.25f + 0.75f * level());
            g.setGradientFill (juce::ColourGradient (lamp.withAlpha ((md ? 0.30f : 0.45f) * k), face.getCentreX(), face.getBottom() - face.getHeight() * 0.2f,
                                                     lamp.withAlpha (0.0f), face.getCentreX(), face.getY() - face.getHeight() * 0.1f, true));
            g.fillEllipse (face);
        }
        const auto inkC = md ? Theme::muted : juce::Colour (0xff2a2418);
        const auto needleC = md ? Theme::accent : juce::Colour (0xff111111);
        juce::ignoreUnused (rad);
        const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() - face.getHeight() * 0.18f);
        const float len = face.getHeight() * 0.62f;
        auto angleFor = [] (float db) { return juce::jmap (juce::jlimit (-20.0f, 3.0f, db), -20.0f, 3.0f, -0.85f, 0.85f); };
        const float marks[] = { -20, -10, -7, -5, -3, -1, 0, 1, 2, 3 };
        g.setFont (juce::FontOptions (7.5f, juce::Font::bold));
        for (float m : marks)
        {
            const float a = angleFor (m);
            const auto p1 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (len * 0.86f);
            const auto p2 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * len;
            g.setColour (m > 0 ? juce::Colour (0xffc0201a) : inkC);
            g.drawLine ({ p1, p2 }, 1.2f);
            if (m == -20 || m == -10 || m == -5 || m == 0 || m == 3)
            {
                const auto t = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (len * 0.7f);
                g.drawText (juce::String (std::abs ((int) m)), juce::Rectangle<float> (14, 9).withCentre (t), juce::Justification::centred);
            }
        }
        juce::Path arc; arc.addCentredArc (pivot.x, pivot.y, len, len, 0, angleFor (0), angleFor (3), true);
        g.setColour (juce::Colour (0xffc0201a)); g.strokePath (arc, juce::PathStrokeType (2.5f));
        g.setColour (inkC);
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.drawText ("VU", juce::Rectangle<float> (20, 10).withCentre ({ pivot.x, pivot.y - len * 0.38f }), juce::Justification::centred);
        // clip lamp
        Skin::led (g, juce::Rectangle<float> (5, 5).withCentre ({ face.getRight() - face.getWidth() * 0.22f, pivot.y - 2 }), clip > 0);
        g.setFont (juce::FontOptions (6.5f));
        g.drawText ("limit", juce::Rectangle<float> (24, 8).withCentre ({ pivot.x, pivot.y + 6 }), juce::Justification::centred);
        // needle
        const float a = angleFor (vu);
        g.setColour (needleC);
        g.drawLine ({ pivot, pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (len * 1.02f) }, 1.4f);
        g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (pivot));
        // glass glint
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillEllipse (face.withHeight (face.getHeight() * 0.45f).reduced (face.getWidth() * 0.1f, 0).translated (0, 2));
        g.setColour (Theme::modern() ? Theme::muted : juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (channel, juce::Rectangle<float> (r.getRight() - 12, r.getY(), 12, 12), juce::Justification::centred);
    }
    float level() const { return juce::jmap (vu, -20.0f, 3.0f, 0.0f, 1.0f); }   // 0..1 needle position
private:
    juce::String channel; float vu = -20.0f; int clip = 0;
};

// ---------------------------------------------------------------- yellow LCD number box with arrows
class LcdNumber : public juce::Component, public juce::SettableTooltipClient
{
public:
    LcdNumber (double mn, double mx, double st, std::function<juce::String (double)> fmt = {}) : mnV (mn), mxV (mx), step (st), formatter (std::move (fmt))
    {
        setRepaintsOnMouseActivity (true);
        editor.setVisible (false);
        editor.getProperties().set ("lcd", true);
        editor.setFont (Skin::mono (13.0f));
        editor.setColour (juce::TextEditor::textColourId, Theme::lcdText);
        editor.setJustification (juce::Justification::centredLeft);
        editor.onReturnKey = editor.onFocusLost = [this] { if (editor.isVisible()) { editor.setVisible (false); set (editor.getText().getDoubleValue(), true); } };
        editor.onEscapeKey = [this] { editor.setVisible (false); };
        addChildComponent (editor);
    }
    void setValue (double v) { value = v; repaint(); }
    double getValue() const { return value; }
    std::function<void (double)> onChange;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Skin::lcdBox (g, r);
        g.setColour (Theme::lcdText);
        g.setFont (Skin::mono (13.0f));
        g.drawText (formatter ? formatter (value) : juce::String ((int) value), r.reduced (6, 0).withTrimmedRight (12), juce::Justification::centredLeft);
        juce::Path up, dn; const float ax = r.getRight() - 8, cy = r.getCentreY();
        up.addTriangle (ax - 3.5f, cy - 1.5f, ax + 3.5f, cy - 1.5f, ax, cy - 6);
        dn.addTriangle (ax - 3.5f, cy + 1.5f, ax + 3.5f, cy + 1.5f, ax, cy + 6);
        g.fillPath (up); g.fillPath (dn);
    }
    void resized() override { editor.setBounds (getLocalBounds()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStart = value; dragged = false;
        if (e.x > getWidth() - 16) { set (value + (e.y < getHeight() / 2 ? step : -step), true); arrowClick = true; }
        else arrowClick = false;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (arrowClick) return;
        const int steps = -e.getDistanceFromDragStartY() / 6;
        if (steps != 0) dragged = true;
        set (dragStart + steps * step, true);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.x > getWidth() - 16) return;
        editor.setText (juce::String (value, step < 1 ? 1 : 0), false);
        editor.setVisible (true); editor.grabKeyboardFocus(); editor.selectAll();
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { set (value + (w.deltaY > 0 ? step : -step), true); }
private:
    void set (double v, bool notify)
    {
        v = juce::jlimit (mnV, mxV, std::round (v / step) * step);
        if (v == value) return;
        value = v; repaint();
        if (notify && onChange) onChange (v);
    }
    double value = 0, mnV, mxV, step, dragStart = 0;
    bool dragged = false, arrowClick = false;
    std::function<juce::String (double)> formatter;
    juce::TextEditor editor;
};

// ---------------------------------------------------------------- toast
class Toast : public juce::Component, private juce::Timer
{
public:
    Toast()
    {
        addAndMakeVisible (label);
        addChildComponent (action);
        label.setColour (juce::Label::textColourId, Theme::lcdText);
        label.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        action.onClick = [this] { if (fn) fn(); setVisible (false); };
        setVisible (false);
        setAlwaysOnTop (true);
    }
    void show (const juce::String& msg, const juce::String& actionLabel = {}, std::function<void()> f = {})
    {
        label.setText (msg, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, Theme::lcdText);
        fn = std::move (f);
        action.setButtonText (actionLabel.toUpperCase());
        action.setVisible (actionLabel.isNotEmpty());
        const int tw = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (14.0f, juce::Font::bold), msg) + 34;
        setSize (tw + (actionLabel.isNotEmpty() ? 84 : 0), 42);
        if (auto* p = getParentComponent()) setCentrePosition (p->getWidth() / 2, p->getHeight() - 110);
        setVisible (true); toFront (false);
        startTimer (actionLabel.isNotEmpty() ? 6000 : 3200);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 2), 6);
        Skin::lcdBox (g, r);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 7);
        if (action.isVisible()) action.setBounds (r.removeFromRight (74).reduced (0, 1));
        label.setBounds (r);
    }
private:
    void timerCallback() override { stopTimer(); setVisible (false); }
    juce::Label label; juce::TextButton action; std::function<void()> fn;
};

// ---------------------------------------------------------------- tuner pitch detection (YIN-style)
namespace Tuner
{
    inline float detect (const float* buf, int n, double sr)
    {
        double rms = 0;
        for (int i = 0; i < n; ++i) rms += buf[i] * buf[i];
        if (std::sqrt (rms / n) < 0.008) return 0;
        const int minLag = (int) (sr / 1400), maxLag = (int) (sr / 60), W = n - maxLag;
        if (W <= 0) return 0;
        std::vector<float> cm ((size_t) maxLag + 2, 1.0f);
        double running = 0;
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            double sum = 0;
            for (int i = 0; i < W; ++i) { const float x = buf[i] - buf[i + lag]; sum += x * x; }
            running += sum;
            cm[(size_t) lag] = (float) (sum * lag / (running > 0 ? running : 1));
        }
        int tau = -1;
        for (int lag = minLag; lag <= maxLag; ++lag)
            if (cm[(size_t) lag] < 0.12f)
            {
                while (lag + 1 <= maxLag && cm[(size_t) lag + 1] < cm[(size_t) lag]) ++lag;
                tau = lag; break;
            }
        if (tau < 1) return 0;
        const float a = cm[(size_t) tau - 1], b = cm[(size_t) tau], c = cm[(size_t) tau + 1];
        const float den = a - 2 * b + c;
        const float shift = std::abs (den) > 1e-9f ? (a - c) / (2 * den) : 0.0f;
        return (float) (sr / (tau + shift));
    }
    struct Note { juce::String name; int octave; int cents; };
    inline Note noteFor (float f)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const double midi = 69 + 12 * std::log2 (f / 440.0);
        const int nearest = (int) std::lround (midi);
        return { names[((nearest % 12) + 12) % 12], nearest / 12 - 1, (int) std::lround ((midi - nearest) * 100) };
    }
}
