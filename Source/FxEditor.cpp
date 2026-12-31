// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FxEditor.h"
#include "FxChoices.h"

namespace
{
    juce::String hz (double v) { return v >= 1000 ? juce::String (v / 1000.0, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
    juce::String db (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String pct (double v) { return juce::String (juce::roundToInt (v)) + "%"; }
    juce::String ms (double v) { return v >= 1000 ? juce::String (v / 1000.0, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; }
    juce::String tenth (double v) { return juce::String (v, 1); }

    using FxUi::choicesFor;
    const char* aboutSlot (const juce::String& slot)
    {
        if (slot == "filter") return "Takes away the lows (high-pass), the highs (low-pass) or both (band-pass); resonance adds a peak at the cutoff. Envelope makes it an auto-wah.";
        if (slot == "drive") return "Adds grit: warm saturation, hard clipping, a buzzy fuzz, or a lo-fi bit crusher.";
        if (slot == "eq") return "Low and high shelves and a mid band, each at a frequency you set, and a low cut and a high cut.";
        if (slot == "comp") return "Evens out the level: louder than the threshold is turned down by the ratio.";
        if (slot == "mod") return "Chorus, flanger, phaser and vibrato move the pitch a little; tremolo moves the volume, auto-pan the side, and the sweeps a filter. Free, or in time with the riff.";
        if (slot == "delay") return "Echoes, free or in time with the riff; ping-pong bounces them left and right.";
        if (slot == "reverb") return "A space around the sound: a room, a hall, a plate, a spring, or shiny.";
        return "";
    }
}

// ---------------------------------------------------------------------------------------- a slot
struct FxStripEditor::Card : juce::Component
{
    Card (FxStripEditor& o, const juce::String& slotId) : owner (o), id (slotId)
    {
        power.setButtonText (Theme::label (FxStrip::slotName (id).toUpperCase()));
        power.setClickingTogglesState (true);
        power.setTooltip (juce::String (aboutSlot (id)) + " Click to switch it on or off.");
        power.onClick = [this]
        {
            if (auto* s = owner.strip()) { s->setOn (id, power.getToggleState()); owner.edited (true); }
            refresh();
        };
        addAndMakeVisible (power);
        for (auto& c : choicesFor (id)) choice.addItem (c.label, (int) (&c - choicesFor (id).data()) + 1);
        if (choice.getNumItems() > 0)
        {
            choice.onChange = [this]
            {
                auto* s = owner.strip();
                const int i = choice.getSelectedId() - 1;
                if (s == nullptr || i < 0 || i >= (int) choicesFor (id).size()) return;
                if (auto* t = FxUi::typeOf (*s, id)) *t = choicesFor (id)[(size_t) i].id;
                if (! s->isOn (id)) s->setOn (id, true);   // picking one means you want it
                owner.edited (false);
                refresh();
            };
            addAndMakeVisible (choice);
        }
        // 2.4.5: the extra menus (the EQ's cuts, the modulation's shape and sync, the filter's mode)
        for (auto& x : FxUi::extrasFor (id))
        {
            auto* box = extras.add (new juce::ComboBox());
            for (size_t i = 0; i < x.items.size(); ++i) box->addItem (x.items[i].label, (int) i + 1);
            box->setTooltip (x.tip);
            const int which = extras.size() - 1;
            box->onChange = [this, which, box]
            {
                auto* s = owner.strip();
                const auto& ex = FxUi::extrasFor (id)[(size_t) which];
                const int i = box->getSelectedId() - 1;
                if (s == nullptr || i < 0 || i >= (int) ex.items.size()) return;
                ex.set (*s, ex.items[(size_t) i].id);
                if (! ex.view)
                {
                    if (! s->isOn (id)) s->setOn (id, true);
                    owner.edited (false);
                }
                refresh();
            };
            addAndMakeVisible (box);
        }
        // the knobs: name, range, default, how it reads, and the setting it turns
        auto knob = [this] (const char* name, double lo, double hi, double step, double def, std::function<juce::String (double)> fmt,
                            std::function<float& (FxStrip&)> field, double mid = 0)
        {
            auto* k = knobs.add (new Knob (name, lo, hi, step, def, std::move (fmt)));
            if (mid > 0) k->slider.setSkewFactorFromMidPoint (mid);
            k->onChange = [this, field] (double v)
            {
                if (auto* s = owner.strip()) { field (*s) = (float) v; if (! s->isOn (id)) { s->setOn (id, true); power.setToggleState (true, juce::dontSendNotification); } owner.edited (false); }
                dim();
            };
            fields.push_back (field);
            names.add (name);
            addAndMakeVisible (k);
        };
        // 2.4.5: the sequence's steps and the four taps, drawn and dragged
        if (id == "filter" || id == "delay")
        {
            juce::Component& pad = id == "filter" ? (juce::Component&) stepPad : (juce::Component&) tapPad;
            stepPad.strip = tapPad.strip = [this] { return owner.strip(); };
            tapPad.bpm = [this] { auto* r = owner.st.project.findRiff (owner.riffId); return r != nullptr ? r->bpm : 120.0; };
            stepPad.onEdit = tapPad.onEdit = [this] { if (auto* s = owner.strip()) { if (! s->isOn (id)) { s->setOn (id, true); power.setToggleState (true, juce::dontSendNotification); } owner.edited (false); } };
            addChildComponent (pad);
        }
        if (id == "filter")
        {
            knob ("Cutoff", 40, 18000, 1, 4000, hz, [] (FxStrip& s) -> float& { return s.filter.cutoff; }, 1000);
            knob ("Resonance", 0, 10, 0.1, 1, tenth, [] (FxStrip& s) -> float& { return s.filter.resonance; });
            knob ("Sensitivity", 0, 10, 0.1, 5, tenth, [] (FxStrip& s) -> float& { return s.filter.sensitivity; });
        }
        else if (id == "drive")
        {
            knob ("Amount", 0, 10, 0.1, 4, tenth, [] (FxStrip& s) -> float& { return s.drive.amount; });
            knob ("Tone", 0, 10, 0.1, 6, tenth, [] (FxStrip& s) -> float& { return s.drive.tone; });
            // 2.4.5: 3 bands: the band picked in the menu
            knob ("Level", -24, 12, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].level; });
            knob ("Drive", 0, 36, 0.5, 12, db, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].drive; });
            knob ("Comp", 0, 10, 0.1, 0, tenth, [] (FxStrip& s) -> float& { return s.drive.bands[(size_t) juce::jlimit (0, 2, s.drive.editBand)].comp; });
            knob ("Lo X", 60, 2000, 1, 400, hz, [] (FxStrip& s) -> float& { return s.drive.lowX; }, 400);
            knob ("Hi X", 800, 12000, 1, 4000, hz, [] (FxStrip& s) -> float& { return s.drive.highX; }, 3000);
            knob ("Mix", 0, 100, 1, 100, pct, [] (FxStrip& s) -> float& { return s.drive.mix; });
        }
        else if (id == "eq")
        {
            knob ("Low", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.low; });
            knob ("Low freq", 40, 500, 1, 120, hz, [] (FxStrip& s) -> float& { return s.eq.lowFreq; }, 120);
            knob ("Mid", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.mid; });
            knob ("Mid freq", 200, 5000, 1, 1000, hz, [] (FxStrip& s) -> float& { return s.eq.midFreq; }, 1000);
            knob ("High", -15, 15, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.eq.high; });
            knob ("High freq", 1500, 12000, 1, 6000, hz, [] (FxStrip& s) -> float& { return s.eq.highFreq; }, 4000);
        }
        else if (id == "comp")
        {
            knob ("Threshold", -50, 0, 0.5, -18, db, [] (FxStrip& s) -> float& { return s.comp.threshold; });
            knob ("Ratio", 1, 20, 0.1, 4, [] (double v) { return juce::String (v, 1) + ":1"; }, [] (FxStrip& s) -> float& { return s.comp.ratio; }, 4);
            knob ("Attack", 0.5, 100, 0.1, 10, ms, [] (FxStrip& s) -> float& { return s.comp.attack; }, 10);
            knob ("Release", 20, 1000, 1, 150, ms, [] (FxStrip& s) -> float& { return s.comp.release; }, 150);
            knob ("Makeup", 0, 24, 0.5, 0, db, [] (FxStrip& s) -> float& { return s.comp.makeup; });
        }
        else if (id == "mod")
        {
            knob ("Rate", 0.05, 10, 0.01, 1, [] (double v) { return juce::String (v, 2) + " Hz"; }, [] (FxStrip& s) -> float& { return s.mod.rate; }, 1);
            knob ("Depth", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.mod.depth; });
            knob ("Mix", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.mod.mix; });
        }
        else if (id == "delay")
        {
            knob ("Time", 20, 2000, 1, 375, ms, [] (FxStrip& s) -> float& { return s.delay.time; }, 400);
            knob ("Feedback", 0, 95, 1, 35, pct, [] (FxStrip& s) -> float& { return s.delay.feedback; });
            knob ("Damping", 0, 100, 1, 48, pct, [] (FxStrip& s) -> float& { return s.delay.damping; });
            knob ("Mix", 0, 100, 1, 25, pct, [] (FxStrip& s) -> float& { return s.delay.mix; });
            pingPong.setButtonText ("Ping-pong");
            pingPong.setTooltip ("Echoes bounce from left to right");
            pingPong.onClick = [this] { if (auto* s = owner.strip()) { s->delay.pingPong = pingPong.getToggleState(); owner.edited (false); } };
            addAndMakeVisible (pingPong);
        }
        else if (id == "reverb")
        {
            knob ("Size", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.reverb.size; });
            knob ("Damping", 0, 100, 1, 50, pct, [] (FxStrip& s) -> float& { return s.reverb.damping; });
            knob ("Mix", 0, 100, 1, 25, pct, [] (FxStrip& s) -> float& { return s.reverb.mix; });
        }
        refresh();
    }

    void refresh()
    {
        auto* s = owner.strip();
        if (s == nullptr) return;
        power.setToggleState (s->isOn (id), juce::dontSendNotification);
        for (size_t i = 0; i < fields.size(); ++i) knobs[(int) i]->setValue (fields[i] (*s));
        const juce::String current = FxUi::typeOf (*s, id) != nullptr ? *FxUi::typeOf (*s, id) : juce::String();
        const auto& cs = choicesFor (id);
        for (size_t i = 0; i < cs.size(); ++i) if (current == cs[i].id) choice.setSelectedId ((int) i + 1, juce::dontSendNotification);
        pingPong.setToggleState (s->delay.pingPong, juce::dontSendNotification);
        for (int e = 0; e < extras.size(); ++e)
        {
            const auto& ex = FxUi::extrasFor (id)[(size_t) e];
            const auto v = ex.get (*s);
            for (size_t i = 0; i < ex.items.size(); ++i) if (v == ex.items[i].id) extras[e]->setSelectedId ((int) i + 1, juce::dontSendNotification);
            extras[e]->setVisible (FxUi::extraShown (ex, *s));
        }
        for (int i = 0; i < knobs.size(); ++i) knobs[i]->setVisible (FxUi::knobShown (id, names[i], *s));
        stepPad.setVisible (id == "filter" && s->filter.mode == "sequence");
        tapPad.setVisible (id == "delay" && s->delay.mode == "taps");
        pingPong.setVisible (id == "delay" && s->delay.mode != "taps");
        stepPad.repaint(); tapPad.repaint();
        resized();
        dim();
    }
    void dim()
    {
        auto* s = owner.strip();
        const bool on = s != nullptr && s->isOn (id);
        for (auto* k : knobs) k->setAlpha (on ? 1.0f : 0.5f);
        choice.setAlpha (on ? 1.0f : 0.6f);
        pingPong.setAlpha (on ? 1.0f : 0.6f);
        for (auto* x : extras) x->setAlpha (on ? 1.0f : 0.6f);
        // a synced modulation: the rate comes from the riff's tempo; the filter's sensitivity is for envelope mode
        if (id == "mod" && s != nullptr && ! knobs.isEmpty())
        {
            knobs[0]->setEnabled (s->mod.sync == "off");
            knobs[0]->slider.setTooltip (s->mod.sync == "off" ? juce::String() : "In time with the riff (pick Free to set the rate yourself)");
        }
        // a synced delay: the time comes from the riff's tempo
        if (id == "delay" && s != nullptr && ! knobs.isEmpty())
        {
            knobs[0]->setEnabled (s->delay.sync == "off");
            knobs[0]->slider.setTooltip (s->delay.sync == "off" ? juce::String() : "In time with the riff: " + s->delay.sync + " (pick Free to set the time yourself)");
        }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto* s = owner.strip();
        const bool on = s != nullptr && s->isOn (id);
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Theme::panel2.withAlpha (on ? 0.95f : 0.6f)); g.fillRoundedRectangle (b, 8);
        g.setColour (on ? Theme::accent.withAlpha (0.8f) : Theme::line2); g.drawRoundedRectangle (b, 8, on ? 1.5f : 1.0f);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        power.setBounds (r.removeFromTop (28));
        r.removeFromTop (8);
        if (choice.getNumItems() > 0) { choice.setBounds (r.removeFromTop (24)); r.removeFromTop (6); }
        else if (extras.isEmpty()) r.removeFromTop (30);
        // (the extra menus that show: two short ones share a row)
        juce::Array<juce::ComboBox*> shownExtras;
        for (auto* x : extras) if (x->isVisible()) shownExtras.add (x);
        for (int i = 0; i < shownExtras.size(); ++i)
        {
            auto row = r.removeFromTop (24);
            const bool pair = i + 1 < shownExtras.size() && id == "filter" && i >= 1;   // the sequence's steps and step length
            if (pair) { shownExtras[i]->setBounds (row.removeFromLeft (row.getWidth() / 2 - 2)); row.removeFromLeft (4); shownExtras[++i]->setBounds (row); }
            else shownExtras[i]->setBounds (row);
            r.removeFromTop (6);
        }
        if (stepPad.isVisible()) { stepPad.setBounds (r.removeFromTop (48)); r.removeFromTop (6); }
        if (tapPad.isVisible()) { tapPad.setBounds (r.removeFromTop (64)); r.removeFromTop (6); }
        if (pingPong.isVisible()) { pingPong.setBounds (r.removeFromBottom (24)); r.removeFromBottom (2); }
        juce::Array<Knob*> shown;
        for (auto* k : knobs) if (k->isVisible()) shown.add (k);
        const int cols = 2, rows = (shown.size() + cols - 1) / cols;
        const int kw = r.getWidth() / cols, kh = juce::jmin (74, r.getHeight() / juce::jmax (1, rows));
        for (int i = 0; i < shown.size(); ++i)
        {
            const int row = i / cols, col = i % cols;
            const int inRow = juce::jmin (cols, shown.size() - row * cols);
            const int x = r.getX() + (inRow == 1 ? (r.getWidth() - kw) / 2 : col * kw);
            shown[i]->setBounds (x, r.getY() + row * kh, kw, kh);
        }
    }

    FxStripEditor& owner;
    juce::String id;
    juce::TextButton power;
    juce::ComboBox choice;
    juce::ToggleButton pingPong;
    juce::OwnedArray<juce::ComboBox> extras;
    FxUi::StepPad stepPad;
    FxUi::TapPad tapPad;
    juce::StringArray names;   // the knobs'
    juce::OwnedArray<Knob> knobs;
    std::vector<std::function<float& (FxStrip&)>> fields;
};

// ---------------------------------------------------------------------------------------- the strip
FxStripEditor::FxStripEditor (AppState& s, Kind k, const juce::String& rid, int l) : st (s), kind (k), riffId (rid), layer (l)
{
    for (auto& id : FxStrip::slotIds()) addAndMakeVisible (cards.add (new Card (*this, id)));
    allOff.setButtonText ("ALL OFF");
    allOff.setTooltip (kind == Kind::riff ? "Switch off every effect in this riff: these RIFF FX and each layer's own FX (their settings are kept)"
                                          : "Switch every effect in this strip off (their settings are kept)");
    allOff.onClick = [this]
    {
        if (auto* x = strip())
        {
            for (auto& id : FxStrip::slotIds()) x->setOn (id, false);
            // RIFF FX: everything in this riff, so nothing a COPY TO ALL LAYERS gave out stays on
            if (kind == Kind::riff)
                if (auto* r = st.project.findRiff (riffId))
                    for (auto& m : r->mix) for (auto& id : FxStrip::slotIds()) m.fx.setOn (id, false);
            st.history.name (kind == Kind::riff ? "All RIFF FX off in " + (st.project.findRiff (riffId) != nullptr ? st.project.findRiff (riffId)->name : juce::String())
                                                : "All " + title().upToFirstOccurrenceOf (":", false, false) + " off");
            st.changed (kind == Kind::song ? (R_SONG | R_EDITOR) : R_EDITOR);
            repaint();
        }
        for (auto* c : cards) c->refresh();
    };
    addAndMakeVisible (allOff);
    presets.setTooltip ("FX presets: load one, or save these FX to use on any layer, riff or song");
    presets.onClick = [this] { showPresets(); };
    addAndMakeVisible (presets);
    if (kind == Kind::layer)
    {
        // 2.4.4: COPY TO ALL LAYERS stays inside this riff (MASTER FX is for the whole song)
        const auto* r = st.project.findRiff (riffId);
        const auto name = r != nullptr ? r->layerName (layer) : juce::String();
        const int others = r != nullptr ? juce::jmax (0, juce::jmin (r->numLayers(), (int) r->mix.size()) - 1) : 0;
        copyAll.setButtonText ("COPY TO ALL LAYERS");
        copyAll.setTooltip (others > 0 ? "Give these FX to every other layer in this riff (" + juce::String (others) + juce::String (others == 1 ? " more)" : " more)")
                                       : "This riff has no other layers yet");
        copyAll.setEnabled (others > 0);
        copyAll.onClick = [this, name]
        {
            auto* rf = st.project.findRiff (riffId);
            if (rf == nullptr || layer < 0 || layer >= (int) rf->mix.size()) return;
            const auto fx = rf->mix[(size_t) layer].fx;
            int n = 0;
            for (int i = 0; i < juce::jmin (rf->numLayers(), (int) rf->mix.size()); ++i)
                if (i != layer) { rf->mix[(size_t) i].fx = fx; ++n; }
            st.history.name ("Copy FX of " + name + " to every layer in " + rf->name);
            st.changed (R_EDITOR);
            st.sayWithUndo ("Copied the FX of " + name + " to " + juce::String (n) + (n == 1 ? " layer" : " layers") + " in " + rf->name);
        };
        addAndMakeVisible (copyAll);
        subtitle = "On this layer's recorded sound, before its volume and pan. Every take of it, in this riff.";
    }
    else if (kind == Kind::riff)
    {
        drumsBass.setTooltip ("These RIFF FX on this riff's drums and bass too, not only its recorded layers");
        drumsBass.setToggleState (st.project.findRiff (riffId) == nullptr || (st.project.findRiff (riffId)->fxDrums && st.project.findRiff (riffId)->fxBass), juce::dontSendNotification);
        drumsBass.onClick = [this] { if (auto* r = st.project.findRiff (riffId)) { r->fxDrums = r->fxBass = drumsBass.getToggleState(); edited (false); } };
        addAndMakeVisible (drumsBass);
        subtitle = "On every layer in this riff (after each layer's own FX). Only this riff: MASTER FX is for the whole song";
    }
    else
    {
        // MASTER FX: the whole song, and the Virtual Drummer and Virtual Bassist if you like
        songDrums.setToggleState (st.project.songFxDrums, juce::dontSendNotification);
        songBass.setToggleState (st.project.songFxBass, juce::dontSendNotification);
        songDrums.setTooltip ("MASTER FX on the Virtual Drummer too");
        songBass.setTooltip ("MASTER FX on the Virtual Bassist too");
        songDrums.onClick = [this] { st.project.songFxDrums = songDrums.getToggleState(); st.history.name ("MASTER FX on the drummer"); edited (false); };
        songBass.onClick = [this] { st.project.songFxBass = songBass.getToggleState(); st.history.name ("MASTER FX on the bassist"); edited (false); };
        addAndMakeVisible (songDrums);
        addAndMakeVisible (songBass);
        subtitle = "On every riff in the song, on top of each riff's RIFF FX, before the master limiter. Stems are exported without them.";
    }
    setSize (cards.size() * cardW + (cards.size() - 1) * gap + 32, 56 + cardH + 52);
}

FxStripEditor::~FxStripEditor() = default;

FxStrip* FxStripEditor::strip()
{
    if (kind == Kind::song) return &st.project.songFx;
    auto* r = st.project.findRiff (riffId);
    if (r == nullptr) return nullptr;
    if (kind == Kind::riff) return &r->fx;
    return layer >= 0 && layer < (int) r->mix.size() ? &r->mix[(size_t) layer].fx : nullptr;
}

juce::String FxStripEditor::title() const
{
    const auto* r = st.project.findRiff (riffId);
    if (kind == Kind::song) return "MASTER FX: the whole song";
    if (kind == Kind::riff) return "RIFF FX: " + (r != nullptr ? r->name : juce::String());
    return "Layer FX: " + (r != nullptr ? r->layerName (layer) + "  (" + r->name + ")" : juce::String());
}

void FxStripEditor::edited (bool onOff)
{
    // the sound now; the FX buttons when something's switched on or off
    st.changed (onOff ? (kind == Kind::song ? (R_SONG | R_EDITOR) : R_EDITOR) : 0);
    repaint();
}

void FxStripEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::panel);
    auto r = getLocalBounds().reduced (16, 10);
    g.setColour (Theme::text);
    g.setFont (Skin::font (16.0f, true));
    g.drawText (title(), r.removeFromTop (22), juce::Justification::centredLeft, true);
    g.setColour (Theme::muted);
    g.setFont (Skin::font (12.0f));
    auto line = subtitle;
    if (kind == Kind::riff) line << (drumsBass.getToggleState() ? ", and its drums and bass." : "; not its drums and bass.");
    if (kind == Kind::song) { g.setColour (Theme::fx4all); g.fillRect (getLocalBounds().removeFromTop (3)); }
    g.drawText (line, r.removeFromTop (18), juce::Justification::centredLeft, true);
}

void FxStripEditor::resized()
{
    auto r = getLocalBounds().reduced (16, 10);
    r.removeFromTop (46);
    auto row = r.removeFromTop (cardH);
    for (auto* c : cards) { c->setBounds (row.removeFromLeft (cardW)); row.removeFromLeft (gap); }
    r.removeFromTop (12);
    auto foot = r.removeFromTop (28);
    allOff.setBounds (foot.removeFromRight (90));
    foot.removeFromRight (8);
    presets.setBounds (foot.removeFromRight (100));
    foot.removeFromRight (8);
    if (copyAll.isVisible()) { copyAll.setBounds (foot.removeFromRight (160)); foot.removeFromRight (8); }
    if (drumsBass.isVisible()) drumsBass.setBounds (foot.removeFromLeft (200));
    if (songDrums.isVisible()) { songDrums.setBounds (foot.removeFromLeft (150)); foot.removeFromLeft (8); songBass.setBounds (foot.removeFromLeft (150)); }
}

void FxStripEditor::applyPreset (const FxPresets::Preset& p)
{
    auto* x = strip();
    if (x == nullptr) return;
    *x = p.fx;
    st.history.name ("FX preset " + p.name + " on " + title().upToFirstOccurrenceOf (":", false, false)
                     + (kind == Kind::song ? juce::String() : " " + title().fromFirstOccurrenceOf (": ", false, false)));
    for (auto* c : cards) c->refresh();
    edited (true);
}

void FxStripEditor::showPresets()
{
    presetMenu (st, presets, [this] { return strip(); }, [this] (const FxPresets::Preset& p) { applyPreset (p); });
}

void FxStripEditor::presetMenu (AppState& st, juce::Component& anchor, std::function<FxStrip* ()> strip, std::function<void (const FxPresets::Preset&)> apply)
{
    auto* settings = st.props.getUserSettings();
    const auto& factory = FxPresets::builtIn();
    const auto own = FxPresets::mine (*settings);
    juce::PopupMenu m, del;
    m.addSectionHeader ("RiffForge presets");
    for (int i = 0; i < (int) factory.size(); ++i) m.addItem (100 + i, factory[(size_t) i].name);
    m.addSectionHeader ("My presets");
    if (own.empty()) m.addItem (-1, "(none yet: save one below)", false);
    for (int i = 0; i < (int) own.size(); ++i) { m.addItem (1000 + i, own[(size_t) i].name); del.addItem (2000 + i, own[(size_t) i].name); }
    m.addSeparator();
    const bool any = strip() != nullptr && strip()->active();
    m.addItem (1, "Save these FX as a preset...", any);
    m.addSubMenu ("Delete a preset", del, ! own.empty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor), [safe = juce::Component::SafePointer<juce::Component> (&anchor), &st, own, strip, apply] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto* settings = st.props.getUserSettings();
        const auto& factory = FxPresets::builtIn();
        if (r >= 100 && r < 100 + (int) factory.size()) apply (factory[(size_t) (r - 100)]);
        else if (r >= 1000 && r < 1000 + (int) own.size()) apply (own[(size_t) (r - 1000)]);
        else if (r >= 2000 && r < 2000 + (int) own.size())
        {
            FxPresets::remove (*settings, own[(size_t) (r - 2000)].name);
            st.say ("Deleted the FX preset " + own[(size_t) (r - 2000)].name);
        }
        else if (r == 1 && strip() != nullptr)
        {
            auto* aw = new juce::AlertWindow ("Save FX preset", "A name for these FX (" + strip()->summary() + "):", juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", "", "Name");
            aw->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, &st, strip] (int ok)
            {
                if (safe == nullptr || ok != 1 || strip() == nullptr) return;
                const auto name = aw->getTextEditorContents ("name").trim();
                if (name.isEmpty()) return;
                FxPresets::save (*st.props.getUserSettings(), name, *strip());
                st.say ("Saved the FX preset " + name);
            }), true);
        }
    });
}

void FxStripEditor::open (AppState& st, Kind kind, const juce::String& riffId, int layer, juce::Component& anchor)
{
    auto ed = std::make_unique<FxStripEditor> (st, kind, riffId, layer);
    juce::CallOutBox::launchAsynchronously (std::move (ed), anchor.getScreenBounds(), nullptr);
}

void FxStripEditor::styleButton (juce::TextButton& b, const FxStrip& fx, const juce::String& what)
{
    b.setClickingTogglesState (false);
    b.setToggleState (fx.active(), juce::dontSendNotification);
    b.setTooltip (fx.active() ? what + ": " + fx.summary() + " (click to change)" : what + ": none yet (click to add some)");
}
