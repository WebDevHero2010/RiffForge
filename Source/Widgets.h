// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <optional>
#include <JuceHeader.h>
#include "Brand.h"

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
                       starryNight = 17, bloom = 18, northernLights = 19, synthwave = 20 };
    inline Style style = Style::og;
    inline int version = 0;                    // bumps on every theme change (invalidates caches)
    inline bool modern() { return style != Style::og; }
    // Bloom in the Window also has its own shapes: soft flat controls, cards, bar waveforms and bar meters.
    inline bool soft() { return style == Style::bloom; }
    inline bool isLight = false;
    // Snow and Fire animate the window background.
    inline bool animated() { return style == Style::snow || style == Style::fire || style == Style::gardenOfWords
                                    || style == Style::godOfThunder || style == Style::fiveCm || style == Style::september
                                    || style == Style::stayAtYourHouse || style == Style::edgerunner || style == Style::starryNight
                                    || style == Style::northernLights || style == Style::synthwave; }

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
    // 2.4.4: Stage scenes. A scene gives the glow its colour (Theme: the theme's own colours), and each part
    // of the window can glow or not.
    enum class GlowScene { theme = 0, tubeAmp = 1, neonClub = 2, arena = 3, midnight = 4 };
    inline GlowScene glowScene = GlowScene::theme;
    enum GlowZone { zoneRiffs = 1, zoneVu = 2, zoneInput = 4, zoneMonitor = 8, zoneLevels = 16, zoneAll = 31 };
    inline int glowZones = zoneAll;
    inline bool glowsAt (GlowZone z) { return (glowZones & z) != 0; }
    inline juce::String sceneName (GlowScene s)
    {
        switch (s)
        {
            case GlowScene::tubeAmp:  return "Tube Amp";
            case GlowScene::neonClub: return "Neon Club";
            case GlowScene::arena:    return "Arena";
            case GlowScene::midnight: return "Midnight";
            case GlowScene::theme:    break;
        }
        return "Theme";
    }
    inline juce::String sceneShort (GlowScene s) { return s == GlowScene::neonClub ? juce::String ("NEON") : s == GlowScene::tubeAmp ? juce::String ("TUBE") : sceneName (s).toUpperCase(); }
    // The scene's two colours (the main one and a second one, for meters), or none for Theme
    inline std::optional<std::pair<juce::Colour, juce::Colour>> sceneColours (GlowScene s)
    {
        switch (s)
        {
            case GlowScene::tubeAmp:  return std::pair { juce::Colour (0xffff9f40), juce::Colour (0xffffd36a) };
            case GlowScene::neonClub: return std::pair { juce::Colour (0xffff5c9a), juce::Colour (0xff5ac8ff) };
            case GlowScene::arena:    return std::pair { juce::Colour (0xff5ac8ff), juce::Colour (0xffe8f4ff) };
            case GlowScene::midnight: return std::pair { juce::Colour (0xff7d6bff), juce::Colour (0xffb7a8ff) };
            case GlowScene::theme:    break;
        }
        return std::nullopt;
    }

    // 2.4.4: MASTER FX (the song's FX) has a colour of its own: its button, and every FX button while it's on.
    // Beta 3: a hotter orange, and RIFF FX (a riff's FX on all its layers) gets its own cyan, so the two never look alike
    inline const juce::Colour fx4all { 0xffff5a00 };
    inline const juce::Colour layerFx { 0xff1fd2ff };
    inline bool fx4allOn = false;

    // 2.4.4: the LOOK window. Corners for buttons, riffs and panels; how many riff slots show at once;
    // how a riff is drawn; and whether the riff bank scrolls with a dial or page arrows.
    enum class Corners { squared = 0, soft = 1, rounded = 2, pill = 3 };
    inline Corners corners = Corners::soft;
    // A corner radius: `normal` is the theme's own (Soft), for a box h tall
    inline float corner (float normal, float h)
    {
        switch (corners)
        {
            case Corners::squared: return 0.0f;
            case Corners::rounded: return juce::jmin (h * 0.5f, juce::jmax (normal, 12.0f));
            case Corners::pill:    return h * 0.5f;
            case Corners::soft:    break;
        }
        return normal;
    }
    inline int riffSlots = 18;                                  // 6, 8, 12 or 18
    inline int riffCols() { return riffSlots == 6 ? 3 : riffSlots == 8 ? 4 : 6; }
    inline int riffRows() { return riffSlots == 18 ? 3 : 2; }
    enum class RiffFill { stripe = 0, outline = 1, full = 2 };
    inline RiffFill riffFill = RiffFill::stripe;                // stripe: as before
    enum class RiffLabel { name = 0, bars = 1, time = 2 };
    inline RiffLabel riffLabel = RiffLabel::name;
    inline bool riffArrows = false;                             // page arrows instead of the SCROLL dial
    // The LEVELS meter (LOOK window): how its LEDs are laid out, and how fast the level and the held peak fall.
    // Classic is the meter as it always was (18 LEDs, falls at 63 dB/s, no peak mark), so the speeds don't touch it.
    // Bloom in the Window keeps its own fine bars.
    enum class MeterStyle { classic = 0, fine = 1, desk = 2, thin = 3, peakRms = 4, smooth = 5 };
    inline MeterStyle meterStyle = MeterStyle::classic;
    inline float meterFall = 20.0f;       // dB per second the level falls
    inline float meterHold = 1.5f;        // seconds the peak mark stays up (0 = no peak mark)
    inline float meterPeakFall = 15.0f;   // dB per second the peak mark falls after that
    // 2.4.5: FX FRAME (LOOK window): a light around the layers while RIFF FX and/or MASTER FX are on (FxFrame.h)
    enum class FrameStyle { off = 0, halo = 1, rails = 2, electric = 3, patrol = 4 };
    inline FrameStyle frameStyle = FrameStyle::halo;
    inline bool frameRiff = true, frameMaster = true;   // which of the two it shows
    inline bool framePulse = true;                      // pulse to the tempo while playing
    inline int frameStrength = 5;                       // 1 .. 10
    // For the diagnostic log: the theme, panels and glow, e.g. "Modern Dark, frosted panels (55% see-through), glow 5"
    inline juce::String nameOf (Style s);
    inline juce::String describe()
    {
        const auto panels = ! modern() ? juce::String ("solid panels")
                          : panelStyle == PanelStyle::solid ? juce::String ("solid panels")
                          : (panelStyle == PanelStyle::glass ? "glass" : "frosted") + juce::String (" panels (") + juce::String (seeThrough) + "% see-through)";
        return nameOf (style) + ", " + panels + ", glow " + (glowOn ? juce::String (glowLevel) : juce::String ("off"));
    }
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
            case Style::bloom: return "Bloom in the Window";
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
            case Style::northernLights: return "Northern Lights";
            case Style::synthwave:     return "Synthwave Sunset";
            case Style::og:
            default:                return "THE OG THEME";
        }
    }
    inline const std::vector<Style>& allStyles()
    {
        static const std::vector<Style> v { Style::og, Style::modernDark, Style::dracula, Style::neonTide, Style::neonArcade, Style::night, Style::cherryBlossom, Style::snow, Style::fire,
                                                     Style::gardenOfWords, Style::godOfThunder, Style::fiveCm, Style::september,
                                                     Style::stayAtYourHouse, Style::edgerunner, Style::starryNight, Style::northernLights, Style::synthwave,
                                                     Style::light, Style::bloom };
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

    // c laid over an opaque surface, as a solid colour (amount 0..1)
    inline juce::Colour mix (juce::Colour c, juce::Colour surface, float amount) { return surface.withAlpha (1.0f).interpolatedWith (c, amount); }

    // Labels are written in capitals; Bloom in the Window draws them in sentence case:
    // "SAVE AS..." as "Save as...", and "AMP RACK" as "Amp Rack" with everyWord (the tabs).
    // Anything that isn't all capitals is left alone, and so is every other theme.
    inline juce::String label (const juce::String& t, bool everyWord = false)
    {
        if (! soft() || t.length() < 2 || t != t.toUpperCase() || t == t.toLowerCase()) return t;
        static const juce::StringArray keep { "AI", "ASIO", "AU", "BPM", "CC", "CPU", "DI", "EQ", "FLAC", "FX", "GB", "IR", "KB", "LFO", "MB", "MIDI", "MP3", "NAM", "NAM2",
                                              "OK", "SFZ", "TONE3000", "USB", "VST3", "WAV" };
        juce::String out, word;
        bool capital = ! juce::CharacterFunctions::isDigit (t[0]);   // "1 BAR COUNT-IN" is "1 bar count-in"
        int i = 0;
        auto moreWords = [&] { for (int k = i; k < t.length(); ++k) if (juce::CharacterFunctions::isLetter (t[k])) return true; return false; };
        auto endWord = [&]
        {
            if (word.isEmpty()) return;
            if (word == "RIFFFORGE")      out << "RiffForge";
            else if (word == "RIFFWORKS") out << "RiffWorks";
            else if (word == "DISCORD")   out << "Discord";
            else if (! everyWord && out.isNotEmpty() && (word == "IN" || word == "OF")) out << word.toLowerCase();
            else if (keep.contains (word) || (word.length() == 1 && (word != "A" || ! moreWords()))) out << word;   // ("LOAD A", but "USE AS A CAB")
            else if (capital) out << word.substring (0, 1) << word.substring (1).toLowerCase();
            else out << word.toLowerCase();
            word = {};
            capital = everyWord;
        };
        int spaces = 0;
        for (; i < t.length(); ++i)
        {
            const auto c = t[i];
            if (juce::CharacterFunctions::isLetterOrDigit (c))
            {
                if (spaces >= 2) capital = true;   // a name after its number: "1  RHYTHM"
                spaces = 0;
                word << juce::String::charToString (c);
                continue;
            }
            endWord();
            spaces = c == ' ' ? spaces + 1 : 0;
            out << juce::String::charToString (c);
        }
        endWord();
        return out;
    }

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
            case Style::northernLights:  // auroras over a frozen lake: night navy, aurora green and violet
                return { 0xff040a14, 0xff0a1622, 0xff0f1e2c, 0xff162a3a, 0xff28465a, 0xffe9f7f3, 0xff8fb2ae, 0xff4ef0a5, 0xffb69cff,
                         0xffff5d73, 0xff7ee0b8, 0xff6fd6ff, false,
                         { 0xff4ef0a5, 0xffb69cff, 0xff6fd6ff, 0xffffd479, 0xffff8fb1, 0xff9fe870, 0xffff9f5a, 0xffe9f7f3 } };
            case Style::synthwave:       // retro sunset: deep purple, neon magenta and cyan, sunset orange
                return { 0xff0d0420, 0xff160930, 0xff1e0d3d, 0xff2c1552, 0xff4a2478, 0xfffbeeff, 0xffb7a3cc, 0xffff3bd4, 0xff2ee6ff,
                         0xffff4f5e, 0xff5effb0, 0xffffb347, false,
                         { 0xffff3bd4, 0xff2ee6ff, 0xffffb347, 0xffffe66b, 0xffb98cff, 0xffff6b8b, 0xff5effb0, 0xfffbeeff } };
            case Style::light:
                return { 0xfff3f4f7, 0xffffffff, 0xffeef0f4, 0xffe1e4ea, 0xffc9ced8, 0xff1f2430, 0xff6b7280, 0xff2563eb, 0xffd97706,
                         0xffdc2626, 0xff16a34a, 0xff2563eb, true,
                         { 0xff2563eb, 0xffd97706, 0xffdb2777, 0xff16a34a, 0xff7c3aed, 0xffea580c, 0xff0891b2, 0xff475569 } };
            case Style::bloom:      // light greys in steps (window, sections, cards, buttons, fields) with a blue accent
                return { 0xffbcc2ca, 0xffd4d9df, 0xffe0e4e9, 0xffa9b0ba, 0xff7f8893, 0xff121519, 0xff3a414a, 0xff00478a, 0xff744400,
                         0xff9e1f14, 0xff0a590a, 0xff00478a, true,
                         { 0xff0e7c86, 0xffc2571a, 0xff7554b8, 0xff3f7f3a, 0xffb23a78, 0xff94700f, 0xff2f6fc0, 0xff56616e } };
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

        if (s == Style::bloom)
        {   // nothing is pure white: each layer is one step lighter than the one it lies on
            bronzeHi = bronzeLo = beigeHi = beigeLo = labelStrip = C (0xffc9ced5);   // the sections
            fieldBg = lcd = meterBg = vuFace = C (0xffeaedf0);                       // fields, meters and clips: the lightest
            screen = rulerBg = trackBg = C (0xffbbc1c9);                             // sunken: the timeline, riff bank and empty lanes
            lcdText = ink = text;
            hover = C (0xffd1d6dc);
            cellEmpty = C (0xffcad0d7);
            notesBg = panel;
            knobHi = knobLo = panel2;
            toggleOff = screen; toggleOffRim = toggleKnob = muted;
            gridBar = text.withAlpha (0.22f); gridBeat = text.withAlpha (0.07f);
        }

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
    // Bloom in the Window's text: the system's own interface font (Segoe UI on Windows, the usual sans-serif elsewhere).
    // The size is the letters' own (em) size; JUCE heights draw Segoe UI much smaller.
    inline juce::Font ui (float size, bool strong = false)
    {
       #if JUCE_WINDOWS
        return juce::FontOptions ("Segoe UI", strong ? "Semibold" : "Regular", 13.0f).withPointHeight (size);
       #else
        return juce::FontOptions (size * 1.2f, strong ? juce::Font::bold : juce::Font::plain);
       #endif
    }
    // Text painted on the flat panels: the usual font, or Bloom in the Window's
    inline juce::Font font (float size, bool strong = false)
    {
        if (Theme::soft()) return ui (size < 10.0f ? size * 0.92f : juce::jmax (10.5f, size * 0.92f), strong);
        return juce::FontOptions (size, strong ? juce::Font::bold : juce::Font::plain);
    }
    // ...and for the spaced-out bold capitals of headings and captions
    inline juce::Font caption (float size, float kerning)
    {
        if (Theme::soft()) return size <= 12.5f ? ui (12.0f) : ui (size * 0.92f, true);
        return juce::FontOptions (size, juce::Font::bold).withKerningFactor (kerning);
    }

    // Bloom in the Window's controls: a flat fill, a hairline border and a darker bottom edge.
    inline void control (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour border, juce::Colour edge, float rad = 4.0f)
    {
        rad = Theme::corner (rad, r.getHeight());
        g.setColour (fill); g.fillRoundedRectangle (r, rad);
        g.setColour (border); g.drawRoundedRectangle (r, rad, 1.0f);
        if (edge != border) { g.setColour (edge); g.fillRect (r.getX() + rad * 0.7f, r.getBottom() - 0.5f, r.getWidth() - rad * 1.4f, 1.0f); }
    }
    inline void control (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill) { control (g, r, fill, Theme::line, Theme::line2); }

    // A key's outline. Keys with the "joined" property and connected edges form one bar (NEW | RECENTS | OPEN):
    // only the bar's outer corners are rounded.
    inline juce::Path keyShape (juce::Rectangle<float> r, float rad, const juce::Button& b)
    {
        juce::Path p;
        const bool joined = (bool) b.getProperties()["joined"];
        const bool l = joined && b.isConnectedOnLeft(), rt = joined && b.isConnectedOnRight();
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), rad, rad, ! l, ! rt, ! l, ! rt);
        return p;
    }

    // Icons for the file keys, drawn on a 24-unit grid. All but the Discord logo are lines (stroked), so they
    // take the key's text colour in every theme. Unknown names give an empty path.
    struct KeyIcon { juce::Path path; bool filled = false; };
    inline const KeyIcon& keyIcon (const juce::String& name)
    {
        static const std::map<juce::String, KeyIcon> icons = []
        {
            auto line = [] (const char* d) { return KeyIcon { juce::Drawable::parseSVGPath (d), false }; };
            std::map<juce::String, KeyIcon> m;
            m["new"]     = line ("M14 3H6a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V9zM14 3v6h6M12 12v6M9 15h6");
            m["recents"] = line ("M3 12a9 9 0 1 0 2.6-6.4L3 8M3 3v5h5M12 7v5l3 2");
            m["open"]    = line ("M6 14l1.5-2.9A2 2 0 0 1 9.24 10H20a2 2 0 0 1 1.94 2.5l-1.54 6a2 2 0 0 1-1.95 1.5H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h3.9a2 2 0 0 1 1.69 .9l.81 1.2a2 2 0 0 0 1.67 .9H18a2 2 0 0 1 2 2v2");
            // (numbers are written apart: JUCE reads ".07.07" as one number, where SVG means .07 and .07)
            m["save"]    = line ("M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2zM17 21v-8H7v8M7 3v5h8");
            m["saveAs"]  = line ("M12 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v2M7 3v5h8M7 21v-8h5M19.5 13.5a1.6 1.6 0 0 1 2.3 2.3L16.5 21H14v-2.5z");
            m["mixDown"] = line ("M4 7v2M7.5 5v5M16.5 5v5M20 7v2M12 3v11M8.5 10.5L12 14l3.5-3.5M4 17v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2");
            m["reference"] = line ("M3 18v-6a9 9 0 0 1 18 0v6M21 19a2 2 0 0 1-2 2h-1a2 2 0 0 1-2-2v-3a2 2 0 0 1 2-2h3zM3 19a2 2 0 0 0 2 2h1a2 2 0 0 0 2-2v-3a2 2 0 0 0-2-2H3z");   // headphones
            m["versions"] = line ("M2.55 3.25v7.5l6-3.75zM4.2 5.9v2.2l1.8-1.1zM12.75 7h9M3 14.5h18.75M3 20.9h18.75");   // a list with a play mark (the small triangle inside fills it): song versions
            m["help"]    = line ("M8.5 8.5a3.6 3.6 0 0 1 7 1.2c0 2.4-3.5 3-3.5 5M12 19.2h.01");
            m["guide"]   = line ("M2 4h6a4 4 0 0 1 4 4v13a3 3 0 0 0-3-3H2zM22 4h-6a4 4 0 0 0-4 4v13a3 3 0 0 1 3-3h7z");   // an open book
            // the Discord mark (Simple Icons, CC0)
            m["discord"] = { juce::Drawable::parseSVGPath (
                "M20.317 4.3698a19.7913 19.7913 0 0 0 -4.8851 -1.5152 .0741 .0741 0 0 0 -.0785 .0371c-.211 .3753 -.4447 .8648 -.6083 1.2495 -1.8447 -.2762 -3.68 -.2762 -5.4868 0 "
                "-.1636 -.3933 -.4058 -.8742 -.6177 -1.2495a.077 .077 0 0 0 -.0785 -.037 19.7363 19.7363 0 0 0 -4.8852 1.515 .0699 .0699 0 0 0 -.0321 .0277"
                "C.5334 9.0458 -.319 13.5799 .0992 18.0578a.0824 .0824 0 0 0 .0312 .0561c2.0528 1.5076 4.0413 2.4228 5.9929 3.0294a.0777 .0777 0 0 0 .0842 -.0276"
                "c.4616 -.6304 .8731 -1.2952 1.226 -1.9942a.076 .076 0 0 0 -.0416 -.1057c-.6528 -.2476 -1.2743 -.5495 -1.8722 -.8923a.077 .077 0 0 1 -.0076 -.1277"
                "c.1258 -.0943 .2517 -.1923 .3718 -.2914a.0743 .0743 0 0 1 .0776 -.0105c3.9278 1.7933 8.18 1.7933 12.0614 0a.0739 .0739 0 0 1 .0785 .0095"
                "c.1202 .099 .246 .1981 .3728 .2924a.077 .077 0 0 1 -.0066 .1276 12.2986 12.2986 0 0 1 -1.873 .8914 .0766 .0766 0 0 0 -.0407 .1067"
                "c.3604 .698 .7719 1.3628 1.225 1.9932a.076 .076 0 0 0 .0842 .0286c1.961 -.6067 3.9495 -1.5219 6.0023 -3.0294a.077 .077 0 0 0 .0313 -.0552"
                "c.5004 -5.177 -.8382 -9.6739 -3.5485 -13.6604a.061 .061 0 0 0 -.0312 -.0286z"
                "M8.02 15.3312c-1.1825 0 -2.1569 -1.0857 -2.1569 -2.419 0 -1.3332 .9555 -2.4189 2.157 -2.4189 1.2108 0 2.1757 1.0952 2.1568 2.419 0 1.3332 -.9555 2.4189 -2.1569 2.4189z"
                "m7.9748 0c-1.1825 0 -2.1569 -1.0857 -2.1569 -2.419 0 -1.3332 .9554 -2.4189 2.1569 -2.4189 1.2108 0 2.1757 1.0952 2.1568 2.419 0 1.3332 -.946 2.4189 -2.1568 2.4189z"), true };
            return m;
        }();
        static const KeyIcon none;
        const auto it = icons.find (name);
        return it != icons.end() ? it->second : none;
    }

    // Draws an icon into box (s x s), in colour c
    inline void drawKeyIcon (juce::Graphics& g, const KeyIcon& icon, juce::Rectangle<float> box, juce::Colour c)
    {
        const float s = juce::jmin (box.getWidth(), box.getHeight());
        auto p = icon.path;
        p.applyTransform (juce::AffineTransform::scale (s / 24.0f).translated (box.getCentreX() - s * 0.5f, box.getCentreY() - s * 0.5f));
        g.setColour (c);
        if (icon.filled) g.fillPath (p);
        else g.strokePath (p, juce::PathStrokeType (juce::jmax (1.1f, s * 2.2f / 24.0f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ---- Messages. One look for all of them (a short note, a note with a key, loading, a question, an error):
    // a dark card with a round badge that says what it is, as the update window has. Toast, BusyNote and the
    // alert windows (RFLook::drawAlertBox) draw themselves with these.
    enum class Message { done = 0, working, ask, error, info };
    inline juce::Colour messageColour (Message m)
    {
        if (m == Message::error) return Theme::modern() ? Theme::rec : juce::Colour (0xffff8a70);
        return Theme::modern() ? Theme::accent : Theme::lcd;
    }
    inline juce::Colour messageFill() { return Theme::modern() ? Theme::panel2.withAlpha (1.0f) : juce::Colour (0xff23252e); }
    inline juce::Colour messageOutline (Message m) { return m == Message::error ? messageColour (m) : Theme::modern() ? Theme::line2 : juce::Colour (0xff565c7c); }
    inline const juce::Path& messageIcon (Message m)
    {
        static const std::array<juce::Path, 5> icons {
            juce::Drawable::parseSVGPath ("M5 12.5l4.5 4.5L19 7.5"),                                              // done: a tick
            juce::Drawable::parseSVGPath ("M12 3a9 9 0 1 0 9 9"),                                                 // working: most of a circle
            juce::Drawable::parseSVGPath ("M9 9a3.2 3.2 0 0 1 6.2 1.1c0 2.2 -3.2 2.7 -3.2 4.6M12 18.5h.01"),      // ask: ?
            juce::Drawable::parseSVGPath ("M12 6.5v7M12 17.5h.01"),                                               // error: !
            juce::Drawable::parseSVGPath ("M12 11v6.5M12 7h.01") };                                               // info: i
        return icons[(size_t) m];
    }
    inline void messageBadge (juce::Graphics& g, juce::Rectangle<float> box, Message m)
    {
        const float d = juce::jmin (box.getWidth(), box.getHeight());
        const auto circle = box.withSizeKeepingCentre (d, d);
        g.setColour (messageColour (m));
        g.drawEllipse (circle.reduced (1.0f), 2.0f);
        drawKeyIcon (g, { messageIcon (m), false }, circle.reduced (d * 0.19f), messageColour (m));
    }
    // The busy note's badge: RiffForge's pick and its wave in outline, as in the mark at the top left of the window,
    // with a spark running along the wave (phase 0 .. 1: how far along it is; the note repaints with the time).
    inline void messagePick (juce::Graphics& g, juce::Rectangle<float> box, float phase)
    {
        const float d = juce::jmin (box.getWidth(), box.getHeight());
        const auto place = juce::AffineTransform::translation (-512.0f, -497.0f).scaled (d / 585.0f).translated (box.getCentreX(), box.getCentreY());
        auto pick = Brand::pick(), wave = Brand::wave();
        pick.applyTransform (place); wave.applyTransform (place);
        const auto colour = messageColour (Message::working);
        const juce::PathStrokeType line (juce::jmax (1.6f, d * 0.056f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (colour); g.strokePath (pick, line);
        g.setColour (colour.withAlpha (0.35f)); g.strokePath (wave, line);
        // the spark: a third of the wave, running in at the left and out at the right
        const float len = wave.getLength(), from = (juce::jlimit (0.0f, 1.0f, phase) * 1.35f - 0.35f) * len, to = from + 0.35f * len;
        juce::Path spark;
        bool started = false;
        for (float at = juce::jmax (0.0f, from); at <= juce::jmin (len, to); at += 0.75f)
        {
            const auto point = wave.getPointAlongPath (at);
            if (std::exchange (started, true)) spark.lineTo (point); else spark.startNewSubPath (point);
        }
        g.setColour (colour); g.strokePath (spark, line);
    }
    // The card itself: a shadow, the fill and a hairline (red for an error)
    inline void messageCard (juce::Graphics& g, juce::Rectangle<float> r, Message m)
    {
        const float rad = Theme::soft() ? 6.0f : 10.0f;
        g.setColour (juce::Colours::black.withAlpha (Theme::isLight ? 0.18f : 0.4f)); g.fillRoundedRectangle (r.translated (0, 3.0f), rad);
        g.setColour (messageFill()); g.fillRoundedRectangle (r, rad);
        g.setColour (messageOutline (m)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }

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
            const float corner = juce::jmin (rad, Theme::soft() ? 6.0f : 10.0f);
            g.setColour (fill.getBrightness() < 0.06f ? Theme::screen : Theme::panel); g.fillRoundedRectangle (r, corner);
            g.setColour (Theme::line); g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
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
        if (r.isEmpty()) return;   // (Bloom in the Window has no strip for MONITOR: its button says so)
        if (Theme::soft())
        {
            g.setColour (Theme::line); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
            juce::Graphics::ScopedSaveState s (g);
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, (float) r.getCentreX(), (float) r.getCentreY()));
            g.setColour (Theme::muted);
            g.setFont (ui (12.0f, true));
            g.drawText (text, r.withSizeKeepingCentre (r.getHeight(), r.getWidth()), juce::Justification::centred);
            return;
        }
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
        if (Theme::soft()) return;   // just a gap between the cards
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
        if (Theme::soft())
        {
            const bool caption = size <= 10.0f;
            g.setFont (ui (caption ? 11.5f : 13.0f));
            g.setColour (caption ? Theme::muted : c);
            g.drawText (Theme::label (t), r, j);
            return;
        }
        g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain).withKerningFactor (0.06f));
        g.setColour (juce::Colours::white.withAlpha (c.getBrightness() < 0.5f ? 0.35f : 0.0f));
        g.drawText (t, r.translated (0, 1), j);
        g.setColour (c);
        g.drawText (t, r, j);
    }

    inline void lcdBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (Theme::soft()) { control (g, r.reduced (0.5f), Theme::fieldBg); return; }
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
        setColour (juce::Slider::textBoxOutlineColourId, soft() ? line2 : juce::Colour (0xff1a1a1a));
        setColour (juce::Slider::textBoxBackgroundColourId, lcd);
        setColour (juce::ToggleButton::textColourId, text);
        // ticks (e.g. SETTINGS' active input channels): the modern themes' "LCD" is the dark field colour,
        // which made them invisible, so those use the accent
        // (and an accent too close to the list's background, like a dark purple on dark purple, uses the text colour)
        {
            const auto listBg = panel.withAlpha (1.0f);
            const bool accentShows = std::abs (accent.getPerceivedBrightness() - listBg.getPerceivedBrightness()) > 0.5f;
            setColour (juce::ToggleButton::tickColourId, ! modern() ? lcd : accentShows ? accent : text);
        }
        setColour (juce::ListBox::textColourId, text);   // the light themes' lists were white on white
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
        auto& p = b.getProperties();
        const bool on = b.getToggleState() || (bool) p["hot"];   // "hot": drawn like a key that's on (MIX DOWN)
        if (Theme::soft()) { softButton (g, b, r, over, down); return; }
        if (Theme::modern())
        {
            if (p["tab"])
            {
                if (on)
                {   // the selected tab: tinted, outlined and underlined in the accent colour, so it can't be missed
                    const float tr = Theme::corner (7.0f, r.getHeight());
                    g.setColour (Theme::panel2); g.fillRoundedRectangle (r, tr);
                    g.setColour (Theme::accent.withAlpha (0.16f)); g.fillRoundedRectangle (r, tr);
                    g.setColour (Theme::accent); g.drawRoundedRectangle (r.reduced (0.75f), tr, 1.5f);
                    g.fillRoundedRectangle (r.withTop (r.getBottom() - 4).reduced (5, 0), 2);
                }
                else if (over) { g.setColour (Theme::hover.withAlpha (0.6f)); g.fillRoundedRectangle (r, Theme::corner (7.0f, r.getHeight())); }
                tabLight (g, b, r);
                return;
            }
            juce::Colour fill = Theme::panel2, border = over ? Theme::line2.contrasting (0.15f) : Theme::line2;
            const float rad = p["round"] ? juce::jmin (r.getWidth(), r.getHeight()) / 2 : Theme::corner (7.0f, r.getHeight());
            if (on && p["led"]) { fill = Theme::accent.withAlpha (0.08f); border = Theme::accent; }
            else if (on && p.contains ("onColour")) fill = border = juce::Colour ((juce::uint32) (juce::int64) p["onColour"]);
            else if (on) fill = border = Theme::accent;
            if (over && ! on) fill = fill.brighter (0.06f);
            if (down) fill = fill.brighter (0.12f);
            const auto shape = Skin::keyShape (r, rad, b);
            g.setColour (fill); g.fillPath (shape);
            g.setColour (border); g.strokePath (shape, juce::PathStrokeType (1.0f));
            return;
        }
        if (p["tab"])
        {
            const float tr = Theme::corner (3.0f, r.getHeight());
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xff5c5f6a) : over ? juce::Colour (0xff3d3e46) : juce::Colour (0xff35363d), 0, r.getY(),
                                                     on ? juce::Colour (0xff3a3c44) : juce::Colour (0xff222328), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, tr);
            g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, tr, 1);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.3f : 0.15f)); g.fillRect (r.reduced (2, 1).withHeight (1));
            if (on)
            {   // the selected tab: lit outline and a thick amber bar along the bottom
                g.setColour (Theme::lcd); g.drawRoundedRectangle (r.reduced (1.0f), 3, 1.5f);
                g.fillRoundedRectangle (r.withTop (r.getBottom() - 5).reduced (4, 1), 1.5f);
            }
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
        const float kr = Theme::corner (3.0f, r.getHeight());
        const auto shape = Skin::keyShape (r, kr, b);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillPath (shape, juce::AffineTransform::translation (0, 1.2f));
        g.setGradientFill (juce::ColourGradient (hi, 0, r.getY(), lo, 0, r.getBottom(), false));
        g.fillPath (shape);
        g.setColour (juce::Colour (0xff4f4a40)); g.strokePath (shape, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillRect (r.reduced (3, 1).withHeight (1));
        if (p["led"]) Skin::led (g, juce::Rectangle<float> (r.getRight() - 14, r.getCentreY() - 5, 7, 10), on,
                                 p.contains ("ledColour") ? juce::Colour ((juce::uint32) (juce::int64) p["ledColour"]) : Theme::rec);
    }

    // Bloom in the Window: flat keys with a darker bottom edge, filled with the accent while they're on. The selected
    // tab is a card with a short accent bar, and a "flat" button (a layer's X) only shows under the mouse.
    static void softButton (juce::Graphics& g, juce::Button& b, juce::Rectangle<float> r, bool over, bool down)
    {
        auto& p = b.getProperties();
        const bool on = b.getToggleState() || (bool) p["hot"];
        if (p["tab"])
        {
            if (on)
            {
                Skin::control (g, r, Theme::panel, Theme::line, Theme::line);
                g.setColour (Theme::accent);
                g.fillRoundedRectangle (r.getCentreX() - 10.0f, r.getBottom() - 3.0f, 20.0f, 3.0f, 1.5f);
            }
            else if (over) { g.setColour (Theme::hover); g.fillRoundedRectangle (r, 4); }
            tabLight (g, b, r);
            return;
        }
        if (p["flat"])
        {
            if (over || down) { g.setColour (down ? Theme::line : Theme::hover); g.fillRoundedRectangle (r, 4); }
            return;
        }
        auto fill = down ? Theme::bg : over ? Theme::hover : Theme::panel2;
        if (on)
        {
            fill = p.contains ("onColour") && ! p["led"] ? juce::Colour ((juce::uint32) (juce::int64) p["onColour"]) : Theme::accent;
            if (over) fill = fill.brighter (0.1f);
            if (down) fill = fill.darker (0.2f);
        }
        if (p["round"])
        {
            const float d = juce::jmin (r.getWidth(), r.getHeight());
            const auto border = on ? fill : Theme::line2;
            Skin::control (g, r.withSizeKeepingCentre (d, d), fill, border, border, d * 0.5f);
            return;
        }
        if (p["joined"])
        {   // a key in a bar of keys: Skin::control's look, with only the bar's outer corners rounded
            const auto shape = Skin::keyShape (r, Theme::corner (4.0f, r.getHeight()), b);
            g.setColour (fill); g.fillPath (shape);
            g.setColour (on ? fill : Theme::line); g.strokePath (shape, juce::PathStrokeType (1.0f));
            g.setColour (on ? fill.darker (0.4f) : down ? Theme::line : Theme::line2);
            g.fillRect (r.getX() + 2.0f, r.getBottom() - 0.5f, r.getWidth() - 4.0f, 1.0f);
            return;
        }
        Skin::control (g, r, fill, on ? fill : Theme::line, on ? fill.darker (0.4f) : down ? Theme::line : Theme::line2);
    }

    static void softButtonText (juce::Graphics& g, juce::TextButton& b)
    {
        auto& p = b.getProperties();
        const bool tab = p["tab"], on = b.getToggleState() || (bool) p["hot"];
        if (p["flat"])
        {
            const auto c = b.getLocalBounds().toFloat().getCentre();
            g.setColour (Theme::muted.withAlpha (b.isEnabled() ? 1.0f : 0.4f));
            g.drawLine (c.x - 4, c.y - 4, c.x + 4, c.y + 4, 1.3f);
            g.drawLine (c.x + 4, c.y - 4, c.x - 4, c.y + 4, 1.3f);
            return;
        }
        auto col = tab ? (on || engaged (b) ? Theme::text : Theme::muted) : on ? Theme::onAccent : Theme::text;
        if (on && ! tab && p.contains ("onColour") && ! p["led"]) col = Theme::textOn (juce::Colour ((juce::uint32) (juce::int64) p["onColour"]));
        if (! on && p.contains ("textColour")) col = juce::Colour ((juce::uint32) (juce::int64) p["textColour"]);
        g.setColour (b.isEnabled() ? col : col.withAlpha (0.4f));
        g.setFont (tab ? Skin::ui (14.0f, on) : Skin::ui (juce::jmin (13.0f, (float) b.getHeight() * 0.62f), p["bold"]));
        auto area = b.getLocalBounds().reduced (4, 0);
        if (tab || p["lamp"]) area.removeFromRight (16);   // (a tab, or a key with a tab light: MASTER FX, RIFF FX)
        if (p.contains ("icon")) { iconAndText (g, b, area, Theme::label (b.getButtonText()), b.isEnabled() ? col : col.withAlpha (0.4f)); return; }
        g.drawFittedText (Theme::label (b.getButtonText(), tab), area, juce::Justification::centred, 1);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        if (Theme::soft()) { softButtonText (g, b); return; }
        auto& p = b.getProperties();
        const bool tab = p["tab"];
        // tabs: the selected one is bright, the rest are dimmed (their status lights show what's in use)
        auto col = tab ? (b.getToggleState() ? juce::Colours::white : Theme::text.withAlpha (engaged (b) ? 0.62f : 0.4f)) : (p["dark"] ? Theme::text : Theme::keyText);
        if (Theme::modern())
        {
            const bool on = b.getToggleState() || (bool) p["hot"];
            col = tab ? (on ? Theme::text : Theme::muted.withAlpha (engaged (b) ? 0.95f : 0.6f)) : on ? (p["led"] ? Theme::accent : Theme::onAccent) : Theme::text;
            if (on && p.contains ("onColour") && ! p["led"]) col = Theme::textOn (juce::Colour ((juce::uint32) (juce::int64) p["onColour"]));
            if (p.contains ("textColour") && ! on) col = juce::Colour ((juce::uint32) (juce::int64) p["textColour"]);
            if (! b.isEnabled()) col = col.withAlpha (0.35f);
            g.setColour (col);
            g.setFont (juce::FontOptions (tab ? 14.0f : (float) juce::jmin (13, b.getHeight() - 8), juce::Font::bold));
            if (p.contains ("icon")) { iconAndText (g, b, b.getLocalBounds().reduced (4, 0), b.getButtonText(), col); return; }
            g.drawFittedText (b.getButtonText(), tab || p["lamp"] ? b.getLocalBounds().reduced (4, 0).withTrimmedRight (16) : b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
            return;
        }
        if (p.contains ("textColour") && ! b.getToggleState()) col = juce::Colour ((juce::uint32) (juce::int64) p["textColour"]);
        if (! b.isEnabled()) col = col.withAlpha (0.35f);
        g.setColour (col);
        const float size = tab ? 14.0f : (float) juce::jmin (13, b.getHeight() - 7);
        g.setFont (juce::FontOptions (size, juce::Font::bold).withKerningFactor (0.04f));
        auto area = b.getLocalBounds().reduced (4, 0);
        if (p["led"] || tab) area.removeFromRight (14);
        if (p.contains ("icon")) { iconAndText (g, b, area, b.getButtonText(), col); return; }
        g.drawFittedText (b.getButtonText(), area, juce::Justification::centred, 1);
    }

    // A key with an icon (the file keys): the icon in the text's colour left of the words, the two centred together.
    // The keys' "fontSize" property sets the words' size (the layout makes it smaller when the row is short of room).
    // An "iconOnly" key (HELP / SUPPORT) shows just its icon, with "menuArrow" a small arrow after it; its name stays
    // for the tooltip and screen readers. "menuArrow" on a key with words puts the arrow at its right-hand end, and
    // "leftAligned" starts the icon at the left edge, so the icons of keys in a column line up (REF, VERSION).
    static juce::Font iconKeyFont (float size)
    {
        if (Theme::soft()) return Skin::ui (size);
        if (Theme::modern()) return juce::FontOptions (size, juce::Font::bold);
        return juce::FontOptions (size, juce::Font::bold).withKerningFactor (0.04f);
    }
    static float iconKeyIcon (float fontSize) { return std::round (fontSize * 14.0f / 13.0f); }
    static float iconKeyGap (float fontSize) { return std::round (fontSize * 5.0f / 13.0f); }
    // how much narrower the words may be drawn when a key is short of room (drawFittedText squeezes them)
    static constexpr float iconKeyNarrowest = 0.88f;
    // the width a key needs for its icon and words at this size (the words drawn `narrow` times their width), with room either side
    static int iconKeyWidth (const juce::TextButton& b, float fontSize, float narrow = 1.0f)
    {
        const auto words = juce::GlyphArrangement::getStringWidth (iconKeyFont (fontSize), Theme::label (b.getButtonText()));
        return (int) std::ceil (iconKeyIcon (fontSize) + iconKeyGap (fontSize) + words * narrow + fontSize * 0.9f);
    }
    static void menuArrow (juce::Graphics& g, juce::Point<float> c, juce::Colour col)
    {
        juce::Path tri;
        tri.addTriangle (c.x - 3.5f, c.y - 1.5f, c.x + 3.5f, c.y - 1.5f, c.x, c.y + 2.5f);
        g.setColour (col);
        g.fillPath (tri);
    }
    static void iconAndText (juce::Graphics& g, juce::TextButton& b, juce::Rectangle<int> area, const juce::String& text, juce::Colour col)
    {
        auto& p = b.getProperties();
        const auto& icon = Skin::keyIcon (p["icon"].toString());
        if (p["iconOnly"])
        {
            const float s = p.contains ("iconSize") ? (float) p["iconSize"] : juce::jlimit (8.0f, 15.0f, (float) b.getHeight() - 8.0f);
            auto r = b.getLocalBounds().toFloat();
            if (p["menuArrow"])
            {   // a key that opens a menu: the icon, then a small arrow pointing down
                menuArrow (g, r.removeFromRight (r.getWidth() * 0.38f).withTrimmedRight (6.0f).getCentre(), col);
                r.removeFromLeft (3.0f);
            }
            if (p["led"] && ! Theme::modern()) r.removeFromRight (10.0f);   // (the lamp at its right-hand end)
            Skin::drawKeyIcon (g, icon, juce::Rectangle<float> (s, s).withCentre (r.getCentre()), col);
            return;
        }
        const float size = juce::jmin ((float) p.getWithDefault ("fontSize", 13.0f), (float) b.getHeight() - 8.0f);
        const auto f = iconKeyFont (size);
        const float s = juce::jmin (iconKeyIcon (size), (float) b.getHeight() - 6.0f), gap = iconKeyGap (size);
        if (p["menuArrow"]) menuArrow (g, area.removeFromRight (14).toFloat().getCentre(), col);
        const auto a = area.toFloat();
        const float total = s + gap + juce::GlyphArrangement::getStringWidth (f, text);
        const float x = p["leftAligned"] ? a.getX() + 3.0f : juce::jmax (a.getX(), std::round (a.getCentreX() - total * 0.5f));
        Skin::drawKeyIcon (g, icon, { x, a.getCentreY() - s * 0.5f, s, s }, col);
        g.setColour (col);
        g.setFont (f);
        g.drawFittedText (text, area.withLeft (juce::roundToInt (x + s + gap)), juce::Justification::centredLeft, 1, iconKeyNarrowest - 0.03f);
    }

    // Tabs carry an "engaged" status light, separate from which tab is selected:
    // lit (and glowing, if glow is on) when that feature is in use, grey when it isn't.
    static bool engaged (const juce::Button& b) { return (bool) b.getProperties()["engaged"]; }
    static void tabLight (juce::Graphics& g, juce::Button& b, juce::Rectangle<float> r)
    {
        auto& p = b.getProperties();
        if (p["ownLight"]) return;   // (the SETTINGS cog draws its light in its middle)
        const bool on = engaged (b);
        const auto c = p.contains ("engagedColour") ? juce::Colour ((juce::uint32) (juce::int64) p["engagedColour"]) : Theme::ok;
        if (Theme::modern())
        {
            auto dot = juce::Rectangle<float> (7, 7).withCentre ({ r.getRight() - 12, r.getCentreY() });
            if (on)
            {
                if (! Theme::soft() || Theme::glow() > 0)
                for (int i = 3; i >= 1; --i) { g.setColour (c.withAlpha ((0.10f + 0.22f * Theme::glow()) / i)); g.fillEllipse (dot.expanded (i * (1.5f + 1.5f * Theme::glow()))); }
                g.setColour (c); g.fillEllipse (dot);
            }
            else if (Theme::soft()) { g.setColour (Theme::line2); g.drawEllipse (dot.reduced (0.5f), 1.0f); }
            else { g.setColour (Theme::muted.withAlpha (0.35f)); g.fillEllipse (dot); }
            return;
        }
        auto led = juce::Rectangle<float> (r.getRight() - 13, r.getCentreY() - 5, 6, 10);
        if (on && Theme::glow() > 0)
            for (int i = 3; i >= 1; --i) { g.setColour (c.withAlpha (0.16f * Theme::glow() / i)); g.fillRoundedRectangle (led.expanded (i * 2.0f), 3.0f + i); }
        Skin::led (g, led, on, on ? c : juce::Colour (0xff8a8a8a));
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::FontOptions ((float) juce::jmin (13, h - 7), juce::Font::bold); }

    // Questions and warnings (juce::AlertWindow) are the message card too: the badge says which it is
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert, const juce::Rectangle<int>&, juce::TextLayout& textLayout) override
    {
        const auto type = alert.getAlertType();
        const auto kind = type == juce::MessageBoxIconType::WarningIcon ? Skin::Message::error
                        : type == juce::MessageBoxIconType::InfoIcon ? Skin::Message::info : Skin::Message::ask;
        g.fillAll (Skin::messageFill());
        g.setColour (Skin::messageOutline (Skin::Message::ask)); g.drawRect (alert.getLocalBounds().toFloat(), 1.0f);
        int textX = 1;
        if (type != juce::MessageBoxIconType::NoIcon)
        {
            Skin::messageBadge (g, juce::Rectangle<float> (22.0f, 22.0f, 40.0f, 40.0f), kind);
            textX += 80;   // (what juce::AlertWindow leaves for its icon)
        }
        g.setColour (alert.findColour (juce::AlertWindow::textColourId));
        textLayout.draw (g, juce::Rectangle<int> (textX, 30, alert.getWidth() - 2, alert.getHeight() - getAlertWindowButtonHeight() - 20).toFloat());
    }
    juce::Font getAlertWindowTitleFont() override { return juce::FontOptions (16.0f, juce::Font::bold); }
    juce::Font getAlertWindowMessageFont() override { return juce::FontOptions (13.5f); }
    int getAlertWindowButtonHeight() override { return 30; }
    // The key that goes ahead (the first of two or three) stands out: red when it takes something away, else in the accent colour
    juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message, const juce::String& button1, const juce::String& button2,
                                          const juce::String& button3, juce::MessageBoxIconType iconType, int numButtons, juce::Component* associated) override
    {
        auto* aw = juce::LookAndFeel_V4::createAlertWindow (title, message, button1, button2, button3, iconType, numButtons, associated);
        if (numButtons >= 2)
            for (auto* child : aw->getChildren())
                if (auto* first = dynamic_cast<juce::TextButton*> (child); first != nullptr && first->getButtonText() == button1)
                {
                    first->getProperties().set ("hot", true);
                    if (takesAway (button1)) first->getProperties().set ("onColour", (juce::int64) juce::Colour (0xffe2492f).getARGB());
                    break;
                }
        return aw;
    }
    static bool takesAway (const juce::String& key)
    {
        for (auto* word : { "delete", "discard", "remove", "replace", "clear", "reset", "overwrite", "don't save" }) if (key.startsWithIgnoreCase (word)) return true;
        return false;
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto box = juce::Rectangle<float> (2, (b.getHeight() - 14) / 2.0f, 14, 14);
        g.setColour (Theme::modern() ? Theme::fieldBg : juce::Colour (0xff111218)); g.fillRoundedRectangle (box, 3);
        g.setColour (over ? Theme::steelHi : Theme::steelLo); g.drawRoundedRectangle (box, 3, 1);
        if (b.getToggleState()) { if (Theme::modern()) { g.setColour (Theme::accent); g.fillRoundedRectangle (box.reduced (3.5f), 1.5f); } else Skin::led (g, box.reduced (3.5f), true, Theme::lcd); }
        g.setColour (b.findColour (juce::ToggleButton::textColourId));
        g.setFont (Skin::font (13.0f));
        g.drawFittedText (Theme::label (b.getButtonText()), b.getLocalBounds().withTrimmedLeft (22), juce::Justification::centredLeft, 1);
    }

    // Knob styles via slider property "knob": chrome (default), red, black, satin
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto style = s.getProperties()["knob"].toString();
        auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        if (style == "satin")
        {   // The layers' FX devices, on every theme: light, smooth aluminium with a ring of light for the value
            const float size = juce::jmin (area.getWidth(), area.getHeight()) - 2.0f, ang = a0 + pos * (a1 - a0);
            const auto ring = area.withSizeKeepingCentre (size, size);
            const auto c = ring.getCentre();
            const float rr = size * 0.5f - 2.0f;
            const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            juce::Path track, val;
            track.addCentredArc (c.x, c.y, rr, rr, 0, a0, a1, true);
            g.setColour (juce::Colours::black.withAlpha (0.38f)); g.strokePath (track, stroke);
            if (pos > 0.001f)
            {
                val.addCentredArc (c.x, c.y, rr, rr, 0, a0, ang, true);
                g.setColour (juce::Colours::white.withAlpha (s.isEnabled() ? 0.95f : 0.4f)); g.strokePath (val, stroke);
            }
            const float kr = rr * 0.72f;
            const auto cap = juce::Rectangle<float> (kr * 2, kr * 2).withCentre (c);
            g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (cap.translated (0, kr * 0.22f).expanded (1.0f));   // its shadow
            g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x, cap.getY(), juce::Colour (0xff868b96), c.x, cap.getBottom(), false));
            g.fillEllipse (cap);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff7f8fa), cap.getX(), cap.getY(), juce::Colour (0xffb4b9c2), cap.getRight(), cap.getBottom(), false));
            g.fillEllipse (cap.reduced (2.0f));
            juce::Path pointer;
            pointer.addRoundedRectangle (-1.3f, -kr + 4.0f, 2.6f, kr * 0.5f, 1.3f);
            g.setColour (juce::Colour (0xff1a1c21));
            g.fillPath (pointer, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
            return;
        }
        if (Theme::soft())
        {
            const float size = juce::jmin (area.getWidth(), area.getHeight()) - 6.0f, ang = a0 + pos * (a1 - a0);
            const auto ring = area.withSizeKeepingCentre (size, size);
            const auto mid = ring.getCentre();
            const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            juce::Path track, val, pointer;
            track.addCentredArc (mid.x, mid.y, size / 2, size / 2, 0, a0, a1, true);
            g.setColour (Theme::line2); g.strokePath (track, stroke);
            if (pos > 0.001f)
            {
                val.addCentredArc (mid.x, mid.y, size / 2, size / 2, 0, a0, ang, true);
                g.setColour (Theme::accent); g.strokePath (val, stroke);
            }
            const auto cap = ring.reduced (juce::jmin (6.0f, size * 0.16f));
            g.setColour (Theme::line2); g.fillEllipse (cap.translated (0, 1));
            g.setColour (Theme::knobHi); g.fillEllipse (cap);
            g.setColour (Theme::line2); g.drawEllipse (cap, 1.0f);
            pointer.addRoundedRectangle (-1.25f, -cap.getHeight() / 2 + 3, 2.5f, cap.getHeight() * 0.28f, 1.25f);
            g.setColour (Theme::text); g.fillPath (pointer, juce::AffineTransform::rotation (ang).translated (mid));
            return;
        }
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
        if (Theme::soft())
        {
            const float zero = s.getMinimum() < 0 ? (float) x + (float) w * 0.5f : (float) x;
            const float rad = juce::jlimit (5.0f, 9.0f, (float) h * 0.5f - 1.0f);
            const float a = s.isEnabled() ? 1.0f : 0.4f;
            g.setColour (Theme::line2.withMultipliedAlpha (a)); g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
            g.setColour (Theme::accent.withMultipliedAlpha (a)); g.fillRoundedRectangle (juce::jmin (zero, pos), cy - 2, std::abs (pos - zero), 4, 2);
            auto dot = juce::Rectangle<float> (rad * 2, rad * 2).withCentre ({ pos, cy });
            g.setColour (Theme::line2); g.fillEllipse (dot);
            g.setColour (Theme::fieldBg); g.fillEllipse (dot.reduced (1.0f));
            g.setColour (Theme::accent.withMultipliedAlpha (a)); g.fillEllipse (dot.reduced (rad * 0.45f));
            return;
        }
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

    int getSliderThumbRadius (juce::Slider& s) override
    {
        const int r = LookAndFeel_V4::getSliderThumbRadius (s);
        return Theme::soft() ? juce::jmin (9, r) : r;
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        if (Theme::soft())
        {
            Skin::control (g, r.reduced (0.5f), Theme::panel2, Theme::line, box.hasKeyboardFocus (true) ? Theme::accent : Theme::line2);
            const float ax = (float) w - 13, ay = (float) h * 0.5f;
            juce::Path a; a.startNewSubPath (ax - 4, ay - 2); a.lineTo (ax, ay + 2); a.lineTo (ax + 4, ay - 2);
            g.setColour (Theme::muted.withAlpha (box.isEnabled() ? 1.0f : 0.4f)); g.strokePath (a, juce::PathStrokeType (1.3f));
            return;
        }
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
        // (a box given its own text colour keeps it: the OG FX drawer's yellow menus have dark text)
        label.setColour (juce::Label::textColourId, box.getProperties()["lcd"] ? Theme::lcdText
                                                    : box.isColourSpecified (juce::ComboBox::textColourId) ? box.findColour (juce::ComboBox::textColourId)
                                                    : Theme::text);
    }
    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override
    {
        g.setColour (box.getProperties()["lcd"] ? Theme::lcdText.withAlpha (0.6f) : Theme::muted);
        g.setFont (getComboBoxFont (box));
        g.drawFittedText (Theme::label (box.getTextWhenNothingSelected()), label.getBounds().reduced (2, 1), label.getJustificationType(), 1);
    }
    // Bloom in the Window: labels in its own font, and not in capitals
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (! Theme::soft() || l.isBeingEdited()) { LookAndFeel_V4::drawLabel (g, l); return; }
        g.fillAll (l.findColour (juce::Label::backgroundColourId));
        const auto was = getLabelFont (l);
        const bool inCombo = dynamic_cast<juce::ComboBox*> (l.getParentComponent()) != nullptr;
        const bool strong = was.isBold() && was.getTypefaceName() != juce::Font::getDefaultMonospacedFontName();
        const auto area = getLabelBorderSize (l).subtractedFrom (l.getLocalBounds());
        g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.5f));
        g.setFont (inCombo ? was : Skin::font (was.getHeight(), strong));
        g.drawFittedText (Theme::label (l.getText()), area, l.getJustificationType(),
                          juce::jmax (1, (int) ((float) area.getHeight() / was.getHeight())), l.getMinimumHorizontalScale());
        g.setColour (l.findColour (juce::Label::outlineColourId));
        g.drawRect (l.getLocalBounds());
    }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { if (Theme::soft()) return Skin::ui (13.0f); return b.getProperties()["lcd"] ? Skin::mono (12.5f) : juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (e.getProperties()["lcd"]) { Skin::lcdBox (g, { 0, 0, (float) w, (float) h }); return; }
        if (e.getProperties()["notes"])
        {
            if (Theme::soft()) return;   // (written straight on their card)
            if (Theme::modern()) { g.setColour (Theme::notesBg); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6); g.setColour (Theme::line2); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1); return; }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff7ec5e), 0, 0, juce::Colour (0xffe9d93a), 0, (float) h, false));
            g.fillRoundedRectangle (0, 0, (float) w, (float) h, 3);
            return;
        }
        LookAndFeel_V4::fillTextEditorBackground (g, w, h, e);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (Theme::soft())
        {   // the field being typed in: an accent line along its bottom edge
            if (e.hasKeyboardFocus (true) && ! e.getProperties()["notes"]) { g.setColour (Theme::accent); g.fillRoundedRectangle (1.0f, (float) h - 2.0f, (float) w - 2.0f, 2.0f, 1.0f); }
            return;
        }
        if (e.getProperties()["lcd"] || e.getProperties()["notes"]) return;
        if (e.hasKeyboardFocus (true)) { g.setColour (Theme::lcd); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 3, 1); }
    }
};

// 2.4.5: a slider that a right-click doesn't move (the right-click is for its menu: MIDI learn)
class MenuSafeSlider : public juce::Slider
{
public:
    void mouseDown (const juce::MouseEvent& e) override { rightClick = e.mods.isPopupMenu(); if (! rightClick) juce::Slider::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! rightClick) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! rightClick) juce::Slider::mouseUp (e); rightClick = false; }
private:
    bool rightClick = false;
};

// ---------------------------------------------------------------- knob with label + value
// 2.4.4: a lane's volume or pan slider that shows its value under the track ("-1.9 dB", "L 30", "C"),
// so layers can be balanced by number. Give it the whole row's height: the track stays in the middle.
class ValueSlider : public MenuSafeSlider
{
public:
    enum Shows { volume, pan };
    explicit ValueSlider (Shows s = volume) : shows (s) {}
    static juce::String volumeText (double gain)
    {
        if (gain <= 0.0005) return "-inf dB";
        const double db = 20.0 * std::log10 (gain);
        return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB";
    }
    static juce::String panText (double p)
    {
        const int pc = juce::roundToInt (std::abs (p) * 100.0);
        return pc == 0 ? juce::String ("C") : juce::String (p < 0 ? "L " : "R ") + juce::String (pc);
    }
    // the pan as a lane shows it under its knob, so it says what the knob is for: "PAN C", "PAN L30", "PAN R100"
    static juce::String panLabel (double p) { return "PAN " + panText (p).removeCharacters (" "); }
    juce::String valueText() const { return shows == volume ? volumeText (getValue()) : panText (getValue()); }
    void paint (juce::Graphics& g) override
    {
        juce::Slider::paint (g);
        if (getHeight() < 36) return;   // (no room under the track)
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.setColour (Theme::muted.withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
        g.drawText (valueText(), getLocalBounds().removeFromBottom (11), juce::Justification::centred, false);
    }
    void valueChanged() override { juce::Slider::valueChanged(); repaint(); }
private:
    Shows shows;
};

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
    juce::Slider& getSlider() { return slider; }   // (MIDI learn)
    double getValue() const { return slider.getValue(); }
    void lookAndFeelChanged() override
    {
        const auto txt = onDark ? juce::Colour (0xfff2f2f2) : Theme::text;
        label.setColour (juce::Label::textColourId, txt.withAlpha (0.9f));
        value.setColour (juce::Label::textColourId, txt.withAlpha (0.65f));
    }
    // On a dark plate whatever the theme (The Rig's stompboxes): light lettering
    void setOnDark (bool d) { if (d != onDark) { onDark = d; lookAndFeelChanged(); } }
    bool onDark = false;
    bool beside = false;   // Bloom in the Window: the name and value next to the knob instead of under it
    void resized() override
    {
        auto r = getLocalBounds();
        const bool side = beside && Theme::soft();
        for (auto* l : { &label, &value }) l->setJustificationType (side ? juce::Justification::centredLeft : juce::Justification::centred);
        if (side)
        {
            const int size = juce::jmin (46, r.getHeight());
            slider.setBounds (r.removeFromLeft (size).withSizeKeepingCentre (size, size));
            auto t = r.withSizeKeepingCentre (r.getWidth(), 32);
            label.setBounds (t.removeFromTop (16));
            value.setBounds (t);
            return;
        }
        const int d = juce::jmin (r.getWidth(), r.getHeight() - 26);
        slider.setBounds (r.removeFromTop (d).withSizeKeepingCentre (d, d));
        label.setBounds (r.removeFromTop (13));
        value.setBounds (r.removeFromTop (12));
    }
    std::function<void (double)> onChange;
    MenuSafeSlider slider;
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
        if (Theme::soft())
        {
            const float h = juce::jmin (17.0f, (float) getHeight() - 1.0f), dot = h - 7.0f;
            auto m = getLocalBounds().toFloat().withSizeKeepingCentre (juce::jmin (34.0f, (float) getWidth() - 1.0f), h);
            const bool on = getToggleState();
            const auto rim = on ? Theme::accent : Theme::toggleOffRim;
            Skin::control (g, m, on ? Theme::accent : over ? Theme::hover : Theme::toggleOff, rim, rim, h * 0.5f);
            g.setColour (on ? Theme::onAccent : Theme::toggleKnob);
            g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ on ? m.getRight() - h * 0.5f : m.getX() + h * 0.5f, m.getCentreY() }));
            return;
        }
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
    explicit LedMeter (int channels = 1, int segs = 20) : nch (channels), segments (segs)
    {
        levels.resize ((size_t) channels, 0.0f); holds.resize ((size_t) channels, 0.0f); holdFor.resize ((size_t) channels, 0);
        meanSquares.resize ((size_t) channels, 0.0f);
    }
    juce::String title;   // Bloom in the Window: a name and the last peak in dB to the left of the bars ("" = just the bars)
    bool followsLook = false;   // drawn and moving as the LOOK window's LEVELS METER settings say (the LEVELS meter)
    // Once per frame (30 a second). meanSquare: the signal's mean square since the last frame, for the
    // Peak + RMS style (-1: not known, then it follows the peaks).
    void push (float peak, int ch = 0, float meanSquare = -1.0f)
    {
        const float db = 20.0f * std::log10 (juce::jmax (peak, 1.0e-5f));
        const float v = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const auto i = (size_t) juce::jlimit (0, nch - 1, ch);
        auto& l = levels[i];
        const bool styled = styledNow();
        constexpr float frames = 30.0f, range = 60.0f;   // (levels are 0..1 for -60..0 dB)
        l = juce::jmax (v, l - (styled ? Theme::meterFall / range / frames : 0.035f));
        // the last peak stays up for 1.5 seconds, then falls back (Bloom in the Window shows it; the styled LEVELS
        // meter as long and as fast as the LOOK window says)
        if (v >= holds[i]) { holds[i] = v; holdFor[i] = styled ? juce::roundToInt (Theme::meterHold * frames) : 45; }
        else if (--holdFor[i] < 0) holds[i] = juce::jmax (l, holds[i] - (styled ? Theme::meterPeakFall / range / frames : 0.02f));
        // loudness: the mean square, averaged over about 300 ms
        const float ms = meanSquare >= 0.0f ? meanSquare : peak * peak * 0.2f;
        meanSquares[i] += (1.0f - std::exp (-1.0f / (0.3f * frames))) * (ms - meanSquares[i]);
        limitFor = peak > 0.89f ? 45 * nch : juce::jmax (0, limitFor - 1);   // at the master limiter's ceiling, like the VU meters' lamp
        repaint();
    }
    void setFraction (float v, int ch = 0)   // 0..1 straight (the LOAD meter)
    {
        auto& l = levels[(size_t) juce::jlimit (0, nch - 1, ch)];
        if (std::abs (l - v) < 0.004f) return;
        l = juce::jlimit (0.0f, 1.0f, v);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        if (Theme::soft()) { paintBars (g); return; }
        if (styledNow()) { paintStyled (g); return; }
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
    bool styledNow() const { return followsLook && ! Theme::soft() && Theme::meterStyle != Theme::MeterStyle::classic; }
    // Where a level sits along the meter, 0..1: straight in dB, or on the IEC 60268-18 scale of mixing desks,
    // which gives the top 20 dB half of the meter
    static float scalePos (float db, bool iec)
    {
        if (! iec) return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const float d = db < -60.0f ? 0.0f : db < -50.0f ? (db + 60.0f) * 0.5f + 2.5f : db < -40.0f ? (db + 50.0f) * 0.75f + 7.5f
                      : db < -30.0f ? (db + 40.0f) * 1.5f + 15.0f : db < -20.0f ? (db + 30.0f) * 2.0f + 30.0f : db < 0.0f ? (db + 20.0f) * 2.5f + 50.0f : 100.0f;
        return juce::jlimit (0.0f, 1.0f, (d - 2.5f) / 97.5f);
    }
    static float dbAt (float pos, bool iec)   // (the other way round)
    {
        float lo = -60.0f, hi = 0.0f;
        for (int k = 0; k < 24; ++k) { const float m = (lo + hi) * 0.5f; (scalePos (m, iec) < pos ? lo : hi) = m; }
        return (lo + hi) * 0.5f;
    }
    // The LEVELS meter in the style the LOOK window picked:
    //   Fine        36 LEDs of 1.7 dB
    //   Desk        48 LEDs on the mixing-desk scale (the top 20 dB in 0.8 dB steps), the peak in dB and a limit lamp
    //   Thin        thin LEDs of about half a dB, as many as fit
    //   Peak + RMS  bright up to the loudness (RMS over 300 ms), dimmed from there up to the peak; desk scale, peak in dB
    //   Smooth      24 LEDs, the top one lit only as far as the level reaches
    // and in all of them the peak held as one lit LED (unless the hold time is 0).
    void paintStyled (juce::Graphics& g)
    {
        using S = Theme::MeterStyle;
        const auto style = Theme::meterStyle;
        const bool iec = style == S::desk || style == S::peakRms;
        auto r = getLocalBounds().toFloat();
        if (iec && r.getWidth() > 240.0f) paintReadout (g, r.removeFromRight (66.0f));
        g.setColour (Theme::modern() ? Theme::meterBg : juce::Colour (0xff0a0b0d)); g.fillRoundedRectangle (r, 3);
        g.setColour (juce::Colour (0xff3a3a3e)); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
        const auto in = r.reduced (3);
        const int n = style == S::fine ? 36 : style == S::smooth ? 24 : style == S::thin ? juce::jlimit (48, 160, (int) (in.getWidth() / 8.0f)) : 48;
        const float segW = in.getWidth() / (float) n, rowH = in.getHeight() / (float) nch, gap = style == S::thin ? 2.4f : 1.6f;
        std::vector<juce::Colour> cols ((size_t) n);
        for (int s = 0; s < n; ++s)
        {
            const float top = dbAt (((float) s + 1.0f) / (float) n, iec);   // (the same colours as Classic: yellow from -15 dB, red from -4.8 dB)
            cols[(size_t) s] = top > -4.8f ? Theme::rec : top > -15.0f ? juce::Colour (0xfff5c518) : Theme::ok;
        }
        for (int c = 0; c < nch; ++c)
        {
            const float now = levels[(size_t) c] > 0.0f ? scalePos (levels[(size_t) c] * 60.0f - 60.0f, iec) : 0.0f;
            const float rms = scalePos (10.0f * std::log10 (juce::jmax (meanSquares[(size_t) c], 1.0e-10f)), iec);
            const float hold = holds[(size_t) c];
            const int holdAt = Theme::meterHold > 0.0f && hold > 0.0f ? juce::jlimit (0, n - 1, (int) std::ceil (scalePos (hold * 60.0f - 60.0f, iec) * (float) n) - 1) : -1;
            for (int s = 0; s < n; ++s)
            {
                const float mid = ((float) s + 0.5f) / (float) n;
                float f = style == S::smooth  ? juce::jlimit (0.0f, 1.0f, now * (float) n - (float) s)
                        : style == S::peakRms ? (rms >= mid ? 1.0f : now >= mid ? 0.55f : 0.0f)
                                              : (now >= mid ? 1.0f : 0.0f);
                if (s == holdAt) f = 1.0f;
                const auto col = cols[(size_t) s], off = col.darker (0.9f).withSaturation (0.35f);
                juce::Rectangle<float> seg (in.getX() + (float) s * segW + gap * 0.5f, in.getY() + (float) c * rowH + 0.8f, segW - gap, rowH - 1.6f);
                if (f > 0.99f && Theme::glow() > 0) { g.setColour (col.withAlpha (0.28f * Theme::glow())); g.fillRoundedRectangle (seg.expanded (1.2f), 2.0f); }
                g.setColour (f <= 0.01f ? off : off.interpolatedWith (col, f));
                g.fillRoundedRectangle (seg, 1.0f);
            }
        }
    }
    // Right of the Desk and Peak + RMS meters: the limit lamp and the highest held peak in dB
    void paintReadout (juce::Graphics& g, juce::Rectangle<float> r)
    {
        r.removeFromLeft (9.0f);
        float top = 0;
        for (auto h : holds) top = juce::jmax (top, h);
        const bool lit = limitFor > 0;
        const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getX() + 4.0f, r.getCentreY() });
        if (lit && Theme::glow() > 0) { g.setColour (Theme::rec.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (2.5f)); }
        g.setColour (lit ? Theme::rec : Theme::rec.darker (0.9f).withSaturation (0.35f)); g.fillEllipse (lamp);
        g.setColour (Theme::text); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (top > 0.0f ? juce::String (top * 60.0f - 60.0f, 1) : juce::String ("-inf"), r.withTrimmedLeft (13.0f), juce::Justification::centredLeft, false);
    }
    // Bloom in the Window: fine bars like the layers' waveforms, with the last peak held and a dB scale underneath.
    void paintBars (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        if (title.isNotEmpty())
        {
            float top = 0;
            for (auto h : holds) top = juce::jmax (top, h);
            auto t = r.removeFromLeft (66.0f).withSizeKeepingCentre (66.0f, 34.0f);
            g.setColour (Theme::text); g.setFont (Skin::ui (13.0f, true));
            g.drawText (title, t.removeFromTop (17.0f), juce::Justification::centredLeft);
            g.setFont (Skin::ui (12.0f, limitFor > 0));
            if (limitFor > 0)
            {
                const auto tag = t.withWidth (40.0f);
                g.setColour (Theme::rec); g.fillRoundedRectangle (tag, 4);
                g.setColour (Theme::textOn (Theme::rec)); g.drawText ("Limit", tag, juce::Justification::centred);
            }
            else
            {
                g.setColour (Theme::muted);
                g.drawText (top > 0 ? juce::String (top * 60.0f - 60.0f, 1) + " dB" : juce::String ("-60 dB"), t, juce::Justification::centredLeft);
            }
        }
        const bool scale = r.getHeight() >= 36.0f;
        const auto marks = scale ? r.removeFromBottom (14.0f) : juce::Rectangle<float>();
        Skin::control (g, r.reduced (0.5f), Theme::fieldBg, Theme::line, Theme::line, 6.0f);
        const auto in = r.reduced (7.0f, 5.0f);
        if (in.getWidth() < 20.0f || in.getHeight() < 2.0f) return;
        const int n = (int) (in.getWidth() / 5.6f);
        const float pitch = in.getWidth() / (float) n, gap = 3.0f, rowH = (in.getHeight() - gap * (float) (nch - 1)) / (float) nch;
        juce::Path lit[3], unlit;
        for (int c = 0; c < nch; ++c)
        {
            const float now = levels[(size_t) c], hold = holds[(size_t) c];
            const int holdAt = hold > 0 ? juce::jlimit (0, n - 1, (int) std::ceil (hold * (float) n) - 1) : -1;
            for (int s = 0; s < n; ++s)
            {
                const float frac = ((float) s + 1.0f) / (float) n;
                auto& p = now >= frac - 0.5f / (float) n || s == holdAt ? lit[frac > 0.92f ? 2 : frac > 0.75f ? 1 : 0] : unlit;
                p.addRoundedRectangle (in.getX() + (float) s * pitch, in.getY() + (float) c * (rowH + gap), 3.0f, rowH, 1.5f);
            }
        }
        g.setColour (Theme::mix (Theme::line2, Theme::fieldBg, 0.34f)); g.fillPath (unlit);
        const juce::Colour cols[] = { juce::Colour (0xff1c7a2b), juce::Colour (0xffb86a00), Theme::rec };
        for (int i = 0; i < 3; ++i) { g.setColour (cols[i]); g.fillPath (lit[i]); }
        if (! scale) return;
        g.setColour (Theme::muted); g.setFont (Skin::ui (11.0f));
        for (int db : { -60, -40, -20, -10, 0 })
        {
            if (db == -10 && in.getWidth() < 250.0f) continue;   // (too close to 0 on the input's short meter)
            const float x = in.getX() + in.getWidth() * (float) (db + 60) / 60.0f;
            const auto at = juce::Rectangle<float> (juce::jlimit (in.getX(), in.getRight() - 30.0f, x - 15.0f), marks.getY(), 30.0f, marks.getHeight());
            g.drawText (juce::String (db), at, db == -60 ? juce::Justification::centredLeft : db == 0 ? juce::Justification::centredRight : juce::Justification::centred);
        }
    }
    int nch, segments, limitFor = 0;
    std::vector<float> levels, holds, meanSquares;
    std::vector<int> holdFor;
};

// LOAD: how hard the audio is working (the share of each buffer's time the audio callback takes)
struct LoadMeter : LedMeter, juce::SettableTooltipClient
{
    LoadMeter() : LedMeter (1, 10) {}
    void paint (juce::Graphics& g) override
    {
        if (! Theme::soft()) { LedMeter::paint (g); return; }
        // Bloom in the Window: a percentage and a thin progress bar, so it doesn't look like a sound level
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 30.0f);
        auto top = r.removeFromTop (19.0f);
        g.setColour (Theme::text); g.setFont (Skin::ui (13.0f, true));
        g.drawText ("Load", top, juce::Justification::centredLeft);
        g.setColour (Theme::muted); g.setFont (Skin::ui (12.0f));
        g.drawText (juce::String (juce::roundToInt (level() * 100.0f)) + "%", top, juce::Justification::centredRight);
        const auto bar = r.withTrimmedTop (3.0f).withHeight (4.0f);
        g.setColour (Theme::line2); g.fillRoundedRectangle (bar, 2);
        g.setColour (level() > 0.85f ? Theme::rec : Theme::accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * level()), 2);
    }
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
        if (Theme::soft()) { paintFlat (g, r); return; }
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
    // Bloom in the Window: a plain light dial
    void paintFlat (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const float d = juce::jmin (r.getWidth(), r.getHeight()), k = d / 104.0f;
        const auto face = r.withSizeKeepingCentre (d - 2.0f, d - 2.0f);
        const auto pivot = face.getCentre().translated (0, 14.0f * k);
        g.setColour (Theme::vuFace); g.fillEllipse (face);
        g.setColour (Theme::line2); g.drawEllipse (face, 1.0f);
        g.setColour (Theme::line); g.drawEllipse (face.reduced (5.0f * k), 1.0f);
        auto at = [&] (float db, float len)
        {
            const float a = juce::jmap (juce::jlimit (-20.0f, 3.0f, db), -20.0f, 3.0f, -0.87f, 0.87f);
            return pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (len * k);
        };
        for (float db : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
        {
            const bool major = db == -20.0f || db == -10.0f || db == -5.0f || db == 0.0f || db == 3.0f;
            g.setColour (db > 0 ? Theme::rec : Theme::muted);
            g.drawLine ({ at (db, 34.0f), at (db, major ? 41.0f : 38.0f) }, 1.4f);
        }
        g.setColour (Theme::accent); g.drawLine ({ pivot, at (vu, 37.0f) }, 2.0f);
        g.setColour (Theme::text); g.fillEllipse (juce::Rectangle<float> (8.0f * k, 8.0f * k).withCentre (pivot));
        // the limiter is holding the sound down
        if (clip > 0) { g.setColour (Theme::rec); g.fillEllipse (juce::Rectangle<float> (7.0f * k, 7.0f * k).withCentre (pivot.translated (27.0f * k, 4.0f * k))); }
        g.setColour (Theme::muted); g.setFont (Skin::ui (11.0f * k, true));
        g.drawText ("VU " + channel, juce::Rectangle<float> (50.0f * k, 14.0f * k).withCentre (pivot.translated (0, 17.0f * k)), juce::Justification::centred);
    }
    juce::String channel; float vu = -20.0f; int clip = 0;
};

// ---------------------------------------------------------------- yellow LCD number box with arrows
class LcdNumber : public juce::Component, public juce::SettableTooltipClient
{
public:
    // typedStep: what a typed value is rounded to; fineStep: a drag, scroll or arrow click with Shift
    // held (0 = the same as step). The tempo uses 0.01 and 0.1.
    LcdNumber (double mn, double mx, double st, std::function<juce::String (double)> fmt = {}, double typedStep = 0, double fineStep = 0)
        : mnV (mn), mxV (mx), step (st), typed (typedStep > 0 ? typedStep : st), fine (fineStep > 0 ? fineStep : st), formatter (std::move (fmt))
    {
        setRepaintsOnMouseActivity (true);
        editor.setVisible (false);
        editor.getProperties().set ("lcd", true);
        editor.setFont (Skin::mono (13.0f));
        editor.setColour (juce::TextEditor::textColourId, Theme::lcdText);
        editor.setJustification (juce::Justification::centredLeft);
        editor.onReturnKey = editor.onFocusLost = [this] { if (editor.isVisible()) { editor.setVisible (false); set (editor.getText().getDoubleValue(), true, typed); } };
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
        g.setFont (Theme::soft() ? Skin::ui (13.0f) : Skin::mono (13.0f));
        g.drawText (formatter ? formatter (value) : juce::String ((int) value), r.reduced (6, 0).withTrimmedRight (12), juce::Justification::centredLeft);
        juce::Path up, dn; const float ax = r.getRight() - 8, cy = r.getCentreY();
        if (Theme::soft())
        {
            up.startNewSubPath (ax - 3.5f, cy - 2.5f); up.lineTo (ax, cy - 6); up.lineTo (ax + 3.5f, cy - 2.5f);
            dn.startNewSubPath (ax - 3.5f, cy + 2.5f); dn.lineTo (ax, cy + 6); dn.lineTo (ax + 3.5f, cy + 2.5f);
            g.setColour (Theme::muted);
            for (auto* p : { &up, &dn }) g.strokePath (*p, juce::PathStrokeType (1.2f));
            return;
        }
        up.addTriangle (ax - 3.5f, cy - 1.5f, ax + 3.5f, cy - 1.5f, ax, cy - 6);
        dn.addTriangle (ax - 3.5f, cy + 1.5f, ax + 3.5f, cy + 1.5f, ax, cy + 6);
        g.fillPath (up); g.fillPath (dn);
    }
    void resized() override { editor.setBounds (getLocalBounds()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStart = value; dragged = false;
        const double s = e.mods.isShiftDown() ? fine : step;
        if (e.x > getWidth() - 16) { set (value + (e.y < getHeight() / 2 ? s : -s), true, s); arrowClick = true; }
        else arrowClick = false;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (arrowClick) return;
        const int steps = -e.getDistanceFromDragStartY() / 6;
        if (steps != 0) dragged = true;
        const double s = e.mods.isShiftDown() ? fine : step;
        set (dragStart + steps * s, true, s);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.x > getWidth() - 16) return;
        editor.setFont (Theme::soft() ? Skin::ui (13.0f) : Skin::mono (13.0f));
        editor.setText (formatter && typed < step ? formatter (value) : juce::String (value, step < 1 ? 1 : 0), false);
        editor.setVisible (true); editor.grabKeyboardFocus(); editor.selectAll();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const double s = e.mods.isShiftDown() ? fine : step;
        set (value + (w.deltaY > 0 ? s : -s), true, s);
    }
private:
    void set (double v, bool notify, double grid = 0)
    {
        // Moving by whole steps keeps any finer part (117.25 + 1 = 118.25); a typed value is
        // rounded to the typed grid.
        const double g = grid > 0 ? grid : step;
        v = juce::jlimit (mnV, mxV, std::round (v / typed) * typed);
        if (g >= step && typed >= step) v = juce::jlimit (mnV, mxV, std::round (v / g) * g);
        if (v == value) return;
        value = v; repaint();
        if (notify && onChange) onChange (v);
    }
    double value = 0, mnV, mxV, step, typed, fine, dragStart = 0;
    bool dragged = false, arrowClick = false;
    std::function<juce::String (double)> formatter;
    juce::TextEditor editor;
};

// ---------------------------------------------------------------- toast
// beta 4: "this takes a moment" on top of a window, for work that holds up the message thread
// (switching the audio device type, opening a big song). Show it, let it draw, then start the work.
// A note that stays while RiffForge is busy and its window can't answer (opening a big song, loading plugins): the
// message card at the foot of the window, with a bar when it's known how far it is. It covers what it's shown
// over, so clicks don't get through meanwhile.
struct BusyNote : juce::Component, private juce::Timer
{
    juce::String text, detail = "This can take a few seconds. RiffForge isn't frozen.", howFar;
    float progress = -1.0f;   // 0 .. 1, or -1: not known (no bar)
    BusyNote() { setInterceptsMouseClicks (true, true); setAlwaysOnTop (true); }
    // done (0 .. 1) and count ("3 of 23"): how far it is, when that's known
    void show (juce::Component& over, const juce::String& what, const juce::String& more = {}, float done = -1.0f, const juce::String& count = {})
    {
        text = what;
        if (more.isNotEmpty()) detail = more;
        progress = done; howFar = count;
        if (getParentComponent() != &over) over.addChildComponent (*this);
        setBounds (over.getLocalBounds());
        setVisible (true);
        toFront (false);
        repaint();
    }
    // The badge is RiffForge's pick with a spark running along its wave. It moves whenever the window gets to draw:
    // smoothly while RiffForge is only waiting, and a step at a time while it's too busy to (between two plugins).
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    void timerCallback() override { repaint (card().getSmallestIntegerContainer()); }
    juce::Rectangle<float> card() const
    {
        const float w = juce::jmin (470.0f, (float) getWidth() - 20.0f), h = progress >= 0 ? 88.0f : 74.0f;
        return { ((float) getWidth() - w) * 0.5f, juce::jmax (8.0f, (float) getHeight() - 110.0f - h * 0.5f), w, h };
    }
    void paint (juce::Graphics& g) override
    {
        auto box = card();
        Skin::messageCard (g, box, Skin::Message::working);
        box = box.reduced (12.0f, 10.0f);
        Skin::messagePick (g, box.removeFromLeft (36.0f), (float) std::fmod (juce::Time::getMillisecondCounterHiRes() / 1300.0, 1.0));
        box.removeFromLeft (12.0f);
        auto top = box.removeFromTop (20.0f);
        g.setColour (Theme::text); g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        if (howFar.isNotEmpty()) g.drawText (howFar, top.removeFromRight (96.0f), juce::Justification::centredRight);
        g.drawFittedText (text, top.toNearestInt(), juce::Justification::centredLeft, 1);
        if (progress >= 0)
        {
            const auto bar = box.removeFromTop (14.0f).withSizeKeepingCentre (box.getWidth(), 6.0f);
            g.setColour (Theme::modern() ? Theme::fieldBg : juce::Colour (0xff14161f)); g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (Skin::messageColour (Skin::Message::working));
            g.fillRoundedRectangle (bar.withWidth (juce::jmax (6.0f, bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress))), 3.0f);
        }
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (detail, box.toNearestInt(), juce::Justification::centredLeft, 2);
    }
};

class Toast : public juce::Component, private juce::Timer
{
public:
    Toast()
    {
        addAndMakeVisible (label);
        addChildComponent (action);
        addChildComponent (action2);
        label.setColour (juce::Label::textColourId, Theme::text);
        label.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        action.onClick = [this] { auto f = fn; setVisible (false); if (f) f(); };
        action2.onClick = [this] { auto f = fn2; setVisible (false); if (f) f(); };
        action.getProperties().set ("bold", true);
        setVisible (false);
        setAlwaysOnTop (true);
    }
    void show (const juce::String& msg, const juce::String& actionLabel = {}, std::function<void()> f = {})
    {
        show (msg, actionLabel, std::move (f), {}, {});
    }
    // What a message is, from its words: RiffForge's errors say that something couldn't be done or failed
    // ("Couldn't save: ...", "Export failed: ...", "...so RiffForge can't hear your guitar").
    static Skin::Message kindOf (const juce::String& msg)
    {
        for (auto* word : { "couldn't", "failed", "can't" }) if (msg.containsIgnoreCase (word)) return Skin::Message::error;
        return Skin::Message::done;
    }
    Skin::Message kind() const { return shownKind; }
    bool staysUntilAnswered() const { return isVisible() && ! isTimerRunning(); }
    // two buttons: the first is the main one (bold); a toast with buttons stays longer. An error has a red badge
    // and stays until it's answered: with OK, if it has no key of its own.
    void show (const juce::String& msg, const juce::String& actionLabelIn, std::function<void()> f,
               const juce::String& action2Label, std::function<void()> f2, int showForMs = 0)
    {
        shownKind = kindOf (msg);
        const bool error = shownKind == Skin::Message::error;
        const auto actionLabel = error && actionLabelIn.isEmpty() ? juce::String ("OK") : actionLabelIn;
        label.setText (msg, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, Theme::text);
        fn = std::move (f); fn2 = std::move (f2);
        action.setButtonText (actionLabel.toUpperCase());
        action.setVisible (actionLabel.isNotEmpty());
        action2.setButtonText (action2Label.toUpperCase());
        action2.setVisible (action2Label.isNotEmpty());
        const int buttons = (actionLabel.isNotEmpty() ? 84 : 0) + (action2Label.isNotEmpty() ? 84 : 0);
        const int tw = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (14.0f, juce::Font::bold), msg) + 34 + badge + 10;
        int maxW = 1400;
        if (auto* p = getParentComponent()) maxW = p->getWidth() - 40;
        setSize (juce::jmin (maxW, tw + buttons), 52);
        if (auto* p = getParentComponent()) setCentrePosition (p->getWidth() / 2, p->getHeight() - 110);
        setVisible (true); toFront (false);
        if (error) stopTimer(); else startTimer (showForMs > 0 ? showForMs : buttons > 0 ? 6000 : 3200);
        resized(); repaint();
        ++shown;
    }
    int message() const { return isVisible() ? shown : 0; }   // which message is up (0: none)
    void hide() { stopTimer(); setVisible (false); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (3.0f);   // (room for the card's shadow)
        Skin::messageCard (g, r, shownKind);
        Skin::messageBadge (g, r.reduced (9.0f).removeFromLeft ((float) badge), shownKind);
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedBottom (4).reduced (12, 9);
        r.removeFromLeft (badge + 8);
        if (action2.isVisible()) { action2.setBounds (r.removeFromRight (74).reduced (0, 1)); r.removeFromRight (10); }
        if (action.isVisible()) action.setBounds (r.removeFromRight (74).reduced (0, 1));
        label.setBounds (r);
    }
private:
    void timerCallback() override { stopTimer(); setVisible (false); }
    juce::Label label; juce::TextButton action, action2; std::function<void()> fn, fn2;
    int shown = 0;
    Skin::Message shownKind = Skin::Message::done;
    static constexpr int badge = 30;
};

// ---------------------------------------------------------------- tuner pitch detection (YIN-style)
namespace Tuner
{
    // lowestHz: the lowest pitch looked for (60 for guitar; 2.4.5: lower for a bass or a 7-string tuning, which needs
    // a longer buffer, about four of its periods)
    inline float detect (const float* buf, int n, double sr, double lowestHz = 60.0)
    {
        double rms = 0;
        for (int i = 0; i < n; ++i) rms += buf[i] * buf[i];
        if (std::sqrt (rms / n) < 0.008) return 0;
        const int minLag = (int) (sr / 1400), maxLag = (int) (sr / juce::jmax (20.0, lowestHz)), W = n - maxLag;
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
    inline juce::String noteName (int midi)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((midi % 12) + 12) % 12];
    }
    // a4: the pitch A4 is tuned to (2.4.5: 430 to 450 Hz; 440 is standard)
    inline double midiOf (double f, double a4 = 440.0) { return 69 + 12 * std::log2 (f / a4); }
    inline Note noteFor (float f, double a4 = 440.0)
    {
        const double midi = midiOf (f, a4);
        const int nearest = (int) std::lround (midi);
        return { noteName (nearest), nearest / 12 - 1, (int) std::lround ((midi - nearest) * 100) };
    }

    // 2.4.5: tunings. Each string's note (MIDI numbers, lowest string first); Chromatic has none: any note.
    struct Tuning { const char* name; std::vector<int> strings; };
    inline const std::vector<Tuning>& tunings()
    {
        static const std::vector<Tuning> t {
            { "Chromatic", {} },
            { "Standard (E A D G B E)",             { 40, 45, 50, 55, 59, 64 } },
            { "Drop D (D A D G B E)",               { 38, 45, 50, 55, 59, 64 } },
            { "Half step down (Eb Ab Db Gb Bb Eb)", { 39, 44, 49, 54, 58, 63 } },
            { "Whole step down (D G C F A D)",      { 38, 43, 48, 53, 57, 62 } },
            { "Drop C# (C# G# C# F# A# D#)",        { 37, 44, 49, 54, 58, 63 } },
            { "Drop C (C G C F A D)",               { 36, 43, 48, 53, 57, 62 } },
            { "Drop B (B F# B E G# C#)",            { 35, 42, 47, 52, 56, 61 } },
            { "DADGAD",                             { 38, 45, 50, 55, 57, 62 } },
            { "Open D (D A D F# A D)",              { 38, 45, 50, 54, 57, 62 } },
            { "Open G (D G D G B D)",               { 38, 43, 50, 55, 59, 62 } },
            { "Open E (E B E G# B E)",              { 40, 47, 52, 56, 59, 64 } },
            { "7-string (B E A D G B E)",           { 35, 40, 45, 50, 55, 59, 64 } },
            { "Bass (E A D G)",                     { 28, 33, 38, 43 } },
            { "5-string bass (B E A D G)",          { 23, 28, 33, 38, 43 } },
        };
        return t;
    }
    // Which string of the tuning a pitch is for (the nearest, by pitch), and how far off it is in cents. -1: Chromatic.
    struct StringMatch { int string = -1; int target = 0; double cents = 0; };
    inline StringMatch matchString (const Tuning& t, double f, double a4 = 440.0)
    {
        StringMatch m;
        if (t.strings.empty() || f <= 0) return m;
        const double midi = midiOf (f, a4);
        for (int i = 0; i < (int) t.strings.size(); ++i)
            if (m.string < 0 || std::abs (midi - t.strings[(size_t) i]) < std::abs (midi - m.target)) { m.string = i; m.target = t.strings[(size_t) i]; }
        m.cents = (midi - m.target) * 100.0;
        return m;
    }
    inline double lowestHz (const Tuning& t, double a4 = 440.0)
    {
        if (t.strings.empty()) return 60.0;
        const double f = a4 * std::pow (2.0, (t.strings.front() - 69) / 12.0);
        return juce::jmin (60.0, f * 0.85);
    }
}
