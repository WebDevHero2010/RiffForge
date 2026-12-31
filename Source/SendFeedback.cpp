// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SendFeedback.h"
#include "AppState.h"
#include "CloudShare.h"
#include "Diagnostics.h"
#include "Engine.h"
#include "Project.h"
#include "Widgets.h"

SendFeedback::SendFeedback (AppState& s, AudioEngine& engine) : st (s)
{
    version = Feedback::appVersion();
    os = Feedback::osName();
    items = Feedback::collect (engine.deviceManager, engine.effectiveOffsetMs (st.project.latencyOffsetMs), engine.hasDeviceOffset());

    heading.setText ("SEND FEEDBACK", juce::dontSendNotification);
    heading.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    note.setText ("Found a bug or have an idea? It goes straight to the RiffForge team on CloudForge. You don't need an account.",
                  juce::dontSendNotification);
    note.setFont (juce::FontOptions (13.0f));
    note.setColour (juce::Label::textColourId, Theme::muted);
    note.setJustificationType (juce::Justification::topLeft);

    for (auto* l : { &kindLbl, &msgLbl, &emailLbl, &sentLbl }) l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
    kindLbl.setText ("What is it?", juce::dontSendNotification);
    msgLbl.setText ("Tell us about it", juce::dontSendNotification);
    emailLbl.setText ("Email for a reply (optional)", juce::dontSendNotification);
    sentLbl.setText ("Sent with it", juce::dontSendNotification);

    kind.addItem ("Something isn't working (a bug)", 1);
    kind.addItem ("An idea or a request", 2);
    kind.addItem ("Something else", 3);
    kind.setSelectedId (1, juce::dontSendNotification);
    kind.onChange = [this] { kindChanged(); };

    message.setMultiLine (true, true);
    message.setReturnKeyStartsNewLine (true);
    message.setInputRestrictions (Feedback::maxMessage);
    email.setInputRestrictions (254);
    email.setTextToShowWhenEmpty ("you@example.com", Theme::muted);
    email.setTooltip ("Only the RiffForge team's admins see it, and only to reply to you");
    sentWith.setMultiLine (true, false);
    sentWith.setReadOnly (true);
    sentWith.setCaretVisible (false);
    sentWith.setScrollbarsShown (true);
    sentWith.setFont (juce::FontOptions (12.5f));
    sentWith.setText ("RiffForge: " + version + "\nOperating system: " + os + "\n" + Feedback::describe (items), false);
    for (auto* ed : { &message, &email, &sentWith })
    {
        ed->setColour (juce::TextEditor::backgroundColourId, Theme::panel2);
        ed->setColour (juce::TextEditor::outlineColourId, Theme::line2);
        ed->setColour (juce::TextEditor::focusedOutlineColourId, Theme::accent);
        ed->setColour (juce::TextEditor::textColourId, ed == &sentWith ? Theme::muted : Theme::text);
        ed->setIndents (8, ed == &email ? 5 : 6);
    }

    const bool haveLog = Diagnostics::logFile().existsAsFile();
    includeLog.setEnabled (haveLog);
    includeLog.setToggleState (haveLog && Diagnostics::isOn(), juce::dontSendNotification);
    includeLog.setTooltip (haveLog ? "Adds the last part of " + Diagnostics::logFile().getFileName() + " (devices and settings, never audio or your songs)"
                                   : juce::String ("No diagnostic log yet. Switch it on in SETTINGS > APP & HELP, make the problem happen, then send feedback."));

    sendBtn.onClick = [this] { send(); };
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    status.setFont (juce::FontOptions (13.0f));
    status.setJustificationType (juce::Justification::centredLeft);

    for (auto* c : std::initializer_list<juce::Component*> { &heading, &note, &kindLbl, &kind, &msgLbl, &message, &emailLbl, &email,
                                                             &includeLog, &sentLbl, &sentWith, &status, &sendBtn, &closeBtn })
        addAndMakeVisible (c);
    kindChanged();
    setSize (580, 640);
}

SendFeedback::~SendFeedback() { alive->store (false); }

void SendFeedback::paint (juce::Graphics& g) { g.fillAll (Theme::bg); }

void SendFeedback::resized()
{
    auto r = getLocalBounds().reduced (20);
    heading.setBounds (r.removeFromTop (26));
    note.setBounds (r.removeFromTop (36));
    r.removeFromTop (6);
    auto krow = r.removeFromTop (28);
    kindLbl.setBounds (krow.removeFromLeft (100));
    kind.setBounds (krow);
    r.removeFromTop (10);
    msgLbl.setBounds (r.removeFromTop (20));
    message.setBounds (r.removeFromTop (150));
    r.removeFromTop (10);
    emailLbl.setBounds (r.removeFromTop (20));
    email.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);
    includeLog.setBounds (r.removeFromTop (24));
    auto bottom = r.removeFromBottom (32);
    closeBtn.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    sendBtn.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (10);
    status.setBounds (bottom);
    r.removeFromBottom (10);
    r.removeFromTop (8);
    sentLbl.setBounds (r.removeFromTop (20));
    sentWith.setBounds (r);
}

void SendFeedback::kindChanged()
{
    const int id = kind.getSelectedId();
    message.setTextToShowWhenEmpty (id == 1 ? "What happened, and what did you expect? Steps to make it happen again help a lot."
                                    : id == 2 ? "What would you like RiffForge to do?"
                                              : "What's on your mind?",
                                    Theme::muted);
    message.repaint();
}

void SendFeedback::setStatus (const juce::String& s, bool error)
{
    status.setText (s, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, error ? Theme::rec : Theme::muted);
}

void SendFeedback::setBusy (bool b)
{
    busy = b;
    for (auto* c : std::initializer_list<juce::Component*> { &kind, &message, &email, &includeLog, &sendBtn })
        c->setEnabled (! b && (c != &includeLog || Diagnostics::logFile().existsAsFile()));
}

void SendFeedback::send()
{
    if (busy) return;
    if (sent) { if (onClose) onClose(); return; }
    const auto text = message.getText().trim();
    if (text.isEmpty()) { setStatus ("Write a few words about it first.", true); message.grabKeyboardFocus(); return; }
    const auto mail = email.getText().trim();
    if (mail.isNotEmpty() && ! Feedback::validEmail (mail)) { setStatus ("That email address doesn't look right.", true); email.grabKeyboardFocus(); return; }

    const auto k = kind.getSelectedId() == 2 ? Feedback::Kind::idea : kind.getSelectedId() == 3 ? Feedback::Kind::other : Feedback::Kind::bug;
    const auto log = includeLog.getToggleState() ? Feedback::logTail (Diagnostics::logFile()) : juce::String();
    const auto json = Feedback::requestJson (k, text, mail, version, os, items, log);
    const auto key = CloudShare::loadAccount (*st.props.getUserSettings()).key;
    setBusy (true);
    setStatus ("Sending...");
    juce::Thread::launch ([alive = alive, sp = juce::Component::SafePointer<SendFeedback> (this), json, key]
    {
        const auto result = Feedback::send (json, key);
        juce::MessageManager::callAsync ([alive, sp, result]
        {
            if (! alive->load() || sp == nullptr) return;
            sp->setBusy (false);
            if (! result.ok) { sp->setStatus (result.error, true); return; }
            sp->sent = true;
            sp->setStatus ("Thanks! Your feedback was sent.");
            sp->sendBtn.setButtonText ("DONE");
            sp->closeBtn.setVisible (false);
            for (auto* c : std::initializer_list<juce::Component*> { &sp->kind, &sp->message, &sp->email, &sp->includeLog })
                c->setEnabled (false);
            sp->sendBtn.setEnabled (true);
        });
    });
}
