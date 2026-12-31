// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "RiffWorks.h"
#include "Panels.h"
#include "BassPanel.h"
#include "Lanes.h"
#include "SongViews.h"
#include "UpdateWindow.h"
#include "Ambient.h"
#include "FxFrame.h"
#include "KitLibrary.h"
#include "Encoders.h"
#include "StartScreen.h"
#include "ToneLibrary.h"

// Guitar-shaped monitor button for the bottom strip.
class MonitorButton : public juce::Button
{
public:
    MonitorButton() : juce::Button ("monitor") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// UNDO and REDO: a key like the others, with an arrow that turns back (or on) in place of its name.
class TurnButton : public juce::TextButton
{
public:
    explicit TurnButton (bool forward) : juce::TextButton (forward ? "REDO" : "UNDO"), redo (forward) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool redo;
};

class MainComponent : public juce::Component, public juce::DragAndDropContainer, public juce::FileDragAndDropTarget, private juce::Timer, private juce::AsyncUpdater
{
public:
    MainComponent (AudioEngine&, juce::ApplicationProperties&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void openFile (const juce::File&);
    void openFileNow (const juce::File&);   // (openFile, after its "opening a big song" note is up)
    void openFileAsking (const juce::File&);    // asks first when there are unsaved changes
    // Songs and RiffWorks songs dropped on the window open (after asking about unsaved changes).
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void requestQuit (std::function<void()> quit);
    void showTab (const juce::String& name);
    void setThemeForTesting (Theme::Style s) { applyTheme (s, false); }
    void setGlowForTesting (bool on, int level) { setGlow (on, level, false); }
    void setPanelsForTesting (Theme::PanelStyle p, int amount) { setPanelStyle (p, amount, false); }
    static std::unique_ptr<juce::Component> panelPickerForTesting();
    void stepAnimationForTesting (float seconds) { ambient.warmUp (seconds); repaint(); }
    void playSongForTesting() { playSong (0); }
    LanesComponent& lanesForTesting() { return lanes; }
    LanesComponent& editLanesForTesting() { return editLanes(); }   // (the LAYER EDITOR's while it's open)
    double fullFrameMsForTesting() const { return fullFrameMs; }
    int ambientFramesForTesting() const { return ambientFrames; }
    bool isPlayingForTesting() { return engine.isPlaying(); }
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
    // At launch, and from RECENTS. Later on, its choices ask about unsaved changes first, and NEW
    // starts a new song (at launch, one's already open).
    void showStartWindow (bool atLaunch = true);
    void showRecentsWindow();                       // the RECENTS button
    static juce::String loopMessage (int takes, const juce::String& layer, const juce::String& riff, bool canComp);
    void showLoopToastForTesting (int layer, int takes);
    // which: 0 a note, 1 a note with UNDO, 2 an error, 3 the busy note with a bar, 4 the busy note without, else none of them
    void showMessageForTesting (int which);
    void flushRefreshForTesting() { handleUpdateNowIfNeeded(); }
    // 2.4.5: the LAYER EDITOR, open on a layer with part of it selected and zoomed (closed again with -1)
    void layerEditorForTesting (int layer, double from, double to, double zoomBeats, bool envelope);
    RecentsScreen* recentsScreen() const;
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
    void runExport (const juce::File& target, int what, int fmt, bool stems, bool dryStems = false, bool drumMidi = false, double targetLufs = 0,
                    Export::Ending ending = Export::Ending::exactLength);
    // A RiffWorks song (.rws) as a new song, or (asRiffs) to pick riffs from, like IMPORT.
    void importRiffWorks (const juce::File&, bool asRiffs, const juce::File& songExport = {},
                          std::vector<juce::File> riffsTogether = {}, const juce::String& togetherName = {});   // several .rwr as one song
    void chooseSongExport (const juce::File& songFile);
    // Every RiffWorks song in a folder (and its subfolders), saved as RiffForge songs in the
    // projects folder's "From RiffWorks".
    void cmdImportRiffWorksFolder();
    void cmdOpenRiffWorksSong();
    void importRiffWorksFolder (const juce::File& folder);
    // More than one RiffWorks file at once (picked, dropped or in a folder): asks how .rwr riffs come in (2.4.2)
    void importRiffWorksFiles (juce::Array<juce::File> files, const juce::File& folder);
    void askHowToImportRiffs (const juce::StringArray& riffFiles, const juce::String& songName, bool opens, int songsToo, std::function<void (bool together)> then);
    void importRiffWorksBatch (std::vector<std::vector<juce::File>> groups, std::vector<juce::String> names, const juce::File& logFolder);
    void showImportNotes (std::shared_ptr<const RiffWorks::Import>, const juce::File& songFile);
    void cancelImport();
public:
    // Screenshots: a RiffWorks song imported straight away, and the window shown after an import.
    bool importRiffWorksForTesting (const juce::File&, const juce::File& songExport = {});
    void importAudioForTesting (const juce::File& f) { if (st.importAudio) st.importAudio (f, -1); }
    void showDrumPageForTesting (int page) { if (drumPanel) drumPanel->showDrumPageForTesting (page); }
    std::unique_ptr<juce::Component> importSummaryForTesting();
private:
    std::shared_ptr<const RiffWorks::Import> lastImportForTesting;
    bool importing = false;
    void loadProject (Project&& p, const juce::File& f, bool recovering = false, std::function<void()> after = {});   // (after: once it's in; the song before's plugins close first)
    void loadProjectNow (Project&& p, const juce::File& f, bool recovering);
    void createRiff();
    void deleteRiff();
    void duplicateRiff();

    void playRiff();
    void toggleRecord();
    void stepRiff (int delta);                   // next / previous riff in the riff bank
    void footAction (FootSwitch::Action);
    std::unique_ptr<FootSwitch> footSwitch;
    void toggleInput();
    void selectRiff (const juce::String& id);
    void playSong (int fromBlock);
    int currentBlock() const;
    void setBpm (double bpm);
    void setUnit (int unit);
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
    juce::TooltipWindow tooltips { nullptr, 700 };   // (2.4.5: a window of its own, so the main window redrawing under it, as it does while playing, can't make it flicker)

    // ---- SONG section
    RoundButton bRewind { RoundButton::rewind }, bSongStop { RoundButton::stop, Theme::lcd }, bSongPlay { RoundButton::play }, bForward { RoundButton::forward };
    // 2.4.5: REF, the reference track: click for A/B (or to load one), right-click for its menu
    struct RefKey : juce::TextButton
    {
        using juce::TextButton::TextButton;
        bool popup = false;   // the last click was a right-click
        void clicked (const juce::ModifierKeys& m) override { popup = m.isPopupMenu(); }
    };
    RefKey bRef { "REF" };
    double refLufs = 0, mixLufs = 0;   // measured (0: not yet)
    bool refLoaded = false;
    int refGen = 0;                    // which load / measure is current
    void chooseReference();
    void loadReference (const juce::String& path, bool turnOn);
    void toggleReference();
    void showReferenceMenu();
    void measureMixLoudness();
    void applyReferenceGain();
    bool referenceMatched() const;
    juce::TextButton bNew { "NEW" }, bRecents { "RECENTS" }, bOpen { "OPEN" }, bSave { "SAVE" }, bSaveAs { "SAVE AS..." }, bMix { "MIX DOWN" }, bHelp { "HELP / SUPPORT" };   // 2.4.4: HELP / SUPPORT where SONG FX was (MASTER FX took its job)
    SongTimeline timeline { st };
    std::unique_ptr<Knob> masterKnob;
    VUMeter vuL { "L" }, vuR { "R" };

    // ---- RIFFS section
    juce::TextButton bImport { "IMPORT" }, bCreate { "CREATE" }, bDelete { "DELETE" }, bExportRiff { "EXPORT" }, bDuplicate { "DUPLICATE" }, bSortRiffs { "SORT" };
    RiffGrid grid { st };
    juce::Slider gridScroll;
    juce::TextButton bRiffUp, bRiffDown;   // 2.4.4: LOOK > RIFF SCROLLING > Arrows: a page at a time
    juce::Label riffPage;
    void updateRiffPager();

    // ---- RIFF RECORDER section
    RoundButton rStop { RoundButton::stop, Theme::lcd }, rPlay { RoundButton::play }, rRec { RoundButton::record, Theme::rec };
    juce::TextEditor riffName;
    LcdNumber tempo { 40, 300, 1, [] (double v) { return Project::bpmText (v); }, 0.01, 0.1 }, length { 1, 32, 1 }, signature { 1, 16, 1, [] (double v) { return juce::String ((int) v); } };
    // 2.4.5: RIFF GAIN in dB (Riff::gain), the whole riff louder or softer without changing its mix
    LcdNumber riffGain { Riff::minGainDb, Riff::maxGainDb, 0.5, [] (double v) { return (v > 0.04 ? "+" : "") + juce::String (v, 1) + " dB"; }, 0.1, 0.1 };
    juce::ComboBox leadIn, armSel, takesSel;
    // 2.4.5: the bottom number of the time signature: 0, 1, 2 = /4, /8, /16
    LcdNumber sigUnit { 0, 2, 1, [] (double v) { return "/" + juce::String (4 << juce::jlimit (0, 2, (int) v)); } };
    // loop recording: the layers this session made
    struct LoopSession { juce::String riffId, takeName; std::vector<juce::String> newLayers; bool mute = true; } loopSession;
    void loopTake (const juce::String& riffId, int track, int pass, const juce::String& takeId);
    struct PendingPunch { juce::String riffId; juce::int64 from = 0, to = 0; } pendingPunch;   // samples
    void punchIn (const juce::String& riffId, int track, const juce::String& passId, const juce::String& old);
    juce::String lastLanesRiff;
    // the song's play/pause: where it paused (segment, samples into it) and the song it was then
    struct SongPause { int seg = -1; juce::int64 samples = 0; std::vector<juce::String> segs; } songPaused;
    double pausedAt = 0;   // song seconds, for the playhead
    // The playhead to a point in the song (2.4.5): playing, the song plays on from there once the mouse
    // is let go; stopped, the song's PLAY starts there
    void seekSong (double seconds, bool done);
    void toggleSongPause();
    void writeAiParts (bool drums, bool bass, std::function<void()> then = {});   // AI Drummer / Virtual Bassist for every riff
    void showLayer (int layer);   // scroll LAYERS to show it
    // crash recovery (Recovery.h): a copy of unsaved work every minute, and the offer to restore one
    juce::ThreadPool recoveryPool { 1 };
    std::atomic<bool> autosaving { false };
    int autosaveTicks = 0, autosavedChange = -1;
    bool wasRecording = false;
    bool recoveryAsked = false;      // (no copies until the offer at launch is answered)
    bool recoveryOffered = false;
    void autosaveTick();
    void offerRecovery (std::function<void (bool recovered)> then);   // the riff the LAYERS list last showed
    void loopFinished (const juce::String& riffId, int track, int takes);
    juce::TextButton tMetro { "METRONOME" }, tTap { "TAP TEMPO" };
    juce::TextButton tLoopMute { "MUTE" };   // next to TAKES (LOOP): mute the extra takes, or hear them; works while recording
    void setLoopMute (bool mute);
    juce::TextEditor notes;
    RiffProgress progress { st };
    juce::OwnedArray<juce::TextButton> tabButtons;
    std::vector<juce::Component*> tabPanels;
    int currentTab = 0;
    juce::Viewport lanesView;
    void sizeLanes();
    LanesComponent lanes { st };
    std::unique_ptr<class LayerEditor> layerEditor;   // 2.4.5: open over the main screen (right-click a layer)
    void openLayerEditor (int layer);
    void closeLayerEditor();
    LanesComponent& editLanes();   // the lanes the edit keys act on: the editor's while it's open
    std::unique_ptr<AmpPanel> ampPanel;
    std::unique_ptr<PluginPanel> pluginPanel;
    std::unique_ptr<DrumPanel> drumPanel;
    std::unique_ptr<BassPanel> bassPanel;
    std::unique_ptr<TunerPanel> tunerPanel;
    std::unique_ptr<SetupPanel> setupPanel;
    juce::Slider laneScroll;
    juce::TextButton bDeleteAll { "DELETE ALL" }, bUnsoloAll { "UNSOLO ALL" }, bMixToAll { "MIX TO ALL RIFFS" };
    // ---- undo and redo (History.h), at the bottom of the same column
    TurnButton bUndo { false }, bRedo { true };
    juce::TextButton bHistory { "HISTORY" };
    void undo (bool redo);
    void showHistory();                              // every step, to go straight to one
    void restore (const History::Step&, const juce::String& message);
    void applyPlugins (const History::State&, const juce::String& message);   // the plugins a state lists: loaded, let go, in order
    void parkDrumPlugin();                           // before it's unloaded: keeps its settings for undo
    void historyTick();                              // makes the steps, between edits
    bool historyBusy() const { return engine.isRecording() || st.history.held(); }
    void sayWithUndo (const juce::String& message, const juce::String& action = {}, std::function<void()> fn = {}, int showForMs = 0);
    struct UndoToast { int message = 0, step = 0; } undoToast;   // the message with an UNDO button, and the step it's for (0: not made yet)
    juce::String historyShown;                       // what the buttons were last set to

    // ---- INPUT / MONITOR strip
    juce::TextButton bInput { "INPUT" };
    juce::ComboBox inChannel;
    LedMeter inMeter { 1, 14 };
    MonitorButton bMonitor;
    std::unique_ptr<Knob> clickKnob, inGainKnob;
    LedMeter levels { 2, 18 };
    LoadMeter loadMeter;
    // the heads-up when the audio struggles (timerCallback)
    float loadSmooth = 0.0f;
    int highLoadTicks = 0, lastXruns = -1;
    double lastLoadWarnMs = -1.0e9;
    void watchLoad();
    int tooltipTicks = 0;
    juce::ComboBox themeSel;
    juce::TextButton bPanels;
    Ambient ambient;
    double lastFrameMs = 0;
    // Animated backgrounds repaint the whole window. At full screen on a slower computer one frame can take
    // longer than the 33 ms between frames, and the window then has no time left for clicks. So the animation
    // waits at least as long as the last full frame took before the next step (see timerCallback).
    double paintStartMs = 0, fullFrameMs = 0;
    int ambientFrames = 0;
    bool wasInFront = true;

    // With the diagnostic log on: notes when mouse events reach the window seconds after they happened
    // (the window keeps drawing, but clicks queue up somewhere between the mouse and RiffForge).
    struct InputLagWatch : juce::MouseListener
    {
        MainComponent& owner;
        bool late = false;
        double worstMs = 0, lateSinceMs = 0;
        explicit InputLagWatch (MainComponent& o) : owner (o) {}
        void check (const juce::MouseEvent&);
        void mouseMove (const juce::MouseEvent& e) override { check (e); }
        void mouseDown (const juce::MouseEvent& e) override { check (e); }
        void mouseDrag (const juce::MouseEvent& e) override { check (e); }
    };
    InputLagWatch inputLag { *this };
    void refreshAmbient();
    void setPanelStyle (Theme::PanelStyle, int seeThrough, bool save = true);
    void showPanelPicker();
    juce::TextButton glowToggle;               // 2.4.4: ON / OFF, above...
    juce::TextButton bGlowScene;               // ...the scene and intensity ("NEON · 6"), which opens GLOW: STAGE SCENES
    LcdNumber glowLevel { 1, 10, 1 };          // (not shown since 2.4.4: the intensity is in the scenes window)
    juce::TextButton bLook;                    // 2.4.4: LOOK ("OG · SOLID"): theme, panels, corners and the riff bank
    FxButton bFx4All { "MASTER FX" };             // 2.4.4: the song's FX, beside the tabs
    FxButton bRiffFx { "RIFF FX" };               // the shown riff's RIFF FX on or off (its lane shows while it's on)
    void showGlowPanel();
    void showLookPanel();
    void lookChanged (bool save = true);       // corners or the riff bank changed
    void updateHeaderButtons();
    void setGlow (bool on, int level, bool save = true);
    void styleEditors();   // the riff name's and notes' font, for the theme
    void updateTabLights();
    void repaintGlowAreas();
    FxFrame::Frame fxFrameNow();
    void paintFxFrame (juce::Graphics&);
    void repaintFxFrame();
    FxFrame::Edge frameEdge;
    juce::Rectangle<int> frameEdgeFor;
    bool frameShown = false;
    void paintGlow (juce::Graphics&);

    // layout + decoration
    juce::Rectangle<int> songArea, riffsArea, recArea, ioArea, rail1, rail2, transportBox, fileBox, timelineBox, gridBox, contentBox,
                         progressBox, leftPanelA, leftPanelB, notesBox, ventBox, brandBox, songLabel, riffsLabel, recLabel, ioLabel, monLabel;
    Brand::Icon brandIcon;
    std::vector<Engraving> engravings;
    Skin::Texture songTex, recTex, riffsTex, ioTex;

    Toast toast;
    juce::RecentlyOpenedFilesList recent;
    juce::Component::SafePointer<juce::DialogWindow> startWindow, recentsWindow, tapWindow, updateWindow, shareWindow, feedbackWindow;
    void showSendFeedback();      // 2.4.5: the ? menu and SETTINGS > APP & HELP
    void showShareCloudForge();   // 2.4.5
public:
    std::unique_ptr<juce::Component> shareCloudForgeForTesting();
    std::unique_ptr<juce::Component> sendFeedbackForTesting();
private:
    void showUpdateWindow (const Update::Release* found);
public:
    void showToneBrowser (const juce::String& tab);
    AppState& stateForTesting() { return st; }
    void setAmpForgeForTesting (bool on, const juce::String& select);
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
    // beta 4: the audio device going away under the app (Windows' Spatial sound, a driver reset, a cable):
    // say so and open it again instead of leaving the song silent or crashing
    KitWatcher deviceWatcher;
    juce::String lastDeviceName;
    bool reopeningDevice = false;
    // 2.4.6: the last device setup that really ran, and whether we're waiting for that device to come back (unplugged)
    juce::AudioDeviceManager::AudioDeviceSetup lastGoodSetup;
    juce::String lastGoodType;
    bool waitingForDevice = false;
    double lastReopenTry = 0;
    void tryDeviceBack();
    void deviceRetry (int left);
    void deviceLost (const juce::String& why);
    BusyNote busyNote;   // beta 4: opening a big song
    bool pluginNote = false;   // ...and it's showing that the lanes' plugins are loading (AudioEngine::onLayerPluginLoad)
    // while a question is up (an alert window), what's behind it is dimmed
    struct QuestionDim : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black.withAlpha (0.45f)); } } questionDim;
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
    // 2.4.5: takes follow a riff's tempo (TakeStretch.h). A tempo change waits a moment (the tempo is often
    // dragged or nudged several times), then the riff's takes are stretched in the background.
    std::map<juce::String, double> stretchFrom;   // by riff: the tempo its takes are at, while a stretch is waiting
    int stretchGen = 0;
    std::set<juce::String> stretching;            // riffs being stretched now (a newer change waits for it)
    void scheduleStretch (const juce::String& riffId, double oldBpm);
    void runStretch (const juce::String& riffId);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
