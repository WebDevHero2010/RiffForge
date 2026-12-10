// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "AiDrummerBox.h"

static void styleLabel (juce::Label& l, float size, bool bold, juce::Colour c)
{
    l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (juce::Justification::topLeft);
    l.setMinimumHorizontalScale (1.0f);
}

AiDrummerBox::AiDrummerBox (AppState& s) : st (s), seed (juce::Time::currentTimeMillis())
{
    styleLabel (title, 15.0f, true, Theme::text);
    title.setText ("AI DRUMMER", juce::dontSendNotification);
    styleLabel (info, 12.5f, false, Theme::text);
    styleLabel (status, 12.0f, false, Theme::muted);
    for (auto* l : { &listenLabel, &variationLabel }) styleLabel (*l, 11.0f, true, Theme::muted);
    for (auto* l : { &steady, &wild }) styleLabel (*l, 10.5f, false, Theme::muted);
    listenLabel.setText ("LISTEN TO", juce::dontSendNotification);
    variationLabel.setText ("VARIATION", juce::dontSendNotification);
    steady.setText ("STEADY", juce::dontSendNotification);
    wild.setText ("ADVENTUROUS", juce::dontSendNotification);
    wild.setJustificationType (juce::Justification::topRight);

    listen.getProperties().set ("lcd", true);
    listen.setTooltip ("Which recordings the drummer follows. All layers: every note any of them plays.");
    variation.setSliderStyle (juce::Slider::LinearHorizontal);
    variation.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    variation.setRange (0.0, 1.0, 0.01);
    variation.setValue (st.props.getUserSettings()->getDoubleValue ("aiDrummerVariation", 0.3), juce::dontSendNotification);
    variation.onValueChange = [this] { st.props.getUserSettings()->setValue ("aiDrummerVariation", variation.getValue()); };
    variation.setTooltip ("Steady: a solid groove that sits on the riff. Adventurous: busier, more surprising ideas.");

    downloadBtn.setButtonText ("DOWNLOAD (" + juce::String (AiDrummer::Library::downloadMB) + " MB)");
    downloadBtn.onClick = [this]
    {
        status.setText ("Downloading...", juce::dontSendNotification);
        AiDrummer::Library::download ([this, a = alive] (juce::String error)
        {
            if (! a->load()) return;
            status.setText (error.isEmpty() ? "Installed. Ready when you are." : error, juce::dontSendNotification);
            update();
        });
        update();
    };
    writeBtn.setTooltip ("Listens to this riff and writes a drum part for it. Each press writes a new one; Undo brings back the last.");
    writeBtn.onClick = [this] { write(); };

    credit.setButtonText ("Model: Drumify (GrooVAE) by Google Magenta, Apache-2.0");
    credit.setURL (juce::URL ("https://magenta.tensorflow.org/groovae"));
    credit.setFont (juce::FontOptions (10.5f), false, juce::Justification::centredLeft);
    credit.setColour (juce::HyperlinkButton::textColourId, Theme::muted);

    for (auto* c : std::initializer_list<juce::Component*> { &title, &info, &status, &listenLabel, &variationLabel, &steady, &wild,
                                                             &downloadBtn, &writeBtn, &listen, &variation, &credit })
        addAndMakeVisible (c);
    fillLayers();
    update();
    setSize (380, 290);
}

AiDrummerBox::~AiDrummerBox() { alive->store (false); }

void AiDrummerBox::fillLayers()
{
    listen.clear (juce::dontSendNotification);
    listen.addItem ("ALL LAYERS", 1);
    const auto& r = st.riff();
    int recorded = 0;
    for (int i = 0; i < st.project.numTracks() && i < (int) r.takes.size(); ++i)
        if (r.takes[(size_t) i].isNotEmpty())
        {
            listen.addItem (juce::String (i + 1) + "  " + st.project.tracks[(size_t) i].name.toUpperCase(), i + 2);
            ++recorded;
        }
    listen.setSelectedId (1, juce::dontSendNotification);
    listen.setEnabled (recorded > 1);
}

void AiDrummerBox::update()
{
    const bool installed = AiDrummer::Library::isInstalled(), downloading = AiDrummer::Library::isDownloading();
    downloadBtn.setVisible (! installed);
    downloadBtn.setEnabled (! downloading);
    for (auto* c : std::initializer_list<juce::Component*> { &listen, &listenLabel, &variation, &variationLabel, &steady, &wild, &writeBtn })
        c->setVisible (installed);
    writeBtn.setEnabled (! busy && st.riff().numTakes() > 0);
    writeBtn.setButtonText (busy ? "LISTENING..." : wroteOnce ? "TRY ANOTHER" : "WRITE DRUMS");
    if (installed)
        info.setText (st.riff().numTakes() == 0
                          ? "Record a layer in this riff first. The drummer listens to what you played and writes a part that follows it."
                          : "Listens to this riff and writes a drum part that follows its rhythm. Edit it afterwards like any pattern.",
                      juce::dontSendNotification);
    else
        info.setText ("Play a riff and the AI Drummer writes a drum part that follows it, right on your computer. "
                      "It needs a one-time download of its model (" + juce::String (AiDrummer::Library::downloadMB) + " MB).",
                      juce::dontSendNotification);
    resized();
}

void AiDrummerBox::write()
{
    if (busy) return;
    juce::String error;
    auto model = AiDrummer::Library::model (error);
    if (! model) { status.setText (error, juce::dontSendNotification); update(); return; }

    // What the drummer hears, gathered here (the recordings are shared, read-only buffers).
    const auto& r = st.riff();
    const juce::String riffId = r.id;
    const int layer = listen.getSelectedId() - 2;   // -1 = all
    const int beats = r.beatsPerBar, bars = r.bars;
    const int useBars = juce::jmin (bars, 4);
    const int steps = beats * 4 * useBars;
    const double stepSeconds = 60.0 / juce::jmax (1, r.bpm) / 4.0;
    std::vector<std::pair<std::shared_ptr<const juce::AudioBuffer<float>>, double>> audio;
    for (int i = 0; i < (int) r.takes.size(); ++i)
    {
        if ((layer >= 0 && i != layer) || r.takes[(size_t) i].isEmpty()) continue;
        auto t = st.project.takes.find (r.takes[(size_t) i]);
        if (t != st.project.takes.end() && t->second.audio) audio.push_back ({ t->second.audio, t->second.sampleRate });
    }
    AiDrummer::Options o;
    o.variation = (float) variation.getValue();
    o.seed = ++seed;
    busy = true;
    status.setText ({}, juce::dontSendNotification);
    update();

    juce::Thread::launch ([this, a = alive, model, audio, o, beats, bars, steps, stepSeconds, riffId]
    {
        std::vector<AiDrummer::Rhythm> heard;
        for (auto& [buf, sr] : audio) heard.push_back (AiDrummer::detect (*buf, sr, stepSeconds, steps));
        const auto rhythm = AiDrummer::combine (heard);
        juce::String err;
        auto part = AiDrummer::generate (*model, rhythm, beats, bars, o, err);
        const int notes = rhythm.numNotes();
        juce::MessageManager::callAsync ([this, a, part, err, notes, riffId]
        {
            if (! a->load()) return;
            busy = false;
            auto* riff = st.project.findRiff (riffId);
            if (! part || riff == nullptr) { status.setText (part ? "That riff is gone." : err, juce::dontSendNotification); update(); return; }
            auto old = riff->drums;
            auto d = *part;
            d.enabled = old.enabled;       // the player's own settings stay
            d.intensity = old.intensity;
            d.swing = old.swing;
            d.unit = old.unit;
            riff->drums = d;
            wroteOnce = true;
            st.changed (R_DRUMS | R_EDITOR);
            if (st.toast) st.toast ("The AI Drummer wrote a " + juce::String (d.bars) + "-bar part for " + riff->name, "Undo",
                                    [&s = st, riffId, old] { if (auto* x = s.project.findRiff (riffId)) { x->drums = old; s.changed (R_DRUMS | R_EDITOR); } });
            status.setText ("Heard " + juce::String (notes) + " notes. Wrote a " + juce::String (d.bars) + "-bar"
                                + " part; press again for another idea.", juce::dontSendNotification);
            update();
            if (onWritten) onWritten();
        });
    });
}

void AiDrummerBox::paint (juce::Graphics& g)
{
    g.fillAll (Theme::panel);
}

void AiDrummerBox::resized()
{
    auto r = getLocalBounds().reduced (14, 12);
    title.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);
    info.setBounds (r.removeFromTop (48));
    r.removeFromTop (8);
    if (downloadBtn.isVisible())
    {
        downloadBtn.setBounds (r.removeFromTop (28).withWidth (170));
        r.removeFromTop (10);
    }
    else
    {
        listenLabel.setBounds (r.removeFromTop (16));
        listen.setBounds (r.removeFromTop (24));
        r.removeFromTop (10);
        variationLabel.setBounds (r.removeFromTop (16));
        variation.setBounds (r.removeFromTop (22));
        auto ends = r.removeFromTop (14);
        steady.setBounds (ends.removeFromLeft (ends.getWidth() / 2));
        wild.setBounds (ends);
        r.removeFromTop (10);
        writeBtn.setBounds (r.removeFromTop (28).withWidth (150));
        r.removeFromTop (8);
    }
    credit.setBounds (r.removeFromBottom (16));
    status.setBounds (r);
}
