// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FxEditor.h"
#include "AudioImport.h"
#include "Folders.h"
#include "Lanes.h"
#include "MidiLearn.h"
#include "LayerEdit.h"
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
    // a right-click is for the lane (its menu), not a click on the badge
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) { juce::Button::mouseDown (e); return; }
        if (auto* lane = getParentComponent()) lane->mouseDown (e.getEventRelativeTo (lane));
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Button::mouseUp (e); }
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

// A layer's head, in one line (and the RIFF FX lane's, so its keys stand under the layers'): REC, the icon,
// the name, M and S, FX and PLUGINS, volume, pan and the layer's menu.
struct HeadSlots { juce::Rectangle<int> arm, icon, name, m, s, fx, plugins, vol, pan, more; };
// An FX or PLUGINS key's face sits under its badge, so in a box centred on the lane it hangs lower than M and S:
// lifted by this much, its middle is level with theirs
constexpr int iconKeyLift = 2;
HeadSlots headSlots (int height)
{
    HeadSlots o;
    auto r = juce::Rectangle<int> (0, 0, LanesComponent::mainHeadW, height).reduced (8, 0);
    auto left = [&] (int w, int h) { return r.removeFromLeft (w).withSizeKeepingCentre (w, h); };
    auto right = [&] (int w, int h) { return r.removeFromRight (w).withSizeKeepingCentre (w, h); };
    o.arm = left (48, 28); r.removeFromLeft (10);
    o.icon = left (32, 32); r.removeFromLeft (8);
    o.more = right (18, 24); r.removeFromRight (4);
    // (volume and pan take the row's height: their values show under them, as ValueSlider draws them)
    o.pan = right (42, height - 6); r.removeFromRight (2);
    o.vol = right (52, height - 6); r.removeFromRight (6);
    o.plugins = right (38, 32).translated (0, -iconKeyLift); r.removeFromRight (2);
    o.fx = right (38, 32).translated (0, -iconKeyLift); r.removeFromRight (6);
    o.s = right (24, 24); r.removeFromRight (4);
    o.m = right (24, 24); r.removeFromRight (8);
    o.name = r.withSizeKeepingCentre (r.getWidth(), 24);
    return o;
}

// A layer's pan: a knob, with what it is and its value under it ("PAN C", "PAN L30", "PAN R45")
struct PanKnob : juce::Slider
{
    void paint (juce::Graphics& g) override
    {
        const bool value = getHeight() >= 36;   // (room under the knob)
        const auto knob = juce::Rectangle<int> (26, 26).withCentre ({ getWidth() / 2, getHeight() / 2 - (value ? 5 : 0) });
        const auto angles = getRotaryParameters();
        getLookAndFeel().drawRotarySlider (g, knob.getX(), knob.getY(), knob.getWidth(), knob.getHeight(), (float) valueToProportionOfLength (getValue()),
                                           angles.startAngleRadians, angles.endAngleRadians, *this);
        if (! value) return;
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.setColour (Theme::muted.withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (ValueSlider::panLabel (getValue()), getLocalBounds().removeFromBottom (11), juce::Justification::centred, 1, 0.8f);
    }
    void valueChanged() override { juce::Slider::valueChanged(); repaint(); }
};

struct RowBase : juce::Component, juce::SettableTooltipClient
{
    RowBase (AppState& s) : st (s) {}
    LanesComponent* lanes = nullptr;   // (set as it's added)
    int hw() const { return lanes != nullptr ? lanes->headW : LanesComponent::mainHeadW; }
    void paint (juce::Graphics& g) override
    {
        juce::Graphics::ScopedSaveState keep (g);
        if (Theme::soft())
        {
            g.setColour (Theme::line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
            g.setColour (accent.isOpaque() ? accent : Theme::line2);
            g.fillRoundedRectangle (barX, (float) getHeight() * 0.5f - 14.0f, 4.0f, 28.0f, 2.0f);
            if (sign.isNotEmpty())   // the drums' and bass's instrument, where layers have theirs
                LayerIcons::draw (g, headSlots (getHeight()).icon.toFloat().reduced (3), sign, Theme::muted, Theme::panel.withAlpha (1.0f));
            const auto area = bodyArea();
            g.reduceClipRegion (realBody());   // (zoomed: the riff runs past the lane both ways)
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
            paintOpen (g);
            return;
        }
        auto head = getLocalBounds().removeFromLeft (hw());
        g.setColour (Theme::panel); g.fillRect (head);
        g.setColour (Theme::line);
        g.fillRect (head.getRight() - 1, 0, 1, getHeight());
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (accent.isOpaque()) { g.setColour (accent); g.fillRect (0, 0, 3, getHeight() - 1); }
        if (sign.isNotEmpty()) LayerIcons::draw (g, headSlots (getHeight()).icon.toFloat().reduced (3), sign, Theme::muted, Theme::panel.withAlpha (1.0f));
        auto body = bodyArea();
        g.reduceClipRegion (realBody());
        if (tint.getAlpha() > 0) { g.setColour (tint); g.fillRect (realBody()); }
        drawBeatGrid (g, body, st.riff().bars, st.riff().beatsPerBar);
        paintBody (g, body);
        paintOpen (g);
    }
    // A lane whose drawer is open is lit a little: a line in its colour along the top, its head tinted
    void paintOpen (juce::Graphics& g)
    {
        if (! open) return;
        const auto c = accent.isOpaque() ? accent : Theme::accent;
        const auto head = getLocalBounds().removeFromLeft (hw()).toFloat();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.2f), head.getX(), 0, c.withAlpha (0.0f), head.getRight(), 0, false));
        g.fillRect (head);
        g.setColour (c.withAlpha (0.07f)); g.fillRect (bodyArea());
        g.setColour (c.withAlpha (0.85f)); g.fillRect (0, 0, getWidth(), 2);
    }
    // The lane as shown, and (2.4.5, zoomed in the editor) the whole riff's lane, which may run past it both ways:
    // everything is drawn and placed on bodyArea(), and clipped to realBody()
    juce::Rectangle<int> realBody() const { return getLocalBounds().withTrimmedLeft (hw()).withTrimmedBottom (1); }
    juce::Rectangle<int> bodyArea() const { return lanes != nullptr ? lanes->virtualBody (realBody()) : realBody(); }
    virtual void paintBody (juce::Graphics&, juce::Rectangle<int>) {}
    virtual bool hasClip() const { return false; }   // something to show on the lane
    AppState& st; juce::Colour accent { 0x00000000 }, tint { 0x00000000 };
    juce::String sign;   // the icon of a lane that isn't a layer (drums, bass)
    bool open = false;   // its drawer is open (FX or PLUGINS)
    float barX = 36.0f;  // Bloom in the Window: where its colour bar stands
};

// 2.4.6: the filter envelopes' right-click menu (a layer's, RIFF FX's and MASTER FX's)
namespace FilterPresets
{
    enum { openOver = 1, closeOver, riser, dropIn, reset, hide, deletePoint, typeBase = 20, resBase = 40 };
    void fill (juce::PopupMenu& m, juce::PopupMenu& type, juce::PopupMenu& res, const FilterEnv& f, bool onPoint)
    {
        const auto names = FilterEnv::typeNames();
        for (int i = 0; i < names.size(); ++i) type.addItem (typeBase + i, names[i], true, f.type == i);
        for (int i = 0; i <= 4; ++i) res.addItem (resBase + i, juce::String (i * 25) + "%" + (i == 0 ? TRANS ("  (smooth)") : i == 4 ? TRANS ("  (it sings)") : juce::String()), true, juce::roundToInt (f.resonance * 4) == i);
        m.addSubMenu (TRANS ("Filter"), type);
        m.addSubMenu (TRANS ("Resonance"), res);
        m.addSeparator();
        m.addItem (openOver, TRANS ("Open over the riff"));
        m.addItem (closeOver, TRANS ("Close over the riff"));
        m.addItem (riser, TRANS ("Riser into the next riff (opens over the last bar)"));
        m.addItem (dropIn, TRANS ("Drop in (closed for the first bar, then open)"));
        m.addSeparator();
        m.addItem (deletePoint, TRANS ("Delete this point"), onPoint);
        m.addItem (reset, TRANS ("Remove the filter envelope"), f.active());
    }
    void apply (int r, FilterEnv& f, const Riff& riff)
    {
        const double total = juce::jmax (1, riff.bars * riff.beatsPerBar), bar = juce::jmax (1, riff.beatsPerBar);
        if (r >= typeBase && r < typeBase + FilterEnv::numTypes) { f.type = r - typeBase; if (! f.active()) { f.env.add (0.0, 0.3f); f.env.add (total, 1.0f); } return; }
        if (r >= resBase && r <= resBase + 4) { f.resonance = (float) (r - resBase) * 0.25f; return; }
        if (r == reset) { f.env.points.clear(); return; }
        if (r == openOver || r == closeOver || r == riser || r == dropIn) f.env.points.clear();
        if (r == openOver) { f.env.add (0.0, 0.1f); f.env.add (total, 1.0f); }
        else if (r == closeOver) { f.env.add (0.0, 1.0f); f.env.add (total, 0.1f); }
        else if (r == riser) { f.env.add (0.0, 0.15f); f.env.add (juce::jmax (0.0, total - bar), 0.15f); f.env.add (total, 1.0f); }
        else if (r == dropIn) { f.env.add (0.0, 0.15f); f.env.add (juce::jmin (total, bar) - 0.0625, 0.15f); f.env.add (juce::jmin (total, bar), 1.0f); }
    }
}
std::unique_ptr<juce::Component> makeFilterRow (AppState&, LanesComponent&, bool master);

juce::String slotShort (const juce::String& id)
{
    return id == "mod" ? juce::String ("MOD") : id == "comp" ? juce::String ("COMP") : FxStrip::slotName (id).toUpperCase();
}

// FX and PLUGINS on a lane: a small dark key with a sign, and a badge in the lane's colour with how many are on.
// Yellow while its drawer is open.
struct IconKey : juce::Button
{
    enum class Glyph { fx, plug, env };
    explicit IconKey (Glyph g) : juce::Button (g == Glyph::fx ? "FX" : g == Glyph::plug ? "PLUGINS" : "VOL"), glyph (g) {}
    Glyph glyph;
    int count = 0;
    juce::Colour badge;
    bool open = false, riffLamp = false, masterRing = false;
    std::function<bool()> lit;   // (env: the layer has an envelope, so its line is drawn in the layer's colour)
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        if (glyph == Glyph::env) open = getToggleState();   // (yellow while it's shown on the lane)
        const auto r = getLocalBounds().toFloat().withTrimmedTop (5.0f).withTrimmedRight (5.0f).reduced (2.0f);
        const float rad = 4.5f;
        g.setColour (juce::Colour (0xff0c0908)); g.fillRoundedRectangle (r.expanded (1.5f), rad + 1.5f);
        if (open) g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffffbc0), 0, r.getY(), juce::Colour (0xffc4ab00), 0, r.getBottom(), false));
        else g.setGradientFill (juce::ColourGradient (juce::Colour (over ? 0xff6e665f : 0xff5a524c), 0, r.getY(), juce::Colour (0xff221d1a), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, rad, 1.0f);
        const auto ink = open ? juce::Colour (0xff241f02) : juce::Colour (0xfff4eee2);
        g.setColour (ink);
        if (glyph == Glyph::fx)
        {
            g.setFont (juce::FontOptions ("Georgia", 15.0f, juce::Font::bold | juce::Font::italic));
            g.drawText ("fx", r.translated (0, -1.0f), juce::Justification::centred);
        }
        else if (glyph == Glyph::env)
        {   // 2.4.5: a volume envelope: a line through four points that dips and rises (Marcus: an icon instead of VOL)
            const auto c = r.getCentre();
            const juce::Point<float> pts[] { { c.x - 9.0f, c.y - 2.5f }, { c.x - 3.0f, c.y + 4.5f }, { c.x + 3.0f, c.y + 1.0f }, { c.x + 9.0f, c.y - 5.0f } };
            const bool on = ! open && lit && lit();
            const auto line = on ? (badge.getPerceivedBrightness() < 0.55f ? badge.brighter (0.7f) : badge) : ink;   // (a dark layer colour, lifted to show on the dark key)
            juce::Path p;
            p.startNewSubPath (pts[0]);
            for (int i = 1; i < 4; ++i) p.lineTo (pts[i]);
            if (on) { g.setColour (line.withAlpha (0.35f)); g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (line);
            g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (auto& q : pts)
            {
                g.setColour (open ? juce::Colour (0xfffff3a0) : juce::Colour (0xff221d1a)); g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (q));
                g.setColour (line); g.drawEllipse (juce::Rectangle<float> (4.2f, 4.2f).withCentre (q), 1.3f);
            }
        }
        else
        {   // a plug
            const auto c = r.getCentre();
            juce::Path p;
            p.startNewSubPath (c.x - 2.5f, c.y - 7.0f); p.lineTo (c.x - 2.5f, c.y - 3.5f);
            p.startNewSubPath (c.x + 2.5f, c.y - 7.0f); p.lineTo (c.x + 2.5f, c.y - 3.5f);
            p.addRoundedRectangle (c.x - 5.0f, c.y - 3.5f, 10.0f, 6.5f, 2.5f);
            p.startNewSubPath (c.x, c.y + 3.0f); p.lineTo (c.x, c.y + 7.0f);
            g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (riffLamp)
        {   // RIFF FX is on this layer too (cyan, as in 2.4.4)
            const auto dot = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getX() + 5.0f, r.getBottom() - 5.0f });
            g.setColour (Theme::layerFx.withAlpha (0.35f)); g.fillEllipse (dot.expanded (2.0f));
            g.setColour (Theme::layerFx); g.fillEllipse (dot);
        }
        if (masterRing && Theme::fx4allOn)
        {   // MASTER FX is on too
            g.setColour (Theme::fx4all); g.drawRoundedRectangle (r.expanded (1.0f), rad + 1.0f, 2.0f);
        }
        if (count > 0)
        {
            const auto b = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ (float) getWidth() - 8.5f, 8.5f });
            g.setColour (Theme::panel); g.fillEllipse (b.expanded (1.5f));
            g.setColour (badge); g.fillEllipse (b);
            g.setColour (Theme::textOn (badge));
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (juce::String (count), b, juce::Justification::centred);
        }
    }
};

// A lane's menu: three dots (the same menu as a right-click)
struct MoreKey : juce::Button
{
    MoreKey() : juce::Button ("More") {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        g.setColour (over ? Theme::text : Theme::muted);
        for (int i = -1; i <= 1; ++i) g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre ({ c.x + (float) i * 5.0f, c.y }));
    }
};

static_assert (AppState::laneDrums == LayerDrawer::drums && AppState::laneBass == LayerDrawer::bass);

// A lane's menu items for its FX and plugins alone (no recording, no notes): copy them, paste all of them or one
// of the two. lane: a layer, LayerDrawer::drums or ::bass. Their ids are 9 to 12 (fxItemChosen).
void addFxItems (AppState& st, juce::PopupMenu& m, int lane)
{
    const auto& c = st.fxClipboard;
    juce::StringArray plugNames;
    for (auto& ps : c.plugins) plugNames.add (ps.name + (ps.bypassed ? " (off)" : ""));
    juce::PopupMenu paste;
    paste.addItem (10, "FX and plugins");
    paste.addItem (11, "FX only  (" + (c.fxOff ? juce::String ("switched off") : c.fx.active() ? c.fx.summary() : juce::String ("none")) + ")");
    paste.addItem (12, "Plugins only  (" + (plugNames.isEmpty() ? juce::String ("none") : plugNames.joinIntoString (", ")) + ")");
    m.addItem (9, "Copy FX and plugins", st.laneHasFx (lane));
    m.addSubMenu (c.full ? "Paste FX and plugins here  (" + c.label + ")" : juce::String ("Paste FX and plugins here"), paste, c.full);
}

bool fxItemChosen (AppState& st, int lane, int item)
{
    if (item == 9) st.copyLaneFx (lane);
    else if (item >= 10 && item <= 12) st.pasteLaneFx (lane, item != 12, item != 11);
    else return false;
    return true;
}

// The Virtual Drummer's or Bassist's lane menu (its three dots, or a right-click on its head)
void showVirtualLaneMenu (AppState& st, juce::Component& row, int lane)
{
    juce::PopupMenu m;
    m.addSectionHeader (lane == LayerDrawer::drums ? "Virtual Drummer" : "Virtual Bassist");
    addFxItems (st, m, lane);
    m.addSeparator();
    m.addItem (1, lane == LayerDrawer::drums ? "Open the Virtual Drummer" : "Open the Virtual Bassist");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&row).withMousePosition(), [&st, lane] (int r)
    {
        if (r == 1) { if (st.showTab) st.showTab (lane == LayerDrawer::drums ? "VIRTUAL DRUMMER" : "VIRTUAL BASSIST"); }
        else fxItemChosen (st, lane, r);
    });
}

// FX and PLUGINS on the Virtual Drummer's or Bassist's lane (lane: LayerDrawer::drums or ::bass)
void setUpLaneKeys (AppState& st, LanesComponent& owner, int lane, IconKey& fx, IconKey& plugins, juce::Colour colour)
{
    const auto& r = st.riff();
    const bool drums = lane == LayerDrawer::drums;
    const auto& strip = drums ? r.drumFx : r.bassFx;
    const bool off = drums ? r.drumFxOff : r.bassFxOff;
    const auto& list = drums ? r.drumPlugins : r.bassPlugins;
    const juce::String who = drums ? "the drums" : "the bass";
    fx.count = strip.numOn();
    fx.badge = off ? Theme::muted : colour;
    fx.open = owner.isDrawerOpen (LayerDrawer::Kind::fx, lane);
    fx.riffLamp = (r.fx.active() || LayerDrawer::pluginsOn (r.fxPlugins) > 0) && ! r.fxOff && ! r.fxMute && (drums ? r.fxDrums : r.fxBass);   // RIFF FX on them too
    fx.masterRing = true;
    fx.setTooltip (off ? "FX on " + who + ": off (click to open or close its drawer)" : strip.active() ? "FX on " + who + ": " + strip.summary() + " (click to open or close its drawer)"
                                                                     : "FX on " + who + ": none yet (click to add some)");
    fx.onClick = [&owner, lane] { owner.toggleDrawer (LayerDrawer::Kind::fx, lane); };
    juce::StringArray names;
    for (auto& p : list) names.add (p.name + (p.bypassed ? " (off)" : ""));
    plugins.count = LayerDrawer::pluginsOn (list);
    plugins.badge = colour;
    plugins.open = owner.isDrawerOpen (LayerDrawer::Kind::plugins, lane);
    plugins.setTooltip (names.isEmpty() ? "Plugins on " + who + ": none yet (click to add some)" : "Plugins on " + who + ": " + names.joinIntoString (", ") + " (click to open or close its drawer)");
    plugins.onClick = [&owner, lane] { owner.toggleDrawer (LayerDrawer::Kind::plugins, lane); };
}

// the drum and bass lanes' heads, like a layer's: the spark where layers have REC, the name with the style under it,
// M and S, FX and PLUGINS, the volume
void layOutVirtualHead (juce::Component& row, juce::Component& badge, juce::Component& name, juce::Component& style, juce::Component& m, juce::Component& s,
                        juce::Component& fx, juce::Component& plugins, juce::Component& vol, juce::Component& more)
{
    const auto o = headSlots (row.getHeight());
    badge.setBounds (o.arm.withSizeKeepingCentre (28, 28));
    auto nm = o.name.withSizeKeepingCentre (o.name.getWidth(), 34);
    name.setBounds (nm.removeFromTop (18));
    style.setBounds (nm);
    m.setBounds (o.m); s.setBounds (o.s);
    fx.setBounds (o.fx); plugins.setBounds (o.plugins);
    vol.setBounds (o.vol); more.setBounds (o.more);
}

struct DrumRow : RowBase
{
    DrumRow (AppState& s, LanesComponent& o) : RowBase (s), owner (o)
    {
        sign = "drums";
        barX = 57.0f;
        name.setText ("Drums", juce::dontSendNotification);
        for (auto* l : { &name, &styleLbl }) l->setInterceptsMouseClicks (false, false);   // (a right-click on them is the lane's: its menu)
        name.setFont (juce::FontOptions (14.0f, Theme::soft() ? juce::Font::plain : juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::soft() ? Theme::text : Theme::muted);
        miniButton (m, "M", "Mute drums"); miniButton (so, "S", "Solo drums");
        for (auto* b : { &m, &so }) b->getProperties().set ("round", true);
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
        MidiLearn::get().add (vol, "drums.vol", "Drum volume");
        styleLbl.setText (st.riff().drums.style, juce::dontSendNotification);   // (the lane is only there while the drummer is on)
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (10.5f));
        styleLbl.setBorderSize ({ 0, 4, 0, 0 });
        name.setBorderSize ({ 0, 4, 0, 0 });
        badge.spark = Theme::accent;
        badge.setTitle ("Virtual Drummer");
        badge.setTooltip ("Played by the Virtual Drummer, not recorded. Click to open it (switch it off there).");
        badge.onClick = [this] { if (st.showTab) st.showTab ("VIRTUAL DRUMMER"); };
        open = owner.isDrawerOpen (LayerDrawer::Kind::fx, LayerDrawer::drums) || owner.isDrawerOpen (LayerDrawer::Kind::plugins, LayerDrawer::drums);
        setUpLaneKeys (st, owner, LayerDrawer::drums, fx, plugins, Theme::accent);
        more.setTooltip ("The drums: copy or paste their FX and plugins...");
        more.onClick = [this] { showVirtualLaneMenu (st, *this, LayerDrawer::drums); };
        for (auto* c : std::initializer_list<juce::Component*> { &badge, &name, &m, &so, &fx, &plugins, &vol, &styleLbl, &more }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Drummer");
    }
    void resized() override
    {
        layOutVirtualHead (*this, badge, name, styleLbl, m, so, fx, plugins, vol, more);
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
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) showVirtualLaneMenu (st, *this, LayerDrawer::drums);
        else if (e.x > hw() && st.showTab) st.showTab ("VIRTUAL DRUMMER");
    }
    LanesComponent& owner;
    VirtualBadge badge; juce::Label name, styleLbl; juce::TextButton m, so; ValueSlider vol; MoreKey more;
    IconKey fx { IconKey::Glyph::fx }, plugins { IconKey::Glyph::plug };
};

// The Virtual Bassist's lane: its notes, higher notes drawn higher.
struct BassRow : RowBase
{
    BassRow (AppState& s, LanesComponent& o) : RowBase (s), owner (o)
    {
        sign = "bass";
        barX = 57.0f;
        name.setText ("Bass", juce::dontSendNotification);
        for (auto* l : { &name, &styleLbl }) l->setInterceptsMouseClicks (false, false);   // (a right-click on them is the lane's: its menu)
        name.setFont (juce::FontOptions (14.0f, Theme::soft() ? juce::Font::plain : juce::Font::bold));
        name.setColour (juce::Label::textColourId, Theme::soft() ? Theme::text : Theme::muted);
        miniButton (m, "M", "Mute bass"); miniButton (so, "S", "Solo bass");
        for (auto* b : { &m, &so }) b->getProperties().set ("round", true);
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
        MidiLearn::get().add (vol, "bass.vol", "Bass volume");
        const auto& b = st.riff().bass;
        styleLbl.setText (b.style.isNotEmpty() ? b.style : juce::String ("on"), juce::dontSendNotification);   // (only there while the bassist is on)
        styleLbl.setColour (juce::Label::textColourId, Theme::muted);
        styleLbl.setFont (juce::FontOptions (10.5f));
        styleLbl.setBorderSize ({ 0, 4, 0, 0 });
        name.setBorderSize ({ 0, 4, 0, 0 });
        badge.spark = Theme::soft() ? Theme::trackColour (6) : juce::Colour (0xff4fc3f7);   // (its notes' colour)
        badge.setTitle ("Virtual Bassist");
        badge.setTooltip ("Played by the Virtual Bassist, not recorded. Click to open it (switch it off there).");
        badge.onClick = [this] { if (st.showTab) st.showTab ("VIRTUAL BASSIST"); };
        open = owner.isDrawerOpen (LayerDrawer::Kind::fx, LayerDrawer::bass) || owner.isDrawerOpen (LayerDrawer::Kind::plugins, LayerDrawer::bass);
        setUpLaneKeys (st, owner, LayerDrawer::bass, fx, plugins, badge.spark);
        more.setTooltip ("The bass: copy or paste its FX and plugins...");
        more.onClick = [this] { showVirtualLaneMenu (st, *this, LayerDrawer::bass); };
        for (auto* c : std::initializer_list<juce::Component*> { &badge, &name, &m, &so, &fx, &plugins, &vol, &styleLbl, &more }) addAndMakeVisible (c);
        setTooltip ("Click the lane to open the Virtual Bassist");
    }
    void resized() override
    {
        layOutVirtualHead (*this, badge, name, styleLbl, m, so, fx, plugins, vol, more);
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
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) showVirtualLaneMenu (st, *this, LayerDrawer::bass);
        else if (e.x > hw() && st.showTab) st.showTab ("VIRTUAL BASSIST");
    }
    LanesComponent& owner;
    VirtualBadge badge; juce::Label name, styleLbl; juce::TextButton m, so; ValueSlider vol; MoreKey more;
    IconKey fx { IconKey::Glyph::fx }, plugins { IconKey::Glyph::plug };
};

struct TrackRow : RowBase
{
    TrackRow (AppState& s, LanesComponent& o, int i) : RowBase (s), owner (o), index (i)
    {
        const auto layerName = st.riff().layerName (i);
        const auto& mx = st.riff().mix[(size_t) i];          // this riff's volume, pan, mute and solo
        accent = Theme::trackColour (i);
        takeId = st.riff().takes[(size_t) i];
        if (st.records (i)) tint = Theme::rec.withAlpha (0.05f);
        barX = 57.0f;
        open = owner.isDrawerOpen (LayerDrawer::Kind::fx, i) || owner.isDrawerOpen (LayerDrawer::Kind::plugins, i);
        // 2.4.6: up to three layers record at once, each from an input of its own: a click arms one more, and with
        // more than one armed each REC key says which input its layer records from
        arm.setTooltip (TRANS ("Arm this layer for recording (or press 1-9). Click again to disarm it. Up to 3 layers record at once, each from an input of its own and through an AMP RACK of its own. To choose its input, click the layer's icon: until then it has INPUT's"));
        arm.setToggleState (st.records (i), juce::dontSendNotification);
        if (st.records (i) && showsInput())
        {
            const int in = st.inputOf (i);
            arm.setButtonText (in < 0 ? juce::String ("1+2") : "IN " + juce::String (in + 1));
        }
        arm.onClick = [this] { st.armClicked (index); };   // (click again to disarm)
        {
            // long names ("Rhythm Take 2") get smaller to fit the box rather than being cut off
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (14.0f, juce::Font::bold), layerName);
            const float size = juce::jlimit (10.5f, 14.0f, 14.0f * 78.0f / juce::jmax (1.0f, w));
            name.setFont (Theme::soft() ? Skin::ui (size, true) : juce::Font (juce::FontOptions (size, juce::Font::bold)));
        }
        icon.set (LayerIcons::shown (mx.icon, layerName));
        icon.setTooltip (LayerIcons::label (LayerIcons::shown (mx.icon, layerName)) + ": " + TRANS ("click to choose another icon for this layer, or the input it records from"));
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
        setTooltip (rowTip());
        name.onFocusLost = name.onReturnKey = [this] { auto& r = st.riff(); if (index < r.numLayers()) r.names[(size_t) index] = name.getText(); st.changed (0, false); };
        miniButton (m, "M", "Mute"); miniButton (so, "S", "Solo");
        for (auto* b : { &m, &so }) b->getProperties().set ("round", true);
        m.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        m.setToggleState (mx.mute, juce::dontSendNotification);
        so.setToggleState (mx.solo, juce::dontSendNotification);
        m.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.mute = ! x.mute; st.changed (R_EDITOR); };
        so.onClick = [this] { auto& x = st.riff().mix[(size_t) index]; x.solo = ! x.solo; st.changed (R_EDITOR); };
        // FX and PLUGINS: each opens a drawer under the lane; the badge says how many are on
        fx.count = mx.fx.numOn();
        fx.badge = mx.fxOff ? Theme::muted : accent;
        fx.open = owner.isDrawerOpen (LayerDrawer::Kind::fx, i);
        fx.riffLamp = (st.riff().fx.active() || LayerDrawer::pluginsOn (st.riff().fxPlugins) > 0) && ! st.riff().fxOff;   // RIFF FX covers this layer too
        fx.masterRing = true;
        fx.setTooltip (mx.fxOff ? "Layer FX: off (click to open or close its drawer)" : mx.fx.active() ? "Layer FX: " + mx.fx.summary() + " (click to open or close its drawer)" : juce::String ("Layer FX: none yet (click to add some)"));
        fx.onClick = [this] { owner.toggleDrawer (LayerDrawer::Kind::fx, index); };
        {
            juce::StringArray names;
            for (auto& p : mx.plugins) names.add (p.name + (p.bypassed ? " (off)" : ""));
            plugins.count = LayerDrawer::pluginsOn (mx);
            plugins.badge = accent;
            plugins.open = owner.isDrawerOpen (LayerDrawer::Kind::plugins, i);
            plugins.setTooltip (names.isEmpty() ? juce::String ("Plugins on this layer: none yet (click to add some)") : "Plugins on this layer: " + names.joinIntoString (", ") + " (click to open or close its drawer)");
            plugins.onClick = [this] { owner.toggleDrawer (LayerDrawer::Kind::plugins, index); };
        }
        vol.setSliderStyle (juce::Slider::LinearHorizontal);
        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.getProperties().set ("knob", "black");
        for (auto* sl : std::initializer_list<juce::Slider*> { &vol, &pan }) sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        vol.setRange (0, 1.2, 0.01); vol.setValue (mx.volume, juce::dontSendNotification); vol.setDoubleClickReturnValue (true, 0.8); vol.setTooltip ("Volume in this riff (double-click for the default)");
        pan.setRange (-1, 1, 0.05); pan.setValue (mx.pan, juce::dontSendNotification); pan.setDoubleClickReturnValue (true, 0); pan.setTooltip ("Pan in this riff (double-click to centre)");
        vol.onValueChange = [this] { st.riff().mix[(size_t) index].volume = (float) vol.getValue(); st.changed (0); };
        pan.onValueChange = [this] { st.riff().mix[(size_t) index].pan = (float) pan.getValue(); st.changed (0); };
        more.setTooltip ("This layer: copy, paste, comp, import, icon, delete...");
        more.onClick = [this] { showLayerMenu(); };
        // 2.4.5: MIDI learn, by the layer's number (so it follows the layer in every riff)
        MidiLearn::get().add (vol, "layer" + juce::String (index + 1) + ".vol", "Volume of layer " + juce::String (index + 1));
        MidiLearn::get().add (pan, "layer" + juce::String (index + 1) + ".pan", "Pan of layer " + juce::String (index + 1));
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
        clear.setButtonText ("Clear"); clear.getProperties().set ("ghost", true);
        clear.setTooltip ("Delete this take");
        clear.onClick = [this]
        {
            auto& r = st.riff();
            r.takes[(size_t) index] = {};
            st.changed (R_EDITOR | R_RIFFS);
            st.sayWithUndo ("Cleared " + r.layerName (index));
        };
        for (auto* c : std::initializer_list<juce::Component*> { &arm, &icon, &name, &m, &so, &fx, &plugins, &vol, &pan, &more }) addAndMakeVisible (c);
        addChildComponent (clear);
        // 2.4.5: VOL opens the layer's volume envelope on its lane
        envBtn.setTooltip ("Volume envelope: click the lane to add points, drag them, double-click one to delete it, right-click for Silence, fades and Reset");
        envBtn.badge = Theme::trackColour (index);
        envBtn.lit = [this] { return index < (int) st.riff().mix.size() && st.riff().mix[(size_t) index].env.active(); };
        envBtn.setClickingTogglesState (true);
        envBtn.setToggleState (envOpen(), juce::dontSendNotification);
        envBtn.onClick = [this] { if (envBtn.getToggleState()) owner.envShown.insert (index); else owner.envShown.erase (index); repaint(); };
        addChildComponent (envBtn);
        envBtn.setVisible (owner.editor && takeId.isNotEmpty());   // (on the main screen: right-click the layer, Volume envelope)
        if (owner.editor)
        {   // 2.4.5: the LAYER EDITOR's lanes: name, M, S, FX, PLUGINS and VOL (the layer's menu: a right-click)
            for (auto* c : std::initializer_list<juce::Component*> { &arm, &icon, &vol, &pan, &more, &comp }) c->setVisible (false);
            barX = 36.0f;
            envBtn.setTooltip ("Volume envelope: show it on this layer's lane (lit in the layer's colour when it has one). On the lane: click to add points, drag them, double-click one to delete it, right-click for Silence, fades and Reset");
        }
        dim = mx.mute || (st.riff().anySolo() && ! mx.solo);   // (as the engine hears it)
        setWantsKeyboardFocus (true);   // (its keys go on up to the main window's shortcuts)
    }
    void resized() override
    {
        if (owner.editor)
        {   // 2.4.5, the LAYER EDITOR: the name, with M, S, FX, PLUGINS and VOL under it
            auto r = getLocalBounds().removeFromLeft (hw()).withTrimmedLeft (46).withTrimmedRight (4);
            r = r.withSizeKeepingCentre (r.getWidth(), 62);
            name.setBounds (r.removeFromTop (26).withTrimmedRight (8));
            r.removeFromTop (4);
            m.setBounds (r.removeFromLeft (24).withSizeKeepingCentre (24, 24)); r.removeFromLeft (4);
            so.setBounds (r.removeFromLeft (24).withSizeKeepingCentre (24, 24)); r.removeFromLeft (6);
            fx.setBounds (r.removeFromLeft (38).translated (0, -iconKeyLift)); r.removeFromLeft (2);
            plugins.setBounds (r.removeFromLeft (38).translated (0, -iconKeyLift)); r.removeFromLeft (6);
            envBtn.setBounds (r.removeFromLeft (38).translated (0, -iconKeyLift));
            clear.setBounds (getWidth() - 70, 6, 60, 22);
            return;
        }
        const auto o = headSlots (getHeight());
        arm.setBounds (o.arm); icon.setBounds (o.icon); name.setBounds (o.name.expanded (0, 2));
        m.setBounds (o.m); so.setBounds (o.s); fx.setBounds (o.fx); plugins.setBounds (o.plugins);
        vol.setBounds (o.vol); pan.setBounds (o.pan); more.setBounds (o.more);
        clear.setBounds (getWidth() - 70, 6, 60, 22);
        envBtn.setBounds (hw() + 6, 6, 40, 20);
        comp.setBounds (getWidth() - 140, 6, 62, 22);
    }
    void mouseEnter (const juce::MouseEvent&) override { clear.setVisible (takeId.isNotEmpty()); }
    void paint (juce::Graphics& g) override
    {
        RowBase::paint (g);
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (realBody());
        paintSelection (g);
        if (owner.editor && hasClip()) paintFades (g);
        if (hasClip()) paintEnvelope (g);
    }
    bool onEnvelope (const juce::MouseEvent& e) const { return e.eventComponent == this && envOpen() && hasClip() && realBody().contains (e.getPosition()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        fadeDrag = 0;
        if (const int h = fadeHandleAt (e); h != 0)
        {   // 2.4.6: FADES: drag a handle at the top corner of the take (right-click: the shape)
            if (e.mods.isPopupMenu()) { showFadeMenu (h); return; }
            fadeDrag = h;
            return;
        }
        if (onEnvelope (e))
        {
            if (e.mods.isPopupMenu()) { showEnvMenu (e); return; }
            dragging = pointNear (e.position);
            if (dragging < 0)
            {   // a new point on the line where you clicked (or where you clicked, if the line's elsewhere)
                const double b = beatAt ((float) e.x, ! e.mods.isShiftDown());
                env().add (b, gainAt ((float) e.y));
                const auto& pts = env().points;
                for (int i = 0; i < (int) pts.size(); ++i) if (std::abs (pts[(size_t) i].beat - b) < 1.0e-6) dragging = i;
            }
            repaint();
            return;
        }
        const bool onBody = e.eventComponent == this && realBody().contains (e.getPosition());
        if (e.mods.isPopupMenu())
        {
            const double b = beatAt ((float) e.x, ! e.mods.isShiftDown());
            if (onBody && owner.editor && owner.hasSelection() && owner.sel.layer == index && b >= owner.sel.from - 1.0e-9 && b <= owner.sel.to + 1.0e-9) showEditMenu();
            else showLayerMenu (onBody && owner.editor ? b : -1.0);
            return;
        }
        // 2.4.5 Beta 2 (Marcus): parts of layers are only edited in the LAYER EDITOR, so a stray click on the
        // main screen never changes a take. There, right-click a layer: Edit in the layer editor...
        if (onBody && owner.editor)
        {   // 2.4.5: drag across the lane to select part of the layer (snapped to 16ths of a beat; Shift: anywhere).
            // The lane takes the keyboard (out of the name box, say), so Ctrl+C, Ctrl+X, Ctrl+V and Delete reach the editing.
            grabKeyboardFocus();
            selecting = true;
            selAnchor = beatAt ((float) e.x, ! e.mods.isShiftDown());
            owner.select (index, selAnchor, selAnchor);
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (fadeDrag != 0)
        {
            auto& mx = st.riff().mix[(size_t) index];
            const double b = beatAt ((float) e.x, ! e.mods.isShiftDown());
            if (fadeDrag == 1) mx.fadeIn = (float) juce::jlimit (0.0, totalBeats() - mx.fadeOut, b);
            else mx.fadeOut = (float) juce::jlimit (0.0, totalBeats() - mx.fadeIn, totalBeats() - b);
            setTooltip ((fadeDrag == 1 ? TRANS ("Fade in") : TRANS ("Fade out")) + ": " + juce::String (fadeDrag == 1 ? mx.fadeIn : mx.fadeOut, 2) + " " + TRANS ("beats"));
            repaint();
            return;
        }
        if (selecting && e.eventComponent == this)
        {
            const double b = beatAt ((float) e.x, ! e.mods.isShiftDown());
            owner.select (index, selAnchor, b);
            setTooltip (LanesComponent::beatText (st.riff(), owner.sel.from) + " to " + LanesComponent::beatText (st.riff(), owner.sel.to));
            return;
        }
        if (dragging < 0 || e.eventComponent != this) return;
        auto& pts = env().points;
        if (dragging >= (int) pts.size()) { dragging = -1; return; }
        const double lo = dragging > 0 ? pts[(size_t) dragging - 1].beat : 0.0, hi = dragging + 1 < (int) pts.size() ? pts[(size_t) dragging + 1].beat : totalBeats();
        pts[(size_t) dragging].beat = juce::jlimit (lo, hi, beatAt ((float) e.x, ! e.mods.isShiftDown()));
        pts[(size_t) dragging].gain = gainAt ((float) e.y);
        if (filterMode())
        {
            const float hz = FilterEnv::frequency (st.riff().mix[(size_t) index].filter.type, pts[(size_t) dragging].gain);
            setTooltip (hz >= 1000 ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz");
        }
        else setTooltip (juce::String (juce::roundToInt (pts[(size_t) dragging].gain * 100.0f)) + "%");
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (fadeDrag != 0) { fadeDrag = 0; setTooltip (rowTip()); envChanged ("Fades of"); return; }
        if (selecting) { selecting = false; setTooltip (rowTip()); return; }
        if (dragging < 0 || e.eventComponent != this) return;
        dragging = -1;
        setTooltip (rowTip());
        envChanged (envName());
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! onEnvelope (e))
        {   // 2.4.5: double-click the lane: select that bar
            if (! owner.editor || e.eventComponent != this || ! realBody().contains (e.getPosition())) return;
            const int bpb = juce::jmax (1, st.riff().beatsPerBar);
            const double bar = std::floor (beatAt ((float) e.x, false) / bpb) * bpb;
            owner.select (index, bar, juce::jmin (totalBeats(), bar + bpb));
            return;
        }
        const int i = pointNear (e.position);
        if (i < 0) return;
        env().points.erase (env().points.begin() + i);
        dragging = -1;
        envChanged (envName());
    }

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

    juce::String rowTip() const
    {
        return owner.editor ? juce::String ("Drag across a layer to select part of it (cut, copy, paste, volume, fades: right-click it). Right-click elsewhere for the layer menu")
                            : juce::String ("Right-click for this layer's menu, and Edit in the Riff Editor... to cut, copy, paste, fade or change its volume envelope");
    }

    // 2.4.5: the selected part of this layer (or where a paste goes)
    void paintSelection (juce::Graphics& g)
    {
        const auto& s = owner.sel;
        if (s.riffId != st.selRiff || s.layer != index) return;
        const auto a = envArea();
        const float x1 = xOf (s.from), x2 = xOf (s.to);
        if (s.range())
        {
            const auto r = juce::Rectangle<float> (x1, (float) bodyArea().getY(), juce::jmax (1.0f, x2 - x1), (float) bodyArea().getHeight());
            g.setColour (Theme::text.withAlpha (0.16f)); g.fillRect (r);
            g.setColour (Theme::text.withAlpha (0.75f));
            g.fillRect (r.withWidth (1.5f)); g.fillRect (r.withX (r.getRight() - 1.5f).withWidth (1.5f));
        }
        else
        {
            g.setColour (Theme::text.withAlpha (0.8f));
            g.fillRect (juce::Rectangle<float> (x1 - 0.75f, a.getY() - 4.0f, 1.5f, a.getHeight() + 8.0f));
        }
    }

    void showEditMenu()
    {
        using E = LanesComponent::Edit;
        const auto& s = owner.sel;
        const bool has = hasClip();
        const bool canPaste = st.editClip.audio != nullptr && st.editClip.audio->getNumSamples() > 0;
        juce::PopupMenu m, vol, xf;
        m.addSectionHeader (st.riff().layerName (index) + ": " + LanesComponent::beatText (st.riff(), s.from) + " to " + LanesComponent::beatText (st.riff(), s.to));
        m.addItem (1, "Cut  (Ctrl+X)", has);
        m.addItem (2, "Copy  (Ctrl+C)", has);
        m.addItem (3, canPaste ? "Paste here  (Ctrl+V: " + st.editClipLabel + ")" : juce::String ("Paste here  (Ctrl+V)"), canPaste);
        m.addItem (4, "Silence  (Delete)", has);
        m.addSeparator();
        const float steps[] { 6, 3, 1, -1, -3, -6, -12 };
        for (int i = 0; i < 7; ++i) vol.addItem (10 + i, (steps[i] > 0 ? "Louder: +" : "Softer: ") + juce::String (steps[i], 0) + " dB");
        m.addSubMenu ("Volume of this part", vol, has);
        m.addItem (20, "Fade in", has);
        m.addItem (21, "Fade out", has);
        const int ms = st.props.getUserSettings()->getIntValue ("editCrossfadeMs", 10);
        for (int c : LayerEdit::crossfadeChoices()) xf.addItem (30 + c, juce::String (c) + " ms", true, c == ms);
        m.addSubMenu ("Crossfade when pasting", xf);
        // 2.4.6: nudge and audio quantize
        juce::PopupMenu nudge, quant;
        nudge.addItem (50, TRANS ("Earlier by a 16th  (Alt+Left)"), has);
        nudge.addItem (51, TRANS ("Later by a 16th  (Alt+Right)"), has);
        nudge.addItem (52, TRANS ("Earlier by 5 ms  (Ctrl+Alt+Left)"), has);
        nudge.addItem (53, TRANS ("Later by 5 ms  (Ctrl+Alt+Right)"), has);
        nudge.addItem (54, TRANS ("Earlier by 1 ms"), has);
        nudge.addItem (55, TRANS ("Later by 1 ms"), has);
        m.addSubMenu (TRANS ("Nudge"), nudge, has);
        const float strengths[] { 1.0f, 0.75f, 0.5f, 0.25f };
        for (int i = 0; i < 4; ++i)
            quant.addItem (60 + i, juce::String (juce::roundToInt (strengths[i] * 100)) + "%" + (i == 2 ? TRANS ("  (keeps half the feel)") : juce::String()), has);
        m.addSubMenu (TRANS ("Quantize the notes to the grid") + " (" + (owner.snapDiv == 1 ? TRANS ("beats") : owner.snapDiv == 2 ? TRANS ("8ths") : TRANS ("16ths")) + ")", quant, has);
        m.addSeparator();
        m.addItem (40, "Select none  (Esc)");
        m.addItem (41, "Layer menu...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, steps] (int r)
        {
            if (r == 1) owner.edit (E::cut);
            else if (r == 2) owner.edit (E::copy);
            else if (r == 3) owner.edit (E::paste);
            else if (r == 4) owner.edit (E::silence);
            else if (r >= 10 && r < 17) owner.edit (E::gain, steps[r - 10]);
            else if (r == 50 || r == 51) owner.edit (E::nudge, r == 50 ? -0.25f : 0.25f);
            else if (r >= 52 && r <= 55) owner.edit (E::nudgeMs, (r == 52 ? -5.0f : r == 53 ? 5.0f : r == 54 ? -1.0f : 1.0f));
            else if (r >= 60 && r < 64) { const float q[] { 1.0f, 0.75f, 0.5f, 0.25f }; owner.edit (E::quantize, q[r - 60]); }
            else if (r == 20) owner.edit (E::fadeIn);
            else if (r == 21) owner.edit (E::fadeOut);
            else if (r >= 30 && r < 1000) st.props.getUserSettings()->setValue ("editCrossfadeMs", r - 30);
            else if (r == 40) owner.edit (E::selectNone);
            else if (r == 41) showLayerMenu();
        });
    }

    void showLayerMenu (double beat = -1.0)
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
        if (owner.editor)
        {   // 2.4.5: part of a layer (LayerEdit.h), in the LAYER EDITOR only
            const bool canPasteAudio = beat >= 0 && st.editClip.audio != nullptr && st.editClip.audio->getNumSamples() > 0;
            if (canPasteAudio) m.addItem (11, "Paste " + st.editClipLabel + " at " + LanesComponent::beatText (st.riff(), beat));
            m.addItem (12, "Select all of it (to edit)", has);
        }
        else
        {
            juce::PopupMenu::Item open (TRANS ("Edit in the Riff Editor..."));
            open.itemID = 13;
            open.setColour (Theme::accent);
            m.addItem (std::move (open));
        }
        m.addSeparator();
        m.addItem (1, "Copy layer", has);
        m.addItem (2, canPaste ? "Paste layer here  (" + st.layerClipboardLabel + ")" : juce::String ("Paste layer here"), canPaste);
        m.addSeparator();
        m.addSubMenu ("Copy to layer", toLayer, has);
        m.addSubMenu ("Copy to riff", toRiff, has && st.project.riffs.size() > 1);
        m.addSeparator();
        addFxItems (st, m, index);
        m.addSeparator();
        const bool canComp = has && CompEditor::candidateCount (st, st.selRiff, index) >= 2;
        m.addItem (6, canComp ? juce::String ("Comp takes...") : juce::String ("Comp takes...  (record more takes with TAKES: LOOP)"), canComp);
        m.addSeparator();
        m.addItem (7, has ? juce::String ("Import audio (replace)...") : juce::String ("Import audio..."), true);
        m.addItem (10, "Bounce layers to a new layer...", has && st.riff().numLayers() < kMaxLayers);
        m.addSeparator();
        m.addItem (3, "Clear recording", has);
        m.addItem (14, "Duplicate layer", st.riff().numLayers() < kMaxLayers);
        m.addItem (4, "Delete layer" + juce::String (has ? "..." : ""), true);
        m.addItem (8, TRANS ("Icon and input..."), true);
        if (owner.editor) m.addItem (9, "Volume envelope", has, envOpen() && ! filterMode());
        if (owner.editor) m.addItem (15, TRANS ("Filter envelope"), has, filterMode());   // 2.4.6
        m.addItem (5, "Add new layer", st.riff().numLayers() < kMaxLayers);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, has, beat] (int r)
        {
            if (r == 11) { owner.select (index, beat, beat); owner.edit (LanesComponent::Edit::paste); return; }
            if (r == 12) { owner.select (index, 0.0, totalBeats()); return; }
            if (r == 13) { if (st.openLayerEditor) st.openLayerEditor (index); return; }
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
            else if (fxItemChosen (st, index, r)) {}
            else if (r == 3) clear.triggerClick();
            else if (r == 6) { if (st.openComp) st.openComp (index); }
            else if (r == 7) owner.chooseAudioFor (index);
            else if (r == 10) owner.bounce (index);
            else if (r == 8) owner.pickIcon (index);
            else if (r == 9) { owner.filterShown.erase (index); envBtn.setToggleState (! owner.envShown.count (index), juce::dontSendNotification); envBtn.onClick(); }
            else if (r == 15)
            {   // 2.4.6: the filter envelope instead of the volume envelope (one at a time on a lane)
                if (filterMode()) owner.filterShown.erase (index);
                else { owner.filterShown.insert (index); owner.envShown.erase (index); envBtn.setToggleState (false, juce::dontSendNotification); }
                repaint();
            }
            else if (r == 14) st.duplicateLayer (index);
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
                    const auto keep = dest.mix[(size_t) at].id;   // (the new layer keeps its own id)
                    dest.mix[(size_t) at] = st.riff().mix[(size_t) index];
                    dest.mix[(size_t) at].id = keep;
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
            g.drawText (st.records (index) && showsInput() ? TRANS ("Armed - press Record to record this layer from INPUT").replace ("INPUT", inputName (st.inputOf (index)))
                        : st.armed == index ? "Armed - press Record to record this riff" : owner.editor ? "Empty  (paste a part here: click, then Ctrl+V)" : "Empty  (record, or drop an audio file or REX loop on RiffForge)", realBody().withTrimmedLeft (14), juce::Justification::centredLeft);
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
        const auto shown = g.getClipBounds();
        for (int x = juce::jmax (0, shown.getX() - body.getX()); x < juce::jmin (body.getWidth(), shown.getRight() - body.getX()); ++x)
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
        const auto shown = g.getClipBounds().toFloat();
        for (int i = 0; (float) (i + 1) * pitch <= clip.getWidth(); ++i)
        {
            if (clip.getX() + (float) (i + 1) * pitch < shown.getX() || clip.getX() + (float) i * pitch > shown.getRight()) continue;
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
    // ---- 2.4.6: the input a layer records from (several layers record at once, each from its own)
    bool showsInput() const { return ! st.alsoArmed.empty() || st.ownInput (index) != LayerMix::defaultInput; }
    juce::String inputName (int input) const
    {
        const auto names = st.engine.activeInputNames();
        if (input < 0) return TRANS ("Mix of first two");
        return input < names.size() ? names[input] : TRANS ("input NUM (not switched on)").replace ("NUM", juce::String (input + 1));
    }

    LanesComponent& owner; int index; juce::String takeId; bool dim = false;
    LayerIconButton icon;
    LampKey arm { "REC", juce::Colour (0xffff4a2e) };
    juce::TextButton m, so, clear, comp;
    IconKey fx { IconKey::Glyph::fx }, plugins { IconKey::Glyph::plug };
    MoreKey more;
    juce::TextEditor name; ValueSlider vol; PanKnob pan;
    IconKey envBtn { IconKey::Glyph::env };   // 2.4.5: the volume envelope (the LAYER EDITOR): an envelope icon (was VOL)

    // ---- 2.4.5: the volume envelope (VOL): a line over the take, points to add, drag and delete
    int dragging = -1;   // the point being dragged
    bool selecting = false; double selAnchor = 0;   // 2.4.5: dragging out a selection
    bool envOpen() const { return owner.envShown.count (index) > 0 || filterMode(); }
    bool filterMode() const { return owner.filterShown.count (index) > 0; }   // 2.4.6: the filter envelope is the one open
    Envelope& env() { return filterMode() ? st.riff().mix[(size_t) index].filter.env : st.riff().mix[(size_t) index].env; }
    juce::String envName() const { return filterMode() ? "Filter envelope of" : "Volume envelope of"; }
    double totalBeats() const { return juce::jmax (1, st.riff().bars * st.riff().beatsPerBar); }
    juce::Rectangle<float> envArea() const { return bodyArea().toFloat().reduced (0.0f, 6.0f).withTrimmedRight (2.0f); }
    float xOf (double beat) const { const auto a = envArea(); return a.getX() + (float) (beat / totalBeats()) * a.getWidth(); }
    float yOf (float gain) const { const auto a = envArea(); return a.getBottom() - gain * a.getHeight(); }
    double beatAt (float x, bool snap) const
    {
        const auto a = envArea();
        const double b = juce::jlimit (0.0, totalBeats(), (double) (x - a.getX()) / a.getWidth() * totalBeats());
        const int div = owner.snapDiv;
        if (snap && div == LanesComponent::snapNotes)
        {   // 2.4.6: SNAP NOTES: to the nearest note start within a 16th, else to the 16th
            const auto& on = noteBeats();
            double best = std::round (b * 4) / 4, gap = 0.25;
            for (double o : on) if (std::abs (o - b) < gap) { gap = std::abs (o - b); best = o; }
            return best;
        }
        return snap && div > 0 ? std::round (b * div) / div : b;   // (to a 16th of a beat, or the editor's SNAP; Shift: anywhere)
    }
    // 2.4.6: where this layer's notes start, in beats (found once per take)
    mutable juce::String notesOf; mutable std::vector<double> notesAt;
    const std::vector<double>& noteBeats() const
    {
        if (notesOf == takeId) return notesAt;
        notesOf = takeId; notesAt.clear();
        const auto it = st.project.takes.find (takeId);
        if (takeId.isEmpty() || it == st.project.takes.end() || it->second.audio == nullptr) return notesAt;
        const auto& r = st.riff();
        const double perBeat = st.project.riffSeconds (r) * it->second.sampleRate / totalBeats();
        for (auto s : LayerEdit::onsets (it->second, 0, it->second.audio->getNumSamples())) notesAt.push_back ((double) s / perBeat);
        return notesAt;
    }
    float gainAt (float y) const { const auto a = envArea(); return juce::jlimit (0.0f, 1.0f, (a.getBottom() - y) / a.getHeight()); }
    int pointNear (juce::Point<float> p) const
    {
        const auto& pts = st.riff().mix[(size_t) index].env.points;
        for (int i = 0; i < (int) pts.size(); ++i)
            if (p.getDistanceFrom ({ xOf (pts[(size_t) i].beat), yOf (pts[(size_t) i].gain) }) < 7.0f) return i;
        return -1;
    }
    void paintEnvelope (juce::Graphics& g)
    {
        const bool filt = filterMode();
        const auto& e = filt ? st.riff().mix[(size_t) index].filter.env : st.riff().mix[(size_t) index].env;
        if (! filt && st.riff().mix[(size_t) index].filter.active())
        {   // 2.4.6: a filter envelope that isn't open: a small tag, so it's not forgotten
            const auto a = envArea();
            g.setColour (Theme::layerFx.withAlpha (0.85f)); g.setFont (Skin::font (10.0f, true));
            g.drawText (TRANS ("FILTER"), juce::Rectangle<float> (a.getRight() - 54.0f, a.getY() + 2.0f, 50.0f, 12.0f), juce::Justification::centredRight);
        }
        if (! e.active() && ! envOpen()) return;
        const auto a = envArea();
        const bool open = envOpen();
        // Beta 2: the line sits on the waveform, so it can't be the lane's own colour (the Edgerunner's yellow accent on
        // a yellow layer vanished). The accent if it's far enough from the lane's colour, else the theme's text colour,
        // else white or black; and always a dark edge under it.
        const auto lane = Theme::trackColour (index);
        auto apart = [] (juce::Colour a, juce::Colour b)
        {
            return std::abs (a.getFloatRed() - b.getFloatRed()) + std::abs (a.getFloatGreen() - b.getFloatGreen())
                 + std::abs (a.getFloatBlue() - b.getFloatBlue()) + std::abs (a.getPerceivedBrightness() - b.getPerceivedBrightness());
        };
        auto pick = filt ? Theme::layerFx : Theme::accent;   // (2.4.6: the filter's line is cyan)
        if (apart (pick, lane) < 0.7f) pick = Theme::text;
        if (apart (pick, lane) < 0.7f) pick = lane.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white;
        const auto col = open ? pick : Theme::mix (pick, Theme::muted, 0.5f).withAlpha (0.8f);
        const auto edge = pick.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white;
        juce::Path line;
        if (! e.active()) { line.startNewSubPath (a.getX(), yOf (1.0f)); line.lineTo (a.getRight(), yOf (1.0f)); }
        else
        {
            line.startNewSubPath (a.getX(), yOf (e.points.front().gain));
            for (auto& pt : e.points) line.lineTo (xOf (pt.beat), yOf (pt.gain));
            line.lineTo (a.getRight(), yOf (e.points.back().gain));
        }
        if (open)
        {   // under the line: a light wash, so the quiet parts read at a glance
            juce::Path wash (line);
            wash.lineTo (a.getRight(), a.getBottom()); wash.lineTo (a.getX(), a.getBottom()); wash.closeSubPath();
            g.setColour (col.withAlpha (0.10f)); g.fillPath (wash);
        }
        g.setColour (edge.withAlpha (open ? 0.75f : 0.5f)); g.strokePath (line, juce::PathStrokeType (open ? 4.5f : 3.5f));
        g.setColour (col); g.strokePath (line, juce::PathStrokeType (open ? 2.0f : 1.5f));
        if (open)
            for (int i = 0; i < (int) e.points.size(); ++i)
            {
                const juce::Point<float> c { xOf (e.points[(size_t) i].beat), yOf (e.points[(size_t) i].gain) };
                g.setColour (i == dragging ? edge.contrasting (1.0f) : col); g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (c));
                g.setColour (edge.withAlpha (0.85f)); g.drawEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (c), 1.6f);
            }
    }
    // ---- 2.4.6: FADES: a handle at each top corner of the take; drag it in to fade in or out, right-click for the shape
    int fadeDrag = 0;   // 1: the fade in's handle, 2: the fade out's
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = fadeHandleAt (e);
        setMouseCursor (h != 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        if (h != 0) setTooltip (TRANS ("Drag to fade this layer in or out (right-click for the fade's shape)"));
        else if (owner.editor) setTooltip (rowTip());
    }
    juce::Point<float> fadeHandle (int which) const
    {
        const auto& mx = st.riff().mix[(size_t) index];
        const auto a = envArea();
        return { which == 1 ? xOf (mx.fadeIn) : xOf (totalBeats() - mx.fadeOut), a.getY() + 1.0f };
    }
    int fadeHandleAt (const juce::MouseEvent& e) const
    {
        if (! owner.editor || ! hasClip() || e.eventComponent != this || ! realBody().contains (e.getPosition())) return 0;
        for (int h : { 1, 2 })
        {
            const auto c = fadeHandle (h);
            if (std::abs (e.position.x - c.x) <= 7.0f && e.position.y - c.y <= 12.0f && e.position.y >= c.y - 6.0f) return h;
        }
        return 0;
    }
    void paintFades (juce::Graphics& g)
    {
        const auto& mx = st.riff().mix[(size_t) index];
        const auto a = envArea();
        const auto col = Theme::modern() ? Theme::accent : juce::Colour (0xfff5c542);
        auto curve = [&] (bool in, float len)
        {
            if (len <= 0) return;
            const float x0 = in ? a.getX() : xOf (totalBeats() - len), x1 = in ? xOf (len) : a.getRight();
            juce::Path p, shade;
            for (int k = 0; k <= 32; ++k)
            {
                const float t = (float) k / 32.0f, x = x0 + (x1 - x0) * t;
                const float gain = FadeShape::gain (mx.fadeShape, in ? t : 1.0f - t);
                const float y = a.getBottom() - gain * a.getHeight();
                if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            shade = p;
            shade.lineTo (x1, a.getY()); shade.lineTo (x0, a.getY()); shade.closeSubPath();
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillPath (shade);   // (what's faded away, darkened)
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (1.6f));
        };
        curve (true, mx.fadeIn);
        curve (false, mx.fadeOut);
        for (int h : { 1, 2 })
        {
            const auto c = fadeHandle (h);
            const auto box = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ c.x + (h == 1 ? 4.5f : -4.5f), c.y + 4.5f });
            g.setColour (col.withAlpha (fadeDrag == h ? 1.0f : 0.85f)); g.fillRect (box);
            g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRect (box, 1.0f);
        }
    }
    void showFadeMenu (int which)
    {
        auto& mx = st.riff().mix[(size_t) index];
        juce::PopupMenu m;
        m.addSectionHeader (TRANS ("Fades:") + " " + st.riff().layerName (index));
        const char* shapes[] { "Equal power (smooth)", "Linear", "Slow (stays quiet longer)", "Fast (comes up quickly)" };
        for (int s = 0; s < FadeShape::count; ++s) m.addItem (10 + s, TRANS (shapes[s]), true, mx.fadeShape == s);
        m.addSeparator();
        m.addItem (1, which == 1 ? TRANS ("Remove the fade in") : TRANS ("Remove the fade out"), (which == 1 ? mx.fadeIn : mx.fadeOut) > 0);
        m.addItem (2, TRANS ("Fade in over the first beat, out over the last"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, which] (int r)
        {
            if (index >= (int) st.riff().mix.size()) return;
            auto& x = st.riff().mix[(size_t) index];
            if (r >= 10) x.fadeShape = r - 10;
            else if (r == 1) (which == 1 ? x.fadeIn : x.fadeOut) = 0.0f;
            else if (r == 2) { x.fadeIn = 1.0f; x.fadeOut = 1.0f; }
            else return;
            envChanged ("Fades of");
        });
    }

    void envChanged (const juce::String& what)
    {
        st.history.name (what + " " + st.riff().layerName (index));
        st.changed (0);
        repaint();
    }
    void showEnvMenu (const juce::MouseEvent& e)
    {
        if (filterMode())
        {   // 2.4.6: the filter envelope's menu
            juce::PopupMenu m, type, res;
            m.addSectionHeader (TRANS ("Filter envelope") + ": " + st.riff().layerName (index));
            FilterPresets::fill (m, type, res, st.riff().mix[(size_t) index].filter, pointNear (e.position) >= 0);
            m.addItem (FilterPresets::hide, TRANS ("Hide the filter envelope"));
            const int near = pointNear (e.position);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, near] (int r)
            {
                if (r <= 0 || index >= st.riff().numLayers()) return;
                auto& f = st.riff().mix[(size_t) index].filter;
                if (r == FilterPresets::hide) { owner.filterShown.erase (index); repaint(); return; }
                if (r == FilterPresets::deletePoint) { if (near >= 0 && near < (int) f.env.points.size()) f.env.points.erase (f.env.points.begin() + near); }
                else FilterPresets::apply (r, f, st.riff());
                envChanged ("Filter envelope of");
            });
            return;
        }
        const double beat = beatAt ((float) e.x, false);
        const int bpb = st.riff().beatsPerBar;
        const double beatStart = std::floor (beat), barStart = std::floor (beat / bpb) * bpb;
        juce::PopupMenu m;
        m.addSectionHeader ("Volume envelope: " + st.riff().layerName (index));
        m.addItem (1, "Silence this beat");
        m.addItem (2, "Silence this bar");
        m.addItem (3, "Fade in over this bar");
        m.addItem (4, "Fade out over this bar");
        m.addSeparator();
        m.addItem (5, "Delete this point", pointNear (e.position) >= 0);
        m.addItem (6, "Reset envelope", env().active());
        m.addItem (7, "Hide envelope");
        const int nearPt = pointNear (e.position);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, beatStart, barStart, bpb, nearPt] (int r)
        {
            if (index >= st.riff().numLayers()) return;
            const double total = totalBeats(), fade = 1.0 / 16.0;   // (a 64th of a bar in 4/4: short enough to keep the edge, long enough not to click)
            auto& en = env();
            if (r == 1) { en.silence (beatStart, juce::jmin (total, beatStart + 1), fade); envChanged ("Silence in"); }
            else if (r == 2) { en.silence (barStart, juce::jmin (total, barStart + bpb), fade); envChanged ("Silence in"); }
            else if (r == 3) { const float to = en.at (barStart + bpb); en.add (barStart, 0.0f); en.add (barStart + bpb, to); envChanged ("Fade in"); }
            else if (r == 4) { const float from = en.at (barStart); en.add (barStart, from); en.add (barStart + bpb, 0.0f); envChanged ("Fade out"); }
            else if (r == 5 && nearPt >= 0 && nearPt < (int) en.points.size()) { en.points.erase (en.points.begin() + nearPt); envChanged ("Volume envelope of"); }
            else if (r == 6) { en.points.clear(); envChanged ("Reset the volume envelope of"); }
            else if (r == 7) { owner.envShown.erase (index); envBtn.setToggleState (false, juce::dontSendNotification); repaint(); }
        });
    }
};

// 2.4.6 (the Riff Editor): a filter envelope on RIFF FX or MASTER FX, as a slim lane under the layers. Click to add a
// point, drag points, double-click one to delete it; right-click for the filter, its resonance and ready-made sweeps.
struct FilterRow : RowBase
{
    FilterRow (AppState& s, LanesComponent& o, bool m) : RowBase (s), owner (o), master (m)
    {
        accent = master ? Theme::fx4all : Theme::layerFx;
        setTooltip (master ? TRANS ("MASTER FX FILTER: a filter sweep on the whole mix while this riff plays. Click to draw it; right-click for the filter and ready-made sweeps")
                           : TRANS ("RIFF FX FILTER: a filter sweep on this riff's layers, after RIFF FX. Click to draw it; right-click for the filter and ready-made sweeps"));
    }
    LanesComponent& owner;
    bool master;
    int dragging = -1;
    FilterEnv& filt() { return master ? st.riff().masterFilter : st.riff().riffFilter; }
    const FilterEnv& filt() const { return master ? st.riff().masterFilter : st.riff().riffFilter; }
    double total() const { return juce::jmax (1, st.riff().bars * st.riff().beatsPerBar); }
    juce::Rectangle<float> area() const { return bodyArea().toFloat().reduced (0.0f, 5.0f); }
    float xOf (double b) const { const auto a = area(); return a.getX() + (float) (b / total()) * a.getWidth(); }
    float yOf (float v) const { const auto a = area(); return a.getBottom() - v * a.getHeight(); }
    double beatAt (float x, bool snap) const
    {
        const auto a = area();
        const double b = juce::jlimit (0.0, total(), (double) (x - a.getX()) / a.getWidth() * total());
        return snap ? std::round (b * 4) / 4 : b;
    }
    float valueAt (float y) const { const auto a = area(); return juce::jlimit (0.0f, 1.0f, (a.getBottom() - y) / a.getHeight()); }
    int pointNear (juce::Point<float> p) const
    {
        const auto& pts = filt().env.points;
        for (int i = 0; i < (int) pts.size(); ++i) if (p.getDistanceFrom ({ xOf (pts[(size_t) i].beat), yOf (pts[(size_t) i].gain) }) < 7.0f) return i;
        return -1;
    }
    bool hasClip() const override { return true; }
    void paint (juce::Graphics& g) override
    {
        RowBase::paint (g);
        auto head = getLocalBounds().removeFromLeft (hw()).reduced (12, 6);
        const auto ink = Theme::isLight ? accent.darker (0.9f) : accent;
        g.setColour (ink); g.setFont (Skin::font (11.5f, true));
        g.drawText (Theme::label (master ? TRANS ("MASTER FX FILTER") : TRANS ("RIFF FX FILTER")), head.removeFromTop (head.getHeight() / 2), juce::Justification::bottomLeft);
        g.setColour (Theme::muted); g.setFont (Skin::font (10.5f));
        const auto& f = filt();
        const char* short_[] { "LOW-PASS", "HIGH-PASS", "BAND-PASS" };
        g.drawText (f.active() ? TRANS (short_[juce::jlimit (0, 2, f.type)]) + "  " + TRANS ("RES") + " " + juce::String (juce::roundToInt (f.resonance * 100)) + "%" : TRANS ("off (click the lane to draw one)"),
                    head, juce::Justification::topLeft);
    }
    void paintBody (juce::Graphics& g, juce::Rectangle<int>) override
    {
        const auto& e = filt().env;
        const auto a = area();
        const auto ink = Theme::isLight ? accent.darker (0.6f) : accent;
        if (! e.active())
        {
            g.setColour (ink.withAlpha (0.35f));
            const float dash[] { 4.0f, 4.0f };
            g.drawDashedLine ({ a.getX(), a.getY(), a.getRight(), a.getY() }, dash, 2, 1.2f);
            return;
        }
        juce::Path line;
        line.startNewSubPath (a.getX(), yOf (e.points.front().gain));
        for (auto& pt : e.points) line.lineTo (xOf (pt.beat), yOf (pt.gain));
        line.lineTo (a.getRight(), yOf (e.points.back().gain));
        juce::Path wash (line);
        wash.lineTo (a.getRight(), a.getBottom()); wash.lineTo (a.getX(), a.getBottom()); wash.closeSubPath();
        g.setColour (ink.withAlpha (0.14f)); g.fillPath (wash);
        g.setColour (ink); g.strokePath (line, juce::PathStrokeType (2.0f));
        for (int i = 0; i < (int) e.points.size(); ++i)
        {
            const juce::Point<float> c { xOf (e.points[(size_t) i].beat), yOf (e.points[(size_t) i].gain) };
            g.setColour (i == dragging ? Theme::text : ink); g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (c));
        }
    }
    void changed (const juce::String& what)
    {
        st.history.name (what + " " + st.riff().name);
        st.changed (0);
        repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! realBody().contains (e.getPosition())) return;
        if (e.mods.isPopupMenu()) { showMenu (e); return; }
        dragging = pointNear (e.position);
        if (dragging < 0)
        {
            const double b = beatAt ((float) e.x, ! e.mods.isShiftDown());
            filt().env.add (b, valueAt ((float) e.y));
            const auto& pts = filt().env.points;
            for (int i = 0; i < (int) pts.size(); ++i) if (std::abs (pts[(size_t) i].beat - b) < 1.0e-6) dragging = i;
        }
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& pts = filt().env.points;
        if (dragging < 0 || dragging >= (int) pts.size()) return;
        const double lo = dragging > 0 ? pts[(size_t) dragging - 1].beat : 0.0, hi = dragging + 1 < (int) pts.size() ? pts[(size_t) dragging + 1].beat : total();
        pts[(size_t) dragging].beat = juce::jlimit (lo, hi, beatAt ((float) e.x, ! e.mods.isShiftDown()));
        pts[(size_t) dragging].gain = valueAt ((float) e.y);
        const float hz = FilterEnv::frequency (filt().type, pts[(size_t) dragging].gain);
        setTooltip (hz >= 1000 ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz");
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging < 0) return;
        dragging = -1;
        changed (master ? "MASTER FX filter of" : "RIFF FX filter of");
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int i = pointNear (e.position);
        if (i < 0) return;
        filt().env.points.erase (filt().env.points.begin() + i);
        dragging = -1;
        changed (master ? "MASTER FX filter of" : "RIFF FX filter of");
    }
    void showMenu (const juce::MouseEvent& e)
    {
        juce::PopupMenu m, type, res;
        m.addSectionHeader (master ? TRANS ("MASTER FX FILTER") : TRANS ("RIFF FX FILTER"));
        FilterPresets::fill (m, type, res, filt(), pointNear (e.position) >= 0);
        const int near = pointNear (e.position);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, near] (int r)
        {
            if (r <= 0) return;
            if (r == FilterPresets::deletePoint) { if (near >= 0 && near < (int) filt().env.points.size()) filt().env.points.erase (filt().env.points.begin() + near); }
            else FilterPresets::apply (r, filt(), st.riff());
            changed (master ? "MASTER FX filter of" : "RIFF FX filter of");
        });
    }
};

std::unique_ptr<juce::Component> makeFilterRow (AppState& s, LanesComponent& o, bool master) { return std::make_unique<FilterRow> (s, o, master); }

// RIFF FX as a lane of its own, after the layers and built like theirs: ON where they have REC, a sum sign for
// the icon, D and B (the drums and the bass through it too) where they have M and S, and its FX key.
struct RiffFxRow : RowBase
{
    RiffFxRow (AppState& s, LanesComponent& o) : RowBase (s), owner (o)
    {
        const auto& r = st.riff();
        accent = Theme::layerFx;
        barX = 57.0f;
        open = owner.isDrawerOpen (LayerDrawer::Kind::fx, -1) || owner.isDrawerOpen (LayerDrawer::Kind::plugins, -1);
        on.setToggleState (! r.fxOff, juce::dontSendNotification);
        on.setTooltip ("RIFF FX on or off. Off, the riff plays without them, they keep their settings, and this lane goes (RIFF FX at the top brings it back)");
        on.onClick = [this] { auto& x = st.riff(); x.fxOff = ! x.fxOff; st.changed (R_EDITOR); };
        miniButton (mute, "M", "Mute RIFF FX for a moment, to hear the riff without them");
        mute.getProperties().set ("round", true);
        mute.getProperties().set ("onColour", (juce::int64) Theme::mute.getARGB());
        mute.setToggleState (r.fxMute, juce::dontSendNotification);
        mute.onClick = [this] { auto& x = st.riff(); x.fxMute = ! x.fxMute; st.changed (R_EDITOR); };
        fx.count = r.fx.numOn();
        fx.badge = r.fxOff || r.fxMute ? Theme::muted : Theme::layerFx;
        fx.open = open;
        fx.masterRing = true;
        fx.setTooltip (r.fx.active() ? "RIFF FX: " + r.fx.summary() + " (click to open or close its drawer)" : juce::String ("RIFF FX: none yet (click to add some)"));
        fx.open = owner.isDrawerOpen (LayerDrawer::Kind::fx, -1);
        fx.onClick = [this] { owner.toggleDrawer (LayerDrawer::Kind::fx, -1); };
        // its own plugins (VST and the like), after its FX, like a layer's PLUGINS
        juce::StringArray names;
        for (auto& p : r.fxPlugins) names.add (p.name + (p.bypassed ? " (off)" : ""));
        plugins.count = LayerDrawer::pluginsOn (r.fxPlugins);
        plugins.badge = r.fxOff || r.fxMute ? Theme::muted : Theme::layerFx;
        plugins.open = owner.isDrawerOpen (LayerDrawer::Kind::plugins, -1);
        plugins.setTooltip (names.isEmpty() ? juce::String ("Plugins on RIFF FX: none yet (click to add some)")
                                            : "Plugins on RIFF FX: " + names.joinIntoString (", ") + " (click to open or close its drawer)");
        plugins.onClick = [this] { owner.toggleDrawer (LayerDrawer::Kind::plugins, -1); };
        for (auto* c : std::initializer_list<juce::Component*> { &on, &mute, &fx, &plugins }) addAndMakeVisible (c);
        setTooltip ("RIFF FX: effects on every layer of this riff (and its drums and bass: DRUMS and BASS in its drawer)");
    }
    void resized() override
    {
        const auto o = headSlots (getHeight());
        on.setBounds (o.arm); mute.setBounds (o.m); fx.setBounds (o.fx); plugins.setBounds (o.plugins);
    }
    void paint (juce::Graphics& g) override
    {
        RowBase::paint (g);
        const auto o = headSlots (getHeight());
        const auto ic = o.icon.toFloat();
        const auto ink = Theme::isLight ? Theme::layerFx.darker (0.9f) : Theme::layerFx;   // (cyan is too faint on a light theme)
        g.setColour (Theme::layerFx.withAlpha (0.16f)); g.fillRoundedRectangle (ic, 7.0f);
        g.setColour (ink); g.drawRoundedRectangle (ic.reduced (0.5f), 7.0f, 1.0f);
        g.setFont (juce::FontOptions ("Georgia", 18.0f, juce::Font::bold));
        g.drawText (juce::CharPointer_UTF8 ("\xce\xa3"), ic, juce::Justification::centred);   // a sum sign
        g.setFont (Skin::font (13.0f, true));
        g.drawText (Theme::label ("RIFF FX"), o.name.withTrimmedLeft (4), juce::Justification::centredLeft);
    }
    void paintBody (juce::Graphics& g, juce::Rectangle<int> body) override
    {
        const auto& r = st.riff();
        const bool off = r.fxOff || r.fxMute;
        g.setGradientFill (juce::ColourGradient (Theme::layerFx.withAlpha (off ? 0.05f : 0.14f), (float) body.getX(), 0,
                                                 Theme::layerFx.withAlpha (0.0f), (float) body.getX() + (float) body.getWidth() * 0.75f, 0, false));
        g.fillRect (body);
        auto x = (float) body.getX() + 14.0f;
        const float cy = (float) body.getCentreY();
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        for (auto& id : FxStrip::slotIds())
        {
            if (! r.fx.isOn (id)) continue;
            const auto text = slotShort (id);
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 16.0f;
            const auto chip = juce::Rectangle<float> (x, cy - 9.0f, w, 18.0f);
            g.setColour ((off ? Theme::muted : Theme::layerFx).withAlpha (0.2f)); g.fillRoundedRectangle (chip, 9.0f);
            g.setColour (off ? Theme::muted : Theme::isLight ? Theme::layerFx.darker (1.0f) : Theme::mix (Theme::layerFx, Theme::text, 0.55f));
            g.drawText (text, chip, juce::Justification::centred);
            x += w + 6.0f;
        }
        for (auto& p : r.fxPlugins)   // its plugins, after the effects (as they play)
        {
            if (p.bypassed) continue;
            const auto text = p.name.length() > 18 ? p.name.substring (0, 17) + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : p.name;
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 16.0f;
            const auto chip = juce::Rectangle<float> (x, cy - 9.0f, w, 18.0f);
            g.setColour ((off ? Theme::muted : Theme::layerFx).withAlpha (0.2f)); g.drawRoundedRectangle (chip.reduced (0.5f), 9.0f, 1.0f);
            g.setColour (off ? Theme::muted : Theme::isLight ? Theme::layerFx.darker (1.0f) : Theme::mix (Theme::layerFx, Theme::text, 0.55f));
            g.drawText (text, chip, juce::Justification::centred);
            x += w + 6.0f;
        }
        juce::String say;
        if (r.fxMute) say = "Muted: the riff plays without them for now";
        else if (off) say = "Off: the riff plays without them (they keep their settings)";
        else if (! r.fx.active() && LayerDrawer::pluginsOn (r.fxPlugins) == 0) say = "No effects yet: click fx or PLUGINS to add some";
        else say = juce::String ("On every layer of this riff") + (r.fxDrums && r.fxBass ? ", with the drums and bass" : r.fxDrums ? ", with the drums" : r.fxBass ? ", with the bass" : "");
        g.setColour (Theme::muted);
        g.setFont (Skin::font (11.5f));
        g.drawText (say, body.withLeft ((int) x + 8).withTrimmedRight (10), juce::Justification::centredLeft, true);
    }
    LanesComponent& owner;
    LampKey on { "ON", juce::Colour (0xff3fe05a) };
    juce::TextButton mute;
    IconKey fx { IconKey::Glyph::fx }, plugins { IconKey::Glyph::plug };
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
    // 2.4.6: and the input the layer records from (several layers record at once, each from an input of its own).
    const auto names = st.engine.activeInputNames();
    const int standard = st.engine.getInputChannel();
    picker->setInputs (names, r.mix[(size_t) layer].input,
                       standard < 0 && names.size() > 1 ? TRANS ("Mix of first two") : names[juce::jlimit (0, juce::jmax (0, names.size() - 1), standard)],
                       st.engine.deviceManager.getAudioDeviceSetup().inputDeviceName);
    picker->onInput = [sp = juce::Component::SafePointer<LanesComponent> (this), riffId = r.id, layer] (int input, bool everyRiff)
    {
        if (sp != nullptr && sp->st.selRiff == riffId) sp->st.setLayerInput (layer, input, everyRiff);
    };
    juce::CallOutBox::launchAsynchronously (std::move (picker), rows[row]->localAreaToGlobal (juce::Rectangle<int> (68, 8, 34, rowH() - 16)), nullptr);
}

// ---- 2.4.5: editing part of a layer (LayerEdit.h)
double LanesComponent::totalBeats() const { return juce::jmax (1, st.riff().bars * st.riff().beatsPerBar); }

juce::Rectangle<int> LanesComponent::virtualBody (juce::Rectangle<int> shown) const
{
    const double total = totalBeats();
    if (viewBeats <= 0 || viewBeats >= total) return shown;
    const double w = shown.getWidth() * total / viewBeats;
    return { (int) std::lround (shown.getX() - viewFrom / total * w), shown.getY(), (int) std::lround (w), shown.getHeight() };
}

void LanesComponent::repaintLanes()
{
    for (auto* r : rows) r->repaint();
    overlay.repaint();
}

bool LanesComponent::hasSelection() const
{
    return sel.riffId == st.selRiff && sel.layer >= 0 && sel.layer < st.riff().numLayers() && sel.range();
}

void LanesComponent::select (int layer, double from, double to)
{
    sel = { st.selRiff, layer, juce::jmin (from, to), juce::jmax (from, to) };
    for (auto* r : rows) r->repaint();
    if (onSelection) onSelection();
}

juce::String LanesComponent::beatText (const Riff& r, double beat)
{
    const int bpb = juce::jmax (1, r.beatsPerBar);
    const int bar = (int) std::floor (beat / bpb + 1.0e-9);
    const double inBar = beat - bar * bpb;
    const bool whole = std::abs (inBar - std::round (inBar)) < 1.0e-6;
    return "bar " + juce::String (bar + 1) + ", beat " + (whole ? juce::String ((int) std::round (inBar) + 1) : juce::String (inBar + 1.0, 2));
}

bool LanesComponent::edit (Edit what, float db)
{
    if (what == Edit::selectNone) { select (-1, 0, 0); return true; }
    auto& r = st.riff();
    if (sel.riffId != st.selRiff || sel.layer < 0 || sel.layer >= r.numLayers()) return false;
    if (what != Edit::paste && ! sel.range()) return false;
    const int layer = sel.layer;
    const auto takeId = r.takes[(size_t) layer];
    const auto it = st.project.takes.find (takeId);
    const bool has = takeId.isNotEmpty() && it != st.project.takes.end() && it->second.audio != nullptr;
    const Take none;
    const Take& take = has ? it->second : none;
    const double sr = has ? take.sampleRate : (st.editClip.audio != nullptr ? st.editClip.sampleRate : 48000.0);
    const double perBeat = st.project.riffSeconds (r) * sr / juce::jmax (1, r.bars * r.beatsPerBar);
    const auto from = (juce::int64) std::llround (sel.from * perBeat), to = (juce::int64) std::llround (sel.to * perBeat);
    const auto riffLen = (juce::int64) std::llround (st.project.riffSeconds (r) * sr);
    const auto name = r.layerName (layer);
    const auto where = beatText (r, sel.from) + (sel.range() ? " to " + beatText (r, sel.to) : juce::String());
    if (what == Edit::copy || what == Edit::cut)
    {
        if (! has) { st.say (name + " has nothing recorded to " + (what == Edit::cut ? "cut" : "copy")); return true; }
        st.editClip = LayerEdit::copy (take, from, to);
        st.editClipLabel = name + ", " + where;
        if (what == Edit::copy) { st.toast ("Copied " + st.editClipLabel + " - click where it goes and press Ctrl+V (or right-click: Paste)", {}, {}); return true; }
    }
    if (what == Edit::paste && (st.editClip.audio == nullptr || st.editClip.audio->getNumSamples() == 0))
    {
        st.say ("Nothing to paste: select part of a layer and copy or cut it first");
        return true;
    }
    if (! has && what != Edit::paste) { st.say (name + " has nothing recorded yet"); return true; }
    Take out;
    juce::String did;
    switch (what)
    {
        case Edit::cut:     out = LayerEdit::silence (take, from, to); did = "Cut " + where + " of " + name; break;
        case Edit::silence: out = LayerEdit::silence (take, from, to); did = "Silenced " + where + " of " + name; break;
        case Edit::gain:    out = LayerEdit::gain (take, from, to, db); did = (db > 0 ? "+" : "") + juce::String (db, 0) + " dB on " + where + " of " + name; break;
        case Edit::fadeIn:  out = LayerEdit::fade (take, from, to, true); did = "Faded in " + name + ", " + where; break;
        case Edit::fadeOut: out = LayerEdit::fade (take, from, to, false); did = "Faded out " + name + ", " + where; break;
        case Edit::paste:
        {
            const int ms = (int) st.props.getUserSettings()->getIntValue ("editCrossfadeMs", 10);
            juce::String err;
            if (! LayerEdit::paste (take, st.editClip, from, (int) std::lround (sr * ms / 1000.0), riffLen, out, err)) { st.say ("Couldn't paste: " + err); return true; }
            did = "Pasted " + st.editClipLabel + " into " + name + " at " + beatText (r, sel.from);
            // (the pasted part is the selection now, so it can be moved on or changed straight away)
            const double clipBeats = (double) st.editClip.audio->getNumSamples() / perBeat;
            sel.to = juce::jmin ((double) (r.bars * r.beatsPerBar), sel.from + clipBeats);
            break;
        }
        case Edit::nudge: case Edit::nudgeMs:
        {
            const juce::int64 by = what == Edit::nudge ? (juce::int64) std::llround (db * perBeat) : (juce::int64) std::llround (db * sr / 1000.0);
            const int ms = (int) st.props.getUserSettings()->getIntValue ("editCrossfadeMs", 10);
            out = LayerEdit::nudge (take, from, to, by, (int) std::lround (sr * ms / 1000.0), riffLen);
            const double total = r.bars * r.beatsPerBar, shiftBeats = (double) by / perBeat;
            const double nf = juce::jlimit (0.0, total, sel.from + shiftBeats), nt = juce::jlimit (0.0, total, sel.to + shiftBeats);
            if (nt > nf) { sel.from = nf; sel.to = nt; }   // (the selection moves with it, so it can be nudged again)
            did = TRANS ("Nudged") + " " + where + " " + TRANS ("of") + " " + name + " "
                + (what == Edit::nudge ? (db > 0 ? TRANS ("a 16th later") : TRANS ("a 16th earlier")) : juce::String (std::abs (db), 0) + (db > 0 ? TRANS (" ms later") : TRANS (" ms earlier")));
            if (what == Edit::nudge && std::abs (db - 0.25) > 1.0e-9 && std::abs (db + 0.25) > 1.0e-9)
                did = TRANS ("Nudged") + " " + where + " " + TRANS ("of") + " " + name;
            break;
        }
        case Edit::quantize:
        {
            const int ms = 5;   // (short joins: the notes' attacks stay sharp)
            int moved = 0;
            out = LayerEdit::quantize (take, from, to, gridBeats() * perBeat, db, (int) std::lround (sr * ms / 1000.0), &moved);
            if (moved == 0) { st.say (TRANS ("Nothing to quantize: no notes found off the grid in the selection")); return true; }
            did = TRANS ("Quantized N notes of").replace ("N", juce::String (moved)) + " " + name + " (" + juce::String (juce::roundToInt (db * 100)) + "%)";
            break;
        }
        case Edit::copy: case Edit::selectNone: break;
    }
    const auto id = newId();
    st.project.takes[id] = out;
    r.takes[(size_t) layer] = id;
    st.history.name (did);
    st.changed (R_EDITOR | R_RIFFS);
    st.sayWithUndo (did);
    return true;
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

namespace
{
// The BOUNCE window's list: a tick for each layer with a recording, and whether to mute them afterwards
struct BounceList : juce::Component
{
    BounceList (const Riff& r, int first)
    {
        for (int i = 0; i < r.numLayers(); ++i)
        {
            if (r.takes[(size_t) i].isEmpty()) continue;
            const auto& m = r.mix[(size_t) i];
            auto* b = boxes.add (new juce::ToggleButton (juce::String (i + 1) + "  " + r.names[(size_t) i] + (m.mute ? "  (muted)" : "")));
            b->setToggleState (i == first || (first < 0 && ! m.mute), juce::dontSendNotification);
            b->setColour (juce::ToggleButton::textColourId, Theme::text);
            addAndMakeVisible (b);
            layers.push_back (i);
        }
        muteAfter.setToggleState (true, juce::dontSendNotification);
        muteAfter.setColour (juce::ToggleButton::textColourId, Theme::text);
        muteAfter.setTooltip ("So the riff sounds the same: the bounced layer plays them instead. They're kept, to unmute or bounce again.");
        addAndMakeVisible (muteAfter);
        setSize (420, juce::jmin (8, boxes.size()) * 26 + 40);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        muteAfter.setBounds (r.removeFromBottom (30));
        r.removeFromBottom (6);
        for (auto* b : boxes) b->setBounds (r.removeFromTop (26));
    }
    std::vector<int> chosen() const
    {
        std::vector<int> out;
        for (int k = 0; k < boxes.size(); ++k) if (boxes[k]->getToggleState()) out.push_back (layers[(size_t) k]);
        return out;
    }
    juce::OwnedArray<juce::ToggleButton> boxes;
    std::vector<int> layers;
    juce::ToggleButton muteAfter { "Mute the layers bounced" };
};
}

void LanesComponent::bounce (int layer)
{
    const auto& riff = st.riff();
    if (riff.numLayers() >= kMaxLayers) { st.say (riff.name + " already has " + juce::String (kMaxLayers) + " layers"); return; }
    auto* list = new BounceList (riff, layer);
    bounceList.reset (list);
    auto* aw = new juce::AlertWindow ("Bounce layers",
        "Mixes the layers you tick into one new layer in " + riff.name + ", as they sound now: their volume, pan, volume envelope, FX and plugins. "
        "RIFF FX, RIFF GAIN and MASTER FX still play on top.", juce::MessageBoxIconType::NoIcon, this);
    aw->addCustomComponent (list);
    aw->addButton ("Bounce", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, list, riffId = riff.id] (int result)
    {
        const auto chosen = list->chosen();
        const bool mute = list->muteAfter.getToggleState();
        bounceList.reset();
        if (result != 1) return;
        if (chosen.empty()) { st.say ("Tick at least one layer to bounce"); return; }
        Take t; juce::String err;
        const auto render = [this] (const Project& p, const std::vector<juce::String>& segs, int only, double sr, juce::AudioBuffer<float>& out)
        {   // (through the engine: it has the layers' plugins)
            return st.engine.renderSong (p, segs, only, sr, out);
        };
        if (! bounceLayers (st.project, riffId, chosen, t, err, render)) { st.say ("Couldn't bounce: " + err); return; }
        auto* r = st.project.findRiff (riffId);
        if (r == nullptr) return;
        const int at = Project::addLayer (*r, "Bounce");
        if (at < 0) { st.say (r->name + " already has " + juce::String (kMaxLayers) + " layers"); return; }
        // a name of its own in this riff: Bounce, Bounce 2...
        for (int n = 2; std::count (r->names.begin(), r->names.end(), r->names[(size_t) at]) > 1; ++n) r->names[(size_t) at] = "Bounce " + juce::String (n);
        const auto id = newId();
        st.project.takes[id] = t;
        r->takes[(size_t) at] = id;
        auto& m = r->mix[(size_t) at];
        m.volume = 1.0f; m.pan = 0.0f;   // (the volumes and pans are in it already)
        if (mute) for (int i : chosen) { r->mix[(size_t) i].mute = true; r->mix[(size_t) i].solo = false; }
        juce::StringArray names;
        for (int i : chosen) names.add (r->names[(size_t) i]);
        const auto what = "Bounced " + names.joinIntoString (", ") + " to " + r->names[(size_t) at];
        st.history.name (what);
        st.changed (R_EDITOR | R_RIFFS);
        st.sayWithUndo (what + (mute ? " (they're muted)" : ""));
    }), true);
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
            if (a->loopBpm > 0)   // (2.4.6: plain ASCII; the dash here showed as garbled text)
                what << ": " << (a->stretched ? "a loop at " : "a REX loop at ") << juce::String (a->loopBpm, 2)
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
    const auto body = owner.virtualBody (getLocalBounds().withTrimmedLeft (owner.headW));
    auto& st = owner.st;
    if (! owner.editor && st.punch.activeFor (st.selRiff))
    {
        // 2.4.6: the punch range runs down from the tape through the lanes, outlined on the armed layer
        const auto& rf = st.riff();
        const double beats = juce::jmax (1, rf.bars * rf.beatsPerBar);
        const float x0 = (float) body.getX() + (float) (st.punch.fromBeat / beats) * (float) body.getWidth();
        const float x1 = (float) body.getX() + (float) (juce::jmin (beats, st.punch.toBeat) / beats) * (float) body.getWidth();
        juce::Graphics::ScopedSaveState keep (g);
        if (! hole.isEmpty()) g.excludeClipRegion (hole);
        g.reduceClipRegion (getLocalBounds().withTrimmedLeft (owner.headW));
        g.setColour (Theme::rec.withAlpha (0.10f)); g.fillRect (x0, 0.0f, x1 - x0, (float) bottom);
        g.setColour (Theme::rec.withAlpha (0.55f));
        g.fillRect (x0, 0.0f, 1.0f, (float) bottom); g.fillRect (x1 - 1.0f, 0.0f, 1.0f, (float) bottom);
        if (st.armed >= 0 && st.armed < rf.numLayers())
        {
            const int top = owner.layerTop (st.armed);
            g.setColour (Theme::rec.withAlpha (0.22f)); g.fillRect (x0, (float) top, x1 - x0, (float) owner.laneH());
            g.setColour (Theme::rec); g.drawRect (juce::Rectangle<float> (x0, (float) top, x1 - x0, (float) owner.laneH()), 2.0f);
        }
    }
    if (progress < 0) return;
    const float x = (float) body.getX() + (float) progress * (float) body.getWidth();
    if (x < (float) owner.headW - 1.0f || x > (float) getWidth() + 1.0f) return;   // (zoomed: off to one side)
    const auto c = rec ? Theme::rec : Theme::accent;
    if (! hole.isEmpty()) g.excludeClipRegion (hole);   // (not over an open drawer)
    if (Theme::soft())
    {
        g.setColour (c); g.fillRect (x - 1, 0.0f, 2.0f, (float) bottom);   // down to the last lane, not past the add button
        g.fillEllipse (x - 4.5f, 0.0f, 9.0f, 9.0f);
        return;
    }
    g.setColour (c.withAlpha (0.25f)); g.fillRect (x - 3, 0.0f, 6.0f, (float) bottom);
    g.setColour (c); g.fillRect (x - 1, 0.0f, 2.0f, (float) bottom);
}

LanesComponent::LanesComponent (AppState& s, bool ed) : editor (ed), headW (ed ? 236 : mainHeadW), st (s)
{
    addAndMakeVisible (addLayerBtn);
    addLayerBtn.setTooltip ("Add another layer to this riff (up to " + juce::String (kMaxLayers) + ")");
    addLayerBtn.onClick = [this] { st.addLayer(); };
    closeDrawerKey.setButtonText ("CLOSE");
    closeDrawerKey.setTooltip ("Close this drawer (its effects stay as they are). The key that opened it closes it too");
    closeDrawerKey.onClick = [this] { if (drawer != nullptr) toggleDrawer (drawer->kind, drawer->layer); };
    addChildComponent (closeDrawerKey);
    if (editor) addLayerBtn.setVisible (false);   // (2.4.5, the LAYER EDITOR: layers only)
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
    if (sel.riffId != st.selRiff || sel.layer >= r.numLayers()) sel = {};   // (another riff, or the layer's gone)
    drumRow = bassRow = -1;
    if (r.drums.enabled && ! editor) { drumRow = rows.size(); addAndMakeVisible (rows.add (new DrumRow (st, *this))); }
    if (r.bass.enabled && ! editor) { bassRow = rows.size(); addAndMakeVisible (rows.add (new BassRow (st, *this))); }
    virtualRows = rows.size();   // (the Virtual Drummer and Bassist are switched on in their tabs)
    // an open drawer stays open while its riff is on show and its layer is still there (it's shown as the song is now)
    if (drawer != nullptr && (drawer->riffId != st.selRiff || ! drawer->stillThere() || (drawer->layer == LayerDrawer::riffFx && r.fxOff))) drawer = nullptr;
    if (drawer != nullptr) drawer->refresh();
    for (int i = 0; i < r.numLayers(); ++i) addAndMakeVisible (rows.add (new TrackRow (st, *this, i)));
    busRow = nullptr;
    if (! r.fxOff && ! editor) { busRow = std::make_unique<RiffFxRow> (st, *this); addAndMakeVisible (*busRow); }   // (RIFF FX on: its lane)
    for (auto* c : rows) if (auto* rb = dynamic_cast<RowBase*> (c)) rb->lanes = this;
    if (auto* rb = dynamic_cast<RowBase*> (busRow.get())) rb->lanes = this;
    riffFilterRow = nullptr; masterFilterRow = nullptr;
    if (editor)
    {   // 2.4.6: the RIFF FX and MASTER FX filter envelopes, as two slim lanes under the layers
        riffFilterRow = makeFilterRow (st, *this, false); addAndMakeVisible (*riffFilterRow);
        masterFilterRow = makeFilterRow (st, *this, true); addAndMakeVisible (*masterFilterRow);
        for (auto* c : { riffFilterRow.get(), masterFilterRow.get() }) if (auto* rb = dynamic_cast<RowBase*> (c)) rb->lanes = this;
    }
    if (editor) viewFrom = juce::jlimit (0.0, juce::jmax (0.0, totalBeats() - (viewBeats > 0 ? viewBeats : totalBeats())), viewFrom);
    addLayerBtn.setEnabled (r.numLayers() < kMaxLayers);
    addLayerBtn.hint = r.numLayers() == 0 ? "or press Record (R): your first take makes one" : juce::String();
    addLayerBtn.repaint();
    overlay.toFront (false);
    resized();
}

void LanesComponent::toggleDrawer (LayerDrawer::Kind kind, int layer)
{
    if (isDrawerOpen (kind, layer)) drawer = nullptr;
    else
    {
        drawer = LayerDrawer::make (st, kind, st.selRiff, layer, fxDevice);
        drawer->onHeightChanged = [this] { resized(); if (onHeightChanged) onHeightChanged(); };
        addAndMakeVisible (*drawer);
    }
    rebuild();   // (the keys show which drawer is open, and its lane is lit)
    if (drawer != nullptr && onShowArea)
    {   // the lane and its drawer
        const int row = rowOf (layer);
        auto area = drawer->getBounds();
        if (row >= 0 && row < rows.size()) area = area.getUnion (rows[row]->getBounds());
        else if (busRow != nullptr) area = area.getUnion (busRow->getBounds());
        onShowArea (area);
    }
    else if (onHeightChanged) onHeightChanged();
}

int LanesComponent::rowOf (int lane) const
{
    if (lane == LayerDrawer::drums) return drumRow;
    if (lane == LayerDrawer::bass) return bassRow;
    return lane >= 0 ? rows.size() - st.riff().numLayers() + lane : -1;   // (RIFF FX: its own lane, after the rows)
}

int LanesComponent::layerTop (int layer) const
{
    const int first = rows.size() - st.riff().numLayers();   // (the drum and bass lanes come first)
    int y = laneH() * (first + layer);
    if (drawer != nullptr && drawer->layer != LayerDrawer::riffFx && drawer->layer < layer) y += drawer->preferredHeight();   // (the drums' and bass's come first)
    return y;
}

void LanesComponent::setPlayhead (double progress, bool recording)
{
    if (std::abs (progress - overlay.progress) < 1e-4 && recording == overlay.rec) return;
    // 2.4.5: repaint only where the playhead was and where it is now, not the whole lane area every frame
    // (that made a tooltip over the lanes flicker while playing, on Windows)
    const auto strip = [this] (double p) -> juce::Rectangle<int>
    {
        if (p < 0) return {};
        const auto body = virtualBody (overlay.getLocalBounds().withTrimmedLeft (headW));
        const int x = body.getX() + (int) std::round (p * body.getWidth());
        return { x - 6, 0, 12, overlay.getHeight() };
    };
    const auto before = strip (overlay.progress);
    const bool recChanged = recording != overlay.rec;
    overlay.progress = progress; overlay.rec = recording;
    if (recChanged) { overlay.repaint(); return; }
    if (! before.isEmpty()) overlay.repaint (before);
    if (const auto now = strip (progress); ! now.isEmpty()) overlay.repaint (now);
}

void LanesComponent::paint (juce::Graphics& g)
{
    if (! editor || st.riff().numLayers() > 0) return;
    g.setColour (Theme::muted);
    g.setFont (Skin::font (13.0f));
    g.drawText ("No layers in this riff yet.", getLocalBounds().reduced (16), juce::Justification::centredLeft, true);
}

void LanesComponent::GhostLane::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    juce::Path outline, dashes;
    outline.addRoundedRectangle (r, 6.0f);
    const float dash[] = { 6.0f, 4.0f };
    juce::PathStrokeType (1.5f).createDashedStroke (dashes, outline, dash, 2);
    const auto c = (over && isEnabled() ? Theme::text : Theme::muted).withAlpha (isEnabled() ? 0.85f : 0.35f);
    g.setColour (c); g.fillPath (dashes);
    g.setFont (Skin::font (12.5f, true));
    g.drawText (Theme::label ("+ ADD LAYER"), r, hint.isEmpty() ? juce::Justification::centred : juce::Justification::centredLeft);
    if (hint.isNotEmpty())
    {
        g.setFont (Skin::font (12.0f));
        g.drawText (hint, r.withTrimmedLeft (130.0f), juce::Justification::centredLeft, true);
    }
}

void LanesComponent::resized()
{
    int y = 0;
    const int first = rows.size() - st.riff().numLayers();   // (the drum and bass lanes come first)
    overlay.hole = {};
    juce::ignoreUnused (first);
    const int drawerRow = drawer != nullptr ? rowOf (drawer->layer) : -1;
    for (int i = 0; i < rows.size(); ++i)
    {
        rows[i]->setBounds (0, y, getWidth(), laneH()); y += laneH();
        if (drawer != nullptr && i == drawerRow)
        {   // its drawer, under the layer's lane
            drawer->setBounds (0, y, getWidth(), drawer->preferredHeight());
            overlay.hole = drawer->getBounds();
            y += drawer->getHeight();
        }
    }
    overlay.bottom = y;
    closeDrawerKey.setVisible (false);
    if (busRow != nullptr) { busRow->setBounds (0, y, getWidth(), rowH()); y += rowH(); }
    for (auto* c : { riffFilterRow.get(), masterFilterRow.get() })
        if (c != nullptr) { c->setBounds (0, y, getWidth(), filterRowH); y += filterRowH; }
    if (drawer != nullptr && drawer->layer == LayerDrawer::riffFx)   // RIFF FX: under its lane
    {
        drawer->setBounds (0, y, getWidth(), drawer->preferredHeight());
        y += drawer->getHeight();
    }
    if (drawer != nullptr)
    {   // CLOSE, at its top right
        closeDrawerKey.setBounds (drawer->closeArea() + drawer->getPosition());
        closeDrawerKey.setVisible (true);
        closeDrawerKey.toFront (false);
    }
    addLayerBtn.setBounds (12, y + 8, getWidth() - 24, 36);
    overlay.setBounds (getLocalBounds());
}
