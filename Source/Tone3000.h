// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "ToneLibrary.h"

// =====================================================================================
// TONE3000 (tone3000.com): the community library of NAM captures and impulse responses.
//
// RiffForge signs in with the user's TONE3000 account (OAuth 2.0 with PKCE: a browser
// window opens, the user approves, and TONE3000 sends them back to riffforge://tone3000),
// browses tones, and downloads the ones the user picks into the tone library, keeping the
// creator, licence and link so they're always credited. Nothing is downloaded unless the
// user asks for it.
//
// Only the publishable client id is in here. A TONE3000 secret key must never be.
// =====================================================================================
namespace T3k
{
    constexpr const char* apiBase  = "https://www.tone3000.com/api/v1";
    constexpr const char* siteUrl  = "https://www.tone3000.com";
    constexpr const char* clientId = "t3k_pub_BJGBAcdOP_kNtM9WccQ2X8aILA6IeRel";
    constexpr const char* redirectUri = "riffforge://tone3000";

    struct User
    {
        juce::String id, username, displayName, avatar, url;
        bool verified = false;
        juce::String credit() const { return displayName.isNotEmpty() ? displayName : username; }
    };

    struct Tone
    {
        juce::String id, title, description, gear, format, license, url, image;
        juce::StringArray tags, makes, sizes;
        int downloads = 0, favorites = 0;
        User user;
    };

    struct Model
    {
        juce::String id, name, size, url, arch, toneId;   // arch: "1", "2", "custom" or "" (IRs)
    };

    struct Page
    {
        std::vector<Tone> tones;
        int page = 1, totalPages = 1, total = 0;
    };

    struct Tokens
    {
        juce::String access, refresh;
        juce::int64 expiresAt = 0;   // ms since epoch
        bool valid() const { return access.isNotEmpty(); }
    };

    // ---- the pieces that don't touch the network (tested on their own)
    User parseUser (const juce::var&);
    Tone parseTone (const juce::var&);
    Page parsePage (const juce::var&);                    // {data, page, total_pages, total} or {data}
    std::vector<Model> parseModels (const juce::var&);
    Tokens parseTokens (const juce::var&, juce::int64 nowMs);
    // Which file to download from a tone: NAM2 (A2) standard first, then A1 standard, then anything.
    std::optional<Model> pickModel (const std::vector<Model>&, bool preferA2 = true);
    juce::String licenseLabel (const juce::String& code);   // "cc-by" -> "CC BY 4.0"
    juce::String gearLabel (const juce::String& code);      // "amp-cab" -> "Full Rig"
    juce::String formatLabel (const juce::String& format, const juce::String& arch = {});
    // Library metadata for a downloaded model.
    ToneInfo toneInfoFor (const Tone&, const Model&);
    juce::String fileNameFor (const Tone&, const Model&);

    // PKCE (RFC 7636)
    juce::String makeVerifier();                                       // 64 random unreserved characters
    juce::String challengeFor (const juce::String& verifier);          // BASE64URL(SHA256(verifier))
    juce::String base64Url (const void* data, size_t size);
    juce::URL authorizeUrl (const juce::String& challenge, const juce::String& state, const juce::String& prompt = {});

    struct Redirect { juce::String code, state, toneId, error; bool canceled = false; bool ok() const { return code.isNotEmpty(); } };
    std::optional<Redirect> parseRedirect (const juce::String& url);   // nullopt if it isn't riffforge://tone3000

    // Browsing by genre uses TONE3000's search, which needs their approval for production.
    // Off until they give it; flip this to show the genre tabs again.
    constexpr bool genreBrowsing = false;

    // Genres the browser offers, and the search each one runs.
    const juce::StringArray& genres();
    juce::StringPairArray searchParams (const juce::String& genre, const juce::String& arch, int page);   // arch: "both", "1", "2"

    // =================================================================================
    // The signed-in session. All callbacks arrive on the message thread.
    class Session : public juce::ChangeBroadcaster
    {
    public:
        static Session& get();

        void setSettings (juce::PropertiesFile*);
        bool isSignedIn() const;
        User getUser() const;

        // Opens TONE3000's sign-in page in the browser; handleRedirect() finishes it.
        void signIn();
        // Sign in with a code instead (for when the browser can't send the user back to RiffForge).
        // onCode gets the code and the page to enter it on; onDone fires when it's approved (or fails).
        void signInWithCode (std::function<void (juce::String code, juce::String url)> onCode,
                             std::function<void (juce::String error)> onDone);
        void cancelCodeSignIn();
        // Opens TONE3000's own tone picker ("select" = the whole catalog), handled like sign-in.
        void openPicker();
        // A riffforge://tone3000 link arrived (from the OS). True if it was ours.
        bool handleRedirect (const juce::String& url);
        void signOut();
        // Called when the app quits: stops the background threads while JUCE (and on macOS the
        // Objective-C runtime) is still alive. Leaving that to the static's destructor crashed on quit.
        void shutdown();

        using JsonCallback = std::function<void (juce::var json, juce::String error)>;
        // GET /path?params with the user's token (refreshed when it has expired).
        void request (const juce::String& path, const juce::StringPairArray& params, JsonCallback);
        // Downloads a tone's model into the tone library. done(toneId in library or {}, error)
        void download (const Tone&, std::function<void (juce::String libraryId, juce::String error)> done, bool preferA2 = true);
        // Fetches an image (tone pictures, avatars); kept in memory only.
        void image (const juce::String& url, std::function<void (juce::Image)> done);

        // A tone picked in TONE3000's own picker comes back here.
        std::function<void (juce::String toneId)> onPicked;
        juce::String lastError() const { return lastErr; }

    private:
        Session();
        void saveTokens();
        void exchange (const juce::StringPairArray& form, std::function<void (juce::String error)> done);
        bool ensureFreshToken (juce::String& error);   // background thread
        juce::var getJson (const juce::String& path, const juce::StringPairArray& params, juce::String& error, int& status);   // background thread
        void fetchUser();

        juce::PropertiesFile* settings = nullptr;
        mutable juce::CriticalSection lock;
        Tokens tokens;
        User user;
        juce::String verifier, pendingState, lastErr;
        std::atomic<bool> codeFlowActive { false };
        std::map<juce::String, juce::Image> images;
        bool addJob (std::function<void()>);   // false once shut down
        std::unique_ptr<juce::ThreadPool> pool { std::make_unique<juce::ThreadPool> (3) };
    };
}
