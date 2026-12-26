// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Diagnostics.h"
#include <thread>
#include <chrono>
#include "PowerThrottling.h"
#include "CompEditor.h"
#include "AiDrummerBox.h"
#include "VirtualBassist.h"
#include "MainComponent.h"
#include "FxEditor.h"
#include "CloudShare.h"
#include "ShareCloudForge.h"
#include "LookPanels.h"
#include "PluginScanner.h"
#include "SampleKit.h"
#include "MicAccess.h"
#include "StartScreen.h"
#include "TapTempoWindow.h"
#include "ToneLibrary.h"
#include "DrumPatterns.h"
#include "Tone3000.h"
#include "AppLinks.h"
#include "ToneBrowser.h"
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

// The smallest the main window can be and stay usable.
static constexpr int kMinWindowW = 1150, kMinWindowH = 720;

#if JUCE_LINUX
// The window's minimum size, for the window manager. (JUCE re-sends it on every resize, worked out
// from the frame size; some window managers answer each with another resize, and dragging the
// edges about can lock the window up. So RiffForge doesn't give JUCE the limits on Linux, and adds
// the minimum to the window's size hints itself, only when they don't have it: JUCE rewrites the
// hints when it moves or sizes the window, at startup or when maximised.) Through RiffForge's own
// X connection, with libX11 loaded at run time like JUCE does.
static void ensureLinuxMinimumSize (juce::Component& window, int w, int h)
{
    struct Hints { long flags; int x, y, width, height, min_width, min_height, max_width, max_height,
                   width_inc, height_inc; struct { int x, y; } min_aspect, max_aspect; int base_width, base_height, win_gravity; };
    using Open = void* (*) (const char*);  using Flush = int (*) (void*);
    using SetHints = void (*) (void*, unsigned long, Hints*);  using GetHints = int (*) (void*, unsigned long, Hints*, long*);
    static void* x11 = dlopen ("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    static auto open = x11 ? (Open) dlsym (x11, "XOpenDisplay") : nullptr;
    static auto flush = x11 ? (Flush) dlsym (x11, "XFlush") : nullptr;
    static auto setHints = x11 ? (SetHints) dlsym (x11, "XSetWMNormalHints") : nullptr;
    static auto getHints = x11 ? (GetHints) dlsym (x11, "XGetWMNormalHints") : nullptr;
    static void* display = open != nullptr ? open (nullptr) : nullptr;
    auto* peer = window.getPeer();
    if (display == nullptr || flush == nullptr || setHints == nullptr || getHints == nullptr || peer == nullptr) return;
    constexpr long pMinSize = 1L << 4;
    const auto handle = (unsigned long) (juce::pointer_sized_uint) peer->getNativeHandle();
    const double scale = peer->getPlatformScaleFactor();
    const int minW = juce::roundToInt (w * scale), minH = juce::roundToInt (h * scale);
    Hints hints {};
    long supplied = 0;
    if (getHints (display, handle, &hints, &supplied) == 0) hints = {};
    if ((hints.flags & pMinSize) != 0 && hints.min_width == minW && hints.min_height == minH) return;   // already there
    hints.flags |= pMinSize;
    hints.min_width = minW;
    hints.min_height = minH;
    setHints (display, handle, &hints);
    flush (display);
}
#endif


class RiffForgeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    // A test build (a pre-release, 2.4.4): "2.4.4-beta.1" (the build workflow sets it from the tag)
    const juce::String getApplicationVersion() override
    {
        const juce::String pre (RIFFFORGE_PRERELEASE);
        return juce::String (JUCE_APPLICATION_VERSION_STRING) + (pre.isNotEmpty() ? "-" + pre : juce::String());
    }
    // A plugin-scanner copy of RiffForge runs alongside the main one (see PluginScanner.h).
    // A link (riffforge://...) also starts a second copy, which hands the link to the open one (see AppLinks.h).
    bool moreThanOneInstanceAllowed() override
    {
        const auto cmd = getCommandLineParameters();
        return cmd.contains (PluginScan::processId) || AppLinks::findLink (cmd).isNotEmpty();
    }

    void initialise (const juce::String& commandLine) override
    {
        if (PluginScan::startWorkerIfAsked (commandLine)) return;   // a scanner process: no window, no audio
       #if JUCE_WINDOWS
        // 2.4.5: a program RiffForge starts (the web browser for a CloudForge page, a TONE3000 sign-in or the
        // guide) inherits RiffForge's working folder, which is the folder RiffForge.exe is in. A browser that
        // stays open then holds that folder, and it can't be deleted or replaced even after RiffForge closes.
        // Nothing in RiffForge uses relative paths, so work from the home folder instead.
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).setAsCurrentWorkingDirectory();
       #endif
        const bool fullSpeed = keepFullSpeedInBackground();
        juce::PropertiesFile::Options o;
        o.applicationName = "RiffForge";
        o.filenameSuffix = ".settings";
        o.folderName = "RiffForge";
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters (o);
        inbox = props.getUserSettings()->getFile().getParentDirectory().getChildFile ("incoming-links.txt");
        const auto link = AppLinks::findLink (commandLine);
        if (! mainLock.enter (0))
        {
            // RiffForge is already open: give it the link (or a song to open) and bow out
            if (link.isNotEmpty()) AppLinks::postToInbox (inbox, link);
            quit();
            return;
        }
        T3k::Session::get().setSettings (props.getUserSettings());
        KitLibrary::get().setRoot (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Kits"));
        ToneLibrary::get().setRoot (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Tones"));
        DrumPatterns::get().setUserFolder (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Patterns"));

        engine = std::make_unique<AudioEngine>();
        engine->loadSettings (props.getUserSettings());
        Diagnostics::restore (props.getUserSettings());
       #if JUCE_WINDOWS
        Diagnostics::log (fullSpeed ? "Windows power throttling (efficiency mode) is off for RiffForge: full speed in the background too"
                                    : "Windows power throttling couldn't be switched off: playback may drag with another window in front");
       #else
        juce::ignoreUnused (fullSpeed);
       #endif
        window = std::make_unique<MainWindow> (*engine, props);
        const bool openedFile = openFromCommandLine (commandLine);
        const bool screenshotMode = commandLine.contains ("--screenshot=");
        if (! screenshotMode)
        {
            juce::Thread::launch ([] { AppLinks::registerScheme(); });
            AppLinks::takeFromInbox (inbox);    // links left over from before are stale
            if (link.isNotEmpty()) juce::MessageManager::callAsync ([this, link] { handleLink (link); });
            linkPoller = std::make_unique<LinkPoller> (*this);
        }
        Kits::preloadInBackground();   // decode the Virtual Drummer kits while the window opens
        for (auto arg : juce::StringArray::fromTokens (commandLine, true))
        {
            arg = arg.unquoted();   // an argument with spaces arrives in quotes
            if (arg.startsWith ("--pretend-version=")) Update::versionOverride = arg.fromFirstOccurrenceOf ("=", false, false);
            if (arg == "--auto-install-update") Update::autoInstallForTesting = true;
            if (arg == "--tone-example") toneExampleForScreenshots = true;
            if (arg == "--forge") forgeForScreenshots = true;   // the AMP RACK shot in AMP FORGE, with a chain of its own
            if (arg.startsWith ("--bass=")) bassForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // writes a bass line in this style for every riff
            if (arg.startsWith ("--ai-drummer=")) aiDrummerForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // the model folder: shows the AI DRUMMER and its part
            if (arg.startsWith ("--fx-frame=")) fxFrameForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // STYLE:riff|master|both (FX FRAME)
            if (arg.startsWith ("--add-layers=")) addLayersForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();   // presses "add layer" N times
            if (arg.startsWith ("--drum-pattern=")) drumPatternForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);
            if (arg.startsWith ("--drum-room=")) drumRoomForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);
            if (arg.startsWith ("--rack-preset=")) rackPresetForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false).replace ("_", " ");   // the AMP RACK shot with a factory preset   // the AMP RACK shot plays the example NAM capture
        }
        if (! openedFile && ! screenshotMode && ! Update::autoInstallForTesting)
            juce::MessageManager::callAsync ([this] { if (window && window->main) window->main->showStartWindow(); });
        if (! screenshotMode)
            juce::MessageManager::callAsync ([this] { if (window && window->main) window->main->launchedNormally(); });

        // Ask for microphone access once (macOS), *then* open the audio device. Opening inputs
        // before the user has answered makes macOS raise a prompt for every device open.
        switch (MicAccess::status())
        {
            case MicAccess::Status::granted:
                startAudio (true);
                break;
            case MicAccess::Status::undetermined:
                MicAccess::request ([this] (bool granted) { startAudio (granted); });
                break;
            case MicAccess::Status::denied:
                startAudio (false);
                break;
        }

        // Developer aid: --screenshot=<folder> saves a PNG of every tab, then quits.
        for (auto arg : juce::StringArray::fromTokens (commandLine, true))
        {
            if (arg.startsWith ("--panels=") && window && window->main)
            {   // --panels=<0 solid|1 glass|2 frosted>[:<see-through %>]
                auto v = arg.fromFirstOccurrenceOf ("=", false, false);
                window->main->setPanelsForTesting ((Theme::PanelStyle) juce::jlimit (0, 2, v.upToFirstOccurrenceOf (":", false, false).getIntValue()),
                                                   v.containsChar (':') ? v.fromFirstOccurrenceOf (":", false, false).getIntValue() : 55);
            }
            if (arg.startsWith ("--glow=") && window && window->main)
            {
                const int n = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();
                window->main->setGlowForTesting (n > 0, n > 0 ? n : Theme::glowLevel);
            }
            if (arg.startsWith ("--theme=") && window && window->main)
            {
                const int id = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();
                for (auto s : Theme::allStyles()) if ((int) s == id) window->main->setThemeForTesting (s);
                if (arg == "--theme=modern") window->main->setThemeForTesting (Theme::Style::modernDark);
            }
            if (arg.startsWith ("--import-audio=") && window && window->main)   // an audio file or REX loop into the riff's first empty layer
                window->main->importAudioForTesting (juce::File (arg.fromFirstOccurrenceOf ("=", false, false).unquoted()));
            if (arg.startsWith ("--import-rws=") && window && window->main)   // a RiffWorks song instead of the one opened
            {
                juce::File songExport;   // (--import-export=<file>: as if chosen with "Use the song's export...")
                for (auto a2 : juce::StringArray::fromTokens (commandLine, true)) if (a2.startsWith ("--import-export=")) songExport = juce::File (a2.fromFirstOccurrenceOf ("=", false, false).unquoted());
                window->main->importRiffWorksForTesting (juce::File (arg.fromFirstOccurrenceOf ("=", false, false).unquoted()), songExport);
            }
            if (arg.startsWith ("--drum-page=") && window && window->main)   // a long drum part's page (after --riff)
            {
                const int page = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();
                juce::Timer::callAfterDelay (300, [this, page] { if (window && window->main) window->main->showDrumPageForTesting (page); });
            }
            if (arg == "--ui-probe" && window && window->main)   // developer aid: how quickly the window answers, full screen on an animated theme
                juce::Timer::callAfterDelay (2500, [this]
                {
                    struct Probe : juce::Timer
                    {
                        MainComponent* m; double t0 = 0, last = 0, worst = 0, total = 0; int n = 0, over100 = 0, frames0 = 0;
                        void timerCallback() override
                        {
                            const double now = juce::Time::getMillisecondCounterHiRes();
                            if (last > 0) { const double late = juce::jmax (0.0, now - last - 20.0); worst = juce::jmax (worst, late); total += late; ++n; if (late > 100) ++over100; }
                            last = now;
                            if (now - t0 > 15000.0)
                            {
                                stopTimer();
                                std::cerr << "PROBE window " << m->getWidth() << "x" << m->getHeight() << ": UI late by avg " << juce::String (total / juce::jmax (1, n), 1)
                                          << " ms, worst " << juce::String (worst, 0) << " ms, " << over100 << " waits over 100 ms; animation "
                                          << juce::String ((m->ambientFramesForTesting() - frames0) / 15.0, 1) << " frames/s; full frame "
                                          << juce::String (m->fullFrameMsForTesting(), 0) << " ms" << std::endl;
                                juce::JUCEApplicationBase::quit();
                            }
                        }
                    };
                    auto* m = window->main;
                    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) window->setBounds (d->userArea);
                    m->setPanelsForTesting (Theme::PanelStyle::glass, 55);
                    m->setGlowForTesting (true, 10);
                    m->setThemeForTesting (Theme::Style::gardenOfWords);
                    m->playSongForTesting();
                    static Probe probe;
                    probe.m = m; probe.t0 = juce::Time::getMillisecondCounterHiRes(); probe.frames0 = m->ambientFramesForTesting();
                    probe.startTimer (20);
                });
            if (arg.startsWith ("--theme-stress") && window && window->main)   // developer aid: switch themes fast while a song plays
                juce::Timer::callAfterDelay (2500, [this, every = juce::jmax (1, arg.fromFirstOccurrenceOf ("=", false, false).getIntValue())]
                {
                    struct Stress : juce::Timer
                    {
                        MainComponent* m; int every; int n = 0; double t0 = 0, worstGap = 0, last = 0, worstSwitch = 0, totalSwitch = 0;
                        std::vector<Theme::Style> styles = Theme::allStyles();
                        static juce::int64 rssKb()
                        {
                            juce::StringArray l; l.addLines (juce::File ("/proc/self/status").loadFileAsString());
                            for (auto& s : l) if (s.startsWith ("VmRSS:")) return s.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue();
                            return 0;
                        }
                        void timerCallback() override
                        {
                            const double now = juce::Time::getMillisecondCounterHiRes();
                            if (last > 0) worstGap = juce::jmax (worstGap, now - last - every);
                            last = now;
                            if (now - t0 > 20000.0)
                            {
                                stopTimer();
                                std::cerr << "THEME switches " << n << ", avg " << totalSwitch / juce::jmax (1, n) << " ms, worst " << worstSwitch
                                          << " ms, worst extra wait for the UI " << worstGap << " ms, playing " << m->isPlayingForTesting()
                                          << ", memory " << rssKb() / 1024 << " MB" << std::endl;
                                const double asked = juce::Time::getMillisecondCounterHiRes();
                                juce::MessageManager::callAsync ([asked]
                                {
                                    std::cerr << "THEME UI answers after " << juce::Time::getMillisecondCounterHiRes() - asked << " ms" << std::endl;
                                });
                                for (auto panels : { Theme::PanelStyle::solid, Theme::PanelStyle::glass, Theme::PanelStyle::frosted })
                                for (auto s : styles)
                                {   // one frame of each theme at this size (the average of 3)
                                    m->setPanelsForTesting (panels, 55);
                                    m->setThemeForTesting (s);
                                    m->stepAnimationForTesting (2.0f);
                                    double total = 0;
                                    for (int i = 0; i < 3; ++i)
                                    {
                                        m->stepAnimationForTesting (1.0f / 30.0f);
                                        const double a = juce::Time::getMillisecondCounterHiRes();
                                        auto img = m->createComponentSnapshot (m->getLocalBounds());
                                        total += juce::Time::getMillisecondCounterHiRes() - a;
                                    }
                                    std::cerr << "THEME frame " << (int) panels << " " << Theme::nameOf (s) << ": " << juce::String (total / 3, 1) << " ms" << std::endl;
                                }
                                return;
                            }
                            const auto s = styles[(size_t) n % styles.size()];
                            const double a = juce::Time::getMillisecondCounterHiRes();
                            m->setThemeForTesting (s);
                            const double ms = juce::Time::getMillisecondCounterHiRes() - a;
                            worstSwitch = juce::jmax (worstSwitch, ms); totalSwitch += ms;
                            if (++n % (int) styles.size() == 0)
                                std::cerr << "THEME round " << n / (int) styles.size() << ": last switch " << ms << " ms, memory " << rssKb() / 1024 << " MB" << std::endl;
                        }
                    };
                    auto* m = window->main;
                    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                        window->setBounds (d->userArea);   // full screen, where it was reported
                    std::cerr << "THEME window " << m->getWidth() << "x" << m->getHeight() << std::endl;
                    {   // time one full frame before switching
                        m->stepAnimationForTesting (1.0f);
                        const double a = juce::Time::getMillisecondCounterHiRes();
                        auto img = m->createComponentSnapshot (m->getLocalBounds());
                        std::cerr << "THEME one frame before: " << juce::Time::getMillisecondCounterHiRes() - a << " ms" << std::endl;
                    }
                    m->setPanelsForTesting (Theme::PanelStyle::glass, 55);
                    m->setGlowForTesting (true, 10);
                    m->playSongForTesting();
                    std::cerr << "THEME start: playing " << m->isPlayingForTesting() << ", memory " << Stress::rssKb() / 1024 << " MB" << std::endl;
                    static Stress stress;
                    stress.m = m; stress.every = every; stress.t0 = juce::Time::getMillisecondCounterHiRes();
                    stress.startTimer (every);
                });
            if (arg == "--resize-stress" && window && window->main)   // developer aid: lay the window out at many sizes, timing each
                juce::MessageManager::callAsync ([this]
                {
                    auto* m = window->main;
                    const int sizes[][2] = { { 1440, 900 }, { 1150, 720 }, { 900, 700 }, { 600, 600 }, { 300, 900 }, { 160, 900 }, { 100, 900 },
                                             { 60, 900 }, { 1440, 300 }, { 1440, 120 }, { 1440, 60 }, { 40, 40 }, { 10, 10 }, { 1, 1 }, { 1440, 900 } };
                    for (auto tab : { "LAYERS", "VIRTUAL DRUMMER", "VIRTUAL BASSIST", "AMP RACK", "PLUGINS", "TUNER", "SETTINGS" })
                    for (auto& s : sizes)
                    {
                        m->showTab (tab);
                        std::cerr << tab << " ";
                        const auto t0 = juce::Time::getMillisecondCounterHiRes();
                        m->setSize (s[0], s[1]);
                        juce::Image img (juce::Image::ARGB, juce::jmax (1, s[0]), juce::jmax (1, s[1]), true);
                        { juce::Graphics g (img); m->paintEntireComponent (g, false); }
                        std::cerr << "RESIZE " << s[0] << "x" << s[1] << ": " << (juce::Time::getMillisecondCounterHiRes() - t0) << " ms" << std::endl;
                    }
                    std::cerr << "RESIZE done" << std::endl;
                });
            if (arg.startsWith ("--riff=") && window && window->main)
            {
                const auto name = arg.fromFirstOccurrenceOf ("=", false, false).replace ("_", " ");
                juce::MessageManager::callAsync ([this, name] { if (window && window->main) window->main->selectRiffForTesting (name); });
            }
            if (arg == "--perf" && window && window->main)
            {   // developer aid: average time to draw one full frame of the main window
                juce::Timer::callAfterDelay (1500, [this]
                {
                    auto& m = *window->main;
                    m.stepAnimationForTesting (3.0f);
                    double total = 0, worst = 0;
                    const int frames = 60;
                    for (int i = 0; i < frames; ++i)
                    {
                        m.stepAnimationForTesting (1.0f / 30.0f);
                        const double t0 = juce::Time::getMillisecondCounterHiRes();
                        auto img = m.createComponentSnapshot (m.getLocalBounds());
                        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                        total += ms; worst = juce::jmax (worst, ms);
                    }
                    std::cout << "PERF frame avg " << juce::String (total / frames, 1) << " ms, worst " << juce::String (worst, 1) << " ms" << std::endl;
                    quit();
                });
            }
            if (arg.startsWith ("--screenshot="))
            {
                const juce::File dir (arg.fromFirstOccurrenceOf ("=", false, false).unquoted());
                juce::Timer::callAfterDelay (1500, [this, dir] { snapshotTab (dir, 0); });
            }
        }
    }

    void startAudio (bool micGranted)
    {
        if (! engine) return;
        Diagnostics::log (juce::String ("Opening audio. Microphone access: ") + (micGranted ? "allowed" : "not allowed"));
        engine->openAudio();
        if (window && window->main) window->main->audioStarted (micGranted);
    }

    void snapshotTab (juce::File dir, int tab)
    {
        static const juce::StringArray names { "LAYERS", "VIRTUAL DRUMMER", "AMP RACK", "PLUGINS", "TUNER", "SETTINGS", "VIRTUAL BASSIST" };   // (screenshot numbers kept: the bassist is tab6)
        if (window && tab == names.size())
        {
            // also capture the start window
            StartScreen s (window->main->recentProjects(), MainComponent::appIcon());
            s.setLookAndFeel (&window->main->getLookAndFeel());
            s.currentVersion = getApplicationVersion();
            s.setUpdateState (StartScreen::UpdateState::upToDate);
            {
                auto im = s.createComponentSnapshot (s.getLocalBounds());
                auto fu = dir.getChildFile ("start_uptodate.png"); fu.deleteFile();
                juce::FileOutputStream ou (fu); juce::PNGImageFormat().writeImageToStream (im, ou); ou.flush();
            }
            s.setUpdateState (StartScreen::UpdateState::available, "9.9.0");
            auto img = s.createComponentSnapshot (s.getLocalBounds());
            auto f = dir.getChildFile ("start.png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (img, out);
            out.flush();
            if (const int m = s.firstMissing(); m >= 0)
            {
                s.showMissingPromptForTesting (m);
                auto img2 = s.createComponentSnapshot (s.getLocalBounds());
                auto f2 = dir.getChildFile ("start_missing.png");
                f2.deleteFile();
                juce::FileOutputStream out2 (f2);
                juce::PNGImageFormat().writeImageToStream (img2, out2);
                out2.flush();
            }
            s.setLookAndFeel (nullptr);

            {   // the Recent Projects window (RECENTS): as it opens, with a row chosen by keyboard, and a missing file
                RecentsScreen rs (window->main->recentProjects());
                rs.setLookAndFeel (&window->main->getLookAndFeel());
                auto shot = [&] (const char* name)
                {
                    auto im = rs.createComponentSnapshot (rs.getLocalBounds());
                    auto fr = dir.getChildFile (name); fr.deleteFile();
                    juce::FileOutputStream os (fr); juce::PNGImageFormat().writeImageToStream (im, os); os.flush();
                };
                shot ("recents.png");
                if (const int m = rs.list.firstMissing(); m >= 0)
                {
                    rs.list.showMissingPromptForTesting (m);
                    shot ("recents_missing.png");
                }
                rs.setLookAndFeel (nullptr);
            }

            TapTempoPanel tp (120);
            tp.setLookAndFeel (&window->main->getLookAndFeel());
            for (int i = 0; i < 7; ++i) tp.tapForTesting (1000.0 + i * 476.2);   // ~126 BPM
            auto img3 = tp.createComponentSnapshot (tp.getLocalBounds());
            auto f3 = dir.getChildFile ("tap_tempo.png");
            f3.deleteFile();
            juce::FileOutputStream out3 (f3);
            juce::PNGImageFormat().writeImageToStream (img3, out3);
            out3.flush();
            tp.setLookAndFeel (nullptr);

            // the Software Update window, with a made-up newer release
            Update::Release fake;
            fake.valid = true; fake.tag = "v9.9.0"; fake.version = "9.9.0"; fake.title = "RiffForge 9.9.0";
            fake.notes = "## RiffForge 9.9.0\n\n### New\n- **Built-in updater.** RiffForge checks for new versions when it starts.\n"
                         "- Download, verify and install with one click.\n\n### Fixed\n- The SETTINGS light now only shows when a device is open.";
            for (auto n : { "RiffForge-9.9.0-Windows.zip", "RiffForge-9.9.0-macOS.zip", "RiffForge-9.9.0-Linux.zip", "RiffForge-9.9.0-x86_64.AppImage" })
                fake.assets.push_back ({ n, "https://example.invalid/" + juce::String (n), {}, 7000000 });
            UpdatePanel up (*props.getUserSettings(), getApplicationVersion(), fake);
            up.setLookAndFeel (&window->main->getLookAndFeel());
            auto save = [&dir] (juce::Component& c, const char* name)
            {
                auto img = c.createComponentSnapshot (c.getLocalBounds());
                auto f = dir.getChildFile (name);
                f.deleteFile();
                juce::FileOutputStream o (f);
                juce::PNGImageFormat().writeImageToStream (img, o);
                o.flush();
            };
            save (up, "update.png");
            {   // the LOOK window with each LEVELS meter style, its preview after three seconds of the test riff
                const auto style = Theme::meterStyle;
                for (int i = 0; i < 6; ++i)
                {
                    Theme::meterStyle = (Theme::MeterStyle) i;
                    LookPanels::LookPanel lp;
                    lp.setLookAndFeel (&window->main->getLookAndFeel());
                    lp.playForTesting (90);
                    save (lp, ("look_meter" + juce::String (i) + ".png").toRawUTF8());
                    lp.setLookAndFeel (nullptr);
                }
                Theme::meterStyle = style;
            }
            {
                auto pp = MainComponent::panelPickerForTesting();
                pp->setLookAndFeel (&window->main->getLookAndFeel());
                juce::Image im (juce::Image::ARGB, pp->getWidth(), pp->getHeight(), true);
                { juce::Graphics pg (im); pg.fillAll (Theme::bg); pp->paintEntireComponent (pg, false); }
                auto f4 = dir.getChildFile ("panels.png"); f4.deleteFile();
                juce::FileOutputStream o4 (f4); juce::PNGImageFormat().writeImageToStream (im, o4); o4.flush();
                pp->setLookAndFeel (nullptr);
            }
            up.showProgressForTesting (0.42, "Downloading... 2.9 MB of 6.7 MB");
            save (up, "update_progress.png");
            up.setLookAndFeel (nullptr);
            {
                // the Drum Kits window: one installed, one downloading, one not yet
                auto& lib = KitLibrary::get();
                const auto& cat = KitLibrary::catalogue();
                KitLibrary::Status a; a.state = KitLibrary::State::installed; a.bytesOnDisk = 671'000'000;
                KitLibrary::Status b; b.state = KitLibrary::State::downloading; b.progress = 0.37; b.message = "Downloading 101 MB of about 270 MB";
                lib.setStatusForTesting (cat[0].id, a);
                lib.setStatusForTesting (cat[1].id, b);
                auto km = window->main->kitManagerForTesting();
                km->setLookAndFeel (&window->main->getLookAndFeel());
                save (*km, "kits.png");
                km->setLookAndFeel (nullptr);
                km.reset();
                lib.setRoot (lib.getRoot());   // back to what's really there
            }
            if (auto* fs = window->main->stateForTesting().footSwitch)
            {
                // the foot switch pop-up
                auto box = makeFootSwitchBox (*fs);
                box->setLookAndFeel (&window->main->getLookAndFeel());
                save (*box, "foot_switch.png");
                box->setLookAndFeel (nullptr);
            }
            if (window->main->stateForTesting().riff().numLayers() > 1)
            {
                // 2.4.5: the LAYER EDITOR: the whole riff with part of a layer selected, then zoomed in with an envelope
                const auto& rf = window->main->stateForTesting().riff();
                const double bpb = rf.beatsPerBar;
                window->main->layerEditorForTesting (0, bpb, bpb * 2.5, 0, false);
                save (*window->main, "layer_editor.png");
                window->main->layerEditorForTesting (1, bpb * 1.5, bpb * 2, bpb * 2, true);
                save (*window->main, "layer_editor_zoom.png");
                // Beta 2: an envelope on the first layer, whose colour is often the theme's accent (it has to stand out)
                window->main->layerEditorForTesting (0, 0, 0, 0, true);
                save (*window->main, "layer_editor_envelope.png");
                // a layer's FX in its drawer, in the editor as on the main screen
                window->main->layerEditorForTesting (0, 0, 0, 0, false);
                window->main->editLanesForTesting().toggleDrawer (LayerDrawer::Kind::fx, 0);
                save (*window->main, "layer_editor_fx.png");
                window->main->editLanesForTesting().toggleDrawer (LayerDrawer::Kind::fx, 0);
                window->main->layerEditorForTesting (-1, 0, 0, 0, false);
                // 2.4.5: the Share to CloudForge window
                auto share = window->main->shareCloudForgeForTesting();
                save (*share, "share_cloudforge.png");
                {   // ...and the box agreed to before every upload
                    juce::AlertWindow box ("Share \"HighwayDemo\" to CloudForge?", CloudShare::uploadSummary (true, "Marcus (@marcus)"), juce::MessageBoxIconType::QuestionIcon);
                    box.addButton ("I agree, share it", 1); box.addButton ("Read the rules", 2); box.addButton ("Cancel", 0);
                    save (box, "share_cloudforge_agree.png");
                }
                if (auto* sc = dynamic_cast<ShareCloudForge*> (share.get()))
                {   // a remix: the original picked, and the picker
                    sc->showRemixForTesting (false); save (*share, "share_cloudforge_remix.png");
                    sc->showRemixForTesting (true);  save (*share, "share_cloudforge_remix_pick.png");
                    sc->showRemixForTesting (false);
                    sc->shareRiffForTesting();
                }
                save (*share, "share_cloudforge_riff.png");
                {
                    juce::AlertWindow box ("Share \"Verse\" to CloudForge Riffs?", CloudShare::uploadSummary (true, "Marcus (@marcus)", false, true, true, { "Strong language", "Alcohol or drugs" }), juce::MessageBoxIconType::QuestionIcon);
                    box.addButton ("I agree, share it", 1); box.addButton ("Read the rules", 2); box.addButton ("Cancel", 0);
                    save (box, "share_cloudforge_riff_agree.png");
                }
                {   // MIX DOWN's keys, with the CloudForge logo on its Share key
                    juce::AlertWindow box ("Mix down", "Render the song to a file.", juce::MessageBoxIconType::NoIcon);
                    box.addButton ("Export...", 1);
                    ShareCloudForge::addShareKey (box, 2);
                    box.addButton ("Cancel", 0);
                    save (box, "mixdown_share_key.png");
                }
                auto feedback = window->main->sendFeedbackForTesting();
                save (*feedback, "send_feedback.png");
            }
            if (auto summary = window->main->importSummaryForTesting())
                save (*summary, "import_summary.png");   // after --import-rws
            {
                // a punch-in range on the riff tape
                auto& st = window->main->stateForTesting();
                st.punch = { st.selRiff, 5, 7 };
                std::function<void (juce::Component&)> redraw = [&] (juce::Component& c)
                { if (dynamic_cast<RiffProgress*> (&c)) c.repaint(); for (auto* ch : c.getChildren()) redraw (*ch); };
                redraw (*window->main);
                save (*window->main, "punch.png");
                {   // the messages: a note, a note with a key, an error, the busy note with and without a bar, and a question
                    const char* names[] { "msg_note.png", "msg_undo.png", "msg_error.png", "msg_loading.png", "msg_busy.png", "msg_closing.png" };
                    for (int i = 0; i < 6; ++i) { window->main->showMessageForTesting (i); save (*window->main, names[i]); }
                    window->main->showMessageForTesting (-1);
                    std::unique_ptr<juce::AlertWindow> ask (window->main->getLookAndFeel().createAlertWindow ("Delete layer", "Delete the layer \"Lead\" and its recording in Verse?",
                                                                                                             "Delete", "Cancel", {}, juce::MessageBoxIconType::WarningIcon, 2, nullptr));
                    ask->setLookAndFeel (&window->main->getLookAndFeel());
                    save (*ask, "msg_ask.png");
                    std::unique_ptr<juce::AlertWindow> ask2 (window->main->getLookAndFeel().createAlertWindow ("Unsaved changes", "Save the changes to My Song before opening another?",
                                                                                                              "Save", "Don't save", "Cancel", juce::MessageBoxIconType::QuestionIcon, 3, nullptr));
                    ask2->setLookAndFeel (&window->main->getLookAndFeel());
                    save (*ask2, "msg_ask3.png");
                }
                st.punch = {};
            }
            {
                // COMP TAKES on the first layer, with two more takes of it (made-up variations)
                auto& st = window->main->stateForTesting();
                auto* r = st.project.findRiff (st.selRiff);
                if (r != nullptr && ! r->takes.empty() && st.project.takes.count (r->takes[0]))
                {
                    const auto src = st.project.takes[r->takes[0]];
                    std::vector<int> added;
                    for (int k = 2; k <= 3; ++k)
                    {
                        auto buf = std::make_shared<juce::AudioBuffer<float>> (src.audio->getNumChannels(), src.audio->getNumSamples());
                        const int n = buf->getNumSamples(), shift = k * 1500;
                        for (int ch = 0; ch < buf->getNumChannels(); ++ch)
                            for (int i = 0; i < n; ++i)
                                buf->setSample (ch, i, src.audio->getSample (ch, (i + shift) % n) * (k == 2 ? 0.8f : 1.15f) * (0.75f + 0.25f * std::sin (i * 0.00004f * k)));
                        const auto id = newId();
                        st.project.takes[id] = { buf, src.sampleRate, src.dry };
                        if (const int i = Project::addTakeLayer (*r, 0, k, id); i >= 0) added.push_back (i);
                    }
                    {
                        CompEditor ed (st, st.selRiff, 0);
                        ed.setLookAndFeel (&window->main->getLookAndFeel());
                        const double secs = st.project.riffSeconds (*r), bar = secs / juce::jmax (1, r->bars);
                        ed.chooseForTesting (1, bar, bar * 2);
                        if (ed.numSources() > 2) ed.chooseForTesting (2, bar * 3 + bar / 2, secs);
                        save (ed, "comp.png");
                        ed.listenForTesting (1);   // the second take on its own
                        save (ed, "comp_listen.png");
                        ed.cancelForTesting();
                        st.engine.stop();
                        ed.setLookAndFeel (nullptr);
                    }
                    {
                        // the LAYERS tab right after a loop session: the takes on muted layers, COMP on the
                        // layer, and the message with COMP and UNDO
                        for (int i : added) r->mix[(size_t) i].mute = true;
                        st.changed (R_EDITOR | R_RIFFS);
                        window->main->showTab ("LAYERS");
                        window->main->flushRefreshForTesting();   // (the lanes rebuild on the next refresh)
                        window->main->showLoopToastForTesting (0, 1 + (int) added.size());
                        save (*window->main, "comp_layers.png");
                    }
                    for (auto it = added.rbegin(); it != added.rend(); ++it) Project::removeLayer (*r, *it);
                    st.changed (R_EDITOR | R_RIFFS);
                }
            }
            {
                // the drawers under a lane: a layer's FX and PLUGINS, and RIFF FX under + ADD LAYER
                auto& st = window->main->stateForTesting();
                auto& lanes = window->main->lanesForTesting();
                if (st.riff().numLayers() > 0)
                {
                    const auto before = st.riff().mix[0].fx;
                    auto& fx = st.riff().mix[0].fx;
                    fx.mod.on = fx.delay.on = fx.reverb.on = true;
                    st.changed (R_EDITOR);
                    window->main->showTab ("LAYERS");
                    window->main->flushRefreshForTesting();
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    save (*window->main, "drawer_fx.png");
                    // 2.4.5: the new options (RiffWorks' effects): EQ cuts and moved shelves, a phaser on a triangle in time
                    fx.eq.on = true; fx.eq.lowCut = 80; fx.eq.highCut = 10000; fx.eq.low = 4; fx.eq.lowFreq = 200; fx.eq.high = -3; fx.eq.highFreq = 3000;
                    fx.mod.type = "phaser"; fx.mod.shape = "triangle"; fx.mod.sync = "1/2"; fx.reverb.type = "spring";
                    st.changed (R_EDITOR);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    save (*window->main, "drawer_fx_new.png");
                    lanes.setFxDeviceForTesting (1);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    save (*window->main, "drawer_fx_eq.png");
                    // ... and the bigger three: a 4-tap delay, a sequenced wah, the drive in 3 bands
                    fx.delay.mode = "taps"; fx.delay.taps[1].level = 45; fx.delay.taps[2].level = 30;
                    st.changed (R_EDITOR);
                    lanes.setFxDeviceForTesting (2);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    save (*window->main, "drawer_fx_taps.png");
                    fx.filter.on = fx.drive.on = true; fx.filter.mode = "sequence"; fx.drive.type = "bands"; fx.drive.bands[1].shape = "fuzz";
                    st.changed (R_EDITOR);
                    lanes.setFxDeviceForTesting (0);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, 0);
                    save (*window->main, "drawer_fx_seq.png");
                    {   // the FX box (MASTER FX) with them
                        const auto was = st.project.songFx;
                        st.project.songFx = fx;
                        FxStripEditor box (st, FxStripEditor::Kind::song, {}, -1);
                        box.setLookAndFeel (&window->main->getLookAndFeel());
                        save (box, "fxbox_new.png");
                        box.setLookAndFeel (nullptr);
                        st.project.songFx = was;
                    }
                    lanes.setFxDeviceForTesting (2);
                    lanes.toggleDrawer (LayerDrawer::Kind::plugins, 0);
                    save (*window->main, "drawer_plugins.png");
                    st.riff().fxOff = false;   // (its lane shows while it's on)
                    st.changed (R_EDITOR);
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, -1);
                    save (*window->main, "drawer_riff.png");
                    lanes.toggleDrawer (LayerDrawer::Kind::plugins, -1);   // RIFF FX's own plugins
                    save (*window->main, "drawer_riff_plugins.png");
                    lanes.toggleDrawer (LayerDrawer::Kind::plugins, -1);   // (closed again)
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, LayerDrawer::drums);
                    save (*window->main, "drawer_drums.png");
                    lanes.toggleDrawer (LayerDrawer::Kind::fx, LayerDrawer::drums);
                    st.riff().mix[0].fx = before;
                    st.changed (R_EDITOR);
                }
            }
            if (aiDrummerForScreenshots.isNotEmpty())
            {
                // the AI DRUMMER pop-up: first not installed, then installed
                auto& st = window->main->stateForTesting();
                AiDrummer::Library::setFolderForTesting (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rf_no_model"));
                {
                    AiDrummerBox box (st);
                    box.setLookAndFeel (&window->main->getLookAndFeel());
                    save (box, "ai_drummer_download.png");
                    box.setLookAndFeel (nullptr);
                }
                AiDrummer::Library::setFolderForTesting (juce::File (aiDrummerForScreenshots));
                {
                    AiDrummerBox box (st);
                    box.setLookAndFeel (&window->main->getLookAndFeel());
                    save (box, "ai_drummer.png");
                    box.setLookAndFeel (nullptr);
                }
            }
            {
                // the Tones window: your library, TONE3000's sign-in splash, and (signed in) a page of results
                auto tb = window->main->toneBrowserForTesting();
                auto* panel = dynamic_cast<ToneBrowserPanel*> (tb.get());
                tb->setSize (980, 720);
                save (*tb, "tones.png");
                panel->showTab ("t3k-trending");
                save (*tb, "tones_splash.png");
                auto canned = juce::File (juce::SystemStats::getEnvironmentVariable ("RF_T3K_CANNED", {}));
                if (canned.existsAsFile())
                {
                    T3k::User u; u.username = "riffforge_dev";
                    panel->setUserForTesting (u);
                    panel->showPageForTesting (T3k::parsePage (juce::JSON::parse (canned)), "t3k-trending");
                    save (*tb, "tones_t3k.png");
                    panel->setGridForTesting (true);
                    save (*tb, "tones_t3k_grid.png");
                    panel->setGridForTesting (false);
                }
                tb->setLookAndFeel (nullptr);
            }
        }
        if (! window || tab >= names.size()) { quit(); return; }
        juce::Desktop::getInstance().setMousePosition ({ 1, 1 });       // no hover highlights in the shots
        if (tab == 0 && bassForScreenshots.isNotEmpty())
        {
            auto& st = window->main->stateForTesting();
            for (auto& r : st.project.riffs)
            {
                Bassist::Options o; o.style = Bassist::styleFromName (bassForScreenshots); o.drums = &r.drums;
                juce::String e;
                if (auto part = Bassist::write (Bassist::listen (st.project, r, -1), r.beatsPerBar, r.bars, o, e)) r.bass = *part;
                else std::cerr << "bass: " << e << "\n";
            }
            st.changed (R_ALL);
        }
        if (tab == 0 && fxFrameForScreenshots.isNotEmpty())
        {   // FX FRAME: that style, with RIFF FX and/or MASTER FX on (a delay)
            auto& st = window->main->stateForTesting();
            Theme::frameStyle = (Theme::FrameStyle) juce::jlimit (0, 4, fxFrameForScreenshots.upToFirstOccurrenceOf (":", false, false).getIntValue());
            const auto which = fxFrameForScreenshots.fromFirstOccurrenceOf (":", false, false);
            if (which != "master") { st.riff().fx.delay.on = true; st.riff().fxOff = false; }
            if (which != "riff") st.project.songFx.delay.on = true;
            st.changed (R_ALL);
        }
        if (tab == 0 && addLayersForScreenshots > 0)
        {
            for (int i = 0; i < addLayersForScreenshots; ++i) window->main->stateForTesting().addLayer();
            addLayersForScreenshots = 0;
        }
        if (tab == 1 && aiDrummerForScreenshots.isNotEmpty())
        {
            // the Virtual Drummer with a part the AI Drummer wrote for this riff
            auto& st = window->main->stateForTesting();
            juce::String e;
            AiDrummer::Library::setFolderForTesting (juce::File (aiDrummerForScreenshots));
            if (auto m = AiDrummer::Library::model (e))
            {
                AiDrummer::Options o; o.seed = 4;
                auto& r = st.riff();
                if (auto part = AiDrummer::generate (*m, AiDrummer::listen (st.project, r, -1), r.beatsPerBar, r.bars, o, e))
                { part->intensity = r.drums.intensity; r.drums = *part; st.changed (R_ALL); }
            }
            if (e.isNotEmpty()) std::cerr << "AI Drummer: " << e << "\n";
        }
        if (tab == 1 && drumRoomForScreenshots.isNotEmpty())
        {
            window->main->stateForTesting().project.drumRoom = drumRoomForScreenshots;
            window->main->stateForTesting().changed (R_ALL);
        }
        if (tab == 1 && drumPatternForScreenshots.isNotEmpty())
            if (auto p = DrumPatterns::get().find (drumPatternForScreenshots))
            {
                p->applyTo (window->main->stateForTesting().riff().drums, window->main->stateForTesting().riff().beatsPerBar);
                window->main->stateForTesting().changed (R_ALL);
            }
        if (tab == 2 && rackPresetForScreenshots.isNotEmpty())
            for (auto& [name, rack] : factoryPresets())
                if (name == rackPresetForScreenshots)
                {
                    auto& st = window->main->stateForTesting();
                    st.riff().rack = rack;
                    st.engine.rackChanged();
                    st.changed (R_ALL);
                }
        if (tab == 2 && forgeForScreenshots)
        {
            // a boost and an overdrive into the amp, a fuzz in its loop, two cabs, delay before reverb
            auto& st = window->main->stateForTesting();
            auto& R = st.riff().rack;
            R = RackSettings();
            R.gate.on = true; R.gate.type = "tight";
            R.amp.on = true; R.amp.model = "crunch"; R.amp.gain = 6;
            R.cab.on = true; R.cab.type = "4x12";
            PedalSettings b; b.type = "boost"; b.drive = 3;
            PedalSettings o; o.type = "overdrive"; o.drive = 4;
            PedalSettings f; f.type = "fuzz"; f.drive = 6; f.on = false;
            R.addBlock ("pedal", 1, b);
            R.addBlock ("pedal", 2, o);
            R.addBlock ("pedal", R.chain().indexOf ("amp") + 1, f);
            R.removeBlock ("comp");
            R.addBlock ("cab2", R.chain().indexOf ("cab") + 1);
            R.cab2.type = "1x12";
            R.delay.on = true; R.reverb.on = true; R.reverb.type = "plate";
            R.removeBlock ("chorus");
            st.engine.rackChanged();
            window->main->setAmpForgeForTesting (true, "amp");
            st.changed (R_ALL);
        }
        if (tab == 2 && ! forgeForScreenshots) window->main->setAmpForgeForTesting (false, "amp");
        if (tab == 2 && toneExampleForScreenshots)
            if (auto nams = ToneLibrary::get().list ("nam"); ! nams.empty()) window->main->useTone (nams.front(), "amp");
        window->main->showTab (names[tab]);
        window->main->stepAnimationForTesting (tab == 0 ? 6.0f : 0.5f);
        juce::Timer::callAfterDelay (500, [this, dir, tab]
        {
            window->main->strikeForTesting();
            window->main->cleanForScreenshot();
            auto img = window->main->createComponentSnapshot (window->main->getLocalBounds());
            auto f = dir.getChildFile ("tab" + juce::String (tab) + ".png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (img, out);
            out.flush();
            snapshotTab (dir, tab + 1);
        });
    }

    void shutdown() override
    {
        // 2.4.5: a close that hangs (a plugin or audio driver that won't let go, or a DLL stuck unloading)
        // left RiffForge.exe running with no window on Windows, so its folder couldn't be deleted. Once the
        // window has gone, closing gets 15 seconds; then the process is ended. Settings are saved first.
        static std::atomic<bool> closed { false };   // (after that, the log may already be gone)
        std::thread ([]
        {
            std::this_thread::sleep_for (std::chrono::seconds (15));
            if (! closed.load()) Diagnostics::log ("Closing took over 15 seconds: RiffForge ended itself (see the steps above)");
            endProcessNow();
        }).detach();
        Diagnostics::log ("Closing RiffForge");
        props.saveIfNeeded();
        linkPoller = nullptr;
        T3k::Session::get().cancelCodeSignIn();
        KitLibrary::get().cancelAll();     // stop any kit download (leftovers are cleaned up next launch)
        KitLibrary::get().waitUntilIdle (3000);
        Diagnostics::log ("Closing: window");
        window = nullptr;
        Diagnostics::log ("Closing: audio and plugins");
        if (engine) engine->shutdown();
        engine = nullptr;
        Diagnostics::log ("Closing: TONE3000");
        T3k::Session::get().shutdown();
        props.closeFiles();
        Diagnostics::log ("Closing: done");
        closed.store (true);
    }

    void systemRequestedQuit() override
    {
        if (window && window->main) window->main->requestQuit ([] { juce::JUCEApplication::quit(); });
        else quit();
    }

    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (auto link = AppLinks::findLink (commandLine); link.isNotEmpty()) { handleLink (link); return; }
        // (a song double-clicked while RiffForge is open: it mustn't replace unsaved work without asking)
        if (openFromCommandLine (commandLine)) window->toFront (true);
    }

private:
    void handleLink (const juce::String& link)
    {
        if (T3k::Session::get().handleRedirect (link) && window != nullptr)
        {
            window->toFront (true);
            if (window->main) window->main->tone3000Returned();
        }
    }

    struct LinkPoller : juce::Timer
    {
        explicit LinkPoller (RiffForgeApplication& a) : app (a) { startTimer (400); }
        void timerCallback() override { for (auto& l : AppLinks::takeFromInbox (app.inbox)) app.handleLink (l); }
        RiffForgeApplication& app;
    };

    bool openFromCommandLine (const juce::String& cmd)
    {
        bool opened = false;
        for (auto arg : juce::StringArray::fromTokens (cmd, true))
        {
            arg = arg.unquoted();
            if ((arg.endsWithIgnoreCase (".riffforge") || arg.endsWithIgnoreCase (".rws") || arg.endsWithIgnoreCase (".rwr")) && ! arg.startsWith ("--") && window && window->main)
                if (juce::File::isAbsolutePath (arg)) { window->main->openFileAsking (juce::File (arg)); opened = true; }
        }
        return opened;
    }

    struct MainWindow : public juce::DocumentWindow
    {
        MainWindow (AudioEngine& e, juce::ApplicationProperties& p)
            : DocumentWindow ("RiffForge", Theme::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setIcon (MainComponent::appIcon());
            main = new MainComponent (e, p);
            main->onTitleChanged = [this] (const juce::String& t) { setName (t); };
            setContentOwned (main, true);
            setResizable (true, true);
           #if ! JUCE_LINUX
            setResizeLimits (kMinWindowW, kMinWindowH, 10000, 10000);
           #endif
            centreWithSize (juce::jmin (1440, getParentMonitorArea().getWidth() - 40), juce::jmin (900, getParentMonitorArea().getHeight() - 60));
            setVisible (true);
           #if JUCE_LINUX
            ensureLinuxMinimumSize (*this, kMinWindowW, kMinWindowH);
           #endif
            main->grabKeyboardFocus();
        }
        // If the window is made smaller than RiffForge's minimum anyway (a window manager that
        // ignores it), the layout stays at the minimum and the window shows part of it, rather
        // than squashing everything into something unusable.
        void resized() override
        {
            DocumentWindow::resized();
           #if JUCE_LINUX
            if (! minimumPending)   // (after JUCE has rewritten the hints, if it's the one resizing)
            {
                minimumPending = true;
                juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainWindow> (this)]
                {
                    if (sp == nullptr) return;
                    sp->minimumPending = false;
                    ensureLinuxMinimumSize (*sp, kMinWindowW, kMinWindowH);
                });
            }
           #endif
            if (main != nullptr && (main->getWidth() < kMinWindowW || main->getHeight() < kMinWindowH))
                main->setSize (juce::jmax (main->getWidth(), kMinWindowW), juce::jmax (main->getHeight(), kMinWindowH));
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* main = nullptr;
        bool minimumPending = false;
    };

    juce::ApplicationProperties props;
    juce::InterProcessLock mainLock { "RiffForge-main-window" };
    juce::File inbox;
    std::unique_ptr<LinkPoller> linkPoller;
    bool toneExampleForScreenshots = false, forgeForScreenshots = false;
    int addLayersForScreenshots = 0;
    juce::String fxFrameForScreenshots;
    juce::String aiDrummerForScreenshots, bassForScreenshots;
    juce::String drumPatternForScreenshots, drumRoomForScreenshots, rackPresetForScreenshots;
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (RiffForgeApplication)
