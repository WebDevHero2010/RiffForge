// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "ShareCloudForge.h"
#include "AppState.h"
#include "Engine.h"
#include "Encoders.h"
#include "Loudness.h"
#include "Project.h"
#include "Widgets.h"

static juce::String appName()
{
    const juce::String os = (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::Windows) != 0 ? "Windows"
                          : (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX) != 0 ? "macOS" : "Linux";
    return "RiffForge " + juce::String (ProjectInfo::versionString) + " on " + os;
}

static juce::String megabytes (juce::int64 b) { return juce::String ((double) b / (1024.0 * 1024.0), 1) + " MB"; }

ShareCloudForge::ShareCloudForge (AppState& s, AudioEngine& e) : st (s), engine (e)
{
    heading.setText ("SHARE TO CLOUDFORGE", juce::dontSendNotification);
    heading.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    note.setText ("Shares the whole song, turned to -14 LUFS like streaming sites, as OGG (" + juce::String (CloudShare::oggKbps)
                  + " kbps), with its waveform. It goes public on " + CloudShare::siteUrl().fromFirstOccurrenceOf ("//", false, false) + " straight away.",
                  juce::dontSendNotification);
    note.setFont (juce::FontOptions (13.0f));
    note.setColour (juce::Label::textColourId, Theme::muted);
    codeLabel.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    codeLabel.setJustificationType (juce::Justification::centred);
    codeLabel.setColour (juce::Label::textColourId, Theme::accent);
    for (auto* l : { &titleLbl, &genreLbl, &descLbl }) l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
    titleLbl.setText ("Title", juce::dontSendNotification);
    genreLbl.setText ("Genre", juce::dontSendNotification);
    descLbl.setText ("About this song (optional)", juce::dontSendNotification);
    title.setText (st.project.name, false);
    title.setInputRestrictions (120);
    genre.addItemList (CloudShare::genres(), 1);
    genre.setTextWhenNothingSelected ("Pick a genre");
    genre.setTooltip ("CloudForge sorts songs by these genres. Not sure? Pick Other.");
    genre.setText (CloudShare::matchGenre (st.props.getUserSettings()->getValue ("cloudForgeGenre")), juce::dontSendNotification);
    desc.setMultiLine (true, true);
    desc.setReturnKeyStartsNewLine (true);
    desc.setInputRestrictions (2000);
    for (auto* ed : { &title, &desc })
    {
        ed->setColour (juce::TextEditor::backgroundColourId, Theme::panel2);
        ed->setColour (juce::TextEditor::outlineColourId, Theme::line2);
        ed->setColour (juce::TextEditor::focusedOutlineColourId, Theme::accent);
        ed->setColour (juce::TextEditor::textColourId, Theme::text);
        ed->setIndents (8, ed == &desc ? 6 : 5);
    }

    connectBtn.setButtonText ("CONNECT TO CLOUDFORGE...");
    connectBtn.onClick = [this] { connect(); };
    disconnectBtn.setButtonText ("DISCONNECT");
    disconnectBtn.setTooltip ("Forget this computer's CloudForge key. (Remove it on the site too: Settings > Connected apps.)");
    disconnectBtn.onClick = [this] { disconnect(); };
    openPageBtn.setButtonText ("OPEN THE PAGE AGAIN");
    openPageBtn.onClick = [this] { if (link) juce::URL (link->url).launchInDefaultBrowser(); };
    shareBtn.setButtonText ("SHARE");
    shareBtn.onClick = [this] { share(); };
    closeBtn.setButtonText ("CLOSE");
    closeBtn.onClick = [this] { if (busy) { cancel->store (true); setStatus ("Stopping..."); } else if (onClose) onClose(); };

    for (auto* c : std::initializer_list<juce::Component*> { &heading, &accountLabel, &codeLabel, &note, &status, &connectBtn, &disconnectBtn, &openPageBtn,
                                                             &shareBtn, &closeBtn, &titleLbl, &genreLbl, &descLbl, &title, &genre, &desc, &includeProject, &bar })
        addAndMakeVisible (c);
    bar.setVisible (false);
    status.setFont (juce::FontOptions (13.0f));
    setSize (580, 520);
    refreshAccount();
}

ShareCloudForge::~ShareCloudForge()
{
    alive->store (false);
    cancel->store (true);
}

void ShareCloudForge::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);
}

void ShareCloudForge::resized()
{
    auto r = getLocalBounds().reduced (20);
    heading.setBounds (r.removeFromTop (26));
    r.removeFromTop (4);
    auto acc = r.removeFromTop (30);
    if (account.connected()) disconnectBtn.setBounds (acc.removeFromRight (120));
    else if (! link) connectBtn.setBounds (acc.removeFromRight (230));
    else openPageBtn.setBounds (acc.removeFromRight (190));
    accountLabel.setBounds (acc);
    if (link) { r.removeFromTop (6); codeLabel.setBounds (r.removeFromTop (40)); }
    r.removeFromTop (12);
    titleLbl.setBounds (r.removeFromTop (20));
    title.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);
    genreLbl.setBounds (r.removeFromTop (20));
    genre.setBounds (r.removeFromTop (28).withWidth (260));
    r.removeFromTop (8);
    descLbl.setBounds (r.removeFromTop (20));
    auto buttons = r.removeFromBottom (32);
    closeBtn.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (8);
    shareBtn.setBounds (buttons.removeFromRight (120));
    r.removeFromBottom (8);
    status.setBounds (r.removeFromBottom (22));
    bar.setBounds (status.getBounds());
    r.removeFromBottom (4);
    note.setBounds (r.removeFromBottom (36));
    includeProject.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (6);
    desc.setBounds (r);
}

void ShareCloudForge::setStatus (const juce::String& s, bool error)
{
    status.setText (s, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, error ? Theme::rec : Theme::muted);
}

void ShareCloudForge::setBusy (bool b, const juce::String& s)
{
    busy = b;
    for (auto* c : std::initializer_list<juce::Component*> { &title, &genre, &desc, &includeProject, &shareBtn, &disconnectBtn, &connectBtn })
        c->setEnabled (! b);
    closeBtn.setButtonText (b ? "CANCEL" : "CLOSE");
    bar.setVisible (b);
    status.setVisible (! b);
    if (s.isNotEmpty()) setStatus (s);
    refreshAccount();
}

void ShareCloudForge::refreshAccount()
{
    account = CloudShare::loadAccount (*st.props.getUserSettings());
    connectBtn.setVisible (! account.connected() && ! link);
    openPageBtn.setVisible (! account.connected() && link.has_value());
    disconnectBtn.setVisible (account.connected());
    codeLabel.setVisible (link.has_value());
    if (account.connected()) accountLabel.setText ("Connected as " + account.shownName(), juce::dontSendNotification);
    else if (link) accountLabel.setText ("Check this code on the page that opened, then press Connect:", juce::dontSendNotification);
    else accountLabel.setText ("Not connected yet. You'll sign in on the CloudForge website.", juce::dontSendNotification);
    if (link) codeLabel.setText (link->userCode, juce::dontSendNotification);
    shareBtn.setEnabled (! busy && account.connected());
    resized();
}

// ---------------------------------------------------------------- connecting
void ShareCloudForge::connect()
{
    connectBtn.setEnabled (false);
    setStatus ("Asking CloudForge for a code...");
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this)]
    {
        auto l = CloudShare::startLink (appName());
        juce::MessageManager::callAsync ([alive, sp, l]
        {
            if (! alive->load() || sp == nullptr) return;
            sp->connectBtn.setEnabled (true);
            if (l.error.isNotEmpty()) { sp->setStatus (l.error, true); return; }
            sp->link = l;
            sp->linkStartedMs = sp->lastPollMs = juce::Time::currentTimeMillis();
            sp->setStatus ("Waiting for you to press Connect on the website...");
            sp->refreshAccount();
            juce::URL (l.url).launchInDefaultBrowser();
            sp->startTimer (500);
        });
    });
}

void ShareCloudForge::timerCallback()
{
    if (! link) { stopTimer(); return; }
    const auto now = juce::Time::currentTimeMillis();
    if (now - linkStartedMs > (juce::int64) link->expiresSec * 1000)
    {
        stopTimer();
        link.reset();
        setStatus ("The code ran out. Press Connect to get a new one.", true);
        refreshAccount();
        return;
    }
    if (polling || now - lastPollMs < (juce::int64) link->intervalSec * 1000) return;
    polling = true;
    lastPollMs = now;
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this), l = *link]
    {
        CloudShare::Account a;
        juce::String err;
        const auto result = CloudShare::pollLink (l, a, err);
        juce::MessageManager::callAsync ([alive, sp, result, a, err]
        {
            if (! alive->load() || sp == nullptr) return;
            sp->polling = false;
            if (result == CloudShare::Poll::pending) return;
            sp->stopTimer();
            sp->link.reset();
            if (result == CloudShare::Poll::approved)
            {
                CloudShare::saveAccount (*sp->st.props.getUserSettings(), a);
                sp->st.props.saveIfNeeded();
                sp->setStatus ("Connected. You can share now.");
            }
            else sp->setStatus (result == CloudShare::Poll::expired ? juce::String ("The code ran out. Press Connect to get a new one.") : err, true);
            sp->refreshAccount();
        });
    });
}

void ShareCloudForge::disconnect()
{
    CloudShare::saveAccount (*st.props.getUserSettings(), {});
    st.props.saveIfNeeded();
    setStatus ("Disconnected. To remove the key on CloudForge too, go to Settings > Connected apps on the site.");
    refreshAccount();
}

// ---------------------------------------------------------------- sharing
void ShareCloudForge::share()
{
    if (title.getText().trim().isEmpty()) { setStatus ("Give the song a title first.", true); title.grabKeyboardFocus(); return; }
    if (genre.getSelectedId() == 0) { setStatus ("Pick a genre first (or Other).", true); genre.showPopup(); return; }
    const auto segs = st.project.songSegments();
    if (segs.empty()) { setStatus ("The song is empty. Add riffs to the song first.", true); return; }
    // 2.4.5: before every upload, say what's sent and have it agreed to (Marcus)
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
        .withTitle ("Share \"" + title.getText().trim() + "\" to CloudForge?")
        .withMessage (CloudShare::uploadSummary (includeProject.getToggleState(), account.connected() ? account.shownName() : juce::String(),
                                                 st.project.importedFrom.isObject()))
        .withButton ("I agree, share it").withButton ("Read the rules").withButton ("Cancel")
        .withAssociatedComponent (this),
        [sp = juce::Component::SafePointer<ShareCloudForge> (this)] (int r)
        {   // (buttons: 1, 2, then 0 for the last)
            if (sp == nullptr) return;
            if (r == 1) sp->upload();
            else if (r == 2) juce::URL (CloudShare::siteUrl() + "/rules").launchInDefaultBrowser();
        });
}

void ShareCloudForge::upload()
{
    if (busy) return;
    const auto segs = st.project.songSegments();
    if (segs.empty()) return;
    st.props.getUserSettings()->setValue ("cloudForgeGenre", genre.getText().trim());

    CloudShare::Song song;
    song.title = title.getText().trim();
    song.genre = genre.getText().trim();
    song.description = desc.getText().trim();
    if (auto* first = st.project.findRiff (segs.front())) song.tempoBpm = first->bpm;

    cancel->store (false);
    progress = 0;
    setBusy (true);
    auto proj = std::make_shared<Project> (st.project);
    proj->importedFrom = importMarkForSharing (proj->importedFrom);   // (2.4.5: not the RiffWorks file's name)
    const bool withProject = includeProject.getToggleState();
    const auto acc = account;
    auto* eng = &engine;
    juce::Thread::launch ([alive = alive, cancel = cancel, sp = juce::Component::SafePointer<ShareCloudForge> (this), proj, segs, song, withProject, acc, eng]() mutable
    {
        auto say = [alive, sp] (const juce::String& s, double p)
        {
            juce::MessageManager::callAsync ([alive, sp, s, p]
            {
                if (! alive->load() || sp == nullptr) return;
                sp->progress = p;
                sp->bar.setTextToDisplay (s);
            });
        };
        auto finish = [alive, sp] (CloudShare::Result r)
        {
            juce::MessageManager::callAsync ([alive, sp, r]
            {
                if (! alive->load() || sp == nullptr) return;
                if (r.signedOut) CloudShare::saveAccount (*sp->st.props.getUserSettings(), {});
                sp->setBusy (false);
                if (r.ok)
                {
                    sp->setStatus ("Shared! Opening the song's page.");
                    juce::URL (r.url).launchInDefaultBrowser();
                }
                else sp->setStatus (r.error, true);
            });
        };

        juce::TemporaryFile oggTmp (".ogg"), peaksTmp (".json"), projectTmp (".riffforge");
        CloudShare::Files files { oggTmp.getFile(), peaksTmp.getFile(), {} };
        CloudShare::Result res;
        {
            // the mix, at -14 LUFS (peaks held under -1 dB), as OGG, and its waveform
            const double sr = 44100.0;
            juce::AudioBuffer<float> buf;
            say ("Rendering the song", 0.0);
            if (! eng->renderSong (*proj, segs, -1, sr, buf, [say, cancel] (double f) { say ("Rendering the song", 0.4 * f); return ! cancel->load(); }))
            {
                res.error = cancel->load() ? "Cancelled." : "Couldn't render the song.";
                finish (res);
                return;
            }
            say ("Turning it to -14 LUFS", 0.42);
            Loudness::normalise (buf, sr, CloudShare::loudnessTarget);
            song.durationSec = buf.getNumSamples() / sr;
            say ("Writing the OGG", 0.45);
            juce::String err;
            if (! Export::writeOgg (buf, sr, files.ogg, CloudShare::oggKbps, err)) { res.error = "Couldn't write the OGG: " + err; finish (res); return; }
            files.peaks.replaceWithText (CloudShare::peaksJson (buf, sr));
        }
        if (files.ogg.getSize() > CloudShare::maxOggBytes)
        {
            res.error = "The song is " + megabytes (files.ogg.getSize()) + " as OGG; CloudForge takes up to " + megabytes (CloudShare::maxOggBytes) + " (about 12 minutes).";
            finish (res);
            return;
        }
        if (withProject && ! cancel->load())
        {
            say ("Packing the project", 0.5);
            juce::String err;
            if (! saveProjectFile (*proj, projectTmp.getFile(), err)) { res.error = "Couldn't pack the project: " + err; finish (res); return; }
            if (projectTmp.getFile().getSize() > CloudShare::maxProjectBytes)
            {
                res.error = "The project is " + megabytes (projectTmp.getFile().getSize()) + "; CloudForge takes projects up to "
                          + megabytes (CloudShare::maxProjectBytes) + ". Untick it to share just the song.";
                finish (res);
                return;
            }
            files.project = projectTmp.getFile();
        }
        if (cancel->load()) { res.error = "Cancelled."; finish (res); return; }
        if (! withProject) song.projectInfo = projectJson (*proj, nullptr, true);   // (2.4.5: the song's details, without the project)
        res = CloudShare::share (acc, song, files, [say] (const juce::String& s, double p) { say (s, 0.55 + 0.45 * p); });
        finish (res);
    });
}
