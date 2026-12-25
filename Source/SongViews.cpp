// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SongViews.h"

// ================================================================ RoundButton
void RoundButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto b = getLocalBounds().toFloat();
    const float d = juce::jmin (b.getWidth(), b.getHeight()) - 2;
    auto c = b.withSizeKeepingCentre (d, d);
    bool on = getToggleState();
    if (Theme::modern())
    {
        auto sq = c.reduced (d * 0.08f);
        const bool outlineOnly = on && icon == stop;   // "stopped" is a resting state: keep it quiet
        const auto onCol = icon == stop ? Theme::accent : icon == record ? Theme::rec : Theme::soft() ? Theme::accent : Theme::ok;
        auto fill = (on && ! outlineOnly) ? onCol : (over ? Theme::hover : Theme::panel2);
        if (down) fill = fill.brighter (0.1f);
        if (Theme::soft()) Skin::control (g, sq, fill, on && ! outlineOnly ? fill : Theme::line, on ? (outlineOnly ? Theme::accent : fill.darker (0.4f)) : Theme::line2, 6.0f);
        else
        {
            g.setColour (fill); g.fillRoundedRectangle (sq, 8);
            g.setColour (on ? onCol : Theme::line2); g.drawRoundedRectangle (sq, 8, outlineOnly ? 1.5f : 1.0f);
        }
        if (outlineOnly) on = false;
        const auto ct = sq.getCentre(); const float z = sq.getWidth() * 0.2f;
        juce::Path q;
        switch (icon)
        {
            case play:    q.addTriangle (ct.x - z * 0.8f, ct.y - z, ct.x - z * 0.8f, ct.y + z, ct.x + z * 1.1f, ct.y); break;
            case pause:   q.addRectangle (ct.x - z * 0.8f, ct.y - z, z * 0.6f, z * 2); q.addRectangle (ct.x + z * 0.2f, ct.y - z, z * 0.6f, z * 2); break;
            case stop:    q.addRoundedRectangle (ct.x - z * 0.85f, ct.y - z * 0.85f, z * 1.7f, z * 1.7f, 2); break;
            case record:  q.addEllipse (ct.x - z, ct.y - z, z * 2, z * 2); break;
            case rewind:  q.addTriangle (ct.x, ct.y - z * 0.8f, ct.x, ct.y + z * 0.8f, ct.x - z * 1.1f, ct.y); q.addTriangle (ct.x + z * 1.1f, ct.y - z * 0.8f, ct.x + z * 1.1f, ct.y + z * 0.8f, ct.x, ct.y); break;
            case forward: q.addTriangle (ct.x, ct.y - z * 0.8f, ct.x, ct.y + z * 0.8f, ct.x + z * 1.1f, ct.y); q.addTriangle (ct.x - z * 1.1f, ct.y - z * 0.8f, ct.x - z * 1.1f, ct.y + z * 0.8f, ct.x, ct.y); break;
        }
        g.setColour (icon == record ? (on ? juce::Colours::white : Theme::rec) : (on ? Theme::textOn (onCol) : Theme::text));
        g.fillPath (q);
        return;
    }
    // glow ring
    if (on)
    {
        g.setColour (ringColour.withAlpha (0.35f)); g.fillEllipse (c.expanded (1));
        g.setColour (ringColour); g.drawEllipse (c.reduced (1), 3.0f);
    }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillEllipse (c.translated (0, 2));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5854), c.getX(), c.getY(), juce::Colour (0xff1c1b19), c.getRight(), c.getBottom(), false));
        g.fillEllipse (c);
    }
    auto face = c.reduced (d * 0.09f);
    g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xffb7b4ad) : juce::Colour (0xfff4f2ec), face.getX(), face.getY(),
                                             down ? juce::Colour (0xffe9e6df) : juce::Colour (0xff97938b), face.getRight(), face.getBottom(), false));
    g.fillEllipse (face);
    g.setColour (juce::Colour (0xff4b4842)); g.drawEllipse (face, 1.0f);
    auto inner = face.reduced (face.getWidth() * 0.12f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9c6bf), inner.getX(), inner.getBottom(), juce::Colour (0xfff7f5f0), inner.getX(), inner.getY(), false));
    g.fillEllipse (inner);
    if (over) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillEllipse (inner); }
    const auto ctr = inner.getCentre();
    const float s = inner.getWidth() * 0.22f;
    juce::Path p;
    switch (icon)
    {
        case play:    p.addTriangle (ctr.x - s * 0.8f, ctr.y - s, ctr.x - s * 0.8f, ctr.y + s, ctr.x + s * 1.1f, ctr.y); break;
        case pause:   p.addRectangle (ctr.x - s * 0.8f, ctr.y - s, s * 0.6f, s * 2); p.addRectangle (ctr.x + s * 0.2f, ctr.y - s, s * 0.6f, s * 2); break;
        case stop:    p.addRectangle (ctr.x - s * 0.85f, ctr.y - s * 0.85f, s * 1.7f, s * 1.7f); break;
        case record:  p.addEllipse (ctr.x - s * 1.05f, ctr.y - s * 1.05f, s * 2.1f, s * 2.1f); break;
        case rewind:  p.addTriangle (ctr.x, ctr.y - s * 0.8f, ctr.x, ctr.y + s * 0.8f, ctr.x - s * 1.1f, ctr.y);
                      p.addTriangle (ctr.x + s * 1.1f, ctr.y - s * 0.8f, ctr.x + s * 1.1f, ctr.y + s * 0.8f, ctr.x, ctr.y);
                      p.addRectangle (ctr.x - s * 1.35f, ctr.y - s * 0.8f, s * 0.25f, s * 1.6f); break;
        case forward: p.addTriangle (ctr.x, ctr.y - s * 0.8f, ctr.x, ctr.y + s * 0.8f, ctr.x + s * 1.1f, ctr.y);
                      p.addTriangle (ctr.x - s * 1.1f, ctr.y - s * 0.8f, ctr.x - s * 1.1f, ctr.y + s * 0.8f, ctr.x, ctr.y);
                      p.addRectangle (ctr.x + s * 1.1f, ctr.y - s * 0.8f, s * 0.25f, s * 1.6f); break;
    }
    g.setColour (icon == record ? (on ? Theme::rec.brighter (0.2f) : juce::Colour (0xffd0261c)) : juce::Colour (0xff3a3833));
    g.fillPath (p);
}

// ================================================================ SongTimeline
static constexpr float kRulerH = 18.0f;

SongTimeline::SongTimeline (AppState& s) : st (s)
{
    versionBtn.setButtonText ("VERSION");
    versionBtn.onClick = [this] { showVersionMenu(); };
    setTooltip ("Drag riffs here to build the song. Drag blocks to reorder, right-click for repeats, double-click to play from there. Click or drag along the time ruler (or drag the marker) to move the playhead anywhere."); }

void SongTimeline::resized()
{
    // (the VERSION button is in the main window, above UNDO)
}

void SongTimeline::askVersionName (const juce::String& title, const juce::String& start, std::function<void (juce::String)> then)
{
    auto* aw = new juce::AlertWindow (title, "A name for this arrangement of the song", juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", start, "Name");
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, then] (int r)
    {
        const auto name = aw->getTextEditorContents ("name").trim().substring (0, 40);
        if (r == 1 && name.isNotEmpty()) then (name);
    }), true);
}

void SongTimeline::showVersionMenu()
{
    auto& p = st.project;
    juce::PopupMenu m;
    m.addSectionHeader ("SONG VERSIONS");
    auto blocksText = [] (const std::vector<SongBlock>& s) { return "  (" + juce::String ((int) s.size()) + (s.size() == 1 ? " block)" : " blocks)"); };
    m.addItem (1000, p.versionName + blocksText (p.song), true, true);
    for (int i = 0; i < (int) p.versions.size(); ++i) m.addItem (1001 + i, p.versions[(size_t) i].name + blocksText (p.versions[(size_t) i].song));
    m.addSeparator();
    m.addItem (1, "New version, a copy of this one...");
    m.addItem (2, "New empty version...");
    m.addItem (3, "Rename this version...");
    m.addItem (4, "Delete this version", ! p.versions.empty());
    auto unique = [this] (juce::String base)
    {
        auto taken = [this] (const juce::String& n)
        {
            if (n.equalsIgnoreCase (st.project.versionName)) return true;
            for (auto& v : st.project.versions) if (n.equalsIgnoreCase (v.name)) return true;
            return false;
        };
        if (! taken (base)) return base;
        for (int k = 2;; ++k) if (! taken (base + " " + juce::String (k))) return base + " " + juce::String (k);
    };
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&versionBtn), [this, unique] (int r)
    {
        auto& p = st.project;
        if (r >= 1001 && p.switchVersion (r - 1001))
        {
            selected = -1;
            st.changed (R_SONG);
            st.sayWithUndo ("Playing the song's " + p.versionName + " version");
        }
        else if (r == 1 || r == 2)
        {
            askVersionName (r == 1 ? "New version" : "New empty version", unique (r == 1 ? p.versionName + " copy" : "Version " + juce::String ((int) p.versions.size() + 2)),
                            [this, unique, empty = r == 2] (juce::String name)
            {
                auto& q = st.project;
                name = unique (name);
                q.versions.insert (q.versions.begin(), SongVersion { q.versionName, q.song });   // the one playing now waits in the list
                q.versionName = name;
                if (empty) q.song.clear();
                selected = -1;
                st.changed (R_SONG);
                st.sayWithUndo ("New version " + name + (empty ? juce::String (": drag riffs here to build it") : juce::String()));
            });
        }
        else if (r == 3)
            askVersionName ("Rename version", p.versionName, [this, unique] (juce::String name)
            {
                if (name == st.project.versionName) return;
                st.project.versionName = name.equalsIgnoreCase (st.project.versionName) ? name : unique (name);
                st.changed (R_SONG);
            });
        else if (r == 4 && ! p.versions.empty())
        {
            const auto gone = p.versionName;
            p.song = p.versions.front().song;
            p.versionName = p.versions.front().name;
            p.versions.erase (p.versions.begin());
            selected = -1;
            st.changed (R_SONG);
            st.sayWithUndo ("Deleted version " + gone + "; playing " + p.versionName);
        }
    });
}

double SongTimeline::secondsAt (float x) const
{
    return juce::jlimit (0.0, st.project.songSeconds(), (x - trackArea().getX()) / pixelsPerSecond());
}

bool SongTimeline::onSeekHandle (juce::Point<float> p) const
{
    if (st.project.song.empty()) return false;
    const auto track = trackArea();
    if (p.y < track.getY()) return true;   // the ruler
    const double at = scrubSec >= 0 ? scrubSec : playSec;
    return at >= 0 && std::abs (p.x - (track.getX() + (float) (at * pixelsPerSecond()))) <= 5.0f;   // the marker's line
}

void SongTimeline::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (onSeekHandle (e.position) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void SongTimeline::mouseUp (const juce::MouseEvent& e)
{
    if (scrubSec < 0) return;
    const double at = secondsAt (e.position.x);
    scrubSec = -1;
    if (onSeek) onSeek (at, true);
    repaint();
}

juce::Rectangle<float> SongTimeline::trackArea() const { return getLocalBounds().toFloat().reduced (6, 4).withTrimmedTop (kRulerH + 2); }

double SongTimeline::pixelsPerSecond() const
{
    const double total = st.project.songSeconds();
    return (getWidth() - 14.0) / juce::jmax (30.0, total * 1.06);
}

std::vector<juce::Rectangle<float>> SongTimeline::blockRects() const
{
    std::vector<juce::Rectangle<float>> v;
    auto area = trackArea();
    const double pps = pixelsPerSecond();
    float x = area.getX();
    for (auto& b : st.project.song)
    {
        const auto* r = st.project.findRiff (b.riffId);
        const float w = r ? (float) (st.project.riffSeconds (*r) * b.repeats * pps) : 0.0f;
        v.push_back ({ x, area.getY(), w, area.getHeight() });
        x += w;
    }
    return v;
}

int SongTimeline::blockAt (juce::Point<float> p) const
{
    auto rects = blockRects();
    for (size_t i = 0; i < rects.size(); ++i) if (rects[i].contains (p)) return (int) i;
    return -1;
}

int SongTimeline::insertIndexFor (float x) const
{
    auto rects = blockRects();
    for (size_t i = 0; i < rects.size(); ++i) if (x < rects[i].getCentreX()) return (int) i;
    return (int) rects.size();
}

void SongTimeline::setPlayhead (double s) { if (std::abs (s - playSec) > 1e-3) { playSec = s; repaint(); } }

void SongTimeline::paint (juce::Graphics& g)
{
    if (tipFor != st.project.versionName)
    {   // the key always says VERSION; its tooltip (and its menu) tells which one this is
        tipFor = st.project.versionName;
        versionBtn.setTooltip ("SONG VERSIONS, now: " + tipFor + ". Other arrangements of the same riffs (a radio edit, a live version...). Pick one to play and edit it, or make a new one");
    }
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::screen); g.fillRoundedRectangle (r, 4);
    // ruler
    auto ruler = r.reduced (6, 4).withHeight (kRulerH);
    g.setColour (Theme::rulerBg); g.fillRect (ruler);
    const double pps = pixelsPerSecond();
    double step = 1;
    for (double c : { 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0 }) { step = c; if (c * pps >= 72) break; }
    g.setFont (Theme::soft() ? Skin::ui (11.0f) : Skin::mono (10.0f));
    for (double t = 0; ruler.getX() + t * pps < ruler.getRight(); t += step)
    {
        const float x = ruler.getX() + (float) (t * pps);
        g.setColour (Theme::rulerInk); g.fillRect (x, ruler.getY(), 1.0f, ruler.getHeight());
        const int m = (int) t / 60; const double sec = std::fmod (t, 60.0);
        g.drawText (juce::String (m).paddedLeft ('0', 2) + ":" + juce::String (sec, 1).paddedLeft ('0', 4), juce::Rectangle<float> (x + 3, ruler.getY(), 70, ruler.getHeight()), juce::Justification::centredLeft);
        for (int k = 1; k < 4; ++k) if (! Theme::soft() || k * step * pps / 4 > 48.0) g.fillRect (x + (float) (k * step * pps / 4), ruler.getBottom() - 4, 1.0f, 4.0f);
    }
    // track
    auto track = trackArea();
    g.setColour (Theme::trackBg); g.fillRect (track);
    auto rects = blockRects();
    if (rects.empty())
    {
        g.setColour (Theme::modern() ? Theme::muted : Theme::lcd);
        g.setFont (Skin::font (13.0f, true));
        g.drawText ("Drag Riffs Here To Build A Song", track.reduced (10, 0), juce::Justification::centredLeft);
    }
    for (size_t i = 0; i < rects.size(); ++i)
    {
        const auto& b = st.project.song[i];
        const auto* rf = st.project.findRiff (b.riffId);
        auto rc = rects[i].reduced (1, 3);
        const auto col = st.riffColour (b.riffId);
        if (Theme::soft())
        {   // tinted blocks with dark text
            const bool sel = (int) i == selected;
            g.setColour (Theme::mix (col, Theme::panel, 0.34f)); g.fillRoundedRectangle (rc, 4);
            g.setColour (sel ? col : Theme::mix (col, Theme::panel, 0.75f)); g.drawRoundedRectangle (rc.reduced (sel ? 1.0f : 0.5f), 4, sel ? 2.0f : 1.0f);
            g.setColour (Theme::mix (col, Theme::panel, 0.75f));
            for (int k = 1; k < b.repeats; ++k)
                for (float y = rc.getY() + 4; y < rc.getBottom() - 4; y += 4) g.fillRect (rc.getX() + rc.getWidth() * (float) k / (float) b.repeats, y, 1.0f, 2.0f);
            g.setColour (Theme::text); g.setFont (Skin::ui (12.0f, true));
            juce::String text = rf ? rf->name : "?";
            if (b.repeats > 1) text << " " << juce::String::charToString ((juce::juce_wchar) 0xd7) << b.repeats;
            g.drawFittedText (text, rc.reduced (6, 2).toNearestInt(), juce::Justification::topLeft, 1, 0.8f);
            continue;
        }
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.85f), 0, rc.getY(), col.darker (0.45f), 0, rc.getBottom(), false));
        g.fillRoundedRectangle (rc, 3);
        g.setColour ((int) i == selected ? juce::Colours::white : col.brighter (0.4f));
        g.drawRoundedRectangle (rc, 3, (int) i == selected ? 2.0f : 1.0f);
        for (int k = 1; k < b.repeats; ++k)
        {
            const float x = rc.getX() + rc.getWidth() * k / b.repeats;
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            for (float y = rc.getY() + 3; y < rc.getBottom() - 3; y += 4) g.fillRect (x, y, 1.0f, 2.0f);
        }
        g.setColour (Theme::modern() ? Theme::textOn (col.darker (0.2f)) : Theme::blockText);
        g.setFont (Skin::font (12.0f, true));
        juce::String label = rf ? rf->name : "?";
        if (b.repeats > 1) label << "  x" << b.repeats;
        g.drawFittedText (label, rc.reduced (6, 2).toNearestInt(), juce::Justification::topLeft, 1, 0.8f);
    }
    if (insertAt >= 0)
    {
        const float x = insertAt < (int) rects.size() ? rects[(size_t) insertAt].getX() : (rects.empty() ? track.getX() : rects.back().getRight());
        g.setColour (Theme::modern() ? Theme::accent : Theme::lcd); g.fillRect (x - 1.5f, track.getY() - 2, 3.0f, track.getHeight() + 4);
    }
    if (const double at = scrubSec >= 0 ? scrubSec : playSec; at >= 0)
    {
        const float x = track.getX() + (float) (at * pps);
        g.setColour (Theme::soft() ? Theme::accent : Theme::rec); g.fillRect (x - 1, ruler.getY(), 2.0f, track.getBottom() - ruler.getY());
        juce::Path tri; tri.addTriangle (x - 5, ruler.getY(), x + 5, ruler.getY(), x, ruler.getY() + 7);
        g.fillPath (tri);
    }
}

void SongTimeline::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    if (! e.mods.isPopupMenu() && onSeekHandle (e.position))
    {   // the playhead goes where you click, and follows the mouse until you let go
        scrubSec = secondsAt (e.position.x);
        if (onSeek) onSeek (scrubSec, false);
        repaint();
        return;
    }
    selected = blockAt (e.position);
    repaint();
    if (selected >= 0 && e.mods.isPopupMenu()) showBlockMenu (selected);
}

void SongTimeline::mouseDrag (const juce::MouseEvent& e)
{
    if (scrubSec >= 0)
    {
        scrubSec = secondsAt (e.position.x);
        if (onSeek) onSeek (scrubSec, false);
        repaint();
        return;
    }
    if (selected < 0 || dragStarted || e.getDistanceFromDragStart() < 6 || e.mods.isPopupMenu()) return;
    if (auto* dc = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragStarted = true;
        auto rc = blockRects()[(size_t) selected].toNearestInt();
        auto img = createComponentSnapshot (rc).convertedToFormat (juce::Image::ARGB);
        img.multiplyAllAlphas (0.8f);
        dc->startDragging ("block:" + juce::String (selected), this, juce::ScaledImage (img), true,
                           new juce::Point<int> (e.getMouseDownPosition() - rc.getPosition()));
    }
}

void SongTimeline::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = blockAt (e.position);
    if (i >= 0 && st.playSong) st.playSong (i);
}

void SongTimeline::showBlockMenu (int idx)
{
    juce::PopupMenu m, reps;
    const int cur = st.project.song[(size_t) idx].repeats;
    for (int k = 1; k <= 16; ++k) reps.addItem (100 + k, juce::String (k) + (k == 1 ? " time" : " times"), true, k == cur);
    m.addItem (1, "Play from here");
    m.addSubMenu ("Repeats", reps);
    m.addItem (2, "Duplicate block");
    m.addItem (3, "Select this riff");
    m.addSeparator();
    m.addItem (4, "Remove from song");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, idx] (int r)
    {
        if (idx >= (int) st.project.song.size()) return;
        auto& song = st.project.song;
        if (r == 1 && st.playSong) st.playSong (idx);
        else if (r > 100) { song[(size_t) idx].repeats = r - 100; st.changed (R_SONG); }
        else if (r == 2) { song.insert (song.begin() + idx + 1, song[(size_t) idx]); st.changed (R_SONG); }
        else if (r == 3 && st.selectRiff) st.selectRiff (song[(size_t) idx].riffId);
        else if (r == 4) { song.erase (song.begin() + idx); selected = -1; st.changed (R_SONG); }
    });
}

bool SongTimeline::isInterestedInDragSource (const SourceDetails& d)
{
    const auto s = d.description.toString();
    return s.startsWith ("riff:") || s.startsWith ("block:");
}

void SongTimeline::itemDragMove (const SourceDetails& d)
{
    const int i = insertIndexFor ((float) d.localPosition.x);
    if (i != insertAt) { insertAt = i; repaint(); }
}

void SongTimeline::itemDragExit (const SourceDetails&) { insertAt = -1; repaint(); }

void SongTimeline::itemDropped (const SourceDetails& d)
{
    const auto s = d.description.toString();
    int at = insertIndexFor ((float) d.localPosition.x);
    auto& song = st.project.song;
    if (s.startsWith ("riff:"))
    {
        const auto id = s.fromFirstOccurrenceOf ("riff:", false, false);
        if (st.project.findRiff (id)) { song.insert (song.begin() + at, SongBlock { id, 1 }); selected = at; }
    }
    else
    {
        const int from = s.fromFirstOccurrenceOf ("block:", false, false).getIntValue();
        if (from >= 0 && from < (int) song.size())
        {
            auto b = song[(size_t) from];
            song.erase (song.begin() + from);
            if (at > from) --at;
            song.insert (song.begin() + at, b);
            selected = at;
        }
    }
    insertAt = -1;
    st.changed (R_SONG);
}

// ================================================================ RiffGrid
RiffGrid::RiffGrid (AppState& s) : st (s) { setTooltip ("Click a riff to work on it, double-click it to play it. Drag it onto the song timeline, or to another slot to move it (its colour goes with it). Double-click an empty slot for a new riff."); }

void RiffGrid::setLive (const juce::String& id) { if (id != live) { live = id; repaint(); } }

juce::Rectangle<float> RiffGrid::cellRect (int vi) const
{
    auto area = getLocalBounds().toFloat().reduced (4);
    const int c = cols(), r = rows();
    const float cw = area.getWidth() / c, ch = area.getHeight() / r;
    return { area.getX() + (vi % c) * cw, area.getY() + (vi / c) * ch, cw, ch };
}

int RiffGrid::slotAt (juce::Point<float> p) const
{
    for (int vi = 0; vi < cols() * rows(); ++vi)
        if (cellRect (vi).contains (p)) return rowOffset * cols() + vi;
    return -1;
}

void RiffGrid::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::screen); g.fillRoundedRectangle (r, 4);
    const bool md = Theme::modern();
    std::vector<std::pair<juce::Rectangle<float>, juce::Colour>> halos;   // glow rings drawn after all tiles
    const int nc = cols(), nr = rows();
    // 2.4.4: fewer slots, bigger tiles and bigger names
    const float nameSize = nr * nc <= 8 ? 15.0f : nr * nc <= 12 ? 13.5f : 12.5f;
    const bool styled = Theme::riffFill != Theme::RiffFill::stripe || Theme::riffLabel != Theme::RiffLabel::name || Theme::corners != Theme::Corners::soft;
    // which riff is in which slot (the bank can have free slots between riffs)
    std::map<int, int> inSlot;
    {
        const auto slots = st.project.riffSlots();
        for (size_t i = 0; i < slots.size(); ++i) inSlot[slots[i]] = (int) i;
    }
    const int addSlot = st.project.lastRiffSlot() + 1;   // "+ Add riff" goes after the last riff
    for (int vi = 0; vi < nc * nr; ++vi)
    {
        const int slot = rowOffset * nc + vi;
        auto cell = cellRect (vi).reduced (2.5f, 2.0f);
        const auto found = inSlot.find (slot);
        const bool has = found != inSlot.end();
        const int idx = has ? found->second : -1;   // the riff in this slot
        const auto col = has ? st.riffColour (st.project.riffs[(size_t) idx].id) : Theme::trackColour (slot % 6);   // (a riff's own colour goes with it)
        if (styled || nr * nc != 18)
        {   // 2.4.4: LOOK's riff colour, label and corners (one way of drawing for every theme)
            const float rad = Theme::corner (Theme::soft() ? 4.0f : md ? 4.0f : 1.0f, cell.getHeight());
            if (! has)
            {
                g.setColour (Theme::cellEmpty); g.fillRoundedRectangle (cell, rad);
                g.setColour (col.withAlpha (0.35f)); g.drawRoundedRectangle (cell.reduced (0.5f), rad, 1.0f);
                if (slot == addSlot)
                {
                    g.setColour (Theme::muted); g.setFont (Skin::font (nameSize - 1.5f));
                    g.drawText ("+ Add riff", cell, juce::Justification::centred, false);
                }
                continue;
            }
            const auto& rf = st.project.riffs[(size_t) idx];
            const bool sel = rf.id == st.selRiff, isLive = rf.id == live;
            if (isLive) halos.push_back ({ cell, Theme::ok });
            else if (sel) halos.push_back ({ cell, col });
            const bool full = Theme::riffFill == Theme::RiffFill::full;
            g.setColour (full ? (sel ? col.brighter (0.15f) : col) : sel ? Theme::mix (col, Theme::cellFill, 0.30f) : Theme::cellFill);
            g.fillRoundedRectangle (cell, rad);
            if (Theme::riffFill == Theme::RiffFill::stripe)
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path clip; clip.addRoundedRectangle (cell, rad);
                g.reduceClipRegion (clip);
                g.setColour (col); g.fillRect (cell.withWidth (6.0f));
            }
            g.setColour (isLive ? Theme::ok : sel ? (full ? Theme::text : col) : Theme::riffFill == Theme::RiffFill::outline ? col : Theme::line2);
            g.drawRoundedRectangle (cell.reduced (0.75f), rad, isLive || sel || Theme::riffFill == Theme::RiffFill::outline ? 2.0f : 1.0f);
            const auto ink = full ? Theme::textOn (col) : Theme::cellText;
            juce::String sub;
            if (Theme::riffLabel == Theme::RiffLabel::bars) sub = juce::String (rf.bars) + (rf.bars == 1 ? " bar" : " bars");
            else if (Theme::riffLabel == Theme::RiffLabel::time)
            {
                const double secs = st.project.riffSeconds (rf);
                sub = juce::String ((int) secs / 60) + ":" + juce::String ((int) secs % 60).paddedLeft ('0', 2);
            }
            auto text = cell.reduced (8.0f, 2.0f);
            g.setColour (ink);
            if (sub.isNotEmpty() && text.getHeight() >= 26.0f)
            {
                auto top = text.removeFromTop (text.getHeight() * 0.58f);
                g.setFont (Skin::font (nameSize, juce::Font::bold));
                g.drawFittedText (rf.name, top.toNearestInt(), juce::Justification::centredBottom, 1, 0.8f);
                g.setColour (ink.withAlpha (0.8f)); g.setFont (Skin::font (nameSize - 3.0f));
                g.drawFittedText (sub, text.toNearestInt(), juce::Justification::centredTop, 1, 0.8f);
            }
            else
            {
                g.setFont (Skin::font (nameSize, sel ? juce::Font::bold : juce::Font::plain));
                g.drawFittedText (sub.isNotEmpty() ? rf.name + "  " + sub : rf.name, text.toNearestInt(), juce::Justification::centred, 1, 0.8f);
            }
            if (isLive) Skin::led (g, juce::Rectangle<float> (6, 6).withCentre ({ cell.getRight() - 7 - rad * 0.3f, cell.getY() + 7 + rad * 0.3f }), true, Theme::ok);
            continue;
        }
        if (Theme::soft())
        {
            if (! has)
            {
                g.setColour (Theme::cellEmpty); g.fillRoundedRectangle (cell, 4);
                g.setColour (Theme::line); g.drawRoundedRectangle (cell.reduced (0.5f), 4, 1.0f);
                continue;
            }
            const auto& riff = st.project.riffs[(size_t) idx];
            const bool chosen = riff.id == st.selRiff, playing = riff.id == live, thick = chosen || playing;
            if (thick) halos.push_back ({ cell, playing ? Theme::ok : col });
            g.setColour (chosen ? Theme::mix (col, Theme::panel, 0.30f) : Theme::cellFill); g.fillRoundedRectangle (cell, 4);
            g.setColour (playing ? Theme::ok : chosen ? col : Theme::line2); g.drawRoundedRectangle (cell.reduced (thick ? 1.0f : 0.5f), 4, thick ? 2.0f : 1.0f);
            auto in = cell.reduced (8.0f, 0.0f);
            g.setColour (col); g.fillRoundedRectangle (in.removeFromLeft (8.0f).withSizeKeepingCentre (8.0f, 8.0f), 2);
            in.removeFromLeft (7.0f);
            for (int t = juce::jmin (8, (int) riff.takes.size()) - 1; t >= 0; --t)   // a dot per recorded layer
                if (riff.takes[(size_t) t].isNotEmpty()) { g.setColour (Theme::trackColour (t)); g.fillEllipse (in.removeFromRight (6.0f).withSizeKeepingCentre (4.0f, 4.0f)); }
            g.setColour (Theme::cellText); g.setFont (Skin::ui (12.0f, chosen));
            g.drawFittedText (riff.name, in.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            continue;
        }
        if (! has)
        {
            g.setColour (Theme::cellEmpty.withAlpha (md ? 1.0f : 0.92f));
            if (md) g.fillRoundedRectangle (cell, 4); else g.fillRect (cell);
            g.setColour (md ? col.withAlpha (0.35f) : col);
            if (md) g.drawRoundedRectangle (cell, 4, 1.0f); else g.drawRect (cell, 1.5f);
            continue;
        }
        const auto& rf = st.project.riffs[(size_t) idx];
        const bool sel = rf.id == st.selRiff, isLive = rf.id == live;
        if (isLive) halos.push_back ({ cell, Theme::ok });
        else if (sel) halos.push_back ({ cell, col });
        if (sel)
        {
            g.setGradientFill (juce::ColourGradient (col.brighter (0.15f), 0, cell.getY(), col.darker (0.25f), 0, cell.getBottom(), false));
            g.fillRect (cell);
        }
        else { g.setColour (Theme::cellFill); g.fillRect (cell); }
        g.setColour (isLive ? Theme::ok : col.darker (sel ? 0.5f : 0.0f));
        g.drawRect (cell, isLive ? 2.5f : 1.5f);
        // little layers icon: one dot per recorded track
        auto icon = cell.removeFromLeft (22).reduced (4, 3);
        g.setColour (juce::Colour (0xff1c1c1c)); g.fillRoundedRectangle (icon, 2);
        const int shown = juce::jmin (8, (int) rf.takes.size());
        for (int t = 0; t < shown; ++t)
        {
            const bool on = rf.takes[(size_t) t].isNotEmpty();
            g.setColour (on ? Theme::trackColour (t) : juce::Colour (0xff3a3a3a));
            g.fillRect (icon.getX() + 2 + (t % 2) * (icon.getWidth() / 2 - 1), icon.getY() + 2 + (t / 2) * ((icon.getHeight() - 4) / 4), icon.getWidth() / 2 - 3, (icon.getHeight() - 4) / 4 - 1);
        }
        g.setColour (sel ? Theme::textOn (col) : Theme::cellText);
        g.setFont (Skin::font (12.5f, sel ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (rf.name, cell.reduced (4, 0).toNearestInt(), juce::Justification::centred, 1, 0.8f);
        if (isLive) Skin::led (g, juce::Rectangle<float> (6, 6).withCentre ({ cell.getRight() - 7, cell.getY() + 7 }), true, Theme::ok);
    }
    for (auto& [cell, c] : halos) Skin::glowRing (g, cell, c, 1.0f, md ? 4.0f : 1.0f);
    if (const int vi = dropAt - rowOffset * nc; dropAt >= 0 && vi >= 0 && vi < nc * nr)
    {   // where the dragged riff would go: that slot outlined; if a riff is there, a bar at its left (it moves along)
        auto cell = cellRect (vi).reduced (1.0f, 0.5f);
        const auto ink = Theme::isLight ? Theme::text : juce::Colours::white;
        g.setColour (ink.withAlpha (0.9f)); g.drawRoundedRectangle (cell, 3.0f, 2.0f);
        if (inSlot.count (dropAt) > 0) g.fillRoundedRectangle (cell.withWidth (3.0f), 1.5f);
    }
}

bool RiffGrid::isInterestedInDragSource (const SourceDetails& d)
{
    return d.sourceComponent.get() == this && d.description.toString().startsWith ("riff:");
}

void RiffGrid::itemDragMove (const SourceDetails& d)
{
    const int at = slotAt (d.localPosition.toFloat());
    const int show = at == pressedSlot ? -1 : at;   // (over its own slot: nothing to show)
    if (show != dropAt) { dropAt = show; repaint(); }
}

void RiffGrid::itemDragExit (const SourceDetails&) { if (dropAt != -1) { dropAt = -1; repaint(); } }

void RiffGrid::itemDropped (const SourceDetails& d)
{
    const auto id = d.description.toString().fromFirstOccurrenceOf ("riff:", false, false);
    const int to = slotAt (d.localPosition.toFloat());   // any slot, free or not
    dropAt = -1;
    int from = -1;
    for (size_t i = 0; i < st.project.riffs.size(); ++i) if (st.project.riffs[i].id == id) from = (int) i;
    if (from >= 0 && to >= 0 && st.moveRiff (from, to)) { pressedSlot = to; pressed = st.project.riffAtSlot (to); }
    repaint();
}

void RiffGrid::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    pressedSlot = slotAt (e.position);
    pressed = st.project.riffAtSlot (pressedSlot);
    if (pressed < 0) return;
    const auto id = st.project.riffs[(size_t) pressed].id;
    if (st.selRiff != id && st.selectRiff) st.selectRiff (id);
    if (e.mods.isPopupMenu()) showRiffMenu (pressed);
}

void RiffGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0 || pressed >= (int) st.project.riffs.size() || dragStarted || e.getDistanceFromDragStart() < 5 || e.mods.isPopupMenu()) return;
    if (auto* dc = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragStarted = true;
        auto rc = cellRect (pressedSlot - rowOffset * cols()).toNearestInt();
        auto img = createComponentSnapshot (rc).convertedToFormat (juce::Image::ARGB);
        img.multiplyAllAlphas (0.85f);
        dc->startDragging ("riff:" + st.project.riffs[(size_t) pressed].id, this, juce::ScaledImage (img), true,
                           new juce::Point<int> (e.getMouseDownPosition() - rc.getPosition()));
    }
}

void RiffGrid::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int slot = slotAt (e.position);
    if (slot < 0) return;
    const int i = st.project.riffAtSlot (slot);
    if (i < 0)
    {   // a free slot: a new riff, in that slot
        const auto before = st.project.riffs.size();
        if (onCreate) onCreate();
        if (st.project.riffs.size() == before + 1 && st.project.riffSlots().back() != slot)
            if (auto* r = st.project.findRiff (st.selRiff); r != nullptr && r->id == st.project.riffs.back().id)
                { st.project.moveRiff ((int) st.project.riffs.size() - 1, slot); st.changed (R_RIFFS | R_SONG); }
        return;
    }
    // 2.4.4: a riff plays at once (and a double-click on another while it plays switches to that one)
    if (onPlay && ! e.mods.isPopupMenu()) onPlay (st.project.riffs[(size_t) i].id);
}

void RiffGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (maxRowOffset() == 0) { Component::mouseWheelMove (e, w); return; }
    const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX;
    if (d == 0) return;
    const int step = d < 0 ? 1 : -1;
    if (Theme::riffArrows) pageBy (step);
    else { setRowOffset (rowOffset + step); if (onScrolled) onScrolled(); }
}

void RiffGrid::showRiffMenu (int idx)
{
    juce::PopupMenu m;
    m.addItem (1, "Add to end of song");
    m.addItem (2, "Rename...");
    m.addItem (3, "Duplicate");
    const int slot = idx < (int) st.project.riffs.size() ? st.project.riffSlots()[(size_t) idx] : 0;
    m.addItem (5, "Move left", slot > 0);   // one slot along (or drag it to any slot)
    m.addItem (6, "Move right");
    m.addSeparator();
    m.addItem (4, "Delete", st.project.riffs.size() > 1);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, idx] (int r)
    {
        if (idx >= (int) st.project.riffs.size()) return;
        if (r == 5 || r == 6) { st.moveRiff (idx, st.project.riffSlots()[(size_t) idx] + (r == 6 ? 1 : -1)); return; }
        auto& rf = st.project.riffs[(size_t) idx];
        if (r == 1) { st.project.song.push_back ({ rf.id, 1 }); st.changed (R_SONG); }
        else if (r == 2)
        {
            auto* aw = new juce::AlertWindow ("Rename riff", {}, juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", rf.name);
            aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            const auto id = rf.id;
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, id] (int res)
            {
                const auto n = aw->getTextEditorContents ("name").trim();
                if (res == 1 && n.isNotEmpty()) if (auto* x = st.project.findRiff (id)) { x->name = n; st.changed (R_RIFFS | R_SONG | R_EDITOR | R_DRUMS, false); }
            }), true);
        }
        else if (r == 3)
        {
            auto copy = rf; copy.id = newId(); copy.name += " copy"; copy.colour = -1; copy.slot = -1;
            st.history.name ("Duplicate " + rf.name);
            st.project.riffs.insert (st.project.riffs.begin() + idx + 1, copy);
            st.changed (R_RIFFS | R_SONG);
            if (st.selectRiff) st.selectRiff (copy.id);
        }
        else if (r == 4)
        {
            const auto id = rf.id, name = rf.name;
            st.project.riffs.erase (st.project.riffs.begin() + idx);
            st.project.removeFromSongs (id);   // (every version of the song)
            st.changed (R_RIFFS | R_SONG);
            st.sayWithUndo ("Deleted " + name);
            if (st.selRiff == id && st.selectRiff) st.selectRiff (st.project.riffs[(size_t) juce::jmax (0, idx - 1)].id);
        }
    });
}

// ================================================================ RiffProgress
void RiffProgress::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::screen); g.fillRoundedRectangle (r, 4);
    auto tape = r.reduced (6, 5);
    if (Theme::modern()) g.setColour (Theme::rulerBg);
    else g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffdfcf8), 0, tape.getY(), juce::Colour (0xffcfccc4), 0, tape.getBottom(), false));
    g.fillRect (tape);
    const auto& rf = st.riff();
    const int bpb = rf.beatsPerBar, beats = rf.bars * bpb;
    if (prog >= 0)
    {
        g.setColour (Theme::soft() ? (rec ? Theme::rec : Theme::accent).withAlpha (0.12f) : (rec ? Theme::rec : Theme::ok).withAlpha (0.35f));
        g.fillRect (tape.withWidth ((float) (tape.getWidth() * prog)));
    }
    for (int b = 0; b <= beats * 4; ++b)
    {
        const float x = tape.getX() + tape.getWidth() * b / (beats * 4.0f);
        const bool bar = b % (bpb * 4) == 0, beat = b % 4 == 0;
        g.setColour ((Theme::modern() ? Theme::muted : juce::Colour (0xff222222)).withAlpha (bar ? 1.0f : beat ? 0.7f : 0.35f));
        const float h = bar ? tape.getHeight() : beat ? tape.getHeight() * 0.55f : tape.getHeight() * 0.25f;
        g.fillRect (x, tape.getBottom() - h, bar ? 1.5f : 1.0f, h);
        if (bar && b / (bpb * 4) < rf.bars)
        {
            g.setFont (Theme::soft() ? Skin::ui (12.0f, true) : Skin::mono (10.0f));
            g.drawText (juce::String (b / (bpb * 4) + 1), juce::Rectangle<float> (x + 3, tape.getY() + 1, 30, 12), juce::Justification::centredLeft);
        }
    }
    if (prog >= 0)
    {
        const float x = tape.getX() + (float) (tape.getWidth() * prog);
        g.setColour (rec ? Theme::rec : (Theme::modern() ? Theme::accent : juce::Colour (0xff111111)));
        g.fillRect (x - 1, tape.getY() - 2, 2.0f, tape.getHeight() + 4);
    }
    if (st.punch.activeFor (st.selRiff))
    {   // the punch-in range
        const float x0 = tape.getX() + tape.getWidth() * (float) (st.punch.fromBeat / beats);
        const float x1 = tape.getX() + tape.getWidth() * (float) (juce::jmin ((double) beats, st.punch.toBeat) / beats);
        const auto pr = juce::Rectangle<float> (x0, tape.getY(), x1 - x0, tape.getHeight());
        g.setColour (Theme::rec.withAlpha (0.22f)); g.fillRect (pr);
        g.setColour (Theme::rec); g.drawRect (pr, 1.5f);
        g.setFont (Skin::font (10.5f, true));
        if (pr.getWidth() > 46) g.drawText (Theme::label ("PUNCH"), pr.reduced (4, 0), juce::Justification::centredRight);
    }
    if (count)
    {
        g.setColour (Theme::rec);
        g.setFont (Skin::font (13.0f, true));
        g.drawText (Theme::label ("COUNT-IN"), tape, juce::Justification::centred);
    }
    if (! Theme::soft()) { g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawRect (tape, 1.0f); }
}

double RiffProgress::beatAt (float x, bool roundUp) const
{
    const auto& rf = st.riff();
    const int beats = rf.bars * rf.beatsPerBar;
    const auto tape = tapeArea();
    const double b = juce::jlimit (0.0, (double) beats, (double) (x - tape.getX()) / tape.getWidth() * beats);
    return roundUp ? std::ceil (b) : std::floor (b);
}

void RiffProgress::mouseDown (const juce::MouseEvent& e)
{
    if (st.engine.isRecording()) return;
    dragging = false;
    dragStart = beatAt ((float) e.x, false);
}

void RiffProgress::mouseDrag (const juce::MouseEvent& e)
{
    if (st.engine.isRecording() || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    const double here = beatAt ((float) e.x, e.x > e.getMouseDownX());
    st.punch = { st.selRiff, juce::jmin (dragStart, here), juce::jmax (dragStart + (here > dragStart ? 0 : 1), here) };
    if (st.punch.toBeat <= st.punch.fromBeat) st.punch.toBeat = st.punch.fromBeat + 1;
    repaint();
}

void RiffProgress::mouseUp (const juce::MouseEvent&)
{
    if (st.engine.isRecording()) return;
    if (! dragging && st.punch.activeFor (st.selRiff))
    {   // a click clears the punch-in
        st.punch = {};
        st.say ("Punch-in cleared: recording replaces the whole riff again");
    }
    else if (dragging)
    {
        const auto& rf = st.riff();
        auto beatName = [&] (double b) { return juce::String ((int) b / rf.beatsPerBar + 1) + "." + juce::String ((int) b % rf.beatsPerBar + 1); };
        st.say ("Punch-in set: recording replaces beats " + beatName (st.punch.fromBeat) + " to " + beatName (st.punch.toBeat - 1)
                + " only (click the tape to clear it)");
    }
    dragging = false;
    repaint();
}

juce::String RiffProgress::getTooltip()
{
    return st.punch.activeFor (st.selRiff) ? "Recording replaces the red beats only (punch-in). Click to clear, or drag to choose other beats."
                                           : "Drag across the tape to set a punch-in: recording then replaces just those beats of the armed layer";
}
