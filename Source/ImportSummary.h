#pragma once
#include <JuceHeader.h>
#include "RiffWorks.h"

// =====================================================================================
// The summary after a RiffWorks import (2.4.0): what came across, at a glance.
//   - tiles: riffs, layers, song blocks, length
//   - the song map: the arrangement as coloured blocks, as long as they play
//   - tempos (a bar per tempo, as long as the riffs at it) and time signatures (converted ones marked)
//   - drums: where each riff's drums came from, as a ring and a verdict (the real drums, or
//     RiffForge patterns standing in for InstantDrummer)
//   - every riff in a table, with its drums as a coloured badge
//   - what didn't come across exactly, the AI choices and the buttons
// The buttons end the dialog it's in with: 1 Save now, 2 Use the song's export..., 3 Save import log,
// 4 Cancel import (back to the start window, nothing kept), 0 Save later.
// =====================================================================================
class ImportSummary : public juce::Component
{
public:
    static constexpr const char* tipsUrl = "https://webdevhero2010.github.io/RiffForge/#riffworks-best-import";
    // offerExport: show "Use the song's export..." (the drums are stand-ins and an export could fix them)
    // maxHeight: the most the screen has room for (0: any). Past it, everything above the AI choices
    // and the buttons scrolls.
    ImportSummary (const RiffWorks::Import&, const juce::String& songName, bool offerExport, juce::PropertiesFile* settings, int maxHeight = 0);
    ~ImportSummary() override;

    std::function<void (int result, bool aiDrums, bool aiBass)> onDone;

    bool aiDrums() const { return drumsAi.isEnabled() && drumsAi.getToggleState(); }
    bool aiBass() const { return bassAi.getToggleState(); }

    void paint (juce::Graphics&) override;
    bool scrolls() const { return bodyHeight > viewHeight; }
    void resized() override;

    // What each kind of drums is called, its colour and badge (for the table and tests)
    static juce::String drumsLabel (RiffWorks::Import::Drums);
    static juce::String drumsBadge (RiffWorks::Import::Drums);
    static juce::Colour drumsColour (RiffWorks::Import::Drums);

private:
    struct Table;
    struct Body;
    void finish (int result);
    void layoutBody (int width);
    void paintBody (juce::Graphics&);
    juce::String tooltipAt (juce::Point<int>);   // a song map block: its riff, tempo and length

    RiffWorks::Import im;
    juce::String song;
    bool exportOffered;
    juce::PropertiesFile* props;
    std::map<juce::String, juce::Colour> colours;   // riff id -> its colour (as in the riff list)

    juce::Rectangle<int> tilesArea, mapArea, tempoArea, drumsArea, tableArea, notesArea, footArea;
    std::unique_ptr<Body> body;
    juce::Viewport bodyView;
    int bodyHeight = 0, viewHeight = 0;
    static constexpr int footerHeight = 140;
    std::unique_ptr<Table> table;
    juce::Viewport tableView;
    juce::TextEditor notes;
    juce::TextEditor effects;        // 2.4.5: the effects that came across from RiffWorks, riff by riff
    juce::Rectangle<int> effectsArea;
    juce::ToggleButton drumsAi { "AI Drummer: write drums for every riff" };
    juce::ToggleButton bassAi { "Virtual Bassist: write a bass line for every riff" };
    // (2.4.5: the main window's tooltips are a window of their own now, so they reach this dialog too)
    juce::TextButton saveBtn { "Save now" }, exportBtn { "Use the song's export..." }, logBtn { "Save import log" }, laterBtn { "Save later" },
                     cancelBtn { "Cancel import" };
    juce::HyperlinkButton tipsLink;
    RiffWorks::Import::Grade grade;
    juce::Rectangle<int> gradeArea;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> lookedTips;   // LOOKED FOR lines, for their tooltips

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImportSummary)
};
