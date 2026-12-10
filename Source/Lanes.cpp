// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Lanes.h"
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
        const int x = r.getX() + (int) std::lround ((double) b / beats * r.getWidth());
        g.setColour (b % bpb == 0 ? Theme::gridBar : Theme::gridBeat);
        g.fillRect (x, r.getY(), 1, r.getHeight());
    }
}

struct RowBase : juce::Component, juce::SettableTooltipClient
{
    RowBase (AppState& s) : st (s) {}
    void paint (juce::Graphics& g) override
    {
        auto head = getLocalBounds().removeFromLeft (LanesComponent::headW);
        g.setColour (Theme::panel); g.fillRect (head);
        g.setColour (Theme::line);
        g.fillRect (head.getRight() - 1, 0, 1, getHeight());
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (accent.isOpaque()) { g.setColour (accent); g.fillRect (0, 0, 3, getHeight() - 1); }
        auto body = bodyArea();
        if (tint.getAlpha() > 0) { g.setColour (tint); g.fillRect (body); }
        drawBeatGrid (g, body, st.riff().bars, st.riff().beatsPerBar);
        paintBody (g, body);
    }
    juce::Rectangle<int> bodyArea() const { return getLocalBounds().withTrimmedLeft (LanesComponent::headW).withTrimmedBottom (1); }
    virtual void paintBody (juce::Graphics&, juce::Rectangle<int>) {}
    AppState& st; juce::Colour accent { 0x00000000 }, tint { 0x00000000 };
};

struct DrumRow : RowBase
{
    DrumRow (AppState& s) : RowBase (s)
    {
        name.setText ("Drums", juce::dontSendNotification);
        name.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::muted);
        miniButton (m, "M", "Mute drums"); miniButton (so, "S", "Solo drums");
        m.setToggleState (st.riff().drumMute, juce::dontSendNotification);
        so.setToggleState (st.riff().drumSolo, juce::dontSendNotification);
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.onClick = [this] { auto& r = st.riff(); r.drumMute = ! r.drumMute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& r = st.riff(); r.drumSolo = ! r.drumSolo; st.changed (R_EDITOR); };
        vol.setSliderStyle (juce::Slider::LinearHorizontal);
        vol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        vol.setRange (0, 1.2, 0.01);
        vol.setValue (st.riff().drumVolume, juce::dontSendNotification);
        vol.setDoubleClickReturnValue (true, 0.8);
        vol.setTooltip ("Drum volume in this riff");
        vol.onValueChange = [this] { st.riff().drumVolume = (float) vol.getValue(); st.changed (0); };
        styleLbl.setText (st.riff().drums.enabled ? st.riff().drums.style : "off", juce::dontSendNotification);
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (12.0f));
        for (auto* c : std::initializer_list<juce::Component*> { &name, &m, &so, &vol, &styleLbl }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Drummer");
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, 12);
        r.removeFromLeft (32);
        name.setBounds (r.removeFromLeft (80));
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
    void mouseDown (const juce::MouseEvent& e) override { if (e.x > LanesComponent::headW && st.showTab) st.showTab ("VIRTUAL DRUMMER"); }
    juce::Label name, styleLbl; juce::TextButton m, so; juce::Slider vol;
};

// The Virtual Bassist's lane: its notes, higher notes drawn higher.
struct BassRow : RowBase
{
    BassRow (AppState& s) : RowBase (s)
    {
        name.setText ("Bass", juce::dontSendNotification);
        name.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::muted);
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
        styleLbl.setText (b.enabled ? (b.style.isNotEmpty() ? b.style : juce::String ("on")) : juce::String ("off"), juce::dontSendNotification);
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (12.0f));
        for (auto* c : std::initializer_list<juce::Component*> { &name, &m, &so, &vol, &styleLbl }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Bassist");
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, 12);
        r.removeFromLeft (32);
        name.setBounds (r.removeFromLeft (80));
        m.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        so.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        vol.setBounds (r.removeFromLeft (96)); r.removeFromLeft (8);
        styleLbl.setBounds (r);
    }
    void paintBody (juce::Graphics& g, juce::Rectangle<int> body) override
    {
        const auto& b = st.riff().bass;
        if (! b.enabled || b.notes.empty() || b.length() <= 0) return;
        const int total = b.stepsPerBar * st.riff().bars;
        if (total <= 0 || b.stepsPerBar != st.riff().beatsPerBar * 4) return;
        int lo = 127, hi = 0;
        for (auto& n : b.notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        const float span = (float) juce::jmax (12, hi - lo);
        const float top = (float) body.getY() + 8, h = (float) body.getHeight() - 22;
        g.setColour (juce::Colour (0xff4fc3f7));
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
    void mouseDown (const juce::MouseEvent& e) override { if (e.x > LanesComponent::headW && st.showTab) st.showTab ("VIRTUAL BASSIST"); }
    juce::Label name, styleLbl; juce::TextButton m, so; juce::Slider vol;
};

struct TrackRow : RowBase
{
    TrackRow (AppState& s, LanesComponent& o, int i) : RowBase (s), owner (o), index (i)
    {
        auto& t = st.project.tracks[(size_t) i];
        const auto& mx = st.riff().mix[(size_t) i];          // this riff's volume, pan, mute and solo
        accent = Theme::trackColour (i);
        takeId = st.riff().takes[(size_t) i];
        if (st.armed == i) tint = Theme::rec.withAlpha (0.05f);
        miniButton (arm, "R", "Arm this track for recording (or press 1-8)");
        arm.getProperties().set ("round", true);
        arm.getProperties().set ("onColour", (juce::int64) Theme::rec.getARGB());
        arm.getProperties().set ("textColour", (juce::int64) Theme::rec.getARGB());
        arm.setToggleState (st.armed == i, juce::dontSendNotification);
        arm.onClick = [this] { st.armed = index; st.refresh (R_EDITOR); };
        name.setText (t.name, juce::dontSendNotification);
        name.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        name.setJustification (juce::Justification::centredLeft);
        name.setIndents (4, 0);
        name.setPopupMenuEnabled (false);          // right-click on the name opens the layer menu instead
        name.addMouseListener (this, false);
        setTooltip ("Right-click a layer to copy, paste or copy it to another layer or riff");
        name.onFocusLost = name.onReturnKey = [this] { st.project.tracks[(size_t) index].name = name.getText(); st.changed (0, false); };
        miniButton (m, "M", "Mute"); miniButton (so, "S", "Solo");
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.setToggleState (mx.mute, juce::dontSendNotification);
        so.setToggleState (mx.solo, juce::dontSendNotification);
        m.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.mute = ! x.mute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.solo = ! x.solo; st.changed (R_EDITOR); };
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
        del.onClick = [this] { st.deleteLayer (index); };
        clear.setButtonText ("Clear"); clear.getProperties().set ("ghost", true);
        clear.setTooltip ("Delete this take");
        clear.onClick = [this]
        {
            auto& r = st.riff();
            const auto old = r.takes[(size_t) index];
            const auto riffId = r.id;
            r.takes[(size_t) index] = {};
            st.changed (R_EDITOR | R_RIFFS);
            st.toast ("Cleared " + st.project.tracks[(size_t) index].name, "Undo", [s = &st, riffId, old, i = index]
            {
                if (auto* rr = s->project.findRiff (riffId)) { rr->takes[(size_t) i] = old; s->changed (R_EDITOR | R_RIFFS); }
            });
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
        for (auto* c : std::initializer_list<juce::Component*> { &arm, &name, &m, &so, &vol, &panL, &pan, &panR, &del }) addAndMakeVisible (c);
        addChildComponent (clear);
        const auto& rm = st.riff().mix;
        const bool anySolo = st.riff().drumSolo || std::any_of (rm.begin(), rm.end(), [] (auto& x) { return x.solo; });
        dim = mx.mute || (anySolo && ! mx.solo);
    }
    void resized() override
    {
        auto r = getLocalBounds().removeFromLeft (LanesComponent::headW).reduced (8, 12);
        arm.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        name.setBounds (r.removeFromLeft (84).expanded (0, 2)); r.removeFromLeft (4);
        m.setBounds (r.removeFromLeft (26)); r.removeFromLeft (4);
        so.setBounds (r.removeFromLeft (26)); r.removeFromLeft (6);
        del.setBounds (r.removeFromRight (22).withSizeKeepingCentre (22, 22)); r.removeFromRight (8);
        vol.setBounds (r.removeFromLeft (64)); r.removeFromLeft (10);
        panL.setBounds (r.removeFromLeft (10));
        panR.setBounds (r.removeFromRight (10));
        pan.setBounds (r.expanded (4, 4));
        clear.setBounds (getWidth() - 70, 6, 60, 22);
    }
    void mouseEnter (const juce::MouseEvent&) override { clear.setVisible (takeId.isNotEmpty()); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) showLayerMenu(); }

    // Put `take` into riff/track, with an undo toast.
    void placeTake (const juce::String& riffId, int track, const juce::String& take, const juce::String& what)
    {
        auto* r = st.project.findRiff (riffId);
        if (! r) return;
        const auto old = r->takes[(size_t) track];
        r->takes[(size_t) track] = take;
        st.changed (R_EDITOR | R_RIFFS);
        st.toast (what, "Undo", [s = &st, riffId, track, old]
        {
            if (auto* rr = s->project.findRiff (riffId)) { rr->takes[(size_t) track] = old; s->changed (R_EDITOR | R_RIFFS); }
        });
    }

    void showLayerMenu()
    {
        const bool has = takeId.isNotEmpty() && st.project.takes.count (takeId) > 0;
        const bool canPaste = st.layerClipboard.isNotEmpty() && st.project.takes.count (st.layerClipboard) > 0;
        const auto& tracks = st.project.tracks;
        juce::PopupMenu m, toLayer, toRiff;
        for (int t = 0; t < (int) tracks.size(); ++t)
            if (t != index)
                toLayer.addItem (100 + t, juce::String (t + 1) + "  " + tracks[(size_t) t].name
                                 + (st.riff().takes[(size_t) t].isNotEmpty() ? "  (replace)" : ""), has);
        for (size_t k = 0; k < st.project.riffs.size(); ++k)
        {
            const auto& rf = st.project.riffs[k];
            if (rf.id == st.selRiff) continue;
            toRiff.addItem (200 + (int) k, rf.name + (rf.takes[(size_t) index].isNotEmpty() ? "  (replace)" : ""), has);
        }
        m.addSectionHeader ("Layer " + juce::String (index + 1) + ": " + tracks[(size_t) index].name);
        m.addItem (1, "Copy layer", has);
        m.addItem (2, canPaste ? "Paste layer here  (" + st.layerClipboardLabel + ")" : juce::String ("Paste layer here"), canPaste);
        m.addSeparator();
        m.addSubMenu ("Copy to layer", toLayer, has);
        m.addSubMenu ("Copy to riff (same layer)", toRiff, has && st.project.riffs.size() > 1);
        m.addSeparator();
        m.addItem (3, "Clear recording", has);
        m.addItem (4, "Delete layer" + juce::String (has ? "..." : ""), st.project.numTracks() > 1);
        m.addItem (5, "Add new layer", st.project.numTracks() < kMaxTracks);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, has] (int r)
        {
            const auto riffId = st.selRiff;
            const auto& tracks = st.project.tracks;
            if (r == 1 && has)
            {
                st.layerClipboard = takeId;
                st.layerClipboardLabel = st.riff().name + " / " + tracks[(size_t) index].name;
                st.toast ("Copied " + st.layerClipboardLabel + " - right-click another layer to paste", {}, {});
            }
            else if (r == 2) placeTake (riffId, index, st.layerClipboard, "Pasted " + st.layerClipboardLabel + " into " + tracks[(size_t) index].name);
            else if (r == 3) clear.triggerClick();
            else if (r == 4) st.deleteLayer (index);
            else if (r == 5) st.addLayer();
            else if (r >= 100 && r < 100 + (int) tracks.size())
                placeTake (riffId, r - 100, takeId, "Copied " + tracks[(size_t) index].name + " to " + tracks[(size_t) (r - 100)].name);
            else if (r >= 200 && r - 200 < (int) st.project.riffs.size())
            {
                const auto& dest = st.project.riffs[(size_t) (r - 200)];
                placeTake (dest.id, index, takeId, "Copied " + tracks[(size_t) index].name + " to riff " + dest.name);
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
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (st.armed == index ? "Armed - press Record to record this riff" : "Empty", body.withTrimmedLeft (14), juce::Justification::centredLeft);
            return;
        }
        const auto& peaks = owner.peaksFor (takeId);
        const double riffSamples = st.project.riffSeconds (st.riff()) * it->second.sampleRate;
        const double binsPerPx = riffSamples / kPeakBin / body.getWidth();
        const auto col = Theme::trackColour (index);
        const float covered = (float) juce::jmin (1.0, it->second.audio->getNumSamples() / riffSamples);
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
    LanesComponent& owner; int index; juce::String takeId; bool dim = false;
    juce::TextButton arm, m, so, clear, del; juce::TextEditor name; juce::Slider vol, pan; juce::Label panL, panR;
};
}

void LanesComponent::Overlay::paint (juce::Graphics& g)
{
    if (progress < 0) return;
    const float x = headW + (float) progress * (getWidth() - headW);
    const auto c = rec ? Theme::rec : Theme::accent;
    g.setColour (c.withAlpha (0.25f)); g.fillRect (x - 3, 0.0f, 6.0f, (float) getHeight());
    g.setColour (c); g.fillRect (x - 1, 0.0f, 2.0f, (float) getHeight());
}

LanesComponent::LanesComponent (AppState& s) : st (s)
{
    addAndMakeVisible (addLayerBtn);
    addLayerBtn.setTooltip ("Add another layer (up to 16)");
    addLayerBtn.onClick = [this] { st.addLayer(); };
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
    auto* d = rows.add (new DrumRow (st));
    addAndMakeVisible (d);
    addAndMakeVisible (rows.add (new BassRow (st)));
    for (int i = 0; i < st.project.numTracks(); ++i) addAndMakeVisible (rows.add (new TrackRow (st, *this, i)));
    addLayerBtn.setEnabled (st.project.numTracks() < kMaxTracks);
    overlay.toFront (false);
    resized();
}

void LanesComponent::setPlayhead (double progress, bool recording)
{
    if (std::abs (progress - overlay.progress) < 1e-4 && recording == overlay.rec) return;
    overlay.progress = progress; overlay.rec = recording;
    overlay.repaint();
}

void LanesComponent::resized()
{
    int y = 0;
    for (auto* r : rows) { r->setBounds (0, y, getWidth(), rowH); y += rowH; }
    addLayerBtn.setBounds (12, y + 10, 140, 26);
    overlay.setBounds (getLocalBounds());
}
