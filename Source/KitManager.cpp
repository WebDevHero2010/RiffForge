// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "KitManager.h"
#include "SampleKit.h"

static constexpr int kBuiltInRowH = 40, kExtraRowH = 124;

static juce::Colour hiColour() { return Theme::modern() ? Theme::accent : Theme::lcd; }
static juce::Colour cardColour() { return Theme::modern() ? Theme::panel : juce::Colour (0xff1a1c26); }

// ------------------------------------------------------------------ one kit
struct KitManagerPanel::Row : public juce::Component
{
    Row (const juce::String& kitId, bool downloadable) : id (kitId), extra (downloadable)
    {
        for (auto* b : { &primary, &secondary }) { b->setWantsKeyboardFocus (false); addChildComponent (b); }
        if (extra)
        {
            const auto* k = KitLibrary::find (id);
            site.setButtonText ("Website");
            site.setURL (juce::URL (k->homepage));
            lic.setButtonText (k->licence);
            lic.setURL (juce::URL (k->licenceUrl));
            for (auto* h : { &site, &lic })
            {
                h->setColour (juce::HyperlinkButton::textColourId, hiColour());
                h->setFont (juce::FontOptions (12.5f), false, juce::Justification::centredLeft);
                h->setTooltip (h->getURL().toString (false));
                addAndMakeVisible (h);
            }
        }
    }

    void update (const juce::String& songKit)
    {
        inUse = songKit == id;
        if (! extra)
        {
            primary.setButtonText (inUse ? "IN THIS SONG" : "USE IN THIS SONG");
            primary.setEnabled (! inUse);
            primary.setVisible (true);
            resized(); repaint();
            return;
        }
        status = KitLibrary::get().status (id);
        using S = KitLibrary::State;
        const auto* k = KitLibrary::find (id);
        switch (status.state)
        {
            case S::notInstalled:
            case S::failed:
                primary.setButtonText (status.state == S::failed ? "TRY AGAIN" : "DOWNLOAD  " + KitLibrary::sizeText (k->downloadBytes));
                primary.setEnabled (true);
                secondary.setVisible (false);
                break;
            case S::downloading:
            case S::unpacking:
                primary.setButtonText ("CANCEL");
                primary.setEnabled (true);
                secondary.setVisible (false);
                break;
            case S::installed:
                primary.setButtonText (inUse ? "IN THIS SONG" : "USE IN THIS SONG");
                primary.setEnabled (! inUse);
                secondary.setButtonText ("DELETE");
                secondary.setVisible (true);
                break;
        }
        primary.setVisible (true);
        resized(); repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, extra ? 12 : 7);
        auto right = r.removeFromRight (extra ? 190 : 160);
        if (extra)
        {
            primary.setBounds (right.removeFromTop (28));
            right.removeFromTop (8);
            secondary.setBounds (right.removeFromTop (28));
            auto links = getLocalBounds().reduced (14, 12).withTrimmedRight (204).removeFromBottom (18);
            const auto creditW = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.5f), "Licence:  ");
            links.removeFromLeft (creditW);
            lic.setBounds (links.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.5f), lic.getButtonText()) + 6));
            links.removeFromLeft (12);
            site.setBounds (links.removeFromLeft (70));
        }
        else
            primary.setBounds (right.withSizeKeepingCentre (right.getWidth(), 26));
    }

    void paint (juce::Graphics& g) override
    {
        auto card = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (cardColour());
        g.fillRoundedRectangle (card, 8);
        g.setColour (inUse ? hiColour().withAlpha (0.7f) : Theme::line);
        g.drawRoundedRectangle (card, 8, inUse ? 1.5f : 1.0f);

        auto r = getLocalBounds().reduced (14, extra ? 10 : 6).withTrimmedRight (extra ? 204 : 174);
        if (! extra)
        {
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            const int nameW = 128;
            g.drawText (id, r.removeFromLeft (nameW), juce::Justification::centredLeft);
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (12.5f));
            g.drawFittedText (Kits::describe (id), r, juce::Justification::centredLeft, 2, 0.9f);
            return;
        }
        const auto* k = KitLibrary::find (id);
        auto top = r.removeFromTop (22);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        const int nameW = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (16.0f, juce::Font::bold), id) + 12;
        g.drawText (id, top.removeFromLeft (nameW), juce::Justification::centredLeft);

        // status pill
        using S = KitLibrary::State;
        juce::String pill; juce::Colour pc = Theme::muted;
        if (status.state == S::installed) { pill = "INSTALLED  " + KitLibrary::sizeText (status.bytesOnDisk); pc = Theme::ok; }
        else if (status.state == S::downloading) { pill = "DOWNLOADING"; pc = hiColour(); }
        else if (status.state == S::unpacking) { pill = "UNPACKING"; pc = hiColour(); }
        else if (status.state == S::failed) { pill = "FAILED"; pc = Theme::rec; }
        else pill = "NOT INSTALLED";
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.08f));
        const int pw = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.08f), pill) + 16;
        auto pr = top.removeFromLeft (pw).withSizeKeepingCentre (pw, 18).toFloat();
        g.setColour (pc.withAlpha (0.14f)); g.fillRoundedRectangle (pr, 9);
        g.setColour (pc); g.drawRoundedRectangle (pr.reduced (0.5f), 9, 1.0f);
        g.drawText (pill, pr, juce::Justification::centred);

        g.setColour (Theme::text.withAlpha (0.85f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (k->description, r.removeFromTop (20), juce::Justification::centredLeft, 1, 0.85f);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText ("By " + k->credit, r.removeFromTop (20), juce::Justification::centredLeft, 1, 0.8f);
        auto sr = statusRow();
        juce::String line;
        g.setColour (Theme::muted);
        switch (status.state)
        {
            case S::notInstalled: line = "About " + KitLibrary::sizeText (k->downloadBytes) + " to download. Needs about "
                                         + KitLibrary::sizeText ((juce::int64) (k->downloadBytes * 2.2)) + " of free space while installing."; break;
            case S::installed:    line = "Ready to play. Delete it any time to free " + KitLibrary::sizeText (status.bytesOnDisk) + "."; break;
            case S::downloading:
            case S::unpacking:
            {
                auto track = sr.removeFromLeft (220).withSizeKeepingCentre (220, 8).toFloat();
                sr.removeFromLeft (12);
                g.setColour (Theme::modern() ? Theme::panel2 : juce::Colour (0xff10111a));
                g.fillRoundedRectangle (track, 4);
                g.setColour (hiColour());
                g.fillRoundedRectangle (track.withWidth (juce::jmax (8.0f, track.getWidth() * (float) juce::jlimit (0.0, 1.0, status.progress))), 4);
                g.setColour (Theme::text.withAlpha (0.85f));
                line = status.message;
                break;
            }
            case S::failed:       g.setColour (Theme::rec.interpolatedWith (Theme::text, 0.25f)); line = status.message; break;
        }
        g.drawFittedText (line, sr, juce::Justification::centredLeft, 1, 0.8f);
        g.setColour (Theme::muted);
        g.drawText ("Licence:", getLocalBounds().reduced (14, 12).removeFromBottom (18), juce::Justification::centredLeft);
    }

    juce::Rectangle<int> statusRow() const { return getLocalBounds().reduced (14, 0).withTrimmedRight (204).withY (74).withHeight (18); }

    juce::String id;
    bool extra, inUse = false;
    KitLibrary::Status status;
    juce::TextButton primary, secondary;
    juce::HyperlinkButton site, lic;
};

// ------------------------------------------------------------------ panel
KitManagerPanel::KitManagerPanel (AppState& s) : st (s)
{
    for (const auto& n : Kits::names())
    {
        auto* r = builtIn.add (new Row (n, false));
        r->primary.onClick = [this, n] { use (n); };
        addAndMakeVisible (r);
    }
    for (const auto& k : KitLibrary::catalogue())
    {
        auto* r = extra.add (new Row (k.id, true));
        const auto id = k.id;
        r->primary.onClick = [this, id]
        {
            using S = KitLibrary::State;
            auto& lib = KitLibrary::get();
            const auto state = lib.status (id).state;
            if (state == S::downloading || state == S::unpacking) lib.cancel (id);
            else if (state == S::installed) use (id);
            else lib.download (id);
        };
        r->secondary.onClick = [this, id] { askToDelete (id); };
        addAndMakeVisible (r);
    }
    for (auto* b : { &openFolder, &close }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    openFolder.setTooltip ("Show where downloaded kits are kept");
    openFolder.onClick = []
    {
        auto f = KitLibrary::get().getRoot();
        f.createDirectory();
        f.startAsProcess();
    };
    close.onClick = [this] { if (onClose) onClose(); };
    KitLibrary::get().addChangeListener (this);
    refresh();
    setSize (720, 40 + 52 + 24 + (int) builtIn.size() * (kBuiltInRowH + 8) + 34 + (int) extra.size() * (kExtraRowH + 10) + 64);
}

KitManagerPanel::~KitManagerPanel() { KitLibrary::get().removeChangeListener (this); }

void KitManagerPanel::refresh()
{
    for (auto* r : builtIn) r->update (st.project.drumKit);
    for (auto* r : extra) r->update (st.project.drumKit);
}

void KitManagerPanel::use (const juce::String& id)
{
    if (st.project.drumKit == id) return;
    st.project.drumKit = id;
    st.changed (R_DRUMS);
    refresh();
}

void KitManagerPanel::askToDelete (const juce::String& id)
{
    const auto size = KitLibrary::sizeText (KitLibrary::get().status (id).bytesOnDisk);
    const bool here = st.project.drumKit == id;
    juce::Component::SafePointer<KitManagerPanel> safe (this);
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete the " + id + "?",
        "This frees " + size + ". You can download it again any time."
            + juce::String (here ? "\n\nThis song uses it, so it will switch to Black Pearl." : "")
            + "\n\nOther songs that use it will play Black Pearl until it's downloaded again.",
        "DELETE", "KEEP", this, juce::ModalCallbackFunction::create ([safe, id] (int result)
        {
            if (result != 1 || safe == nullptr) return;
            auto& st = safe->st;
            st.engine.releaseKit (id);
            if (st.project.drumKit == id) { st.project.drumKit = Kits::defaultKit(); st.changed (R_DRUMS); }
            juce::String err;
            if (KitLibrary::get().remove (id, err)) st.say ("Deleted the " + id);
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't delete the kit", err);
            safe->refresh();
        }));
}

void KitManagerPanel::resized()
{
    auto r = getLocalBounds().reduced (24, 20);
    r.removeFromTop (52);
    builtInHeader = r.removeFromTop (24);
    for (auto* row : builtIn) { row->setBounds (r.removeFromTop (kBuiltInRowH)); r.removeFromTop (8); }
    r.removeFromTop (6);
    extraHeader = r.removeFromTop (28);
    for (auto* row : extra) { row->setBounds (r.removeFromTop (kExtraRowH)); r.removeFromTop (10); }
    footer = r.withTrimmedTop (6);
    close.setBounds (footer.removeFromRight (100).withSizeKeepingCentre (100, 30));
    footer.removeFromRight (10);
    openFolder.setBounds (footer.removeFromRight (130).withSizeKeepingCentre (130, 30));
}

void KitManagerPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::modern() ? Theme::bg : juce::Colour (0xff23252e));
    auto r = getLocalBounds().reduced (24, 20);
    auto head = r.removeFromTop (52);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("Drum Kits", head.removeFromTop (28), juce::Justification::centredLeft);
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText ("The kit is saved with each song. Extra kits download from their makers' GitHub pages, and you can delete them any time.",
                      head, juce::Justification::topLeft, 1, 0.85f);

    auto header = [&] (juce::Rectangle<int> a, const juce::String& t, const juce::String& right)
    {
        g.setColour (hiColour());
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold).withKerningFactor (0.15f));
        g.drawText (t, a, juce::Justification::centredLeft);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (right, a, juce::Justification::centredRight);
    };
    header (builtInHeader, "BUILT IN", "always available");
    juce::int64 used = 0;
    for (auto& k : KitLibrary::catalogue()) used += KitLibrary::get().status (k.id).bytesOnDisk;
    header (extraHeader, "MORE KITS", used > 0 ? KitLibrary::sizeText (used) + " used by downloaded kits" : "free downloads");

    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (12.0f));
    auto f = footer.withTrimmedRight (250);
    g.drawFittedText ("Kits folder: " + KitLibrary::get().getRoot().getFullPathName(), f, juce::Justification::centredLeft, 2, 0.8f);
}
