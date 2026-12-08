// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "ToneBrowser.h"
#include <BinaryData.h>

namespace T3kBrand
{
juce::Image logo() { return juce::ImageCache::getFromMemory (BinaryData::tone3000_logo_png, BinaryData::tone3000_logo_pngSize); }
juce::Image mark() { return juce::ImageCache::getFromMemory (BinaryData::t3k_mark_png, BinaryData::t3k_mark_pngSize); }
void draw (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r, bool centred)
{
    if (! img.isValid() || r.isEmpty()) return;
    const float scale = juce::jmin (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight());
    auto dst = juce::Rectangle<float> ((float) img.getWidth() * scale, (float) img.getHeight() * scale);
    dst = centred ? dst.withCentre (r.getCentre()) : dst.withPosition (r.getX(), r.getCentreY() - dst.getHeight() / 2);
    juce::Graphics::ScopedSaveState ss (g);
    g.setOpacity (1.0f);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (img, dst, juce::RectanglePlacement::stretchToFit);
}
}

static constexpr int kRowH = 84, kSideW = 196;

static juce::Colour hi() { return Theme::modern() ? Theme::accent : Theme::lcd; }
static juce::Colour card() { return Theme::modern() ? Theme::panel : juce::Colour (0xff1a1c26); }
static juce::Colour windowBg() { return Theme::modern() ? Theme::bg : juce::Colour (0xff23252e); }
static void ghost (juce::Button& b) { b.getProperties().set ("ghost", true); }

static juce::String countText (int n)
{
    if (n >= 1000000) return juce::String (n / 1000000.0, 1) + "M";
    if (n >= 10000) return juce::String (n / 1000) + "k";
    if (n >= 1000) return juce::String (n / 1000.0, 1) + "k";
    return juce::String (n);
}

static void drawBadge (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour c)
{
    g.setColour (c.withAlpha (0.16f)); g.fillRoundedRectangle (r, 6);
    g.setColour (c); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1.0f);
    g.setFont (juce::FontOptions (r.getHeight() > 30 ? 15.0f : 10.5f, juce::Font::bold).withKerningFactor (0.06f));
    g.drawText (text, r, juce::Justification::centred);
}

static void drawT3kMark (juce::Graphics& g, juce::Rectangle<float> r)
{
    // the T3K mark on pictures of tones that came from TONE3000
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r, 3);
    T3kBrand::draw (g, T3kBrand::mark(), r.reduced (2.0f, 1.5f), true);
}

// ------------------------------------------------------------------ sidebar tab
struct ToneBrowserPanel::TabButton : public juce::Button
{
    TabButton (const juce::String& id, const juce::String& label) : juce::Button (label), tabId (id) { setWantsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat();
        if (selected) { g.setColour (hi().withAlpha (0.18f)); g.fillRoundedRectangle (r, 6); g.setColour (hi()); g.fillRoundedRectangle (r.withWidth (3), 1.5f); }
        else if (over) { g.setColour (Theme::text.withAlpha (0.06f)); g.fillRoundedRectangle (r, 6); }
        g.setColour (selected ? Theme::text : Theme::text.withAlpha (0.78f));
        g.setFont (juce::FontOptions (13.5f, selected ? juce::Font::bold : juce::Font::plain));
        g.drawText (getName(), r.withTrimmedLeft (12), juce::Justification::centredLeft);
    }
    juce::String tabId; bool selected = false;
};

// ------------------------------------------------------------------ one tone
struct ToneBrowserPanel::Row : public juce::Component
{
    Row (ToneBrowserPanel& p, const ToneInfo& t) : panel (p), local (t), isLocal (true) { init(); }
    Row (ToneBrowserPanel& p, const T3k::Tone& t) : panel (p), remote (t), isLocal (false) { init(); }

    void init()
    {
        for (auto* b : { &primary, &secondary }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        ghost (secondary);
        for (auto* h : { &page, &lic, &creator })
        {
            h->setColour (juce::HyperlinkButton::textColourId, hi());
            h->setFont (juce::FontOptions (12.0f), false, juce::Justification::centredLeft);
            addChildComponent (h);
        }
        const auto url = isLocal ? local.url : remote.url;
        if (url.isNotEmpty()) { page.setButtonText (isLocal ? "Page" : "View on TONE3000"); page.setURL (juce::URL (url)); page.setVisible (true); }
        const auto licCode = isLocal ? local.license : remote.license;
        if (licCode.isNotEmpty())
        {
            lic.setButtonText (isLocal && local.source != "tone3000" ? licCode : T3k::licenseLabel (licCode));
            lic.setURL (juce::URL (licCode.startsWith ("cc") ? "https://creativecommons.org/licenses/" : (isLocal && local.source == "example" ? local.url : juce::String (T3k::siteUrl) + "/terms")));
            if (licCode.startsWith ("cc-")) lic.setURL (juce::URL ("https://creativecommons.org/licenses/" + licCode.substring (3) + "/4.0/"));
            if (licCode == "cco" || licCode == "cc0") lic.setURL (juce::URL ("https://creativecommons.org/publicdomain/zero/1.0/"));
            lic.setVisible (true);
        }
        if (! isLocal && remote.user.url.isNotEmpty())
        {
            creator.setButtonText (remote.user.credit());
            creator.setURL (juce::URL (remote.user.url));
            creator.setVisible (true);
        }
        juce::Component::SafePointer<Row> safe (this);
        const auto img = isLocal ? local.image : remote.image;
        if (img.isNotEmpty()) T3k::Session::get().image (img, [safe] (juce::Image i) { if (safe) { safe->picture = i; safe->repaint(); } });
        if (! isLocal && remote.user.avatar.isNotEmpty())
            T3k::Session::get().image (remote.user.avatar, [safe] (juce::Image i) { if (safe) { safe->avatar = i; safe->repaint(); } });
        update();
    }

    juce::String slot() const
    {
        const auto fmt = isLocal ? local.type : remote.format;
        return fmt == "ir" ? "cab" : "amp";
    }

    void update()
    {
        if (isLocal)
        {
            primary.setButtonText (slot() == "cab" ? "USE AS CAB" : "USE AS AMP");
            secondary.setButtonText ("REMOVE");
            secondary.setVisible (local.source != "example");
            primary.onClick = [this] { if (panel.onUse) panel.onUse (local, slot()); };
            secondary.onClick = [this]
            {
                const auto id = local.id, name = local.name;
                juce::Component::SafePointer<ToneBrowserPanel> safe (&panel);
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Remove \"" + name + "\"?",
                    "It's deleted from your tone library. Songs that use it will play the classic " + juce::String (slot() == "cab" ? "cab" : "amp") + " until you add it again.",
                    "REMOVE", "KEEP", &panel, juce::ModalCallbackFunction::create ([safe, id, name] (int r)
                    {
                        if (r != 1 || safe == nullptr) return;
                        juce::String err;
                        if (ToneLibrary::get().remove (id, err)) safe->st.say ("Removed " + name);
                        else if (err.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't remove it", err);
                    }));
            };
            return;
        }
        inLibrary.reset();
        for (auto& t : ToneLibrary::get().list()) if (t.t3kTone == remote.id) { inLibrary = t; break; }
        const bool playable = remote.format == "nam" || remote.format == "ir";
        if (inLibrary) primary.setButtonText (slot() == "cab" ? "USE AS CAB" : "USE AS AMP");
        else if (downloading) primary.setButtonText ("GETTING...");
        else primary.setButtonText (playable ? "GET" : "NOT A NAM / IR");
        primary.setEnabled (! downloading && (playable || inLibrary.has_value()));
        secondary.setVisible (false);
        primary.onClick = [this]
        {
            if (inLibrary) { if (panel.onUse) panel.onUse (*inLibrary, slot()); return; }
            downloading = true; update();
            juce::Component::SafePointer<Row> safe (this);
            AppState* s = &panel.st;
            const auto title = remote.title;
            T3k::Session::get().download (remote, [safe, s, title] (juce::String id, juce::String err)
            {
                if (err.isNotEmpty()) s->toast ("Couldn't get " + title + ": " + err, {}, {});
                else if (id.isNotEmpty()) s->say ("Added " + title + " to your tones");
                if (safe) { safe->downloading = false; safe->update(); }
            }, panel.archFilter != "1");
        };
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 12);
        auto right = r.removeFromRight (150);
        primary.setBounds (right.removeFromTop (28));
        right.removeFromTop (6);
        secondary.setBounds (right.removeFromTop (24));
        auto links = getLocalBounds().reduced (12, 10).withTrimmedRight (166).withTrimmedLeft (kRowH - 4 + 8).removeFromBottom (18);
        if (lic.isVisible()) { lic.setBounds (links.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.0f), lic.getButtonText()) + 8)); links.removeFromLeft (14); }
        if (page.isVisible()) page.setBounds (links.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.0f), page.getButtonText()) + 8));
        // the creator's name sits on the second line, after "by" and their picture (see paint)
        if (creator.isVisible())
        {
            const int subW = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.5f), subtitle() + "  by ");
            const int nameW = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.0f), creator.getButtonText()) + 8;
            creator.setBounds (kRowH + 16 + subW + 18, 32, juce::jmin (nameW, getWidth() - 166 - (kRowH + 16 + subW + 18) - 90), 20);
        }
    }

    juce::String subtitle() const
    {
        if (isLocal)
        {
            juce::StringArray bits;
            bits.add (local.type == "ir" ? "Cab IR" : local.arch == "A2" ? "NAM2 capture" : local.arch == "A1" ? "NAM capture" : "NAM capture");
            if (local.gear.isNotEmpty() && local.type != "ir") bits.add (T3k::gearLabel (local.gear));
            if (local.source == "tone3000") bits.add ("from TONE3000");
            else if (local.source == "example") bits.add ("comes with RiffForge");
            else bits.add ("your file");
            return bits.joinIntoString ("  \xc2\xb7  ");
        }
        juce::StringArray bits;
        if (remote.gear.isNotEmpty()) bits.add (T3k::gearLabel (remote.gear));
        bits.add (T3k::formatLabel (remote.format));
        return bits.joinIntoString ("  \xc2\xb7  ");
    }

    void paint (juce::Graphics& g) override
    {
        auto c = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (card()); g.fillRoundedRectangle (c, 8);
        g.setColour (Theme::line); g.drawRoundedRectangle (c, 8, 1.0f);

        auto pic = juce::Rectangle<float> (12, 12, (float) kRowH - 24, (float) kRowH - 24);
        if (picture.isValid())
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addRoundedRectangle (pic, 6); g.reduceClipRegion (clip);
            g.setOpacity (1.0f);
            g.drawImage (picture, pic, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        }
        else
        {
            const auto type = isLocal ? local.type : remote.format;
            const auto archTxt = isLocal ? local.arch : juce::String();
            drawBadge (g, pic, type == "ir" ? "IR" : archTxt == "A2" ? "NAM2" : "NAM", type == "ir" ? Theme::ok : hi());
        }
        if (! isLocal || local.source == "tone3000") drawT3kMark (g, juce::Rectangle<float> (pic.getRight() - 32, pic.getBottom() - 15, 30, 13));

        auto r = getLocalBounds().reduced (12, 10).withTrimmedLeft (kRowH - 4 + 8).withTrimmedRight (166);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawFittedText (isLocal ? local.name : remote.title, r.removeFromTop (22), juce::Justification::centredLeft, 1, 0.8f);

        auto line = r.removeFromTop (20);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.5f));
        juce::String sub = subtitle();
        if (isLocal && local.creator.isNotEmpty()) sub << "  \xc2\xb7  by " << local.creator;
        if (! isLocal) sub << "  by ";
        const int subW = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.5f), sub);
        g.drawText (sub, line, juce::Justification::centredLeft);
        if (! isLocal)
        {
            auto av = juce::Rectangle<float> ((float) line.getX() + subW + 2, (float) line.getCentreY() - 7, 14, 14);
            if (avatar.isValid())
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path p; p.addEllipse (av); g.reduceClipRegion (p);
                g.setOpacity (1.0f);
                g.drawImage (avatar, av, juce::RectanglePlacement::fillDestination);
            }
            else { g.setColour (Theme::muted.withAlpha (0.4f)); g.fillEllipse (av); }
            if (! creator.isVisible())
            {
                g.setColour (Theme::muted);
                g.drawText (remote.user.credit(), line.withTrimmedLeft (subW + 20), juce::Justification::centredLeft);
            }
            g.setColour (Theme::muted);
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x93 ")) + countText (remote.downloads) + "   "
                            + juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xa5 ")) + countText (remote.favorites),
                        line, juce::Justification::centredRight);
        }
        else if (local.genres.size() > 0)
        {
            g.drawText (local.genres.joinIntoString (", ").substring (0, 40), line, juce::Justification::centredRight);
        }
        if (! lic.isVisible() && ! page.isVisible() && isLocal)
        {
            g.setColour (Theme::muted.withAlpha (0.8f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (ToneLibrary::get().getRoot().getChildFile (local.file).getFileName(), r.removeFromBottom (18), juce::Justification::centredLeft);
        }
        if (! isLocal && inLibrary)
        {
            auto pr = juce::Rectangle<float> ((float) getWidth() - 162, (float) getHeight() - 30, 150, 18);
            g.setColour (Theme::ok);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText ("IN YOUR TONES", pr, juce::Justification::centred);
        }
    }

    ToneBrowserPanel& panel;
    ToneInfo local; T3k::Tone remote;
    bool isLocal, downloading = false;
    std::optional<ToneInfo> inLibrary;
    juce::Image picture, avatar;
    juce::TextButton primary, secondary;
    juce::HyperlinkButton page, lic, creator;
};

// ------------------------------------------------------------------ panel
ToneBrowserPanel::ToneBrowserPanel (AppState& s) : st (s)
{
    auto addTab = [this] (const juce::String& id, const juce::String& label)
    {
        auto* b = tabs.add (new TabButton (id, label));
        b->onClick = [this, id] { showTab (id); };
        addAndMakeVisible (b);
    };
    addTab ("my-all", "All my tones");
    addTab ("my-nam", "Amps (NAM)");
    addTab ("my-ir", "Cabs (IR)");
    addTab ("t3k-trending", "Trending");
    addTab ("t3k-latest", "Latest");
    if (T3k::genreBrowsing)
        for (auto& g : T3k::genres()) addTab ("genre-" + g, g);
    addTab ("t3k-fav", "My favorites");
    addTab ("t3k-dl", "My downloads");
    addTab ("t3k-created", "My uploads");

    for (juce::TextButton* b : std::initializer_list<juce::TextButton*> { &signInBtn, &codeBtn, &signOutBtn, &addBtn, &starterBtn, &prevBtn, &nextBtn, &pickerBtn, &folderBtn, &closeBtn, &splashSignIn })
    { b->setWantsKeyboardFocus (false); addChildComponent (b); }
    for (juce::TextButton* b : std::initializer_list<juce::TextButton*> { &codeBtn, &signOutBtn, &prevBtn, &nextBtn, &folderBtn }) ghost (*b);
    addAndMakeVisible (view);
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    powered.setTooltip (T3k::siteUrl);
    powered.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (powered);

    arch.addItem ("NAM2 + NAM", 1); arch.addItem ("NAM2 (A2) only", 2); arch.addItem ("NAM (A1) only", 3);
    arch.setSelectedId (1, juce::dontSendNotification);
    arch.setTooltip ("NAM2 (A2) captures are newer and lighter on your computer; NAM (A1) is the original format. RiffForge plays both.");
    arch.onChange = [this] { archFilter = arch.getSelectedId() == 2 ? "2" : arch.getSelectedId() == 3 ? "1" : "both"; load (1); };
    addChildComponent (arch);

    signInBtn.onClick = splashSignIn.onClick = [] { T3k::Session::get().signIn(); };
    signInBtn.setTooltip ("Opens TONE3000 in your browser. Approve RiffForge there and you'll come straight back.");
    codeBtn.setTooltip ("Use this if your browser doesn't bring you back to RiffForge after signing in");
    codeBtn.onClick = [this]
    {
        juce::Component::SafePointer<ToneBrowserPanel> safe (this);
        T3k::Session::get().signInWithCode (
            [safe] (juce::String code, juce::String url)
            {
                if (safe == nullptr) return;
                safe->codeShown = code;
                juce::URL (url).launchInDefaultBrowser();
                safe->repaint();
            },
            [safe] (juce::String err)
            {
                if (safe == nullptr) return;
                safe->codeShown = {};
                if (err.isNotEmpty()) safe->st.toast (err, {}, {});
                safe->repaint();
            });
    };
    signOutBtn.onClick = [] { T3k::Session::get().signOut(); };
    addBtn.onClick = [this] { addFiles(); };
    addBtn.setTooltip ("Add your own .nam captures (NAM and NAM2) and .wav cab impulse responses");
    starterBtn.setTooltip ("Downloads a few of TONE3000's trending amp captures and cab IRs, so you can start playing");
    starterBtn.onClick = [this]
    {
        if (! signedIn()) { st.say ("Sign in to TONE3000 first (it's free)"); showTab ("t3k-trending"); return; }
        starterBtn.setEnabled (false);
        juce::Component::SafePointer<ToneBrowserPanel> safe (this);
        AppState* s = &st;
        getStarterTones (st, [safe] (juce::String p) { if (safe) safe->starterBtn.setButtonText (p); },
            [safe, s] (int got, juce::String err)
            {
                if (err.isNotEmpty()) s->toast ("Starter tones: " + err, {}, {});
                else s->say ("Added " + juce::String (got) + " starter tones. Pick one with USE AS AMP");
                if (safe) { safe->starterBtn.setEnabled (true); safe->starterBtn.setButtonText ("GET STARTER TONES"); safe->showTab ("my-all"); }
            });
    };
    prevBtn.onClick = [this] { if (page > 1) load (page - 1); };
    nextBtn.onClick = [this] { if (page < totalPages) load (page + 1); };
    pickerBtn.setTooltip ("Opens TONE3000's full catalogue in your browser. Pick a tone there and it comes back to RiffForge");
    pickerBtn.onClick = [this] { if (! signedIn()) T3k::Session::get().signIn(); else T3k::Session::get().openPicker(); };
    folderBtn.onClick = [] { auto f = ToneLibrary::get().getRoot(); f.createDirectory(); f.startAsProcess(); };
    folderBtn.setTooltip ("Show where your captures and IRs are kept");
    closeBtn.onClick = [this] { if (onClose) onClose(); };

    ToneLibrary::get().addChangeListener (this);
    T3k::Session::get().addChangeListener (this);
    setSize (980, 720);
    updateHeader();
    showTab ("my-all");
}

ToneBrowserPanel::~ToneBrowserPanel()
{
    T3k::Session::get().cancelCodeSignIn();
    ToneLibrary::get().removeChangeListener (this);
    T3k::Session::get().removeChangeListener (this);
}

void ToneBrowserPanel::changeListenerCallback (juce::ChangeBroadcaster* b)
{
    if (b == &T3k::Session::get())
    {
        const bool was = signInBtn.isVisible();
        updateHeader();
        if (was && signedIn() && remoteTab()) load (1);   // just signed in
        else if (! signedIn() && remoteTab()) load (1);    // just signed out: back to the splash
        if (auto e = T3k::Session::get().lastError(); e.isNotEmpty() && ! signedIn()) message = e;
        repaint();
        return;
    }
    // the library changed
    if (remoteTab()) { for (auto* r : rows) { r->update(); r->repaint(); } }
    else load (1);
}

void ToneBrowserPanel::updateHeader()
{
    const bool in = signedIn();
    signInBtn.setVisible (! in);
    signOutBtn.setVisible (in);
    codeBtn.setVisible (! in && codeShown.isEmpty());
    avatar = {};
    if (in)
    {
        const auto u = signedInForTesting ? testUser : T3k::Session::get().getUser();
        juce::Component::SafePointer<ToneBrowserPanel> safe (this);
        if (u.avatar.isNotEmpty()) T3k::Session::get().image (u.avatar, [safe] (juce::Image i) { if (safe) { safe->avatar = i; safe->repaint(); } });
    }
    resized();
    repaint();
}

void ToneBrowserPanel::showTab (const juce::String& id)
{
    tab = id;
    for (auto* t : tabs) { t->selected = t->tabId == id; t->repaint(); }
    arch.setVisible (id.startsWith ("genre-"));
    load (1);
}

void ToneBrowserPanel::showLocal()
{
    rows.clear();
    const auto type = tab == "my-nam" ? juce::String ("nam") : tab == "my-ir" ? juce::String ("ir") : juce::String();
    for (auto& t : ToneLibrary::get().list (type))
        list.addAndMakeVisible (rows.add (new Row (*this, t)));
    totalPages = 1;
    if (rows.isEmpty()) message = type == "ir" ? "No cab IRs yet. Add your own .wav impulse responses, or get some from TONE3000."
                                               : "No tones yet. Add your own .nam files, or get some from TONE3000.";
    layoutRows();
}

void ToneBrowserPanel::showRemote (const T3k::Page& p)
{
    rows.clear();
    for (auto& t : p.tones)
        if (t.format == "nam" || t.format == "ir")   // what RiffForge can play
            list.addAndMakeVisible (rows.add (new Row (*this, t)));
    page = p.page; totalPages = p.totalPages;
    if (rows.isEmpty() && message.isEmpty()) message = "Nothing here yet.";
    layoutRows();
}

void ToneBrowserPanel::showPageForTesting (const T3k::Page& p, const juce::String& tabId)
{
    tab = tabId;
    for (auto* t : tabs) { t->selected = t->tabId == tabId; t->repaint(); }
    arch.setVisible (tabId.startsWith ("genre-"));
    message = {}; loading = false;
    showRemote (p);
    repaint();
}

void ToneBrowserPanel::load (int newPage)
{
    page = newPage;
    rows.clear();
    message = {};
    offerPicker = false;
    loading = false;
    const int req = ++requestId;
    if (! remoteTab()) { showLocal(); repaint(); return; }
    if (! signedIn()) { layoutRows(); repaint(); return; }   // the splash shows instead

    juce::String path; juce::StringPairArray params;
    const bool paged = tab == "t3k-fav" || tab == "t3k-dl" || tab == "t3k-created";
    if (tab == "t3k-trending") path = "/tones/trending";
    else if (tab == "t3k-latest") path = "/tones/latest";
    else if (tab == "t3k-fav") path = "/tones/favorited";
    else if (tab == "t3k-dl") path = "/tones/downloaded";
    else if (tab == "t3k-created") path = "/tones/created";
    if (paged) { params.set ("page", juce::String (page)); params.set ("page_size", "24"); }
    juce::String genre;
    if (tab.startsWith ("genre-"))
    {
        genre = tab.fromFirstOccurrenceOf ("genre-", false, false);
        path = "/tones/search";
        params = T3k::searchParams (genre, archFilter, page);
    }
    loading = true;
    layoutRows(); repaint();
    juce::Component::SafePointer<ToneBrowserPanel> safe (this);
    std::shared_ptr<std::function<void (juce::var, juce::String)>> handle = std::make_shared<std::function<void (juce::var, juce::String)>>();
    auto triedQuery = std::make_shared<bool> (false);
    *handle = [safe, req, genre, params, triedQuery, handle] (juce::var json, juce::String err)
    {
        if (safe == nullptr || safe->requestId != req) return;
        auto& self = *safe;
        auto p = T3k::parsePage (json);
        // a genre with no tag of that name: search for the word instead
        if (err.isEmpty() && genre.isNotEmpty() && p.tones.empty() && ! *triedQuery)
        {
            *triedQuery = true;
            auto q = params; q.remove ("tags"); q.set ("query", genre);
            T3k::Session::get().request ("/tones/search", q, *handle);
            return;
        }
        self.loading = false;
        if (err.isNotEmpty())
        {
            self.message = err;
            if (genre.isNotEmpty())
            {
                self.message << "\n\nBrowsing by genre needs TONE3000's go-ahead, which RiffForge has asked for. Until then, "
                                "MORE ON TONE3000... opens their full catalogue to pick from.";
                self.offerPicker = true;
            }
            self.rows.clear(); self.layoutRows(); self.repaint();
            return;
        }
        self.showRemote (p);
        self.repaint();
    };
    T3k::Session::get().request (path, params, *handle);
}

void ToneBrowserPanel::addFiles()
{
    chooser = std::make_unique<juce::FileChooser> ("Add NAM captures and cab IRs", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.nam;*.wav;*.aif;*.aiff;*.flac");
    juce::Component::SafePointer<ToneBrowserPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
        [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            int added = 0; juce::StringArray problems;
            for (auto& f : fc.getResults())
            {
                juce::String err;
                if (ToneLibrary::get().importFile (f, err).isNotEmpty()) ++added;
                else problems.add (f.getFileName() + ": " + err);
            }
            if (added > 0) safe->st.say ("Added " + juce::String (added) + (added == 1 ? " tone" : " tones"));
            if (! problems.isEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some files weren't added", problems.joinIntoString ("\n"));
        });
}

void ToneBrowserPanel::layoutRows()
{
    const int w = view.getWidth() - view.getScrollBarThickness() - 4;
    int y = 0;
    for (auto* r : rows) { r->setBounds (0, y, juce::jmax (100, w), kRowH); y += kRowH + 8; }
    list.setSize (juce::jmax (100, w), juce::jmax (y, 10));
    const bool splashOn = remoteTab() && ! signedIn();
    view.setVisible (! splashOn && message.isEmpty() && ! loading);
    splashSignIn.setVisible (splashOn);
    prevBtn.setVisible (remoteTab() && ! splashOn && totalPages > 1);
    nextBtn.setVisible (prevBtn.isVisible());
    prevBtn.setEnabled (page > 1); nextBtn.setEnabled (page < totalPages);
    addBtn.setVisible (! remoteTab());
    folderBtn.setVisible (! remoteTab());
    starterBtn.setVisible (true);
    pickerBtn.setVisible (true);
    closeBtn.setVisible (true);
    if (splashOn)
    {
        auto c = splash.withSizeKeepingCentre (juce::jmin (520, splash.getWidth()), 300);
        splashSignIn.setBounds (c.getCentreX() - 130, c.getBottom() - 92, 260, 34);
        codeBtn.setBounds (c.getCentreX() - 100, c.getBottom() - 48, 200, 24);
        codeBtn.setVisible (codeShown.isEmpty());
    }
}

void ToneBrowserPanel::resized()
{
    auto r = getLocalBounds();
    header = r.removeFromTop (64).reduced (20, 10);
    footer = r.removeFromBottom (56).reduced (20, 12);
    sidebar = r.removeFromLeft (kSideW).reduced (12, 0);
    auto main = r.reduced (12, 0).withTrimmedRight (8);

    auto h = header;
    auto right = h.removeFromRight (440);
    signOutBtn.setBounds (right.removeFromRight (80).withSizeKeepingCentre (80, 24));
    signInBtn.setBounds (right.removeFromRight (190).withSizeKeepingCentre (190, 30));
    right.removeFromRight (8);
    if (! signedIn() && codeShown.isEmpty() && ! (remoteTab() && ! signedIn())) codeBtn.setBounds (right.removeFromRight (150).withSizeKeepingCentre (150, 24));

    auto s = sidebar;
    s.removeFromTop (24);   // "MY TONES"
    int i = 0;
    for (auto* t : tabs)
    {
        if (i == 3) s.removeFromTop (14 + 22);   // "TONE3000"
        if (t->tabId == "genre-" + T3k::genres()[0]) s.removeFromTop (10 + 18);   // "GENRES"
        if (t->tabId == "t3k-fav") s.removeFromTop (10 + 18);   // "YOUR ACCOUNT"
        t->setBounds (s.removeFromTop (21));
        ++i;
    }
    powered.setBounds (sidebar.getX(), footer.getY() - 6, kSideW - 24, 26);

    auto top = main.removeFromTop (36);
    starterBtn.setBounds (top.removeFromRight (170).withSizeKeepingCentre (170, 28));
    top.removeFromRight (8);
    addBtn.setBounds (top.removeFromRight (130).withSizeKeepingCentre (130, 28));
    arch.setBounds (top.removeFromRight (150).withSizeKeepingCentre (150, 26));
    main.removeFromTop (6);
    view.setBounds (main);
    splash = main;

    auto f = footer;
    closeBtn.setBounds (f.removeFromRight (100).withSizeKeepingCentre (100, 30));
    f.removeFromRight (10);
    pickerBtn.setBounds (f.removeFromRight (220).withSizeKeepingCentre (220, 30));
    f.removeFromRight (10);
    folderBtn.setBounds (f.removeFromRight (120).withSizeKeepingCentre (120, 30));
    f.removeFromLeft (kSideW - 20);
    prevBtn.setBounds (f.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    f.removeFromLeft (110);
    nextBtn.setBounds (f.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    layoutRows();
}

void ToneBrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (windowBg());
    auto h = header;
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("Tones", h.removeFromTop (26), juce::Justification::centredLeft);
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText ("NAM and NAM2 amp captures and cab impulse responses for the AMP RACK", h.withTrimmedRight (380), juce::Justification::centredLeft);

    if (signedIn())
    {
        const auto u = signedInForTesting ? testUser : T3k::Session::get().getUser();
        auto right = header.withTrimmedRight (92).removeFromRight (260);
        auto av = right.removeFromRight (32).withSizeKeepingCentre (32, 32).toFloat();
        if (avatar.isValid())
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path p; p.addEllipse (av); g.reduceClipRegion (p);
            g.setOpacity (1.0f);
            g.drawImage (avatar, av, juce::RectanglePlacement::fillDestination);
        }
        else { g.setColour (hi().withAlpha (0.3f)); g.fillEllipse (av); g.setColour (Theme::text); g.setFont (juce::FontOptions (14.0f, juce::Font::bold)); g.drawText (u.credit().substring (0, 1).toUpperCase(), av, juce::Justification::centred); }
        right.removeFromRight (10);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (u.credit().isNotEmpty() ? u.credit() : juce::String ("Signed in"), right.removeFromTop (right.getHeight() / 2 + 2), juce::Justification::bottomRight);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText ("TONE3000", right, juce::Justification::topRight);
    }
    if (codeShown.isNotEmpty())
    {
        auto c = header.withTrimmedRight (92).removeFromRight (380);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Enter this code on TONE3000:", c.removeFromTop (c.getHeight() / 2), juce::Justification::bottomRight);
        g.setColour (hi());
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold));
        g.drawText (codeShown, c, juce::Justification::topRight);
    }

    // sidebar headings
    auto heading = [&] (juce::Rectangle<int> a, const juce::String& t)
    {
        g.setColour (hi());
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.15f));
        g.drawText (t, a, juce::Justification::bottomLeft);
    };
    heading (sidebar.withHeight (20), "MY TONES");
    if (tabs.size() > 3)
    {
        // the TONE3000 section starts with their logo
        T3kBrand::draw (g, T3kBrand::logo(), tabs[3]->getBounds().translated (0, -25).withHeight (16).withX (sidebar.getX() + 1).withWidth (110).toFloat());
        for (auto* t : tabs)
        {
            if (t->tabId == "genre-" + T3k::genres()[0]) heading (t->getBounds().translated (0, -20).withHeight (18).withX (sidebar.getX()), "GENRES");
            if (t->tabId == "t3k-fav") heading (t->getBounds().translated (0, -20).withHeight (18).withX (sidebar.getX()), "YOUR TONE3000");
        }
    }
    g.setColour (Theme::line); g.fillRect (sidebar.getRight() + 6, sidebar.getY(), 1, sidebar.getHeight());

    // the list area's title (TONE3000 lists start with their logo)
    auto title = splash.withHeight (36).translated (0, -42);
    juce::String t;
    for (auto* b : tabs) if (b->selected) t = b->getName();
    if (tab.startsWith ("genre-")) t << " tones";
    if (remoteTab())
    {
        T3kBrand::draw (g, T3kBrand::logo(), title.removeFromLeft (118).withSizeKeepingCentre (118, 17).toFloat());
        title.removeFromLeft (10);
    }
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (t, title, juce::Justification::centredLeft);

    // "Powered by" + the logo, linking to tone3000.com
    {
        auto pr = powered.getBounds();
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.5f));
        const int w = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (11.5f), "Powered by") + 6;
        g.drawText ("Powered by", pr.removeFromLeft (w), juce::Justification::centredLeft);
        T3kBrand::draw (g, T3kBrand::logo(), pr.withSizeKeepingCentre (pr.getWidth(), 14).toFloat());
    }

    if (remoteTab() && ! signedIn())
    {
        // the partnership splash before sign-in
        auto c = splash.withSizeKeepingCentre (juce::jmin (520, splash.getWidth()), 300).toFloat();
        g.setColour (card()); g.fillRoundedRectangle (c, 12);
        g.setColour (hi().withAlpha (0.5f)); g.drawRoundedRectangle (c.reduced (0.5f), 12, 1.2f);
        auto in = c.reduced (28, 24);
        {
            // RiffForge  x  [TONE3000 logo]
            auto row = in.removeFromTop (34);
            const juce::FontOptions f (22.0f, juce::Font::bold);
            const juce::String left = juce::String (juce::CharPointer_UTF8 ("RiffForge  \xc3\x97  "));
            const float tw = (float) juce::GlyphArrangement::getStringWidthInt (f, left), lw = 170.0f;
            const float x0 = row.getCentreX() - (tw + lw) / 2;
            g.setColour (Theme::text);
            g.setFont (f);
            g.drawText (left, juce::Rectangle<float> (x0, row.getY(), tw, row.getHeight()), juce::Justification::centredLeft);
            T3kBrand::draw (g, T3kBrand::logo(), juce::Rectangle<float> (x0 + tw, row.getY() + 5, lw, row.getHeight() - 10));
        }
        in.removeFromTop (8);
        g.setColour (Theme::text.withAlpha (0.85f));
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText ("TONE3000 is a free community library of amp captures and cab impulse responses, made by players and creators. "
                          "Sign in with your TONE3000 account to browse tones and download the ones you like straight into RiffForge.",
                          in.removeFromTop (76).toNearestInt(), juce::Justification::centredTop, 4, 0.9f);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText ("No account? You can make one on the sign-in page. Every download keeps its creator's name and licence.",
                          in.removeFromTop (34).toNearestInt(), juce::Justification::centredTop, 2, 0.9f);
        return;
    }
    if (loading || message.isNotEmpty())
    {
        g.setColour (message.isNotEmpty() ? Theme::text.withAlpha (0.85f) : Theme::muted);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (loading ? juce::String ("Loading from TONE3000...") : message, splash.reduced (40, 60), juce::Justification::centredTop, 8, 0.9f);
    }
    if (prevBtn.isVisible())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText ("Page " + juce::String (page) + " of " + juce::String (totalPages),
                    juce::Rectangle<int> (prevBtn.getRight(), prevBtn.getY(), nextBtn.getX() - prevBtn.getRight(), prevBtn.getHeight()), juce::Justification::centred);
    }
}

void ToneBrowserPanel::MarkButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto& lf = getLookAndFeel();
    lf.drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), over, down);
    auto r = getLocalBounds().reduced (12, 0);
    auto markArea = r.removeFromLeft (38).toFloat().withSizeKeepingCentre (38, 14);
    T3kBrand::draw (g, T3kBrand::mark(), markArea, true);
    r.removeFromLeft (6);
    // the text, drawn the way the look-and-feel draws button text, in the space after the mark
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r);
    g.setOrigin (r.getX() - 12 - 22, 0);
    lf.drawButtonText (g, *this, over, down);
}

// ------------------------------------------------------------------ starter tones
void ToneBrowserPanel::getStarterTones (AppState&, std::function<void (juce::String)> onProgress, std::function<void (int, juce::String)> done)
{
    // what to fetch: a few trending full-rig captures and cab IRs (trending changes, so these are always popular ones)
    struct Job { std::vector<T3k::Tone> todo; int got = 0; juce::String lastErr; std::function<void()> next; };
    auto job = std::make_shared<Job>();
    auto& s = T3k::Session::get();
    onProgress ("FINDING TONES...");
    juce::StringPairArray amps; amps.set ("gear", "amp-cab");
    s.request ("/tones/trending", amps, [job, onProgress, done] (juce::var json, juce::String err)
    {
        if (err.isNotEmpty()) { done (0, err); return; }
        int n = 0;
        for (auto& t : T3k::parsePage (json).tones) if (t.format == "nam" && n < 4) { job->todo.push_back (t); ++n; }
        juce::StringPairArray cabs; cabs.set ("gear", "cab");
        T3k::Session::get().request ("/tones/trending", cabs, [job, onProgress, done] (juce::var json2, juce::String err2)
        {
            int m = 0;
            if (err2.isEmpty()) for (auto& t : T3k::parsePage (json2).tones) if (t.format == "ir" && m < 2) { job->todo.push_back (t); ++m; }
            if (job->todo.empty()) { done (0, err2.isNotEmpty() ? err2 : "TONE3000 didn't list any trending captures right now."); return; }
            const int total = (int) job->todo.size();
            job->next = [job, onProgress, done, total]
            {
                if (job->todo.empty()) { auto d = done; auto got = job->got; auto e = got == 0 ? job->lastErr : juce::String(); job->next = nullptr; d (got, e); return; }
                auto t = job->todo.front(); job->todo.erase (job->todo.begin());
                onProgress ("GETTING " + juce::String (total - (int) job->todo.size()) + " OF " + juce::String (total) + "...");
                T3k::Session::get().download (t, [job] (juce::String id, juce::String e)
                {
                    if (id.isNotEmpty()) ++job->got; else job->lastErr = e;
                    if (job->next) job->next();
                });
            };
            job->next();
        });
    });
}
