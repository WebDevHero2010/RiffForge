// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MainComponent.h"
#include "MicAccess.h"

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
        openFromCommandLine (commandLine);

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
            if (arg == "--theme=modern" && window && window->main) window->main->setThemeForTesting (Theme::Style::modernDark);
            else if (arg == "--theme=og" && window && window->main) window->main->setThemeForTesting (Theme::Style::og);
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
    void openFromCommandLine (const juce::String& cmd)
    {
        for (auto arg : juce::StringArray::fromTokens (cmd, true))
        {
            arg = arg.unquoted();
            if (arg.endsWithIgnoreCase (".riffforge") && ! arg.startsWith ("--") && window && window->main)
                if (juce::File::isAbsolutePath (arg)) window->main->openFile (juce::File (arg));
        }
    }

    struct MainWindow : public juce::DocumentWindow
    {
        MainWindow (AudioEngine& e, juce::ApplicationProperties& p)
            : DocumentWindow ("RiffForge", Theme::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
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
