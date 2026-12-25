// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "Http.h"

// 2.4.5: Share to CloudForge (https://thecloudforge.io), the free site for listening to and remixing songs
// made in RiffForge. RiffForge does the work before uploading: the mix, turned to -14 LUFS, as OGG Vorbis,
// its waveform (peaks) for the site's player, and, if the artist wants, the .riffforge project for remixes.
//
// Signing in goes through the website ("Connect RiffForge"), the way a TV signs in to a streaming service,
// so the website's two-factor and CAPTCHA work and RiffForge never sees a password: RiffForge gets a code,
// the artist approves it on thecloudforge.io, and RiffForge collects its own key. The key can only upload
// songs and read the account's storage. It's kept in the system's password store (SecretStore; RiffForge's settings if
// there is none), swapped for a new one every month or so, and cancelled on the site by Disconnect. A key that isn't
// used for 90 days stops working.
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

    // 2.4.5: a render ends with 2 seconds for echoes and reverb to fade out: cuts what's silent of them (under -60 dB),
    // so the site's player doesn't run on after the music
    void trimSilentEnd (juce::AudioBuffer<float>&, double sampleRate);
    // The site's waveform: {"version":1,"duration":184.2,"peaks":[...]}, the loudest sample of each slice, 0..1.
    juce::String peaksJson (const juce::AudioBuffer<float>&, double sampleRate, int count = peakCount);

    // ---------------------------------------------------------------- signing in
    struct Account
    {
        juce::String key, username, displayName;
        juce::int64 keyTimeMs = 0;   // when this key was made (0: not known, so it's due for renewal)
        bool connected() const { return key.isNotEmpty(); }
        juce::String shownName() const { return displayName.isNotEmpty() ? displayName + " (@" + username + ")" : "@" + username; }
    };
    Account loadAccount (juce::PropertySet&);
    void saveAccount (juce::PropertySet&, const Account&);   // an empty account forgets it
    // Forgets a key the site said is no longer good, unless another copy of RiffForge has saved a newer one since.
    void forgetAccount (juce::PropertySet&, const juce::String& badKey);

    // 2.4.5: swaps a key older than 30 days for a new one. The old one keeps working until the new one is first used,
    // so save it before using it. No change if it isn't due, or the site can't be reached.
    bool renewalDue (const Account&, juce::int64 nowMs);
    struct Renewal { bool changed = false, signedOut = false; Account account; };
    Renewal renewKey (const Account&);
    bool cancelKey (const Account&);   // Disconnect: the key stops working on the site. false: the site couldn't be reached

    struct Link
    {
        juce::String deviceCode, userCode, url;   // url: the connect page with the code filled in
        int intervalSec = 5, expiresSec = 600;
        juce::String error;
    };
    // 2.4.5: what the site calls this RiffForge in Settings and in its emails: "RiffForge 2.4.5 on Windows 11"
    juce::String appName();
    juce::var linkRequest (const juce::String& computerName);   // (with this computer's name, which can be changed on the site)
    Link startLink();

    enum class Poll { pending, approved, expired, failed };
    // Asks once whether the code was approved; when it was, fills `account`.
    Poll pollLink (const Link&, Account& account, juce::String& error);

    // ---------------------------------------------------------------- the account
    struct Storage { juce::int64 used = 0, limit = 0; bool allowRemixes = true;   // allowRemixes: the artist's own switch on the site, for all their songs
                     juce::String error; bool signedOut = false; };
    Storage storage (const Account&);

    // ---------------------------------------------------------------- remixes
    // 2.4.5: a song on CloudForge that this artist's song can be a remix of. The site leaves out songs and artists with
    // remixing off.
    struct RemixSource { juce::String id, title, artist, username, info; bool isExplicit = false;
                         juce::String shownName() const { return title.quoted() + " by " + artist; } };
    struct RemixSearch { std::vector<RemixSource> songs; juce::String error; };
    RemixSearch parseRemixSources (const juce::var&);
    RemixSearch findRemixSources (const Account&, const juce::String& text, bool onlyFavorites);   // words, or a song's link
    std::optional<RemixSource> findRemixSource (const Account&, const juce::String& sharedId);     // the song a downloaded project is from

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
        bool allowRemix = false;   // 2.4.5: "Allow remixing": the project is shared too, and others may share remixes
        juce::StringArray tunings, guitars;   // 2.4.5: picked from instruments() (optional)
        bool explicitSong = false;            // 2.4.5: strong language or a sensitive topic: people are asked before it plays
        juce::StringArray explicitTopics;     // ...which (names from explicitTopicNames(), optional)
        juce::String remixOf;                 // 2.4.5: the CloudForge song it's a remix of (RemixSource::id)
        juce::String sharedId;                // 2.4.5: the id in the shared project (Project::sharedId)
    };
    struct Files { juce::File ogg, peaks, project; };   // project: optional (an empty File leaves it out)

    // 2.4.5: what an upload sends, in plain words, for the box that has to be agreed to before every upload
    juce::String uploadSummary (bool withProject, const juce::String& who, bool fromRiffWorks = false, bool riff = false,
                                bool explicitSong = false, const juce::StringArray& explicitTopics = {}, const RemixSource& remixOf = {});
    // What can make a song explicit, as shown on CloudForge
    const juce::StringArray& explicitTopicNames();
    // CloudForge's longest riff (the site checks it too, and its message is shown if it changes)
    constexpr double riffMaxSeconds = 60.0;

    // Body of POST /api/songs (exposed for tests)
    juce::String songJson (const Song&, juce::int64 oggBytes, juce::int64 peaksBytes, juce::int64 projectBytes);

    struct Result { bool ok = false; juce::String url, error; bool signedOut = false; };
    // Starts the song, uploads each file and publishes it. `step` hears "Uploading the mix" etc.
    // `stop` is asked before each step and while files are sent: true gives up, and nothing is published.
    // 2.4.5: each file carries its SHA-256 (the site checks what it stored), a file that fails on the way is sent
    // again (up to 3 more times), a failed or cancelled share removes its unfinished draft on the site at once (so
    // its space comes back), and a publish whose answer was lost is asked again: "already published" counts as shared.
    Result share (const Account&, const Song&, const Files&, const std::function<void (const juce::String& step, double progress)>& step,
                  const std::function<bool()>& stop = {});

    // (exposed for tests) the file's SHA-256 as lowercase hex; whether a failed file is worth sending again
    // (no answer, the site busy or erroring, or the file changed on the way); whether the site says it's already up
    juce::String sha256Hex (const juce::File&);
    bool worthRetrying (const Http::Response&);
    bool alreadyPublished (const Http::Response&);
    constexpr int fileRetries = 3;

    // Size caps the site enforces (bytes)
    constexpr juce::int64 maxOggBytes = 15 * 1024 * 1024, maxProjectBytes = 25 * 1024 * 1024, maxPeaksBytes = 256 * 1024;
    constexpr juce::int64 maxProjectInfoBytes = 4 * 1024 * 1024 - 64 * 1024;   // (the site takes under 4 MB)
}
