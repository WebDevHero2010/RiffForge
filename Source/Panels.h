// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AmpForge.h"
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
    void updateReamp();   // the RE-AMP strip: which of this riff's layers have a dry guitar
    void updateUndo();    // UNDO and REDO: whether there's something to undo, and what
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void applyPreset (int id);
    void savePreset();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void addToneFile (bool cab, int pedal = -1, bool second = false);   // pedal >= 0: into that pedal; second: the second amp / cab
    void setForge (bool on);
public:
    void setForgeForTesting (bool on, const juce::String& select) { forgeSel = select; setForge (on); }
private:
    void printTone();
    void setHearIt (bool on);
    AppState& st;
    // RE-AMP: play a layer's dry guitar through this tone (HEAR IT), then make it the take (PRINT TONE)
    juce::ComboBox reampLayer;
    // the layer's icon beside the list (the list shows each one's too)
    struct LayerIconView : juce::Component { juce::String icon; juce::Colour ink; void paint (juce::Graphics&) override; };
    LayerIconView reampIcon;
    void showReampIcon();
    juce::TextButton hearIt { "HEAR IT" }, printBtn { "PRINT TONE" };
    juce::ToggleButton withPlugins { "+ PLUGINS" };
    juce::Label reampInfo;
    juce::Rectangle<int> reampStrip;
    bool printing = false;
    static constexpr int kAllLayers = 999;
    juce::ComboBox presets;
    juce::TextButton savePresetBtn { "SAVE" }, reloadBtn { "PREVIOUS" }, storeA { "STORE A" }, loadA { "A" }, storeB { "STORE B" }, loadB { "B" }, storeBtn { "STORE" };
    juce::TextButton toAll { "COPY TO ALL" }, browseBtn { "TONE3000" }, myTonesBtn { "MY TONES" };
    std::unique_ptr<juce::FileChooser> chooser;
    RackSettings previous, slotA, slotB;
    bool hasA = false, hasB = false;
    Skin::Texture colTex;
    juce::Viewport view;
    // the units, laid out in signal-flow sections (INPUT, PEDALS, AMP & CAB, EFFECTS) with arrows between them
    struct RackCanvas : juce::Component
    {
        struct Label { juce::Rectangle<int> area; juce::String text; };
        std::vector<Label> labels;
        std::vector<juce::Point<int>> arrows;
        void paint (juce::Graphics&) override;
    } rack;
    juce::OwnedArray<juce::Component> units;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> columnHeadings;   // the preset column's groups
    // AMP FORGE (2.4.3): the chain to arrange (AmpForge.h), and the clicked block's knobs under it
    bool forge = false;
    juce::TextButton rackView { "AMP RACK" }, forgeView { "AMP FORGE" };
    std::unique_ptr<ForgeChain> chainView;
    juce::String forgeSel = "amp";
    juce::Label forgeHint, customNote;
    juce::TextButton openForge { "OPEN AMP FORGE" }, standardOrder { "BACK TO THE STANDARD ORDER" };
    juce::TextButton undoBtn { "UNDO" }, redoBtn { "REDO" };   // the song's undo (History.h), next to the tone
    void layoutRack();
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
    // The menu of effects (+ Add plugin), at anchor; picked gets the one chosen
    void chooseEffect (juce::Component& anchor, std::function<void (const juce::PluginDescription&)> picked);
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
        // Long parts (WHOLE RIFF) show 4 bars at a time: firstBar is the page, turned with the arrows
        // in the corner (or by the playhead while it plays).
        static constexpr int barsPerPage = 4;
        int firstBar = 0;
        int barsShown() const { return juce::jmin (juce::jmax (1, st.riff().drums.bars), barsPerPage); }
        bool paged() const { return st.riff().drums.bars > barsPerPage; }
        juce::Rectangle<float> pageArrow (bool next) const { return { next ? 38.0f : 4.0f, 0.0f, 28.0f, 13.0f }; }
        void turnPage (int delta);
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
    void importInstantDrummer();
    void saveAsMine();
    void exportMidi();
    void exportSongMidi();
    void drumsFromAudio();
    void getMoreGrooves();   // the "More grooves" window (GroovePacks.h)
    void askDrumsFromAudio (const juce::File&, std::shared_ptr<juce::AudioBuffer<float>> mono, double sampleRate, double detectedBpm, double firstHit);
    void setLength (int bars);
    juce::StringArray kitIds;             // combo item id n -> kitIds[n - 1]
    std::vector<DrumPattern> shownPatterns;   // pattern combo item id n -> shownPatterns[n - 1]
    std::unique_ptr<juce::FileChooser> chooser;
    AppState& st;
    LedToggle enabled;
    juce::ComboBox style, unit, kit, length, room, partBox;   // style: SESSION; partBox: PART (DrumParts)
    void choosePart (const juce::String& part);
    juce::TextButton importBtn { "IMPORT MIDI..." }, aiBtn { "AI DRUMMER..." };
public:
    void showAiDrummer();   // the AI DRUMMER pop-up (also used for screenshots)
    std::unique_ptr<juce::Component> aiDrummerForTesting();
    void showDrumPageForTesting (int page) { grid.firstBar = juce::jmax (0, page - 1) * Grid::barsPerPage; grid.repaint(); }
private:
    juce::Slider roomLevel;
    juce::Rectangle<int> toolbar() const;   // the row above the step grid
    std::unique_ptr<Knob> variation, swing, intensity, volume;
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
    // 2.4.5: tunings, A4 calibration and a strobe (saved in the app's settings)
    juce::ComboBox tuning;
    juce::Slider a4;                  // 430..450 Hz
    juce::Label a4Label;
    juce::TextButton strobeBtn { "STROBE" };
    const Tuner::Tuning& currentTuning() const;
    std::vector<float> hist = std::vector<float> (16384, 0.0f), tmp = std::vector<float> (16384);
    juce::String note = "-", detail = "play a string";
    int octave = 0; float cents = 0; bool has = false;
    int stringIdx = -1;               // which string of the tuning is playing (-1: none, or Chromatic)
    double strobePhase = 0;           // the strobe bands' position (moves at a speed set by how far off it is)
    double lastTick = 0;
};

// ---------------------------------------------------------------- audio setup
juce::String lookOfWindow (juce::Component&);   // window size and screen scale, for the diagnostic log

// The foot switch pop-up (SETTINGS > Foot switch > SET UP...), also for screenshots
std::unique_ptr<juce::Component> makeFootSwitchBox (FootSwitch&);

class SetupPanel : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    explicit SetupPanel (AppState&);
    ~SetupPanel() override;
    void rebuild();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    // the audio device opened, closed or changed: the INPUT strip at the bottom needs its channel list too
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (st.refresh) st.refresh (R_SETUP); else rebuild();
        logDeviceSoon ("Audio device opened or changed");
    }
    // diagnostic log: the device state and what this page shows, once the device boxes have caught up
    void logDeviceSoon (const juce::String& why);
    void setDiagnostics (bool on);
    void updateDiagnostics();
    juce::Label diagHead, diagInfo;
    juce::ToggleButton diagToggle { "Diagnostic log" };
    juce::TextButton diagShow { "SHOW LOG FILE" };
    AppState& st;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Viewport selView;
    // Everything right of the device selector: it scrolls when the window is too short to show it
    // all (small screens, or Windows display scaling), rather than cutting off what's at the bottom.
    juce::Component settingsBody;
    juce::Viewport settingsView;
    static constexpr int settingsHeight = 376, settingsMinWidth = 900;   // beta 3: the whole page fits the default window
    // 2.4.4: design B. Five cards (AUDIO DEVICE, GUITAR INPUT, LATENCY, FOLDERS, APP & HELP)
    struct Card { juce::Rectangle<int> box; juce::String title, words; juce::Colour colour; };
    std::vector<Card> cards;
    LedMeter liveLevel { 1, 24 };
    juce::Label liveLabel;
    void timerCallback() override { liveLevel.push (st.meterIn); if (calWaiting && st.engine.calibrationFinished()) finishCalibration(); }
    void visibilityChanged() override { if (isVisible()) startTimerHz (25); else stopTimer(); }
    std::unique_ptr<juce::Component> cardsPainter;
    // beta 4: switching the audio device type stalls the app for a moment (the old driver closes, the new one
    // opens): this says so on top of the page, drawn before the switch starts
    BusyNote busy;
    void hookDeviceTypeBox();   // (puts the note up before JUCE's device type box switches)
    juce::Label inHead, latHead, chanLabel, latInfo, help;
    juce::ComboBox channel;
    std::unique_ptr<Knob> gain;
    juce::ToggleButton monitor { "Monitor input through the amp" };
    juce::Slider offset;
    juce::Label offsetLabel;
    // 2.4.5: latency calibration (clicks out, back in), remembered for each device
    juce::TextButton calibrate { "CALIBRATE..." }, forgetCal { "RESET TO DEFAULT" };
    bool calWaiting = false;
    void startCalibration();
    void finishCalibration();
    void loadDeviceOffset();   // the open device's calibrated offset, if it has one, into the engine
    juce::Label updHead, updVersion;
    juce::ToggleButton autoUpdate { "Check for updates when RiffForge starts" };
    juce::TextButton checkNow { "CHECK NOW" };
    juce::Label communityHead, communityText;
    juce::TextButton discord { "DISCORD" }, feedbackBtn { "FEEDBACK..." };
    // foot switch (MIDI pedals)
    juce::Label footHead, footStatus;
    juce::TextButton footSetup { "FOOT SWITCH" };
    void updateFootStatus();
    // folders: where save and export dialogs start (see Folders.h)
    juce::Label folderHead, projName, projPath, expName, expPath, recName, recPath, recNote, takName, takPath;
    juce::TextButton projChoose { "CHOOSE" }, projDefault { "RESET" }, expChoose { "CHOOSE" }, expDefault { "RESET" }, recChoose { "CHOOSE" }, recDefault { "RESET" },
                     takChoose { "CHOOSE" }, takDefault { "OFF" };
    std::unique_ptr<juce::FileChooser> folderChooser;
    void updateFolders();
    void chooseFolder (const char* key);
public:
    std::function<void()> onCheckForUpdates;
    std::function<void()> onSendFeedback;
};
