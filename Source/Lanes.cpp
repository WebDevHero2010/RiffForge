// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FxEditor.h"
#include "AudioImport.h"
#include "Folders.h"
#include "Lanes.h"
#include "LayerIcons.h"
#include "CompEditor.h"
#include "Drums.h"

static constexpr int kPeakBin = 256;

namespace
{
void miniButton (juce::TextButton& b, const char* txt, const char* tip)
{
    b.setButtonText (txt); b.setTooltip (tip); b.setClickingTogglesState (false);
    b.getProperties().set ("bold", true);
}

void drawBeatGrid (juce::Graphics& g, juce::Rectangle<int> r, int bars, int bpb)
{
    const int beats = bars * bpb;
    for (int b = 0; b <= beats; ++b)
    {
        if (Theme::soft() && (b == 0 || b == beats)) continue;   // (its clips have their own edges)
        const int x = r.getX() + (int) std::lround ((double) b / beats * r.getWidth());
        g.setColour (b % bpb == 0 ? Theme::gridBar : Theme::gridBeat);
        g.fillRect (x, r.getY(), 1, r.getHeight());
    }
}

// ---- Bloom in the Window: recordings, drums and bass lie on the lanes as light cards in their layer's colour
juce::Colour clipFill (juce::Colour c, float amount = 0.16f) { return Theme::mix (c, Theme::fieldBg, amount); }

// The card, `covered` (0..1) of the lane long, with the beats marked faintly; returns its area.
juce::Rectangle<float> drawClip (juce::Graphics& g, juce::Rectangle<int> body, juce::Colour c, int bars, int bpb, float amount = 0.16f, float covered = 1.0f)
{
    const auto lane = body.toFloat().reduced (0.0f, 4.0f).withTrimmedRight (2.0f);
    const auto r = lane.withWidth (lane.getWidth() * covered);
    g.setColour (clipFill (c, amount)); g.fillRoundedRectangle (r, 6);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.toNearestInt());
        drawBeatGrid (g, body, bars, bpb);
    }
    g.setColour (Theme::mix (c, Theme::panel, 0.55f)); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1.0f);
    return r;
}

// Where layers have their R: a lane the Virtual Drummer or Bassist plays, nothing to record on.
// A four-pointed spark in the lane's colour; a click opens its tab.
struct VirtualBadge : juce::Button
{
    VirtualBadge() : juce::Button ("Virtual") {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (24.0f, 24.0f);
        g.setColour (down ? Theme::mix (Theme::panel2, Theme::bg, 0.5f) : Theme::panel2);
        g.fillEllipse (r);
        g.setColour (over ? Theme::text.withAlpha (0.7f) : Theme::line2);
        g.drawEllipse (r.reduced (0.75f), 1.5f);
        const auto c = r.getCentre();
        const float o = 6.5f, i = 1.9f;   // the points, and the waist between them
        juce::Path p;
        p.startNewSubPath (c.x, c.y - o);
        p.lineTo (c.x + i, c.y - i); p.lineTo (c.x + o, c.y); p.lineTo (c.x + i, c.y + i);
        p.lineTo (c.x, c.y + o); p.lineTo (c.x - i, c.y + i); p.lineTo (c.x - o, c.y); p.lineTo (c.x - i, c.y - i);
        p.closeSubPath();
        g.setColour (spark); g.fillPath (p);
    }
    juce::Colour spark;
};

struct RowBase : juce::Component, juce::SettableTooltipClient
{
    RowBase (AppState& s) : st (s) {}
    void paint (juce::Graphics& g) override
    {
        if (Theme::soft())
        {
            g.setColour (Theme::line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
            g.setColour (accent.isOpaque() ? accent : Theme::line2);
            g.fillRoundedRectangle (36.0f, (float) getHeight() * 0.5f - 14.0f, 4.0f, 28.0f, 2.0f);
            if (sign.isNotEmpty())   // the drums' and bass's instrument, where layers have theirs
                LayerIcons::draw (g, juce::Rectangle<float> (40.0f, (float) (getHeight() - 28) * 0.5f, 28.0f, 28.0f).reduced (3), sign, Theme::muted, Theme::panel.withAlpha (1.0f));
            const auto area = bodyArea();
            if (! hasClip())
            {   // an empty lane: every other bar a little lighter
                const int bars = juce::jmax (1, st.riff().bars);
                g.setColour (Theme::screen); g.fillRect (area);
                g.setColour (Theme::mix (Theme::screen, Theme::panel, 0.45f));
                for (int b = 0; b < bars; b += 2)
                    g.fillRect (juce::Rectangle<float> ((float) area.getX() + (float) area.getWidth() * (float) b / (float) bars, (float) area.getY(),
                                                        (float) area.getWidth() / (float) bars, (float) area.getHeight()));
                drawBeatGrid (g, area, st.riff().bars, st.riff().beatsPerBar);
            }
            paintBody (g, area);
            return;
        }
        auto head = getLocalBounds().removeFromLeft (LanesComponent::headW);
        g.setColour (Theme::panel); g.fillRect (head);
        g.setColour (Theme::line);
        g.fillRect (head.getRight() - 1, 0, 1, getHeight());
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (accent.isOpaque()) { g.setColour (accent); g.fillRect (0, 0, 3, getHeight() - 1); }
        if (sign.isNotEmpty()) LayerIcons::draw (g, juce::Rectangle<float> (40.0f, (float) (getHeight() - 28) * 0.5f, 28.0f, 28.0f).reduced (3), sign, Theme::muted, Theme::panel.withAlpha (1.0f));
        auto body = bodyArea();
        if (tint.getAlpha() > 0) { g.setColour (tint); g.fillRect (body); }
        drawBeatGrid (g, body, st.riff().bars, st.riff().beatsPerBar);
        paintBody (g, body);
    }
    juce::Rectangle<int> bodyArea() const { return getLocalBounds().withTrimmedLeft (LanesComponent::headW).withTrimmedBottom (1); }
    virtual void paintBody (juce::Graphics&, juce::Rectangle<int>) {}
    virtual bool hasClip() const { return false; }   // something to show on the lane
    AppState& st; juce::Colour accent { 0x00000000 }, tint { 0x00000000 };
    juce::String sign;   // the icon of a lane that isn't a layer (drums, bass)
};

struct DrumRow : RowBase
{
    DrumRow (AppState& s) : RowBase (s)
    {
        sign = "drums";
        name.setText ("Drums", juce::dontSendNotification);
        name.setFont (juce::FontOptions (14.0f, Theme::soft() ? juce::Font::plain : juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::soft() ? Theme::text : Theme::muted);
        miniButton (m, "M", "Mute drums"); miniButton (so, "S", "Solo drums");
        m.setToggleState (st.riff().drumMute, juce::dontSendNotification);
        so.setToggleState (st.riff().drumSolo, juce::dontSendNotification);
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.onClick = [this] { auto& r = st.riff(); r.drumMute = ! r.drumMute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& r = st.riff(); r.drumSolo = ! r.drumSolo; st.changed (R_EDITOR); };
        vol.setSliderStyle (juce::Slider::LinearHorizontal);
        vol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        vol.setRange (0, Riff::maxDrumVolume, 0.01);   // up to +6 dB: some kits and imports need it
        vol.setValue (st.riff().drumVolume, juce::dontSendNotification);
        vol.setDoubleClickReturnValue (true, 0.8);
        vol.setTooltip ("Drum volume in this riff");
        vol.onValueChange = [this] { st.riff().drumVolume = (float) vol.getValue(); st.changed (0); };
        styleLbl.setText (st.riff().drums.style, juce::dontSendNotification);   // (the lane is only there while the drummer is on)
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (12.0f));
        badge.spark = Theme::accent;
        badge.setTitle ("Virtual Drummer");
        badge.setTooltip ("Played by the Virtual Drummer, not recorded. Click to open it (switch it off there).");
        badge.onClick = [this] { if (st.showTab) st.showTab ("VIRTUAL DRUMMER"); };
        for (auto* c : std::initializer_list<juce::Component*> { &badge, &name, &m, &so, &vol, &styleLbl }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Drummer");
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, (getHeight() - 26) / 2);
        badge.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);   // (where layers have R)
        name.setBounds (r.removeFromLeft (80).withTrimmedLeft (30));   // (the icon's column: see sign)
        m.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        so.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        vol.setBounds (r.removeFromLeft (96)); r.removeFromLeft (8);
        styleLbl.setBounds (r);
    }
    void paintBody (juce::Graphics& g, juce::Rectangle<int> body) override
    {
        const auto& d = st.riff().drums;
        if (! d.enabled) return;
        const int steps = d.stepsPerBar(), total = steps * st.riff().bars, patLen = juce::jmax (1, d.length());
        const int lanes[] = { Lane::kick, Lane::snare, Lane::chh };
        if (Theme::soft())
        {
            const auto clip = drawClip (g, body, Theme::trackColour (7), st.riff().bars, st.riff().beatsPerBar, 0.08f);
            if (steps <= 0) return;
            const juce::Colour pads[] = { Theme::accent, Theme::trackColour (1), Theme::trackColour (7) };
            const float row = (clip.getHeight() - 5.0f) / 3.0f, col = clip.getWidth() / (float) total;
            for (int k = 0; k < 3; ++k)
                for (int i = 0; i < total; ++i)
                {
                    const int v = playedStep (d, lanes[k], i % patLen).value;
                    if (! v) continue;
                    const float w = juce::jmax (2.0f, col - juce::jmin (4.0f, col * 0.25f));
                    g.setColour (pads[k].withAlpha (v == Step::accent ? 1.0f : v == Step::ghost ? 0.35f : 0.8f));
                    g.fillRoundedRectangle (clip.getX() + (float) i * col + (col - w) * 0.5f, clip.getY() + 3.5f + (float) k * row, w, row - 2.5f, juce::jmin (2.5f, w * 0.4f));
                }
            return;
        }
        const juce::Colour cols[] = { Theme::accent, juce::Colour (0xffff6b9a), Theme::muted };
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < total; ++i)
            {
                const int v = playedStep (d, lanes[k], i % patLen).value;   // as played at the riff's intensity
                if (! v || steps <= 0) continue;
                const float x = body.getX() + (float) i / total * body.getWidth();
                g.setColour (cols[k].withAlpha (v == Step::accent ? 1.0f : v == Step::ghost ? 0.3f : 0.6f));
                g.fillRect (x + 1, (float) body.getY() + 9 + k * 12, juce::jmax (2.0f, (float) body.getWidth() / total - 2), 7.0f);
            }
    }
    bool hasClip() const override { return st.riff().drums.enabled; }
    void mouseDown (const juce::MouseEvent& e) override { if (e.x > LanesComponent::headW && st.showTab) st.showTab ("VIRTUAL DRUMMER"); }
    VirtualBadge badge; juce::Label name, styleLbl; juce::TextButton m, so; juce::Slider vol;
};

// The Virtual Bassist's lane: its notes, higher notes drawn higher.
struct BassRow : RowBase
{
    BassRow (AppState& s) : RowBase (s)
    {
        sign = "bass";
        name.setText ("Bass", juce::dontSendNotification);
        name.setFont (juce::FontOptions (14.0f, Theme::soft() ? juce::Font::plain : juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::soft() ? Theme::text : Theme::muted);
        miniButton (m, "M", "Mute bass"); miniButton (so, "S", "Solo bass");
        m.setToggleState (st.riff().bassMute, juce::dontSendNotification);
        so.setToggleState (st.riff().bassSolo, juce::dontSendNotification);
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.onClick = [this] { auto& r = st.riff(); r.bassMute = ! r.bassMute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& r = st.riff(); r.bassSolo = ! r.bassSolo; st.changed (R_EDITOR); };
        vol.setSliderStyle (juce::Slider::LinearHorizontal);
        vol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        vol.setRange (0, 1.2, 0.01);
        vol.setValue (st.riff().bassVolume, juce::dontSendNotification);
        vol.setDoubleClickReturnValue (true, 0.8);
        vol.setTooltip ("Bass volume in this riff");
        vol.onValueChange = [this] { st.riff().bassVolume = (float) vol.getValue(); st.changed (0); };
        const auto& b = st.riff().bass;
        styleLbl.setText (b.style.isNotEmpty() ? b.style : juce::String ("on"), juce::dontSendNotification);   // (only there while the bassist is on)
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (12.0f));
        badge.spark = Theme::soft() ? Theme::trackColour (6) : juce::Colour (0xff4fc3f7);   // (its notes' colour)
        badge.setTitle ("Virtual Bassist");
        badge.setTooltip ("Played by the Virtual Bassist, not recorded. Click to open it (switch it off there).");
        badge.onClick = [this] { if (st.showTab) st.showTab ("VIRTUAL BASSIST"); };
        for (auto* c : std::initializer_list<juce::Component*> { &badge, &name, &m, &so, &vol, &styleLbl }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Bassist");
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, (getHeight() - 26) / 2);
        badge.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);   // (where layers have R)
        name.setBounds (r.removeFromLeft (80).withTrimmedLeft (30));   // (the icon's column: see sign)
        m.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        so.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        vol.setBounds (r.removeFromLeft (96)); r.removeFromLeft (8);
        styleLbl.setBounds (r);
    }
    void paintBody (juce::Graphics& g, juce::Rectangle<int> body) override
    {
        const auto& b = st.riff().bass;
        if (! hasClip()) return;
        const int total = b.stepsPerBar * st.riff().bars;
        int lo = 127, hi = 0;
        for (auto& n : b.notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        const float span = (float) juce::jmax (12, hi - lo);
        const float top = (float) body.getY() + 8, h = (float) body.getHeight() - 22;
        if (Theme::soft()) drawClip (g, body, Theme::trackColour (6), st.riff().bars, st.riff().beatsPerBar);
        g.setColour (Theme::soft() ? Theme::trackColour (6) : juce::Colour (0xff4fc3f7));
        for (int rep = 0; rep * b.length() < total; ++rep)
            for (auto& n : b.notes)
            {
                const int at = rep * b.length() + n.step;
                if (at >= total) continue;
                const float x = body.getX() + (float) at / total * body.getWidth();
                const float w = juce::jmax (2.0f, (float) juce::jmin (n.length, total - at) / total * body.getWidth() - 1.5f);
                const float y = top + (1.0f - (float) (n.pitch - lo) / span) * h;
                g.setOpacity (0.45f + 0.55f * n.velocity / 127.0f);
                g.fillRoundedRectangle (x, y, w, 6.0f, 2.0f);
            }
    }
    bool hasClip() const override
    {
        const auto& b = st.riff().bass;
        return b.enabled && ! b.notes.empty() && b.length() > 0 && b.stepsPerBar * st.riff().bars > 0 && b.stepsPerBar == st.riff().beatsPerBar * 4;
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.x > LanesComponent::headW && st.showTab) st.showTab ("VIRTUAL BASSIST"); }
    VirtualBadge badge; juce::Label name, styleLbl; juce::TextButton m, so; juce::Slider vol;
};

struct TrackRow : RowBase
{
    TrackRow (AppState& s, LanesComponent& o, int i) : RowBase (s), owner (o), index (i)
    {
        const auto layerName = st.riff().layerName (i);
        const auto& mx = st.riff().mix[(size_t) i];          // this riff's volume, pan, mute and solo
        accent = Theme::trackColour (i);
        takeId = st.riff().takes[(size_t) i];
        if (st.armed == i) tint = Theme::rec.withAlpha (0.05f);
        miniButton (arm, "R", "Arm this layer for recording (or press 1-9). Click again to disarm it.");
        arm.getProperties().set ("round", true);
        arm.getProperties().set ("onColour", (juce::int64) Theme::rec.getARGB());
        arm.getProperties().set ("textColour", (juce::int64) Theme::rec.getARGB());
        arm.setToggleState (st.armed == i, juce::dontSendNotification);
        arm.onClick = [this] { st.armed = st.armed == index ? -1 : index; st.refresh (R_EDITOR); };   // click again to disarm
        {
            // long names ("Rhythm Take 2") get smaller to fit the box rather than being cut off
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (14.0f, juce::Font::bold), layerName);
            const float size = juce::jlimit (10.5f, 14.0f, 14.0f * 76.0f / juce::jmax (1.0f, w));
            name.setFont (Theme::soft() ? Skin::ui (size, true) : juce::Font (juce::FontOptions (size, juce::Font::bold)));
        }
        icon.set (LayerIcons::shown (mx.icon, layerName));
        icon.setTooltip (LayerIcons::label (LayerIcons::shown (mx.icon, layerName)) + ": click to choose another icon for this layer");
        icon.setTitle ("Icon");
        icon.onPick = [this] { owner.pickIcon (index); };
        icon.addMouseListener (this, false);       // right-click: the layer menu, as on the name
        name.setText (layerName, juce::dontSendNotification);
        name.setCaretPosition (0);
        name.setTooltip (layerName);
        name.setJustification (juce::Justification::centredLeft);
        name.setIndents (4, 0);
        name.setPopupMenuEnabled (false);          // right-click on the name opens the layer menu instead
        name.addMouseListener (this, false);
        setTooltip ("Right-click a layer to copy, paste or copy it to another layer or riff");
        name.onFocusLost = name.onReturnKey = [this] { auto& r = st.riff(); if (index < r.numLayers()) r.names[(size_t) index] = name.getText(); st.changed (0, false); };
        miniButton (m, "M", "Mute"); miniButton (so, "S", "Solo");
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.setToggleState (mx.mute, juce::dontSendNotification);
        so.setToggleState (mx.solo, juce::dontSendNotification);
        m.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.mute = ! x.mute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.solo = ! x.solo; st.changed (R_EDITOR); };
        miniButton (fx, "FX", "");
        FxStripEditor::styleButton (fx, mx.fx, "Layer FX");
        fx.layerFxOn = st.riff().fx.active();   // beta 3: shows when this riff's LAYER FX covers this layer too
        fx.onClick = [this] { FxStripEditor::open (st, FxStripEditor::Kind::layer, st.selRiff, index, fx); };
        for (auto* sl : { &vol, &pan })
        {
            sl->setSliderStyle (juce::Slider::LinearHorizontal);
            sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        }
        vol.setRange (0, 1.2, 0.01); vol.setValue (mx.volume, juce::dontSendNotification); vol.setDoubleClickReturnValue (true, 0.8); vol.setTooltip ("Volume in this riff");
        pan.setRange (-1, 1, 0.05); pan.setValue (mx.pan, juce::dontSendNotification); pan.setDoubleClickReturnValue (true, 0); pan.setTooltip ("Pan in this riff (double-click to centre)");
        vol.onValueChange = [this] { st.riff().mix[(size_t) index].volume = (float) vol.getValue(); st.changed (0); };
        pan.onValueChange = [this] { st.riff().mix[(size_t) index].pan = (float) pan.getValue(); st.changed (0); };
        miniButton (del, "X", "Delete this layer (or select it and press Delete)");
        del.getProperties().set ("flat", true);   // (Bloom in the Window: a plain cross)
        // COMP: on a layer with takes to comp (after recording with TAKES: LOOP)
        if (CompEditor::hasTakes (st, st.selRiff, i))
        {
            const int n = CompEditor::candidateCount (st, st.selRiff, i);
            comp.setButtonText ("COMP");
            comp.getProperties().set ("bold", true);
            comp.setTooltip ("Build " + layerName + " from the best bars of its " + juce::String (n) + " takes (or arm it and press C)");
            comp.onClick = [this] { if (st.openComp) st.openComp (index); };
            addAndMakeVisible (comp);
        }
        del.onClick = [this] { st.deleteLayer (index); };
        clear.setButtonText ("Clear"); clear.getProperties().set ("ghost", true);
        clear.setTooltip ("Delete this take");
        clear.onClick = [this]
        {
            auto& r = st.riff();
            r.takes[(size_t) index] = {};
            st.changed (R_EDITOR | R_RIFFS);
            st.sayWithUndo ("Cleared " + r.layerName (index));
        };
        for (auto* lbl : { &panL, &panR })
        {
            lbl->setFont (juce::FontOptions (10.0f, juce::Font::bold));
            lbl->setColour (juce::Label::textColourId, Theme::muted);
            lbl->setJustificationType (juce::Justification::centred);
            lbl->setInterceptsMouseClicks (false, false);
            lbl->setBorderSize ({});
        }
        panL.setText ("L", juce::dontSendNotification); panR.setText ("R", juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &arm, &icon, &name, &m, &so, &fx, &vol, &panL, &pan, &panR, &del }) addAndMakeVisible (c);
        addChildComponent (clear);
        dim = mx.mute || (st.riff().anySolo() && ! mx.solo);   // (as the engine hears it)
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, (getHeight() - 26) / 2);
        arm.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        icon.setBounds (r.removeFromLeft (28).withSizeKeepingCentre (28, 28)); r.removeFromLeft (2);
        name.setBounds (r.removeFromLeft (84).expanded (0, 2)); r.removeFromLeft (4);
        m.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        so.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        fx.setBounds (r.removeFromLeft (30)); r.removeFromLeft (6);
        del.setBounds (r.removeFromRight (22).withSizeKeepingCentre (22, 22)); r.removeFromRight (8);
        vol.setBounds (r.removeFromLeft (64)); r.removeFromLeft (10);
        panL.setBounds (r.removeFromLeft (10));
        panR.setBounds (r.removeFromRight (10));
        pan.setBounds (r.expanded (4, 4));
        clear.setBounds (getWidth() - 70, 6, 60, 22);
        comp.setBounds (getWidth() - 140, 6, 62, 22);
    }
    void mouseEnter (const juce::MouseEvent&) override { clear.setVisible (takeId.isNotEmpty()); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) showLayerMenu(); }

    // Put `take` into riff/track. what: what that was, for the message and for undo.
    void placeTake (const juce::String& riffId, int track, const juce::String& take, const juce::String& what)
    {
        auto* r = st.project.findRiff (riffId);
        if (! r) return;
        r->takes[(size_t) track] = take;
        st.history.name (what);
        st.changed (R_EDITOR | R_RIFFS);
        st.sayWithUndo (what);
    }

    void showLayerMenu()
    {
        const bool has = takeId.isNotEmpty() && st.project.takes.count (takeId) > 0;
        const bool canPaste = st.layerClipboard.isNotEmpty() && st.project.takes.count (st.layerClipboard) > 0;
        const auto& tracks = st.riff().names;   // this riff's layers
        juce::PopupMenu m, toLayer, toRiff;
        for (int t = 0; t < (int) tracks.size(); ++t)
            if (t != index)
                toLayer.addItem (100 + t, juce::String (t + 1) + "  " + tracks[(size_t) t]
                                 + (st.riff().takes[(size_t) t].isNotEmpty() ? "  (replace)" : ""), has);
        // another riff: onto its layer with the same name, or a new layer with this one's name
        for (size_t k = 0; k < st.project.riffs.size(); ++k)
        {
            const auto& rf = st.project.riffs[k];
            if (rf.id == st.selRiff) continue;
            const auto at = std::find (rf.names.begin(), rf.names.end(), tracks[(size_t) index]);
            const auto note = at == rf.names.end() ? juce::String ("  (new layer)")
                            : rf.takes[(size_t) (at - rf.names.begin())].isNotEmpty() ? juce::String ("  (replace)") : juce::String();
            toRiff.addItem (200 + (int) k, rf.name + note, has);
        }
        m.addSectionHeader ("Layer " + juce::String (index + 1) + ": " + tracks[(size_t) index]);
        m.addItem (1, "Copy layer", has);
        m.addItem (2, canPaste ? "Paste layer here  (" + st.layerClipboardLabel + ")" : juce::String ("Paste layer here"), canPaste);
        m.addSeparator();
        m.addSubMenu ("Copy to layer", toLayer, has);
        m.addSubMenu ("Copy to riff", toRiff, has && st.project.riffs.size() > 1);
        m.addSeparator();
        const bool canComp = has && CompEditor::candidateCount (st, st.selRiff, index) >= 2;
        m.addItem (6, canComp ? juce::String ("Comp takes...") : juce::String ("Comp takes...  (record more takes with TAKES: LOOP)"), canComp);
        m.addSeparator();
        m.addItem (7, has ? juce::String ("Import audio (replace)...") : juce::String ("Import audio..."), true);
        m.addSeparator();
        m.addItem (3, "Clear recording", has);
        m.addItem (4, "Delete layer" + juce::String (has ? "..." : ""), true);
        m.addItem (8, "Icon...", true);
        m.addItem (5, "Add new layer", st.riff().numLayers() < kMaxLayers);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, has] (int r)
        {
            const auto riffId = st.selRiff;
            const auto tracks = st.riff().names;
            if (index >= (int) tracks.size()) return;
            if (r == 1 && has)
            {
                st.layerClipboard = takeId;
                st.layerClipboardLabel = st.riff().name + " / " + tracks[(size_t) index];
                st.toast ("Copied " + st.layerClipboardLabel + " - right-click another layer to paste", {}, {});
            }
            else if (r == 2) placeTake (riffId, index, st.layerClipboard, "Pasted " + st.layerClipboardLabel + " into " + tracks[(size_t) index]);
            else if (r == 3) clear.triggerClick();
            else if (r == 6) { if (st.openComp) st.openComp (index); }
            else if (r == 7) owner.chooseAudioFor (index);
            else if (r == 8) owner.pickIcon (index);
            else if (r == 4) st.deleteLayer (index);
            else if (r == 5) st.addLayer();
            else if (r >= 100 && r < 100 + (int) tracks.size())
                placeTake (riffId, r - 100, takeId, "Copied " + tracks[(size_t) index] + " to " + tracks[(size_t) (r - 100)]);
            else if (r >= 200 && r - 200 < (int) st.project.riffs.size())
            {
                auto& dest = st.project.riffs[(size_t) (r - 200)];
                const auto nm = tracks[(size_t) index];
                int at = (int) (std::find (dest.names.begin(), dest.names.end(), nm) - dest.names.begin());
                if (at >= dest.numLayers())
                {
                    at = Project::addLayer (dest, nm);
                    if (at < 0) { st.toast (dest.name + " already has " + juce::String (kMaxLayers) + " layers", {}, {}); return; }
                    dest.mix[(size_t) at] = st.riff().mix[(size_t) index];
                }
                placeTake (dest.id, at, takeId, "Copied " + nm + " to riff " + dest.name);
            }
        });
    }
    void mouseExit (const juce::MouseEvent& e) override { if (! getLocalBounds().contains (e.getEventRelativeTo (this).getPosition())) clear.setVisible (false); }
    void paintBody (juce::Graphics& g, juce::Rectangle<int> body) override
    {
        if (dim) { g.setColour (Theme::bg.withAlpha (0.4f)); g.fillRect (body); }
        auto it = st.project.takes.find (takeId);
        if (takeId.isEmpty() || it == st.project.takes.end())
        {
            g.setColour (Theme::muted.withAlpha (0.65f));
            g.setFont (Skin::font (12.0f));
            g.drawText (st.armed == index ? "Armed - press Record to record this riff" : "Empty  (record, or drop an audio file or REX loop on RiffForge)", body.withTrimmedLeft (14), juce::Justification::centredLeft);
            return;
        }
        const auto& peaks = owner.peaksFor (takeId);
        const double riffSamples = st.project.riffSeconds (st.riff()) * it->second.sampleRate;
        const double binsPerPx = riffSamples / kPeakBin / body.getWidth();
        const auto col = Theme::trackColour (index);
        const float covered = (float) juce::jmin (1.0, it->second.audio->getNumSamples() / riffSamples);
        if (Theme::soft()) { paintBars (g, body, peaks, binsPerPx, col, covered); return; }
        g.setColour (col.withAlpha (0.13f));
        g.fillRect (body.toFloat().withWidth (body.getWidth() * covered).reduced (0, 2));
        g.setColour (dim ? col.withAlpha (0.4f) : col);
        const float mid = (float) body.getCentreY(), half = body.getHeight() / 2.0f - 3;
        for (int x = 0; x < body.getWidth(); ++x)
        {
            const size_t a = (size_t) (x * binsPerPx), b = juce::jmax (a + 1, (size_t) ((x + 1) * binsPerPx));
            if (a >= peaks.size()) break;
            float mn = 0, mx = 0;
            for (size_t k = a; k < b && k < peaks.size(); ++k) { mn = juce::jmin (mn, peaks[k].first); mx = juce::jmax (mx, peaks[k].second); }
            const float y1 = mid - juce::jmin (1.0f, mx * 1.3f) * half, y2 = mid - juce::jmax (-1.0f, mn * 1.3f) * half;
            g.fillRect ((float) body.getX() + x, y1, 1.0f, juce::jmax (1.0f, y2 - y1));
        }
    }
    bool hasClip() const override { return takeId.isNotEmpty() && st.project.takes.count (takeId) > 0; }

    // Bloom in the Window: the take as round bars, each as tall as the loudest moment it covers. While the riff
    // plays, the part still to come is paler.
    void paintBars (juce::Graphics& g, juce::Rectangle<int> body, const std::vector<std::pair<float, float>>& peaks, double binsPerPx, juce::Colour col, float covered)
    {
        const auto clip = drawClip (g, body, col, st.riff().bars, st.riff().beatsPerBar, 0.16f, covered);
        const float pitch = 5.0f, mid = clip.getCentreY(), half = clip.getHeight() * 0.5f - 3.0f;
        const double progress = owner.playProgress();
        const float now = progress >= 0 ? (float) body.getX() + (float) progress * (float) body.getWidth() : clip.getRight();
        juce::Path played, coming;
        for (int i = 0; (float) (i + 1) * pitch <= clip.getWidth(); ++i)
        {
            const size_t a = (size_t) (i * pitch * binsPerPx), b = juce::jmax (a + 1, (size_t) ((i + 1) * pitch * binsPerPx));
            if (a >= peaks.size()) break;
            float peak = 0;
            for (size_t k = a; k < b && k < peaks.size(); ++k) peak = juce::jmax (peak, -peaks[k].first, peaks[k].second);
            const float x = clip.getX() + (float) i * pitch + 1.0f, h = juce::jmax (1.5f, juce::jmin (1.0f, peak * 1.3f) * half);
            auto& p = x + 1.5f <= now ? played : coming;
            p.addRoundedRectangle (x, mid - h, 3.0f, h * 2.0f, 1.5f);
        }
        const float alpha = dim ? 0.4f : 1.0f;
        g.setColour (Theme::mix (col, clipFill (col), 0.5f).withAlpha (alpha)); g.fillPath (coming);
        g.setColour (Theme::mix (col, Theme::text, 0.88f).withAlpha (alpha)); g.fillPath (played);
    }
    LanesComponent& owner; int index; juce::String takeId; bool dim = false;
    LayerIconButton icon;
    juce::TextButton arm, m, so, clear, del, comp; FxButton fx; juce::TextEditor name; juce::Slider vol, pan; juce::Label panL, panR;
};
}

void LanesComponent::pickIcon (int layer)
{
    const auto& r = st.riff();
    const int row = layer + virtualRows;   // (drums and bass when they're on, then the layers)
    if (layer < 0 || layer >= r.numLayers() || row >= rows.size()) return;
    const auto name = r.layerName (layer);
    int others = -1;             // (not this one)
    for (auto& x : st.project.riffs) others += (int) std::count (x.names.begin(), x.names.end(), name);
    auto picker = std::make_unique<LayerIconPicker> (name, r.mix[(size_t) layer].icon, others);
    picker->onChoose = [sp = juce::Component::SafePointer<LanesComponent> (this), riffId = r.id, layer] (const juce::String& icon, bool everyRiff)
    {
        if (sp != nullptr) sp->setIcon (riffId, layer, icon, everyRiff);
    };
    juce::CallOutBox::launchAsynchronously (std::move (picker), rows[row]->localAreaToGlobal (juce::Rectangle<int> (38, 8, 30, rowH() - 16)), nullptr);
}

void LanesComponent::setIcon (const juce::String& riffId, int layer, const juce::String& icon, bool everyRiff)
{
    auto* r = st.project.findRiff (riffId);
    if (r == nullptr || layer >= r->numLayers()) return;
    const auto name = r->layerName (layer);
    r->mix[(size_t) layer].icon = icon;
    if (everyRiff)
        for (auto& x : st.project.riffs)
            for (int i = 0; i < x.numLayers(); ++i)
                if (x.names[(size_t) i] == name) x.mix[(size_t) i].icon = icon;
    st.changed (R_EDITOR, false);
}

void LanesComponent::chooseAudioFor (int layer)
{
    chooser = std::make_unique<juce::FileChooser> ("Import audio into " + st.riff().layerName (layer) + ": a recording or a REX loop",
                                                   Folders::projects (st.props.getUserSettings()), AudioImport::wildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [sp = juce::Component::SafePointer<LanesComponent> (this), layer] (const juce::FileChooser& fc)
        {
            if (sp != nullptr && fc.getResult().existsAsFile()) sp->importAudio (fc.getResult(), layer);
        });
}

void LanesComponent::importAudio (const juce::File& f, int layer)
{
    const auto& riff = st.riff();
    const auto riffId = riff.id;
    const double bpm = riff.bpm, seconds = st.project.riffSeconds (riff);
    st.say ("Importing " + f.getFileName() + "...");
    juce::Thread::launch ([sp = juce::Component::SafePointer<LanesComponent> (this), f, layer, riffId, bpm, seconds]
    {
        juce::String err;
        std::shared_ptr<AudioImport::Audio> a (AudioImport::read (f, bpm, seconds, err).release());
        juce::MessageManager::callAsync ([sp, f, layer, riffId, a, err, seconds]
        {
            if (sp == nullptr) return;
            auto& st = sp->st;
            if (a == nullptr) { st.toast (err, {}, {}); return; }
            auto* r = st.project.findRiff (riffId);
            if (r == nullptr) return;
            // which layer: the one asked for, else the first empty one, else a new one
            int at = layer;
            if (at < 0 || at >= r->numLayers())
            {
                at = (int) (std::find (r->takes.begin(), r->takes.end(), juce::String()) - r->takes.begin());
                if (at >= r->numLayers()) at = Project::addLayer (*r, f.getFileNameWithoutExtension());
                if (at < 0) { st.toast (r->name + " already has " + juce::String (kMaxLayers) + " layers", {}, {}); return; }
            }
            Take t;
            t.sampleRate = a->sampleRate;
            t.audio = std::make_shared<const juce::AudioBuffer<float>> (a->audio);
            const auto id = newId();
            st.project.takes[id] = std::move (t);
            r->takes[(size_t) at] = id;
            st.history.name ("Import " + f.getFileName());
            st.changed (R_EDITOR | R_RIFFS);
            juce::String what = "Imported " + f.getFileName() + " into " + r->layerName (at);
            if (a->loopBpm > 0)
                what << juce::String (juce::CharPointer_UTF8 (" â ")) << "a REX loop at " << juce::String (a->loopBpm, 2)
                     << " BPM, playing at " << Project::bpmText (r->bpm) << " BPM";
            else if (a->audio.getNumSamples() < (int) (seconds * a->sampleRate) - 1)
                what << " (shorter than the riff)";
            st.sayWithUndo (what);
        });
    });
}

void LanesComponent::openComp (int layer)
{
    const int row = layer + virtualRows;   // (drums and bass when they're on, then the layers)
    if (layer < 0 || row >= rows.size() || st.riff().takes[(size_t) layer].isEmpty()) return;
    if (CompEditor::candidateCount (st, st.selRiff, layer) < 2)
    {
        st.toast (st.riff().layerName (layer) + " has one take: record more with TAKES: LOOP, then COMP picks the best bars", {}, {});
        return;
    }
    juce::CallOutBox::launchAsynchronously (std::make_unique<CompEditor> (st, st.selRiff, layer), rows[row]->getScreenBounds(), nullptr);
}

void LanesComponent::Overlay::paint (juce::Graphics& g)
{
    if (progress < 0) return;
    const float x = headW + (float) progress * (getWidth() - headW);
    const auto c = rec ? Theme::rec : Theme::accent;
    if (Theme::soft())
    {
        g.setColour (c); g.fillRect (x - 1, 0.0f, 2.0f, (float) getHeight() - 46.0f);   // down to the last lane, not past the add button
        g.fillEllipse (x - 4.5f, 0.0f, 9.0f, 9.0f);
        return;
    }
    g.setColour (c.withAlpha (0.25f)); g.fillRect (x - 3, 0.0f, 6.0f, (float) getHeight());
    g.setColour (c); g.fillRect (x - 1, 0.0f, 2.0f, (float) getHeight());
}

LanesComponent::LanesComponent (AppState& s) : st (s)
{
    addAndMakeVisible (addLayerBtn);
    addLayerBtn.setTooltip ("Add another layer (up to 16)");
    addLayerBtn.onClick = [this] { st.addLayer(); };
    riffFxBtn.setButtonText ("LAYER FX");
    riffFxBtn.onClick = [this] { FxStripEditor::open (st, FxStripEditor::Kind::riff, st.selRiff, -1, riffFxBtn); };
    riffFxBtn.getProperties().set ("onColour", (juce::int64) Theme::layerFx.getARGB());   // beta 3: its own colour (cyan)
    addAndMakeVisible (riffFxBtn);
    // The drum and bass lanes are there only while the Virtual Drummer or Bassist is on in the riff; these switch them on
    addDrumsBtn.setTooltip ("Switch the Virtual Drummer on in this riff: its lane comes back");
    addDrumsBtn.onClick = [this] { if (st.switchOn) st.switchOn ("drums"); };
    addBassBtn.setTooltip ("Switch the Virtual Bassist on in this riff: it writes a bass line to your layers and its lane comes back");
    addBassBtn.onClick = [this] { if (st.switchOn) st.switchOn ("bass"); };
    addChildComponent (addDrumsBtn);
    addChildComponent (addBassBtn);
    overlay.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (overlay);
    overlay.setAlwaysOnTop (true);
}

const std::vector<std::pair<float, float>>& LanesComponent::peaksFor (const juce::String& takeId)
{
    auto it = peakCache.find (takeId);
    if (it != peakCache.end()) return it->second;
    auto& v = peakCache[takeId];
    auto t = st.project.takes.find (takeId);
    if (t == st.project.takes.end()) return v;
    const auto& b = *t->second.audio;
    const int n = b.getNumSamples();
    const float* L = b.getReadPointer (0);
    const float* R = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    v.reserve ((size_t) (n / kPeakBin + 1));
    for (int i = 0; i < n; i += kPeakBin)
    {
        float mn = 0, mx = 0;
        for (int k = i; k < juce::jmin (n, i + kPeakBin); ++k) { const float x = (L[k] + R[k]) * 0.5f; mn = juce::jmin (mn, x); mx = juce::jmax (mx, x); }
        v.push_back ({ mn, mx });
    }
    return v;
}

void LanesComponent::rebuild()
{
    // drop peaks for takes that no longer exist
    for (auto it = peakCache.begin(); it != peakCache.end();)
        it = st.project.takes.count (it->first) ? std::next (it) : peakCache.erase (it);
    rows.clear();
    const auto& r = st.riff();
    if (r.drums.enabled) addAndMakeVisible (rows.add (new DrumRow (st)));
    if (r.bass.enabled) addAndMakeVisible (rows.add (new BassRow (st)));
    virtualRows = rows.size();
    addDrumsBtn.setVisible (! r.drums.enabled);
    addBassBtn.setVisible (! r.bass.enabled);
    for (int i = 0; i < r.numLayers(); ++i) addAndMakeVisible (rows.add (new TrackRow (st, *this, i)));
    addLayerBtn.setEnabled (r.numLayers() < kMaxLayers);
    FxStripEditor::styleButton (riffFxBtn, st.riff().fx, "LAYER FX");
    riffFxBtn.repaint();
    overlay.toFront (false);
    resized();
}

void LanesComponent::setPlayhead (double progress, bool recording)
{
    if (std::abs (progress - overlay.progress) < 1e-4 && recording == overlay.rec) return;
    overlay.progress = progress; overlay.rec = recording;
    overlay.repaint();
}

void LanesComponent::paint (juce::Graphics& g)
{
    if (st.riff().numLayers() > 0) return;
    g.setColour (Theme::muted);
    g.setFont (Skin::font (13.0f));
    int x = riffFxBtn.getRight();   // (after the last button)
    for (auto* b : { &addDrumsBtn, &addBassBtn }) if (b->isVisible()) x = b->getRight();
    g.drawText ("No layers yet: press Record (R) and your first take makes one, or add a layer and name it first.",
                addLayerBtn.getBounds().withX (x + 14).withRight (getWidth() - 12), juce::Justification::centredLeft, true);
}

void LanesComponent::resized()
{
    int y = 0;
    for (auto* r : rows) { r->setBounds (0, y, getWidth(), rowH()); y += rowH(); }
    addLayerBtn.setBounds (12, y + 10, 140, 26);
    riffFxBtn.setBounds (addLayerBtn.getRight() + 10, y + 10, 104, 26);
    int x = riffFxBtn.getRight() + 10;
    for (auto* b : { &addDrumsBtn, &addBassBtn })
        if (b->isVisible()) { b->setBounds (x, y + 10, 118, 26); x = b->getRight() + 10; }
    overlay.setBounds (getLocalBounds());
}
