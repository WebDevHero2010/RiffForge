// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"

// Big chrome transport button.
class RoundButton : public juce::Button
{
public:
    enum Icon { play, pause, stop, record, rewind, forward };
    RoundButton (Icon i, juce::Colour ring = Theme::ok) : juce::Button ("transport"), icon (i), ringColour (ring) {}
    void setIcon (Icon i) { icon = i; repaint(); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    Icon icon; juce::Colour ringColour;
};

// Song timeline: a ruler plus the song as a row of riff blocks. Drop riffs from the grid
// to add them, drag blocks to reorder, right-click for repeats/remove, double-click to play.
class SongTimeline : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient
{
public:
    explicit SongTimeline (AppState&);
    void setPlayhead (double songSeconds);   // < 0 hides
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void resized() override;
    // The playhead, moved by clicking or dragging along the time ruler or by dragging the marker
    // (2.4.5): song seconds; done = the mouse was let go (playback jumps there then)
    std::function<void (double seconds, bool done)> onSeek;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    juce::Rectangle<float> trackArea() const;
    std::vector<juce::Rectangle<float>> blockRects() const;
    double pixelsPerSecond() const;
    int blockAt (juce::Point<float>) const;
    int insertIndexFor (float x) const;
    void showBlockMenu (int idx);
    void showVersionMenu();     // 2.4.5: SONG VERSIONS
    void askVersionName (const juce::String& title, const juce::String& start, std::function<void (juce::String)> then);
public:
    // The VERSION button: the timeline runs it, the main window shows it at the bottom right, under REF.
    juce::TextButton versionBtn;
private:
    juce::String tipFor;   // the version named in its tooltip

    bool onSeekHandle (juce::Point<float>) const;   // the ruler, or the playhead's marker
    double secondsAt (float x) const;
    AppState& st;
    int selected = -1, insertAt = -1;
    double playSec = -1, scrubSec = -1;   // scrubSec: where the marker's being dragged (-1: it isn't)
    bool dragStarted = false;
};

// Riff bank: a grid of riff tiles. Click to select, drag onto the song timeline,
// double-click an empty slot to create a riff, right-click for more.
class RiffGrid : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient
{
public:
    // 2.4.4: how many slots show (LOOK > RIFF SLOTS SHOWN): 3 x 2, 4 x 2, 6 x 2 or 6 x 3
    int cols() const { return fixedCols > 0 ? fixedCols : Theme::riffCols(); }
    int rows() const { return fixedRows > 0 ? fixedRows : Theme::riffRows(); }
    int fixedCols = 0, fixedRows = 0;   // 2.4.5: the LAYER EDITOR's bank stands up (2 wide, as many rows as fit)
    explicit RiffGrid (AppState&);
    void setLive (const juce::String& riffId);
    void setRowOffset (int r) { rowOffset = juce::jlimit (0, maxRowOffset(), r); repaint(); }
    int getRowOffset() const { return rowOffset; }
    // There's always room for one more: a full bank gets an empty row (a new page with the arrows)
    int maxRowOffset() const { return juce::jmax (0, (st.project.lastRiffSlot() + 1) / cols() + 1 - rows()); }   // (up to the last riff's slot)
    int numPages() const { return maxRowOffset() / rows() + (maxRowOffset() % rows() != 0 ? 1 : 0) + 1; }
    int currentPage() const { return (rowOffset + rows() - 1) / rows(); }
    void pageBy (int pages) { setRowOffset (pages > 0 ? (currentPage() + pages) * rows() : juce::jmax (0, (currentPage() + pages) * rows())); if (onScrolled) onScrolled(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    // A riff dragged onto another slot moves there; the riffs between shift along, each keeping its colour
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    std::function<void (const juce::String&)> onPlay;   // a riff was double-clicked
    std::function<void()> onScrolled;                   // the wheel or arrows moved it
    std::function<void()> onCreate;
private:
    juce::Rectangle<float> cellRect (int visibleIndex) const;
    int slotAt (juce::Point<float>) const;   // the bank slot there (free or not), -1 if none
    void showRiffMenu (int idx);
    AppState& st;
    int rowOffset = 0, pressed = -1, pressedSlot = -1;   // (pressed: the riff, pressedSlot: its slot)
    juce::String live;
    bool dragStarted = false;
    int dropAt = -1;   // while a riff is dragged over the bank: the slot it would move to
};

// The riff "tape": bar/beat ruler for the selected riff with a moving playhead.
class RiffProgress : public juce::Component, public juce::TooltipClient
{
public:
    explicit RiffProgress (AppState& s) : st (s) {}
    void set (double progress, bool recording, bool countIn) { if (progress != prog || recording != rec || countIn != count) { prog = progress; rec = recording; count = countIn; repaint(); } }
    void paint (juce::Graphics&) override;
    // Punch-in: drag across the tape to choose the beats to record; click it to clear them.
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    double beatAt (float x, bool roundUp) const;
    juce::Rectangle<float> tapeArea() const { return getLocalBounds().toFloat().reduced (6, 5); }
    AppState& st; double prog = -1; bool rec = false, count = false;
    bool dragging = false; double dragStart = 0;
};
