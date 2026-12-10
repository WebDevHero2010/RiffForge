// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "DrumPatterns.h"

// ---------------------------------------------------------------- amp + effects rack
class AmpPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit AmpPanel (AppState&);
    ~AmpPanel() override;
    std::function<void (const juce::String& tab)> onBrowseTones;   // opens the Tones window on a tab
    void rebuild();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void applyPreset (int id);
    void savePreset();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void addToneFile (bool cab);
    AppState& st;
    juce::ComboBox presets;
    juce::TextButton savePresetBtn { "SAVE" }, reloadBtn { "RELOAD PREVIOUS" }, storeA { "STORE A" }, loadA { "LOAD A" }, storeB { "STORE B" }, loadB { "LOAD B" };
    juce::TextButton toAll { "COPY TO ALL RIFFS" }, browseBtn { "BROWSE TONE3000" }, myTonesBtn { "MY TONES..." };
    std::unique_ptr<juce::FileChooser> chooser;
    RackSettings previous, slotA, slotB;
    bool hasA = false, hasB = false;
    Skin::Texture colTex;
    juce::Viewport view;
    juce::Component rack;
    juce::OwnedArray<juce::Component> units;
};

// ---------------------------------------------------------------- VST3 / AU plugin chain
class PluginPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit PluginPanel (AppState&);
    ~PluginPanel() override;
    void rebuild();
    void closeAllEditors();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showAddMenu();
    void openEditor (int slot);
public:
    void showScanner();
    void openProcessorEditor (juce::AudioProcessor*);
    void closeEditorFor (juce::AudioProcessor* p) { editors.erase (p); }
private:
    AppState& st;
    juce::TextButton addBtn { "+ Add plugin" }, scanBtn { "Scan for plugins..." };
    juce::Label info;
    juce::OwnedArray<juce::Component> rows;
    std::map<juce::AudioProcessor*, std::unique_ptr<juce::DocumentWindow>> editors;
    std::unique_ptr<juce::DocumentWindow> scanner;
    juce::Array<juce::PluginDescription> menuPlugins;
};

// ---------------------------------------------------------------- drums
class DrumPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit DrumPanel (AppState&);
    ~DrumPanel() override;
    std::function<void()> onMoreKits;     // opens the Drum Kits window
    std::function<void()> onChooseDrumPlugin, onOpenDrumPlugin, onDrumPluginOff;
    void rebuild();
    void setPlayStep (int step);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Grid : juce::Component
    {
        Grid (AppState& s) : st (s) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        bool cellAt (juce::Point<float>, int& lane, int& step) const;
        AppState& st; int playStep = -1;
        int dragValue = -1, lastLane = -1, lastStep = -1;   // painting along a lane by dragging
        std::function<void()> onEdit;
        juce::Rectangle<int> cellArea() const { return getLocalBounds().withTrimmedLeft (70).withTrimmedTop (st.riff().drums.bars > 1 ? 14 : 0); }
    };
    juce::Rectangle<int> faceplate() const;
    juce::Rectangle<int> screen() const;
    juce::String kitLine() const;
    juce::String patternLine() const;
    void fillKitList();
    void changeListenerCallback (juce::ChangeBroadcaster*) override { fillKitList(); fillPatternList(); repaint(); }
    void fillPatternList();
    void choosePattern (const DrumPattern&);
    void importMidi();
    void saveAsMine();
    void exportMidi();
    void setLength (int bars);
    juce::StringArray kitIds;             // combo item id n -> kitIds[n - 1]
    std::vector<DrumPattern> shownPatterns;   // pattern combo item id n -> shownPatterns[n - 1]
    std::unique_ptr<juce::FileChooser> chooser;
    AppState& st;
    LedToggle enabled;
    juce::ComboBox style, unit, kit, length, room;
    juce::TextButton importBtn { "IMPORT MIDI..." }, aiBtn { "AI DRUMMER..." };
public:
    void showAiDrummer();   // the AI DRUMMER pop-up (also used for screenshots)
    std::unique_ptr<juce::Component> aiDrummerForTesting();
private:
    juce::Slider roomLevel;
    juce::Rectangle<int> toolbar() const;   // the row above the step grid
    std::unique_ptr<Knob> swing, intensity, volume;
    juce::TextButton crash { "CRASH ON 1" }, fill { "FILL LAST BAR" }, reset { "RESET PATTERN" }, copyAll { "COPY TO ALL RIFFS" };
    juce::TextButton moreKits { "MORE KITS..." };
    juce::TextButton openPlugin { "OPEN" }, notesBtn { "NOTES..." }, testBtn { "TEST SOUND" };
    int shownNotes = -1;
    void showNoteMap();
    Grid grid { st };
    Skin::Texture colTex;
};

// ---------------------------------------------------------------- tuner
class TunerPanel : public juce::Component, private juce::Timer
{
public:
    explicit TunerPanel (AppState&);
    ~TunerPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
private:
    void timerCallback() override;
    AppState& st;
    juce::ToggleButton muteOut { "Mute output while tuning" };
    std::vector<float> hist = std::vector<float> (4096, 0.0f), tmp = std::vector<float> (16384);
    juce::String note = "-", detail = "play a string";
    int octave = 0; float cents = 0; bool has = false;
};

// ---------------------------------------------------------------- audio setup
class SetupPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit SetupPanel (AppState&);
    ~SetupPanel() override;
    void rebuild();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    AppState& st;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Viewport selView;
    juce::Label inHead, latHead, chanLabel, latInfo, help;
    juce::ComboBox channel;
    std::unique_ptr<Knob> gain;
    juce::ToggleButton monitor { "Monitor input through the amp" };
    juce::Slider offset;
    juce::Label offsetLabel;
    juce::Label updHead, updVersion;
    juce::ToggleButton autoUpdate { "Check for updates when RiffForge starts" };
    juce::TextButton checkNow { "CHECK NOW" };
    juce::Label communityHead, communityText;
    juce::TextButton discord { "JOIN THE DISCORD" };
public:
    std::function<void()> onCheckForUpdates;
};
