// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "StartScreen.h"

static constexpr int kRowH = 46;

StartScreen::StartScreen (const juce::StringArray& recentPaths, juce::Image ic) : icon (ic)
{
    for (auto& p : recentPaths)
        if (juce::File::isAbsolutePath (p) && juce::File (p).existsAsFile() && recent.size() < 10)
            recent.add (juce::File (p));
    newBtn.getProperties().set ("bold", true);
    newBtn.setToggleState (true, juce::dontSendNotification);   // highlighted as the main action
    newBtn.setTooltip ("Start a new song with one empty riff");
    openBtn.setTooltip ("Browse for a .riffforge project");
    newBtn.onClick = [this] { if (onNew) onNew(); };
    openBtn.onClick = [this] { if (onBrowse) onBrowse(); };
    addAndMakeVisible (newBtn);
    addAndMakeVisible (openBtn);
    setSize (620, 230 + juce::jmax (1, recent.size()) * kRowH + 40);
}

juce::Rectangle<int> StartScreen::rowBounds (int i) const { return { listArea.getX(), listArea.getY() + i * kRowH, listArea.getWidth(), kRowH - 4 }; }

int StartScreen::rowAt (juce::Point<int> p) const
{
    for (int i = 0; i < recent.size(); ++i) if (rowBounds (i).contains (p)) return i;
    return -1;
}

void StartScreen::paint (juce::Graphics& g)
{
    g.fillAll (Theme::modern() ? Theme::bg : juce::Colour (0xff23252e));
    auto r = getLocalBounds().reduced (28, 22);
    auto head = r.removeFromTop (96);
    if (icon.isValid())
        g.drawImage (icon, head.removeFromLeft (96).toFloat(), juce::RectanglePlacement::centred);
    head.removeFromLeft (14);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (32.0f, juce::Font::bold | juce::Font::italic));
    g.drawText ("RiffForge", head.removeFromTop (58).withTrimmedTop (14), juce::Justification::bottomLeft);
    g.setColour (Theme::modern() ? Theme::accent : Theme::lcd);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.3f));
    g.drawText ("RIFF RECORDER", head.removeFromTop (20), juce::Justification::topLeft);

    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.15f));
    g.drawText ("RECENT PROJECTS", listArea.getX(), listArea.getY() - 24, 300, 18, juce::Justification::centredLeft);
    if (recent.isEmpty())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText ("No recent projects yet - your saved songs will show up here.", listArea.withHeight (kRowH), juce::Justification::centredLeft);
    }
    for (int i = 0; i < recent.size(); ++i)
    {
        auto row = rowBounds (i).toFloat();
        g.setColour (i == hover ? Theme::panel2.brighter (0.08f) : Theme::panel);
        g.fillRoundedRectangle (row, 8);
        g.setColour (i == hover ? (Theme::modern() ? Theme::accent : Theme::lcd) : Theme::line);
        g.drawRoundedRectangle (row.reduced (0.5f), 8, 1);
        const auto& f = recent[i];
        auto tr = row.reduced (14, 4).toNearestInt();
        auto when = tr.removeFromRight (130);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (14.5f, juce::Font::bold));
        g.drawText (f.getFileNameWithoutExtension(), tr.removeFromTop (tr.getHeight() / 2 + 2), juce::Justification::bottomLeft, true);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText (f.getParentDirectory().getFullPathName(), tr, juce::Justification::topLeft, true);
        g.drawText (f.getLastModificationTime().formatted ("%b %d, %Y"), when, juce::Justification::centredRight);
    }
}

void StartScreen::resized()
{
    auto r = getLocalBounds().reduced (28, 22);
    r.removeFromTop (96 + 18);
    auto buttons = r.removeFromTop (40);
    newBtn.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 6));
    buttons.removeFromLeft (12);
    openBtn.setBounds (buttons);
    r.removeFromTop (40);
    listArea = r;
}

void StartScreen::mouseMove (const juce::MouseEvent& e)
{
    const int h = rowAt (e.getPosition());
    if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}

void StartScreen::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

void StartScreen::mouseUp (const juce::MouseEvent& e)
{
    const int i = rowAt (e.getPosition());
    if (i >= 0 && onOpenRecent) onOpenRecent (recent[i]);
}
