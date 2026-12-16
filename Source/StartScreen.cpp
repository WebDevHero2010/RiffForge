// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "StartScreen.h"
#include "Translate.h"

static constexpr int kRowH = 46;

StartScreen::StartScreen (const juce::StringArray& recentPaths, juce::Image ic) : icon (ic)
{
    for (auto& p : recentPaths)
        if (juce::File::isAbsolutePath (p) && entries.size() < 10)
            entries.add ({ juce::File (p), juce::File (p).existsAsFile() });

    newBtn.getProperties().set ("bold", true);
    newBtn.setToggleState (true, juce::dontSendNotification);   // highlighted as the main action
    newBtn.setTooltip (TR ("Start a new song with one empty riff"));
    openBtn.setTooltip (TR ("Browse for a .riffforge project or a RiffWorks song (.rws)"));
    newBtn.onClick = [this] { if (onNew) onNew(); };
    openBtn.onClick = [this] { if (onBrowse) onBrowse(); };
    riffWorksBtn.setTooltip (TR ("Coming from RiffWorks? Choose the folder with your songs (.rws): each becomes a RiffForge song, saved in "
                                 "RiffForge's projects folder under \"From RiffWorks\". (One song: OPEN PROJECT...)"));
    riffWorksBtn.onClick = [this] { if (onRiffWorks) onRiffWorks(); };
    promptRemove.getProperties().set ("bold", true);
    promptRemove.onClick = [this] { if (asking >= 0) removeEntry (asking); };
    promptKeep.onClick = [this] { asking = -1; layoutPrompt(); repaint(); };
    updateBtn.setWantsKeyboardFocus (false);
    updateBtn.onClick = [this] { if (onUpdateButton) onUpdateButton(); };
    addAndMakeVisible (updateBtn);
    setUpdateState (UpdateState::idle);
    addAndMakeVisible (newBtn);
    addAndMakeVisible (openBtn);
    addAndMakeVisible (riffWorksBtn);
    addChildComponent (promptRemove);
    addChildComponent (promptKeep);
    setSize (620, 230 + 36 + juce::jmax (1, entries.size()) * kRowH + 40);
}

void StartScreen::setUpdateState (UpdateState st, const juce::String& version)
{
    updateState = st;
    updateVersion = version;
    const bool avail = st == UpdateState::available;
    updateBtn.getProperties().set ("bold", avail);
    updateBtn.setToggleState (avail, juce::dontSendNotification);   // highlighted like the main action
    updateBtn.setEnabled (st != UpdateState::checking);
    switch (st)
    {
        case UpdateState::idle:      updateBtn.setButtonText (TR ("CHECK FOR UPDATES"));
                                     updateBtn.setTooltip (TR ("See if there's a newer version of RiffForge")); break;
        case UpdateState::checking:  updateBtn.setButtonText (TR ("CHECKING FOR UPDATES..."));
                                     updateBtn.setTooltip ({}); break;
        case UpdateState::upToDate:  updateBtn.setButtonText (TR ("UP TO DATE"));
                                     updateBtn.setTooltip (TR ("You have the latest RiffForge. Click to check again.")); break;
        case UpdateState::available: updateBtn.setButtonText (TR ("UPDATE AVAILABLE  {1}", version));
                                     updateBtn.setTooltip (TR ("RiffForge {1} is out. Click to see what's new and update.", version)); break;
        case UpdateState::failed:    updateBtn.setButtonText (TR ("CHECK FOR UPDATES"));
                                     updateBtn.setTooltip (TR ("Couldn't reach GitHub just now. Click to try again.")); break;
    }
    repaint();
}

juce::Rectangle<int> StartScreen::rowBounds (int i) const { return { listArea.getX(), listArea.getY() + i * kRowH, listArea.getWidth(), kRowH - 4 }; }
juce::Rectangle<int> StartScreen::removeBounds (int i) const { return rowBounds (i).removeFromRight (40).withSizeKeepingCentre (26, 26); }

int StartScreen::rowAt (juce::Point<int> p) const
{
    for (int i = 0; i < entries.size(); ++i) if (rowBounds (i).contains (p)) return i;
    return -1;
}

void StartScreen::removeEntry (int i)
{
    if (i < 0 || i >= entries.size()) return;
    const auto f = entries[i].file;
    entries.remove (i);
    asking = -1; hover = hoverRemove = -1;
    layoutPrompt();
    if (onRemoveRecent) onRemoveRecent (f);
    repaint();
}

void StartScreen::askAbout (int i)
{
    asking = i;
    layoutPrompt();
    repaint();
}

void StartScreen::layoutPrompt()
{
    const bool show = asking >= 0 && asking < entries.size();
    promptRemove.setVisible (show);
    promptKeep.setVisible (show);
    if (! show) return;
    auto r = rowBounds (asking).reduced (8, 7);
    promptKeep.setBounds (r.removeFromRight (64));
    r.removeFromRight (6);
    promptRemove.setBounds (r.removeFromRight (148));
}

void StartScreen::paint (juce::Graphics& g)
{
    g.fillAll (Theme::modern() ? Theme::bg : juce::Colour (0xff23252e));
    const auto hi = Theme::modern() ? Theme::accent : Theme::lcd;
    auto r = getLocalBounds().reduced (28, 22);
    auto head = r.removeFromTop (96);
    if (icon.isValid())
        g.drawImage (icon, head.removeFromLeft (96).toFloat(), juce::RectanglePlacement::centred);
    head.removeFromLeft (14);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (32.0f, juce::Font::bold | juce::Font::italic));
    g.drawText ("RiffForge", head.removeFromTop (58).withTrimmedTop (14), juce::Justification::bottomLeft);
    g.setColour (hi);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.3f));
    g.drawText (TR ("RIFF RECORDER"), head.removeFromTop (20), juce::Justification::topLeft);

    // under the update button: which version this is
    if (currentVersion.isNotEmpty())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f));
        juce::String line = TR ("Version {1}", currentVersion);
        if (updateState == UpdateState::failed) line << "  " << juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) << "  couldn't check";
        g.drawText (line, updateBtn.getBounds().translated (0, updateBtn.getHeight() + 4).withHeight (16), juce::Justification::centred);
    }
    if (updateState == UpdateState::available)
    {   // a small light on the button, like the tab lights
        const auto b = updateBtn.getBounds().toFloat();
        const juce::Point<float> c (b.getRight() - 3, b.getY() + 3);
        g.setColour (Theme::ok.withAlpha (0.35f)); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (c));
        g.setColour (Theme::ok); g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (c));
    }

    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.15f));
    g.drawText (TR ("RECENT PROJECTS"), listArea.getX(), listArea.getY() - 24, 300, 18, juce::Justification::centredLeft);
    if (entries.isEmpty())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (TR ("No recent projects yet - your saved songs will show up here."), listArea.withHeight (kRowH), juce::Justification::centredLeft);
    }
    for (int i = 0; i < entries.size(); ++i)
    {
        const auto& e = entries[i];
        auto row = rowBounds (i).toFloat();
        const bool isAsking = i == asking, isHover = i == hover && ! isAsking;
        g.setColour (isAsking ? Theme::rec.withAlpha (0.12f) : isHover ? Theme::panel2.brighter (0.08f) : Theme::panel);
        g.fillRoundedRectangle (row, 8);
        g.setColour (isAsking ? Theme::rec : isHover ? hi : Theme::line);
        g.drawRoundedRectangle (row.reduced (0.5f), 8, 1);

        auto tr = row.reduced (14, 4).toNearestInt();
        tr.removeFromRight (34);   // remove button
        if (isAsking)
        {
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
            g.drawText (TR ("\"{1}\" wasn't found.", e.file.getFileNameWithoutExtension()), tr.removeFromTop (tr.getHeight() / 2 + 2), juce::Justification::bottomLeft, true);
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (11.5f));
            g.drawText (TR ("It may have been moved, renamed or deleted."), tr, juce::Justification::topLeft, true);
            continue;
        }
        auto when = tr.removeFromRight (120);
        g.setColour (e.exists ? Theme::text : Theme::muted);
        g.setFont (juce::FontOptions (14.5f, juce::Font::bold));
        g.drawText (e.file.getFileNameWithoutExtension(), tr.removeFromTop (tr.getHeight() / 2 + 2), juce::Justification::bottomLeft, true);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText (e.file.getParentDirectory().getFullPathName(), tr, juce::Justification::topLeft, true);
        if (e.exists)
            g.drawText (e.file.getLastModificationTime().formatted ("%b %d, %Y"), when, juce::Justification::centredRight);
        else
        {
            g.setColour (Theme::rec);
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (TR ("File not found"), when, juce::Justification::centredRight);
        }
        // remove (x) button
        auto x = removeBounds (i).toFloat();
        const bool overX = i == hoverRemove;
        if (overX) { g.setColour (Theme::rec.withAlpha (0.18f)); g.fillEllipse (x); }
        g.setColour (overX ? Theme::rec : Theme::muted.withAlpha (isHover ? 1.0f : 0.55f));
        const auto c = x.getCentre(); const float k = 4.5f;
        g.drawLine (c.x - k, c.y - k, c.x + k, c.y + k, 1.8f);
        g.drawLine (c.x - k, c.y + k, c.x + k, c.y - k, 1.8f);
    }
}

void StartScreen::resized()
{
    auto r = getLocalBounds().reduced (28, 22);
    updateBtn.setBounds (r.withHeight (96).removeFromRight (210).withSizeKeepingCentre (210, 32).translated (0, -6));
    r.removeFromTop (96 + 18);
    auto buttons = r.removeFromTop (40);
    newBtn.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 6));
    buttons.removeFromLeft (12);
    openBtn.setBounds (buttons);
    r.removeFromTop (8);
    riffWorksBtn.setBounds (r.removeFromTop (28));
    r.removeFromTop (40);
    listArea = r;
    layoutPrompt();
}

void StartScreen::mouseMove (const juce::MouseEvent& e)
{
    const int h = rowAt (e.getPosition());
    const int hx = (h >= 0 && h != asking && removeBounds (h).contains (e.getPosition())) ? h : -1;
    if (h != hover || hx != hoverRemove)
    {
        hover = h; hoverRemove = hx;
        setMouseCursor (h >= 0 && h != asking ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void StartScreen::mouseExit (const juce::MouseEvent&) { hover = hoverRemove = -1; repaint(); }

void StartScreen::mouseUp (const juce::MouseEvent& e)
{
    const int i = rowAt (e.getPosition());
    if (i < 0 || i == asking) return;
    if (removeBounds (i).contains (e.getPosition())) { removeEntry (i); return; }
    auto& entry = entries.getReference (i);
    entry.exists = entry.file.existsAsFile();
    if (! entry.exists) { askAbout (i); return; }      // stay open and offer to remove it
    if (onOpenRecent) onOpenRecent (entry.file);
}
