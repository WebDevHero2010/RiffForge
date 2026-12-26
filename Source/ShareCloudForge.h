// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include "CloudShare.h"
#include "RemixPicker.h"

struct AppState;
class AudioEngine;

// 2.4.5: the Share to CloudForge window (MIX DOWN > Share to CloudForge...).
// Connect (once, through the website), then title, genre, a few words, whether to include the project,
// and SHARE: RiffForge renders the whole song, turns it to -14 LUFS, writes an OGG and its waveform,
// uploads them and opens the song's page.
class ShareCloudForge : public juce::Component, private juce::Timer
{
public:
    ShareCloudForge (AppState&, AudioEngine&);
    ~ShareCloudForge() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;
    void showRemixForTesting (bool picking);   // (screenshots)
    void showReviewForTesting (bool show) { showReview (show); }   // (screenshots)
    void shareRiffForTesting() { what.setSelectedId (2, juce::sendNotificationSync); }   // (screenshots)

private:
    void timerCallback() override;
    void refreshAccount();
    void renewKey();   // (when it's due: see CloudShare::renewKey)
    void connect();
    void disconnect();
    void share();    // checks, then the review page: your answers and what's uploaded (agreed to every time), then upload()
    void showReview (bool show);
    juce::String reviewText() const;   // your answers, in words, then CloudShare::uploadSummary
    void saveDraft() const;            // title, description, Allow remixing and song/riff, per song, so closing loses nothing
    void forgetDraft() const;          // (after it's shared)
    void upload();
    bool riffMode() const { return what.getSelectedId() == 2; }
    std::vector<juce::String> segments() const;   // what's rendered: the song's blocks, or the riff once
    void whatChanged();
    void setBusy (bool, const juce::String& status = {});
    void setStatus (const juce::String&, bool error = false);

    AppState& st;
    AudioEngine& engine;
    CloudShare::Account account;

    juce::Label heading, accountLabel, codeLabel, note, status;
    juce::TextButton connectBtn, disconnectBtn, openPageBtn, shareBtn, closeBtn;
    juce::Label titleLbl, genreLbl, descLbl, whatLbl;
    juce::ComboBox what;     // 2.4.5: the whole song, or just the selected riff (CloudForge's Riffs)
    // 2.4.5: the tunings and guitars used (several of each), from CloudForge's lists; remembered per song
    juce::Label tuningsLbl, guitarsLbl;
    // A key that opens a menu: its words, and a small drawn arrow at the right (not a "▾" character: Windows'
    // fonts showed that as "?")
public:
    // 2.4.5: adds MIX DOWN's "Share to CloudForge..." key to that box, with the CloudForge logo on it
    static void addShareKey (juce::AlertWindow&, int result);
private:
    struct PickButton : juce::TextButton
    {
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };
    PickButton tuningsBtn, guitarsBtn;
    CloudShare::Instruments instruments = CloudShare::builtInInstruments();
    juce::StringArray tunings, guitars;
    void pickFrom (bool tuningList);
    // 2.4.5: strong language or a sensitive topic, and which; remembered per song
    juce::ToggleButton explicitBox { "Explicit: strong language or a sensitive topic" };
    PickButton topicsBtn;
    juce::StringArray topics;
    void pickTopics();
    // 2.4.5: the song on CloudForge this one is a remix of; remembered per song, and filled in when the song was made
    // from a project downloaded from there
    juce::ToggleButton remixBox { "This is a remix of a song on CloudForge" };
    juce::Label remixLbl;
    juce::TextButton remixBtn;
    CloudShare::RemixSource original;
    std::unique_ptr<RemixPicker> picker;
    void findOriginal();
    void openPicker();
    void showRemix();
    void showPicks();
    juce::String pickKey (const char* what) const;   // (the settings key: per song)
    juce::String riffId, riffName;
    juce::TextEditor title, desc;
    juce::ComboBox genre;   // 2.4.5: CloudForge's genres only (CloudShare::genres)
    juce::ToggleButton includeProject { "Allow remixing: adds the RiffForge project, for anyone to download (25 MB at most)" };
    double progress = 0;
    juce::ProgressBar bar { progress };

    // a sign-in under way: polled from the message thread every few seconds, each ask on a worker
    std::optional<CloudShare::Link> link;
    juce::int64 linkStartedMs = 0, lastPollMs = 0;
    bool polling = false;

    // tells workers that finish after the window has gone to keep quiet
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>> (false);
    bool busy = false;
    // 2.4.5: "Check before you share": a page over the form with your answers and the agreement (Marcus)
    struct Review;
    std::unique_ptr<Review> review;
    bool shared = false;   // (then closing doesn't keep the draft)
};
