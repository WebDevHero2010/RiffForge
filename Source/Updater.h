// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// Built-in updater. Asks GitHub for the latest published release, picks the download
// for this system, checks its SHA-256 against the one GitHub lists, unpacks it, and
// hands over to a small script that waits for RiffForge to quit, swaps the new
// version in and starts it again.
//
// Everything here except the UI is free of global state so the tests can drive it.
// The network and install calls block: run them on a background thread.
// =====================================================================================
namespace Update
{
    inline const char* kRepo = "WebDevHero2010/RiffForge";
    // Developer aids (--pretend-version=, --auto-install-update) for testing the whole flow.
    inline juce::String versionOverride;
    inline bool autoInstallForTesting = false;
    inline juce::String latestReleaseApi() { return juce::String ("https://api.github.com/repos/") + kRepo + "/releases/latest"; }
    inline juce::String releasesPage()     { return juce::String ("https://github.com/") + kRepo + "/releases/latest"; }

    struct Asset
    {
        juce::String name, url, sha256;   // sha256: lower-case hex, empty if GitHub didn't list one
        juce::int64 size = 0;
    };

    struct Release
    {
        bool valid = false;
        juce::String tag, version, title, notes, pageUrl;
        std::vector<Asset> assets;
    };

    // How this copy of RiffForge was installed (decides which download fits).
    enum class Kind { windowsZip, macZip, linuxAppImage, linuxZip };
    Kind currentKind();
    juce::String kindName (Kind);

    // "v1.4.0", "1.4", "RiffForge 1.4.0" -> "1.4.0" style; returns the bare dotted number.
    juce::String normaliseVersion (const juce::String& tagOrName);
    // <0 if a is older than b, 0 if equal, >0 if newer. Missing parts count as 0.
    int compareVersions (const juce::String& a, const juce::String& b);

    Release parseRelease (const juce::var& json);
    Release parseRelease (const juce::String& jsonText);
    const Asset* pickAsset (const Release&, Kind);

    // GitHub release notes are markdown; make them read well as plain text.
    juce::String plainNotes (const juce::String& markdown);

    // ---- network (blocking) -------------------------------------------------------
    // Linux uses the system's curl or wget (so the AppImage needs no bundled TLS stack);
    // macOS and Windows use the OS's own HTTPS.
    bool fetchText (const juce::String& url, juce::String& out, juce::String& error);
    // progress (bytesDone, bytesTotal or -1) -> return false to cancel.
    bool download (const juce::String& url, const juce::File& dest, juce::int64 expectedSize,
                   std::function<bool (juce::int64, juce::int64)> progress, juce::String& error,
                   int timeoutSec = 900);   // Linux only: curl/wget's overall time limit
    // Fetch and parse the latest release.
    bool checkLatest (Release& out, juce::String& error);

    // ---- verify + install ------------------------------------------------------------
    juce::String sha256Of (const juce::File&);
    bool verify (const juce::File& downloaded, const Asset&, juce::String& error);

    struct Plan
    {
        bool canInstall = false;
        juce::String reason;     // why not, in plain words (when canInstall is false)
        juce::File target;       // what gets replaced: RiffForge.app, the folder holding RiffForge.exe, the AppImage or binary
        juce::File newTarget;    // where the new version ends up (differs from target only when an AppImage is renamed)
    };
    // Works out what this copy would replace and whether we may write there.
    Plan planInstall (Kind, const Asset&, const juce::String& currentVersion);
    Plan planInstallFor (Kind, const juce::File& installed, const Asset&, const juce::String& currentVersion);

    // Unpacks the download into stagingDir. 'staged' is the new RiffForge.app, the folder
    // to copy over the install folder (Windows), or the new executable file (Linux).
    bool stage (Kind, const juce::File& downloaded, const juce::File& stagingDir, juce::File& staged, juce::String& error);

    // The swap script (sh on macOS/Linux, cmd on Windows).
    juce::String makeScript (Kind, juce::int64 waitForPid, const juce::File& staged, const Plan&, bool relaunch);
    juce::File writeScript (Kind, const juce::String& script, const juce::File& dir);
    // Starts the script detached. It waits for waitForPid to exit before touching anything.
    bool launchScript (Kind, const juce::File& script, juce::String& error);

    juce::int64 currentProcessId();
    juce::File workDir();   // temp folder for downloads/staging, cleared on the next launch
}
