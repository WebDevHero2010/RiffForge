// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MainComponent.h"
#include "MicAccess.h"
#include "StartScreen.h"
#include "TapTempoWindow.h"

class RiffForgeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "RiffForge";
        o.filenameSuffix = ".settings";
        o.folderName = "RiffForge";
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters (o);

        engine = std::make_unique<AudioEngine>();
        engine->loadSettings (props.getUserSettings());
        window = std::make_unique<MainWindow> (*engine, props);
        const bool openedFile = openFromCommandLine (commandLine);
        const bool screenshotMode = commandLine.contains ("--screenshot=");
        for (auto arg : juce::StringArray::fromTokens (commandLine, true))
        {
            if (arg.startsWith ("--pretend-version=")) Update::versionOverride = arg.fromFirstOccurrenceOf ("=", false, false);
            if (arg == "--auto-install-update") Update::autoInstallForTesting = true;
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
        engine->openAudio();
        if (window && window->main) window->main->audioStarted (micGranted);
    }

    void snapshotTab (juce::File dir, int tab)
    {
        static const juce::StringArray names { "LAYERS", "DRUMS", "RIFF EFFECTS", "PLUGINS", "TUNER", "AUDIO SETUP" };
        if (window && tab == names.size())
        {
            // also capture the start window
            StartScreen s (window->main->recentProjects(), MainComponent::appIcon());
            s.setLookAndFeel (&window->main->getLookAndFeel());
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
                         "- Download, verify and install with one click.\n\n### Fixed\n- The AUDIO SETUP light now only shows when a device is open.";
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
            up.showProgressForTesting (0.42, "Downloading... 2.9 MB of 6.7 MB");
            save (up, "update_progress.png");
            up.setLookAndFeel (nullptr);
        }
        if (! window || tab >= names.size()) { quit(); return; }
        window->main->showTab (names[tab]);
        juce::Timer::callAfterDelay (500, [this, dir, tab]
        {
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
        window = nullptr;
        if (engine) engine->shutdown();
        engine = nullptr;
        props.closeFiles();
    }

    void systemRequestedQuit() override
    {
        if (window && window->main) window->main->requestQuit ([] { juce::JUCEApplication::quit(); });
        else quit();
    }

    void anotherInstanceStarted (const juce::String& commandLine) override { openFromCommandLine (commandLine); }

private:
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
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (RiffForgeApplication)
