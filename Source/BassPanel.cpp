// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Folders.h"
#include "BassPanel.h"
#include "Bass.h"
#include "KitLibrary.h"

static const juce::Colour bassColour { 0xff4fc3f7 };

static void label (juce::Label& l, float size, bool bold, juce::Colour c)
{
    l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour (juce::Label::textColourId, c);
    l.setMinimumHorizontalScale (1.0f);
}

BassPanel::BassPanel (AppState& s) : st (s), seed (juce::Time::currentTimeMillis())
{
    enabled.setTooltip ("Bass on or off in this riff");
    enabled.onClick = [this]
    {
        auto& b = st.riff().bass;
        b.enabled = enabled.getToggleState();
        // switched on with nothing written yet: write one (with no takes to listen to, it's just on: its lane shows)
        if (b.enabled && b.notes.empty() && st.riff().numTakes() > 0) { write(); return; }
        st.changed (R_EDITOR | R_DRUMS);
    };

    for (auto* c : { &bass, &style, &listen, &octave }) c->getProperties().set ("lcd", true);
    for (auto& s2 : Bassist::styles()) style.addItem (s2.name, (int) s2.style + 1);
    style.setTooltip ("How the bassist plays: hover a style in the list for what it does");
    style.onChange = [this]
    {
        if (busy) return;
        const auto id = style.getSelectedId();
        for (auto& s2 : Bassist::styles())
            if ((int) s2.style + 1 == id) style.setTooltip (s2.about);
        st.props.getUserSettings()->setValue ("bassStyle", style.getText());
        if (st.riff().numTakes() > 0) write();   // a new style: a new line
    };
    octave.addItem ("LOW", 1); octave.addItem ("NORMAL", 2); octave.addItem ("HIGH", 3);
    octave.setSelectedId (2, juce::dontSendNotification);
    octave.setTooltip ("Where on the neck: LOW is an octave down (a 5-string's low B and below the low E are folded up), HIGH an octave up");
    octave.onChange = [this] { if (! busy && st.riff().numTakes() > 0 && st.riff().bass.enabled) write(); };
    listen.setTooltip ("Which recordings the bassist follows. All layers: the guitars together (a layer named \"bass\" is left out)");
    bass.setTooltip ("The bass guitar for the whole song");
    bass.onChange = [this]
    {
        const int i = bass.getSelectedId() - 1;
        if (i < 0 || i >= bassIds.size() || bassIds[i] == st.project.bassInstrument) return;
        st.project.bassInstrument = bassIds[i];
        st.changed (R_DRUMS | R_EDITOR);
    };

    variation.setSliderStyle (juce::Slider::LinearHorizontal);
    variation.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    variation.setRange (0.0, 1.0, 0.01);
    variation.setValue (st.props.getUserSettings()->getDoubleValue ("bassVariation", 0.3), juce::dontSendNotification);
    variation.onValueChange = [this] { st.props.getUserSettings()->setValue ("bassVariation", variation.getValue()); };
    variation.setTooltip ("Plain: just the notes. Busier: octave jumps, fifths and passing notes (for the styles that use them)");

    writeBtn.setTooltip ("Listens to this riff and writes a bass line for it. Press again for another idea; Undo brings back the last");
    writeBtn.onClick = [this] { write(); };
    exportBtn.setTooltip ("Save this riff's bass line as a MIDI file");
    exportBtn.onClick = [this] { exportMidi(); };
    clearBtn.setTooltip ("Remove every note of this riff's bass line");
    clearBtn.onClick = [this]
    {
        auto& b = st.riff().bass;
        b.notes.clear(); b.style = "Cleared";
        st.changed (R_EDITOR | R_DRUMS);
        st.sayWithUndo ("Bass line cleared");
    };
    label (status, 12.0f, false, Theme::muted);
    status.setJustificationType (juce::Justification::centredLeft);

    roll.onEdit = [this] { st.changed (R_EDITOR | R_DRUMS); };

    for (auto& k : KitLibrary::basses())
    {
        auto* d = downloads.add (new DownloadRow());
        d->id = k.id;
        label (d->name, 13.0f, true, Theme::text);
        d->name.setText (k.id, juce::dontSendNotification);
        label (d->info, 11.5f, false, Theme::muted);
        d->button.onClick = [this, id = k.id]
        {
            auto& lib = KitLibrary::get();
            const auto stt = lib.status (id).state;
            if (stt == KitLibrary::State::downloading || stt == KitLibrary::State::unpacking) lib.cancel (id);
            else if (stt == KitLibrary::State::installed)
            {
                if (onDeleteBass) onDeleteBass (id);
                juce::String e;
                if (st.project.bassInstrument == id) { st.project.bassInstrument = Basses::defaultBass(); st.changed (R_DRUMS); }
                if (! lib.remove (id, e)) status.setText (e, juce::dontSendNotification);
            }
            else lib.download (id);
        };
        for (auto* c : std::initializer_list<juce::Component*> { &d->name, &d->info, &d->button }) addAndMakeVisible (c);
    }
    KitLibrary::get().addChangeListener (this);

    for (auto* c : std::initializer_list<juce::Component*> { &enabled, &bass, &style, &listen, &octave, &variation, &writeBtn, &exportBtn, &clearBtn, &status, &roll })
        addAndMakeVisible (c);
    {
        const auto saved = st.props.getUserSettings()->getValue ("bassStyle", Bassist::styles().front().name);
        style.setSelectedId ((int) Bassist::styleFromName (saved) + 1, juce::dontSendNotification);
    }
    rebuild();
}

BassPanel::~BassPanel()
{
    alive->store (false);
    KitLibrary::get().removeChangeListener (this);
}

void BassPanel::fillBasses()
{
    bass.clear (juce::dontSendNotification);
    bassIds.clear();
    for (auto* b : Basses::all())
    {
        if (! b->builtIn && ! KitLibrary::get().isInstalled (b->id) && b->id != st.project.bassInstrument) continue;
        bassIds.add (b->id);
        bass.addItem (b->id + (b->builtIn ? "  (built in)" : (KitLibrary::get().isInstalled (b->id) ? "" : "  (not installed)")), bassIds.size());
    }
    bass.setSelectedId (bassIds.indexOf (st.project.bassInstrument) + 1, juce::dontSendNotification);
}

void BassPanel::fillLayers()
{
    const int keep = listen.getSelectedId();
    listen.clear (juce::dontSendNotification);
    listen.addItem ("ALL LAYERS", 1);
    const auto& r = st.riff();
    for (int i = 0; i < r.numLayers(); ++i)
        if (r.takes[(size_t) i].isNotEmpty())
            listen.addItem (juce::String (i + 1) + "  " + r.names[(size_t) i].toUpperCase(), i + 2);
    listen.setSelectedId (listen.indexOfItemId (keep) >= 0 ? keep : 1, juce::dontSendNotification);
}

void BassPanel::updateDownloads()
{
    auto& lib = KitLibrary::get();
    for (auto* d : downloads)
    {
        const auto* def = KitLibrary::find (d->id);
        const auto s = lib.status (d->id);
        juce::String info = def != nullptr ? def->description : juce::String();
        switch (s.state)
        {
            case KitLibrary::State::installed:
                d->button.setButtonText ("DELETE");
                info = "Installed (" + KitLibrary::sizeText (s.bytesOnDisk) + "). " + info;
                break;
            case KitLibrary::State::downloading:
            case KitLibrary::State::unpacking:
                d->button.setButtonText ("CANCEL");
                info = s.message.isNotEmpty() ? s.message : juce::String ("Downloading...");
                break;
            case KitLibrary::State::failed:
                d->button.setButtonText ("TRY AGAIN");
                info = s.message;
                break;
            default:
                d->button.setButtonText ("DOWNLOAD  " + (def != nullptr ? KitLibrary::sizeText (def->downloadBytes) : juce::String()));
                break;
        }
        d->info.setText (info, juce::dontSendNotification);
        d->info.setTooltip (def != nullptr ? "By " + def->credit + ". Licence: " + def->licence + " (" + def->homepage + ")" : juce::String());
    }
}

void BassPanel::rebuild()
{
    const auto& r = st.riff();
    if (r.id != lastRiff) { lastRiff = r.id; writeBtn.setButtonText ("WRITE BASS LINE"); }
    enabled.setToggleState (r.bass.enabled, juce::dontSendNotification);
    fillBasses();
    fillLayers();
    updateDownloads();
    writeBtn.setEnabled (! busy && r.numTakes() > 0);
    exportBtn.setEnabled (! r.bass.notes.empty());
    clearBtn.setEnabled (! r.bass.notes.empty());
    if (! busy)
    {
        juce::String s;
        if (r.numTakes() == 0) s = "Record a layer in this riff first. The bassist listens to what you played and writes a line that follows it.";
        else if (r.bass.notes.empty()) s = "Press WRITE BASS LINE: the bassist listens to this riff and plays along.";
        else if (r.bass.stepsPerBar != r.beatsPerBar * 4) s = "The time signature changed since this line was written: write it again.";
        else s = juce::String ((int) r.bass.notes.size()) + " notes over " + juce::String (r.bass.bars) + (r.bass.bars == 1 ? " bar" : " bars")
                 + ". Click the roll to add a note or remove one; right-click a note to change its length.";
        status.setText (s, juce::dontSendNotification);
    }
    roll.repaint();
    repaint();
}

void BassPanel::setPlayStep (int step)
{
    if (roll.playStep == step) return;
    roll.playStep = step;
    roll.repaint();
}

void BassPanel::switchOn()
{
    enabled.setToggleState (true, juce::dontSendNotification);
    if (enabled.onClick) enabled.onClick();
}

void BassPanel::write()
{
    if (busy) return;
    const auto& r = st.riff();
    if (r.numTakes() == 0) { rebuild(); return; }
    const juce::String riffId = r.id;
    const int layer = listen.getSelectedId() - 2;
    const int beats = r.beatsPerBar, bars = r.bars;
    const int steps = beats * 4 * juce::jmin (bars, 8);
    const double stepSeconds = 60.0 / juce::jmax (1.0, r.beatBpm()) / 4.0;
    std::vector<std::pair<std::shared_ptr<const juce::AudioBuffer<float>>, double>> audio;
    for (int i = 0; i < (int) r.takes.size(); ++i)
    {
        if ((layer >= 0 && i != layer) || r.takes[(size_t) i].isEmpty()) continue;
        if (layer < 0 && Bassist::isBassLayer (r, i)) continue;
        auto t = st.project.takes.find (r.takes[(size_t) i]);
        if (t != st.project.takes.end() && t->second.audio) audio.push_back ({ t->second.audio, t->second.sampleRate });
    }
    Bassist::Options o;
    o.style = (Bassist::Style) juce::jmax (0, style.getSelectedId() - 1);
    o.octave = octave.getSelectedId() - 2;
    o.variation = (float) variation.getValue();
    o.seed = ++seed;
    const auto* inst = Basses::find (st.project.bassInstrument);
    o.lowest = inst != nullptr ? inst->lowest : 28;
    if (o.lowest < 28 && o.octave >= 0) o.lowest = 28;   // a 5-string's low B (or a detuned E) only when LOW is asked for
    const DrumPart drums = r.drums;
    busy = true;
    writeBtn.setEnabled (false);
    writeBtn.setButtonText ("LISTENING...");
    juce::Thread::launch ([this, a = alive, audio, o, drums, beats, bars, steps, stepSeconds, riffId]
    {
        std::vector<std::vector<Bassist::HeardNote>> heard;
        for (auto& [buf, sr] : audio) heard.push_back (Bassist::hear (*buf, sr, stepSeconds, steps));
        const auto notes = Bassist::combine (heard, steps);
        auto opts = o;
        opts.drums = &drums;
        juce::String err;
        auto part = Bassist::write (notes, beats, bars, opts, err);
        juce::MessageManager::callAsync ([this, a, part, err, riffId]
        {
            if (! a->load()) return;
            busy = false;
            writeBtn.setButtonText ("TRY ANOTHER");
            auto* riff = st.project.findRiff (riffId);
            if (! part || riff == nullptr)
            {
                rebuild();
                status.setText (part ? "That riff is gone." : err, juce::dontSendNotification);
                return;
            }
            riff->bass = *part;
            st.history.name ("Bass line for " + riff->name);
            st.changed (R_EDITOR | R_DRUMS);
            st.sayWithUndo ("The bassist wrote a " + part->style.toLowerCase() + " line for " + riff->name);
        });
    });
}

void BassPanel::exportMidi()
{
    const auto& r = st.riff();
    const auto b = r.bass;
    if (b.notes.empty()) return;
    chooser = std::make_unique<juce::FileChooser> ("Save the bass line as MIDI",
        Folders::exports (st.props.getUserSettings()).getChildFile (juce::File::createLegalFileName (r.name + " bass.mid")), "*.mid");
    const double bpm = r.bpm;   // (quarter notes)
    const int beats = r.beatsPerBar, unit = r.beatUnit;
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, b, bpm, beats, unit] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension ("mid")) f = f.withFileExtension ("mid");
            juce::MidiMessageSequence seq;
            constexpr int tpq = 480;
            const int perStep = tpq / unit;   // (a step is a 16th of a /4 beat, a 32nd of a /8 one)
            seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60'000'000.0 / bpm)), 0);
            seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (beats, unit), 0);
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, "Bass"), 0);
            seq.addEvent (juce::MidiMessage::programChange (1, 33), 0);   // General MIDI: Electric Bass (finger)
            for (auto& n : b.notes)
            {
                seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.velocity), n.step * perStep);
                seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), (n.step + n.length) * perStep - 1);
            }
            seq.updateMatchedPairs();
            juce::MidiFile mf;
            mf.setTicksPerQuarterNote (tpq);
            mf.addTrack (seq);
            f.deleteFile();
            juce::FileOutputStream out (f);
            if (out.openedOk() && mf.writeTo (out)) status.setText ("Saved " + f.getFileName(), juce::dontSendNotification);
            else status.setText ("Couldn't save " + f.getFullPathName(), juce::dontSendNotification);
        });
}

// ------------------------------------------------------------------ layout
juce::Rectangle<int> BassPanel::header() const { return getLocalBounds().reduced (16, 12).removeFromTop (92); }

void BassPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    auto h = r.removeFromTop (92);
    auto title = h.removeFromTop (30);
    title.removeFromLeft (190);                   // the title, painted
    enabled.setBounds (title.removeFromLeft (34).withSizeKeepingCentre (30, 18));
    title.removeFromLeft (16);
    bass.setBounds (title.removeFromLeft (260).withSizeKeepingCentre (260, 26));
    h.removeFromTop (22);                         // the labels, painted
    auto row = h.removeFromTop (28);
    style.setBounds (row.removeFromLeft (170)); row.removeFromLeft (12);
    listen.setBounds (row.removeFromLeft (170)); row.removeFromLeft (12);
    octave.setBounds (row.removeFromLeft (100)); row.removeFromLeft (12);
    variation.setBounds (row.removeFromLeft (150)); row.removeFromLeft (16);
    writeBtn.setBounds (row.removeFromLeft (150)); row.removeFromLeft (8);
    exportBtn.setBounds (row.removeFromRight (120)); row.removeFromRight (8);
    clearBtn.setBounds (row.removeFromRight (70));
    r.removeFromTop (8);
    status.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);
    auto dl = r.removeFromBottom (downloads.size() * 34 + 22);
    dl.removeFromTop (22);                        // "MORE BASSES", painted
    for (auto* d : downloads)
    {
        auto line = dl.removeFromTop (34).reduced (0, 4);
        d->button.setBounds (line.removeFromRight (170));
        line.removeFromRight (12);
        d->name.setBounds (line.removeFromLeft (190));
        d->info.setBounds (line);
    }
    r.removeFromBottom (8);
    roll.setBounds (r);
}

void BassPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::bg.withAlpha (0.0f));
    auto h = header();
    g.setColour (Theme::text);
    g.setFont (Skin::caption (18.0f, 0.08f));
    g.drawText (Theme::label ("VIRTUAL BASSIST"), h.removeFromTop (30).removeFromLeft (190), juce::Justification::centredLeft);
    g.setColour (Theme::muted);
    g.setFont (Skin::caption (10.5f, 0.15f));
    auto lab = [&] (juce::Component& c, const char* t) { g.drawText (Theme::label (t), c.getBounds().translated (0, -18).withHeight (16), juce::Justification::centredLeft); };
    lab (style, "STYLE"); lab (listen, "LISTEN TO"); lab (octave, "OCTAVE"); lab (variation, "VARIATION");
    g.drawText (Theme::soft() ? "On" : "ON", enabled.getBounds().translated (0, Theme::soft() ? -18 : -14), juce::Justification::centred);
    if (! downloads.isEmpty())
    {
        auto top = downloads.getFirst()->name.getBounds().getY() - 22;
        g.drawText (Theme::label ("MORE BASSES (FREE DOWNLOADS)"), getLocalBounds().reduced (16, 0).withY (top).withHeight (18), juce::Justification::centredLeft);
    }
}

// ------------------------------------------------------------------ the roll
void BassPanel::Roll::range (int& lo, int& hi) const
{
    const auto& b = st.riff().bass;
    const auto* inst = Basses::find (st.project.bassInstrument);
    lo = inst != nullptr ? juce::jmin (28, inst->lowest) : 28;
    hi = lo + 24;
    for (auto& n : b.notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
}

bool BassPanel::Roll::cellAt (juce::Point<float> p, int& step, int& pitch) const
{
    const auto& b = st.riff().bass;
    const auto c = cells().toFloat();
    if (! c.contains (p) || b.length() <= 0) return false;
    int lo, hi; range (lo, hi);
    step = juce::jlimit (0, b.length() - 1, (int) ((p.x - c.getX()) / c.getWidth() * b.length()));
    pitch = juce::jlimit (lo, hi, hi - (int) ((p.y - c.getY()) / c.getHeight() * (hi - lo + 1)));
    return true;
}

void BassPanel::Roll::paint (juce::Graphics& g)
{
    const auto& r = st.riff();
    auto b = r.bass;
    if (b.length() <= 0 || b.stepsPerBar != r.beatsPerBar * 4) { b.stepsPerBar = r.beatsPerBar * 4; b.bars = juce::jmin (r.bars, 8); }
    const auto c = cells().toFloat();
    g.setColour (Theme::screen);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
    int lo, hi; range (lo, hi);
    const int rows = hi - lo + 1, len = b.length();
    const float rh = c.getHeight() / rows, cw = c.getWidth() / len;
    // the rows: black keys darker, the note names of every E, A, D and G (the open strings)
    for (int p = lo; p <= hi; ++p)
    {
        const float y = c.getY() + (hi - p) * rh;
        const int pc = p % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        if (black) { g.setColour (Theme::line.withAlpha (0.35f)); g.fillRect (c.getX(), y, c.getWidth(), rh); }
        if (pc == 4 || pc == 9 || pc == 2 || pc == 7 || pc == 11)
        {
            g.setColour (Theme::muted);
            g.setFont (Skin::font (juce::jlimit (8.0f, 11.0f, rh * 0.95f)));
            g.drawText (Bassist::noteName (p), 4, (int) y, 36, (int) rh, juce::Justification::centredRight);
        }
    }
    // beats and bars
    for (int s = 0; s <= len; ++s)
    {
        const float x = c.getX() + s * cw;
        g.setColour (Theme::line.withAlpha (s % b.stepsPerBar == 0 ? 1.0f : s % 4 == 0 ? 0.55f : 0.18f));
        g.fillRect (x, c.getY(), 1.0f, c.getHeight());
        if (s % b.stepsPerBar == 0 && s < len)
        {
            g.setColour (Theme::muted);
            g.setFont (Skin::font (10.0f, true));
            g.drawText (Theme::label ("BAR ") + juce::String (s / b.stepsPerBar + 1), (int) x + 4, 0, 60, 14, juce::Justification::centredLeft);
        }
    }
    // the notes
    for (auto& n : b.notes)
    {
        if (n.pitch < lo || n.pitch > hi) continue;
        auto box = juce::Rectangle<float> (c.getX() + n.step * cw + 1, c.getY() + (hi - n.pitch) * rh + 1, juce::jmax (3.0f, n.length * cw - 2), juce::jmax (3.0f, rh - 2));
        g.setColour (bassColour.withAlpha (0.45f + 0.55f * n.velocity / 127.0f));
        g.fillRoundedRectangle (box, 3);
        if (box.getWidth() > 26 && rh > 9)
        {
            g.setColour (juce::Colours::black.withAlpha (0.75f));
            g.setFont (Skin::font (juce::jlimit (8.0f, 11.0f, rh * 0.8f), true));
            g.drawText (Bassist::noteName (n.pitch), box.reduced (3, 0), juce::Justification::centredLeft);
        }
    }
    if (playStep >= 0 && playStep < len)
    {
        g.setColour (Theme::accent.withAlpha (0.8f));
        g.fillRect (c.getX() + playStep * cw, c.getY(), 2.0f, c.getHeight());
    }
    if (! b.enabled || b.notes.empty())
    {
        g.setColour (Theme::muted.withAlpha (0.8f));
        g.setFont (Skin::font (14.0f));
        g.drawText (b.notes.empty() ? "No bass line yet" : "Bass is off in this riff", c.toNearestInt(), juce::Justification::centred);
    }
}

void BassPanel::Roll::mouseDown (const juce::MouseEvent& e)
{
    auto& r = st.riff();
    auto& b = r.bass;
    if (b.stepsPerBar != r.beatsPerBar * 4 || b.length() <= 0) { b.stepsPerBar = r.beatsPerBar * 4; b.bars = juce::jmin (r.bars, 8); b.notes.clear(); }
    int step, pitch;
    if (! cellAt (e.position, step, pitch)) return;
    auto hit = std::find_if (b.notes.begin(), b.notes.end(), [&] (auto& n) { return n.pitch == pitch && step >= n.step && step < n.step + n.length; });
    if (e.mods.isPopupMenu())
    {
        if (hit == b.notes.end()) return;
        juce::PopupMenu m;
        m.addSectionHeader (Bassist::noteName (hit->pitch) + " length");
        const int lens[] = { 1, 2, 3, 4, 6, 8, 16 };
        const char* names[] = { "16th", "8th", "dotted 8th", "quarter", "dotted quarter", "half", "whole" };
        for (int k = 0; k < 7; ++k) m.addItem (k + 1, names[k], true, hit->length == lens[k]);
        const int at = hit->step, p = hit->pitch;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, at, p, lens] (int res)
        {
            if (res <= 0) return;
            auto& bb = st.riff().bass;
            for (auto& n : bb.notes)
                if (n.step == at && n.pitch == p) n.length = juce::jmin (lens[res - 1], bb.length() - at);
            // one note at a time: a longer note ends where the next starts
            std::sort (bb.notes.begin(), bb.notes.end(), [] (auto& x, auto& y) { return x.step < y.step; });
            for (size_t k = 0; k + 1 < bb.notes.size(); ++k) bb.notes[k].length = juce::jmax (1, juce::jmin (bb.notes[k].length, bb.notes[k + 1].step - bb.notes[k].step));
            bb.style = "Edited";
            if (onEdit) onEdit();
        });
        return;
    }
    if (hit != b.notes.end()) b.notes.erase (hit);
    else
    {
        // a new 8th note; whatever it lands on is replaced (one note at a time)
        BassNote n { step, juce::jmin (2, b.length() - step), pitch, 100 };
        b.notes.erase (std::remove_if (b.notes.begin(), b.notes.end(), [&] (auto& x) { return x.step < n.step + n.length && n.step < x.step + x.length && x.step >= n.step; }), b.notes.end());
        for (auto& x : b.notes) if (x.step < n.step && x.step + x.length > n.step) x.length = n.step - x.step;
        b.notes.push_back (n);
        std::sort (b.notes.begin(), b.notes.end(), [] (auto& x, auto& y) { return x.step < y.step; });
        b.enabled = true;
    }
    b.style = "Edited";
    if (onEdit) onEdit();
}
