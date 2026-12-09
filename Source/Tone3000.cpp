// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Tone3000.h"
#include "Http.h"

namespace T3k
{
static juce::String str (const juce::var& v, const char* key)
{
    const auto x = v.getProperty (key, {});
    return x.isVoid() || x.isUndefined() ? juce::String() : x.toString();
}

static juce::StringArray names (const juce::var& v)
{
    // tags/makes come as [{id, name}] or ["name"]
    juce::StringArray out;
    if (auto* a = v.getArray())
        for (auto& x : *a)
            out.add (x.isObject() ? str (x, "name") : x.toString());
    out.removeEmptyStrings();
    return out;
}

User parseUser (const juce::var& v)
{
    User u;
    u.id = str (v, "id"); u.username = str (v, "username"); u.displayName = str (v, "display_name");
    u.avatar = str (v, "avatar_url"); u.url = str (v, "url");
    u.verified = (bool) v.getProperty ("is_verified", false);
    return u;
}

Tone parseTone (const juce::var& v)
{
    Tone t;
    t.id = str (v, "id"); t.title = str (v, "title"); t.description = str (v, "description");
    t.gear = str (v, "gear"); t.format = str (v, "format"); t.license = str (v, "license"); t.url = str (v, "url");
    const auto imgs = v["images"];
    if (auto* a = imgs.getArray()) { if (! a->isEmpty()) t.image = (*a)[0].isObject() ? str ((*a)[0], "url") : (*a)[0].toString(); }
    else if (imgs.isString()) t.image = imgs.toString();
    t.tags = names (v["tags"]); t.makes = names (v["makes"]);
    if (auto* a = v["sizes"].getArray()) for (auto& s : *a) t.sizes.add (s.toString());
    t.downloads = (int) v.getProperty ("downloads_count", 0);
    t.favorites = (int) v.getProperty ("favorites_count", 0);
    t.user = parseUser (v["user"]);
    if (t.url.isEmpty() && t.id.isNotEmpty()) t.url = juce::String (siteUrl) + "/tones/" + t.id;
    return t;
}

Page parsePage (const juce::var& v)
{
    Page p;
    if (auto* a = v["data"].getArray())
        for (auto& t : *a) { auto tone = parseTone (t); if (tone.id.isNotEmpty()) p.tones.push_back (tone); }
    p.page = (int) v.getProperty ("page", 1);
    p.totalPages = juce::jmax (1, (int) v.getProperty ("total_pages", 1));
    p.total = (int) v.getProperty ("total", (int) p.tones.size());
    return p;
}

std::vector<Model> parseModels (const juce::var& v)
{
    std::vector<Model> out;
    const auto list = v.isArray() ? v : v["data"];
    if (auto* a = list.getArray())
        for (auto& m : *a)
        {
            Model x;
            x.id = str (m, "id"); x.name = str (m, "name"); x.size = str (m, "size"); x.url = str (m, "model_url");
            x.arch = str (m, "architecture_version"); x.toneId = str (m, "tone_id");
            if (x.url.isNotEmpty()) out.push_back (x);
        }
    return out;
}

Tokens parseTokens (const juce::var& v, juce::int64 nowMs)
{
    Tokens t;
    t.access = str (v, "access_token");
    t.refresh = str (v, "refresh_token");
    const int expires = (int) v.getProperty ("expires_in", 3600);
    t.expiresAt = nowMs + (juce::int64) expires * 1000;
    return t;
}

std::optional<Model> pickModel (const std::vector<Model>& models, bool preferA2)
{
    if (models.empty()) return std::nullopt;
    auto find = [&] (const juce::String& arch, const juce::String& size) -> const Model*
    {
        for (auto& m : models) if (m.arch == arch && (size.isEmpty() || m.size == size)) return &m;
        return nullptr;
    };
    const juce::String first = preferA2 ? "2" : "1", second = preferA2 ? "1" : "2";
    for (auto* m : { find (first, "standard"), find (second, "standard"), find (first, {}), find (second, {}) })
        if (m != nullptr) return *m;
    return models.front();   // IRs and custom models
}

juce::String licenseLabel (const juce::String& c)
{
    if (c == "t3k") return "TONE3000 License";
    if (c == "cco" || c == "cc0") return "CC0 (public domain)";
    if (c.startsWith ("cc-")) return "CC " + c.substring (3).toUpperCase().replace ("-", "-") + " 4.0";
    return c.isEmpty() ? juce::String ("See TONE3000") : c;
}

juce::String gearLabel (const juce::String& g)
{
    if (g == "amp") return "Amp";
    if (g == "amp-cab" || g == "full-rig") return "Full Rig";
    if (g == "pedal") return "Pedal";
    if (g == "outboard") return "Outboard";
    if (g == "cab" || g == "ir") return "Cab IR";
    if (g == "space") return "Space";
    if (g == "experimental") return "Experimental";
    return g.isEmpty() ? juce::String() : g.substring (0, 1).toUpperCase() + g.substring (1);
}

juce::String formatLabel (const juce::String& f, const juce::String& arch)
{
    if (f == "ir") return "IR";
    if (f == "nam") return arch == "2" || arch == "A2" ? "NAM2" : arch == "1" || arch == "A1" ? "NAM" : "NAM";
    return f.toUpperCase();
}

juce::String fileNameFor (const Tone& t, const Model& m)
{
    auto ext = juce::URL (m.url).getFileName().fromLastOccurrenceOf (".", true, false).toLowerCase();
    if (ext != ".nam" && ext != ".wav") ext = t.format == "ir" ? ".wav" : ".nam";
    auto base = t.title;
    if (m.name.isNotEmpty() && m.name != t.title) base << " - " << m.name;
    return juce::File::createLegalFileName (base.substring (0, 90)) + ext;
}

ToneInfo toneInfoFor (const Tone& t, const Model& m)
{
    ToneInfo i;
    i.name = t.title;
    if (m.name.isNotEmpty() && m.name != t.title && m.name.length() < 60) i.name << " - " << m.name;
    i.source = "tone3000";
    i.creator = t.user.credit();
    i.license = t.license;
    i.gear = t.gear;
    i.url = t.url;
    i.image = t.image;
    i.arch = m.arch == "2" ? "A2" : m.arch == "1" ? "A1" : juce::String();
    i.size = m.size;
    i.t3kTone = t.id;
    i.t3kModel = m.id;
    for (auto& g : t.tags) i.genres.add (g.toLowerCase());
    return i;
}

// ---------------------------------------------------------------- PKCE
juce::String base64Url (const void* data, size_t size)
{
    auto s = juce::Base64::toBase64 (data, size);
    return s.replaceCharacter ('+', '-').replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
}

juce::String makeVerifier()
{
    static const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
    juce::Random r (juce::Time::getHighResolutionTicks() ^ (juce::int64) juce::Random::getSystemRandom().nextInt64());
    juce::String v;
    for (int i = 0; i < 64; ++i) v += chars[r.nextInt (66)];
    return v;
}

juce::String challengeFor (const juce::String& verifier)
{
    const auto utf8 = verifier.toStdString();
    juce::SHA256 sha (utf8.data(), utf8.size());
    const auto raw = sha.getRawData();
    return base64Url (raw.getData(), raw.getSize());
}

juce::URL authorizeUrl (const juce::String& challenge, const juce::String& state, const juce::String& prompt)
{
    auto u = juce::URL (juce::String (apiBase) + "/oauth/authorize")
                 .withParameter ("client_id", clientId)
                 .withParameter ("redirect_uri", redirectUri)
                 .withParameter ("response_type", "code")
                 .withParameter ("code_challenge", challenge)
                 .withParameter ("code_challenge_method", "S256")
                 .withParameter ("state", state);
    if (prompt.isNotEmpty()) u = u.withParameter ("prompt", prompt).withParameter ("gears", "amp_amp-cab_cab").withParameter ("format", "nam_ir");
    return u;
}

std::optional<Redirect> parseRedirect (const juce::String& url)
{
    const auto lower = url.trim().toLowerCase();
    if (! lower.startsWith (juce::String (redirectUri))) return std::nullopt;
    Redirect r;
    const auto query = url.fromFirstOccurrenceOf ("?", false, false).upToFirstOccurrenceOf ("#", false, false);
    for (auto& kv : juce::StringArray::fromTokens (query, "&", {}))
    {
        const auto k = juce::URL::removeEscapeChars (kv.upToFirstOccurrenceOf ("=", false, false));
        const auto v = juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false).replace ("+", " "));
        if (k == "code") r.code = v;
        else if (k == "state") r.state = v;
        else if (k == "tone_id") r.toneId = v;
        else if (k == "error") r.error = v;
        else if (k == "error_description" && r.error.isNotEmpty()) r.error << ": " << v;
        else if (k == "canceled" || k == "cancelled") r.canceled = (v == "true" || v == "1");
    }
    return r;
}

const juce::StringArray& genres()
{
    static const juce::StringArray g { "Rock", "Metal", "Punk", "Blues", "Jazz", "Country", "Clean", "Pop",
                                       "Funk", "Indie", "Hard Rock", "Djent", "Ambient" };
    return g;
}

juce::StringPairArray searchParams (const juce::String& genre, const juce::String& arch, int page)
{
    juce::StringPairArray p;
    p.set ("tags", genre.toLowerCase().replace (" ", "-"));
    p.set ("format", "nam");
    p.set ("gears", "amp_amp-cab");
    if (arch == "1" || arch == "2") p.set ("architecture", arch);
    else p.set ("architecture", "1_2");
    p.set ("sort", "downloads-all-time");
    p.set ("page", juce::String (juce::jmax (1, page)));
    p.set ("page_size", "24");
    return p;
}

// ================================================================= session
Session& Session::get() { static Session s; return s; }
Session::Session() = default;

bool Session::addJob (std::function<void()> job)
{
    if (pool == nullptr) return false;
    pool->addJob (std::move (job));
    return true;
}

void Session::shutdown()
{
    codeFlowActive.store (false);
    if (pool != nullptr)
    {
        pool->removeAllJobs (true, 4000);
        pool = nullptr;   // joins the threads now, not during exit()
    }
    const juce::ScopedLock sl (lock);
    settings = nullptr;   // the app's PropertiesFile is about to go away
    images.clear();
}

static juce::int64 nowMs() { return juce::Time::currentTimeMillis(); }

void Session::setSettings (juce::PropertiesFile* s)
{
    const juce::ScopedLock sl (lock);
    settings = s;
    if (settings == nullptr) return;
    tokens.access = settings->getValue ("t3kAccess");
    tokens.refresh = settings->getValue ("t3kRefresh");
    tokens.expiresAt = (juce::int64) settings->getValue ("t3kExpires", "0").getLargeIntValue();
    user = parseUser (juce::JSON::parse (settings->getValue ("t3kUser")));
}

void Session::saveTokens()
{
    const juce::ScopedLock sl (lock);
    if (settings == nullptr) return;
    settings->setValue ("t3kAccess", tokens.access);
    settings->setValue ("t3kRefresh", tokens.refresh);
    settings->setValue ("t3kExpires", juce::String (tokens.expiresAt));
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", user.id); o->setProperty ("username", user.username); o->setProperty ("display_name", user.displayName);
    o->setProperty ("avatar_url", user.avatar); o->setProperty ("url", user.url); o->setProperty ("is_verified", user.verified);
    settings->setValue ("t3kUser", juce::JSON::toString (juce::var (o), true));
    settings->saveIfNeeded();
}

bool Session::isSignedIn() const { const juce::ScopedLock sl (lock); return tokens.valid(); }
User Session::getUser() const { const juce::ScopedLock sl (lock); return user; }

void Session::signIn()
{
    juce::String challenge, state;
    {
        const juce::ScopedLock sl (lock);
        verifier = makeVerifier();
        pendingState = makeVerifier().substring (0, 24);
        challenge = challengeFor (verifier); state = pendingState;
    }
    authorizeUrl (challenge, state).launchInDefaultBrowser();
}

void Session::openPicker()
{
    juce::String challenge, state;
    {
        const juce::ScopedLock sl (lock);
        verifier = makeVerifier();
        pendingState = "pick" + makeVerifier().substring (0, 20);
        challenge = challengeFor (verifier); state = pendingState;
    }
    authorizeUrl (challenge, state, "select_tone").launchInDefaultBrowser();
}

bool Session::handleRedirect (const juce::String& url)
{
    auto r = parseRedirect (url);
    if (! r) return false;
    juce::String v, expected;
    { const juce::ScopedLock sl (lock); v = verifier; expected = pendingState; }
    if (r->canceled) return true;
    if (r->error.isNotEmpty()) { lastErr = "TONE3000 said: " + r->error; sendChangeMessage(); return true; }
    if (! r->ok() || r->state != expected || v.isEmpty()) { lastErr = "That TONE3000 sign-in link has expired. Please sign in again."; sendChangeMessage(); return true; }
    { const juce::ScopedLock sl (lock); pendingState.clear(); }
    juce::StringPairArray form;
    form.set ("grant_type", "authorization_code");
    form.set ("code", r->code);
    form.set ("code_verifier", v);
    form.set ("redirect_uri", redirectUri);
    form.set ("client_id", clientId);
    const auto picked = r->toneId;
    exchange (form, [this, picked] (juce::String err)
    {
        if (err.isEmpty() && picked.isNotEmpty() && onPicked) onPicked (picked);
    });
    return true;
}

static juce::var post (const juce::String& path, const juce::StringPairArray& form, int& status, juce::String& error)
{
    const auto r = Http::send ("POST", juce::String (apiBase) + path,
                               { "Content-Type: application/x-www-form-urlencoded", "Accept: application/json" },
                               Http::formEncode (form), 20);
    status = r.status;
    if (r.status == 0) { error = r.error; return {}; }
    const auto json = r.json();
    if (status >= 400)
    {
        error = json["error"].toString();
        if (error.isEmpty()) error = "TONE3000 returned an error (" + juce::String (status) + ")";
    }
    return json;
}

void Session::exchange (const juce::StringPairArray& form, std::function<void (juce::String)> done)
{
    addJob ([this, form, done]
    {
        int status = 0; juce::String err;
        const auto json = post ("/oauth/token", form, status, err);
        if (err.isEmpty())
        {
            auto t = parseTokens (json, nowMs());
            if (! t.valid()) err = "TONE3000 didn't sign you in. Please try again.";
            else { const juce::ScopedLock sl (lock); tokens = t; }
        }
        juce::MessageManager::callAsync ([this, err, done]
        {
            lastErr = err;
            if (err.isEmpty()) { saveTokens(); fetchUser(); }
            sendChangeMessage();
            if (done) done (err);
        });
    });
}

void Session::fetchUser()
{
    request ("/user", {}, [this] (juce::var json, juce::String err)
    {
        if (err.isNotEmpty()) return;
        { const juce::ScopedLock sl (lock); user = parseUser (json); }
        saveTokens();
        sendChangeMessage();
    });
}

void Session::signInWithCode (std::function<void (juce::String, juce::String)> onCode, std::function<void (juce::String)> onDone)
{
    codeFlowActive.store (true);
    addJob ([this, onCode, onDone]
    {
        auto finish = [this, onDone] (juce::String err)
        {
            juce::MessageManager::callAsync ([this, err, onDone] { lastErr = err; if (err.isEmpty()) { saveTokens(); fetchUser(); } sendChangeMessage(); if (onDone) onDone (err); });
        };
        juce::StringPairArray form; form.set ("client_id", clientId);
        int status = 0; juce::String err;
        const auto json = post ("/oauth/device_authorization", form, status, err);
        if (err.isNotEmpty()) { finish (err); return; }
        const auto device = str (json, "device_code"), userCode = str (json, "user_code");
        auto page = str (json, "verification_uri_complete");
        if (page.isEmpty()) page = str (json, "verification_uri");
        if (page.isEmpty()) page = juce::String (siteUrl) + "/activate";
        int interval = juce::jmax (5, (int) json.getProperty ("interval", 5));
        const auto deadline = nowMs() + (juce::int64) juce::jmax (60, (int) json.getProperty ("expires_in", 600)) * 1000;
        if (device.isEmpty()) { finish ("TONE3000 didn't give a sign-in code."); return; }
        juce::MessageManager::callAsync ([onCode, userCode, page] { if (onCode) onCode (userCode, page); });

        while (codeFlowActive.load() && nowMs() < deadline)
        {
            for (int i = 0; i < interval * 10 && codeFlowActive.load(); ++i) juce::Thread::sleep (100);
            if (! codeFlowActive.load()) return;
            juce::StringPairArray poll;
            poll.set ("grant_type", "urn:ietf:params:oauth:grant-type:device_code");
            poll.set ("device_code", device);
            poll.set ("client_id", clientId);
            juce::String perr; int st = 0;
            const auto res = post ("/oauth/token", poll, st, perr);
            if (perr == "authorization_pending") continue;
            if (perr == "slow_down") { interval += 5; continue; }
            if (perr.isNotEmpty())
            {
                finish (perr == "access_denied" ? "Sign-in was declined." : perr == "expired_token" ? "The code expired. Please try again." : perr);
                return;
            }
            auto t = parseTokens (res, nowMs());
            if (! t.valid()) { finish ("TONE3000 didn't sign you in. Please try again."); return; }
            { const juce::ScopedLock sl (lock); tokens = t; }
            codeFlowActive.store (false);
            finish ({});
            return;
        }
        if (codeFlowActive.exchange (false)) finish ("The code expired. Please try again.");
    });
}

void Session::cancelCodeSignIn() { codeFlowActive.store (false); }

void Session::signOut()
{
    { const juce::ScopedLock sl (lock); tokens = {}; user = {}; }
    saveTokens();
    sendChangeMessage();
}

bool Session::ensureFreshToken (juce::String& error)
{
    Tokens t;
    { const juce::ScopedLock sl (lock); t = tokens; }
    if (! t.valid()) { error = "Sign in to TONE3000 first."; return false; }
    if (t.expiresAt == 0 || nowMs() < t.expiresAt - 60000) return true;
    if (t.refresh.isEmpty()) return true;   // try it; a 401 signs out
    juce::StringPairArray form;
    form.set ("grant_type", "refresh_token");
    form.set ("refresh_token", t.refresh);
    form.set ("client_id", clientId);
    int status = 0; juce::String err;
    const auto json = post ("/oauth/token", form, status, err);
    if (err == "invalid_grant" || status == 401)
    {
        { const juce::ScopedLock sl (lock); tokens = {}; }
        juce::MessageManager::callAsync ([this] { saveTokens(); sendChangeMessage(); });
        error = "Your TONE3000 sign-in has expired. Please sign in again.";
        return false;
    }
    if (err.isNotEmpty()) { error = err; return false; }
    auto nt = parseTokens (json, nowMs());
    if (nt.refresh.isEmpty()) nt.refresh = t.refresh;
    { const juce::ScopedLock sl (lock); tokens = nt; }
    juce::MessageManager::callAsync ([this] { saveTokens(); });
    return true;
}

juce::var Session::getJson (const juce::String& path, const juce::StringPairArray& params, juce::String& error, int& status)
{
    if (! ensureFreshToken (error)) return {};
    juce::String access;
    { const juce::ScopedLock sl (lock); access = tokens.access; }
    const auto r = Http::send ("GET", Http::withQuery (juce::String (apiBase) + path, params),
                               { "Authorization: Bearer " + access, "Accept: application/json" }, {}, 20);
    status = r.status;
    if (r.status == 0) { error = r.error; return {}; }
    const auto json = r.json();
    if (status == 401)
    {
        error = "Your TONE3000 sign-in has expired. Please sign in again.";
        { const juce::ScopedLock sl (lock); tokens = {}; }
        juce::MessageManager::callAsync ([this] { saveTokens(); sendChangeMessage(); });
    }
    else if (status == 429) error = "TONE3000 is busy right now. Give it a minute and try again.";
    else if (status >= 400)
    {
        error = json["error"].isObject() ? json["error"]["message"].toString() : json["error"].toString();
        if (error.isEmpty()) error = json["message"].toString();
        if (error.isEmpty()) error = "TONE3000 returned an error (" + juce::String (status) + ")";
    }
    return json;
}

void Session::request (const juce::String& path, const juce::StringPairArray& params, JsonCallback cb)
{
    addJob ([this, path, params, cb]
    {
        juce::String err; int status = 0;
        auto json = getJson (path, params, err, status);
        juce::MessageManager::callAsync ([cb, json, err] { if (cb) cb (json, err); });
    });
}

void Session::download (const Tone& tone, std::function<void (juce::String, juce::String)> done, bool preferA2)
{
    addJob ([this, tone, done, preferA2]
    {
        auto finish = [done] (juce::String id, juce::String err) { juce::MessageManager::callAsync ([done, id, err] { if (done) done (id, err); }); };
        juce::String err; int status = 0;
        juce::StringPairArray p; p.set ("tone_id", tone.id); p.set ("page_size", "100");
        const auto models = parseModels (getJson ("/models", p, err, status));
        if (err.isNotEmpty()) { finish ({}, err); return; }
        const auto m = pickModel (models, preferA2);
        if (! m) { finish ({}, "That tone has no files to download."); return; }
        if (! ensureFreshToken (err)) { finish ({}, err); return; }
        juce::String access;
        { const juce::ScopedLock sl (lock); access = tokens.access; }
        const auto r = Http::send ("GET", m->url, { "Authorization: Bearer " + access }, {}, 120);
        if (r.status < 200 || r.status >= 300 || r.body.getSize() == 0)
        { finish ({}, "Couldn't download " + tone.title + (r.status > 0 ? " (" + juce::String (r.status) + ")" : ": " + r.error)); return; }
        const auto data = r.body;
        const auto fileName = fileNameFor (tone, *m);
        juce::MessageManager::callAsync ([tone, m = *m, data, fileName, done]
        {
            juce::String e;
            const auto id = ToneLibrary::get().addData (data, fileName, toneInfoFor (tone, m), e);
            if (done) done (id, e);
        });
    });
}

void Session::image (const juce::String& url, std::function<void (juce::Image)> done)
{
    if (url.isEmpty()) return;
    {
        const juce::ScopedLock sl (lock);
        auto it = images.find (url);
        if (it != images.end()) { done (it->second); return; }
    }
    addJob ([this, url, done]
    {
        const auto r = Http::send ("GET", url, {}, {}, 20, 8 * 1024 * 1024);
        juce::Image img;
        if (r.status >= 200 && r.status < 300) img = juce::ImageFileFormat::loadFrom (r.body.getData(), r.body.getSize());
        if (img.isValid() && (img.getWidth() > 256 || img.getHeight() > 256))
            img = img.rescaled (juce::jmin (256, img.getWidth()), juce::jmin (256, img.getWidth()) * img.getHeight() / juce::jmax (1, img.getWidth()));
        juce::MessageManager::callAsync ([this, url, img, done]
        {
            { const juce::ScopedLock sl (lock); if (images.size() > 300) images.clear(); images[url] = img; }
            if (done) done (img);
        });
    });
}
} // namespace T3k
