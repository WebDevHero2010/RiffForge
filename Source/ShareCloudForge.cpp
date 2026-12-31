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
#include <BinaryData.h>

static juce::String megabytes (juce::int64 b) { return juce::String ((double) b / (1024.0 * 1024.0), 1) + " MB"; }

// 2.4.5: "Check before you share" (Marcus: you couldn't see what you'd picked when agreeing, and closing the box
// meant starting again from MIX DOWN). Covers the form; BACK returns to it with everything as it was.
struct ShareCloudForge::Review : juce::Component
{
    juce::Label heading;
    juce::TextEditor text;
    juce::TextButton back { "BACK" }, rules { "READ THE RULES" }, agree { "I AGREE, SHARE IT" };
    Review()
    {
        heading.setText ("CHECK BEFORE YOU SHARE", juce::dontSendNotification);
        heading.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        text.setMultiLine (true, true);
        text.setReadOnly (true);
        text.setCaretVisible (false);
        text.setScrollbarsShown (true);
        text.setFont (juce::FontOptions (13.5f));
        text.setColour (juce::TextEditor::backgroundColourId, Theme::panel2);
        text.setColour (juce::TextEditor::outlineColourId, Theme::line2);
        text.setColour (juce::TextEditor::focusedOutlineColourId, Theme::line2);
        text.setColour (juce::TextEditor::textColourId, Theme::text);
        text.setIndents (10, 8);
        back.setTooltip ("Back to your answers, to change something. Nothing is lost.");
        agree.setTooltip ("Agree to the above and share it now");
        for (auto* c : std::initializer_list<juce::Component*> { &heading, &text, &back, &rules, &agree }) addAndMakeVisible (c);
        setOpaque (true);
    }
    void paint (juce::Graphics& g) override { g.fillAll (Theme::bg); }
    // the answers stand out: headings (all capitals) in the accent colour, "  Label:  value" with the label muted
    void setContent (const juce::String& all)
    {
        text.clear();
        const juce::FontOptions plain (13.5f), bold (13.5f, juce::Font::bold);
        auto put = [this] (const juce::String& s, juce::FontOptions f, juce::Colour c) { text.setFont (f); text.setColour (juce::TextEditor::textColourId, c); text.insertTextAtCaret (s); };
        for (auto& line : juce::StringArray::fromLines (all))
        {
            const auto t = line.trim();
            if (t.isNotEmpty() && t == t.toUpperCase() && t.containsAnyOf ("ABCDEFGHIJKLMNOPQRSTUVWXYZ")) put (line + "\n", bold, Theme::accent);
            else if (line.startsWith ("  ") && ! line.startsWith ("  -") && line.contains (":  "))
            {
                put (line.upToFirstOccurrenceOf (":  ", true, false), plain, Theme::muted);
                put (line.fromFirstOccurrenceOf (":  ", false, false) + "\n", bold, Theme::text);
            }
            else put (line + "\n", plain, Theme::text);
        }
        text.moveCaretToTop (false);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        heading.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        auto keys = r.removeFromBottom (32);
        agree.setBounds (keys.removeFromRight (180));
        keys.removeFromRight (8);
        rules.setBounds (keys.removeFromRight (150));
        back.setBounds (keys.removeFromLeft (100));
        r.removeFromBottom (12);
        text.setBounds (r);
    }
};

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
    for (auto* l : { &titleLbl, &genreLbl, &descLbl, &whatLbl }) l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
    whatLbl.setText ("Share", juce::dontSendNotification);
    riffId = st.riff().id;
    riffName = st.riff().name;
    what.addItem ("The whole song", 1);
    what.addItem ("Just this riff: " + riffName + " (CloudForge Riffs, up to "
                  + juce::String ((int) CloudShare::riffMaxSeconds) + " s)", 2);
    what.setSelectedId (1, juce::dontSendNotification);
    what.setTooltip ("A riff goes in CloudForge's Riffs: the selected riff, played once.");
    what.onChange = [this] { whatChanged(); };
    for (auto* l : { &tuningsLbl, &guitarsLbl }) l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
    tuningsLbl.setText ("Tunings (optional)", juce::dontSendNotification);
    guitarsLbl.setText ("Guitars (optional)", juce::dontSendNotification);
    tunings.addTokens (st.props.getUserSettings()->getValue (pickKey ("Tunings")), "|", {});
    guitars.addTokens (st.props.getUserSettings()->getValue (pickKey ("Guitars")), "|", {});
    tunings.removeEmptyStrings(); guitars.removeEmptyStrings();
    tuningsBtn.onClick = [this] { pickFrom (true); };
    guitarsBtn.onClick = [this] { pickFrom (false); };
    tuningsBtn.setTooltip ("The tunings used in it. Pick as many as apply.");
    guitarsBtn.setTooltip ("The guitars and basses played on it. Pick as many as apply.");
    {   // (the original as "id|artist|title"; "-" when it was unticked)
        const auto saved = juce::StringArray::fromTokens (st.props.getUserSettings()->getValue (pickKey ("Remix")), "|", {});
        if (saved.size() >= 3) original = { saved[0], saved.joinIntoString ("|", 2), saved[1], {}, {}, false };
        remixBox.setToggleState (original.id.isNotEmpty(), juce::dontSendNotification);
    }
    remixBox.setTooltip ("CloudForge links the two songs to each other, and the original's artist can be told about yours.");
    remixBox.onClick = [this] { showRemix(); };
    remixBtn.onClick = [this] { openPicker(); };
    remixLbl.setFont (juce::FontOptions (13.0f));
    remixLbl.setMinimumHorizontalScale (0.8f);
    topics.addTokens (st.props.getUserSettings()->getValue (pickKey ("Topics")), "|", {});
    explicitBox.setToggleState (st.props.getUserSettings()->getBoolValue (pickKey ("Explicit")), juce::dontSendNotification);
    explicitBox.setTooltip ("CloudForge shows an EXPLICIT badge and asks people before it plays. You can change it later on the song's page.");
    explicitBox.onClick = [this] { showPicks(); };
    topicsBtn.setTooltip ("What people should know before they listen. Pick as many as apply.");
    topicsBtn.onClick = [this] { pickTopics(); };
    showPicks();
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this)]
    {   // (CloudForge's current lists; the built-in copy until then)
        auto got = CloudShare::fetchInstruments();
        juce::MessageManager::callAsync ([alive, sp, got]
        {
            if (! alive->load() || sp == nullptr) return;
            sp->instruments = got;
            sp->showPicks();
        });
    });
    titleLbl.setText ("Title", juce::dontSendNotification);
    genreLbl.setText ("Genre", juce::dontSendNotification);
    descLbl.setText ("About this song (optional)", juce::dontSendNotification);
    {   // (what was typed last time for this song, if it wasn't shared: see saveDraft)
        const auto* us = st.props.getUserSettings();
        const auto t = us->getValue (pickKey ("DraftTitle"));
        title.setText (t.isNotEmpty() ? t : st.project.name, false);
        desc.setText (us->getValue (pickKey ("DraftAbout")), false);
        includeProject.setToggleState (us->getBoolValue (pickKey ("DraftRemixing"), false), juce::dontSendNotification);
        if (us->getValue (pickKey ("DraftWhat")) == "riff") what.setSelectedId (2, juce::dontSendNotification);
    }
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
    disconnectBtn.setTooltip ("Disconnect this computer from CloudForge. It also leaves the list on the site (Settings > Connected apps).");
    disconnectBtn.onClick = [this] { disconnect(); };
    openPageBtn.setButtonText ("OPEN THE PAGE AGAIN");
    openPageBtn.onClick = [this] { if (link) juce::URL (link->url).launchInDefaultBrowser(); };
    shareBtn.setButtonText ("SHARE");
    shareBtn.onClick = [this] { share(); };
    closeBtn.setButtonText ("CLOSE");
    closeBtn.onClick = [this] { if (busy) { cancel->store (true); setStatus ("Stopping..."); } else if (onClose) onClose(); };

    for (auto* c : std::initializer_list<juce::Component*> { &heading, &accountLabel, &codeLabel, &note, &status, &connectBtn, &disconnectBtn, &openPageBtn,
                                                             &shareBtn, &closeBtn, &titleLbl, &genreLbl, &descLbl, &title, &genre, &desc, &includeProject, &bar,
                                                             &whatLbl, &what, &tuningsLbl, &guitarsLbl, &tuningsBtn, &guitarsBtn, &explicitBox, &topicsBtn, &remixBox, &remixLbl, &remixBtn })
        addAndMakeVisible (c);
    includeProject.setTooltip ("Off: only the mix and a small file with the song's details (gear, effects, riffs, credits) are sent. "
                               "On: the whole project goes too, and others may share remixes of it.");
    bar.setVisible (false);
    status.setFont (juce::FontOptions (13.0f));
    if (riffMode()) whatChanged();   // (a riff, as last time)
    setSize (580, 706);
    showRemix();
    refreshAccount();
    findOriginal();
    renewKey();
}

ShareCloudForge::~ShareCloudForge()
{
    if (! busy && ! shared) saveDraft();
    alive->store (false);
    cancel->store (true);
}

void ShareCloudForge::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg);
}

void ShareCloudForge::resized()
{
    if (review != nullptr) review->setBounds (getLocalBounds());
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
    whatLbl.setBounds (r.removeFromTop (20));
    what.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);
    titleLbl.setBounds (r.removeFromTop (20));
    title.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);
    genreLbl.setBounds (r.removeFromTop (20));
    genre.setBounds (r.removeFromTop (28).withWidth (260));
    r.removeFromTop (8);
    {
        auto labels = r.removeFromTop (20), row = r.removeFromTop (28);
        const int half = (row.getWidth() - 10) / 2;
        tuningsLbl.setBounds (labels.removeFromLeft (half)); labels.removeFromLeft (10); guitarsLbl.setBounds (labels);
        tuningsBtn.setBounds (row.removeFromLeft (half)); row.removeFromLeft (10); guitarsBtn.setBounds (row);
    }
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
    auto explicitRow = r.removeFromBottom (28);
    topicsBtn.setBounds (explicitRow.removeFromRight (200));
    explicitRow.removeFromRight (8);
    explicitBox.setBounds (explicitRow);
    r.removeFromBottom (6);
    auto remixRow = r.removeFromBottom (32);
    remixBtn.setBounds (remixRow.removeFromRight (200).withSizeKeepingCentre (200, 28));
    remixRow.removeFromRight (8);
    remixLbl.setBounds (remixRow.withTrimmedLeft (18));
    remixBox.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (6);
    if (picker) picker->setBounds (getLocalBounds());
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
    for (auto* c : std::initializer_list<juce::Component*> { &title, &genre, &desc, &includeProject, &shareBtn, &disconnectBtn, &connectBtn, &what, &tuningsBtn, &guitarsBtn, &explicitBox, &remixBox })
        c->setEnabled (! b);
    topicsBtn.setEnabled (! b && explicitBox.getToggleState());
    showRemix();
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

void ShareCloudForge::renewKey()
{
    if (! CloudShare::renewalDue (account, juce::Time::currentTimeMillis())) return;
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this), acc = account]
    {
        const auto n = CloudShare::renewKey (acc);
        juce::MessageManager::callAsync ([alive, sp, n, acc]
        {   // (if the window has gone the new key is dropped unused, and the old one carries on)
            if (! alive->load() || sp == nullptr || sp->account.key != acc.key) return;
            auto& settings = *sp->st.props.getUserSettings();
            if (n.changed) CloudShare::saveAccount (settings, n.account);
            else if (n.signedOut)
            {
                CloudShare::forgetAccount (settings, acc.key);
                sp->setStatus ("This computer isn't connected to CloudForge any more. Press Connect to connect it again.", true);
            }
            else return;
            sp->st.props.saveIfNeeded();
            sp->refreshAccount();
        });
    });
}

// ---------------------------------------------------------------- connecting
void ShareCloudForge::connect()
{
    connectBtn.setEnabled (false);
    setStatus ("Asking CloudForge for a code...");
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this)]
    {
        auto l = CloudShare::startLink();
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
                sp->account = a;
                sp->showRemix();
                sp->findOriginal();
            }
            else sp->setStatus (result == CloudShare::Poll::expired ? juce::String ("The code ran out. Press Connect to get a new one.") : err, true);
            sp->refreshAccount();
        });
    });
}

void ShareCloudForge::disconnect()
{
    const auto was = account;
    CloudShare::saveAccount (*st.props.getUserSettings(), {});
    st.props.saveIfNeeded();
    setStatus ("Disconnecting...");
    refreshAccount();
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this), was]
    {
        const bool done = CloudShare::cancelKey (was);
        juce::MessageManager::callAsync ([alive, sp, done]
        {
            if (! alive->load() || sp == nullptr) return;
            if (done) sp->setStatus ("Disconnected.");
            else sp->setStatus ("Disconnected here, but CloudForge didn't answer: remove it on the site too (Settings > Connected apps).", true);
        });
    });
}

// ---------------------------------------------------------------- sharing
juce::String ShareCloudForge::pickKey (const char* kind) const { return juce::String ("cloudForge") + kind + ":" + st.project.name; }

void ShareCloudForge::showPicks()
{   // (only names on the site's lists count)
    auto keep = [] (juce::StringArray& picked, const juce::StringArray& from)
    {
        juce::StringArray out;
        for (auto& p : picked) for (auto& f : from) if (f.equalsIgnoreCase (p)) out.addIfNotAlreadyThere (f);
        picked = out;
    };
    keep (tunings, instruments.tunings);
    keep (guitars, instruments.guitars);
    while (tunings.size() > instruments.maxTunings) tunings.remove (tunings.size() - 1);
    auto text = [] (const juce::StringArray& a, const char* none) { return a.isEmpty() ? juce::String (none) : a.joinIntoString (", "); };
    tuningsBtn.setButtonText (text (tunings, "Pick tunings..."));
    guitarsBtn.setButtonText (text (guitars, "Pick guitars..."));
    keep (topics, CloudShare::explicitTopicNames());
    topicsBtn.setButtonText (text (topics, "What it's about..."));
    topicsBtn.setEnabled (! busy && explicitBox.getToggleState());
}

// The MIX DOWN box's key, with the CloudForge cloud just left of its words
void ShareCloudForge::addShareKey (juce::AlertWindow& aw, int result)
{   // (the leading spaces make the key wide enough; the logo and words are drawn over it together, centred)
    aw.addButton ("      Share to CloudForge...", result);
    auto* key = dynamic_cast<juce::TextButton*> (aw.getButton (aw.getNumButtons() - 1));
    if (key == nullptr) return;
    struct Logo : juce::Component
    {
        juce::TextButton& key;
        explicit Logo (juce::TextButton& k) : key (k)
        {
            setInterceptsMouseClicks (false, false);
            key.getProperties().set ("textColour", (juce::int64) juce::Colours::transparentBlack.getARGB());   // (the words are drawn here)
        }
        void paint (juce::Graphics& g) override
        {
            const auto img = juce::ImageCache::getFromMemory (BinaryData::cloudforge_mark_png, BinaryData::cloudforge_mark_pngSize);
            const auto base = getLookAndFeel().getTextButtonFont (key, key.getHeight());
            const auto f = Theme::modern() || Theme::soft() ? base : base.withExtraKerningFactor (0.04f);
            const auto words = Theme::label (key.getButtonText().trim());
            const float textW = juce::GlyphArrangement::getStringWidth (f, words);
            const float h = juce::jmin (14.0f, (float) getHeight() - 8.0f), w = std::round (h * (float) img.getWidth() / (float) img.getHeight());
            const float gap = 5.0f, x = std::round (((float) getWidth() - (w + gap + textW)) * 0.5f);
            const float alpha = key.isEnabled() ? 1.0f : 0.4f;
            g.setOpacity (alpha);
            g.drawImage (img, { x, std::round (((float) getHeight() - h) * 0.5f), w, h }, juce::RectanglePlacement::stretchToFit);
            const auto text = Theme::modern() || Theme::soft() ? Theme::text : Theme::keyText;   // (as RFLook draws a key's words)
            g.setColour (text.withMultipliedAlpha (alpha));
            g.setFont (f);
            g.drawText (words, juce::Rectangle<float> (x + w + gap, 0.0f, textW + 6.0f, (float) getHeight()), juce::Justification::centredLeft, false);
        }
    };
    struct Fit : juce::ComponentListener
    {
        juce::Component* logo;
        explicit Fit (juce::Component* l) : logo (l) {}
        void componentMovedOrResized (juce::Component& c, bool, bool) override { logo->setBounds (c.getLocalBounds()); }
        void componentBeingDeleted (juce::Component& c) override { c.removeComponentListener (this); delete logo; delete this; }
    };
    auto* logo = new Logo (*key);
    key->addAndMakeVisible (logo);
    key->addComponentListener (new Fit (logo));
    logo->setBounds (key->getLocalBounds());
}

void ShareCloudForge::PickButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    juce::TextButton::paintButton (g, over, down);
    const auto col = findColour (getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    RFLook::menuArrow (g, getLocalBounds().removeFromRight (18).toFloat().getCentre(), isEnabled() ? col : col.withAlpha (0.4f));
}

void ShareCloudForge::pickTopics()
{   // (one pick at a time: the menu closes after each, as menus do)
    const auto& names = CloudShare::explicitTopicNames();
    juce::PopupMenu m;
    m.addSectionHeader ("What people should know");
    for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, topics.contains (names[i]));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&topicsBtn), [sp = juce::Component::SafePointer<ShareCloudForge> (this)] (int r)
    {
        if (sp == nullptr || r == 0) return;
        const auto n = CloudShare::explicitTopicNames()[r - 1];
        if (sp->topics.contains (n)) sp->topics.removeString (n); else sp->topics.add (n);
        sp->showPicks();
    });
}

void ShareCloudForge::pickFrom (bool tuningList)
{   // a menu with ticks: each pick ticks or unticks one and closes it (open it again for another)
    auto& picked = tuningList ? tunings : guitars;
    const auto& from = tuningList ? instruments.tunings : instruments.guitars;
    juce::PopupMenu m;
    m.addSectionHeader (tuningList ? "Tunings used (up to " + juce::String (instruments.maxTunings) + ")" : juce::String ("Guitars used"));
    for (int i = 0; i < from.size(); ++i)
        m.addItem (i + 1, from[i], picked.contains (from[i]) || picked.size() < (tuningList ? instruments.maxTunings : 99), picked.contains (from[i]));
    m.addSeparator();
    m.addItem (1000, "Clear", ! picked.isEmpty());
    auto* btn = tuningList ? &tuningsBtn : &guitarsBtn;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (btn),
                     [sp = juce::Component::SafePointer<ShareCloudForge> (this), tuningList] (int r)
                     {
                         if (sp == nullptr || r == 0) return;
                         auto& list = tuningList ? sp->tunings : sp->guitars;
                         const auto& names = tuningList ? sp->instruments.tunings : sp->instruments.guitars;
                         if (r == 1000) list.clear();
                         else if (const auto n = names[r - 1]; list.contains (n)) list.removeString (n);
                         else list.add (n);
                         sp->showPicks();
                     });
}

void ShareCloudForge::showRemix()
{
    const bool on = remixBox.getToggleState(), picked = original.id.isNotEmpty();
    remixBtn.setButtonText (picked ? "CHANGE THE ORIGINAL..." : "PICK THE ORIGINAL...");
    remixBtn.setEnabled (on && ! busy && account.connected());
    remixBtn.setTooltip (account.connected() ? "Search CloudForge for the song, or pick it from your favorites." : "Connect to CloudForge first.");
    remixLbl.setText (! on ? juce::String() : picked ? original.shownName() : "Which song?", juce::dontSendNotification);
    remixLbl.setTooltip (on && picked ? original.shownName() : juce::String());
    remixLbl.setColour (juce::Label::textColourId, picked ? Theme::text : Theme::muted);
}

void ShareCloudForge::findOriginal()
{   // (only for a downloaded project, and not over a choice made before)
    if (st.project.sharedId.isEmpty() || ! account.connected() || st.props.getUserSettings()->getValue (pickKey ("Remix")).isNotEmpty()) return;
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<ShareCloudForge> (this), acc = account, id = st.project.sharedId]
    {
        const auto found = CloudShare::findRemixSource (acc, id);
        if (! found || found->username == acc.username) return;   // (your own song, downloaded again, isn't a remix)
        juce::MessageManager::callAsync ([alive, sp, found]
        {
            if (! alive->load() || sp == nullptr || sp->busy || sp->remixBox.getToggleState() || sp->original.id.isNotEmpty()) return;
            sp->original = *found;
            sp->remixBox.setToggleState (true, juce::dontSendNotification);
            sp->showRemix();
            sp->setStatus ("The original is filled in: this song's project was downloaded from CloudForge.");
        });
    });
}

void ShareCloudForge::openPicker()
{
    picker = std::make_unique<RemixPicker> (account);
    auto close = [sp = juce::Component::SafePointer<ShareCloudForge> (this)]
    {   // (after the click that asked for it has finished)
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) { sp->picker.reset(); if (sp->remixBtn.isShowing()) sp->remixBtn.grabKeyboardFocus(); } });
    };
    picker->onClose = close;
    picker->onPick = [this, close] (const CloudShare::RemixSource& s) { original = s; showRemix(); setStatus ({}); close(); };
    addAndMakeVisible (*picker);
    picker->setBounds (getLocalBounds());
    picker->search();
}

void ShareCloudForge::showRemixForTesting (bool picking)
{
    const auto found = CloudShare::parseRemixSources (juce::JSON::parse (R"({"songs":[
        {"id":"1","title":"Copper Sky","artist":"Ben R","genre":"Blues","play_count":96},
        {"id":"2","title":"Burn It Down","artist":"Cass Lowe","genre":"Metal","play_count":128,"explicit":true},
        {"id":"3","title":"Low Tide","artist":"Mara V","genre":"Rock","play_count":1,"kind":"riff"}]})"));
    original = found.songs.front();
    remixBox.setToggleState (true, juce::dontSendNotification);
    showRemix();
    picker.reset();
    if (! picking) return;
    picker = std::make_unique<RemixPicker> (account);
    addAndMakeVisible (*picker);
    picker->setBounds (getLocalBounds());
    picker->show (found);
}

std::vector<juce::String> ShareCloudForge::segments() const
{
    if (! riffMode()) return st.project.songSegments();
    if (st.project.findRiff (riffId) == nullptr) return {};
    return { riffId };
}

void ShareCloudForge::whatChanged()
{   // a riff: its name for the title (unless one was typed), and the words to match
    const bool r = riffMode();
    const auto t = title.getText().trim();
    if (t.isEmpty() || t == st.project.name || t == riffName) title.setText (r ? riffName : st.project.name, false);
    descLbl.setText (r ? "About this riff (optional)" : "About this song (optional)", juce::dontSendNotification);
    note.setText (juce::String (r ? "Shares this riff, played once," : "Shares the whole song,") + " turned to -14 LUFS like streaming sites, as OGG ("
                  + juce::String (CloudShare::oggKbps) + " kbps), with its waveform. It goes public on "
                  + CloudShare::siteUrl().fromFirstOccurrenceOf ("//", false, false) + " straight away.", juce::dontSendNotification);
    includeProject.setButtonText (r ? "Allow remixing: adds the riff as a RiffForge project, for anyone to download (25 MB at most)"
                                    : "Allow remixing: adds the RiffForge project, for anyone to download (25 MB at most)");
    setStatus ({});
}

void ShareCloudForge::share()
{
    const bool riff = riffMode();
    if (title.getText().trim().isEmpty()) { setStatus (riff ? "Give the riff a title first." : "Give the song a title first.", true); title.grabKeyboardFocus(); return; }
    if (genre.getSelectedId() == 0) { setStatus ("Pick a genre first (or Other).", true); genre.showPopup(); return; }
    if (remixBox.getToggleState() && original.id.isEmpty()) { setStatus ("Pick the song it's a remix of, or untick the remix box.", true); return; }
    const auto segs = segments();
    if (segs.empty()) { setStatus (riff ? "That riff isn't in the song any more. Pick the whole song, or reopen this window." : "The song is empty. Add riffs to the song first.", true); return; }
    if (riff)
        if (auto* r = st.project.findRiff (riffId))
            if (const double secs = st.project.riffSeconds (*r); secs > CloudShare::riffMaxSeconds + 0.05)
            {
                setStatus ("This riff is " + juce::String (secs, 1) + " s long. CloudForge riffs can be up to " + juce::String ((int) CloudShare::riffMaxSeconds)
                           + " s: use fewer bars, or share the whole song.", true);
                return;
            }
    // 2.4.5: before every upload, show your answers and what's sent, and have it agreed to (Marcus)
    saveDraft();
    showReview (true);
}

void ShareCloudForge::showReview (bool show)
{
    if (! show) { review.reset(); return; }
    review = std::make_unique<Review>();
    review->setContent (reviewText());
    review->back.onClick = [this] { showReview (false); };
    review->rules.onClick = [] { juce::URL (CloudShare::siteUrl() + "/rules").launchInDefaultBrowser(); };
    review->agree.onClick = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ShareCloudForge> (this)]
                                     { if (sp == nullptr) return; sp->showReview (false); sp->upload(); }); };
    addAndMakeVisible (*review);
    review->setBounds (getLocalBounds());
    review->agree.grabKeyboardFocus();
}

juce::String ShareCloudForge::reviewText() const
{
    const bool riff = riffMode();
    auto orNone = [] (const juce::String& s) { return s.trim().isNotEmpty() ? s.trim() : juce::String ("(none)"); };
    const bool ringOut = (Export::Ending) juce::jlimit (0, Export::endingNames().size() - 1, st.props.getUserSettings()->getIntValue ("exportEnding", 0))
                         == Export::Ending::ringOut;
    juce::String t;
    t << "YOUR ANSWERS\n"
      << "  Sharing:  " << (riff ? "just the riff \"" + riffName + "\" (CloudForge Riffs)" : juce::String ("the whole song")) << "\n"
      << "  Title:  " << title.getText().trim() << "\n"
      << "  Genre:  " << orNone (genre.getText()) << "\n"
      << "  Tunings:  " << orNone (tunings.joinIntoString (", ")) << "\n"
      << "  Guitars:  " << orNone (guitars.joinIntoString (", ")) << "\n"
      << "  Explicit:  " << (explicitBox.getToggleState() ? "yes" + (topics.isEmpty() ? juce::String() : " (" + topics.joinIntoString (", ") + ")") : juce::String ("no")) << "\n"
      << "  Remix of:  " << (remixBox.getToggleState() && original.id.isNotEmpty() ? original.shownName() : juce::String ("(not a remix)")) << "\n"
      << "  Allow remixing:  " << (includeProject.getToggleState() ? "yes, the project can be downloaded" : "no") << "\n"
      << "  Ending:  " << (ringOut ? "lets it ring out (up to 2 s), as picked in MIX DOWN" : "exact length, as picked in MIX DOWN") << "\n"
      << "  About it:  " << (desc.getText().trim().isNotEmpty() ? "\n" + desc.getText().trim() : juce::String ("(nothing written)")) << "\n\n"
      << "Press BACK to change anything.\n\n"
      << CloudShare::uploadSummary (includeProject.getToggleState(), account.connected() ? account.shownName() : juce::String(),
                                    st.project.importedFrom.isObject(), riff,
                                    explicitBox.getToggleState(), topics, remixBox.getToggleState() ? original : CloudShare::RemixSource());
    return t;
}

void ShareCloudForge::saveDraft() const
{
    auto* us = st.props.getUserSettings();
    us->setValue (pickKey ("DraftTitle"), title.getText().trim() == st.project.name ? juce::String() : title.getText().trim());
    us->setValue (pickKey ("DraftAbout"), desc.getText());
    us->setValue (pickKey ("DraftRemixing"), includeProject.getToggleState());
    us->setValue (pickKey ("DraftWhat"), riffMode() ? "riff" : "song");
}

void ShareCloudForge::forgetDraft() const
{
    auto* us = st.props.getUserSettings();
    for (auto* k : { "DraftTitle", "DraftAbout", "DraftRemixing", "DraftWhat" }) us->removeValue (pickKey (k));
}

void ShareCloudForge::upload()
{
    if (busy) return;
    const auto segs = segments();
    if (segs.empty()) return;
    const bool riff = riffMode();
    st.props.getUserSettings()->setValue ("cloudForgeGenre", genre.getText().trim());

    CloudShare::Song song;
    song.title = title.getText().trim();
    song.genre = genre.getText().trim();
    song.description = desc.getText().trim();
    song.riff = riff;
    song.tunings = tunings;
    song.guitars = guitars;
    song.explicitSong = explicitBox.getToggleState();
    song.explicitTopics = topics;
    st.props.getUserSettings()->setValue (pickKey ("Explicit"), song.explicitSong);
    st.props.getUserSettings()->setValue (pickKey ("Topics"), topics.joinIntoString ("|"));
    st.props.getUserSettings()->setValue (pickKey ("Tunings"), tunings.joinIntoString ("|"));
    st.props.getUserSettings()->setValue (pickKey ("Guitars"), guitars.joinIntoString ("|"));
    if (remixBox.getToggleState()) song.remixOf = original.id;
    if (remixBox.getToggleState() || original.id.isNotEmpty())
        st.props.getUserSettings()->setValue (pickKey ("Remix"), remixBox.getToggleState() ? original.id + "|" + original.artist.replaceCharacter ('|', '/') + "|" + original.title : juce::String ("-"));
    if (auto* r = riff ? st.project.findRiff (riffId) : nullptr)
    {
        song.riffBars = r->bars;
        song.riffMeter = juce::String (r->beatsPerBar) + "/" + juce::String (r->beatUnit);
    }
    if (auto* first = st.project.findRiff (segs.front())) song.tempoBpm = first->bpm;

    cancel->store (false);
    progress = 0;
    setBusy (true);
    auto proj = std::make_shared<Project> (st.project);
    const bool withProject = includeProject.getToggleState();
    const auto acc = account;
    auto* eng = &engine;
    const bool ringOut = (Export::Ending) juce::jlimit (0, Export::endingNames().size() - 1, st.props.getUserSettings()->getIntValue ("exportEnding", 0))
                         == Export::Ending::ringOut;
    juce::Thread::launch ([alive = alive, cancel = cancel, sp = juce::Component::SafePointer<ShareCloudForge> (this), proj, segs, song, withProject, acc, eng, ringOut,
                           only = riff ? juce::StringArray (segs.front()) : juce::StringArray()]() mutable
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
        auto finish = [alive, sp, key = acc.key, riff = song.riff] (CloudShare::Result r)
        {
            juce::MessageManager::callAsync ([alive, sp, r, key, riff]
            {
                if (! alive->load() || sp == nullptr) return;
                if (r.signedOut) CloudShare::forgetAccount (*sp->st.props.getUserSettings(), key);
                sp->setBusy (false);
                if (r.ok)
                {
                    sp->shared = true;
                    sp->forgetDraft();   // (shared: next time starts fresh)
                    sp->setStatus (riff ? "Shared! Opening the riff's page." : "Shared! Opening the song's page.");
                    juce::URL (r.url).launchInDefaultBrowser();
                }
                else sp->setStatus (r.error, true);
            });
        };

        if (withProject)   // (the artist can turn remixing off for all their songs on the site: that wins, so don't send the project for nothing)
            if (const auto s = CloudShare::storage (acc); s.error.isEmpty() && ! s.allowRemixes)
            {
                CloudShare::Result off;
                off.error = "Remixing is off for all your songs on CloudForge. Untick Allow remixing, or turn it on in Settings on the site.";
                finish (off);
                return;
            }
        juce::TemporaryFile oggTmp (".ogg"), peaksTmp (".json"), projectTmp (".riffforge");
        CloudShare::Files files { oggTmp.getFile(), peaksTmp.getFile(), {} };
        CloudShare::Result res;
        {
            // the mix, at -14 LUFS (peaks held under -1 dB), as OGG, and its waveform
            const double sr = 44100.0;
            juce::AudioBuffer<float> buf;
            const juce::String rendering = song.riff ? "Rendering the riff" : "Rendering the song";
            say (rendering, 0.0);
            RenderTail tail;   // (ends as MIX DOWN's Ending menu says: exactly the song's length, or rung out, 2 s at most)
            tail.untilQuiet = ringOut;
            if (! eng->renderSong (*proj, segs, -1, sr, buf, [say, cancel, rendering] (double f) { say (rendering, 0.4 * f); return ! cancel->load(); }, &tail))
            {
                res.error = cancel->load() ? "Cancelled." : "Couldn't render the song.";
                finish (res);
                return;
            }
            // (trimmed before it's turned up, so the quiet end is judged at the level it was mixed at, as MIX DOWN does)
            if (ringOut) CloudShare::trimSilentEnd (buf, sr, tail.musicEnds, song.riff ? CloudShare::riffMaxSeconds + 0.9 : 0.0);
            else Export::cutTo (buf, Export::endingLength (buf, sr, tail.musicEnds, Export::Ending::exactLength), sr, false);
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
        prepareForSharing (*proj);   // (2.4.5: no folders or file names from this computer)
        if (withProject && ! cancel->load())
        {
            say ("Packing the project", 0.5);
            proj->sharedId = song.sharedId = juce::Uuid().toDashedString();   // (so a remix made from the download finds this song)
            juce::String err;
            if (! saveProjectFile (*proj, projectTmp.getFile(), err, only.isEmpty() ? nullptr : &only)) { res.error = "Couldn't pack the project: " + err; finish (res); return; }
            if (projectTmp.getFile().getSize() > CloudShare::maxProjectBytes)
            {
                res.error = "The project is " + megabytes (projectTmp.getFile().getSize()) + "; CloudForge takes projects up to "
                          + megabytes (CloudShare::maxProjectBytes) + ". Untick Allow remixing to share just the song.";
                finish (res);
                return;
            }
            files.project = projectTmp.getFile();
        }
        if (cancel->load()) { res.error = "Cancelled."; finish (res); return; }
        song.allowRemix = withProject;
        if (! withProject) song.projectInfo = projectJson (*proj, only.isEmpty() ? nullptr : &only, true);   // (2.4.5: the song's details, without the project)
        res = CloudShare::share (acc, song, files, [say] (const juce::String& s, double p) { say (s, 0.55 + 0.45 * p); },
                                 [cancel] { return cancel->load(); });
        finish (res);
    });
}
