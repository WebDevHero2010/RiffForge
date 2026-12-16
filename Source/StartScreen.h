// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Translate.h"
#include "Widgets.h"

// The window shown when RiffForge starts: New Project, Open Project..., and recent projects.
// Each recent entry has a remove (x) button. Entries whose file has gone missing stay listed
// (flagged "File not found"); clicking one keeps this window open and offers to remove it.
class StartScreen : public juce::Component
{
public:
    StartScreen (const juce::StringArray& recentPaths, juce::Image icon);

    std::function<void()> onNew, onBrowse, onRiffWorks;
    std::function<void (const juce::File&)> onOpenRecent;
    std::function<void (const juce::File&)> onRemoveRecent;
    std::function<void()> onUpdateButton;      // "Update available" opens the update window; otherwise checks again

    // The update button in the corner: shows whether a newer RiffForge is out.
    enum class UpdateState { idle, checking, upToDate, available, failed };
    void setUpdateState (UpdateState, const juce::String& version = {});
    UpdateState getUpdateState() const { return updateState; }
    juce::String currentVersion;               // shown under the update button

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    int numListed() const { return entries.size(); }
    void showMissingPromptForTesting (int i) { askAbout (i); }
    int firstMissing() const { for (int i = 0; i < entries.size(); ++i) if (! entries[i].exists) return i; return -1; }

private:
    struct Entry { juce::File file; bool exists; };
    juce::Rectangle<int> rowBounds (int i) const;
    juce::Rectangle<int> removeBounds (int i) const;
    int rowAt (juce::Point<int>) const;
    void removeEntry (int i);
    void askAbout (int i);
    void layoutPrompt();

    juce::Image icon;
    juce::Array<Entry> entries;
    UpdateState updateState = UpdateState::idle;
    juce::String updateVersion;
    juce::TextButton updateBtn;
    juce::TextButton newBtn { TR ("NEW PROJECT") }, openBtn { TR ("OPEN PROJECT...") };
    juce::TextButton riffWorksBtn { TR ("IMPORT A FOLDER OF RIFFWORKS SONGS...") };
    juce::TextButton promptRemove { TR ("REMOVE FROM LIST") }, promptKeep { TR ("KEEP") };
    juce::Rectangle<int> listArea;
    int hover = -1, hoverRemove = -1, asking = -1;
};
