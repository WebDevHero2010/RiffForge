// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "LayerEditor.h"
#include "LayerEdit.h"

namespace
{
void styleLabel (juce::Label& l, const juce::String& text, float size, bool bold, juce::Colour c)
{
    l.setText (text, juce::dontSendNotification);
    l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour (juce::Label::textColourId, c);
    l.setInterceptsMouseClicks (false, false);
    l.setBorderSize ({});
}
}

LayerEditor::LayerEditor (AppState& s) : lanes (s, true), bank (s), st (s)
{
    setWantsKeyboardFocus (false);
    styleLabel (title, "LAYER EDITOR", 15.0f, true, Theme::accent);
    styleLabel (zoomLabel, "ZOOM", 11.0f, true, Theme::muted);
    styleLabel (fxLabel, "EFFECTS", 11.0f, true, Theme::muted);
    styleLabel (saveNote, "Edits go into the song as you make them  -  Ctrl+Z undoes", 12.0f, false, Theme::muted);
    saveNote.setJustificationType (juce::Justification::centredRight);
    styleLabel (riffsLabel, "RIFFS", 12.0f, true, Theme::muted);
    styleLabel (songLabel, "SONG", 11.0f, true, Theme::muted);
    styleLabel (layersLabel, "", 11.0f, true, Theme::muted);
    styleLabel (status, "", 13.0f, false, Theme::text);
    for (auto* c : std::initializer_list<juce::Component*> { &title, &zoomLabel, &fxLabel, &saveNote, &riffsLabel, &songLabel, &layersLabel, &status })
        addAndMakeVisible (c);

    using E = LanesComponent::Edit;
    auto tool = [this] (juce::TextButton& b, const juce::String& tip, std::function<void()> fn)
    {
        b.setTooltip (tip);
        b.getProperties().set ("bold", true);
        b.onClick = std::move (fn);
        addAndMakeVisible (b);
    };
    tool (cut, "Cut the selected part (Ctrl+X): it goes silent, and Paste puts it somewhere else", [this] { lanes.edit (E::cut); });
    tool (copy, "Copy the selected part (Ctrl+C)", [this] { lanes.edit (E::copy); });
    tool (paste, "Paste where you clicked, or over the selection (Ctrl+V)", [this] { lanes.edit (E::paste); });
    tool (silence, "Silence the selected part (Delete)", [this] { lanes.edit (E::silence); });
    tool (volume, "Make the selected part louder or softer", [this]
    {
        juce::PopupMenu m;
        const float steps[] { 6, 3, 1, -1, -3, -6, -12 };
        for (int i = 0; i < 7; ++i) m.addItem (i + 1, (steps[i] > 0 ? "Louder: +" : "Softer: ") + juce::String (steps[i], 0) + " dB");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&volume), [this, steps] (int r) { if (r > 0) lanes.edit (LanesComponent::Edit::gain, steps[r - 1]); });
    });
    tool (fadeIn, "Fade the selected part in", [this] { lanes.edit (E::fadeIn); });
    tool (fadeOut, "Fade the selected part out", [this] { lanes.edit (E::fadeOut); });
    tool (xfade, "How long a paste crossfades into the layer", [this]
    {
        juce::PopupMenu m;
        const int ms = st.props.getUserSettings()->getIntValue ("editCrossfadeMs", 10);
        for (int c : LayerEdit::crossfadeChoices()) m.addItem (c, juce::String (c) + " ms", true, c == ms);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&xfade), [this] (int r)
        {
            if (r > 0) { st.props.getUserSettings()->setValue ("editCrossfadeMs", r); updateButtons(); }
        });
    });
    tool (snap, "Where a selection snaps (hold Shift while dragging for anywhere)", [this]
    {
        juce::PopupMenu m;
        const std::pair<int, const char*> choices[] { { 4, "16ths of a beat" }, { 2, "8ths of a beat" }, { 1, "Beats" }, { 0, "Off (anywhere)" } };
        for (auto& [d, name] : choices) m.addItem (d + 1, name, true, lanes.snapDiv == d);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&snap), [this] (int r)
        {
            if (r > 0) { lanes.snapDiv = r - 1; st.props.getUserSettings()->setValue ("editSnap", lanes.snapDiv); updateButtons(); }
        });
    });
    tool (undo, "Undo (Ctrl+Z)", [this] { if (st.undo) st.undo (false); });
    tool (fit, "Show the whole riff", [this] { setZoom (0, -1); });
    tool (zoomOut, "Zoom out", [this] { zoomBy (2.0); });
    tool (zoomIn, "Zoom in (or Ctrl + mouse wheel over the lanes)", [this] { zoomBy (0.5); });
    tool (close, "Close the layer editor (Esc)", [this] { if (onClose) onClose(); });
    tool (create, "Make a new riff", [this] { if (bank.onCreate) bank.onCreate(); });
    tool (prev, "The riff before this one in the bank", [this] { stepRiff (-1); });
    tool (next, "The riff after this one in the bank", [this] { stepRiff (1); });
    lanes.snapDiv = juce::jlimit (0, 4, st.props.getUserSettings()->getIntValue ("editSnap", 4));

    zoom.setSliderStyle (juce::Slider::LinearHorizontal);
    zoom.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    zoom.setRange (0.0, 1.0, 0.001);
    zoom.setTooltip ("Zoom in on the layers");
    zoom.onValueChange = [this]
    {   // 0: the whole riff; 1: a quarter of a beat across the lanes
        const double total = lanes.totalBeats(), minBeats = juce::jmin (total, 0.25);
        const double beats = total * std::pow (minBeats / total, zoom.getValue());
        setZoom (zoom.getValue() <= 0.0005 ? 0.0 : beats, -1);
    };
    addAndMakeVisible (zoom);

    layerFx.setTooltip ("RIFF FX: effects on every layer of this riff");
    layerFx.getProperties().set ("onColour", (juce::int64) Theme::layerFx.getARGB());
    layerFx.onClick = [this]
    {   // (RIFF FX can be off as a whole: opening them here switches them on, as their key on the main screen does)
        if (st.riff().fxOff) { st.riff().fxOff = false; st.changed (R_EDITOR); }
        FxStripEditor::open (st, FxStripEditor::Kind::riff, st.selRiff, -1, layerFx);
    };
    fx4all.isFx4All = true;
    fx4all.setTooltip ("MASTER FX: effects on the whole song");
    fx4all.getProperties().set ("onColour", (juce::int64) Theme::fx4all.getARGB());
    fx4all.onClick = [this] { FxStripEditor::open (st, FxStripEditor::Kind::song, {}, -1, fx4all); };
    addAndMakeVisible (layerFx);
    addAndMakeVisible (fx4all);

    bank.fixedCols = 2;
    bank.fixedRows = 12;
    addAndMakeVisible (bank);
    view.setViewedComponent (&lanes, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (10);
    addAndMakeVisible (view);
    hbar.addListener (this);
    hbar.setAutoHide (false);
    addAndMakeVisible (hbar);
    addAndMakeVisible (ruler);
    addAndMakeVisible (song);
    song.setTooltip ("The song: click a block to edit that riff");
    // 2.4.5 Beta 2: play keys, so you can hear the edits without leaving the editor
    songBack.setTooltip ("Back to the song's previous block, playing");
    songPlay.setTooltip ("Play or pause the song (Space plays the riff)");
    songNext.setTooltip ("On to the song's next block, playing");
    riffPlay.setTooltip ("Play or stop this riff, looping");
    songBack.onClick = [this] { if (st.transport) st.transport (AppState::songBack); };
    songPlay.onClick = [this] { if (st.transport) st.transport (AppState::songPlayPause); };
    songNext.onClick = [this] { if (st.transport) st.transport (AppState::songNext); };
    riffPlay.onClick = [this] { if (st.transport) st.transport (AppState::riffPlayStop); };
    for (auto* b : { &songBack, &songPlay, &songNext, &riffPlay })
    {
        b->setClickingTogglesState (false);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    lanes.onSelection = [this] { updateStatus(); };
    // a layer's FX or PLUGINS drawer opened, closed or grew: the lanes are that much taller, and it scrolls into view
    lanes.onHeightChanged = [this] { resized(); };
    lanes.onShowArea = [this] (juce::Rectangle<int> a)
    {
        resized();
        int y = view.getViewPositionY();
        if (a.getHeight() >= view.getHeight() || a.getY() < y) y = a.getY();
        else if (a.getBottom() > y + view.getHeight()) y = a.getBottom() - view.getHeight();
        view.setViewPosition (0, juce::jlimit (0, juce::jmax (0, lanes.getHeight() - view.getHeight()), y));
    };
    refresh (R_EDITOR | R_RIFFS);
}

LayerEditor::~LayerEditor() { hbar.removeListener (this); }

void LayerEditor::setTransport (bool songPlaying, bool riffPlaying)
{
    songPlay.setToggleState (songPlaying, juce::dontSendNotification);
    songPlay.setIcon (songPlaying ? RoundButton::pause : RoundButton::play);
    riffPlay.setToggleState (riffPlaying, juce::dontSendNotification);
    riffPlay.setIcon (riffPlaying ? RoundButton::pause : RoundButton::play);
    const bool hasSong = ! st.project.song.empty();
    songBack.setEnabled (hasSong);
    songPlay.setEnabled (hasSong);
    songNext.setEnabled (hasSong);
}

void LayerEditor::refresh (int flags)
{
    if (flags & R_SONG) setTransport (songPlay.getToggleState(), riffPlay.getToggleState());   // (enabled with a song)
    if (flags & R_EDITOR)
    {
        if (lastRiff != st.selRiff) { lanes.viewFrom = 0; lanes.viewBeats = 0; lanes.sel = {}; lastRiff = st.selRiff; }
        lanes.rebuild();
        FxStripEditor::styleButton (layerFx, st.riff().fxOff ? FxStrip() : st.riff().fx, "RIFF FX");   // (off as a whole: not lit)
        FxStripEditor::styleButton (fx4all, st.project.songFx, "MASTER FX");
        layerFx.repaint(); fx4all.repaint();
    }
    updateButtons();
    if (flags & R_EDITOR) resized();
    if (flags & (R_RIFFS | R_EDITOR)) bank.repaint();
    if (flags & (R_SONG | R_RIFFS | R_EDITOR)) song.repaint();
    updateStatus();
}

void LayerEditor::updateButtons()
{
    xfade.setButtonText ("CROSSFADE " + juce::String (st.props.getUserSettings()->getIntValue ("editCrossfadeMs", 10)) + " MS");
    const int d = lanes.snapDiv;
    snap.setButtonText (juce::String ("SNAP ") + (d == 4 ? "1/16" : d == 2 ? "1/8" : d == 1 ? "BEAT" : "OFF"));
    const auto& riffs = st.project.riffs;
    int at = 0;
    for (size_t i = 0; i < riffs.size(); ++i) if (riffs[i].id == st.selRiff) at = (int) i;
    prev.setButtonText (at > 0 ? juce::String::fromUTF8 ("\xe2\x80\xb9 ") + riffs[(size_t) at - 1].name : juce::String::fromUTF8 ("\xe2\x80\xb9"));
    next.setButtonText (at + 1 < (int) riffs.size() ? riffs[(size_t) at + 1].name + juce::String::fromUTF8 (" \xe2\x80\xba") : juce::String::fromUTF8 ("\xe2\x80\xba"));
    prev.setEnabled (at > 0);
    next.setEnabled (at + 1 < (int) riffs.size());
    const auto& r = st.riff();
    title.setText ("LAYER EDITOR   " + r.name + "  -  " + juce::String (r.bars) + (r.bars == 1 ? " bar  -  " : " bars  -  ")
                   + juce::String (r.bpm, r.bpm == std::round (r.bpm) ? 0 : 2) + " BPM  -  " + r.meterText(), juce::dontSendNotification);
    layersLabel.setText (juce::String (r.numLayers()) + (r.numLayers() == 1 ? " LAYER" : " LAYERS"), juce::dontSendNotification);
}

void LayerEditor::updateStatus()
{
    const auto& s = lanes.sel;
    const auto& r = st.riff();
    if (s.riffId == st.selRiff && s.layer >= 0 && s.layer < r.numLayers())
    {
        const double secs = (s.to - s.from) * st.project.riffSeconds (r) / lanes.totalBeats();
        status.setText (r.layerName (s.layer) + ":  " + LanesComponent::beatText (r, s.from)
                        + (s.range() ? " to " + LanesComponent::beatText (r, s.to) + "  (" + juce::String (secs, 2) + " s)" : juce::String ("  (paste goes here)")),
                        juce::dontSendNotification);
    }
    else status.setText ("Drag across a layer to select part of it, then edit it with the buttons above, the keys or a right-click", juce::dontSendNotification);
}

void LayerEditor::stepRiff (int by)
{
    const auto& riffs = st.project.riffs;
    for (size_t i = 0; i < riffs.size(); ++i)
        if (riffs[i].id == st.selRiff)
        {
            const int to = (int) i + by;
            if (to >= 0 && to < (int) riffs.size() && st.selectRiff) st.selectRiff (riffs[(size_t) to].id);
            return;
        }
}

void LayerEditor::showLayer (int layer)
{
    if (layer < 0) return;
    const int y = layer * lanes.laneH();
    if (y < view.getViewPositionY() || y + lanes.laneH() > view.getViewPositionY() + view.getViewHeight())
        view.setViewPosition (0, juce::jmax (0, y - lanes.laneH() / 2));
}

void LayerEditor::setZoom (double beats, double keepBeat)
{
    const double total = lanes.totalBeats();
    const double old = lanes.viewBeats > 0 ? lanes.viewBeats : total;
    beats = beats <= 0 || beats >= total ? 0.0 : juce::jmax (juce::jmin (total, 0.25), beats);
    const double shown = beats > 0 ? beats : total;
    // keep the beat under the mouse (or the selection, or the middle) where it was
    if (keepBeat < 0)
        keepBeat = lanes.sel.riffId == st.selRiff && lanes.sel.layer >= 0 ? (lanes.sel.from + lanes.sel.to) * 0.5 : lanes.viewFrom + old * 0.5;
    const double frac = old > 0 ? (keepBeat - lanes.viewFrom) / old : 0.5;
    lanes.viewBeats = beats;
    lanes.viewFrom = juce::jlimit (0.0, total - shown, keepBeat - frac * shown);
    syncView();
}

void LayerEditor::zoomBy (double factor, double aroundBeat)
{
    const double total = lanes.totalBeats();
    setZoom ((lanes.viewBeats > 0 ? lanes.viewBeats : total) * factor, aroundBeat);
}

void LayerEditor::syncView()
{
    const double total = lanes.totalBeats(), shown = lanes.viewBeats > 0 ? lanes.viewBeats : total;
    hbar.setRangeLimits (0.0, total, juce::dontSendNotification);
    hbar.setCurrentRange (lanes.viewFrom, shown, juce::dontSendNotification);
    const double minBeats = juce::jmin (total, 0.25);
    zoom.setValue (lanes.viewBeats <= 0 || total <= minBeats ? 0.0 : std::log (shown / total) / std::log (minBeats / total), juce::dontSendNotification);
    lanes.repaintLanes();
    ruler.repaint();
}

void LayerEditor::scrollBarMoved (juce::ScrollBar*, double start)
{
    lanes.viewFrom = start;
    lanes.repaintLanes();
    ruler.repaint();
}

void LayerEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // Ctrl (Cmd) + wheel over the lanes: zoom around the mouse; Shift + wheel: along the riff
    const auto p = e.getEventRelativeTo (&lanes).position;
    const auto body = lanes.virtualBody (lanes.getLocalBounds().withTrimmedLeft (lanes.headW));
    const double beat = (p.x - (float) body.getX()) / juce::jmax (1.0f, (float) body.getWidth()) * lanes.totalBeats();
    if (e.mods.isCommandDown()) { zoomBy (w.deltaY > 0 ? 0.8 : 1.25, juce::jlimit (0.0, lanes.totalBeats(), beat)); return; }
    if (e.mods.isShiftDown() && lanes.viewBeats > 0)
    {
        const double step = lanes.viewBeats * 0.15 * (w.deltaY > 0 ? -1.0 : 1.0);
        hbar.setCurrentRangeStart (lanes.viewFrom + step, juce::sendNotificationSync);
        return;
    }
    juce::Component::mouseWheelMove (e, w);
}

void LayerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));   // the main screen, dimmed behind
    const auto f = frame.toFloat();
    for (int i = 6; i >= 1; --i) { g.setColour (juce::Colours::black.withAlpha (0.06f)); g.fillRoundedRectangle (f.expanded ((float) i * 3.0f), 12.0f + (float) i); }
    g.setColour (Theme::bg); g.fillRoundedRectangle (f, 10.0f);
    g.setColour (Theme::line2); g.drawRoundedRectangle (f.reduced (0.5f), 10.0f, 1.0f);
    // the title bar, tool bar, effects bar and the bank's panel
    auto r = frame;
    g.setColour (Theme::panel2); g.fillRect (r.removeFromTop (46).reduced (1, 1));
    g.setColour (Theme::panel); g.fillRect (r.removeFromTop (52).withTrimmedLeft (1).withTrimmedRight (1));
    g.setColour (Theme::line); g.fillRect (frame.getX(), frame.getY() + 46, frame.getWidth(), 1); g.fillRect (frame.getX(), frame.getY() + 98, frame.getWidth(), 1);
    g.fillRect (frame.getX(), frame.getY() + 142, frame.getWidth(), 1);
    // the bank's glowing well (as on the main screen)
    auto well = bank.getBounds().toFloat().expanded (6.0f);
    for (int i = 4; i >= 1; --i) { g.setColour (Theme::accent.withAlpha (0.05f * Theme::glow() + 0.02f)); g.fillRoundedRectangle (well.expanded ((float) i * 2.0f), 8.0f + (float) i); }
    g.setColour (Theme::screen); g.fillRoundedRectangle (well, 8.0f);
    g.setColour (Theme::line); g.fillRect (bank.getRight() + 10, frame.getY() + 143, 1, song.getY() - 8 - (frame.getY() + 143));
}

void LayerEditor::resized()
{
    frame = getLocalBounds().reduced (juce::jmax (12, getWidth() / 60), juce::jmax (12, getHeight() / 40));
    auto r = frame.reduced (1);
    {   // title bar
        auto t = r.removeFromTop (46).reduced (14, 8);
        close.setBounds (t.removeFromRight (30));
        title.setBounds (t);
    }
    {   // tool bar
        auto t = r.removeFromTop (52).reduced (14, 10);
        auto put = [&t] (juce::Component& c, int w, int gapAfter = 6) { c.setBounds (t.removeFromLeft (w)); t.removeFromLeft (gapAfter); };
        put (cut, 52); put (copy, 58); put (paste, 62, 16);
        put (silence, 78); put (volume, 78); put (fadeIn, 72); put (fadeOut, 80); put (xfade, 128, 16);
        put (snap, 96); put (undo, 62, 16);
        fit.setBounds (t.removeFromRight (84)); t.removeFromRight (10);
        zoomIn.setBounds (t.removeFromRight (30)); t.removeFromRight (6);
        zoom.setBounds (t.removeFromRight (juce::jlimit (80, 160, t.getWidth() - 90))); t.removeFromRight (6);
        zoomOut.setBounds (t.removeFromRight (30)); t.removeFromRight (8);
        zoomLabel.setBounds (t.removeFromRight (40));
    }
    {   // effects bar
        auto t = r.removeFromTop (44).reduced (14, 8);
        fxLabel.setBounds (t.removeFromLeft (64));
        layerFx.setBounds (t.removeFromLeft (100)); t.removeFromLeft (8);
        fx4all.setBounds (t.removeFromLeft (110)); t.removeFromLeft (16);
        saveNote.setBounds (t);
    }
    auto bottom = r.removeFromBottom (44).reduced (14, 6);
    auto textW = [] (const juce::TextButton& tb) { return juce::jlimit (40, 170, juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (13.0f, juce::Font::bold), tb.getButtonText()) + 28); };
    next.setBounds (bottom.removeFromRight (textW (next))); bottom.removeFromRight (6);
    prev.setBounds (bottom.removeFromRight (textW (prev))); bottom.removeFromRight (10);
    status.setBounds (bottom);
    {   // the song
        auto s = r.removeFromBottom (40).reduced (14, 6);
        songLabel.setBounds (s.removeFromLeft (52));
        const int k = s.getHeight();
        songBack.setBounds (s.removeFromLeft (k)); s.removeFromLeft (4);
        songPlay.setBounds (s.removeFromLeft (k)); s.removeFromLeft (4);
        songNext.setBounds (s.removeFromLeft (k)); s.removeFromLeft (10);
        song.setBounds (s);
    }
    r.removeFromBottom (4);
    {   // the riff bank, down the left
        auto b = r.removeFromLeft (232).reduced (14, 10);
        auto top = b.removeFromTop (26);
        create.setBounds (top.removeFromRight (74));
        riffsLabel.setBounds (top);
        b.removeFromTop (14);
        bank.setBounds (b.reduced (6));
        bank.fixedRows = juce::jmax (2, bank.getHeight() / 36);
        bank.setRowOffset (bank.getRowOffset());
    }
    r.removeFromLeft (1);
    {   // the lanes: ruler, then the layers (scrolling down), then the scroll bar along the riff
        auto top = r.removeFromTop (26);
        auto head = top.removeFromLeft (lanes.headW).reduced (14, 0);
        riffPlay.setBounds (head.removeFromRight (head.getHeight()).reduced (1));
        layersLabel.setBounds (head);
        ruler.setBounds (top.withTrimmedRight (view.getScrollBarThickness()));
        hbar.setBounds (r.removeFromBottom (14).withTrimmedLeft (lanes.headW).withTrimmedRight (view.getScrollBarThickness()));
        view.setBounds (r);
        lanes.setSize (view.getWidth() - view.getScrollBarThickness(), lanes.preferredHeight());
    }
    syncView();
    repaint();
}

void LayerEditor::Ruler::paint (juce::Graphics& g)
{
    auto& l = ed.lanes;
    const auto& r = ed.st.riff();
    g.setColour (Theme::panel); g.fillAll();
    g.setColour (Theme::line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
    const auto body = l.virtualBody (getLocalBounds());
    const int bpb = juce::jmax (1, r.beatsPerBar);
    const double total = l.totalBeats(), pxPerBeat = body.getWidth() / total;
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    for (int b = 0; b <= (int) total; ++b)
    {
        const float x = (float) body.getX() + (float) (b * pxPerBeat);
        if (x < -1.0f || x > (float) getWidth() + 1.0f) continue;
        const bool bar = b % bpb == 0;
        if (! bar && pxPerBeat < 14.0) continue;
        g.setColour (bar ? Theme::line2 : Theme::line);
        g.fillRect (x, bar ? 0.0f : (float) getHeight() * 0.55f, 1.0f, (float) getHeight());
        if (bar && b < (int) total) { g.setColour (Theme::muted); g.drawText (juce::String (b / bpb + 1), (int) x + 5, 0, 40, getHeight(), juce::Justification::centredLeft); }
        else if (! bar && pxPerBeat > 40.0) { g.setColour (Theme::muted.withAlpha (0.7f)); g.drawText (juce::String (b / bpb + 1) + "." + juce::String (b % bpb + 1), (int) x + 4, 0, 40, getHeight(), juce::Justification::centredLeft); }
    }
}

void LayerEditor::SongStrip::paint (juce::Graphics& g)
{
    auto& st = ed.st;
    blocks.clear();
    const auto area = getLocalBounds().toFloat();
    double total = 0;
    for (auto& b : st.project.song) if (auto* rf = st.project.findRiff (b.riffId)) total += st.project.riffSeconds (*rf) * juce::jmax (1, b.repeats);
    if (total <= 0)
    {
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (12.0f));
        g.drawText ("The song is empty: drag riffs onto the song timeline on the main screen", area, juce::Justification::centredLeft);
        return;
    }
    float x = area.getX();
    const float gap = 3.0f, usable = area.getWidth() - gap * (float) juce::jmax (0, (int) st.project.song.size() - 1);
    for (auto& b : st.project.song)
    {
        auto* rf = st.project.findRiff (b.riffId);
        if (rf == nullptr) continue;
        const float w = (float) (st.project.riffSeconds (*rf) * juce::jmax (1, b.repeats) / total) * usable;
        const juce::Rectangle<float> cell (x, area.getY(), juce::jmax (2.0f, w), area.getHeight());
        const auto col = st.riffColour (rf->id);
        const bool on = rf->id == st.selRiff;
        g.setColour (on ? col : col.withMultipliedSaturation (0.75f).withMultipliedBrightness (0.8f)); g.fillRoundedRectangle (cell, 4.0f);
        if (on) { g.setColour (Theme::text); g.drawRoundedRectangle (cell.reduced (1.0f), 4.0f, 2.0f); }
        g.setColour (Theme::textOn (col)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (rf->name + (b.repeats > 1 ? " x" + juce::String (b.repeats) : juce::String()), cell.reduced (6.0f, 0.0f), juce::Justification::centredLeft, true);
        blocks.push_back ({ cell, rf->id });
        x += w + gap;
    }
}

void LayerEditor::SongStrip::mouseDown (const juce::MouseEvent& e)
{
    for (auto& [r, id] : blocks)
        if (r.contains (e.position) && id != ed.st.selRiff && ed.st.selectRiff) { ed.st.selectRiff (id); return; }
}
