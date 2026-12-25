// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "CloudShare.h"
#include "Http.h"
#include "SecretStore.h"
#include "Encoders.h"

namespace CloudShare
{
juce::String siteUrl()
{
    const auto over = juce::SystemStats::getEnvironmentVariable ("RIFFFORGE_CLOUDFORGE_URL", {}).trim();
    return over.startsWith ("https://") ? over.trimCharactersAtEnd ("/") : juce::String ("https://thecloudforge.io");
}

bool enabled()
{
    return juce::SystemStats::getEnvironmentVariable ("RIFFFORGE_CLOUDFORGE", {}).trim() == "1";
}

void trimSilentEnd (juce::AudioBuffer<float>& b, double sr)
{   // (a little room after the last echo; none after the music when nothing rings on)
    const int n = b.getNumSamples(), musicEnds = juce::jmax (0, n - (int) (2.0 * sr));
    int last = Export::soundEnds (b, sr, 0.0);
    if (last > musicEnds) last = juce::jmin (n, last + (int) (0.05 * sr));
    if (last < n && last > 0) b.setSize (b.getNumChannels(), last, true);
}

juce::String peaksJson (const juce::AudioBuffer<float>& b, double sr, int count)
{
    const int n = b.getNumSamples();
    count = juce::jmax (1, count);
    juce::String out;
    out << "{\"version\":1,\"duration\":" << juce::String (sr > 0 ? n / sr : 0.0, 2) << ",\"peaks\":[";
    for (int i = 0; i < count; ++i)
    {
        const int from = (int) ((juce::int64) n * i / count), to = (int) ((juce::int64) n * (i + 1) / count);
        float peak = 0;
        for (int ch = 0; ch < b.getNumChannels() && to > from; ++ch) peak = juce::jmax (peak, b.getMagnitude (ch, from, to - from));
        if (i) out << ",";
        out << juce::String (juce::jlimit (0.0f, 1.0f, peak), 3);
    }
    out << "]}";
    return out;
}

// ---------------------------------------------------------------- signing in
static const char* const secretName = "cloudForgeKey";
static juce::String keyInMemory;   // (so the system's store is asked once, not every time the window redraws)

static void saveKey (juce::PropertySet& s, const juce::String& key)
{
    const bool stored = SecretStore::store().write (secretName, key.toStdString());
    if (stored) { s.setValue ("cloudForgeKeyStored", true); s.removeValue ("cloudForgeKey"); keyInMemory = key; return; }
    s.setValue ("cloudForgeKey", key);   // (no password store on this computer)
    s.removeValue ("cloudForgeKeyStored");
}

Account loadAccount (juce::PropertySet& s)
{
    Account a { s.getValue ("cloudForgeKey"), s.getValue ("cloudForgeUser"), s.getValue ("cloudForgeName"),
                s.getValue ("cloudForgeKeyTime", "0").getLargeIntValue() };
    if (a.key.isNotEmpty()) saveKey (s, a.key);   // (from before 2.4.5 Beta 4, or there was no store then: move it if there is one now)
    else if (s.getBoolValue ("cloudForgeKeyStored"))
    {
        if (keyInMemory.isEmpty()) keyInMemory = SecretStore::store().read (secretName);
        a.key = keyInMemory;
    }
    return a;
}

void saveAccount (juce::PropertySet& s, const Account& a)
{
    if (! a.connected())
    {
        if (s.getBoolValue ("cloudForgeKeyStored")) SecretStore::store().remove (secretName);
        keyInMemory.clear();
        for (auto* k : { "cloudForgeKey", "cloudForgeKeyStored", "cloudForgeKeyTime", "cloudForgeUser", "cloudForgeName" }) s.removeValue (k);
        return;
    }
    saveKey (s, a.key);
    s.setValue ("cloudForgeUser", a.username);
    s.setValue ("cloudForgeName", a.displayName);
    s.setValue ("cloudForgeKeyTime", juce::String (a.keyTimeMs));
}

void forgetAccount (juce::PropertySet& s, const juce::String& badKey)
{
    if (s.getBoolValue ("cloudForgeKeyStored"))
        if (const juce::String now = SecretStore::store().read (secretName); now.isNotEmpty() && now != badKey) { keyInMemory = now; return; }
    saveAccount (s, {});
}

static juce::String str (const juce::var& v, const char* k) { return v.getProperty (k, {}).toString(); }

// The site's own words when it refused, or a plain one.
const juce::StringArray& genres()
{
    static const juce::StringArray g { "Rock", "Hard Rock", "Classic Rock", "Alternative", "Indie", "Grunge", "Punk", "Pop Punk", "Post-Rock",
        "Metal", "Heavy Metal", "Thrash Metal", "Death Metal", "Black Metal", "Doom Metal", "Power Metal", "Progressive Metal", "Metalcore",
        "Deathcore", "Djent", "Nu Metal", "Stoner Rock", "Progressive Rock", "Pop", "Funk", "Disco", "Blues", "Jazz", "Fusion", "Country",
        "Folk", "Acoustic", "Classical", "Ambient", "Electronic", "Industrial", "Synthwave", "Hip Hop", "R&B", "Soul", "Reggae", "Ska",
        "Gospel", "Latin", "Surf", "Rockabilly", "Shoegaze", "Emo", "Instrumental", "Experimental", "Other" };
    return g;
}

Instruments builtInInstruments()
{
    Instruments i;
    i.tunings = { "E Standard", "Eb Standard", "D Standard", "C# Standard", "C Standard", "B Standard", "A Standard", "Drop D", "Drop C#",
                  "Drop C", "Drop B", "Drop A#", "Drop A", "Drop G", "Double Drop D", "DADGAD", "Open D", "Open E", "Open G", "Open C",
                  "7-string Standard (B)", "7-string Drop A", "8-string Standard (F#)", "8-string Drop E", "Bass Standard (EADG)", "Bass Drop D",
                  "5-string Bass Standard (BEADG)", "Other" };
    i.guitars = { "Acoustic", "Electric 6 String", "Electric 7 String", "Electric 8 String", "Bass 4 String", "Bass 5 String" };
    return i;
}

Instruments parseInstruments (const juce::var& v)
{
    auto i = builtInInstruments();
    auto list = [] (const juce::var& a, juce::StringArray& out)
    {
        juce::StringArray got;
        if (auto* arr = a.getArray()) for (auto& x : *arr) if (x.isString() && x.toString().trim().isNotEmpty()) got.add (x.toString().trim().substring (0, 60));
        if (! got.isEmpty()) out = got;
    };
    list (v["tunings"], i.tunings);
    list (v["guitars"], i.guitars);
    if (const int m = (int) v.getProperty ("max_tunings", 0); m > 0) i.maxTunings = juce::jlimit (1, 20, m);
    return i;
}

Instruments fetchInstruments()
{
    const auto r = Http::send ("GET", siteUrl() + "/api/instruments", { "Accept: application/json" }, {}, 10, 256 * 1024);
    return r.status == 200 ? parseInstruments (r.json()) : builtInInstruments();
}

juce::String matchGenre (const juce::String& s)
{
    for (auto& g : genres()) if (g.equalsIgnoreCase (s.trim())) return g;
    return {};
}

static juce::String errorOf (const Http::Response& r, const juce::String& fallback)
{
    if (r.status == 0) return r.error.isNotEmpty() ? r.error : "Couldn't reach CloudForge. Are you online?";
    const auto said = str (r.json(), "error");
    return said.isNotEmpty() ? said : fallback + " (" + juce::String (r.status) + ")";
}

static const juce::StringArray jsonHeaders { "Content-Type: application/json", "Accept: application/json" };

juce::String appName()
{
    const auto type = juce::SystemStats::getOperatingSystemType();
    const juce::String os = (type & juce::SystemStats::Windows) != 0 ? "Windows" : (type & juce::SystemStats::MacOSX) != 0 ? "macOS" : "Linux";
    // "Windows 11", "Mac OSX 15.7.1" (a version that isn't just numbers is left out)
    const auto version = juce::SystemStats::getOperatingSystemName().fromLastOccurrenceOf (" ", false, false);
    const bool numbers = version.containsOnly ("0123456789.") && version.isNotEmpty() && os != "Linux";
    return "RiffForge " + juce::String (ProjectInfo::versionString) + " on " + os + (numbers ? " " + version : juce::String());
}

juce::var linkRequest (const juce::String& computerName)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("app", appName());
    if (computerName.trim().isNotEmpty()) o->setProperty ("device", computerName.trim().substring (0, 63));
    return juce::var (o);
}

Link startLink()
{
    Link l;
    const auto r = Http::send ("POST", siteUrl() + "/api/app/link", jsonHeaders, juce::JSON::toString (linkRequest (juce::SystemStats::getComputerName()), true), 20, 64 * 1024);
    const auto j = r.json();
    if (r.status != 200 || str (j, "device_code").isEmpty()) { l.error = errorOf (r, "CloudForge couldn't start signing in"); return l; }
    l.deviceCode = str (j, "device_code");
    l.userCode = str (j, "user_code");
    l.url = str (j, "verification_url_complete");
    l.intervalSec = juce::jlimit (2, 30, (int) j.getProperty ("interval", 5));
    l.expiresSec = juce::jlimit (60, 3600, (int) j.getProperty ("expires_in", 600));
    if (! l.url.startsWith (siteUrl())) l.url = siteUrl() + "/connect.html?code=" + juce::URL::addEscapeChars (l.userCode, true);
    return l;
}

Poll pollLink (const Link& l, Account& account, juce::String& error)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("device_code", l.deviceCode);
    const auto r = Http::send ("POST", siteUrl() + "/api/app/token", jsonHeaders, juce::JSON::toString (juce::var (o), true), 20, 64 * 1024);
    const auto j = r.json();
    if (r.status == 200 && str (j, "access_token").startsWith ("rfk_"))
    {
        const auto user = j.getProperty ("user", {});
        account = { str (j, "access_token"), str (user, "username"), str (user, "display_name"), juce::Time::currentTimeMillis() };
        return Poll::approved;
    }
    const auto code = str (j, "error");
    if (code == "authorization_pending") return Poll::pending;
    if (code == "expired_token") return Poll::expired;
    if (r.status == 0) return Poll::pending;   // (a blip in the connection: ask again next time)
    error = errorOf (r, "CloudForge couldn't finish signing in");
    return Poll::failed;
}

static juce::StringArray authHeaders (const Account& a, bool json = true)
{
    juce::StringArray h { "Authorization: Bearer " + a.key, "Accept: application/json" };
    if (json) h.add ("Content-Type: application/json");
    return h;
}

bool renewalDue (const Account& a, juce::int64 now)
{
    constexpr juce::int64 day = 24 * 60 * 60 * 1000;
    return a.connected() && (now - a.keyTimeMs > 30 * day || a.keyTimeMs - now > day);   // (or the clock was wrong when it was made)
}

Renewal renewKey (const Account& a)
{
    Renewal n;
    n.account = a;
    if (! renewalDue (a, juce::Time::currentTimeMillis())) return n;
    const auto r = Http::send ("POST", siteUrl() + "/api/app/key/renew", authHeaders (a), "{}", 20, 64 * 1024);
    if (r.status == 401) { n.signedOut = true; return n; }
    const auto key = str (r.json(), "access_token");
    if (r.status != 200 || ! key.startsWith ("rfk_")) return n;
    n.account.key = key;
    n.account.keyTimeMs = juce::Time::currentTimeMillis();
    n.changed = true;
    return n;
}

bool cancelKey (const Account& a)
{
    return Http::send ("DELETE", siteUrl() + "/api/app/key", authHeaders (a, false), {}, 15, 64 * 1024).status == 200;
}

Storage storage (const Account& a)
{
    Storage s;
    const auto r = Http::send ("GET", siteUrl() + "/api/me", authHeaders (a, false), {}, 20, 4 * 1024 * 1024);
    if (r.status == 401) { s.signedOut = true; s.error = errorOf (r, "Signed out"); return s; }
    if (r.status != 200) { s.error = errorOf (r, "Couldn't read your CloudForge account"); return s; }
    const auto j = r.json();
    s.used = (juce::int64) j.getProperty ("profile", {}).getProperty ("storage_used", 0);
    s.allowRemixes = (bool) j.getProperty ("profile", {}).getProperty ("allow_remixes", true);
    s.limit = (juce::int64) j.getProperty ("limits", {}).getProperty ("max_user_bytes", 0);
    return s;
}

// ---------------------------------------------------------------- remixes
RemixSearch parseRemixSources (const juce::var& v)
{
    RemixSearch out;
    if (auto* a = v.getProperty ("songs", {}).getArray())
        for (auto& s : *a)
        {
            RemixSource r { str (s, "id"), str (s, "title"), str (s, "artist"), str (s, "username"), {}, (bool) s.getProperty ("explicit", false) };
            if (r.id.isEmpty() || r.title.isEmpty()) continue;
            const int plays = (int) s.getProperty ("play_count", 0);
            juce::StringArray info { str (s, "kind") == "riff" ? "Riff" : "", str (s, "genre"), juce::String (plays) + (plays == 1 ? " listen" : " listens") };
            info.removeEmptyStrings();
            r.info = info.joinIntoString (juce::String::fromUTF8 (" \u00b7 "));
            out.songs.push_back (r);
        }
    return out;
}

static RemixSearch askRemixSources (const Account& a, const juce::String& query)
{
    const auto r = Http::send ("GET", siteUrl() + "/api/remix-sources?" + query, authHeaders (a, false), {}, 15, 256 * 1024);
    if (r.status == 200) return parseRemixSources (r.json());
    RemixSearch out;
    out.error = errorOf (r, "CloudForge couldn't search");
    return out;
}

RemixSearch findRemixSources (const Account& a, const juce::String& text, bool onlyFavorites)
{
    return askRemixSources (a, "q=" + juce::URL::addEscapeChars (text.trim(), true) + (onlyFavorites ? "&favorites=1" : ""));
}

std::optional<RemixSource> findRemixSource (const Account& a, const juce::String& sharedId)
{
    if (sharedId.isEmpty()) return {};
    const auto found = askRemixSources (a, "share=" + juce::URL::addEscapeChars (sharedId, true));
    return found.songs.empty() ? std::nullopt : std::optional<RemixSource> (found.songs.front());
}

// ---------------------------------------------------------------- uploading
const juce::StringArray& explicitTopicNames()
{
    static const juce::StringArray names { "Strong language", "Alcohol or drugs", "Violence", "Sexual references", "Suicide or self-harm", "Other sensitive topic" };
    return names;
}

// ...and what the site calls them, in the same order
static const juce::StringArray& explicitTopicIds()
{
    static const juce::StringArray ids { "language", "drugs", "violence", "sexual", "self_harm", "other" };
    return ids;
}

juce::String uploadSummary (bool withProject, const juce::String& who, bool fromRiffWorks, bool riff, bool explicitSong, const juce::StringArray& explicitTopics,
                            const RemixSource& remixOf)
{
    const juce::String it = riff ? "riff" : "song";
    juce::String t;
    t << "This goes on thecloudforge.io, public to everyone, under " << (who.isNotEmpty() ? who : juce::String ("your account"))
      << ". People who follow you can be told about it.\n\nWhat's sent:\n"
      << (riff ? "  - This riff, played once and mixed down (OGG at -14 LUFS), and its waveform, in CloudForge's Riffs\n"
               : "  - The whole song, mixed down (OGG at -14 LUFS), and its waveform\n")
      << "  - The title, genre, tunings and guitars you picked, and what you wrote about it\n"
      << (remixOf.id.isNotEmpty() ? "  - That it's a remix of " + remixOf.shownName() + ": both pages link to each other, and " + remixOf.artist + " can be told about it\n"
                                  : juce::String())
      << (explicitSong ? "  - That it's explicit" + (explicitTopics.isEmpty() ? juce::String() : " (" + explicitTopics.joinIntoString (", ") + ")")
                             + ": it gets a badge, and people are asked before it plays\n"
                       : juce::String())
      << (riff ? "  - The riff's details: tempo, time signature, length, layers, effects, drum kit and bass, "
               : "  - The song's details: tempo, length, riffs, blocks, layers, effects, drum kit and bass, ")
      << "which plugins and amp/pedal tones it uses (with TONE3000 credits), and the RiffForge version\n";
    if (fromRiffWorks)
        t << "  - That it was imported from RiffWorks, with its import report card: the grade, each riff's tempo, time signature, "
             "layers, drums and effects, and the import notes (not the RiffWorks file's name)\n";
    if (withProject)
        t << (riff ? "  - Because you allow remixing: the riff as a RiffForge project, with its recordings and plugin settings, so anyone can download it and remix it (not the rest of the song)\n"
                   : "  - Because you allow remixing: the RiffForge project, with every recording in the song and its plugin settings, so anyone can download it and remix it\n");
    else
        t << "\nRemixing is off: your separate recordings and plugin settings are not uploaded, and there's no project to download.\n";
    t << "\nBy sharing, you confirm that:\n"
         "  - you have the right to share everything in this " << it << " (your playing, any samples, loops or covers)\n";
    if (! explicitSong)
        t << "  - it has no strong language or sensitive topics. If it does, press Cancel and tick Explicit\n";
    t << "  - it follows the CloudForge rules (thecloudforge.io/rules)\n\n"
         "You can delete it on the site at any time." << (withProject ? " Copies people have already downloaded stay with them." : "");
    return t;
}

juce::String songJson (const Song& s, juce::int64 oggBytes, juce::int64 peaksBytes, juce::int64 projectBytes)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("title", s.title.trim().substring (0, 120));
    if (s.description.trim().isNotEmpty()) o->setProperty ("description", s.description.trim().substring (0, 2000));
    if (s.genre.trim().isNotEmpty()) o->setProperty ("genre", s.genre.trim().substring (0, 40));
    if (s.key.trim().isNotEmpty()) o->setProperty ("musical_key", s.key.trim().substring (0, 12));
    if (s.tempoBpm > 0) o->setProperty ("tempo_bpm", std::round (s.tempoBpm * 100.0) / 100.0);
    if (s.durationSec > 0) o->setProperty ("duration_seconds", std::round (s.durationSec * 10.0) / 10.0);
    auto* f = new juce::DynamicObject();
    f->setProperty ("ogg", oggBytes);
    f->setProperty ("peaks", peaksBytes);
    if (projectBytes > 0) f->setProperty ("project", projectBytes);
    o->setProperty ("allow_remix", s.allowRemix && projectBytes > 0);
    o->setProperty ("files", juce::var (f));
    auto names = [] (const juce::StringArray& a, int most)
    {
        juce::Array<juce::var> out;
        for (auto& x : a) if (x.trim().isNotEmpty() && out.size() < most) out.add (x.trim().substring (0, 60));
        return out;
    };
    if (! s.tunings.isEmpty()) o->setProperty ("tunings", names (s.tunings, 20));
    if (! s.guitars.isEmpty()) o->setProperty ("guitars", names (s.guitars, 20));
    if (s.remixOf.isNotEmpty()) o->setProperty ("remix_of", s.remixOf);
    if (s.sharedId.isNotEmpty() && projectBytes > 0) o->setProperty ("share_id", s.sharedId);
    if (s.explicitSong)
    {
        o->setProperty ("explicit", true);
        juce::Array<juce::var> topics;
        for (int i = 0; i < explicitTopicNames().size(); ++i)
            if (s.explicitTopics.contains (explicitTopicNames()[i])) topics.add (explicitTopicIds()[i]);
        if (! topics.isEmpty()) o->setProperty ("explicit_topics", topics);
    }
    if (s.riff)
    {
        o->setProperty ("kind", "riff");
        if (s.riffBars > 0) o->setProperty ("riff_bars", juce::jlimit (1, 999, s.riffBars));
        if (s.riffMeter.isNotEmpty()) o->setProperty ("riff_meter", s.riffMeter.substring (0, 8));
    }
    if (projectBytes <= 0 && s.projectInfo.isObject())
        if (const auto info = juce::JSON::toString (s.projectInfo, true); info.getNumBytesAsUTF8() < (size_t) maxProjectInfoBytes)
            o->setProperty ("project_info", s.projectInfo);   // (too big: the site shows the song without its details)
    return juce::JSON::toString (juce::var (o), true);
}

juce::String sha256Hex (const juce::File& f)
{
    return juce::SHA256 (f).toHexString().removeCharacters (" ").toLowerCase();
}

bool worthRetrying (const Http::Response& r)
{
    return r.status == 0 || r.status == 408 || r.status == 429 || r.status >= 500
        || (r.status == 422 && str (r.json(), "code") == "checksum_mismatch");
}

bool alreadyPublished (const Http::Response& r)
{
    return r.status == 409 && str (r.json(), "code") == "already_published";
}

Result share (const Account& a, const Song& song, const Files& files, const std::function<void (const juce::String&, double)>& step,
              const std::function<bool()>& stop)
{
    Result res;
    auto say = [&] (const juce::String& s, double p) { if (step) step (s, p); };
    const bool withProject = files.project.existsAsFile();
    const auto projectBytes = withProject ? files.project.getSize() : (juce::int64) 0;

    juce::String draft;   // the song's id on the site once it's started, until it's published
    // a share that fails or is cancelled takes its unfinished draft off the site again, so its space comes back at once
    // (an older site refuses this; its daily clean-up still clears the draft)
    auto removeDraft = [&]
    {
        if (draft.isNotEmpty()) Http::send ("DELETE", siteUrl() + "/api/songs/" + draft, authHeaders (a, false), {}, 15, 64 * 1024);
        draft.clear();
    };
    struct Cleanup { std::function<void()> f; ~Cleanup() { f(); } } cleanup { removeDraft };
    auto stopped = [&] { if (! stop || ! stop()) return false; res.error = "Cancelled. Nothing was published."; return true; };
    // waits `seconds` before trying again, asking `stop` as it goes; false: the user cancelled
    auto pause = [&] (double seconds)
    {
        for (int i = 0; i < (int) (seconds * 10); ++i) { if (stop && stop()) return false; juce::Thread::sleep (100); }
        return true;
    };

    if (stopped()) return res;
    say ("Starting the upload", 0.0);
    const auto start = Http::send ("POST", siteUrl() + "/api/songs", authHeaders (a),
                                   songJson (song, files.ogg.getSize(), files.peaks.getSize(), projectBytes), 30, 1024 * 1024);
    if (start.status == 401) { res.signedOut = true; res.error = errorOf (start, "Signed out"); return res; }
    const auto j = start.json();
    const auto id = str (j, "id");
    if (start.status != 201 || id.isEmpty()) { res.error = errorOf (start, "CloudForge didn't accept the song"); return res; }
    draft = id;

    struct Part { const char* kind; juce::File file; const char* label; };
    std::vector<Part> parts { { "ogg", files.ogg, "Uploading the mix" }, { "peaks", files.peaks, "Uploading the waveform" } };
    if (withProject) parts.push_back ({ "project", files.project, "Uploading the project" });
    const auto uploads = j.getProperty ("uploads", {});
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (stopped()) return res;
        say (parts[i].label, 0.05 + 0.85 * (double) i / (double) parts.size());
        auto path = str (uploads, parts[i].kind);
        if (! path.startsWith ("/api/")) path = "/api/songs/" + id + "/files/" + parts[i].kind;
        auto headers = authHeaders (a, false);
        headers.add ("X-Content-SHA256: " + sha256Hex (parts[i].file));
        Http::Response r;
        for (int attempt = 0;; ++attempt)
        {
            r = Http::sendFile ("PUT", siteUrl() + path, headers, parts[i].file, 900, stop);
            if (stopped()) return res;
            if (r.status == 200 || attempt >= fileRetries || ! worthRetrying (r)) break;
            say (juce::String (parts[i].label) + " (trying again, " + juce::String (attempt + 2) + " of " + juce::String (fileRetries + 1) + ")",
                 0.05 + 0.85 * (double) i / (double) parts.size());
            if (! pause (attempt == 0 ? 2.0 : attempt == 1 ? 5.0 : 10.0)) { stopped(); return res; }
        }
        if (r.status == 401) { res.signedOut = true; res.error = errorOf (r, "Signed out"); return res; }
        if (r.status != 200) { res.error = errorOf (r, juce::String ("Couldn't upload the ") + parts[i].kind + " file"); return res; }
    }

    if (stopped()) return res;
    say ("Publishing", 0.92);
    auto pub = Http::send ("POST", siteUrl() + "/api/songs/" + id + "/publish", authHeaders (a), "{}", 60, 1024 * 1024);
    for (int attempt = 0; worthRetrying (pub) && attempt < 2; ++attempt)
    {   // (no answer: the song may be up already. Asking again says so, or publishes it now)
        say ("Publishing (checking it went up)", 0.95);
        if (! pause (3.0)) { stopped(); return res; }
        pub = Http::send ("POST", siteUrl() + "/api/songs/" + id + "/publish", authHeaders (a), "{}", 60, 1024 * 1024);
    }
    if (pub.status != 200 && ! alreadyPublished (pub))
    {
        if (pub.status == 0) draft.clear();   // (still no answer: it may be up, so it isn't removed)
        res.error = errorOf (pub, "CloudForge couldn't publish the song");
        if (pub.status == 0) res.error << ". It may have gone up anyway: check your songs on the site before sharing it again.";
        return res;
    }
    draft.clear();
    const auto url = str (pub.json(), "url");
    res.url = siteUrl() + (url.startsWith ("/") ? url : "/song.html?id=" + id);
    res.ok = true;
    say ("Shared", 1.0);
    return res;
}
}
