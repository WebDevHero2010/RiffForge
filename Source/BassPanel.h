// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "Widgets.h"
#include "VirtualBassist.h"

// VIRTUAL BASSIST tab: the bass part of the shown riff. The bassist listens to the riff's
// recordings and writes a line in a style; the notes can then be edited in the roll below.
class BassPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit BassPanel (AppState&);
    ~BassPanel() override;
    void rebuild();                     // the shown riff changed, or its bass part did
    void setPlayStep (int step);        // playhead, in 16ths into the part (-1: none)
    void resized() override;
    void paint (juce::Graphics&) override;
    void write();                       // WRITE BASS LINE / TRY ANOTHER (background, result on the message thread)
    void switchOn();                    // as its ON switch (+ BASSIST under the lanes)
    std::function<void (const juce::String& bassId)> onDeleteBass;   // the engine lets go of it first

private:
    struct Roll : juce::Component
    {
        Roll (AppState& s) : st (s) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        bool cellAt (juce::Point<float>, int& step, int& pitch) const;
        void range (int& lo, int& hi) const;
        juce::Rectangle<int> cells() const { return getLocalBounds().withTrimmedLeft (44).withTrimmedTop (16); }
        AppState& st; int playStep = -1;
        std::function<void()> onEdit;
    };
    void changeListenerCallback (juce::ChangeBroadcaster*) override { fillBasses(); updateDownloads(); repaint(); }
    void fillBasses();
    void fillLayers();
    void updateDownloads();
    void exportMidi();
    juce::Rectangle<int> header() const;
    AppState& st;
    LedToggle enabled;
    juce::ComboBox bass, style, listen, octave;
    juce::Slider variation;
    juce::TextButton writeBtn { "WRITE BASS LINE" }, exportBtn { "EXPORT MIDI..." }, clearBtn { "CLEAR" };
    juce::Label status;
    Roll roll { st };
    struct DownloadRow { juce::String id; juce::Label name, info; juce::TextButton button; };
    juce::OwnedArray<DownloadRow> downloads;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::StringArray bassIds;          // combo item id n -> bassIds[n - 1]
    bool busy = false;
    juce::int64 seed;
    juce::String lastRiff;              // TRY ANOTHER is for the same riff
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
