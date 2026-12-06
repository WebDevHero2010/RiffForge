// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "UpdateWindow.h"

static juce::String mb (juce::int64 bytes) { return juce::String (bytes / 1048576.0, 1) + " MB"; }

UpdatePanel::UpdatePanel (juce::PropertiesFile& settings, juce::String currentVersion)
    : props (settings), current (std::move (currentVersion))
{
    notes.setMultiLine (true, true);
    notes.setReadOnly (true);
    notes.setScrollbarsShown (true);
    notes.setCaretVisible (false);
    notes.setFont (juce::FontOptions (13.5f));
    notes.setColour (juce::TextEditor::textColourId, Theme::text);
    notes.setColour (juce::TextEditor::backgroundColourId, Theme::modern() ? Theme::panel : juce::Colour (0xff1a1c26));
    notes.setColour (juce::TextEditor::outlineColourId, Theme::line);
    notes.setIndents (10, 8);
    addChildComponent (notes);
    addChildComponent (bar);
    bar.setColour (juce::ProgressBar::foregroundColourId, Theme::modern() ? Theme::accent : Theme::lcd);
    bar.setColour (juce::ProgressBar::backgroundColourId, Theme::modern() ? Theme::panel2 : juce::Colour (0xff1a1c26));
    autoCheck.setToggleState (settings.getBoolValue ("autoCheckUpdates", true), juce::dontSendNotification);
    autoCheck.onClick = [this]
    {
        props.setValue ("autoCheckUpdates", autoCheck.getToggleState());
        if (onAutoCheckChanged) onAutoCheckChanged();
    };
    addAndMakeVisible (autoCheck);
    for (auto* b : { &primary, &secondary, &tertiary }) { b->setWantsKeyboardFocus (false); addChildComponent (b); }
    setSize (560, 520);
}

UpdatePanel::UpdatePanel (juce::PropertiesFile& settings, juce::String currentVersion, Update::Release found)
    : UpdatePanel (settings, std::move (currentVersion))
{
    showRelease (std::move (found));
}

UpdatePanel::~UpdatePanel()
{
    cancel->store (true);
}

// ------------------------------------------------------------------ flow
void UpdatePanel::startCheck()
{
    setState (State::checking, "Asking GitHub for the latest version...");
    auto flag = cancel;
    juce::Component::SafePointer<UpdatePanel> safe (this);
    juce::Thread::launch ([safe, flag]
    {
        Update::Release r; juce::String err;
        const bool ok = Update::checkLatest (r, err);
        if (flag->load()) return;
        juce::MessageManager::callAsync ([safe, ok, r, err]
        {
            if (safe == nullptr) return;
            if (! ok) safe->setState (State::error, err);
            else safe->showRelease (r);
        });
    });
}

void UpdatePanel::showRelease (Update::Release r)
{
    release = std::move (r);
    if (Update::compareVersions (release.version, current) <= 0)
    {
        setState (State::upToDate, "RiffForge " + current + " is the latest version.");
        return;
    }
    const auto* asset = Update::pickAsset (release, kind);
    if (asset == nullptr)
    {
        plan = {};
        plan.reason = "This release doesn't have a " + Update::kindName (kind) + " download yet. It may still be building - try again in a few minutes.";
    }
    else plan = Update::planInstall (kind, *asset, current);
    auto text = Update::plainNotes (release.notes);
    {   // the heading already names the version; drop a first line that just repeats it
        auto lines = juce::StringArray::fromLines (text);
        if (lines.size() > 0 && lines[0].contains (release.version) && lines[0].length() < 40) { lines.remove (0); text = lines.joinIntoString ("\n").trim(); }
    }
    notes.setText (text.isNotEmpty() ? text : juce::String ("No release notes."), false);
    notes.moveCaretToTop (false);
    setState (State::available);
}

void UpdatePanel::startDownload()
{
    const auto* asset = Update::pickAsset (release, kind);
    if (asset == nullptr || ! plan.canInstall) return;
    setState (State::downloading);
    progress = 0.0;
    progressText = "Downloading " + asset->name + "...";
    auto flag = cancel = std::make_shared<std::atomic<bool>> (false);
    juce::Component::SafePointer<UpdatePanel> safe (this);
    const auto a = *asset; const auto k = kind; const auto pl = plan; const auto ver = release.version;
    juce::Thread::launch ([safe, flag, a, k, pl, ver]
    {
        auto fail = [safe, flag] (const juce::String& e)
        {
            if (flag->load()) return;
            juce::MessageManager::callAsync ([safe, e] { if (safe != nullptr) safe->setState (State::error, e); });
        };
        const auto dir = Update::workDir();
        dir.createDirectory();
        const auto file = dir.getChildFile ("download").getChildFile (a.name);
        juce::String err;
        const bool ok = Update::download (a.url, file, a.size, [safe, flag] (juce::int64 done, juce::int64 total)
        {
            if (flag->load()) return false;
            const double p = total > 0 ? (double) done / (double) total : -1.0;
            const auto txt = "Downloading... " + mb (done) + (total > 0 ? " of " + mb (total) : juce::String());
            juce::MessageManager::callAsync ([safe, p, txt] { if (safe != nullptr) { safe->progress = p; safe->progressText = txt; } });
            return true;
        }, err);
        if (flag->load()) return;
        if (! ok) return fail (err);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->progress = -1.0; safe->progressText = "Checking the download..."; } });
        if (! Update::verify (file, a, err)) { file.deleteFile(); return fail (err); }
        juce::File staged;
        if (! Update::stage (k, file, dir.getChildFile ("staged"), staged, err)) return fail (err);
        const auto script = Update::writeScript (k, Update::makeScript (k, Update::currentProcessId(), staged, pl, true), dir);
        if (script == juce::File()) return fail ("Couldn't write the installer script.");
        file.deleteFile();
        juce::MessageManager::callAsync ([safe, script, ver]
        {
            if (safe == nullptr) return;
            safe->progress = 1.0;
            safe->setState (State::installing, "RiffForge will close, install " + ver + " and open again.");
            if (safe->onReadyToInstall) safe->onReadyToInstall (script, ver);
        });
    });
}

// ------------------------------------------------------------------ UI
void UpdatePanel::setState (State s, const juce::String& msg)
{
    state = s;
    message = msg;
    primary.onClick = secondary.onClick = tertiary.onClick = nullptr;
    for (auto* b : { &primary, &secondary, &tertiary }) { b->setVisible (false); b->setEnabled (true); b->setToggleState (false, juce::dontSendNotification); }
    notes.setVisible (s == State::available || s == State::downloading || s == State::installing);
    bar.setVisible (s == State::downloading || s == State::installing);
    auto close = [this] { if (onClose) onClose(); };

    switch (s)
    {
        case State::checking:
            heading = "Checking for updates";
            secondary.setButtonText ("CANCEL"); secondary.onClick = close; secondary.setVisible (true);
            startTimerHz (12);
            break;
        case State::upToDate:
            heading = "You're up to date";
            primary.setButtonText ("OK"); primary.onClick = close; primary.setVisible (true); primary.setToggleState (true, juce::dontSendNotification);
            break;
        case State::available:
        {
            heading = "RiffForge " + release.version + " is available";
            message = "You have " + current + "." + (plan.canInstall ? juce::String() : "\n" + plan.reason);
            if (plan.canInstall)
            {
                primary.setButtonText ("INSTALL UPDATE");
                primary.onClick = [this] { startDownload(); };
            }
            else
            {
                primary.setButtonText ("OPEN DOWNLOAD PAGE");
                primary.onClick = [this] { juce::URL (release.pageUrl.isNotEmpty() ? release.pageUrl : Update::releasesPage()).launchInDefaultBrowser(); };
            }
            primary.setToggleState (true, juce::dontSendNotification);
            secondary.setButtonText ("LATER"); secondary.onClick = close;
            tertiary.setButtonText ("SKIP THIS VERSION");
            tertiary.onClick = [this, close] { props.setValue ("skippedUpdate", release.version); close(); };
            for (auto* b : { &primary, &secondary, &tertiary }) b->setVisible (true);
            break;
        }
        case State::downloading:
            heading = "Updating to RiffForge " + release.version;
            secondary.setButtonText ("CANCEL");
            secondary.onClick = [this] { cancel->store (true); showRelease (release); };
            secondary.setVisible (true);
            startTimerHz (12);
            break;
        case State::installing:
            heading = "Installing RiffForge " + release.version;
            stopTimer();
            break;
        case State::error:
            heading = "Couldn't update";
            primary.setButtonText ("TRY AGAIN");
            primary.onClick = [this] { if (release.valid && Update::compareVersions (release.version, current) > 0) showRelease (release); else startCheck(); };
            secondary.setButtonText ("CLOSE"); secondary.onClick = close;
            tertiary.setButtonText ("OPEN DOWNLOAD PAGE"); tertiary.onClick = [] { juce::URL (Update::releasesPage()).launchInDefaultBrowser(); };
            for (auto* b : { &primary, &secondary, &tertiary }) b->setVisible (true);
            stopTimer();
            break;
    }
    if (s != State::checking && s != State::downloading) stopTimer();
    resized();
    repaint();
}

void UpdatePanel::timerCallback()
{
    ++spin;
    repaint();
}

void UpdatePanel::paint (juce::Graphics& g)
{
    const bool flat = Theme::modern();
    const auto hi = flat ? Theme::accent : Theme::lcd;
    g.fillAll (flat ? Theme::bg : juce::Colour (0xff23252e));
    auto r = getLocalBounds().reduced (26, 22);

    // icon + heading
    auto top = r.removeFromTop (56);
    auto icon = top.removeFromLeft (56).toFloat();
    g.setColour (hi.withAlpha (0.15f)); g.fillEllipse (icon);
    g.setColour (hi); g.drawEllipse (icon.reduced (1), 2.0f);
    juce::Path arrow;
    const auto c = icon.getCentre();
    arrow.startNewSubPath (c.x, c.y - 14); arrow.lineTo (c.x, c.y + 10);
    arrow.startNewSubPath (c.x - 9, c.y + 1); arrow.lineTo (c.x, c.y + 10); arrow.lineTo (c.x + 9, c.y + 1);
    g.strokePath (arrow, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (c.x - 12, c.y + 16, c.x + 12, c.y + 16, 3.0f);
    top.removeFromLeft (16);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawFittedText (heading, top.removeFromTop (30), juce::Justification::bottomLeft, 1);
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (13.5f));
    if (state == State::checking)
    {
        const juce::String dots = juce::String::repeatedString (".", 1 + (spin / 4) % 3);
        g.drawText ("Asking GitHub for the latest version" + dots, top, juce::Justification::topLeft);
    }
    else if (state == State::downloading || state == State::installing)
        g.drawText (state == State::installing ? message : progressText, top, juce::Justification::topLeft);
    else
    {
        auto lines = juce::StringArray::fromLines (message);
        g.drawText (lines[0], top, juce::Justification::topLeft);
        if (lines.size() > 1 && state == State::available)
        {
            g.setColour (Theme::rec.interpolatedWith (Theme::text, 0.25f));
            g.drawFittedText (lines[1], r.removeFromTop (44).withTrimmedTop (8), juce::Justification::topLeft, 3);
        }
        else if (state == State::error || state == State::upToDate)
        {
            g.setColour (Theme::text);
            g.drawFittedText (message, r.withTrimmedTop (24).removeFromTop (120), juce::Justification::topLeft, 6);
        }
    }
    if (notes.isVisible())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold).withKerningFactor (0.12f));
        g.drawText ("WHAT'S NEW", notes.getBounds().translated (0, -18).withHeight (14), juce::Justification::centredLeft);
    }
}

void UpdatePanel::resized()
{
    auto r = getLocalBounds().reduced (26, 22);
    r.removeFromTop (56);
    auto bottom = r.removeFromBottom (36);
    auto toggleRow = r.removeFromBottom (34);
    autoCheck.setBounds (toggleRow.removeFromTop (26));
    if (state == State::available)
        r.removeFromTop (plan.canInstall ? 30 : 62);
    else if (state == State::downloading || state == State::installing)
    {
        bar.setBounds (r.withTrimmedTop (22).removeFromTop (22));
        r.removeFromTop (78);
    }
    notes.setBounds (r.withTrimmedBottom (10));

    // buttons: tertiary on the left, secondary + primary on the right
    auto place = [&bottom] (juce::TextButton& b, bool right)
    {
        if (! b.isVisible()) return;
        const int w = juce::jmax (96, juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)), b.getButtonText()) + 36);
        b.setBounds (right ? bottom.removeFromRight (w) : bottom.removeFromLeft (w));
        if (right) bottom.removeFromRight (10); else bottom.removeFromLeft (10);
    };
    place (primary, true);
    place (secondary, true);
    place (tertiary, false);
}

void UpdatePanel::layoutButtons() { resized(); }
