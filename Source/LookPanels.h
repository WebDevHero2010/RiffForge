// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Widgets.h"
#include "FxFrame.h"

// 2.4.4: the windows behind the header's LOOK and GLOW buttons. Both are call-outs: every change shows
// at once behind them, and is remembered when they close.
namespace LookPanels
{
    // A row of buttons where one is chosen (radio)
    struct Choice : juce::Component, juce::SettableTooltipClient
    {
        std::function<void (int)> onPick;
        Choice (const juce::StringArray& names, int selected, int group)
        {
            for (int i = 0; i < names.size(); ++i)
            {
                auto* b = buttons.add (new juce::TextButton (names[i]));
                b->setRadioGroupId (group);
                b->setClickingTogglesState (true);
                b->setToggleState (i == selected, juce::dontSendNotification);
                b->onClick = [this, i] { if (onPick) onPick (i); };
                addAndMakeVisible (b);
            }
        }
        void select (int i) { if (i >= 0 && i < buttons.size()) buttons[i]->setToggleState (true, juce::dontSendNotification); }
        void resized() override
        {
            auto r = getLocalBounds();
            const int gap = 6, w = (r.getWidth() - gap * (buttons.size() - 1)) / juce::jmax (1, buttons.size());
            for (auto* b : buttons) { b->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }
        }
        juce::OwnedArray<juce::TextButton> buttons;
    };

    inline void heading (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (text, r, juce::Justification::centredLeft, true);
    }

    // ------------------------------------------------------------------------------------------- GLOW
    // Stage scenes: the glow's colours, what glows, and how much.
    class GlowPanel : public juce::Component
    {
    public:
        std::function<void()> onChange;   // after Theme's glow settings changed (save and repaint)

        GlowPanel()
            : scenes ({ "Theme", "Tube Amp", "Neon Club", "Arena", "Midnight" }, (int) Theme::glowScene, 93)
        {
            scenes.onPick = [this] (int i) { Theme::glowScene = (Theme::GlowScene) i; changed(); };
            addAndMakeVisible (scenes);
            const char* zoneNames[] = { "Riff bank", "VU meters", "Input", "Monitor", "Levels" };
            for (int i = 0; i < 5; ++i)
            {
                auto* t = zones.add (new juce::ToggleButton (zoneNames[i]));
                t->setToggleState ((Theme::glowZones & (1 << i)) != 0, juce::dontSendNotification);
                t->onClick = [this, i, t]
                {
                    Theme::glowZones = t->getToggleState() ? (Theme::glowZones | (1 << i)) : (Theme::glowZones & ~(1 << i));
                    changed();
                };
                addAndMakeVisible (t);
            }
            intensity.setSliderStyle (juce::Slider::LinearHorizontal);
            intensity.setRange (1, 10, 1);
            intensity.setValue (Theme::glowLevel, juce::dontSendNotification);
            intensity.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 22);
            intensity.setTooltip ("Glow intensity, 1 (faint) to 10 (brightest)");
            intensity.onValueChange = [this] { Theme::glowLevel = (int) intensity.getValue(); changed(); };
            addAndMakeVisible (intensity);
            setSize (560, 250);
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (Theme::panel);
            auto r = getLocalBounds().reduced (16, 10);
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText ("GLOW: STAGE SCENES", r.removeFromTop (22), juce::Justification::centredLeft, true);
            heading (g, sceneHead, "SCENE");
            heading (g, zoneHead, "WHAT GLOWS");
            heading (g, levelHead, "INTENSITY");
            // each scene's colour, under its button
            for (int i = 1; i < scenes.buttons.size(); ++i)
                if (auto c = Theme::sceneColours ((Theme::GlowScene) i))
                {
                    auto b = scenes.buttons[i]->getBounds().translated (scenes.getX(), scenes.getY());
                    g.setColour (c->first);
                    g.fillRoundedRectangle (b.getCentreX() - 14.0f, (float) b.getBottom() + 3.0f, 28.0f, 4.0f, 2.0f);
                }
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 10);
            r.removeFromTop (30);
            sceneHead = r.removeFromTop (16);
            scenes.setBounds (r.removeFromTop (34));
            r.removeFromTop (14);
            zoneHead = r.removeFromTop (16);
            auto zr = r.removeFromTop (28);
            const int zw = zr.getWidth() / zones.size();
            for (auto* z : zones) z->setBounds (zr.removeFromLeft (zw));
            r.removeFromTop (12);
            levelHead = r.removeFromTop (16);
            intensity.setBounds (r.removeFromTop (28));
        }
    private:
        void changed() { if (onChange) onChange(); repaint(); }
        Choice scenes;
        juce::OwnedArray<juce::ToggleButton> zones;
        juce::Slider intensity;
        juce::Rectangle<int> sceneHead, zoneHead, levelHead;
    };

    // FX FRAME's preview: a small lanes box with the frame running round it, as it will look
    struct FramePreview : juce::Component
    {
        double seconds = 0;
        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced (14.0f, 12.0f);
            g.setColour (Theme::bg); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
            g.setColour (Theme::panel); g.fillRoundedRectangle (b, 5.0f);
            for (int i = 0; i < 3; ++i)   // three little lanes
            {
                auto l = b.reduced (9.0f, 8.0f).withHeight (9.0f).translated (0.0f, (float) i * 15.0f);
                g.setColour (Theme::line2); g.fillRoundedRectangle (l.withWidth (44.0f), 2.0f);
                g.setColour (Theme::accent.withAlpha (0.55f)); g.fillRoundedRectangle (l.withTrimmedLeft (52.0f), 2.0f);
            }
            FxFrame::Frame f;
            f.style = Theme::frameStyle;
            f.riff = Theme::frameRiff; f.master = Theme::frameMaster;
            f.strength = (float) Theme::frameStrength / 10.0f;
            f.seconds = seconds;
            f.bright = FxFrame::pulse (Theme::framePulse, true, std::fmod (seconds * 2.0, 1.0), seconds);   // (as if playing at 120 BPM)
            if (! f.any())
            {
                g.setColour (Theme::muted); g.setFont (juce::FontOptions (11.5f));
                g.drawText (f.style == Theme::FrameStyle::off ? "No frame" : "Nothing chosen to show", b.withTrimmedTop (b.getHeight() - 18.0f),
                            juce::Justification::centred);
                return;
            }
            FxFrame::paint (g, b, 5.0f, f);
        }
    };

    // ------------------------------------------------------------------------------------------- LOOK
    // Theme, panels, corners, the riff bank, the LEVELS meter and (2.4.5) FX FRAME, in two columns of cards.
    class LookPanel : public juce::Component, private juce::Timer
    {
    public:
        std::function<void (Theme::Style)> onTheme;
        std::function<void (Theme::PanelStyle)> onPanels;
        std::function<void()> onChange;   // corners, the riff bank or FX FRAME changed (save, lay out, repaint)
        std::function<void()> onMeter;    // the LEVELS meter's style or speeds changed (save, repaint the meter)

        LookPanel()
            : panels ({ "Solid", "Glass", "Frosted" }, (int) Theme::panelStyle, 94),
              slots ({ "6", "8", "12", "18" }, slotIndex(), 95),
              corners ({ "Squared", "Soft", "Rounded", "Pill" }, (int) Theme::corners, 96),
              fill ({ "Stripe", "Outline", "Full fill" }, (int) Theme::riffFill, 97),
              label ({ "Name", "Name + bars", "Name + time" }, (int) Theme::riffLabel, 98),
              scrolling ({ "Dial (smooth scroll)", "Arrows (page by page)" }, Theme::riffArrows ? 1 : 0, 99),
              meter ({ "Classic", "Fine", "Desk", "Thin", "Peak + RMS", "Smooth" }, (int) Theme::meterStyle, 100),
              frameStyle ({ "Off", "Halo", "Rails", "Electric", "Patrol" }, (int) Theme::frameStyle, 101)
        {
            const char* frameTips[] = { "No frame",
                                        "A soft glow round the layers. With both on, the colours fade into each other",
                                        "Lines along the top and bottom of the layers",
                                        "One live wire round the layers, with surges of current running round it",
                                        "A light that circles the edge of the layers" };
            for (int i = 0; i < frameStyle.buttons.size(); ++i) frameStyle.buttons[i]->setTooltip (frameTips[i]);
            frameStyle.onPick = [this] (int i) { Theme::frameStyle = (Theme::FrameStyle) i; frameChanged(); };
            addAndMakeVisible (frameStyle);
            addAndMakeVisible (framePreview);
            framePreview.setInterceptsMouseClicks (false, false);
            showRiff.setToggleState (Theme::frameRiff, juce::dontSendNotification);
            showMaster.setToggleState (Theme::frameMaster, juce::dontSendNotification);
            framePulse.setToggleState (Theme::framePulse, juce::dontSendNotification);
            showRiff.setTooltip ("Light the frame in RIFF FX's colour while the shown riff's RIFF FX are on");
            showMaster.setTooltip ("Light the frame in MASTER FX's colour while MASTER FX are on");
            framePulse.setTooltip ("Pulse on every beat while playing (stopped, it breathes slowly)");
            showRiff.onClick = [this] { Theme::frameRiff = showRiff.getToggleState(); frameChanged(); };
            showMaster.onClick = [this] { Theme::frameMaster = showMaster.getToggleState(); frameChanged(); };
            framePulse.onClick = [this] { Theme::framePulse = framePulse.getToggleState(); frameChanged(); };
            for (auto* tb : { &showRiff, &showMaster, &framePulse }) addAndMakeVisible (tb);
            frameStrength.setSliderStyle (juce::Slider::LinearHorizontal);
            frameStrength.setRange (1, 10, 1);
            frameStrength.setValue (Theme::frameStrength, juce::dontSendNotification);
            frameStrength.setTooltip ("How bright the frame is, 1 (faint) to 10 (brightest)");
            frameStrength.onValueChange = [this] { Theme::frameStrength = (int) frameStrength.getValue(); frameChanged(); };
            addAndMakeVisible (frameStrength);
            const char* meterTips[] = { "As it always was: 18 LEDs of 3.3 dB that fall fast, no peak mark",
                                        "36 LEDs of 1.7 dB",
                                        "48 LEDs on a mixing desk's scale: the top 20 dB get half the meter, in 0.8 dB steps. With the peak in dB and a limit lamp",
                                        "Thin LEDs of about half a dB each",
                                        "Bright up to the loudness (RMS over 300 ms), dimmed from there up to the peaks. Mixing desk scale, the peak in dB",
                                        "24 LEDs, and the top one lights only as far as the level reaches, so it moves without steps" };
            for (int i = 0; i < meter.buttons.size(); ++i) meter.buttons[i]->setTooltip (meterTips[i]);
            meter.onPick = [this] (int i) { Theme::meterStyle = (Theme::MeterStyle) i; meterChanged(); };
            addAndMakeVisible (meter);
            setUpSlider (fall, 6, 70, 1, Theme::meterFall, " dB/s", "How fast the level falls when the sound gets quieter",
                         [] (float v) { Theme::meterFall = v; });
            setUpSlider (hold, 0, 4, 0.1, Theme::meterHold, " s", "How long the last peak stays lit (0: no peak mark)",
                         [] (float v) { Theme::meterHold = v; });
            setUpSlider (peakFall, 3, 60, 1, Theme::meterPeakFall, " dB/s", "How fast the peak mark falls after that",
                         [] (float v) { Theme::meterPeakFall = v; });
            preview.followsLook = true;
            preview.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (preview);
            startTimerHz (30);
            for (auto s : Theme::allStyles()) theme.addItem (Theme::nameOf (s), (int) s);
            theme.setSelectedId ((int) Theme::style, juce::dontSendNotification);
            theme.onChange = [this] { if (onTheme) onTheme ((Theme::Style) theme.getSelectedId()); refreshEnabled(); };
            addAndMakeVisible (theme);
            panels.onPick = [this] (int i) { if (onPanels) onPanels ((Theme::PanelStyle) i); };
            slots.onPick = [this] (int i) { const int n[] = { 6, 8, 12, 18 }; Theme::riffSlots = n[i]; changed(); };
            corners.onPick = [this] (int i) { Theme::corners = (Theme::Corners) i; changed(); };
            fill.onPick = [this] (int i) { Theme::riffFill = (Theme::RiffFill) i; changed(); };
            label.onPick = [this] (int i) { Theme::riffLabel = (Theme::RiffLabel) i; changed(); };
            scrolling.onPick = [this] (int i) { Theme::riffArrows = i == 1; changed(); };
            for (auto* c : std::initializer_list<juce::Component*> { &panels, &slots, &corners, &fill, &label, &scrolling }) addAndMakeVisible (c);
            refreshEnabled();
            setSize (960, 520);
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (Theme::panel);
            auto r = getLocalBounds().reduced (16, 10);
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText ("LOOK", r.removeFromTop (22), juce::Justification::centredLeft, true);
            for (auto& [box, title] : cards)
            {
                g.setColour (Theme::panel2); g.fillRoundedRectangle (box.toFloat(), 8.0f);
                g.setColour (Theme::line2); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 8.0f, 1.0f);
                g.setColour (Theme::accent); g.fillRoundedRectangle ((float) box.getX() + 14.0f, (float) box.getY() + 12.0f, 3.0f, 14.0f, 1.5f);
                g.setColour (Theme::text); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                g.drawText (title, box.getX() + 24, box.getY() + 8, box.getWidth() - 40, 22, juce::Justification::centredLeft, true);
            }
            for (auto& [box, text] : heads) heading (g, box, text);
        }
        void resized() override
        {
            heads.clear(); cards.clear();
            auto all = getLocalBounds().reduced (16, 10);
            all.removeFromTop (30);
            auto left = all.removeFromLeft ((all.getWidth() - 14) / 2);
            all.removeFromLeft (14);
            auto right = all;
            juce::Rectangle<int> r;
            auto card = [&] (juce::Rectangle<int>& col, const char* title, int h)
            {
                auto box = col.removeFromTop (h); col.removeFromTop (12);
                cards.push_back ({ box, title });
                r = box.reduced (14, 0).withTrimmedTop (36).withTrimmedBottom (10);
            };
            auto row = [&] (const char* text, juce::Component& c, int h = 30)
            {
                heads.push_back ({ r.removeFromTop (15), text });
                c.setBounds (r.removeFromTop (h));
                r.removeFromTop (8);
            };
            card (left, "THEME", 192);
            row ("THEME", theme, 28);
            row ("PANELS", panels);
            row ("CORNERS (BUTTONS, RIFFS AND PANELS)", corners);
            card (left, "RIFF BANK", left.getHeight());
            row ("RIFF SLOTS SHOWN", slots);
            row ("RIFF COLOUR", fill);
            row ("RIFF LABEL", label);
            row ("RIFF SCROLLING", scrolling);

            card (right, "LEVELS METER", 196);
            row ("STYLE (THE PREVIEW PLAYS A TEST RIFF)", meter);
            preview.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            auto speeds = r.removeFromTop (44);
            const int w = (speeds.getWidth() - 2 * 12) / 3;
            const char* names[] = { "LEVEL FALLS", "PEAK STAYS", "PEAK FALLS" };
            juce::Slider* sliders[] = { &fall, &hold, &peakFall };
            for (int i = 0; i < 3; ++i)
            {
                auto col = speeds.removeFromLeft (w);
                speeds.removeFromLeft (12);
                heads.push_back ({ col.removeFromTop (16), names[i] });
                sliders[i]->setBounds (col.removeFromTop (26));
            }
            card (right, "FX FRAME (AROUND THE LAYERS WHEN RIFF FX OR MASTER FX IS ON)", right.getHeight());
            row ("STYLE", frameStyle);
            auto pv = r.removeFromTop (92);
            framePreview.setBounds (pv.removeFromLeft (230));
            pv.removeFromLeft (14);
            pv.removeFromTop (4);
            heads.push_back ({ pv.removeFromTop (15), "SHOW" });
            pv.removeFromTop (4);
            showRiff.setBounds (pv.removeFromTop (22));
            showMaster.setBounds (pv.removeFromTop (22));
            framePulse.setBounds (pv.removeFromTop (22));
            r.removeFromTop (8);
            heads.push_back ({ r.removeFromTop (15), "STRENGTH" });
            frameStrength.setBounds (r.removeFromTop (26));
            frameStrength.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
            refreshFrame();
        }
        void playForTesting (int frames) { for (int i = 0; i < frames; ++i) timerCallback(); }   // (screenshots: the preview's test riff, run ahead)
    private:
        void setUpSlider (juce::Slider& s, double lo, double hi, double step, float value, const char* suffix, const char* tip, std::function<void (float)> set)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setRange (lo, hi, step);
            s.setValue (value, juce::dontSendNotification);
            s.setTextValueSuffix (suffix);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 22);
            s.setTooltip (tip);
            s.onValueChange = [this, &s, set] { set ((float) s.getValue()); meterChanged(); };
            addAndMakeVisible (s);
        }
        void meterChanged()
        {
            if (onMeter) onMeter();
            refreshEnabled();
            preview.repaint();
        }
        // The preview's test riff, 30 frames a second: chugging guitars around -15 dB, a drum hit every 13 frames,
        // a crash into the limiter at the start of every 8 bars, and the 8th bar silent so the level can be seen falling.
        void timerCallback() override
        {
            framePreview.seconds += 1.0 / 30.0; framePreview.repaint();
            const int bar = tick / 52;
            for (int c = 0; c < 2; ++c)
            {
                float db = -100.0f;
                if (bar % 8 != 7)
                {
                    float guitar = -15.0f + 2.5f * std::sin ((float) tick * 0.05f + (float) c * 1.3f) + (random.nextFloat() * 2.0f - 1.0f) * 1.2f;
                    if (tick % 6 == 0) guitar += 3.5f;
                    float drums = -100.0f;
                    if (tick % 13 == 0) drums = -5.5f + random.nextFloat() * 2.5f - (float) c * 0.8f;
                    else if (tick % 13 == 1) drums = -11.0f;
                    if (bar % 8 == 0 && tick % 52 == 0) drums = -0.4f;
                    db = juce::jmax (guitar, drums);
                }
                preview.push (juce::Decibels::decibelsToGain (db, -100.0f), c, std::pow (10.0f, (db - 7.0f) / 10.0f));
            }
            ++tick;
        }

        static int slotIndex() { return Theme::riffSlots == 6 ? 0 : Theme::riffSlots == 8 ? 1 : Theme::riffSlots == 12 ? 2 : 3; }
        void changed() { if (onChange) onChange(); repaint(); }
        void frameChanged() { refreshFrame(); changed(); }
        void refreshFrame()
        {
            const bool on = Theme::frameStyle != Theme::FrameStyle::off;
            for (juce::Component* c : { (juce::Component*) &showRiff, (juce::Component*) &showMaster, (juce::Component*) &framePulse, (juce::Component*) &frameStrength })
                { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.5f); }
            framePreview.repaint();
        }
        void refreshEnabled()
        {
            panels.setEnabled (Theme::modern());
            panels.setAlpha (Theme::modern() ? 1.0f : 0.5f);
            panels.setTooltip (Theme::modern() ? "Panel style: solid, glass or frosted glass"
                                               : "THE OG THEME is modelled on real hardware, so its panels stay solid. Glass works with every other theme.");
            panels.select ((int) Theme::panelStyle);
            // Bloom in the Window draws its own fine bars; Classic keeps its own fixed speeds
            const bool led = ! Theme::soft(), speeds = led && Theme::meterStyle != Theme::MeterStyle::classic;
            meter.setEnabled (led);
            meter.setAlpha (led ? 1.0f : 0.5f);
            for (auto* s : { &fall, &hold, &peakFall }) { s->setEnabled (speeds); s->setAlpha (speeds ? 1.0f : 0.5f); }
        }
        juce::ComboBox theme;
        Choice panels, slots, corners, fill, label, scrolling, meter;
        juce::Slider fall, hold, peakFall;
        LedMeter preview { 2, 18 };
        Choice frameStyle;
        FramePreview framePreview;
        juce::ToggleButton showRiff { "RIFF FX (cyan)" }, showMaster { "MASTER FX (orange)" }, framePulse { "Pulse to tempo" };
        juce::Slider frameStrength;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> cards;
        juce::Random random;
        int tick = 0;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> heads;
    };
}
