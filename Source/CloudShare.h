// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// 2.4.5: Share to CloudForge (https://thecloudforge.io), the free site for listening to and remixing songs
// made in RiffForge. RiffForge does the work before uploading: the mix, turned to -14 LUFS, as OGG Vorbis,
// its waveform (peaks) for the site's player, and, if the artist wants, the .riffforge project for remixes.
//
// Signing in goes through the website ("Connect RiffForge"), the way a TV signs in to a streaming service,
// so the website's two-factor and CAPTCHA work and RiffForge never sees a password: RiffForge gets a code,
// the artist approves it on thecloudforge.io, and RiffForge collects its own key. The key can only upload
// songs and read the account's storage; it's kept in RiffForge's settings and can be disconnected on the site.
//
// The network calls block: call them from a background thread.
namespace CloudShare
{
    juce::String siteUrl();   // https://thecloudforge.io (RIFFFORGE_CLOUDFORGE_URL overrides it, for testing)
    // Not in releases yet (Marcus, 2026-12-23): Share to CloudForge only shows when RiffForge is started with
    // RIFFFORGE_CLOUDFORGE=1 in its environment, so it can be tested against the live site first.
    bool enabled();
    // 2.4.5: CloudForge's genres, in its order (the site's src/genres.ts and GET /api/genres): the Share window offers
    // only these, so songs sort cleanly. Matched without regard to case (e.g. a genre saved by an older version).
    const juce::StringArray& genres();
    juce::String matchGenre (const juce::String&);   // the list's spelling, or {} if it isn't one
    // 2.4.5: the tunings and guitars a song or riff can list (GET /api/instruments). builtIn: the copy in the app
    // (as the site had it), used until the site answers or when offline.
    struct Instruments { juce::StringArray tunings, guitars; int maxTunings = 6; };
    Instruments builtInInstruments();
    Instruments parseInstruments (const juce::var&);    // falls back to the built-in lists for anything missing
    Instruments fetchInstruments();                     // (network: call off the message thread)

    constexpr double loudnessTarget = -14.0;   // LUFS: what streaming sites, and CloudForge, play at
    constexpr int oggKbps = 160;               // about 1.2 MB a minute: a 12-minute song fits the site's 15 MB
    constexpr int peakCount = 1000;

    // The site's waveform: {"version":1,"duration":184.2,"peaks":[...]}, the loudest sample of each slice, 0..1.
    juce::String peaksJson (const juce::AudioBuffer<float>&, double sampleRate, int count = peakCount);

    // ---------------------------------------------------------------- signing in
    struct Account
    {
        juce::String key, username, displayName;
        bool connected() const { return key.isNotEmpty(); }
        juce::String shownName() const { return displayName.isNotEmpty() ? displayName + " (@" + username + ")" : "@" + username; }
    };
    Account loadAccount (juce::PropertySet&);
    void saveAccount (juce::PropertySet&, const Account&);   // an empty account forgets it

    struct Link
    {
        juce::String deviceCode, userCode, url;   // url: the connect page with the code filled in
        int intervalSec = 5, expiresSec = 600;
        juce::String error;
    };
    Link startLink (const juce::String& appName);

    enum class Poll { pending, approved, expired, failed };
    // Asks once whether the code was approved; when it was, fills `account`.
    Poll pollLink (const Link&, Account& account, juce::String& error);

    // ---------------------------------------------------------------- the account
    struct Storage { juce::int64 used = 0, limit = 0; juce::String error; bool signedOut = false; };
    Storage storage (const Account&);

    // ---------------------------------------------------------------- uploading
    struct Song
    {
        juce::String title, description, genre, key;   // key: musical key, e.g. "E minor"
        double tempoBpm = 0, durationSec = 0;
        // 2.4.5: when the project file isn't shared, its project.json (no audio, no plugin settings) so the site can
        // still show the song's details: kit, blocks, layers, FX... Sent as "project_info", only under maxProjectInfoBytes.
        juce::var projectInfo;
        bool riff = false;   // 2.4.5: one riff (CloudForge's Riffs), not a whole song: sent as "kind": "riff"
        int riffBars = 0;    // ...its bars and time signature ("7/8"), for the riff's page
        juce::String riffMeter;
        juce::StringArray tunings, guitars;   // 2.4.5: picked from instruments() (optional)
    };
    struct Files { juce::File ogg, peaks, project; };   // project: optional (an empty File leaves it out)

    // 2.4.5: what an upload sends, in plain words, for the box that has to be agreed to before every upload
    juce::String uploadSummary (bool withProject, const juce::String& who, bool fromRiffWorks = false, bool riff = false);
    // CloudForge's longest riff (the site checks it too, and its message is shown if it changes)
    constexpr double riffMaxSeconds = 60.0;

    // Body of POST /api/songs (exposed for tests)
    juce::String songJson (const Song&, juce::int64 oggBytes, juce::int64 peaksBytes, juce::int64 projectBytes);

    struct Result { bool ok = false; juce::String url, error; bool signedOut = false; };
    // Starts the song, uploads each file and publishes it. `step` hears "Uploading the mix" etc.
    Result share (const Account&, const Song&, const Files&, const std::function<void (const juce::String& step, double progress)>& step);

    // Size caps the site enforces (bytes)
    constexpr juce::int64 maxOggBytes = 15 * 1024 * 1024, maxProjectBytes = 25 * 1024 * 1024, maxPeaksBytes = 256 * 1024;
    constexpr juce::int64 maxProjectInfoBytes = 4 * 1024 * 1024 - 64 * 1024;   // (the site takes under 4 MB)
}
