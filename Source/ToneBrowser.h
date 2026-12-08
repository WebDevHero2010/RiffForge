// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "AppState.h"
#include "ToneLibrary.h"
#include "Tone3000.h"

// TONE3000's official logo (for entry points and list headers) and T3K mark (compact places).
namespace T3kBrand
{
    juce::Image logo();
    juce::Image mark();
    // Draws an image to fit inside r, keeping its shape (left-aligned unless centred).
    void draw (juce::Graphics&, const juce::Image&, juce::Rectangle<float> r, bool centred = false);
}

// =====================================================================================
// The "Tones" window (AMP RACK > BROWSE TONES...): your tone library (NAM captures and
// cab IRs, your own and downloaded), and TONE3000's catalogue to browse by genre,
// trending and latest, plus your TONE3000 favourites, downloads and uploads.
// =====================================================================================
class ToneBrowserPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit ToneBrowserPanel (AppState&);
    ~ToneBrowserPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    // "amp" or "cab": put this tone into the riff that's showing
    std::function<void (const ToneInfo&, const juce::String& slot)> onUse;
    std::function<void()> onClose;

    void showTab (const juce::String& tabId);
    void showPageForTesting (const T3k::Page&, const juce::String& tabId);   // screenshots: canned TONE3000 results
    void setUserForTesting (const T3k::User& u) { testUser = u; signedInForTesting = true; updateHeader(); }

    struct Row;
    struct TabButton;
    // Downloads a handful of popular captures and cab IRs (trending on TONE3000) on request.
    static void getStarterTones (AppState&, std::function<void (juce::String progress)> onProgress, std::function<void (int got, juce::String error)> done);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void load (int page);
    void showLocal();
    void showRemote (const T3k::Page&);
    void updateHeader();
    void layoutRows();
    void addFiles();
    bool remoteTab() const { return ! tab.startsWith ("my-"); }
    bool signedIn() const { return signedInForTesting || T3k::Session::get().isSignedIn(); }

    AppState& st;
    juce::String tab = "my-all";
    int page = 1, totalPages = 1, requestId = 0;
    juce::String message;          // shown in place of the list (errors, "nothing here")
    bool loading = false, offerPicker = false;
    juce::String archFilter = "both";
    bool signedInForTesting = false; T3k::User testUser;

    juce::OwnedArray<TabButton> tabs;
    juce::OwnedArray<Row> rows;
    juce::Viewport view; juce::Component list;
    // a button with the T3K mark before its text (it opens TONE3000's own picker)
    struct MarkButton : juce::TextButton
    {
        using juce::TextButton::TextButton;
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };
    MarkButton pickerBtn { "MORE ON TONE3000..." };
    juce::TextButton signInBtn { "SIGN IN TO TONE3000" }, codeBtn { "Sign in with a code" }, signOutBtn { "Sign out" },
                     addBtn { "ADD FILES..." }, starterBtn { "GET STARTER TONES" }, prevBtn { "<  PREV" }, nextBtn { "NEXT  >" },
                     folderBtn { "OPEN FOLDER" }, closeBtn { "CLOSE" }, splashSignIn { "SIGN IN WITH TONE3000" };
    juce::ComboBox arch;
    juce::HyperlinkButton powered { {}, juce::URL (T3k::siteUrl) };   // "Powered by" + the logo, drawn in paint
    juce::Image avatar;
    juce::String codeShown;        // a sign-in code waiting for approval
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> header, sidebar, footer, splash;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToneBrowserPanel)
};
