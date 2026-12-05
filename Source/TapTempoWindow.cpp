// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "TapTempoWindow.h"

TapTempoPanel::TapTempoPanel (int currentBpm) : current (currentBpm)
{
    setWantsKeyboardFocus (true);
    useBtn.getProperties().set ("bold", true);
    resetBtn.onClick = [this] { taps.reset(); updateButtons(); repaint(); grabKeyboardFocus(); };
    keepBtn.onClick = [this] { if (onKeep) onKeep(); };
    useBtn.onClick = [this] { if (taps.ready() && onUse) onUse (newBpm()); };
    for (auto* b : { &resetBtn, &keepBtn, &useBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    updateButtons();
    setSize (520, 520);
}

void TapTempoPanel::visibilityChanged()
{
    if (isShowing()) { grabKeyboardFocus(); startTimerHz (30); }
    else stopTimer();
}

void TapTempoPanel::registerTap (double ms)
{
    taps.tap (ms);
    flash = 1.0f;
    updateButtons();
    repaint();
}

void TapTempoPanel::timerCallback()
{
    bool dirty = false;
    if (flash > 0) { flash = juce::jmax (0.0f, flash - 0.12f); dirty = true; }
    if (taps.count() == 1 && taps.expired (juce::Time::getMillisecondCounterHiRes())) { taps.reset(); updateButtons(); dirty = true; }
    if (dirty) repaint (pad.expanded (12));
}

void TapTempoPanel::updateButtons()
{
    const bool ok = taps.ready();
    useBtn.setEnabled (ok);
    useBtn.setToggleState (ok, juce::dontSendNotification);   // highlighted once there is a result
    useBtn.setButtonText (ok ? "USE " + juce::String (newBpm()) + " BPM" : juce::String ("USE NEW TEMPO"));
}

void TapTempoPanel::mouseDown (const juce::MouseEvent& e)
{
    if (pad.contains (e.getPosition())) registerTap (juce::Time::getMillisecondCounterHiRes());
    grabKeyboardFocus();
}

bool TapTempoPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey || juce::CharacterFunctions::toLowerCase (k.getTextCharacter()) == 't')
    {
        registerTap (juce::Time::getMillisecondCounterHiRes());
        return true;
    }
    if (k == juce::KeyPress::returnKey && taps.ready()) { useBtn.triggerClick(); return true; }
    if (k == juce::KeyPress::escapeKey) { keepBtn.triggerClick(); return true; }
    return false;
}

void TapTempoPanel::paint (juce::Graphics& g)
{
    const bool flat = Theme::modern();
    const auto hi = flat ? Theme::accent : Theme::lcd;
    g.fillAll (flat ? Theme::bg : juce::Colour (0xff23252e));
    auto r = getLocalBounds().reduced (26, 20);

    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("Tap Tempo", r.removeFromTop (30), juce::Justification::centredLeft);
    r.removeFromTop (6);
    const juce::StringArray steps {
        "Click or tap the pad in time with the beat, using your mouse, trackpad, or the Space / T key.",
        "Tap at least 4 times. 8 or more taps gives a steadier reading.",
        "Pause for 2 seconds to start over, or press Reset.",
        "Choose Use to set the song's tempo, or Keep Current to leave it as it is." };
    g.setFont (juce::FontOptions (13.0f));
    for (int i = 0; i < steps.size(); ++i)
    {
        auto line = r.removeFromTop (34);
        auto num = line.removeFromLeft (24);
        g.setColour (hi);
        g.fillEllipse (num.withSizeKeepingCentre (20, 20).toFloat());
        g.setColour (flat ? Theme::onAccent : Theme::lcdText);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (juce::String (i + 1), num.withSizeKeepingCentre (20, 20), juce::Justification::centred);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (steps[i], line.withTrimmedLeft (8), juce::Justification::centredLeft, 2);
    }

    // tap pad
    auto p = pad.toFloat();
    if (flash > 0)
    {
        g.setColour (hi.withAlpha (0.25f * flash));
        g.fillRoundedRectangle (p.expanded (8 * flash), 18);
    }
    g.setColour ((flat ? Theme::panel2 : juce::Colour (0xff1a1c26)).interpolatedWith (hi, 0.22f * flash));
    g.fillRoundedRectangle (p, 14);
    g.setColour (taps.count() > 0 ? hi : Theme::line2);
    g.drawRoundedRectangle (p.reduced (1), 14, 2.0f);
    auto pr = pad.reduced (16);
    if (taps.count() == 0)
    {
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold).withKerningFactor (0.1f));
        g.drawText ("TAP HERE", pr.removeFromTop (pr.getHeight() * 2 / 3), juce::Justification::centredBottom);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("or press Space / T", pr, juce::Justification::centredTop);
    }
    else
    {
        const bool ready = taps.ready();
        g.setColour (ready ? hi : Theme::text);
        g.setFont (Skin::mono (54.0f));
        g.drawText (taps.count() >= 2 ? juce::String (newBpm()) : juce::String ("--"), pr.removeFromTop (pr.getHeight() * 2 / 3), juce::Justification::centredBottom);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (13.0f));
        juce::String sub = juce::String (juce::CharPointer_UTF8 ("BPM   \xc2\xb7   ")) + juce::String (taps.count()) + (taps.count() == 1 ? " tap" : " taps");
        if (! ready) sub << juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   keep going (")) << juce::String (TapTempo::kMinTaps - taps.count()) << " more)";
        else if (taps.count() >= 6) sub << juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   ")) << (taps.steadiness() > 0.7 ? "steady" : "a bit uneven");
        g.drawText (sub, pr, juce::Justification::centredTop);
    }

    // current vs new
    auto foot = getLocalBounds().reduced (26, 20).removeFromBottom (78).removeFromTop (28);
    g.setFont (juce::FontOptions (13.5f));
    g.setColour (Theme::muted);
    juce::String cmp = "Current tempo: " + juce::String (current) + " BPM";
    if (taps.ready()) cmp << "      New tempo: " << juce::String (newBpm()) << " BPM";
    g.drawText (cmp, foot, juce::Justification::centredLeft);
}

void TapTempoPanel::resized()
{
    auto r = getLocalBounds().reduced (26, 20);
    auto buttons = r.removeFromBottom (40);
    r.removeFromBottom (38);
    useBtn.setBounds (buttons.removeFromRight (170));
    buttons.removeFromRight (8);
    keepBtn.setBounds (buttons.removeFromRight (140));
    resetBtn.setBounds (buttons.removeFromLeft (90));
    r.removeFromTop (36 + 4 * 34 + 12);
    pad = r.reduced (0, 4);
}
