// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "Panels.h"
#include "BassPanel.h"
#include "Lanes.h"
#include "SongViews.h"
#include "UpdateWindow.h"
#include "Ambient.h"
#include "KitLibrary.h"
#include "StartScreen.h"
#include "ToneLibrary.h"

// Guitar-shaped monitor button for the bottom strip.
class MonitorButton : public juce::Button
{
public:
    MonitorButton() : juce::Button ("monitor") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

class MainComponent : public juce::Component, public juce::DragAndDropContainer, private juce::Timer, private juce::AsyncUpdater
{
public:
    MainComponent (AudioEngine&, juce::ApplicationProperties&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void openFile (const juce::File&);
    void requestQuit (std::function<void()> quit);
    void showTab (const juce::String& name);
    void setThemeForTesting (Theme::Style s) { applyTheme (s, false); }
    void setGlowForTesting (bool on, int level) { setGlow (on, level, false); }
    void setPanelsForTesting (Theme::PanelStyle p, int amount) { setPanelStyle (p, amount, false); }
    static std::unique_ptr<juce::Component> panelPickerForTesting();
    void stepAnimationForTesting (float seconds) { ambient.warmUp (seconds); repaint(); }
    void strikeForTesting() { ambient.strikeForTesting(); }
    // Screenshots: no tooltips or toasts in the way, and a chosen riff selected.
    void cleanForScreenshot()
    {
        tooltips.setMillisecondsBeforeTipAppears (1000000); tooltips.hideTip(); toast.setVisible (false);
        // hover-only buttons (a layer's "Clear") that the parked mouse pointer may have revealed
        std::function<void (juce::Component&)> hide = [&hide] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::TextButton*> (ch); b != nullptr && b->getButtonText() == "Clear") b->setVisible (false);
                hide (*ch);
            }
        };
        hide (*this);
    }
    void selectRiffForTesting (const juce::String& name)
    {
        for (auto& r : st.project.riffs) if (r.name == name && st.selectRiff) { st.selectRiff (r.id); return; }
    }
    void audioStarted (bool micGranted);
    void showStartWindow();
    void launchedNormally();                       // after startup: post-update message + automatic update check
    void checkForUpdates (bool manual);
    juce::StringArray recentProjects() const { return recent.getAllFilenames(); }
    static juce::Image appIcon();
    std::function<void (const juce::String&)> onTitleChanged;

private:
    void timerCallback() override;
    void handleAsyncUpdate() override;
    void refresh (int flags) { pendingFlags |= flags; triggerAsyncUpdate(); }
    void applyRefresh (int flags);
    void updateTitle();

    // commands
    void confirmDiscard (std::function<void()> then);
    void cmdNew();
    void cmdOpen();
    void cmdSave (bool saveAs);
    void saveTo (const juce::File&);
    void cmdShareRiff();
    void cmdImport();
    void showImport (std::shared_ptr<Project> src);
    void cmdExport();
    void runExport (const juce::File& target, int what, int fmt, bool stems);
    void loadProject (Project&& p, const juce::File& f);
    void createRiff();
    void deleteRiff();
    void duplicateRiff();

    void playRiff();
    void toggleRecord();
    void toggleInput();
    void selectRiff (const juce::String& id);
    void playSong (int fromBlock);
    int currentBlock() const;
    void setBpm (int bpm);
    void setMeter (int beatsPerBar);
    void showTapTempo();
    void applyTheme (Theme::Style s, bool save = true);
    juce::File projectsFolder() const;

    struct Engraving { juce::Rectangle<int> r; juce::String text; float size; bool light; juce::Justification just; };
    void engraving (juce::Rectangle<int> r, const juce::String& t, float size = 12.0f, bool light = false, juce::Justification j = juce::Justification::centredLeft)
    { engravings.push_back ({ r, t, size, light, j }); }

    AudioEngine& engine;
    RFLook look;
    AppState st;
    juce::TooltipWindow tooltips { this, 700 };

    // ---- SONG section
    RoundButton bRewind { RoundButton::rewind }, bSongStop { RoundButton::stop, Theme::lcd }, bSongPlay { RoundButton::play }, bForward { RoundButton::forward };
    juce::TextButton bNew { "NEW" }, bOpen { "OPEN" }, bSave { "SAVE" }, bSaveAs { "SAVE AS..." }, bMix { "MIX DOWN" };
    SongTimeline timeline { st };
    std::unique_ptr<Knob> masterKnob;
    VUMeter vuL { "L" }, vuR { "R" };

    // ---- RIFFS section
    juce::TextButton bImport { "IMPORT" }, bCreate { "CREATE" }, bDelete { "DELETE" }, bExportRiff { "EXPORT" }, bDuplicate { "DUPLICATE" };
    RiffGrid grid { st };
    juce::Slider gridScroll;

    // ---- RIFF RECORDER section
    RoundButton rStop { RoundButton::stop, Theme::lcd }, rPlay { RoundButton::play }, rRec { RoundButton::record, Theme::rec };
    juce::TextEditor riffName;
    LcdNumber tempo { 40, 300, 1 }, length { 1, 32, 1 }, signature { 2, 7, 1, [] (double v) { return juce::String ((int) v) + " / 4"; } };
    juce::ComboBox leadIn, armSel;
    juce::TextButton tMetro { "METRONOME" }, tTap { "TAP TEMPO" };
    juce::TextEditor notes;
    RiffProgress progress { st };
    juce::OwnedArray<juce::TextButton> tabButtons;
    std::vector<juce::Component*> tabPanels;
    int currentTab = 0;
    juce::Viewport lanesView;
    void sizeLanes();
    LanesComponent lanes { st };
    std::unique_ptr<AmpPanel> ampPanel;
    std::unique_ptr<PluginPanel> pluginPanel;
    std::unique_ptr<DrumPanel> drumPanel;
    std::unique_ptr<BassPanel> bassPanel;
    std::unique_ptr<TunerPanel> tunerPanel;
    std::unique_ptr<SetupPanel> setupPanel;
    juce::Slider laneScroll;
    juce::TextButton bDeleteAll { "DELETE ALL" }, bUnsoloAll { "UNSOLO ALL" }, bMixToAll { "MIX TO ALL RIFFS" };

    // ---- INPUT / MONITOR strip
    juce::TextButton bInput { "INPUT" };
    juce::ComboBox inChannel;
    LedMeter inMeter { 1, 14 };
    MonitorButton bMonitor;
    std::unique_ptr<Knob> clickKnob, inGainKnob;
    LedMeter levels { 2, 18 };
    juce::ComboBox themeSel;
    juce::TextButton bPanels;
    Ambient ambient;
    double lastFrameMs = 0;
    void refreshAmbient();
    void setPanelStyle (Theme::PanelStyle, int seeThrough, bool save = true);
    void showPanelPicker();
    LedToggle glowToggle;
    LcdNumber glowLevel { 1, 10, 1 };
    void setGlow (bool on, int level, bool save = true);
    void updateTabLights();
    void repaintGlowAreas();
    void paintGlow (juce::Graphics&);

    // layout + decoration
    juce::Rectangle<int> songArea, riffsArea, recArea, ioArea, rail1, rail2, transportBox, fileBox, timelineBox, gridBox, contentBox,
                         progressBox, leftPanelA, leftPanelB, notesBox, ventBox, brandBox, songLabel, riffsLabel, recLabel, ioLabel, monLabel;
    std::vector<Engraving> engravings;
    Skin::Texture songTex, recTex, riffsTex, ioTex;

    Toast toast;
    juce::RecentlyOpenedFilesList recent;
    juce::Component::SafePointer<juce::DialogWindow> startWindow, tapWindow, updateWindow;
    void showUpdateWindow (const Update::Release* found);
public:
    void showToneBrowser (const juce::String& tab);
    AppState& stateForTesting() { return st; }
    void tone3000Returned();                       // a riffforge://tone3000 link came back from the browser
    std::unique_ptr<juce::Component> toneBrowserForTesting();
    void useTone (const ToneInfo&, const juce::String& slot);   // "amp" or "cab", in the riff that's showing
    void showKitManager();
    void chooseDrumPlugin();
    std::unique_ptr<juce::Component> kitManagerForTesting();
private:
    juce::Component::SafePointer<juce::DialogWindow> kitWindow, toneWindow;
    void warnAboutMissingTones();
    // Watches kit downloads: a toast when one finishes, and the engine reloads when the song's kit arrives.
    struct KitWatcher : juce::ChangeListener
    {
        std::function<void()> fn;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (fn) fn(); }
    } kitWatcher;
    std::map<juce::String, KitLibrary::State> kitStates;
    void installUpdate (const juce::File& script, const juce::String& version);
    // Launch-time update check: its result is shown on the start window's update button
    // (or as a toast when there's no start window).
    void startUpdateCheck (bool fromButton);
    void showUpdateStateOnStartScreen();
    StartScreen* startScreen() const;
    int updateCheckState = 0;          // StartScreen::UpdateState as int
    std::unique_ptr<Update::Release> latestRelease;
    void addRecent (const juce::File&);
    void saveRecent();
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::Component> dialogContent;
    int pendingFlags = 0;

    bool exporting = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
