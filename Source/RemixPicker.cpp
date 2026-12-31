// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "RemixPicker.h"
#include "Widgets.h"

struct RemixPicker::Row : public juce::Component
{
    Row (const CloudShare::RemixSource& s, std::function<void()> pick) : song (s)
    {
        pickBtn.setButtonText ("PICK");
        pickBtn.setTitle ("Pick " + s.title + " by " + s.artist);   // (for screen readers)
        pickBtn.onClick = std::move (pick);
        addAndMakeVisible (pickBtn);
    }
    void resized() override { pickBtn.setBounds (getLocalBounds().reduced (8).removeFromRight (72)); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour (Theme::panel2);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        r = r.reduced (10, 6).withTrimmedRight (82);
        auto top = r.removeFromTop (r.getHeight() / 2);
        const juce::Font bold (juce::FontOptions (14.5f, juce::Font::bold));
        const int tagWidth = song.isExplicit ? 74 : 0;
        const int w = juce::jmin (top.getWidth() - tagWidth, (int) std::ceil (juce::GlyphArrangement::getStringWidth (bold, song.title)) + 4);
        g.setColour (Theme::text);
        g.setFont (bold);
        g.drawText (song.title, top.removeFromLeft (w), juce::Justification::centredLeft, true);
        if (song.isExplicit)
        {
            const auto tag = top.withTrimmedLeft (6).removeFromLeft (64).withSizeKeepingCentre (64, 15).toFloat();
            g.setColour (Theme::text);
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (Theme::panel2.withAlpha (1.0f));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ("EXPLICIT", tag, juce::Justification::centred, false);
        }
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("by " + song.artist + (song.info.isNotEmpty() ? juce::String::fromUTF8 (" \u00b7 ") + song.info : juce::String()), r, juce::Justification::centredLeft, true);
    }
    CloudShare::RemixSource song;
    juce::TextButton pickBtn;
};

RemixPicker::RemixPicker (CloudShare::Account a) : account (std::move (a))
{
    heading.setText ("WHICH SONG IS IT A REMIX OF?", juce::dontSendNotification);
    heading.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    hint.setText ("Search by song or artist, or paste its CloudForge link", juce::dontSendNotification);
    hint.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    note.setFont (juce::FontOptions (13.0f));
    note.setColour (juce::Label::textColourId, Theme::muted);
    query.setInputRestrictions (200);
    query.setTitle (hint.getText());
    query.setColour (juce::TextEditor::backgroundColourId, Theme::panel2);
    query.setColour (juce::TextEditor::outlineColourId, Theme::line2);
    query.setColour (juce::TextEditor::focusedOutlineColourId, Theme::accent);
    query.setColour (juce::TextEditor::textColourId, Theme::text);
    query.setIndents (8, 5);
    query.onTextChange = [this] { startTimer (350); };
    query.onReturnKey = [this] { search(); };
    query.onEscapeKey = [this] { if (onClose) onClose(); };
    favorites.onClick = [this] { search(); };
    cancelBtn.setButtonText ("CANCEL");
    cancelBtn.onClick = [this] { if (onClose) onClose(); };
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    for (auto* c : std::initializer_list<juce::Component*> { &heading, &hint, &query, &favorites, &view, &note, &cancelBtn }) addAndMakeVisible (c);
    setWantsKeyboardFocus (true);
}

RemixPicker::~RemixPicker() { alive->store (false); }

void RemixPicker::visibilityChanged() { if (isVisible() && isShowing()) query.grabKeyboardFocus(); }

bool RemixPicker::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey || ! onClose) return false;
    onClose();
    return true;
}

void RemixPicker::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.65f));
    const auto b = box().toFloat();
    g.setColour (Theme::bg.withAlpha (1.0f));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (Theme::line2);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
}

void RemixPicker::resized()
{
    auto r = box().reduced (18);
    heading.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    hint.setBounds (r.removeFromTop (20));
    query.setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    favorites.setBounds (r.removeFromTop (26).removeFromLeft (200));
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (32);
    cancelBtn.setBounds (bottom.removeFromRight (100));
    note.setBounds (bottom);
    r.removeFromBottom (8);
    view.setBounds (r);
    const int w = view.getMaximumVisibleWidth();
    int y = 0;
    for (auto& row : rows) { row->setBounds (0, y, w, 50); y += 56; }
    list.setSize (w, juce::jmax (0, y - 6));
}

void RemixPicker::timerCallback() { stopTimer(); search(); }

void RemixPicker::search()
{
    stopTimer();
    note.setText ("Searching...", juce::dontSendNotification);
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<RemixPicker> (this), acc = account,
                           text = query.getText(), only = favorites.getToggleState(), mine = ++latest]
    {
        const auto found = CloudShare::findRemixSources (acc, text, only);
        juce::MessageManager::callAsync ([alive, sp, found, mine] { if (alive->load() && sp != nullptr && mine == sp->latest) sp->show (found); });
    });
}

void RemixPicker::show (const CloudShare::RemixSearch& found)
{
    rows.clear();
    for (auto& s : found.songs)
    {
        rows.push_back (std::make_unique<Row> (s, [this, s] { auto pick = onPick; if (pick) pick (s); }));
        list.addAndMakeVisible (*rows.back());
    }
    view.setViewPosition (0, 0);
    const bool none = found.songs.empty();
    note.setText (found.error.isNotEmpty() ? found.error
                      : ! none ? "Only songs whose artist allows remixing are listed."
                      : query.getText().trim().isNotEmpty() ? "Nothing found that can be remixed. Check the spelling, or paste its link."
                      : favorites.getToggleState() ? "None of your favorites can be remixed." : "No songs to remix yet.", juce::dontSendNotification);
    note.setColour (juce::Label::textColourId, found.error.isNotEmpty() ? Theme::rec : Theme::muted);
    resized();
}
