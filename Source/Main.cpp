// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Translate.h"
#include "Diagnostics.h"
#include "CompEditor.h"
#include "AiDrummerBox.h"
#include "VirtualBassist.h"
#include "MainComponent.h"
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

class RiffForgeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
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
        // the interface's language, before any window is made (empty: the computer's, if RiffForge has it)
        Tr::set (props.getUserSettings()->getValue ("language"));
        T3k::Session::get().setSettings (props.getUserSettings());
        KitLibrary::get().setRoot (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Kits"));
        ToneLibrary::get().setRoot (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Tones"));
        DrumPatterns::get().setUserFolder (props.getUserSettings()->getFile().getParentDirectory().getChildFile ("Patterns"));

        engine = std::make_unique<AudioEngine>();
        engine->loadSettings (props.getUserSettings());
        Diagnostics::restore (props.getUserSettings());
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
            if (arg.startsWith ("--bass=")) bassForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // writes a bass line in this style for every riff
            if (arg.startsWith ("--ai-drummer=")) aiDrummerForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // the model folder: shows the AI DRUMMER and its part
            if (arg.startsWith ("--add-layers=")) addLayersForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();   // presses "add layer" N times
            if (arg.startsWith ("--drum-pattern=")) drumPatternForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);
            if (arg.startsWith ("--drum-room=")) drumRoomForScreenshots = arg.fromFirstOccurrenceOf ("=", false, false);   // the AMP RACK shot plays the example NAM capture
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
            if (arg.startsWith ("--import-rws=") && window && window->main)   // a RiffWorks song instead of the one opened
                window->main->importRiffWorksForTesting (juce::File (arg.fromFirstOccurrenceOf ("=", false, false).unquoted()));
            if (arg.startsWith ("--drum-page=") && window && window->main)   // a long drum part's page (after --riff)
            {
                const int page = arg.fromFirstOccurrenceOf ("=", false, false).getIntValue();
                juce::Timer::callAfterDelay (300, [this, page] { if (window && window->main) window->main->showDrumPageForTesting (page); });
            }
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
                        if (const int i = st.project.addTakeLayer (*r, 0, k, id); i >= 0) added.push_back (i);
                    }
                    {
                        CompEditor ed (st, st.selRiff, 0);
                        ed.setLookAndFeel (&window->main->getLookAndFeel());
                        const double secs = st.project.riffSeconds (*r), bar = secs / juce::jmax (1, r->bars);
                        ed.chooseForTesting (1, bar, bar * 2);
                        if (ed.numSources() > 2) ed.chooseForTesting (2, bar * 3 + bar / 2, secs);
                        save (ed, "comp.png");
                        ed.cancelForTesting();
                        ed.setLookAndFeel (nullptr);
                    }
                    for (auto it = added.rbegin(); it != added.rend(); ++it) st.project.removeTrack (*it);
                    st.changed (R_EDITOR | R_RIFFS);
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
        linkPoller = nullptr;
        T3k::Session::get().cancelCodeSignIn();
        KitLibrary::get().cancelAll();     // stop any kit download (leftovers are cleaned up next launch)
        KitLibrary::get().waitUntilIdle (3000);
        window = nullptr;
        if (engine) engine->shutdown();
        engine = nullptr;
        T3k::Session::get().shutdown();
        props.closeFiles();
    }

    void systemRequestedQuit() override
    {
        if (window && window->main) window->main->requestQuit ([] { juce::JUCEApplication::quit(); });
        else quit();
    }

    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (auto link = AppLinks::findLink (commandLine); link.isNotEmpty()) { handleLink (link); return; }
        openFromCommandLine (commandLine);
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
            if (arg.endsWithIgnoreCase (".riffforge") && ! arg.startsWith ("--") && window && window->main)
                if (juce::File::isAbsolutePath (arg)) { window->main->openFile (juce::File (arg)); opened = true; }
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
            setResizeLimits (1150, 720, 10000, 10000);
            centreWithSize (juce::jmin (1440, getParentMonitorArea().getWidth() - 40), juce::jmin (900, getParentMonitorArea().getHeight() - 60));
            setVisible (true);
            main->grabKeyboardFocus();
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* main = nullptr;
    };

    juce::ApplicationProperties props;
    juce::InterProcessLock mainLock { "RiffForge-main-window" };
    juce::File inbox;
    std::unique_ptr<LinkPoller> linkPoller;
    bool toneExampleForScreenshots = false;
    int addLayersForScreenshots = 0;
    juce::String aiDrummerForScreenshots, bassForScreenshots;
    juce::String drumPatternForScreenshots, drumRoomForScreenshots;
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (RiffForgeApplication)
