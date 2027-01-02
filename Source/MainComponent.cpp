// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FxEditor.h"
#include "AudioImport.h"
#include "Folders.h"
#include "CompEditor.h"
#include "PowerThrottling.h"
#include "Loudness.h"
#include "MidiLearn.h"
#include "LayerEditor.h"
#include "MainComponent.h"
#include "Comp.h"
#include "Diagnostics.h"
#include "ToneBrowser.h"
#include "KitManager.h"
#include "PluginScanner.h"
#include "Drums.h"
#include "DrumPatterns.h"
#include "MicAccess.h"
#include "StartScreen.h"
#include "Language.h"
#include "Recovery.h"
#include "ImportSummary.h"
#include "RiffImportDialogs.h"
#include "SongMidi.h"
#include "AutoParts.h"
#include "AiDrummer.h"
#include "Bass.h"
#include "Encoders.h"
#include "TapTempoWindow.h"
#include "RiffWorks.h"
#include "LookPanels.h"
#include "FxFrame.h"
#include "TakeStretch.h"
#include "ShareCloudForge.h"
#include "SendFeedback.h"
#include <BinaryData.h>

static juce::String currentAppVersion();

// ================================================================ monitor button (guitar icon)
// Bloom in the Window's MONITOR: a wide tile with a guitar, the name and On / Off.
static void paintMonitorTile (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool over, bool down)
{
    auto fill = on ? Theme::accent : down ? Theme::bg : over ? Theme::hover : Theme::panel2;
    if (on && over) fill = fill.brighter (0.1f);
    if (on && down) fill = fill.darker (0.2f);
    Skin::control (g, r, fill, on ? fill : Theme::line, on ? fill.darker (0.4f) : Theme::line2, 6.0f);
    const auto ink = on ? Theme::onAccent : Theme::text;
    // an acoustic guitar leaning to the right, drawn upright in a 24 x 24 box first
    juce::Path guitar, details;
    guitar.addRoundedRectangle (10.2f, -3.5f, 3.6f, 4.5f, 1.0f);    // head
    guitar.addRectangle (11.1f, 0.0f, 1.8f, 12.0f);                 // neck
    guitar.addEllipse (7.8f, 8.8f, 8.4f, 7.6f);                     // body
    guitar.addRoundedRectangle (8.7f, 12.0f, 6.6f, 6.0f, 2.0f);
    guitar.addEllipse (6.5f, 14.4f, 11.0f, 9.0f);
    details.addEllipse (10.3f, 13.9f, 3.4f, 3.4f);                  // sound hole
    details.addRoundedRectangle (9.8f, 19.3f, 4.4f, 1.2f, 0.6f);    // bridge
    const float size = juce::jmin (34.0f, r.getHeight() - 12.0f), s = size / 28.0f;
    const auto place = juce::AffineTransform::rotation (0.7f, 12.0f, 11.0f).translated (2.5f, 3.5f).scaled (s).translated (r.getX() + 10.0f, r.getCentreY() - size * 0.5f);
    g.setColour (ink);  g.fillPath (guitar, place);
    g.setColour (fill); g.fillPath (details, place);
    auto t = r.withTrimmedLeft (20.0f + size).withSizeKeepingCentre (juce::jmax (0.0f, r.getWidth() - 20.0f - size), 35.0f);
    g.setColour (ink);
    g.setFont (Skin::ui (14.0f, true)); g.drawText (TRANS ("Monitor"), t.removeFromTop (19.0f), juce::Justification::centredLeft);
    g.setFont (Skin::ui (12.0f));       g.drawText (on ? "On" : "Off", t, juce::Justification::centredLeft);
}

void MonitorButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1);
    if (Theme::soft()) { paintMonitorTile (g, r, getToggleState(), over, down); return; }
    if (Theme::modern()) { g.setColour (getToggleState() ? Theme::ok.withAlpha (0.12f) : Theme::panel2); g.fillRoundedRectangle (r, 7); }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 1.5f), 5);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3d3e44), 0, r.getY(), juce::Colour (0xff17181b), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5);
    }
    g.setColour (getToggleState() ? Theme::ok : juce::Colour (over ? 0xff8a8a8a : 0xff555555));
    g.drawRoundedRectangle (r, 5, getToggleState() ? 2.0f : 1.0f);
    // stylised guitar body
    const auto c = r.getCentre();
    const float s = r.getHeight() * 0.22f;
    juce::Path body;
    body.addEllipse (c.x - s * 1.2f, c.y + s * 0.1f, s * 2.4f, s * 2.0f);
    body.addEllipse (c.x - s * 0.9f, c.y - s * 1.2f, s * 1.8f, s * 1.6f);
    g.setColour (Theme::modern() ? (getToggleState() ? Theme::ok : Theme::text) : (getToggleState() ? juce::Colours::white : juce::Colour (0xffbdbdbd)));
    g.fillPath (body);
    g.fillRect (c.x - s * 0.18f, r.getY() + 4, s * 0.36f, c.y - r.getY() - 2);
    g.setColour (Theme::modern() ? Theme::panel2 : juce::Colour (0xff222222));
    g.fillEllipse (c.x - s * 0.35f, c.y + s * 0.55f, s * 0.7f, s * 0.7f);
}

void TurnButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, findColour (buttonColourId), over, down);
    const auto r = getLocalBounds().toFloat().reduced (4);
    const float s = juce::jmin (r.getWidth(), r.getHeight(), 18.0f) / 18.0f;
    juce::Path p;
    p.startNewSubPath (-3.5f, -7.5f); p.lineTo (-7.5f, -3.5f); p.lineTo (-3.5f, 0.5f);
    p.startNewSubPath (-7.0f, -3.5f); p.lineTo (2.5f, -3.5f);
    p.addCentredArc (2.5f, 1.25f, 4.75f, 4.75f, 0, 0, juce::MathConstants<float>::pi);
    p.lineTo (-2.5f, 6.0f);
    p.applyTransform (juce::AffineTransform::scale (redo ? -s : s, s).translated (r.getCentreX(), r.getCentreY() + 0.75f * s));
    g.setColour ((Theme::modern() ? Theme::text : Theme::keyText).withAlpha (isEnabled() ? 1.0f : 0.35f));
    g.strokePath (p, juce::PathStrokeType (2.1f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

static void setRecursiveNoFocus (juce::Component& c)
{
    for (auto* ch : c.getChildren())
    {
        if (dynamic_cast<juce::Button*> (ch) || dynamic_cast<juce::Slider*> (ch) || dynamic_cast<juce::ComboBox*> (ch))
            ch->setWantsKeyboardFocus (false);
        setRecursiveNoFocus (*ch);
    }
}

// Re-apply theme text colours to LCD-style fields (combo labels and editors cache them).
static void applyThemeText (juce::Component& c)
{
    for (auto* ch : c.getChildren())
    {
        if (auto* cb = dynamic_cast<juce::ComboBox*> (ch))
            cb->setColour (juce::ComboBox::textColourId, cb->getProperties()["lcd"] ? Theme::lcdText : Theme::text);
        else if (auto* te = dynamic_cast<juce::TextEditor*> (ch))
        {
            const auto col = te->getProperties()["lcd"] ? Theme::lcdText : te->getProperties()["notes"] ? Theme::notesText : Theme::text;
            te->setColour (juce::TextEditor::textColourId, col);
            te->applyColourToAllText (col, true);
        }
        applyThemeText (*ch);
    }
}

static constexpr int kNoArm = 999;                     // ARM: NONE
// 0 dB. Until 2.3.3 the default was -5 dB, because the output limiter (juce::dsp::Limiter) added about
// +4.75 dB of its own; the limiter that replaced it (PeakLimiter.h) adds nothing, so 0 dB sounds the same.
static constexpr double kDefaultMasterGain = 1.0;
static constexpr double kOldDefaultMasterGain = 0.5623;

// GLOW is remembered separately for Bloom in the Window, where it starts off: halos wash out its light greys.
static juce::String glowKey() { return Theme::soft() ? "glowOnBloom" : "glowOn"; }

// 2.4.4: the user guide, from HELP / SUPPORT
static constexpr const char* kUserGuide = "https://webdevhero2010.github.io/RiffForge/#help";
// the RiffForge Discord, from the ? key's menu (the same invite as SETTINGS > Community)
static constexpr const char* kDiscord = "https://discord.gg/MGCbetZPn8";

// The ? key (HELP / SUPPORT) opens a menu: the user guide, or the Discord. Each item shows its icon in the menu's text colour.
static void showHelpMenu (juce::Component& key, std::function<void()> sendFeedback)
{
    const auto c = key.getLookAndFeel().findColour (juce::PopupMenu::textColourId);
    auto icon = [c] (const char* name)
    {
        const auto& k = Skin::keyIcon (name);
        auto d = std::make_unique<juce::DrawablePath>();
        d->setPath (k.path);
        if (k.filled) d->setFill (c);
        else
        {
            d->setFill (juce::Colours::transparentBlack);
            d->setStrokeFill (c);
            d->setStrokeType (juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        return d;
    };
    juce::PopupMenu m;
    juce::PopupMenu::Item guide (Theme::label ("User guide")), discord (Theme::label ("RiffForge Discord"));
    guide.setImage (icon ("guide")).setAction ([] { juce::URL (kUserGuide).launchInDefaultBrowser(); });
    discord.setImage (icon ("discord")).setAction ([] { juce::URL (kDiscord).launchInDefaultBrowser(); });
    juce::PopupMenu::Item feedback (Theme::label ("Send feedback..."));
    feedback.setImage (icon ("guide")).setAction (std::move (sendFeedback));
    m.addItem (std::move (guide));
    m.addItem (std::move (discord));
    m.addSeparator();
    m.addItem (std::move (feedback));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&key));
}

// 2.4.4: SETTINGS is a cog at the end of the tabs (it's still the tab called SETTINGS, for showTab)
class CogTabButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        getProperties().set ("ownLight", true);   // its light sits in the cog's middle, not at the edge
        getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), over, down);
        const auto c = getLocalBounds().toFloat().getCentre().translated (0, -0.5f);
        const float outer = 12.0f, inner = 9.2f, hole = 5.2f;
        juce::Path cog;
        const int teeth = 8;
        for (int i = 0; i < teeth * 2; ++i)
        {
            const float a0 = juce::MathConstants<float>::twoPi * (float) i / (teeth * 2) - 0.12f, a1 = a0 + juce::MathConstants<float>::twoPi / (teeth * 2) + 0.12f;
            const float rad = (i % 2 == 0) ? outer : inner;
            const auto p0 = c.getPointOnCircumference (rad, a0), p1 = c.getPointOnCircumference (rad, a1);
            if (i == 0) cog.startNewSubPath (p0); else cog.lineTo (p0);
            cog.lineTo (p1);
        }
        cog.closeSubPath();
        cog.addEllipse (c.x - hole, c.y - hole, hole * 2, hole * 2);
        cog.setUsingNonZeroWinding (false);
        g.setColour (getToggleState() ? (Theme::modern() ? Theme::accent : Theme::lcd) : Theme::modern() ? Theme::text : juce::Colour (0xffd9d4c7));
        g.fillPath (cog);

        // the tab light: a round lamp set into the cog's middle
        auto& p = getProperties();
        const bool on = (bool) p["engaged"];
        const auto lc = p.contains ("engagedColour") ? juce::Colour ((juce::uint32) (juce::int64) p["engagedColour"]) : Theme::ok;
        auto lamp = juce::Rectangle<float> (hole * 2 - 2.6f, hole * 2 - 2.6f).withCentre (c);
        if (on && Theme::glow() > 0)
            for (int i = 3; i >= 1; --i) { g.setColour (lc.withAlpha ((0.10f + 0.2f * Theme::glow()) / (float) i)); g.fillEllipse (lamp.expanded ((float) i * 1.6f)); }
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillEllipse (lamp.expanded (0.8f));
        const auto base = on ? lc : juce::Colour (0xff5a5a5a);
        g.setGradientFill (juce::ColourGradient (base.brighter (on ? 0.5f : 0.2f), lamp.getCentreX() - 1.5f, lamp.getY() + 1.5f, base.darker (0.35f), lamp.getCentreX(), lamp.getBottom(), true));
        g.fillEllipse (lamp);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.55f : 0.2f));
        g.fillEllipse (lamp.getX() + lamp.getWidth() * 0.28f, lamp.getY() + lamp.getHeight() * 0.18f, lamp.getWidth() * 0.3f, lamp.getHeight() * 0.22f);
    }
};

static void ledKey (juce::TextButton& b, juce::Colour c = Theme::rec)
{
    b.getProperties().set ("led", true);
    b.getProperties().set ("ledColour", (juce::int64) c.getARGB());
}

// ================================================================ panel style picker (call-out)
namespace
{
class PanelPicker : public juce::Component
{
public:
    std::function<void (Theme::PanelStyle, int)> onChange;
    PanelPicker()
    {
        const char* names[] = { "SOLID", "GLASS", "FROSTED" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = buttons.add (new juce::TextButton (names[i]));
            b->setRadioGroupId (91);
            b->setClickingTogglesState (true);
            b->setToggleState ((int) Theme::panelStyle == i, juce::dontSendNotification);
            b->onClick = [this] { changed(); };
            addAndMakeVisible (b);
        }
        buttons[0]->setTooltip ("Solid panels");
        buttons[1]->setTooltip ("See-through glass panels");
        buttons[2]->setTooltip ("Frosted glass: the background shows through, blurred");
        amount.setSliderStyle (juce::Slider::LinearHorizontal);
        amount.setRange (10, 80, 1);
        amount.setValue (Theme::seeThrough, juce::dontSendNotification);
        amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
        amount.setTextValueSuffix (" %");
        amount.onValueChange = [this] { changed(); };
        label.setText ("SEE-THROUGH", juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, Theme::muted);
        addAndMakeVisible (amount);
        addAndMakeVisible (label);
        hint.setFont (juce::FontOptions (11.5f));
        hint.setColour (juce::Label::textColourId, Theme::muted);
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
        update();
        setSize (300, 150);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        auto row = r.removeFromTop (28);
        const int w = (row.getWidth() - 12) / 3;
        for (auto* b : buttons) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (6); }
        r.removeFromTop (10);
        label.setBounds (r.removeFromTop (16));
        amount.setBounds (r.removeFromTop (26));
        r.removeFromTop (4);
        hint.setBounds (r);
    }
private:
    int selected() const { for (int i = 0; i < buttons.size(); ++i) if (buttons[i]->getToggleState()) return i; return 0; }
    void changed() { update(); if (onChange) onChange ((Theme::PanelStyle) selected(), (int) amount.getValue()); }
    void update()
    {
        const bool solid = selected() == 0;
        amount.setEnabled (! solid);
        label.setAlpha (solid ? 0.4f : 1.0f);
        hint.setText (solid ? "Panels are solid." : Theme::animated() ? "The animation shows through the panels."
                                                                     : "The theme's colours glow softly through the panels.",
                      juce::dontSendNotification);
    }
    juce::OwnedArray<juce::TextButton> buttons;
    juce::Slider amount;
    juce::Label label, hint;
};
}

// ================================================================ construction
MainComponent::MainComponent (AudioEngine& e, juce::ApplicationProperties& props) : engine (e), st (e, props)
{
    Recovery::setChosenFolder (Folders::chosen (st.props.getUserSettings(), Folders::recoveryKey));   // (before the launch looks for a copy)
    footSwitch = std::make_unique<FootSwitch> (engine.deviceManager, props.getUserSettings());
    footSwitch->onAction = [this] (FootSwitch::Action a) { footAction (a); };
    // 2.4.5: MIDI learn (on the foot switch's MIDI input)
    MidiLearn::get().setSettings (props.getUserSettings());
    footSwitch->onControl = [] (const juce::MidiMessage& m) { return MidiLearn::get().handle (m); };
    MidiLearn::get().onMessage = [this] (const juce::String& msg) { toast.show (msg); };
    MidiLearn::get().hasInput = [this] { return footSwitch != nullptr && footSwitch->input().isNotEmpty(); };
    st.footSwitch = footSwitch.get();
    {
        const int saved = props.getUserSettings()->getIntValue ("theme", (int) Theme::Style::og);
        Theme::panelStyle = (Theme::PanelStyle) juce::jlimit (0, 2, props.getUserSettings()->getIntValue ("panelStyle", 0));
        Theme::seeThrough = juce::jlimit (10, 80, props.getUserSettings()->getIntValue ("seeThrough", 55));
        auto style = Theme::Style::og;
        for (auto s : Theme::allStyles()) if ((int) s == saved) style = s;
        Theme::apply (style);
    }
    look.refresh();
    setLookAndFeel (&look);
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    st.project = Project::createDefault();
    st.selRiff = st.project.riffs.front().id;
    engine.setProject (&st.project);
    engine.setInputGain ((float) props.getUserSettings()->getDoubleValue ("inputGain", 1.0));
    {   // the old -5 dB default moves to the new 0 dB one, once (a GAIN someone set themselves stays)
        auto* s = props.getUserSettings();
        if (! s->getBoolValue ("masterGainLimiter233", false))
        {
            if (std::abs (s->getDoubleValue ("masterGain", kOldDefaultMasterGain) - kOldDefaultMasterGain) < 0.002) s->setValue ("masterGain", kDefaultMasterGain);
            s->setValue ("masterGainLimiter233", true);
        }
    }
    engine.setMasterGain ((float) props.getUserSettings()->getDoubleValue ("masterGain", kDefaultMasterGain));
    engine.setClickLevel ((float) props.getUserSettings()->getDoubleValue ("clickLevel", 0.5));
    engine.setCountOnSticks (props.getUserSettings()->getBoolValue ("countInSticks", false));
    tSticks.setToggleState (engine.getCountOnSticks(), juce::dontSendNotification);

    recent.setMaxNumberOfItems (10);
    recent.restoreFromString (props.getUserSettings()->getValue ("recentProjects"));
    for (auto& name : recent.getAllFilenames())   // RiffWorks songs listed by 2.3.0
        if (! juce::File (name).hasFileExtension ("riffforge")) recent.removeFile (juce::File (name));

    st.onDirty = [this] { updateTitle(); };
    st.refresh = [this] (int f) { refresh (f); };
    st.toast = [this] (const juce::String& m, const juce::String& a, std::function<void()> fn) { toast.show (m, a, std::move (fn)); };
    st.toastWithUndo = [this] (const juce::String& m) { sayWithUndo (m); };
    st.undo = [this] (bool redo) { undo (redo); };
    st.history.reset (st);
    st.selectRiff = [this] (const juce::String& id) { selectRiff (id); };
    st.playSong = [this] (int b) { playSong (b); };
    st.transport = [this] (AppState::Transport t)
    {
        if (engine.isRecording()) return;
        const int b = currentBlock(), n = (int) st.project.song.size();
        switch (t)
        {
            case AppState::songPlayPause: if (n > 0) toggleSongPause(); else st.say ("The song is empty - add riffs to it first"); break;
            case AppState::songBack:      songPaused = {}; if (n > 0) playSong (juce::jmax (0, b - 1)); break;
            case AppState::songNext:      songPaused = {}; if (b + 1 < n) playSong (b + 1); break;
            case AppState::riffPlayStop:  rPlay.onClick(); break;
        }
    };
    timeline.onSeek = [this] (double s, bool done) { seekSong (s, done); };
    addChildComponent (songTimer);
    songTimer.onHideToggle = [this] { Theme::songLaneShown = ! Theme::songLaneShown; lookChanged (true); resized(); repaint(); };
    songTimer.onStyleChosen = [this] (int s) { Theme::songTimer = s; lookChanged (true); };
    st.showTab = [this] (const juce::String& n) { showTab (n); };
    st.switchOn = [this] (const juce::String& what)   // + DRUMMER / + BASSIST under the lanes
    {
        if (what == "bass") { bassPanel->switchOn(); return; }   // (as its ON switch: it writes a line if there's none)
        st.riff().drums.enabled = true;
        st.changed (R_EDITOR | R_DRUMS);
    };
    st.importAudio = [this] (const juce::File& f, int layer)
    {
        showTab ("LAYERS");
        lanes.importAudio (f, layer);
    };
    st.openLayerEditor = [this] (int layer) { openLayerEditor (layer); };
    st.openComp = [this] (int layer)
    {
        showTab ("LAYERS");   // (the box opens next to the layer's lane, once it's on screen)
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), layer] { if (sp) sp->lanes.openComp (layer); });
    };

    engine.onTransportChanged = [this] { refresh (R_TRANSPORT); };
    engine.onClockMismatch = [this] (double reported, double measured)
    {   // beta 4: a driver that says one rate while the hardware runs at another (recordings come out at the wrong pitch)
        const auto real = juce::String ((int) AudioEngine::nearestStandardRate (measured));
        Diagnostics::log ("Audio device clock: the driver says " + juce::String ((int) reported) + " Hz, but it runs at about "
                          + juce::String (measured, 0) + " Hz (" + real + " Hz). If takes play out of tune elsewhere, this is why.");
        // (a warning box that has to be answered: takes recorded meanwhile come out out of tune)
        const auto said = juce::String ((int) reported);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
            .withTitle ("Your audio device is running at the wrong speed")
            .withMessage ("Your audio device says it runs at " + said + " Hz, but it's really running at about " + real + " Hz.\n\n"
                          "Anything you record like this will sound out of tune (higher or lower) when it's played anywhere else.\n\n"
                          "RiffForge already restarted the device once, and it's still wrong. Press Restart audio device to try again: "
                          "some drivers start at the wrong speed now and then.\n\n"
                          #if JUCE_WINDOWS
                          "If it keeps happening: open Windows Sound settings, choose the device (output and input), and set its Format to "
                          + said + " Hz. If it already says " + said + " Hz, another app is probably using the device too (Discord, Zoom, a browser): "
                          "close it, or set its audio devices (or Windows' default device) to another device, then restart RiffForge.\n"
                         #elif JUCE_MAC
                          "If it keeps happening: open Audio MIDI Setup, choose the device, and set its Format to " + said + " Hz. Then restart RiffForge.\n"
                         #else
                          "If it keeps happening: set the device to " + said + " Hz in your system's sound settings, then restart RiffForge.\n"
                         #endif
                          "Or pick " + real + " Hz in RiffForge's Settings.")
            .withButton ("Restart audio device").withButton ("Open Settings").withButton ("I understand")
            .withAssociatedComponent (this),
            [sp = juce::Component::SafePointer<MainComponent> (this), via = AudioEngine::nearestStandardRate (measured)] (int r)
            {   // (buttons: 1, 2, then 0 for the last)
                if (! sp) return;
                if (r == 1) { Diagnostics::log ("Audio device clock: restarting the device (asked from the warning)"); sp->engine.restartDevice (via); }
                else if (r == 2) sp->showTab ("SETTINGS");
            });
    };
    engine.onPluginsChanged = [this] { refresh (R_PLUGINS); };
    engine.onTakeRecorded = [this] (juce::String riffId, int track, juce::String id, juce::String old)
    {
        auto* r = st.project.findRiff (riffId);
        // 2.4.6: the layers that recorded along with the armed one are in the same step: "Lead, Bass and Vocals"
        juce::StringArray names;
        if (r != nullptr)
        {
            names.add (r->layerName (track));
            for (int layer : engine.alsoRecorded()) names.add (r->layerName (layer));
        }
        const auto last = names.size() > 1 ? names[names.size() - 1] : juce::String();
        if (names.size() > 1) names.remove (names.size() - 1);
        const auto layers = names.joinIntoString (", ") + (last.isNotEmpty() ? " and " + last : juce::String());
        st.history.name ("Record " + layers);
        st.changed (R_EDITOR | R_RIFFS, false);   // (the engine plays it already)
        if (pendingPunch.from < pendingPunch.to && pendingPunch.riffId == riffId && old.isNotEmpty())
        {
            punchIn (riffId, track, id, old);
            return;
        }
        sayWithUndo ("Recorded " + (r ? layers + " on " + r->name : juce::String()));
    };

    // ---------------- SONG section
    bRewind.setTooltip (TRANS ("Back to the start of the song"));
    bSongStop.setTooltip (TRANS ("Stop (Esc)"));
    bSongPlay.setTooltip (TRANS ("Play or pause the song (play again carries on where it paused; stop goes back to the start)"));
    bForward.setTooltip (TRANS ("Skip to the next block of the song"));
    bRewind.onClick = [this] { songPaused = {}; if (engine.isPlaying() && engine.mode() == PlayMode::song) playSong (0); else { engine.stop(); { timeline.setPlayhead (0); songTimer.setTime (timeline.playheadSeconds()); } } };
    bSongStop.onClick = [this] { songPaused = {}; engine.stop(); };
    bSongPlay.onClick = [this] { toggleSongPause(); };
    bForward.onClick = [this] { songPaused = {}; const int b = currentBlock(); if (b + 1 < (int) st.project.song.size()) playSong (b + 1); };
    bNew.onClick = [this] { cmdNew(); };
    bRecents.onClick = [this] { showRecentsWindow(); };
    bRecents.setTooltip (TRANS ("Your recent songs: open one, show it in its folder, or tidy the list"));
    bOpen.onClick = [this] { cmdOpen(); };
    bSave.onClick = [this] { cmdSave (false); };
    bSaveAs.onClick = [this] { cmdSave (true); };
    bMix.onClick = [this] { cmdExport(); };
    bHelp.onClick = [this] { showHelpMenu (bHelp, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp) sp->showSendFeedback(); }); };
    bRef.onClick = [this] { if (bRef.popup) showReferenceMenu(); else toggleReference(); };
    bRef.setTooltip ("REFERENCE TRACK: a finished song to compare yours with. Click to load one; then click to switch between your song and it "
                     "(it plays from the same place, as loud as your mix). Right-click for more");
    bHelp.setTooltip (TRANS ("Help and feedback: the RiffForge user guide, the RiffForge Discord, or send feedback to the RiffForge team"));
    bNew.setTooltip (TRANS ("New project (Ctrl/Cmd+N)")); bOpen.setTooltip (TRANS ("Open project (Ctrl/Cmd+O)")); bSave.setTooltip (TRANS ("Save (Ctrl/Cmd+S)"));
    bMix.setTooltip (TRANS ("Render the song to WAV / FLAC / OGG, with optional stems (Ctrl/Cmd+E)"));
    {
        // The file keys carry icons, in three bars: NEW | RECENTS | OPEN, SAVE | SAVE AS..., and MIX DOWN in the
        // accent colour. HELP / SUPPORT is a ? key with a menu arrow at the end of the row.
        const std::pair<juce::TextButton*, const char*> icons[] { { &bNew, "new" }, { &bRecents, "recents" }, { &bOpen, "open" }, { &bSave, "save" },
                                                                 { &bSaveAs, "saveAs" }, { &bMix, "mixDown" }, { &bRef, "reference" }, { &bHelp, "help" } };
        for (auto& [b, icon] : icons) b->getProperties().set ("icon", icon);
        for (auto* b : { &bNew, &bRecents, &bOpen, &bSave, &bSaveAs }) b->getProperties().set ("joined", true);
        bNew.setConnectedEdges (juce::Button::ConnectedOnRight);
        bRecents.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        bOpen.setConnectedEdges (juce::Button::ConnectedOnLeft);
        bSave.setConnectedEdges (juce::Button::ConnectedOnRight);
        bSaveAs.setConnectedEdges (juce::Button::ConnectedOnLeft);
        bMix.getProperties().set ("hot", true);
        bHelp.getProperties().set ("iconOnly", true);
        bHelp.getProperties().set ("menuArrow", true);
        bHelp.getProperties().set ("iconSize", 19);   // (the ? only fills the middle of its grid)
        // REF and the timeline's VERSION key sit above UNDO / REDO, like HISTORY: icon, name, then a lamp (REF, lit while
        // the reference plays) or a menu arrow
        ledKey (bRef, Theme::ok);
        timeline.versionBtn.getProperties().set ("icon", "versions");
        timeline.versionBtn.getProperties().set ("menuArrow", true);
        for (auto* b : std::initializer_list<juce::TextButton*> { &bRef, &timeline.versionBtn }) b->getProperties().set ("leftAligned", true);
    }
    masterKnob = std::make_unique<Knob> ("Gain", 0.0, 1.6, 0.001, kDefaultMasterGain, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; });
    masterKnob->setValue (engine.getMasterGain());
    masterKnob->onChange = [this] (double v) { engine.setMasterGain ((float) v); st.props.getUserSettings()->setValue ("masterGain", v); };
    MidiLearn::get().add (masterKnob->getSlider(), "master", "MASTER gain");
    for (auto* c : std::initializer_list<juce::Component*> { &bRewind, &bSongStop, &bSongPlay, &bForward, &bNew, &bRecents, &bOpen, &bSave, &bSaveAs, &bMix, &bRef, &bHelp,
                                                             &timeline, &timeline.versionBtn, masterKnob.get(), &vuL, &vuR })
        addAndMakeVisible (c);

    // ---------------- RIFFS section
    bImport.onClick = [this] { cmdImport(); };
    bCreate.onClick = [this] { createRiff(); };
    bDelete.onClick = [this] { deleteRiff(); };
    bExportRiff.onClick = [this] { cmdShareRiff(); };
    bDuplicate.onClick = [this] { duplicateRiff(); };
    // 2.4.5: SORT tidies the riff bank: by name, in song order, or just closing the gaps
    bSortRiffs.setTooltip (TRANS ("Tidy the riff bank: sort the riffs by name or song order, or close the gaps. One Undo puts it back"));
    bSortRiffs.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader (TRANS ("Sort the riff bank (no gaps)"));
        m.addItem (1, "By name (Riff 2 before Riff 10)", st.project.riffs.size() > 1);
        m.addItem (2, "By song order (riffs not in the song go last)", st.project.riffs.size() > 1);
        m.addItem (3, "Close gaps only (keep the order)", ! st.project.riffs.empty());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bSortRiffs),
                         [sp = juce::Component::SafePointer<MainComponent> (this)] (int r)
                         {
                             if (sp == nullptr || r == 0) return;
                             sp->st.sortRiffs (r == 1 ? Project::RiffSort::byName : r == 2 ? Project::RiffSort::bySong : Project::RiffSort::closeGaps);
                         });
    };
    bImport.setTooltip (TRANS ("Bring riffs (with their tracks) in from another project or a shared riff file"));
    bExportRiff.setTooltip (TRANS ("Save the selected riff as its own file to send to a bandmate"));
    grid.onCreate = [this] { createRiff(); };
    gridScroll.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gridScroll.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    gridScroll.getProperties().set ("knob", "black");
    gridScroll.getProperties().set ("ticks", true);
    gridScroll.setTooltip (TRANS ("Scroll the riff bank"));
    gridScroll.onValueChange = [this] { grid.setRowOffset ((int) std::lround (gridScroll.getValue())); updateRiffPager(); };
    // 2.4.4: double-click a riff to play it (another one while it plays: that one instead)
    grid.onPlay = [this] (const juce::String& id)
    {
        if (st.selRiff != id && st.selectRiff) st.selectRiff (id);
        songPaused = {};
        playRiff();
    };
    grid.onScrolled = [this] { gridScroll.setValue (grid.getRowOffset(), juce::dontSendNotification); updateRiffPager(); };
    bRiffUp.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb2"));
    bRiffDown.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xbc"));
    bRiffUp.setTooltip (TRANS ("The previous page of riffs"));
    bRiffDown.setTooltip (TRANS ("The next page of riffs"));
    bRiffUp.onClick = [this] { grid.pageBy (-1); };
    bRiffDown.onClick = [this] { grid.pageBy (1); };
    riffPage.setJustificationType (juce::Justification::centred);
    riffPage.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    riffPage.setInterceptsMouseClicks (false, false);
    for (auto* c : std::initializer_list<juce::Component*> { &bImport, &bCreate, &bDelete, &bExportRiff, &bDuplicate, &bSortRiffs, &grid, &gridScroll, &bRiffUp, &bRiffDown, &riffPage }) addAndMakeVisible (c);

    // ---------------- RIFF RECORDER section
    rStop.setTooltip (TRANS ("Stop (Esc)")); rPlay.setTooltip (TRANS ("Loop the selected riff (Space)")); rRec.setTooltip (TRANS ("Record the armed track (R)"));
    rStop.onClick = [this] { engine.stop(); };
    rPlay.onClick = [this] { if (engine.isPlaying() && engine.mode() == PlayMode::loop) engine.stop(); else { songPaused = {}; playRiff(); } };
    rRec.onClick = [this] { toggleRecord(); };
    riffName.getProperties().set ("lcd", true);
    riffName.setFont (Skin::mono (13.0f));
    riffName.setColour (juce::TextEditor::textColourId, Theme::lcdText);
    riffName.setIndents (6, 4);
    riffName.onReturnKey = riffName.onFocusLost = [this]
    {
        auto t = riffName.getText().trim();
        st.riff().name = t.isEmpty() ? "Riff" : t;
        st.changed (R_RIFFS | R_SONG | R_DRUMS, false);
        if (riffName.hasKeyboardFocus (false)) grabKeyboardFocus();
    };
    tempo.setTooltip (TRANS ("Tempo - drag or scroll (hold Shift for 0.1 steps), or double-click to type one like 117.25"));
    tempo.onChange = [this] (double v) { setBpm (v); };
    length.setTooltip (TRANS ("Riff length in bars"));
    length.onChange = [this] (double v) { st.riff().bars = (int) v; fitWholeRiff (st.riff().drums, (int) v); st.changed (R_EDITOR | R_RIFFS | R_SONG | R_DRUMS); };
    signature.setTooltip (TRANS ("Beats per bar"));
    signature.onChange = [this] (double v) { setMeter ((int) v); };
    riffGain.setTooltip (TRANS ("RIFF GAIN: the whole riff louder or softer, after its RIFF FX, without changing its mix (drag or scroll, Shift for 0.1 dB, double-click to type)"));
    riffGain.onChange = [this] (double v) { st.riff().gain = juce::Decibels::decibelsToGain ((float) v); st.changed (0); };
    for (auto* cb : { &leadIn, &armSel, &takesSel }) cb->getProperties().set ("lcd", true);
    sigUnit.setTooltip (TRANS ("The bottom number: beats are quarter notes (/4), eighths (/8) or 16ths (/16). The tempo always counts quarter notes"));
    sigUnit.onChange = [this] (double v) { setUnit (4 << juce::jlimit (0, 2, (int) v)); };
    leadIn.addItem (TRANS ("NONE"), 1);
    for (int b = 1; b <= 4; ++b) leadIn.addItem (juce::String (b) + (b == 1 ? " BAR" : " BARS"), b + 1);   // (short: the STICKS key sits beside it)
    leadIn.setTooltip (TRANS ("Count you in before recording starts (on the click, or on the drummer's sticks: STICKS)"));
    leadIn.onChange = [this] { st.project.countInBars = leadIn.getSelectedId() - 1; st.changed (0, false); };
    takesSel.addItem (TRANS ("SINGLE"), 1); takesSel.addItem (TRANS ("LOOP"), 2);
    takesSel.setTooltip ("SINGLE: record one pass of the riff.\n"
                         "LOOP: keep recording pass after pass until you press stop. The first take goes on the armed layer "
                         "and each extra take on a new layer. MUTE (next to it) mutes the takes so you only hear the riff; "
                         "turn it off to hear each take while you record the next.");
    takesSel.onChange = [this]
    {
        st.project.loopTakes = takesSel.getSelectedId() == 2;
        st.changed (0, false);
        resized();   // MUTE shows next to LOOP
    };
    ledKey (tSticks, Theme::accent);
    tSticks.setClickingTogglesState (false);
    tSticks.setTooltip (TRANS ("Count in on the drummer's sticks (lit), or on the click"));
    tSticks.onClick = [this]
    {
        const bool on = ! tSticks.getToggleState();
        tSticks.setToggleState (on, juce::dontSendNotification);
        engine.setCountOnSticks (on);
        st.props.getUserSettings()->setValue ("countInSticks", on);
    };
    ledKey (tLoopMute, Theme::accent);
    tLoopMute.setClickingTogglesState (false);
    tLoopMute.setTooltip ("Loop recording: mute the takes (lit) so you only hear the riff, or hear each take while you record "
                          "the next. Works while you're recording, too: it mutes or unmutes the takes so far. Key: H");
    tLoopMute.onClick = [this] { setLoopMute (! st.project.loopMuteTakes); };
    engine.onLoopTake = [this] (juce::String riffId, int track, int pass, juce::String id) { loopTake (riffId, track, pass, id); };
    engine.onLoopFinished = [this] (juce::String riffId, int track, int takes) { loopFinished (riffId, track, takes); };
    armSel.onChange = [this] { const int id = armSel.getSelectedId(); st.arm (id == kNoArm ? -1 : id - 1); refresh (R_EDITOR); };
    ledKey (tMetro, Theme::ok);
    tMetro.setClickingTogglesState (false);
    tMetro.onClick = [this] { st.project.metronome = ! st.project.metronome; st.changed (R_TRANSPORT); };
    tTap.onClick = [this] { showTapTempo(); };
    tTap.setTooltip (TRANS ("Open the Tap Tempo window: tap along to set the tempo"));
    notes.setMultiLine (true, true);
    notes.setReturnKeyStartsNewLine (true);
    notes.getProperties().set ("notes", true);
    notes.setColour (juce::TextEditor::textColourId, Theme::notesText);
    notes.setFont (juce::FontOptions (13.0f));
    notes.setTextToShowWhenEmpty ("Enter notes here", Theme::notesText.withAlpha (0.45f));
    notes.onTextChange = [this] { st.riff().notes = notes.getText(); st.changed (0, false); };
    notes.onEscapeKey = [this] { grabKeyboardFocus(); };

    lanesView.setViewedComponent (&lanes, false);
    lanesView.setScrollBarsShown (true, false);
    ampPanel = std::make_unique<AmpPanel> (st);
    pluginPanel = std::make_unique<PluginPanel> (st);
    // the layers' own plugins (PLUGINS drawer under a lane): their windows are kept with the PLUGINS tab's
    st.openPluginEditor = [this] (juce::AudioProcessor* p) { pluginPanel->openProcessorEditor (p); };
    st.closePluginEditor = [this] (juce::AudioProcessor* p) { pluginPanel->closeEditorFor (p); };
    st.scanPlugins = [this] { pluginPanel->showScanner(); };
    st.choosePlugin = [this] (juce::Component& anchor, std::function<void (const juce::PluginDescription&)> picked) { pluginPanel->chooseEffect (anchor, std::move (picked)); };
    engine.onLayerPluginsChanged = [this] { lanes.layerPluginsChanged(); if (layerEditor != nullptr) layerEditor->lanes.layerPluginsChanged(); };
    // The lanes' plugins load one at a time, and each holds the window up while it does: say which one, and how far it is
    engine.onLayerPluginLoad = [this]
    {
        const auto load = engine.layerPluginLoad();
        if (load.total == 0) { if (std::exchange (pluginNote, false)) busyNote.setVisible (false); return; }
        pluginNote = true;
        // (the message card: one plugin just says so, several show how far it is)
        if (load.total == 1) busyNote.show (*this, "Loading " + load.name + "...", "Plugins take a moment to load. RiffForge isn't frozen.");
        else busyNote.show (*this, "Loading plugins", load.name, (float) load.done / (float) load.total, juce::String (load.done + 1) + " of " + juce::String (load.total));
    };
    engine.onLayerPluginGone = [this] (juce::AudioPluginInstance* p) { pluginPanel->closeEditorFor (p); };
    // 2.4.5 (issue #23): closing a song's plugins holds the window up too: the same card, saying so
    engine.onPluginClose = [this]
    {
        const auto c = engine.pluginClose();
        if (c.total == 0) { if (std::exchange (pluginNote, false)) busyNote.setVisible (false); return; }
        pluginNote = true;
        if (c.total == 1) busyNote.show (*this, "Closing " + c.name + "...", "Plugins take a moment to close. RiffForge isn't frozen.");
        else busyNote.show (*this, "Closing plugins", c.name, (float) c.done / (float) c.total, juce::String (c.done + 1) + " of " + juce::String (c.total));
    };
    engine.parkedPlugin = [this] (const juce::String& uid) { return st.history.parked (uid); };
    lanes.onHeightChanged = [this] { sizeLanes(); };
    lanes.onShowArea = [this] (juce::Rectangle<int> a)
    {
        sizeLanes();
        const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
        if (maxY == 0) return;
        int y = lanesView.getViewPositionY();
        if (a.getHeight() >= lanesView.getHeight() || a.getY() < y) y = a.getY();
        else if (a.getBottom() > y + lanesView.getHeight()) y = a.getBottom() - lanesView.getHeight();
        laneScroll.setValue ((double) juce::jlimit (0, maxY, y) / maxY);
    };
    // plugins are examined in a separate scanner process, so one that crashes can't take RiffForge down
    engine.knownPlugins.setCustomScanner (PluginScan::makeOutOfProcessScanner (juce::File::getSpecialLocation (juce::File::currentExecutableFile)));
    drumPanel = std::make_unique<DrumPanel> (st);
    drumPanel->onMoreKits = [this] { showKitManager(); };
    ampPanel->onBrowseTones = [this] (const juce::String& tab) { showToneBrowser (tab); };
    T3k::Session::get().onPicked = [this] (juce::String toneId)
    {
        // a tone picked in TONE3000's own catalogue page: fetch it into the library
        st.say ("Getting your tone from TONE3000...");
        juce::Component::SafePointer<MainComponent> safe (this);
        T3k::Session::get().request ("/tones/" + toneId, {}, [safe] (juce::var json, juce::String err)
        {
            if (safe == nullptr) return;
            if (err.isNotEmpty()) { safe->st.toast ("Couldn't get that tone: " + err, {}, {}); return; }
            const auto tone = T3k::parseTone (json.hasProperty ("data") && json["data"].isObject() ? json["data"] : json);
            T3k::Session::get().download (tone, [safe, tone] (juce::String id, juce::String e)
            {
                if (safe == nullptr) return;
                if (id.isEmpty()) { safe->st.toast ("Couldn't get " + tone.title + ": " + e, {}, {}); return; }
                const auto info = ToneLibrary::get().find (id);
                if (! info) return;
                const auto slot = info->type == "ir" ? juce::String ("cab") : juce::String ("amp");
                safe->st.toast ("Added " + tone.title + " to your tones", slot == "cab" ? "USE AS CAB" : "USE AS AMP",
                                [safe, i = *info, slot] { if (safe) safe->useTone (i, slot); });
            });
        });
    };
    drumPanel->onChooseDrumPlugin = [this] { chooseDrumPlugin(); };
    drumPanel->onOpenDrumPlugin = [this]
    {
        if (auto* p = engine.getDrumPlugin()) pluginPanel->openProcessorEditor (p);
        else st.say (st.project.drumPlugin.name + " isn't loaded on this computer");
    };
    drumPanel->onDrumPluginOff = [this]
    {   // another kit was picked: unload the plugin (big samplers hold a lot of memory)
        parkDrumPlugin();
        if (auto* p = engine.getDrumPlugin()) pluginPanel->closeEditorFor (p);
        engine.clearDrumPlugin();
        st.project.drumPlugin = {};
    };
    engine.onKitMessage = [this] (const juce::String& m) { st.say (m); };
    for (auto& k : KitLibrary::catalogue()) kitStates[k.id] = KitLibrary::get().status (k.id).state;
    kitWatcher.fn = [this]
    {
        using S = KitLibrary::State;
        for (auto& k : KitLibrary::catalogue())
        {
            const auto now = KitLibrary::get().status (k.id);
            const auto before = kitStates[k.id];
            kitStates[k.id] = now.state;
            if (now.state == before) continue;
            if (now.state == S::installed && (before == S::unpacking || before == S::downloading))
            {
                if (st.project.drumKit == k.id) engine.projectChanged();     // the song was waiting for it
                const auto id = k.id;
                st.toast ("The " + id + " is installed", st.project.drumKit == id ? juce::String() : juce::String ("Use it"), [this, id]
                {
                    st.project.drumKit = id;
                    st.changed (R_DRUMS);
                });
            }
            else if (now.state == S::failed)
                st.say ("The " + k.id + " didn't download: " + now.message);
        }
    };
    KitLibrary::get().addChangeListener (&kitWatcher);
    deviceWatcher.fn = [this]
    {
        auto* dev = engine.deviceManager.getCurrentAudioDevice();
        if (dev != nullptr && dev->isOpen() && dev->getCurrentSampleRate() >= 8000.0)
        {
            lastDeviceName = dev->getName();
            lastGoodSetup = engine.deviceManager.getAudioDeviceSetup();
            lastGoodType = engine.deviceManager.getCurrentAudioDeviceType();
            if (std::exchange (waitingForDevice, false)) { Diagnostics::log ("The audio device is open again: " + lastDeviceName); st.say ("Your audio device is back"); }
            return;
        }
        if (waitingForDevice) { tryDeviceBack(); return; }   // 2.4.6: devices came or went: is ours back?
        if (lastDeviceName.isNotEmpty()) deviceLost ("\"" + lastDeviceName + "\" stopped");
    };
    engine.deviceManager.addChangeListener (&deviceWatcher);
    engine.onDeviceError = [this] (const juce::String& e) { deviceLost (e); };
    tunerPanel = std::make_unique<TunerPanel> (st);
    setupPanel = std::make_unique<SetupPanel> (st);
    setupPanel->onCheckForUpdates = [this] { checkForUpdates (true); };
    setupPanel->onSendFeedback = [this] { showSendFeedback(); };
    bassPanel = std::make_unique<BassPanel> (st);
    bassPanel->onDeleteBass = [this] (const juce::String& id) { engine.releaseBass (id); };
    tabPanels = { &lanesView, drumPanel.get(), bassPanel.get(), ampPanel.get(), pluginPanel.get(), tunerPanel.get(), setupPanel.get() };
    const juce::StringArray tabNames { "LAYERS", "VIRTUAL DRUMMER", "VIRTUAL BASSIST", "AMP RACK", "PLUGINS", "TUNER", "SETTINGS" };
    for (int i = 0; i < tabNames.size(); ++i)
    {
        auto* b = tabButtons.add (tabNames[i] == "SETTINGS" ? new CogTabButton (TRANS (tabNames[i])) : new juce::TextButton (TRANS (tabNames[i])));
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (77);
        b->setClickingTogglesState (true);
        b->onClick = [this, i] { currentTab = i; for (int k = 0; k < (int) tabPanels.size(); ++k) tabPanels[(size_t) k]->setVisible (k == i); };
        addAndMakeVisible (b);
        addChildComponent (tabPanels[(size_t) i]);
    }
    {
        const char* tips[] = { "Layers - light is on when this riff has recordings (red while recording)",
                               "Virtual Drummer - RiffForge's built-in drums; light is on when they play in this riff",
                               "Virtual Bassist - a bass player who listens to your riff and plays along; light is on when the bass plays in this riff",
                               "Amp Rack - this riff's guitar tone: amps, NAM captures, cab IRs and effects. Light is on when any of it is switched on",
                               "Plugins - light is on when at least one plugin is active (not bypassed)",
                               "Tuner - light is on when your guitar input is on",
                               "Settings - audio device, guitar input, latency and app updates; light is on when an audio device is open" };
        for (int i = 0; i < tabButtons.size(); ++i) tabButtons[i]->setTooltip (tips[i]);
    }
    // RIFF FX, before MASTER FX: on in the shown riff, its lane comes (like the drummer's and the bassist's); off, it goes,
    // and its effects keep their settings
    bRiffFx.isFx4All = true;
    bRiffFx.masterRing = false;
    bRiffFx.tabColour = Theme::layerFx;
    bRiffFx.getProperties().set ("onColour", (juce::int64) Theme::layerFx.getARGB());
    bRiffFx.setClickingTogglesState (false);
    bRiffFx.onClick = [this] { auto& r = st.riff(); r.fxOff = ! r.fxOff; st.changed (R_EDITOR); };
    addAndMakeVisible (bRiffFx);
    // 2.4.4: MASTER FX, between TUNER and the SETTINGS cog: FX on every riff in the song
    bFx4All.isFx4All = true;
    bFx4All.getProperties().set ("onColour", (juce::int64) Theme::fx4all.getARGB());
    bFx4All.onClick = [this] { FxStripEditor::open (st, FxStripEditor::Kind::song, {}, -1, bFx4All); };
    FxStripEditor::styleButton (bFx4All, st.project.songFx, "MASTER FX");
    Theme::fx4allOn = st.project.songFx.active();
    addAndMakeVisible (bFx4All);
    tabButtons[0]->setToggleState (true, juce::dontSendNotification);
    lanesView.setVisible (true);

    laneScroll.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    laneScroll.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    laneScroll.getProperties().set ("knob", "black");
    laneScroll.getProperties().set ("ticks", true);
    laneScroll.setRange (0, 1, 0.001);
    laneScroll.setTooltip (TRANS ("Scroll the layers"));
    laneScroll.onValueChange = [this]
    {
        const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
        lanesView.setViewPosition (0, (int) std::lround (laneScroll.getValue() * maxY));
    };
    bDeleteAll.setTooltip (TRANS ("Clear every recorded track in this riff"));
    bUnsoloAll.setTooltip (TRANS ("Turn off solo on every layer, in every riff"));
    bMixToAll.setTooltip (TRANS ("Give every riff's layers the volume, pan, mute and solo of this riff's layer with the same name (and its drum lane settings)"));
    bMixToAll.onClick = [this]
    {
        const auto& src = st.riff();
        for (auto& r : st.project.riffs)
        {
            if (r.id == src.id) continue;
            Project::copyMixByName (src, r);
            r.drumVolume = src.drumVolume; r.drumMute = src.drumMute; r.drumSolo = src.drumSolo;
        }
        st.history.name ("Mix of " + src.name + " to every riff");
        st.changed (R_EDITOR);
        sayWithUndo ("Copied the mix of " + src.name + " to every riff");
    };
    bDeleteAll.onClick = [this]
    {
        auto& r = st.riff();
        if (r.numTakes() == 0) return;
        for (auto& t : r.takes) t = {};
        st.changed (R_EDITOR | R_RIFFS);
        sayWithUndo ("Cleared all layers in " + r.name);
    };
    bUnsoloAll.onClick = [this]
    {   // every riff, so no solo stays hidden in another one
        for (auto& r : st.project.riffs) { for (auto& m : r.mix) m.solo = false; r.drumSolo = false; }
        st.history.name ("Unsolo all");
        st.changed (R_EDITOR);
    };
    bUndo.onClick = [this] { undo (false); };
    bRedo.onClick = [this] { undo (true); };
    bHistory.onClick = [this] { showHistory(); };
    bHistory.setTooltip (TRANS ("Everything you've done since the song was opened: click a step to go back (or forward) to it"));
    addChildComponent (tLoopMute);
    addAndMakeVisible (tSticks);
    for (auto* c : std::initializer_list<juce::Component*> { &rStop, &rPlay, &rRec, &riffName, &tempo, &length, &signature, &sigUnit, &riffGain, &leadIn, &armSel, &takesSel,
                                                             &tMetro, &tTap, &notes, &progress, &laneScroll, &bDeleteAll, &bUnsoloAll, &bMixToAll,
                                                             &bUndo, &bRedo, &bHistory })
        addAndMakeVisible (c);

    // ---------------- INPUT / MONITOR strip
    ledKey (bInput, Theme::ok);
    bInput.setTooltip (TRANS ("Turn your guitar input on or off"));
    bInput.onClick = [this] { toggleInput(); };
    inChannel.getProperties().set ("lcd", true);
    inChannel.setTooltip (TRANS ("Which input your guitar is plugged into"));
    inChannel.onChange = [this] { const int id = inChannel.getSelectedId(); if (id > 0 && id != 999) { engine.setInputChannel (id == 1000 ? -1 : id - 1); refresh (R_SETUP | R_EDITOR); } };   // (the REC keys can name it)
    bMonitor.setTooltip (TRANS ("Monitor: hear your guitar through the amp and plugins, and the armed layer's own FX and plugins"));
    bMonitor.onClick = [this] { engine.setMonitor (bMonitor.getToggleState()); refresh (R_SETUP); };
    clickKnob = std::make_unique<Knob> ("Click", 0.0, 1.0, 0.01, 0.5, [] (double v) { return juce::String ((int) std::lround (v * 100)) + "%"; });
    clickKnob->setValue (engine.getClickLevel());
    clickKnob->onChange = [this] (double v) { engine.setClickLevel ((float) v); st.props.getUserSettings()->setValue ("clickLevel", v); };
    MidiLearn::get().add (clickKnob->getSlider(), "click", "Metronome CLICK");
    inGainKnob = std::make_unique<Knob> ("Gain", 0.0, 4.0, 0.05, 1.0, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; });
    inGainKnob->setValue (engine.getInputGain());
    clickKnob->beside = inGainKnob->beside = true;
    levels.title = "Levels";
    levels.followsLook = true;   // (its style and speeds come from the LOOK window)
    inGainKnob->onChange = [this] (double v) { engine.setInputGain ((float) v); st.props.getUserSettings()->setValue ("inputGain", v); setupPanel->rebuild(); };
    themeSel.getProperties().set ("lcd", true);
    for (auto s : Theme::allStyles()) themeSel.addItem (Theme::nameOf (s), (int) s);
    themeSel.setSelectedId ((int) Theme::style, juce::dontSendNotification);
    themeSel.setTooltip (TRANS ("Theme - same layout, different look"));
    themeSel.onChange = [this] { applyTheme ((Theme::Style) themeSel.getSelectedId()); };
    bPanels.onClick = [this] { showPanelPicker(); };
    // 2.4.4: THEME and PANELS are in the LOOK window; GLOW is ON / OFF over its scene and intensity
    bLook.setTooltip (TRANS ("Look: theme, panels, corners and the riff bank"));
    bLook.onClick = [this] { showLookPanel(); };
    bLook.getProperties().set ("lcd", true);
    addAndMakeVisible (bLook);
    glowToggle.setClickingTogglesState (true);
    glowToggle.setTooltip (TRANS ("Glow on or off: light up the riff bank, meters, monitor and input"));
    glowToggle.onClick = [this] { setGlow (glowToggle.getToggleState(), Theme::glowLevel); };
    bGlowScene.setTooltip (TRANS ("Glow: the stage scene, what glows and how brightly"));
    bGlowScene.onClick = [this] { showGlowPanel(); };
    glowLevel.onChange = [this] (double v) { setGlow (Theme::glowOn, (int) v); };
    addAndMakeVisible (glowToggle);
    addAndMakeVisible (bGlowScene);
    {
        auto* us = st.props.getUserSettings();
        Theme::glowScene = (Theme::GlowScene) juce::jlimit (0, 4, us->getIntValue ("glowScene", 0));
        Theme::glowZones = juce::jlimit (0, (int) Theme::zoneAll, us->getIntValue ("glowZones", Theme::zoneAll));
        Theme::corners = (Theme::Corners) juce::jlimit (0, 3, us->getIntValue ("corners", 1));
        const int slots = us->getIntValue ("riffSlots", 18);
        Theme::riffSlots = slots == 6 || slots == 8 || slots == 12 ? slots : 18;
        Theme::riffFill = (Theme::RiffFill) juce::jlimit (0, 2, us->getIntValue ("riffFill", 0));
        Theme::riffLabel = (Theme::RiffLabel) juce::jlimit (0, 2, us->getIntValue ("riffLabel", 0));
        Theme::riffArrows = us->getBoolValue ("riffArrows", false);
        Theme::songLane = us->getValue ("songBoxStyle", "tape") == "lane";
        Theme::songLaneShown = us->getBoolValue ("songLaneShown", true);
        Theme::dropSound = us->getBoolValue ("dropSound", true);   // 2.4.6
        Theme::dragShake = us->getBoolValue ("dragShake", true);
        Theme::dropStyle = juce::jlimit (0, 1, us->getIntValue ("dropStyle", 0));
        Theme::songTimer = juce::jlimit (0, SongTimer::numStyles - 1, us->getIntValue ("songTimer", 0));
        Theme::meterStyle = (Theme::MeterStyle) juce::jlimit (0, 5, us->getIntValue ("meterStyle", 0));
        Theme::meterFall = (float) juce::jlimit (6.0, 70.0, us->getDoubleValue ("meterFall", 20.0));
        Theme::meterHold = (float) juce::jlimit (0.0, 4.0, us->getDoubleValue ("meterHold", 1.5));
        Theme::meterPeakFall = (float) juce::jlimit (3.0, 60.0, us->getDoubleValue ("meterPeakFall", 15.0));
        Theme::frameStyle = (Theme::FrameStyle) juce::jlimit (0, 4, us->getIntValue ("frameStyle", 1));
        Theme::frameRiff = us->getBoolValue ("frameRiff", true);
        Theme::frameMaster = us->getBoolValue ("frameMaster", true);
        Theme::framePulse = us->getBoolValue ("framePulse", true);
        Theme::frameStrength = juce::jlimit (1, 10, us->getIntValue ("frameStrength", 5));
        Theme::frameRate = juce::jlimit (0, 3, us->getIntValue ("frameRate", 1));   // 2.4.6
        setGlow (us->getBoolValue (glowKey(), ! Theme::soft()), us->getIntValue ("glowLevel", 5), false);
    }
    styleEditors();
    for (auto* c : std::initializer_list<juce::Component*> { &bInput, &inChannel, &inMeter, &bMonitor, clickKnob.get(), inGainKnob.get(), &levels, &loadMeter })
        addAndMakeVisible (c);

    // The animated background repaints the window every frame; cache the bigger panels as
    // images so they are only redrawn when they change themselves.
    for (auto* c : std::initializer_list<juce::Component*> { &timeline, &grid, &lanes, &progress, &notes, drumPanel.get(), bassPanel.get(), ampPanel.get(),
                                                             pluginPanel.get(), tunerPanel.get(), setupPanel.get(), masterKnob.get(), clickKnob.get(),
                                                             inGainKnob.get(), &gridScroll, &laneScroll })
        c->setBufferedToImage (true);
    refreshAmbient();
    addChildComponent (toast);
    addChildComponent (questionDim);
    questionDim.setInterceptsMouseClicks (false, false);
    setWantsKeyboardFocus (true);
    applyRefresh (R_ALL);
    setSize (1440, 900);
    startTimerHz (30);
    animClock.tick = [this] { frameTick(); };
    applyFrameRate();
    Diagnostics::startWatchdog();
    juce::Desktop::getInstance().addGlobalMouseListener (&inputLag);
}

MainComponent::~MainComponent()
{
    stopTimer();
    animClock.stopTimer(); animClock.tick = nullptr; vblank = nullptr;
    recoveryPool.removeAllJobs (true, 10000);
    Recovery::clear();   // closing normally: nothing to recover next time
    Diagnostics::stopWatchdog();
    juce::Desktop::getInstance().removeGlobalMouseListener (&inputLag);
    KitLibrary::get().removeChangeListener (&kitWatcher);
    engine.deviceManager.removeChangeListener (&deviceWatcher);
    engine.onDeviceError = nullptr;
    if (auto* w = kitWindow.getComponent()) delete w;
    engine.onKitMessage = nullptr;
    engine.onTransportChanged = nullptr; engine.onClockMismatch = nullptr; engine.onPluginsChanged = nullptr; engine.onTakeRecorded = nullptr;
    engine.onLoopTake = nullptr; engine.onLoopFinished = nullptr;
    engine.onLayerPluginsChanged = nullptr; engine.onLayerPluginGone = nullptr; engine.parkedPlugin = nullptr; engine.onLayerPluginLoad = nullptr; engine.onPluginClose = nullptr;
    engine.stop();
    pluginPanel->closeAllEditors();
    for (auto* p : tabPanels) removeChildComponent (p);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

juce::File MainComponent::projectsFolder() const
{
    return Folders::projects (st.props.getUserSettings());   // SETTINGS > FOLDERS
}

void MainComponent::showTab (const juce::String& name)
{
    for (int i = 0; i < tabButtons.size(); ++i)
        if (tabButtons[i]->getButtonText().equalsIgnoreCase (name)) { tabButtons[i]->setToggleState (true, juce::dontSendNotification); tabButtons[i]->onClick(); }
}

// ================================================================ refresh
void MainComponent::handleAsyncUpdate()
{
    const int f = pendingFlags; pendingFlags = 0;
    applyRefresh (f);
}

void MainComponent::applyRefresh (int f)
{
    auto& p = st.project;
    engine.setRackRiff (st.riff().id);       // the guitar's tone is the shown riff's (while stopped)
    {   // 2.4.6: the layers that record along with the armed one: the engine has them from here
        const int was = st.armed;
        const auto alsoWas = st.alsoArmed;
        st.tidyAlso();
        if (st.armed != was || st.alsoArmed != alsoWas) f |= R_EDITOR | R_SETUP;   // (the first of them took the armed one's place, or one had to go)
    }
    FxStripEditor::styleButton (bFx4All, p.songFx, "MASTER FX");
    bRiffFx.setToggleState (! st.riff().fxOff, juce::dontSendNotification);
    bRiffFx.setTooltip (st.riff().fxOff ? "RIFF FX: off in " + st.riff().name + " (click to switch them on: their lane comes after the layers)"
                                        : "RIFF FX: on in " + st.riff().name + (st.riff().fx.active() ? ": " + st.riff().fx.summary() : juce::String()) + " (click to switch them off)");
    if (Theme::fx4allOn != p.songFx.active())
    {   // every FX button glows in MASTER FX's colour while it's on
        Theme::fx4allOn = p.songFx.active();
        f |= R_EDITOR;
        // beta 3: repaint every window straight away, so no FX button keeps (or misses) the glow until something else redraws it
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* c = juce::Desktop::getInstance().getComponent (i)) c->repaint();
    }
    if (f & R_RIFFS) f |= R_AMP;             // the effects panel edits the shown riff's settings directly
    if (f & R_TRANSPORT)
    {
        const bool playing = engine.isPlaying(), rec = engine.isRecording();
        const bool song = playing && ! rec && engine.mode() == PlayMode::song;
        const bool loop = playing && ! rec && engine.mode() == PlayMode::loop;
        bSongPlay.setToggleState (song, juce::dontSendNotification);
        bSongPlay.setIcon (song ? RoundButton::pause : RoundButton::play);   // a play/pause toggle
        bSongStop.setToggleState (! playing, juce::dontSendNotification);
        if (layerEditor != nullptr) layerEditor->setTransport (song, loop);   // 2.4.5 Beta 2
        rPlay.setToggleState (loop, juce::dontSendNotification);
        rStop.setToggleState (! playing, juce::dontSendNotification);
        rRec.setToggleState (rec, juce::dontSendNotification);
        tMetro.setToggleState (p.metronome, juce::dontSendNotification);
        tempo.setValue (st.riff().bpm);
        signature.setValue (st.riff().beatsPerBar);
        sigUnit.setValue (st.riff().beatUnit == 16 ? 2 : st.riff().beatUnit == 8 ? 1 : 0);
        riffGain.setValue (std::round (juce::Decibels::gainToDecibels (st.riff().gain, Riff::minGainDb) * 10.0f) / 10.0f);
        leadIn.setSelectedId (juce::jlimit (0, 4, p.countInBars) + 1, juce::dontSendNotification);
        takesSel.setSelectedId (p.loopTakes ? 2 : 1, juce::dontSendNotification);
        tLoopMute.setToggleState (p.loopMuteTakes, juce::dontSendNotification);
        if (tLoopMute.isVisible() != p.loopTakes) resized();
        bInput.setToggleState (engine.isInputEnabled(), juce::dontSendNotification);
        bMonitor.setToggleState (engine.getMonitor(), juce::dontSendNotification);
    }
    if (f & (R_RIFFS | R_SONG))
    {
        songTimer.repaint();
        gridScroll.setRange (0, juce::jmax (1, grid.maxRowOffset()), 1);
        gridScroll.setEnabled (grid.maxRowOffset() > 0);
        updateRiffPager();
        grid.repaint();
        timeline.repaint();
    }
    if (f & R_EDITOR)
    {
        auto& r = st.riff();
        if (! riffName.hasKeyboardFocus (false)) riffName.setText (r.name, false);
        if (! notes.hasKeyboardFocus (false)) notes.setText (r.notes, false);
        length.setValue (r.bars);
        armSel.clear (juce::dontSendNotification);
        if (st.armed >= 0) st.armed = r.numLayers() == 0 ? -1 : juce::jlimit (0, r.numLayers() - 1, st.armed);
        for (int i = 0; i < r.numLayers(); ++i) armSel.addItem (juce::String (i + 1) + "  " + r.names[(size_t) i].toUpperCase(), i + 1);
        armSel.addItem (TRANS ("NONE"), kNoArm);
        armSel.setSelectedId (st.armed < 0 ? kNoArm : st.armed + 1, juce::dontSendNotification);
        const int before = lanes.getNumLayers();
        lanes.rebuild();
        sizeLanes();
        const bool sameRiff = lastLanesRiff == r.id;
        lastLanesRiff = r.id;
        if (! sameRiff) laneScroll.setValue (0.0);                                              // another riff: its own layers, from the top
        else if (r.numLayers() > before && before > 0) laneScroll.setValue (1.0);   // show the new layer (and the add button)
        progress.refresh();
        lanes.repaintLanes();
        grid.repaint();
    }
    if (f & R_AMP) ampPanel->rebuild();
    if (f & (R_AMP | R_EDITOR | R_RIFFS | R_PLUGINS)) ampPanel->updateReamp();
    if (f & R_DRUMS) drumPanel->rebuild();
    if (f & (R_DRUMS | R_EDITOR | R_RIFFS)) bassPanel->rebuild();
    if (f & R_PLUGINS) pluginPanel->rebuild();
    if (layerEditor != nullptr && (f & (R_EDITOR | R_RIFFS | R_SONG))) layerEditor->refresh (f);   // 2.4.5
    engine.setMonitorLayer (st.selRiff, st.armed);   // (you hear yourself through the armed layer's FX and plugins)
    if (f & R_SETUP)
    {
        setupPanel->rebuild();
        inChannel.clear (juce::dontSendNotification);
        auto names = engine.activeInputNames();
        for (int i = 0; i < names.size(); ++i) inChannel.addItem (names[i].toUpperCase(), i + 1);
        if (names.size() > 1) inChannel.addItem (TRANS ("MIX 1+2"), 1000);
        if (names.isEmpty()) inChannel.addItem (TRANS ("NO INPUT"), 999);
        const int ch = engine.getInputChannel();
        inChannel.setSelectedId (names.isEmpty() ? 999 : ch < 0 ? 1000 : juce::jmin (ch, names.size() - 1) + 1, juce::dontSendNotification);
        bMonitor.setToggleState (engine.getMonitor(), juce::dontSendNotification);
        inGainKnob->setValue (engine.getInputGain());
    }
    setRecursiveNoFocus (*this);
    applyThemeText (*this);
    repaint();
}

void MainComponent::updateTitle()
{
    if (onTitleChanged) onTitleChanged ((st.dirty ? "* " : "") + st.project.name + " - RiffForge");
}

// ================================================================ layout
// 2.4.5: the LAYER EDITOR, over the main screen
void MainComponent::openLayerEditor (int layer)
{
    if (layerEditor == nullptr)
    {
        layerEditor = std::make_unique<LayerEditor> (st);
        layerEditor->bank.onPlay = grid.onPlay;
        layerEditor->bank.onCreate = grid.onCreate;
        layerEditor->onClose = [this] { closeLayerEditor(); };
        addAndMakeVisible (*layerEditor);
        layerEditor->setBounds (getLocalBounds());
    }
    layerEditor->toFront (false);
    layerEditor->refresh (R_EDITOR | R_RIFFS);
    layerEditor->showLayer (layer);
    refresh (R_TRANSPORT);   // its play keys show what's playing
}

void MainComponent::closeLayerEditor()
{
    if (layerEditor == nullptr) return;
    layerEditor.reset();
    lanes.rebuild();   // (its selection and envelopes there are its own)
    grabKeyboardFocus();
}

void MainComponent::layerEditorForTesting (int layer, double from, double to, double zoomBeats, bool envelope)
{
    if (layer < 0) { closeLayerEditor(); return; }
    openLayerEditor (layer);
    auto& ed = *layerEditor;
    if (envelope)
    {
        ed.lanes.envShown.insert (layer);
        auto& e = st.riff().mix[(size_t) layer].env;
        if (! e.active()) { e.add (0.0, 1.0f); e.add (4.0, 1.0f); e.add (5.0, 0.35f); e.add (7.0, 0.35f); e.add (8.0, 1.0f); }
        ed.refresh (R_EDITOR);
    }
    else if (! ed.lanes.envShown.empty()) { ed.lanes.envShown.clear(); ed.refresh (R_EDITOR); }   // (envelopes kept, just not shown)
    ed.lanes.select (layer, from, to);
    if (zoomBeats > 0) ed.zoomBy (zoomBeats / ed.lanes.totalBeats(), (from + to) * 0.5);
}

LanesComponent& MainComponent::editLanes() { return layerEditor != nullptr ? layerEditor->lanes : lanes; }

void MainComponent::resized()
{
    if (layerEditor != nullptr) layerEditor->setBounds (getLocalBounds());
    engravings.clear();
    ambient.setSize (getWidth(), getHeight());
    const bool cards = Theme::soft();   // Bloom in the Window: the sections are cards with a small gap between them
    auto r = getLocalBounds().reduced (cards ? 8 : 6);
    const int labelW = cards ? 27 : 24, railH = cards ? 8 : 12;

    // ---- SONG
    songArea = r.removeFromTop (Theme::songLane && Theme::songLaneShown ? 150 + kSongLaneH : 150);
    laneBox = {};
    if (Theme::songLane && Theme::songLaneShown)
        laneBox = songArea.withTrimmedLeft (labelW).withTrimmedTop (150 - 4).reduced (10, 0).withTrimmedBottom (8);
    rail1 = r.removeFromTop (railH);
    ioArea = r.removeFromBottom (70);
    if (cards) r.removeFromBottom (railH);
    riffsArea = r.removeFromTop (104);
    rail2 = r.removeFromTop (railH);
    recArea = r;

    {
        auto a = songArea.withHeight (150);
        songLabel = songArea.withWidth (labelW); a.removeFromLeft (labelW);
        a.reduce (10, 10);
        brandBox = a.removeFromRight (344);
        {
            // 2.4.4: LOOK, and GLOW's ON / OFF over its scene button
            auto rows = brandBox.removeFromBottom (52).reduced (8, 0);
            auto glowCol = rows.removeFromRight (138);
            rows.removeFromRight (12);
            auto look = rows.removeFromRight (150).removeFromTop (24);
            bLook.setBounds (look);
            glowToggle.setBounds (glowCol.removeFromTop (24));
            glowCol.removeFromTop (4);
            bGlowScene.setBounds (glowCol.removeFromTop (24));
            engraving (look.translated (0, -16).withHeight (14), "LOOK", 10.0f, true);
            engraving (glowToggle.getBounds().translated (0, -16).withHeight (14), "GLOW", 10.0f, true);
        }
        brandBox.removeFromBottom (12);                       // down to the top of those words
        brandBox.setTop (songArea.getY());
        auto meters = a.removeFromRight (236);
        auto knobArea = a.removeFromRight (90);
        masterKnob->setBounds (knobArea.withSizeKeepingCentre (76, 100));
        engraving (meters.withHeight (16), "MASTER", 12.0f, true, juce::Justification::centred);
        auto vu = meters.withTrimmedTop (18).reduced (4, 0);
        vuL.setBounds (vu.removeFromLeft (vu.getWidth() / 2).reduced (3, 4));
        vuR.setBounds (vu.reduced (3, 4));
        a.removeFromRight (10);
        transportBox = a.removeFromLeft (220);
        transportBox = transportBox.withTrimmedTop (34).withTrimmedBottom (4);   // the project lettering goes above the keys (in every theme)
        auto tb = transportBox.reduced (10, 8);
        const int bw = tb.getWidth() / 4;
        for (auto* b : std::initializer_list<juce::Component*> { &bRewind, &bSongStop, &bSongPlay, &bForward })
            b->setBounds (tb.removeFromLeft (bw).withSizeKeepingCentre (juce::jmin (bw, tb.getHeight()), juce::jmin (bw, tb.getHeight())));
        a.removeFromLeft (12);
        fileBox = a.removeFromTop (30);
        auto fb = fileBox.reduced (6, 4);
        {
            // The keys in three bars (a key overlaps the one before it by 1 px, so their edges are one line), then
            // HELP / SUPPORT: the ? key with its menu arrow (user guide, Discord), the same gap after MIX DOWN.
            // Each key is as wide as its icon and words at full size (13), and never wider: in a wide window the room
            // left over stays after the ? key. When the row is short of room, the words are first drawn narrower, then
            // smaller together (down to 9.5), both by as little as it takes, so the row is filled without a gap;
            // only then are the keys squeezed.
            struct Key { juce::TextButton* b; bool joinsNext; };
            const std::array<Key, 6> row { { { &bNew, true }, { &bRecents, true }, { &bOpen, false }, { &bSave, true }, { &bSaveAs, false }, { &bMix, false } } };
            const int gap = 8, helpW = fb.getHeight() + 18;
            const int room = fb.getWidth() - gap - helpW;          // for the keys and the gaps between them
            const int gaps = gap * 2 - 3;                          // two gaps between the bars, less the joins' overlaps
            auto keysWidth = [&] (float size, float narrow)
            {
                int w = 0;
                for (auto& key : row) w += RFLook::iconKeyWidth (*key.b, size, narrow);
                return w;
            };
            float size = 13.0f, narrow = 1.0f;
            for (;; size -= 0.1f)
            {
                // the words' share of the width is what narrowing shrinks: how narrow must they be at this size?
                const int all = keysWidth (size, 1.0f), rest = keysWidth (size, 0.0f);
                narrow = juce::jmin (1.0f, (float) (room - gaps - rest) / (float) juce::jmax (1, all - rest));
                if (narrow >= RFLook::iconKeyNarrowest || size <= 9.5f) break;
            }
            narrow = juce::jmax (narrow, RFLook::iconKeyNarrowest);
            const float k = juce::jlimit (0.1f, 1.0f, (float) (room - gaps) / (float) juce::jmax (1, keysWidth (size, narrow)));
            for (auto& key : row)
            {
                key.b->getProperties().set ("fontSize", size);
                key.b->setBounds (fb.removeFromLeft (juce::roundToInt ((float) RFLook::iconKeyWidth (*key.b, size, narrow) * k)));
                if (key.joinsNext) fb.setLeft (fb.getX() - 1);
                else fb.removeFromLeft (gap);
            }
            bHelp.setBounds (fb.removeFromLeft (helpW));
        }
        a.removeFromTop (8);
        timelineBox = a;
        // 2.4.6: SONG LANE: the header box is the timer; the song gets the lane under the header
        timeline.setLaneMode (Theme::songLane);
        songTimer.setVisible (Theme::songLane);
        songTimer.setStyle (Theme::songTimer);
        songTimer.setLaneShown (Theme::songLaneShown);
        if (Theme::songLane)
        {
            songTimer.setBounds (timelineBox.reduced (5));
            timeline.setVisible (Theme::songLaneShown);
            if (Theme::songLaneShown) timeline.setBounds (laneBox.reduced (5));
        }
        else
        {
            timeline.setVisible (true);
            timeline.setBounds (timelineBox.reduced (5));
        }
    }
    // ---- RIFFS
    {
        auto a = riffsArea;
        riffsLabel = a.removeFromLeft (labelW);
        a.reduce (10, 10);
        auto keys = a.removeFromLeft (230);
        auto row1 = keys.removeFromTop (keys.getHeight() / 2).reduced (0, 4);
        auto row2 = keys.reduced (0, 4);
        const int kw = (row1.getWidth() - 12) / 3;
        bImport.setBounds (row1.removeFromLeft (kw)); row1.removeFromLeft (6);
        bCreate.setBounds (row1.removeFromLeft (kw)); row1.removeFromLeft (6);
        bDelete.setBounds (row1);
        bExportRiff.setBounds (row2.removeFromLeft (kw)); row2.removeFromLeft (6);
        bDuplicate.setBounds (row2.removeFromLeft (kw + 30)); row2.removeFromLeft (6);
        bSortRiffs.setBounds (row2);   // 2.4.5 (the space that was left after DUPLICATE)
        auto knob = a.removeFromRight (84);
        gridScroll.setVisible (! Theme::riffArrows);
        for (auto* c : std::initializer_list<juce::Component*> { &bRiffUp, &bRiffDown, &riffPage }) c->setVisible (Theme::riffArrows);
        if (Theme::riffArrows)
        {
            auto k = knob.withSizeKeepingCentre (60, juce::jmin (knob.getHeight(), 84));
            bRiffUp.setBounds (k.removeFromTop (28));
            bRiffDown.setBounds (k.removeFromBottom (28));
            riffPage.setBounds (k);
        }
        else
        {
            gridScroll.setBounds (knob.withSizeKeepingCentre (72, 72));
            engraving (knob.removeFromBottom (12).translated (0, 4), "SCROLL", 9.0f, false, juce::Justification::centred);
        }
        a.removeFromLeft (14); a.removeFromRight (10);
        gridBox = a;
        grid.setBounds (gridBox.reduced (5));
    }
    // ---- RIFF RECORDER
    {
        auto a = recArea;
        recLabel = a.removeFromLeft (labelW);
        a.reduce (10, 10);
        auto left = a.removeFromLeft (212);
        auto tr = left.removeFromTop (62);
        const int bw = tr.getWidth() / 3;
        rStop.setBounds (tr.removeFromLeft (bw).withSizeKeepingCentre (58, 58));
        rPlay.setBounds (tr.removeFromLeft (bw).withSizeKeepingCentre (58, 58));
        rRec.setBounds (tr.withSizeKeepingCentre (58, 58));
        left.removeFromTop (10);
        auto nameRow = left.removeFromTop (26);
        engraving (nameRow.removeFromLeft (84), "RIFF NAME", 12.0f);
        riffName.setBounds (nameRow);
        left.removeFromTop (10);
        leftPanelA = left.removeFromTop (128);
        {
            auto pa = leftPanelA.reduced (10, 8);
            for (auto [lc, label] : { std::pair<LcdNumber*, const char*> { &tempo, "TEMPO (BPM)" }, { &length, "LENGTH (BARS)" }, { &signature, "SIGNATURE" }, { &riffGain, "RIFF GAIN" } })
            {
                auto row = pa.removeFromTop (26);
                engraving (row.removeFromLeft (108), label, 12.0f, true);
                if (lc == &signature) sigUnit.setBounds (row.removeFromRight (row.getWidth() / 2).reduced (0, 2).withTrimmedLeft (3));
                lc->setBounds (row.reduced (0, 2));
                pa.removeFromTop (2);
            }
        }
        left.removeFromTop (8);
        // short windows: tighter rows, METRONOME and TAP TEMPO side by side, and the notes only if there's room
        const bool roomy = left.getHeight() >= 8 + 180 + 8 + 90;
        const int rowH = roomy ? 24 : 22, gap = roomy ? 6 : 3, pad = roomy ? 8 : 6, btnH = roomy ? 26 : 24;
        leftPanelB = left.removeFromTop (roomy ? 2 * pad + 3 * rowH + 2 * gap + 2 * (8 + btnH) : 2 * pad + 3 * rowH + 2 * gap + 6 + btnH);
        {
            auto pb = leftPanelB.reduced (10, pad);
            for (auto [cb, label] : { std::pair<juce::ComboBox*, const char*> { &leadIn, "LEAD IN" }, { &armSel, "ARM" }, { &takesSel, "TAKES" } })
            {
                auto row = pb.removeFromTop (rowH);
                engraving (row.removeFromLeft (64), label, 12.0f, true);
                if (cb == &leadIn) tSticks.setBounds (row.removeFromRight (juce::jmin (74, row.getWidth() / 2)).withTrimmedLeft (4));
                if (cb == &takesSel)
                {
                    tLoopMute.setVisible (st.project.loopTakes);
                    if (st.project.loopTakes) tLoopMute.setBounds (row.removeFromRight (juce::jmin (74, row.getWidth() / 2)).withTrimmedLeft (4));
                }
                cb->setBounds (row);
                pb.removeFromTop (gap);
            }
            pb.removeFromTop (roomy ? 8 - gap : 6 - gap);
            if (roomy)
            {
                tMetro.setBounds (pb.removeFromTop (btnH));
                pb.removeFromTop (8);
                tTap.setBounds (pb.removeFromTop (btnH));
            }
            else
            {
                auto bt = pb.removeFromTop (btnH);
                tMetro.setBounds (bt.removeFromLeft ((bt.getWidth() - 6) / 2));
                tTap.setBounds (bt.withTrimmedLeft (6));
            }
        }
        left.removeFromTop (8);
        notesBox = left.getHeight() >= 70 ? left : juce::Rectangle<int>();
        notes.setVisible (! notesBox.isEmpty());
        notes.setBounds (notesBox.reduced (10).withTrimmedTop (18));

        auto right = a.removeFromRight (110);
        a.removeFromLeft (12); a.removeFromRight (10);
        // 2.4.6 (layout B): the tabs on top, then the tape and punch row right above the lanes
        auto tabsRow = a.removeFromTop (30);
        a.removeFromTop (6);
        progressBox = a.removeFromTop (44);
        progress.setBounds (progressBox.reduced (4));
        a.removeFromTop (4);
        // each tab as wide as its label (+ room for the status light), shrunk evenly if space is short
        // 2.4.4: the SETTINGS cog at the right-hand edge, MASTER FX after TUNER
        tabButtons.getLast()->setBounds (tabsRow.removeFromRight (52));
        tabsRow.removeFromRight (8);
        std::vector<juce::Component*> row;
        for (int i = 0; i < tabButtons.size() - 1; ++i) row.push_back (tabButtons[i]);
        row.push_back (&bRiffFx);
        row.push_back (&bFx4All);
        std::vector<int> widths;
        int total = 0;
        for (auto* c : row)
        {
            const bool fxTab = c == &bFx4All || c == &bRiffFx;
            const auto text = static_cast<juce::TextButton*> (c)->getButtonText();
            const int w = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)), text) + (fxTab ? 36 : 52);
            widths.push_back (juce::jmax (fxTab ? 90 : 110, w)); total += widths.back();
        }
        const int avail = tabsRow.getWidth() - 6 * ((int) row.size() - 1);
        const float squeeze = total > avail ? (float) avail / (float) total : 1.0f;
        for (size_t i = 0; i < row.size(); ++i) { row[i]->setBounds (tabsRow.removeFromLeft ((int) ((float) widths[i] * squeeze))); tabsRow.removeFromLeft (6); }
        contentBox = a;
        for (auto* p : tabPanels) p->setBounds (contentBox.reduced (6));
        sizeLanes();
        lineUpTape();

        // REF and VERSION above UNDO / REDO: one below the other, or in a low window two small keys side by side with
        // only their icons (the keys above then move up a little too)
        const bool refStacked = right.getHeight() >= 388;
        const int spare = right.getHeight() - 338;   // what the small pair leaves
        auto k = right.removeFromTop (130).withTrimmedTop (44);
        laneScroll.setBounds (k.withSizeKeepingCentre (76, 76));
        engraving (k.removeFromBottom (12).translated (0, 6), "SCROLL", 9.0f, false, juce::Justification::centred);
        right.removeFromTop (refStacked ? 24 : juce::jlimit (12, 24, 12 + spare));
        bDeleteAll.setBounds (right.removeFromTop (26).reduced (6, 0)); right.removeFromTop (8);
        bUnsoloAll.setBounds (right.removeFromTop (26).reduced (6, 0)); right.removeFromTop (8);
        bMixToAll.setBounds (right.removeFromTop (26).reduced (6, 0));
        {   // at the bottom (there's room in the smallest window too)
            auto h = right.removeFromBottom (58).reduced (6, 0);
            bHistory.setBounds (h.removeFromBottom (26));
            h.removeFromBottom (6);
            bUndo.setBounds (h.removeFromLeft ((h.getWidth() - 6) / 2));
            bRedo.setBounds (h.withTrimmedLeft (6));

            auto& version = timeline.versionBtn;
            for (auto* b : std::initializer_list<juce::TextButton*> { &bRef, &version }) b->getProperties().set ("iconOnly", ! refStacked);
            right.removeFromBottom (refStacked ? 16 : 6);
            auto v = right.removeFromBottom (refStacked ? 58 : 26).reduced (6, 0);
            if (refStacked)
            {
                bRef.setBounds (v.removeFromTop (26));
                version.setBounds (v.removeFromBottom (26));
            }
            else
            {
                bRef.setBounds (v.removeFromLeft ((v.getWidth() - 6) / 2));
                version.setBounds (v.withTrimmedLeft (6));
            }
        }
    }
    // ---- INPUT / MONITOR
    if (cards)
    {
        auto a = ioArea;
        ioLabel = a.removeFromLeft (labelW);
        monLabel = ventBox = {};
        a.reduce (10, 7);
        auto keys = a.removeFromLeft (124);
        bInput.setBounds (keys.removeFromTop (keys.getHeight() / 2).withTrimmedBottom (1));
        inChannel.setBounds (keys.withTrimmedTop (1));
        a.removeFromLeft (18);
        const int meterW = juce::jlimit (120, 210, a.getWidth() / 5);
        inMeter.setBounds (a.removeFromLeft (meterW).withSizeKeepingCentre (meterW, 44));
        a.removeFromLeft (18);
        bMonitor.setBounds (a.removeFromLeft (144));
        a.removeFromRight (4);
        loadMeter.setBounds (a.removeFromRight (66));
        a.removeFromRight (18);
        const int levelsW = juce::jmin (430, a.getWidth() - 2 * 108 - 26);
        levels.setBounds (a.removeFromRight (levelsW).withSizeKeepingCentre (levelsW, 50));
        a.removeFromRight (10);
        inGainKnob->setBounds (a.removeFromRight (108));
        clickKnob->setBounds (a.removeFromRight (108));
    }
    else
    {
        auto a = ioArea;
        ioLabel = a.removeFromLeft (labelW);
        a.reduce (10, 8);
        auto in = a.removeFromLeft (330);
        auto col = in.removeFromLeft (130);
        bInput.setBounds (col.removeFromTop (col.getHeight() / 2).reduced (0, 3));
        inChannel.setBounds (col.reduced (0, 3));
        in.removeFromLeft (10);
        inMeter.setBounds (in.withSizeKeepingCentre (in.getWidth(), 22));
        a.removeFromLeft (14);
        monLabel = a.removeFromLeft (labelW);
        a.removeFromLeft (14);
        bMonitor.setBounds (a.removeFromLeft (56).reduced (2, 2));
        a.removeFromLeft (16);
        ventBox = a.removeFromLeft (juce::jmin (220, a.getWidth() / 5));
        a.removeFromLeft (16);
        clickKnob->setBounds (a.removeFromLeft (64).withTrimmedTop (-6).withTrimmedBottom (-4));
        inGainKnob->setBounds (a.removeFromLeft (64).withTrimmedTop (-6).withTrimmedBottom (-4));
        a.removeFromLeft (14);
        a.removeFromRight (6);
        auto lv = a;
        {   // LOAD, at the right end
            auto ld = lv.removeFromRight (106);
            engraving (ld.removeFromLeft (42), "LOAD", 12.0f, true);
            loadMeter.setBounds (ld.withSizeKeepingCentre (ld.getWidth(), 18));
            lv.removeFromRight (14);
        }
        engraving (lv.removeFromLeft (56), "LEVELS", 12.0f, true);
        levels.setBounds (lv.withSizeKeepingCentre (lv.getWidth(), 26));
    }
    if (toast.isVisible()) toast.setCentrePosition (getWidth() / 2, getHeight() - 110);
    questionDim.setBounds (getLocalBounds());
}

void MainComponent::paint (juce::Graphics& g)
{
    // a full-window repaint: time it (finished in paintOverChildren)
    const auto clip = g.getClipBounds();
    paintStartMs = (double) clip.getWidth() * clip.getHeight() >= 0.6 * getWidth() * getHeight() ? juce::Time::getMillisecondCounterHiRes() : 0.0;
    Diagnostics::uiDoing (paintStartMs > 0 ? "drawing the whole window" : "drawing part of the window");
    // leather frame
    g.fillAll (Theme::leather);
    if (Theme::modern()) ambient.paint (g, Theme::panelStyle == Theme::PanelStyle::frosted);
    if (! Theme::modern())
    {
        juce::Random rnd (5);
        for (int i = 0; i < getWidth() * getHeight() / 900; ++i)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.06f));
            g.fillRect (rnd.nextFloat() * getWidth(), rnd.nextFloat() * getHeight(), 2.0f, 2.0f);
        }
    }
    paintSections (g);
    paintGlow (g);
    paintBays (g);
    paintFxFrame (g);
    paintPanelsAndLettering (g);
}

void MainComponent::paintSections (juce::Graphics& g)
{
    auto section = [&] (juce::Rectangle<int> r, Skin::Texture& tex, juce::Colour hi, juce::Colour lo, juce::uint32 seed)
    {
        if (Theme::soft())
        {
            g.setColour (Theme::beigeHi); g.fillRoundedRectangle (r.toFloat(), 8);
            g.setColour (Theme::line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8, 1);
            return;
        }
        tex.draw (g, r, hi, lo, seed, 0.07f);
        if (Theme::modern()) { g.setColour (Theme::line); g.drawRect (r, 1); return; }
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRect (r, 1);
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRect (r.reduced (1), 1);
        for (auto p : { r.getTopRight().toFloat() + juce::Point<float> (-10, 10), r.getBottomRight().toFloat() + juce::Point<float> (-10, -10) })
            Skin::screw (g, p, 4.0f, p.y * 0.07f);
    };
    section (songArea, songTex, Theme::bronzeHi, Theme::bronzeLo, 11);
    section (riffsArea, riffsTex, Theme::beigeHi.darker (0.05f), Theme::beigeLo, 12);
    section (recArea, recTex, Theme::beigeHi, Theme::beigeLo, 13);
    section (ioArea, ioTex, Theme::modern() ? Theme::bronzeHi : juce::Colour (0xff3a3b40), Theme::modern() ? Theme::bronzeHi : juce::Colour (0xff1c1d20), 14);
    Skin::rail (g, rail1);
    Skin::rail (g, rail2);
    Skin::sectionLabel (g, songLabel, "Song");
    Skin::sectionLabel (g, riffsLabel, "Riffs");
    Skin::sectionLabel (g, recLabel, "Riff Recorder");
    Skin::sectionLabel (g, ioLabel, "Input");
    Skin::sectionLabel (g, monLabel, "Monitor");

}

void MainComponent::paintBays (juce::Graphics& g)
{
    // recessed bays
    Skin::bezel (g, transportBox.toFloat(), 10, juce::Colour (0xff17181d));
    if (! Theme::soft()) Skin::bezel (g, fileBox.toFloat(), 6, juce::Colour (0xff17181d));
    Skin::bezel (g, timelineBox.toFloat(), 6, juce::Colour (0xff07080c));
    if (! laneBox.isEmpty()) Skin::bezel (g, laneBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, gridBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, progressBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, contentBox.toFloat(), 8, Theme::panel);
}

void MainComponent::paintPanelsAndLettering (juce::Graphics& g)
{
    const bool shadows = ! Theme::glassy() && ! Theme::soft();
    const float corner = Theme::soft() ? 6.0f : Theme::modern() ? 10.0f : 8.0f;
    for (auto box : { leftPanelA, leftPanelB })
    {
        if (shadows) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (box.toFloat().translated (0, 1.5f), 8); }
        g.setGradientFill (juce::ColourGradient (Theme::sidePanelHi, 0, (float) box.getY(), Theme::sidePanelLo, 0, (float) box.getBottom(), false));
        g.fillRoundedRectangle (box.toFloat(), corner);
        g.setColour (Theme::sidePanelLine); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), corner, 1);
    }
    {
        auto nb = notesBox.toFloat();
        if (shadows) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (nb.translated (0, 1.5f), 8); }
        g.setColour (Theme::modern() ? Theme::panel : juce::Colour (0xff1a1d2e)); g.fillRoundedRectangle (nb, corner);
        if (Theme::modern()) { g.setColour (Theme::line); g.drawRoundedRectangle (nb.reduced (0.5f), corner, 1); }
        if (! notesBox.isEmpty()) Skin::engrave (g, "RIFF NOTES", notesBox.reduced (12, 6).withHeight (14), juce::Justification::centredLeft, 12.0f, Theme::text);
    }
    // vent grille
    {
        auto v = ventBox.toFloat().reduced (0, 10);
        if (! Theme::modern()) { g.setColour (juce::Colour (0xff111114)); g.fillRoundedRectangle (v, v.getHeight() / 2); }
        if (Theme::modern()) g.setColour (juce::Colours::transparentBlack);
        if (! Theme::modern())
        for (float x = v.getX() + 14; x < v.getRight() - 12; x += 9)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6d6a66), x, 0, juce::Colour (0xff2a2928), x + 5, 0, false));
            g.fillRoundedRectangle (x, v.getY() + 4, 5, v.getHeight() - 8, 2.5f);
        }
    }
    // brand
    {
        // the icon and the lettering beside it, centred together in the space above THEME, PANELS and GLOW
        // (Bloom in the Window: its own font, and RIFF RECORDER in its own case)
        const bool soft = Theme::soft();
        const auto name = Brand::lettering ("RiffForge", soft ? Skin::ui (26.0f, true) : juce::Font (juce::FontOptions (30.0f, juce::Font::bold | juce::Font::italic)));
        const auto line = Brand::lettering (Theme::label ("RIFF RECORDER", true), soft ? Skin::ui (13.0f) : juce::Font (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.3f)));
        // the icon's dark tile starts and ends with the lettering: the top of RiffForge, the bottom of RIFF RECORDER
        constexpr float tile = 40.0f, gap = 9.0f;
        const float width = tile + gap + juce::jmax (name.getBounds().getWidth(), line.getBounds().getWidth());
        const auto area = brandBox.toFloat();
        const float x = std::round (area.getCentreX() - width / 2), y = std::round (area.getCentreY() - tile / 2), textX = x + tile + gap;
        if (soft) g.setOpacity (1.0f);
        brandIcon.draw (g, [] { return appIcon(); }, juce::Rectangle<float> (x, y, tile, tile).expanded (5));   // (the picture has a shadow around the tile)
        g.setColour (Theme::modern() ? Theme::text : juce::Colour (0xfff2ede2));
        g.fillPath (name, juce::AffineTransform::translation (textX, y - name.getBounds().getY()));
        g.setColour (soft ? Theme::muted : Theme::modern() ? Theme::accent : Theme::lcd);
        g.fillPath (line, juce::AffineTransform::translation (textX, y + tile - line.getBounds().getBottom()));
    }
    Brand::drawProjectMark (g, { (float) transportBox.getX(), (float) transportBox.getY() - 36.0f }, ! Theme::modern(), Theme::text.withAlpha (0.85f));
    for (auto& e : engravings)
        Skin::engrave (g, e.text, e.r, e.just, e.size, e.light ? Theme::text : Theme::ink);

}

// ================================================================ glow + tab lights
void MainComponent::InputLagWatch::check (const juce::MouseEvent& e)
{
    if (! Diagnostics::isOn()) return;
    const double now = (double) juce::Time::currentTimeMillis();
    const double lag = now - (double) e.eventTime.toMilliseconds();
    if (! late && lag > 1500.0 && lag < 600000.0)
    {
        late = true; worstMs = lag; lateSinceMs = (double) e.eventTime.toMilliseconds();   // when the first late one happened
        Diagnostics::log ("Clicks and mouse moves are reaching the window " + juce::String (lag / 1000.0, 1) + " s late (window "
                          + juce::String (owner.getWidth()) + " x " + juce::String (owner.getHeight()) + ", " + Theme::describe()
                          + ", the last full frame took " + juce::String (juce::roundToInt (owner.fullFrameMs)) + " ms)");
    }
    else if (late)
    {
        worstMs = juce::jmax (worstMs, lag);
        if (lag < 300.0)
        {
            late = false;
            Diagnostics::log ("Clicks reach the window on time again, after " + juce::String ((now - lateSinceMs) / 1000.0, 1)
                              + " s (at worst " + juce::String (worstMs / 1000.0, 1) + " s late)");
        }
    }
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    // 2.4.6: the record key says when a punch-in is set (recording replaces just those beats)
    if (st.punch.activeFor (st.selRiff) && rRec.isShowing() && layerEditor == nullptr)
    {
        const auto r = rRec.getBounds().toFloat();
        const auto tag = juce::Rectangle<float> (r.getCentreX() - 24.0f, r.getBottom() - 6.0f, 48.0f, 13.0f);
        g.setColour (Theme::rec); g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (juce::Colours::white);
        g.setFont (Skin::font (9.0f, true));
        g.drawText (TRANS ("PUNCH"), tag, juce::Justification::centred);
    }
    Diagnostics::uiDoing ("waiting for clicks and keys");
    if (paintStartMs <= 0) return;
    const double took = juce::Time::getMillisecondCounterHiRes() - paintStartMs;
    paintStartMs = 0;
    // rises at once when frames get slower (going full screen), settles back slowly
    fullFrameMs = took > fullFrameMs ? took : 0.8 * fullFrameMs + 0.2 * took;
}

void MainComponent::paintGlow (juce::Graphics& g)
{
    if (Theme::glow() <= 0) return;
    // 2.4.4: a stage scene sets the colours (Theme: the theme's own), and each part can be left dark
    const auto scene = Theme::sceneColours (Theme::glowScene);
    const auto warm = scene ? scene->first : Theme::modern() ? Theme::accent : juce::Colour (0xffff9d00);
    const auto second = scene ? scene->second : Theme::modern() ? Theme::accent : juce::Colour (0xffffd36a);
    // riff bank: a steady glow, a little stronger while something plays
    if (Theme::glowsAt (Theme::zoneRiffs))
        Skin::glow (g, gridBox.toFloat(), warm, (engine.isPlaying() ? 0.9f : 0.65f) * (Theme::modern() ? 1.0f : 1.4f), Theme::corner (6.0f, (float) gridBox.getHeight()));
    // master VU meters breathe with the signal
    if (Theme::glowsAt (Theme::zoneVu))
        for (auto* vu : { &vuL, &vuR })
        {
            auto b = vu->getBounds().toFloat().reduced (1);
            Skin::glow (g, b, scene ? warm : second, 0.3f + 0.7f * vu->level(), b.getHeight() * 0.5f);
        }
    // input: key and meter light up while the input is on
    if (engine.isInputEnabled() && Theme::glowsAt (Theme::zoneInput))
    {
        Skin::glow (g, bInput.getBounds().toFloat(), scene ? second : Theme::ok, 0.8f, 4.0f);
        Skin::glow (g, inMeter.getBounds().toFloat(), scene ? second : inMeter.levelColour(), 0.25f + 0.75f * inMeter.level(), 4.0f);
    }
    if (bMonitor.getToggleState() && Theme::glowsAt (Theme::zoneMonitor))
        Skin::glow (g, bMonitor.getBounds().toFloat().reduced (1), scene ? warm : Theme::soft() ? Theme::accent : Theme::ok, 0.9f, 6.0f);
    if (Theme::glowsAt (Theme::zoneLevels))
        Skin::glow (g, levels.getBounds().toFloat(), scene ? second : levels.levelColour(), 0.15f + 0.85f * levels.level(), 4.0f);
}

void MainComponent::repaintGlowAreas()
{
    if (Theme::glow() <= 0) return;
    const int m = Theme::glowReach() + 2;
    for (auto* c : std::initializer_list<juce::Component*> { &vuL, &vuR, &inMeter, &levels, &loadMeter, &bInput, &bMonitor })
        repaint (c->getBounds().expanded (m));
    repaint (gridBox.expanded (m));
}

// 2.4.5: FX FRAME around the LAYERS box (FxFrame.h)
FxFrame::Frame MainComponent::fxFrameNow()
{
    FxFrame::Frame f;
    f.style = Theme::frameStyle;
    if (currentTab != 0 || contentBox.isEmpty()) { f.style = Theme::FrameStyle::off; return f; }   // (the LAYERS tab only)
    const auto& r = st.riff();
    f.riff = Theme::frameRiff && ! r.fxOff && ! r.fxMute && (r.fx.active() || ! r.fxPlugins.empty());
    f.master = Theme::frameMaster && st.project.songFx.active();
    f.strength = (float) Theme::frameStrength / 10.0f;
    f.seconds = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    const auto pos = engine.getPosition();
    double phase = 0;
    if (pos.playing && ! pos.countIn)
        if (const auto* pr = st.project.findRiff (pos.riffId))
        {
            const double beats = pos.progress * pr->bars * pr->beatsPerBar;
            phase = beats - std::floor (beats);
        }
    f.bright = FxFrame::pulse (Theme::framePulse, pos.playing && ! pos.countIn, phase, f.seconds);
    return f;
}

void MainComponent::paintFxFrame (juce::Graphics& g)
{
    const auto f = fxFrameNow();
    if (! f.any()) return;
    const auto box = contentBox.toFloat().reduced (0.5f);
    if (frameEdgeFor != contentBox) { frameEdge = FxFrame::edgeOf (box, 8.0f, 5.0f); frameEdgeFor = contentBox; }
    FxFrame::paint (g, box, 8.0f, f, &frameEdge);
}

// 2.4.6: FRAME RATE
int MainComponent::frameHz() const
{
    const int rate = rateDropped ? juce::jmin (1, Theme::frameRate) : Theme::frameRate;
    return rate == 0 ? 15 : rate == 1 ? 30 : rate == 2 ? 60 : 0;
}

void MainComponent::applyFrameRate()
{
    const int hz = frameHz();
    if (hz == 0)
    {   // Match my screen: a step every time the screen refreshes (60, 120, 144...)
        animClock.stopTimer();
        if (vblank == nullptr) vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { frameTick(); });
    }
    else { vblank = nullptr; animClock.startTimerHz (hz); }
}

void MainComponent::frameTick()
{
    repaintFxFrame();
    const double now = juce::Time::getMillisecondCounterHiRes();
    auto* peer = getPeer();
    if (ambient.isAnimated() && isShowing() && ! (peer != nullptr && peer->isMinimised()))
    {
        // the next step waits at least as long as a full frame takes to draw (see fullFrameMs), so a slow
        // computer never queues up frames it can't draw
        const int hz = frameHz();
        // (Smooth and Match my screen leave less room: a quarter of a frame's drawing time, not a whole one)
        // 2.4.6: a big window (full screen at 1440p takes 45 ms or more a frame here) used to keep the UI busy most of
        // the time, so clicks and drags lagged. The animation now gets at most about 40% of it (2.5 frames' time), and
        // while a mouse button is down (a drag, a knob, a fader) a quarter of that, so what you're doing stays quick.
        double gap = juce::jmax (hz > 0 ? 1000.0 / hz - (hz > 30 ? 2.0 : 5.0) : 1.0, (hz > 0 && hz <= 30 ? 2.5 : 1.25) * fullFrameMs);
        if (fullFrameMs > 25.0) gap = juce::jmax (gap, 3.3 * fullFrameMs);   // (at most about 30% of the UI's time)
        // and when frames are slow, while you're using the mouse (moving it, or holding a button) the animation
        // slows further, so hovering, clicking and dragging answer at once
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
        const bool moved = mouse != lastMousePos;
        lastMousePos = mouse;
        if (moved) lastMouseMoveMs = now;
        if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) gap = juce::jmax (gap * 4.0, 120.0);
        else if (fullFrameMs > 20.0 && now - lastMouseMoveMs < 300.0) gap = juce::jmax (gap * 2.0, 80.0);
        if (lastFrameMs <= 0 || now - lastFrameMs >= gap)
        {
            const float dt = lastFrameMs > 0 ? (float) juce::jmin (0.25, (now - lastFrameMs) / 1000.0) : 1.0f / 30.0f;
            lastFrameMs = now;
            ambient.step (dt);
            ++ambientFrames;
            repaint();
        }
    }
    else lastFrameMs = 0;
}

void MainComponent::repaintFxFrame()
{
    const bool on = fxFrameNow().any();
    if (! on && ! frameShown) return;
    frameShown = on;
    // (only the ring round the box: its inside is the tab's own panel)
    const int m = FxFrame::reach(), in = 12;
    const auto outer = contentBox.expanded (m);
    repaint (outer.withHeight (m + in));
    repaint (outer.withTop (contentBox.getBottom() - in));
    repaint (outer.withWidth (m + in));
    repaint (outer.withLeft (contentBox.getRight() - in));
}

void MainComponent::styleEditors()
{
    riffName.applyFontToAllText (Theme::soft() ? Skin::ui (13.0f) : Skin::mono (13.0f));
    notes.applyFontToAllText (Theme::soft() ? Skin::ui (13.0f) : juce::Font (juce::FontOptions (13.0f)));
}

void MainComponent::setGlow (bool on, int level, bool save)
{
    Theme::glowOn = on;
    Theme::glowLevel = juce::jlimit (1, 10, level);
    glowToggle.setToggleState (on, juce::dontSendNotification);
    glowLevel.setValue (Theme::glowLevel);
    updateHeaderButtons();
    if (save)
    {
        st.props.getUserSettings()->setValue (glowKey(), on);
        st.props.getUserSettings()->setValue ("glowLevel", Theme::glowLevel);
    }
    repaint();
    for (auto* c : getChildren()) c->repaint();
    grid.repaint();
}

void MainComponent::updateTabLights()
{
    const auto& rf = st.riff();
    const auto& rack = st.riff().rack;
    bool plug = false;
    for (int i = 0; i < engine.numPlugins(); ++i) plug = plug || ! engine.isPluginBypassed (i);
    const bool rec = engine.isRecording();
    struct L { bool on; juce::Colour c; };
    const L lights[] = {
        { rec || rf.numTakes() > 0, rec ? Theme::rec : Theme::ok },                                   // LAYERS
        { rf.drums.enabled && ! rf.drumMute, Theme::ok },                                     // DRUMS
        { rf.bass.enabled && ! rf.bassMute && ! rf.bass.notes.empty(), Theme::ok },          // BASS
        { rack.gate.on || rack.comp.on || rack.amp.on || rack.cab.on || rack.chorus.on || rack.delay.on || rack.reverb.on, Theme::ok },   // AMP RACK
        { plug, Theme::ok },                                                                          // PLUGINS
        { engine.isInputEnabled(), Theme::ok },                                                       // TUNER
        { engine.deviceManager.getCurrentAudioDevice() != nullptr, Theme::ok },                      // SETTINGS
    };
    for (int i = 0; i < tabButtons.size() && i < (int) std::size (lights); ++i)
    {
        auto& p = tabButtons[i]->getProperties();
        const auto argb = (juce::int64) lights[i].c.getARGB();
        if ((bool) p["engaged"] != lights[i].on || (juce::int64) p.getWithDefault ("engagedColour", 0) != argb || (double) p.getWithDefault ("glowSeen", -1.0) != (double) Theme::glow())
        {
            p.set ("engaged", lights[i].on);
            p.set ("engagedColour", argb);
            p.set ("glowSeen", (double) Theme::glow());
            tabButtons[i]->repaint();
        }
    }
}

// ================================================================ timer
int MainComponent::currentBlock() const
{
    auto pos = const_cast<AudioEngine&> (engine).getPosition();
    if (! pos.playing || engine.mode() != PlayMode::song) return -1;
    int acc = 0;
    for (int i = 0; i < (int) st.project.song.size(); ++i)
    {
        acc += st.project.song[(size_t) i].repeats;
        if (pos.segIndex < acc) return i;
    }
    return -1;
}

// LOAD, and a heads-up when the audio struggles: the load stays near the limit for a few seconds
// while playing, or the driver reports dropouts. At most once every 2 minutes.
void MainComponent::watchLoad()
{
    const float load = (float) engine.deviceManager.getCpuUsage();
    loadSmooth += (load > loadSmooth ? 0.3f : 0.05f) * (load - loadSmooth);
    loadMeter.setFraction (loadSmooth);
    auto* dev = engine.deviceManager.getCurrentAudioDevice();
    const int xruns = dev != nullptr ? dev->getXRunCount() : -1;   // -1: the driver doesn't say
    if (++tooltipTicks % 15 == 0)
        loadMeter.setTooltip ("LOAD: how hard the audio is working (" + juce::String (juce::roundToInt (loadSmooth * 100)) + "% of the time it has)."
                              " Near the top, it can crackle: a bigger buffer in SETTINGS gives it more time.");
    const bool active = engine.isPlaying() || engine.isRecording();
    {   // 2.4.6: FRAME RATE never at the sound's expense: Smooth or Match my screen drop to Default while the audio works hard
        // (over 70% for 2 seconds), and come back once it has been calm (under 50%) for 10
        busyTicks = Theme::frameRate >= 2 && active && loadSmooth > 0.7f ? busyTicks + 1 : 0;
        calmTicks = rateDropped && loadSmooth < 0.5f ? calmTicks + 1 : 0;
        if (! rateDropped && busyTicks > 30 * 2)
        {
            rateDropped = true; busyTicks = 0;
            applyFrameRate();
            Diagnostics::log ("Frame rate back to Default: LOAD " + juce::String (juce::roundToInt (loadSmooth * 100)) + "%");
            toast.show (TRANS ("The audio is working hard, so the animations are back to Default (30 a second) for now. They speed up again once it's calm."), {}, {}, {}, {}, 6000);
        }
        else if (rateDropped && (calmTicks > 30 * 10 || Theme::frameRate < 2)) { rateDropped = false; calmTicks = 0; applyFrameRate(); }
    }
    highLoadTicks = active && loadSmooth > 0.85f ? highLoadTicks + 1 : 0;
    const bool newDropouts = active && xruns > 0 && lastXruns >= 0 && xruns > lastXruns;
    lastXruns = xruns;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if ((highLoadTicks > 30 * 4 || newDropouts) && now - lastLoadWarnMs > 120000.0)
    {
        lastLoadWarnMs = now;
        highLoadTicks = 0;
        const auto why = newDropouts ? juce::String ("The audio just dropped out") : "The audio is working at " + juce::String (juce::roundToInt (loadSmooth * 100)) + "%";
        Diagnostics::log ("Heads-up shown: " + why + (dev ? ", buffer " + juce::String (dev->getCurrentBufferSizeSamples()) : juce::String()));
        toast.show (why + ". If it crackles: a bigger buffer in SETTINGS, plugging in a laptop, or turning off amps and effects you aren't using helps.",
                    "Settings", [this] { showTab ("SETTINGS"); }, {}, {}, 12000);
    }
}

// Every minute, while there are unsaved changes, a copy of the song goes to the recovery folder (on
// a background thread: the takes are shared, not copied), and right after each take. Not while recording.
void MainComponent::autosaveTick()
{
    // a take just finished (a single take, a loop session or a punch-in): keep a copy now rather than
    // up to a minute later, so a crash then doesn't lose it
    const bool recording = engine.isRecording();
    if (wasRecording && ! recording) autosaveTicks = 30 * 60;
    wasRecording = recording;
    if (++autosaveTicks < 30 * 60) return;
    if (! recoveryAsked || ! st.dirty || st.changeCount == autosavedChange || autosaving || engine.isRecording()) return;
    autosaveTicks = 0;
    autosavedChange = st.changeCount;
    autosaving = true;
    engine.storePluginStates();   // (plugins' settings are read here, on the message thread)
    auto copy = std::make_shared<Project> (st.project);
    const auto original = st.file;
    recoveryPool.addJob ([this, copy, original]
    {
        juce::String err;
        const bool ok = Recovery::save (*copy, original, err);
        if (! ok && err.isNotEmpty()) Diagnostics::log ("Couldn't save the recovery copy: " + err);
        autosaving = false;
    });
}

// At launch: a copy left behind means RiffForge didn't close properly last time
void MainComponent::offerRecovery (std::function<void (bool recovered)> then)
{
    const auto info = Recovery::pending();
    if (! info) { recoveryAsked = true; if (then) then (false); return; }
    recoveryOffered = true;
    Diagnostics::log ("Found unsaved work from " + info->savedAt.toString (true, true) + " (" + info->name + ")");
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon, "Recover unsaved work?",
                                  "RiffForge didn't close properly last time. Your unsaved work on \"" + info->name + "\" was kept from "
                                  + info->savedAt.toString (true, true, false) + ".\n\nRecover it? (Save it afterwards to keep it.)",
                                  "Recover", "Discard", this),
                                  [this, info = *info, then] (int r)
                                  {
                                      recoveryAsked = true;
                                      if (r != 1) { Recovery::clear(); if (then) then (false); return; }
                                      Project p; juce::String err;
                                      if (! loadProjectFile (p, info.copy, err)) { st.say ("Couldn't recover it: " + err); if (then) then (false); return; }
                                      if (auto* w = startWindow.getComponent()) w->exitModalState (0);
                                      p.name = info.name;
                                      loadProject (std::move (p), info.original.existsAsFile() ? info.original : juce::File(), true, [this, info, then]
                                      {
                                          st.dirty = true;   // still unsaved: SAVE puts it back where it was
                                          st.history.neverSaved();
                                          updateTitle();
                                          toast.show ("Recovered " + info.name + ". Save it to keep it.", "Save", [this] { cmdSave (false); }, {}, {}, 12000);
                                          if (then) then (true);
                                      });
                                  });
}

void MainComponent::timerCallback()
{
    Diagnostics::uiBeat();
    if (const bool asking = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent()) != nullptr; asking != questionDim.isVisible())
    {   // a question came up, or was answered
        questionDim.setVisible (asking);
        if (asking) questionDim.toFront (false);
    }
    Diagnostics::uiDoing ("updating the meters and animation");
    if (const bool front = juce::Process::isForegroundProcess(); front != wasInFront)
    {
        // (playback dragged with another window in front on Windows: power throttling, or another
        // program changing the interface's sample rate. This shows which.)
        wasInFront = front;
        if (Diagnostics::isOn())
        {
            juce::String what = front ? "RiffForge is in front again" : "RiffForge went to the background";
            if (auto* dev = engine.deviceManager.getCurrentAudioDevice())
                what << " (" << dev->getTypeName() << ", " << juce::String (dev->getCurrentSampleRate(), 0) << " Hz, buffer " << dev->getCurrentBufferSizeSamples()
                     << ", dropouts so far " << dev->getXRunCount() << ", CPU " << juce::String (engine.deviceManager.getCpuUsage() * 100.0, 0) << "%"
                     << (engine.isPlaying() ? ", playing" : "")
                     << (audioThreadRaised() > 0 ? ", audio thread at Pro Audio priority" : audioThreadRaised() < 0 ? ", audio thread priority NOT raised" : "") << ")";
            Diagnostics::log (what);
        }
    }
    st.meterIn = engine.takeInputPeak();
    inMeter.push (st.meterIn);
    const float l = engine.takeOutputPeakL(), r = engine.takeOutputPeakR();
    st.meterOut = juce::jmax (l, r);
    engine.takeOutputPeak();
    vuL.push (l); vuR.push (r);
    const auto loud = engine.takeOutputMeanSquare();
    levels.push (l, 0, loud.first); levels.push (r, 1, loud.second);
    watchLoad();
    historyTick();
    autosaveTick();
    repaintGlowAreas();
    updateTabLights();
    // (2.4.6: the animated themes and the FX FRAME step in frameTick, at LOOK's FRAME RATE)
    Diagnostics::uiDoing ("waiting for clicks and keys");

    const auto pos = engine.getPosition();
    if (! pos.playing)
    {
        progress.set (-1, false, false);
        lanes.setPlayhead (-1, false);
        if (layerEditor != nullptr) layerEditor->setPlayhead (-1, false);
        grid.setLive ({});
        drumPanel->setPlayStep (-1);
        bassPanel->setPlayStep (-1);
        { timeline.setPlayhead (songPaused.seg >= 0 ? pausedAt : -1.0); songTimer.setTime (timeline.playheadSeconds()); }   // paused: the playhead stays where it stopped
        return;
    }
    if (pos.countIn) { progress.set (0, true, true); return; }
    const bool here = pos.riffId == st.selRiff && pos.riffId.isNotEmpty();
    progress.set (here ? pos.progress : -1, engine.isRecording(), false);
    lanes.setPlayhead (here ? pos.progress : -1, engine.isRecording());
    if (layerEditor != nullptr) { layerEditor->setPlayhead (here ? pos.progress : -1, engine.isRecording()); layerEditor->bank.setLive (pos.riffId); }
    grid.setLive (pos.riffId);
    {
        // where in the (1, 2 or 4 bar) pattern the drummer is
        const auto& d = st.riff().drums;
        const int bars = juce::jmax (1, d.bars);
        drumPanel->setPlayStep (here ? ((pos.bar - 1) % bars) * d.stepsPerBar() + pos.step : -1);
        const auto& b = st.riff().bass;
        bassPanel->setPlayStep (here && b.bars > 0 ? ((pos.bar - 1) % b.bars) * b.stepsPerBar + pos.step : -1);
    }
    if (engine.mode() == PlayMode::song)
    {
        double t = 0;
        auto segs = st.project.songSegments();
        for (int i = 0; i < pos.segIndex && i < (int) segs.size(); ++i) t += st.project.riffSeconds (*st.project.findRiff (segs[(size_t) i]));
        { timeline.setPlayhead (t + pos.seconds); songTimer.setTime (timeline.playheadSeconds()); }
    }
    else { timeline.setPlayhead (-1); songTimer.setTime (timeline.playheadSeconds()); }
}

// ================================================================ transport actions
void MainComponent::playRiff()
{
    st.mode = PlayMode::loop;
    engine.play (PlayMode::loop, st.selRiff);
}

// The song's play button: playing, it pauses (remembering where); paused, it carries on from there.
// STOP, rewind, skip, playing a riff or changing the song forget the pause.
void MainComponent::toggleSongPause()
{
    if (engine.isPlaying() && engine.mode() == PlayMode::song && ! engine.isRecording())
    {
        const auto pos = engine.getPosition();
        engine.stop();
        songPaused = { pos.segIndex, pos.samples, st.project.songSegments() };
        double t = 0;
        for (int i = 0; i < pos.segIndex && i < (int) songPaused.segs.size(); ++i)
            if (auto* r = st.project.findRiff (songPaused.segs[(size_t) i])) t += st.project.riffSeconds (*r);
        pausedAt = t + pos.seconds;
        { timeline.setPlayhead (pausedAt); songTimer.setTime (timeline.playheadSeconds()); }
        return;
    }
    // carry on, if the song's still the one that was paused
    if (songPaused.seg >= 0 && songPaused.segs == st.project.songSegments() && songPaused.seg < (int) songPaused.segs.size())
    {
        st.mode = PlayMode::song;
        const auto p = songPaused;
        songPaused = {};
        if (engine.play (PlayMode::song, st.selRiff, p.seg, p.samples)) return;
    }
    songPaused = {};
    playSong (0);
}

void MainComponent::seekSong (double seconds, bool done)
{
    const auto segs = st.project.songSegments();
    if (segs.empty() || engine.isRecording()) return;
    // which riff of the song that is, and how far into it
    double t = 0;
    int seg = (int) segs.size() - 1;
    double into = 0;
    for (int i = 0; i < (int) segs.size(); ++i)
    {
        const auto* r = st.project.findRiff (segs[(size_t) i]);
        const double len = r != nullptr ? st.project.riffSeconds (*r) : 0.0;
        if (seconds < t + len || i == (int) segs.size() - 1) { seg = i; into = juce::jlimit (0.0, juce::jmax (0.0, len - 0.001), seconds - t); break; }
        t += len;
    }
    const bool playingSong = engine.isPlaying() && engine.mode() == PlayMode::song;
    if (playingSong && ! done) return;   // (it jumps when the mouse is let go; the marker shows where meanwhile)
    const auto samples = (juce::int64) std::llround (into * engine.getSampleRate());
    if (playingSong)
    {
        st.mode = PlayMode::song;
        engine.play (PlayMode::song, st.selRiff, seg, samples);
        return;
    }
    // stopped (or looping a riff): the song waits there, like a pause; PLAY carries on from it
    if (engine.isPlaying()) engine.stop();
    songPaused = { seg, samples, segs };
    pausedAt = t + into;
    { timeline.setPlayhead (pausedAt); songTimer.setTime (timeline.playheadSeconds()); }
}

void MainComponent::playSong (int fromBlock)
{
    int seg = 0;
    for (int i = 0; i < fromBlock && i < (int) st.project.song.size(); ++i) seg += st.project.song[(size_t) i].repeats;
    st.mode = PlayMode::song;
    if (! engine.play (PlayMode::song, st.selRiff, seg)) st.say ("The song is empty - drag riffs onto the timeline first");
}

void MainComponent::toggleRecord()
{
    if (engine.isRecording()) { Diagnostics::log ("Recording stopped"); engine.stop(); return; }
    if (st.riff().numLayers() == 0)
    {   // like RiffWorks: recording on a riff with no layers makes its first
        st.arm (Project::addLayer (st.riff()));
        st.changed (R_EDITOR | R_RIFFS);
    }
    if (st.armed < 0 || st.armed >= st.riff().numLayers())
    {
        st.say ("No layer is armed - click a layer's arm button (or press 1-9) to choose where to record");
        return;
    }
    if (! engine.isInputEnabled()) toggleInput();
    if (! engine.isInputEnabled()) return;
    // 2.4.6: more layers can record along, and each can have an input of its own: they all have to be there
    if (! st.tidyAlso()) { refresh (R_EDITOR); return; }   // (it said why)
    const int inputs = engine.activeInputNames().size();
    auto armedNow = st.alsoArmed;
    armedNow.insert (armedNow.begin(), st.armed);
    for (int layer : armedNow)
        if (const int in = st.ownInput (layer); in >= inputs || (in == LayerMix::mixInput && inputs < 2))
        {
            st.say (TRANS ("LAYER records from input NUM, but the audio device has only COUNT on: switch more on in SETTINGS, or click the layer's icon for another input")
                        .replace ("NUM", in < 0 ? juce::String ("1+2") : juce::String (in + 1)).replace ("COUNT", juce::String (inputs)).replace ("LAYER", st.riff().layerName (layer)));
            return;
        }
    juce::String err;
    st.mode = PlayMode::loop;
    if (st.project.loopTakes) { loopSession = {}; loopSession.mute = st.project.loopMuteTakes; }
    pendingPunch = {};
    // punch-in: one pass, keeping the layer's take outside the punch range
    juce::int64 punchFrom = -1, punchTo = -1, startAt = 0, stopAt = -1;
    // (2.4.6: with a punch range, only the armed layer records: the others' takes aren't replaced)
    const bool ranged = st.punch.activeFor (st.selRiff), several = ! st.alsoArmed.empty();
    const bool punching = ranged && st.riff().takes[(size_t) st.armed].isNotEmpty();
    if (punching)
    {
        const double beat = engine.getSampleRate() * 60.0 / st.riff().beatBpm();
        punchFrom = (juce::int64) std::llround (st.punch.fromBeat * beat);
        punchTo = (juce::int64) std::llround (st.punch.toBeat * beat);
        // 2.4.6: play from the punch's LEAD IN (the riff's start, or 1 or 2 bars before), stop a beat after it
        const int lead = RiffProgress::punchLeadIn (st);
        if (lead > 0)
            startAt = (juce::int64) std::llround (juce::jmax (0.0, std::floor (st.punch.fromBeat / st.riff().beatsPerBar) - lead) * st.riff().beatsPerBar * beat);
        stopAt = (juce::int64) std::llround ((st.punch.toBeat + 1.0) * beat);
    }
    else if (ranged && several)
        st.say (TRANS ("Punch-in needs a take to punch into: recording the whole riff on LAYER, and on no other layer").replace ("LAYER", st.riff().layerName (st.armed)));
    else if (ranged)
        st.say ("Punch-in needs a take to punch into - recording the whole riff on this empty layer");
    const bool loopTakes = st.project.loopTakes && ! punching && (ranged || ! several);
    if (punching && st.project.loopTakes) st.say ("Punch-in records one pass (TAKES: LOOP is for whole takes)");
    // (2.4.6: the engine takes the other layers along on single takes only)
    if (punching && several) st.say (TRANS ("Punch-in records one layer: only LAYER is recorded this time").replace ("LAYER", st.riff().layerName (st.armed)));
    else if (several && ! ranged && st.project.loopTakes) st.say (TRANS ("Several layers at once record one pass (TAKES: LOOP is for one layer)"));
    const bool ok = engine.record (st.armed, st.selRiff, err, loopTakes, ! st.project.loopMuteTakes, punchFrom, punchTo, startAt, stopAt, ! ranged);
    if (ok && engine.recordingsProblem.isNotEmpty()) { st.say (engine.recordingsProblem); Diagnostics::log (engine.recordingsProblem); }
    if (ok && engine.lastRecordingFile != juce::File()) Diagnostics::log ("Recording to " + engine.lastRecordingFile.getFullPathName());
    Diagnostics::log (juce::String (ok ? "Recording started" : "Recording didn't start") + ": layer " + juce::String (st.armed + 1)
                      + (st.project.loopTakes ? (st.project.loopMuteTakes ? ", TAKES LOOP" : ", TAKES LOOP (NO MUTE)") : ", TAKES SINGLE")
                      + ", lead-in " + juce::String (st.project.countInBars) + " bar(s), input " + juce::String (st.inputOf (st.armed) + 1)
                      + [this, ranged] { juce::String s; if (! ranged) for (int a : st.alsoArmed) s << ", also layer " << (a + 1) << " from input " << (st.inputOf (a) + 1); return s; }()
                      + (ok ? juce::String() : " - " + err)
                      + (Diagnostics::isOn() ? "\n" + engine.latencyReport (engine.effectiveOffsetMs (st.project.latencyOffsetMs)) : juce::String()));
    if (! ok) st.say (err);
    else if (punching) pendingPunch = { st.selRiff, punchFrom, punchTo };
}

// Loop recording: the first take replaces the armed layer's, each one after it gets a new layer.
void MainComponent::loopTake (const juce::String& riffId, int track, int pass, const juce::String& takeId)
{
    auto* r = st.project.findRiff (riffId);
    if (r == nullptr || track < 0 || track >= r->numLayers()) return;
    const auto layer = r->names[(size_t) track];
    if (pass == 0)
    {
        loopSession.riffId = riffId; loopSession.takeName = layer; loopSession.newLayers.clear();
        r->takes[(size_t) track] = takeId;
    }
    else
    {
        const int i = Project::addTakeLayer (*r, track, pass + 1, takeId, loopSession.mute);
        if (i < 0)
        {   // out of layers: end the session (stop() can't be called from inside the engine's hand-over)
            juce::MessageManager::callAsync ([this] { if (engine.isLoopRecording()) engine.stop(); });
            st.say ("Stopped: a riff can have up to " + juce::String (kMaxLayers) + " layers");
            return;
        }
        loopSession.newLayers.push_back (r->names[(size_t) i]);
        if (r->numLayers() >= kMaxLayers)
            juce::MessageManager::callAsync ([this] { if (engine.isLoopRecording()) engine.stop(); });
    }
    st.changed (R_EDITOR | R_RIFFS);
    if (engine.isLoopRecording())
        toast.show ("Take " + juce::String (pass + 1) + " recorded" + (pass == 0 ? " on " + layer : juce::String())
                    + " - keep playing, or press stop when you're done");
}

// MUTE next to TAKES: for the next loop recording, and during one, the takes recorded so far too.
void MainComponent::setLoopMute (bool mute)
{
    st.project.loopMuteTakes = mute;
    if (engine.isLoopRecording() && loopSession.riffId.isNotEmpty())
    {
        loopSession.mute = mute;
        if (auto* r = st.project.findRiff (loopSession.riffId))
            for (auto& name : loopSession.newLayers)
                for (int i = 0; i < r->numLayers(); ++i)
                    if (r->names[(size_t) i] == name) r->mix[(size_t) i].mute = mute;
        engine.setLoopHearTakes (! mute);
        toast.show (mute ? "Takes muted: you hear the riff without them" : "Hearing your takes while you record the next");
        st.changed (R_EDITOR | R_RIFFS | R_TRANSPORT);
    }
    else
    {
        toast.show (mute ? "Loop takes will be muted" : "Loop takes will play while you record the next");
        st.changed (R_TRANSPORT, false);
    }
    Diagnostics::log (juce::String ("Loop takes ") + (mute ? "muted" : "unmuted") + (engine.isLoopRecording() ? " while recording" : ""));
}

juce::String MainComponent::loopMessage (int takes, const juce::String& layer, const juce::String& riff, bool canComp)
{
    return takes == 1 ? "Recorded " + layer + " on " + riff
         : canComp ? juce::String (takes) + " takes of " + layer + " on " + riff + ": COMP builds one take from the best bars"
                   : "Recorded " + juce::String (takes) + " takes on " + riff + ": take 1 on " + layer + ", the others on new layers";
}

void MainComponent::showMessageForTesting (int which)
{
    toast.hide();
    busyNote.setVisible (false);
    if (which == 0) toast.show ("Added Guitar Rig 5");
    else if (which == 1) toast.show ("Deleted layer Lead", "Undo", [] {});
    else if (which == 2) toast.show ("Couldn't save: the disk is full");
    else if (which == 3) busyNote.show (*this, "Loading plugins", "Guitar Rig 5", 3.0f / 23.0f, "3 of 23");
    else if (which == 4) busyNote.show (*this, "Opening My Song (240 MB)...", "Big songs take a little longer to open. RiffForge isn't frozen.");
    else if (which == 5) busyNote.show (*this, "Closing plugins", "Kontakt 7", 3.0f / 23.0f, "4 of 23");
}

void MainComponent::showLoopToastForTesting (int layer, int takes)
{
    toast.show (loopMessage (takes, st.riff().layerName (layer), st.riff().name, true), "Comp", [] {}, "Undo", [] {}, 60000);
}

void MainComponent::loopFinished (const juce::String& riffId, int, int takes)
{
    auto* r = st.project.findRiff (riffId);
    if (r == nullptr || takes == 0 || loopSession.riffId != riffId) return;
    const auto session = loopSession;
    takes = 1 + (int) session.newLayers.size();     // passes after the layer limit weren't kept
    // With takes to choose from, COMP is one click (or C) away: it builds one take from the best bars.
    const bool canComp = takes > 1 && session.mute;
    const auto msg = loopMessage (takes, session.takeName, r->name, canComp);
    int layerIndex = -1;
    for (int i = 0; i < r->numLayers(); ++i) if (r->names[(size_t) i] == session.takeName) { layerIndex = i; break; }
    // (the whole session is one step: none are made while it's recording)
    st.history.name (takes == 1 ? "Record " + session.takeName : "Record " + juce::String (takes) + " takes of " + session.takeName);
    if (canComp && layerIndex >= 0)
        sayWithUndo (msg, "Comp", [this, layerIndex, riffId] { if (st.selRiff != riffId) selectRiff (riffId); st.openComp (layerIndex); }, 10000);
    else
        sayWithUndo (msg);
}

juce::Image MainComponent::appIcon()
{
    return juce::ImageCache::getFromMemory (BinaryData::icon_png, BinaryData::icon_pngSize);
}

void MainComponent::addRecent (const juce::File& f)
{
    if (! f.hasFileExtension ("riffforge")) return;   // a RiffWorks song is only listed once it's saved as a RiffForge song
    recent.addFile (f);
    saveRecent();
}

void MainComponent::saveRecent()
{
    st.props.getUserSettings()->setValue ("recentProjects", recent.toString());
    st.props.saveIfNeeded();
}

void MainComponent::showStartWindow (bool atLaunch)
{
    if (startWindow != nullptr) { startWindow->toFront (true); return; }
    // unsaved work from a session that didn't close properly: ask about it first
    if (atLaunch && ! recoveryAsked && Recovery::pending())
    {
        offerRecovery ([this] (bool recovered) { if (! recovered) showStartWindow (true); });
        return;
    }
    auto* screen = new StartScreen (recent.getAllFilenames(), appIcon());
    screen->setLanguages (Language::available(), Language::chosen (*st.props.getUserSettings()));   // 2.4.6
    screen->onLanguage = [this, screen] (const juce::String& code)
    {
        Language::choose (*st.props.getUserSettings(), code);
        st.props.saveIfNeeded();
        Language::apply (code);
        screen->retranslate();
    };
    auto finish = [this] (std::function<void()> then)
    {
        if (auto* w = startWindow.getComponent()) w->exitModalState (0);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), then]
        {
            if (sp) { if (then) then(); sp->grabKeyboardFocus(); }
        });
    };
    // (cmdNew and cmdOpen ask about unsaved changes themselves)
    screen->onNew = [this, finish, atLaunch] { finish (atLaunch ? std::function<void()>() : [this] { cmdNew(); }); };   // at launch a fresh song is already open
    screen->onBrowse = [this, finish] { finish ([this] { cmdOpen(); }); };
    screen->onRiffWorksSong = [this, finish] { finish ([this] { cmdOpenRiffWorksSong(); }); };
    screen->onRiffWorksFolder = [this, finish] { finish ([this] { cmdImportRiffWorksFolder(); }); };
    screen->list.onOpen = [this, finish, atLaunch] (const juce::File& f)
    {
        finish ([this, f, atLaunch] { if (atLaunch) openFile (f); else confirmDiscard ([this, f] { openFile (f); }); });
    };
    screen->list.onRemove = [this] (const juce::File& f) { recent.removeFile (f); saveRecent(); };
    screen->currentVersion = currentAppVersion();
    screen->onUpdateButton = [this]
    {
        if (updateCheckState == (int) StartScreen::UpdateState::available && latestRelease != nullptr) showUpdateWindow (latestRelease.get());
        else startUpdateCheck (true);
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (screen);
    o.dialogTitle = atLaunch ? "Welcome to RiffForge" : "RiffForge";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.useBottomRightCornerResizer = false;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    startWindow = o.launchAsync();
    if (auto* w = startWindow.getComponent()) w->setIcon (appIcon());
    showUpdateStateOnStartScreen();
}

void MainComponent::showRecentsWindow()
{
    if (recentsWindow != nullptr) { recentsWindow->toFront (true); return; }
    if (startWindow != nullptr) startWindow->exitModalState (0);   // (it has the same list)
    auto* screen = new RecentsScreen (recent.getAllFilenames());
    auto finish = [this] (std::function<void()> then)
    {
        if (auto* w = recentsWindow.getComponent()) w->exitModalState (0);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), then]
        {
            if (sp) { if (then) then(); sp->grabKeyboardFocus(); }
        });
    };
    screen->list.onOpen = [this, finish] (const juce::File& f) { finish ([this, f] { confirmDiscard ([this, f] { openFile (f); }); }); };
    screen->list.onRemove = [this] (const juce::File& f) { recent.removeFile (f); saveRecent(); };
    screen->onBrowse = [this, finish] { finish ([this] { cmdOpen(); }); };   // (asks about unsaved changes itself)
    screen->onClose = [finish] { finish ({}); };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (screen);
    o.dialogTitle = "Recent Projects";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.useBottomRightCornerResizer = false;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    recentsWindow = o.launchAsync();
    if (auto* w = recentsWindow.getComponent()) w->setIcon (appIcon());
    screen->focusList();
}

RecentsScreen* MainComponent::recentsScreen() const
{
    if (auto* w = recentsWindow.getComponent()) return dynamic_cast<RecentsScreen*> (w->getContentComponent());
    return nullptr;
}

StartScreen* MainComponent::startScreen() const
{
    if (auto* w = startWindow.getComponent()) return dynamic_cast<StartScreen*> (w->getContentComponent());
    return nullptr;
}

void MainComponent::showUpdateStateOnStartScreen()
{
    if (auto* s = startScreen())
        s->setUpdateState ((StartScreen::UpdateState) updateCheckState, latestRelease != nullptr ? latestRelease->version : juce::String());
}

void MainComponent::audioStarted (bool micGranted)
{
    refresh (R_SETUP | R_TRANSPORT);
    if (! micGranted)
        toast.show ("Microphone access is off, so RiffForge can't hear your guitar", "Settings", [] { MicAccess::openPrivacySettings(); });
}

void MainComponent::toggleInput()
{
    const bool on = ! engine.isInputEnabled();
    if (on && MicAccess::status() == MicAccess::Status::denied)
    {
        toast.show ("Allow RiffForge under Privacy & Security > Microphone, then restart it", "Settings", [] { MicAccess::openPrivacySettings(); });
        return;
    }
    if (on && ! engine.isAudioOpen()) { st.say ("Waiting for microphone permission..."); return; }
    if (on && engine.deviceManager.getCurrentAudioDevice() == nullptr) { st.say ("No audio device open - pick one in Settings"); showTab ("SETTINGS"); return; }
    if (on && engine.activeInputNames().isEmpty()) { st.say ("No input channels are enabled - turn one on in Settings"); showTab ("SETTINGS"); return; }
    engine.setInputEnabled (on);
    refresh (R_TRANSPORT);
}

void MainComponent::selectRiff (const juce::String& id)
{
    st.selRiff = id;
    if (engine.isPlaying() && engine.mode() == PlayMode::loop && ! engine.isRecording()) engine.setLoopRiff (id);
    refresh (R_RIFFS | R_EDITOR | R_DRUMS | R_TRANSPORT | R_AMP);   // R_TRANSPORT: this riff's tempo + time signature; R_AMP: its tone
}

void MainComponent::createRiff()
{
    // start from the selected riff's tempo, time signature, length, mix and tone
    auto r = st.project.makeRiff ("Riff " + juce::String (st.project.riffs.size() + 1), st.project.findRiff (st.selRiff));
    if (auto* cur = st.project.findRiff (st.selRiff))
    {
        r.bpm = cur->bpm; r.beatsPerBar = cur->beatsPerBar; r.beatUnit = cur->beatUnit; r.bars = cur->bars;
        r.drums = defaultDrums (r.beatsPerBar);
    }
    st.project.riffs.push_back (r);
    st.changed (R_RIFFS | R_SONG);
    selectRiff (r.id);
}

void MainComponent::duplicateRiff()
{
    auto copy = st.project.duplicateRiff (st.riff(), st.riff().name + " copy");   // its layers and takes too
    auto it = std::find_if (st.project.riffs.begin(), st.project.riffs.end(), [this] (auto& r) { return r.id == st.selRiff; });
    st.project.riffs.insert (it + 1, copy);
    st.history.name ("Duplicate " + st.riff().name);
    st.changed (R_RIFFS | R_SONG);
    selectRiff (copy.id);
}

void MainComponent::deleteRiff()
{
    if (st.project.riffs.size() <= 1) { st.say ("A project needs at least one riff"); return; }
    auto doDelete = [this]
    {
        const auto id = st.selRiff;
        auto& rs = st.project.riffs;
        auto it = std::find_if (rs.begin(), rs.end(), [&] (auto& r) { return r.id == id; });
        const auto idx = (size_t) std::distance (rs.begin(), it);
        const auto name = it->name;
        rs.erase (it);
        st.project.removeFromSongs (id);   // (every version of the song)
        st.changed (R_RIFFS | R_SONG);
        sayWithUndo ("Deleted " + name);
        selectRiff (rs[idx > 0 ? idx - 1 : 0].id);
    };
    if (st.riff().numTakes() == 0) { doDelete(); return; }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete riff",
                                  "Delete \"" + st.riff().name + "\" and its recorded tracks?", "Delete", "Cancel", this),
                                  [doDelete] (int r) { if (r == 1) doDelete(); });
}

void MainComponent::setBpm (double v)
{
    v = Project::clampBpm (v);
    auto& r = st.riff();
    if (v == r.bpm) return;
    const double old = r.bpm;
    r.bpm = v;
    st.project.bpm = v;   // new riffs start from the last tempo used
    st.changed (R_TRANSPORT | R_EDITOR | R_SONG | R_DRUMS | R_RIFFS);
    // Only this riff changes. 2.4.5: its recordings follow (stretched without changing pitch; Undo puts them back).
    if (r.numTakes() > 0) scheduleStretch (r.id, old);
}

void MainComponent::scheduleStretch (const juce::String& riffId, double oldBpm)
{
    stretchFrom.emplace (riffId, oldBpm);   // (the first: where its takes still are)
    const int gen = ++stretchGen;
    juce::Timer::callAfterDelay (700, [sp = juce::Component::SafePointer<MainComponent> (this), riffId, gen]
    {
        if (sp != nullptr && sp->stretchGen == gen) sp->runStretch (riffId);
    });
}

void MainComponent::runStretch (const juce::String& riffId)
{
    auto from = stretchFrom.find (riffId);
    if (from == stretchFrom.end() || stretching.count (riffId)) return;   // (busy: it's run again when that one's done)
    const double fromBpm = from->second;
    stretchFrom.erase (from);
    for (auto& [other, bpm] : std::map<juce::String, double> (stretchFrom)) runStretch (other);   // (others waiting too)
    const auto* r = st.project.findRiff (riffId);
    if (r == nullptr) return;
    auto plan = std::make_shared<TakeStretch::Plan> (TakeStretch::plan (st.project, riffId, fromBpm, r->bpm));
    if (plan->empty()) return;
    stretching.insert (riffId);
    const auto riffName = r->name;
    const auto bpmText = Project::bpmText (r->bpm);
    toast.show ("Stretching " + riffName + "'s recordings to " + bpmText + " BPM...");
    juce::Thread::launch ([sp = juce::Component::SafePointer<MainComponent> (this), plan, riffName, bpmText]
    {
        juce::String err;
        const bool ok = TakeStretch::render (*plan, err);
        juce::MessageManager::callAsync ([sp, plan, ok, err, riffName, bpmText]
        {
            if (sp == nullptr) return;
            sp->stretching.erase (plan->riffId);
            const int n = ok ? TakeStretch::apply (sp->st.project, *plan) : 0;
            if (auto w = sp->stretchFrom.find (plan->riffId); w != sp->stretchFrom.end())
            {   // the tempo changed again meanwhile: from where the takes are now
                if (n == 0) w->second = plan->fromBpm;
                sp->runStretch (plan->riffId);
            }
            if (! ok) { sp->st.say ("Couldn't stretch " + riffName + "'s recordings: " + err); return; }
            if (n == 0) return;
            const auto what = "Stretched " + riffName + "'s recordings to " + bpmText + " BPM";
            sp->st.history.name (what);
            sp->st.changed (R_EDITOR | R_RIFFS);
            sp->sayWithUndo (what + " (Undo keeps them as they were)");
        });
    });
}

void MainComponent::setUnit (int unit)
{
    auto& r = st.riff();
    unit = Riff::validUnit (unit);
    if (unit == r.beatUnit) return;
    r.beatUnit = unit;   // (the drums and bass keep their beats: they're just shorter or longer notes now)
    // 2.4.6: a groove from the library that doesn't fit swaps for one that does (6/8 gets a 6/8 groove)
    if (DrumPatterns::get().fitToMeter (r.drums, r.beatsPerBar, unit, r.grouping))
        toast.show ("Drums: " + r.drums.style + " (made for " + r.meterText() + ")");
    st.changed (R_EDITOR | R_SONG | R_DRUMS | R_TRANSPORT | R_RIFFS);
    if (r.numTakes() > 0) st.say ("Heads up: " + r.name + " is now a different length; its recorded takes don't stretch");
}

void MainComponent::setMeter (int n)
{
    auto& r = st.riff();
    if (n < 2 || n == r.beatsPerBar) return;
    r.beatsPerBar = n;
    st.project.beatsPerBar = n;   // new riffs start from the last time signature used
    resizeToBeats (r.drums, n);
    r.grouping = {};   // (the grouping was for the old number of beats)
    if (r.beatUnit != 4 && DrumPatterns::get().fitToMeter (r.drums, n, r.beatUnit, r.grouping))
        toast.show ("Drums: " + r.drums.style + " (made for " + r.meterText() + ")");
    st.changed (R_EDITOR | R_SONG | R_DRUMS | R_TRANSPORT | R_RIFFS);
    if (r.numTakes() > 0) st.say ("Heads up: " + r.name + " is now a different length; its recorded takes don't stretch");
}

// Labels keep the colours they were given when they were made, so after switching the theme they could be
// unreadable (the old theme's cream text on the new one's light grey). The old theme's text colours become the new one's.
using TextColours = std::array<juce::Colour, 6>;
static TextColours textColours() { return { Theme::text, Theme::muted, Theme::accent, Theme::ok, Theme::rec, Theme::ink }; }
static void recolourLabels (juce::Component& parent, const TextColours& was, const TextColours& now)
{
    for (auto* c : parent.getChildren())
    {
        const int id = dynamic_cast<juce::Label*> (c) != nullptr ? (int) juce::Label::textColourId
                     : dynamic_cast<juce::HyperlinkButton*> (c) != nullptr ? (int) juce::HyperlinkButton::textColourId : 0;
        if (id != 0 && c->isColourSpecified (id))
        {
            const auto col = c->findColour (id);
            for (size_t i = 0; i < was.size(); ++i)
                if ((was[i].getARGB() & 0xffffffu) == (col.getARGB() & 0xffffffu)) { c->setColour (id, now[i].withAlpha (col.getAlpha())); break; }
        }
        recolourLabels (*c, was, now);
    }
}

void MainComponent::applyTheme (Theme::Style s, bool save)
{
    Diagnostics::uiDoing ("changing the theme");
    // Snow and Fire need see-through panels to show; switch them on the first time.
    const auto before = Theme::style;
    Theme::style = s;
    const bool wantsGlass = Theme::animated();
    Theme::style = before;
    if (save && wantsGlass && Theme::panelStyle == Theme::PanelStyle::solid)
    {
        Theme::panelStyle = Theme::PanelStyle::frosted;
        st.props.getUserSettings()->setValue ("panelStyle", (int) Theme::panelStyle);
    }
    const bool wasFluent = Theme::soft();
    const auto oldText = textColours();
    Theme::apply (s);
    recolourLabels (*this, oldText, textColours());
    if (wasFluent != Theme::soft()) setGlow (st.props.getUserSettings()->getBoolValue (glowKey(), ! Theme::soft()), Theme::glowLevel, false);
    refreshAmbient();
    look.refresh();
    if (save) Diagnostics::log ("Theme changed: " + Theme::describe() + " (window " + juce::String (getWidth()) + " x " + juce::String (getHeight())
                                + (fullFrameMs > 0 ? ", the last full frame took " + juce::String (juce::roundToInt (fullFrameMs)) + " ms" : juce::String()) + ")");
    if (save) { st.props.getUserSettings()->setValue ("theme", (int) s); st.props.saveIfNeeded(); }
    riffName.setColour (juce::TextEditor::textColourId, Theme::lcdText);
    notes.setColour (juce::TextEditor::textColourId, Theme::notesText);
    notes.setTextToShowWhenEmpty ("Enter notes here", Theme::notesText.withAlpha (0.45f));
    styleEditors();
    themeSel.setSelectedId ((int) s, juce::dontSendNotification);
    if (auto* w = getTopLevelComponent()) if (auto* dw = dynamic_cast<juce::DocumentWindow*> (w)) dw->setBackgroundColour (Theme::bg);
    sendLookAndFeelChange();
    applyRefresh (R_ALL);
    resized();
    repaint();
    // beta 3: open windows (the LOOK window, FX editors...) redraw in the new theme straight away too;
    // otherwise some of their buttons kept the old theme's colours until the mouse passed over them
    juce::Component::SafePointer<MainComponent> sp (this);
    juce::MessageManager::callAsync ([sp]
    {
        if (sp == nullptr) return;
        auto& d = juce::Desktop::getInstance();
        for (int i = 0; i < d.getNumComponents(); ++i)
            if (auto* c = d.getComponent (i); c != nullptr && c != sp->getTopLevelComponent()) { c->sendLookAndFeelChange(); c->repaint(); }
    });
    st.say ("Theme: " + Theme::nameOf (s));
}

// ================================================================ animated background + glass
void MainComponent::refreshAmbient()
{
    Ambient::Colours c { Theme::bg.withAlpha (1.0f), Theme::accent, Theme::accent2, Theme::trackColour (2) };
    const auto kind = ! Theme::modern() ? Ambient::Kind::none
                    : Theme::style == Theme::Style::snow ? Ambient::Kind::snow
                    : Theme::style == Theme::Style::fire ? Ambient::Kind::fire
                    : Theme::style == Theme::Style::gardenOfWords ? Ambient::Kind::rain
                    : Theme::style == Theme::Style::godOfThunder ? Ambient::Kind::storm
                    : Theme::style == Theme::Style::fiveCm ? Ambient::Kind::petals
                    : Theme::style == Theme::Style::september ? Ambient::Kind::leaves
                    : Theme::style == Theme::Style::stayAtYourHouse ? Ambient::Kind::moon
                    : Theme::style == Theme::Style::edgerunner ? Ambient::Kind::city
                    : Theme::style == Theme::Style::starryNight ? Ambient::Kind::meteors
                    : Theme::style == Theme::Style::northernLights ? Ambient::Kind::aurora
                    : Theme::style == Theme::Style::synthwave ? Ambient::Kind::synthwave
                    : Theme::style == Theme::Style::deepBlue ? Ambient::Kind::ocean
                    : Theme::style == Theme::Style::desertHighway ? Ambient::Kind::desert
                    : Theme::style == Theme::Style::lavaFlow ? Ambient::Kind::lava
                    : Theme::style == Theme::Style::rainyStreet ? Ambient::Kind::street
                    : Theme::style == Theme::Style::doomIsManyThings ? Ambient::Kind::doom
                    : Theme::style == Theme::Style::minusZero ? Ambient::Kind::kaiju
                    : Theme::glassy() ? Ambient::Kind::backdrop : Ambient::Kind::none;
    ambient.setKind (kind, c);
    ambient.setSize (getWidth(), getHeight());
    const char* names[] = { "SOLID", "GLASS", "FROSTED" };
    bPanels.setButtonText (Theme::modern() ? names[(int) Theme::panelStyle] : "SOLID");
    updateHeaderButtons();
    bPanels.setEnabled (Theme::modern());
    bPanels.setTooltip (Theme::modern() ? "Panel style: solid, glass or frosted glass"
                                        : "THE OG THEME is modelled on real hardware, so its panels stay solid. Glass works with every other theme.");
}

void MainComponent::setPanelStyle (Theme::PanelStyle p, int amount, bool save)
{
    Theme::panelStyle = p;
    Theme::seeThrough = juce::jlimit (10, 80, amount);
    if (save)
    {
        st.props.getUserSettings()->setValue ("panelStyle", (int) p);
        st.props.getUserSettings()->setValue ("seeThrough", Theme::seeThrough);
    }
    Theme::apply (Theme::style);
    look.refresh();
    refreshAmbient();
    sendLookAndFeelChange();
    applyRefresh (R_ALL);
    repaint();
}

std::unique_ptr<juce::Component> MainComponent::panelPickerForTesting() { return std::make_unique<PanelPicker>(); }

void MainComponent::showPanelPicker()
{
    auto picker = std::make_unique<PanelPicker>();
    picker->onChange = [this] (Theme::PanelStyle p, int amount) { setPanelStyle (p, amount); };
    juce::CallOutBox::launchAsynchronously (std::move (picker), bLook.getScreenBounds(), nullptr);
}

// ================================================================ 2.4.4: LOOK and GLOW windows
void MainComponent::updateHeaderButtons()
{
    const char* panels[] = { "SOLID", "GLASS", "FROSTED" };
    auto themeShort = Theme::style == Theme::Style::og ? juce::String ("OG") : Theme::nameOf (Theme::style).toUpperCase();
    if (themeShort.length() > 12) themeShort = themeShort.substring (0, 11).trimEnd() + "..";
    bLook.setButtonText (themeShort + juce::String::fromUTF8 (" \xc2\xb7 ") + (Theme::modern() ? panels[(int) Theme::panelStyle] : "SOLID")
                         + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    glowToggle.setButtonText (Theme::glowOn ? "ON" : "OFF");
    const auto scene = Theme::sceneColours (Theme::glowScene);
    glowToggle.getProperties().set ("onColour", (juce::int64) (scene ? scene->first : Theme::ok).getARGB());
    bGlowScene.setButtonText (Theme::sceneShort (Theme::glowScene) + juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (Theme::glowLevel)
                              + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    bGlowScene.setAlpha (Theme::glowOn ? 1.0f : 0.55f);
    glowToggle.repaint();
}

void MainComponent::showGlowPanel()
{
    auto panel = std::make_unique<LookPanels::GlowPanel>();
    panel->onChange = [this]
    {
        auto* us = st.props.getUserSettings();
        us->setValue ("glowScene", (int) Theme::glowScene);
        us->setValue ("glowZones", Theme::glowZones);
        setGlow (Theme::glowOn, Theme::glowLevel);
    };
    juce::CallOutBox::launchAsynchronously (std::move (panel), bGlowScene.getScreenBounds(), nullptr);
}

void MainComponent::showLookPanel()
{
    auto panel = std::make_unique<LookPanels::LookPanel>();
    panel->onTheme = [this] (Theme::Style s) { applyTheme (s); };
    panel->onPanels = [this] (Theme::PanelStyle p) { setPanelStyle (p, Theme::seeThrough); };
    panel->onChange = [this] { lookChanged(); };
    panel->onDropPreview = [this] { engine.playDropSound (Theme::dropStyle); };
    panel->onMeter = [this]
    {
        auto* us = st.props.getUserSettings();
        us->setValue ("meterStyle", (int) Theme::meterStyle);
        us->setValue ("meterFall", (double) Theme::meterFall);
        us->setValue ("meterHold", (double) Theme::meterHold);
        us->setValue ("meterPeakFall", (double) Theme::meterPeakFall);
        levels.repaint();
    };
    juce::CallOutBox::launchAsynchronously (std::move (panel), bLook.getScreenBounds(), nullptr);
}

void MainComponent::lookChanged (bool save)
{
    if (save)
    {
        auto* us = st.props.getUserSettings();
        us->setValue ("corners", (int) Theme::corners);
        us->setValue ("riffSlots", Theme::riffSlots);
        us->setValue ("riffFill", (int) Theme::riffFill);
        us->setValue ("riffLabel", (int) Theme::riffLabel);
        us->setValue ("riffArrows", Theme::riffArrows);
        us->setValue ("songBoxStyle", Theme::songLane ? "lane" : "tape");
        us->setValue ("songLaneShown", Theme::songLaneShown);
        us->setValue ("dropSound", Theme::dropSound);
        us->setValue ("dragShake", Theme::dragShake);
        us->setValue ("dropStyle", Theme::dropStyle);
        us->setValue ("songTimer", Theme::songTimer);
        us->setValue ("frameStyle", (int) Theme::frameStyle);
        us->setValue ("frameRiff", Theme::frameRiff);
        us->setValue ("frameMaster", Theme::frameMaster);
        us->setValue ("framePulse", Theme::framePulse);
        us->setValue ("frameStrength", Theme::frameStrength);
        us->setValue ("frameRate", Theme::frameRate);
        us->setValue ("meterStyle", (int) Theme::meterStyle);
        us->setValue ("meterFall", (double) Theme::meterFall);
        us->setValue ("meterHold", (double) Theme::meterHold);
        us->setValue ("meterPeakFall", (double) Theme::meterPeakFall);
        st.props.saveIfNeeded();
    }
    applyFrameRate();   // 2.4.6
    grid.setRowOffset (grid.getRowOffset());   // (fewer or more rows now)
    applyRefresh (R_RIFFS);
    resized();
    repaint();
    for (auto* c : getChildren()) c->repaint();
}

void MainComponent::updateRiffPager()
{
    const int pages = grid.numPages(), page = grid.currentPage();
    riffPage.setText ("PAGE " + juce::String (page + 1) + " / " + juce::String (pages), juce::dontSendNotification);
    riffPage.setColour (juce::Label::textColourId, Theme::modern() ? Theme::text : Theme::ink);
    bRiffUp.setEnabled (page > 0);
    bRiffDown.setEnabled (page + 1 < pages);
}

// ================================================================ software update
static juce::String currentAppVersion()
{
    if (Update::versionOverride.isNotEmpty()) return Update::versionOverride;
    if (auto* app = juce::JUCEApplicationBase::getInstance()) return app->getApplicationVersion();
    return {};
}

void MainComponent::launchedNormally()
{
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp && ! sp->recoveryAsked && ! sp->recoveryOffered) sp->offerRecovery ({}); });
    auto* us = st.props.getUserSettings();
    // Did we just restart after installing an update?
    const auto pending = us->getValue ("pendingUpdate");
    if (pending.isNotEmpty())
    {
        us->removeValue ("pendingUpdate");
        us->saveIfNeeded();
        const auto log = Update::workDir().getChildFile ("update.log").loadFileAsString();
        if (Update::compareVersions (currentAppVersion(), pending) >= 0)
            toast.show ("Updated to RiffForge " + currentAppVersion() + ". Enjoy!");
        else
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                              .withTitle ("Update didn't finish")
                                              .withMessage ("RiffForge " + pending + " couldn't be installed, so you're still on " + currentAppVersion()
                                                            + ". You can try again from Settings > Check Now, or download it from the releases page."
                                                            + (log.isNotEmpty() ? "\n\nInstaller log:\n" + log.trim().getLastCharacters (600) : juce::String()))
                                              .withButton ("Open Releases Page").withButton ("OK"),
                                          [] (int r) { if (r == 1) juce::URL (Update::releasesPage()).launchInDefaultBrowser(); });
    }
    Update::workDir().deleteRecursively();

    if (us->getBoolValue ("autoCheckUpdates", true))
        startUpdateCheck (false);
}

void MainComponent::checkForUpdates (bool manual)
{
    if (manual) { showUpdateWindow (nullptr); return; }
    startUpdateCheck (false);
}

// Asks GitHub in the background. The answer goes on the start window's update button; if the
// start window has already closed, a newer version is mentioned in a toast instead.
void MainComponent::startUpdateCheck (bool fromButton)
{
    using U = StartScreen::UpdateState;
    if (updateCheckState == (int) U::checking) return;
    updateCheckState = (int) U::checking;
    showUpdateStateOnStartScreen();
    juce::Component::SafePointer<MainComponent> sp (this);
    const auto cur = currentAppVersion();
    juce::Thread::launch ([sp, cur, fromButton]
    {
        Update::Release r; juce::String err;
        const bool ok = Update::checkLatest (r, err);
        juce::MessageManager::callAsync ([sp, r, ok, cur, fromButton]
        {
            if (! sp) return;
            const bool newer = ok && Update::compareVersions (r.version, cur) > 0;
            sp->latestRelease = newer ? std::make_unique<Update::Release> (r) : nullptr;
            sp->updateCheckState = (int) (! ok ? U::failed : newer ? U::available : U::upToDate);
            if (sp->startScreen() != nullptr) { sp->showUpdateStateOnStartScreen(); return; }
            if (! newer || fromButton) return;
            if (Update::autoInstallForTesting) { sp->showUpdateWindow (sp->latestRelease.get()); return; }
            // No start window (a song was opened directly, or it was closed before GitHub answered).
            if (Update::compareVersions (r.version, sp->st.props.getUserSettings()->getValue ("skippedUpdate")) == 0) return;
            sp->toast.show ("RiffForge " + r.version + " is available", "Update", [sp]
            {
                if (sp && sp->latestRelease != nullptr) sp->showUpdateWindow (sp->latestRelease.get());
            });
        });
    });
}

void MainComponent::showUpdateWindow (const Update::Release* found)
{
    if (auto* w = updateWindow.getComponent()) { w->toFront (true); return; }
    auto* panel = found != nullptr ? new UpdatePanel (*st.props.getUserSettings(), currentAppVersion(), *found)
                                   : new UpdatePanel (*st.props.getUserSettings(), currentAppVersion());
    panel->onClose = [this] { if (auto* w = updateWindow.getComponent()) w->exitModalState (0); };
    panel->onAutoCheckChanged = [this] { setupPanel->rebuild(); };
    panel->onReadyToInstall = [this] (const juce::File& script, const juce::String& version)
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), script, version]
        {
            if (sp) sp->installUpdate (script, version);
        });
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "Software Update";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    updateWindow = o.launchAsync();
    if (auto* w = updateWindow.getComponent()) w->setIcon (appIcon());
    if (found == nullptr) panel->startCheck();
    else if (Update::autoInstallForTesting) panel->installForTesting();
}

void MainComponent::installUpdate (const juce::File& script, const juce::String& version)
{
    // Quit first (asking to save), then hand over to the installer, which waits for us to exit.
    requestQuit ([this, script, version]
    {
        juce::String err;
        if (! Update::launchScript (Update::currentKind(), script, err))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't update", err);
            return;
        }
        auto* us = st.props.getUserSettings();
        us->setValue ("pendingUpdate", version);
        us->saveIfNeeded();
        juce::JUCEApplication::quit();
    });
    // If they cancelled the quit, let them try again later.
    juce::Timer::callAfterDelay (400, [sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (sp) if (auto* w = sp->updateWindow.getComponent()) w->exitModalState (0);
    });
}

std::unique_ptr<juce::Component> MainComponent::kitManagerForTesting() { return std::make_unique<KitManagerPanel> (st); }

void MainComponent::chooseDrumPlugin()
{
    auto instruments = std::make_shared<juce::Array<juce::PluginDescription>>();
    for (auto& d : engine.knownPlugins.getTypes()) if (d.isInstrument) instruments->add (d);
    *instruments = PluginScan::forMenus (*instruments);   // (64-bit plugins preferred)
    if (instruments->isEmpty())
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("No instrument plugins found yet")
                                          .withMessage ("RiffForge hasn't found any instrument plugins on this computer. Scan for plugins first "
                                                        "(on a Mac, include AudioUnit). Kontakt, EZdrummer, Superior Drummer and other drum "
                                                        "plugins then show up here.")
                                          .withButton ("Scan for plugins...").withButton ("Cancel").withAssociatedComponent (this),
                                      [this] (int r) { if (r == 1) pluginPanel->showScanner(); });
        return;
    }
    juce::PopupMenu m;
    m.addSectionHeader (TRANS ("Play the Virtual Drummer through..."));
    juce::KnownPluginList::addToMenu (m, PluginScan::withMenuNames (*instruments), juce::KnownPluginList::sortByManufacturer);
    m.addSeparator();
    m.addItem (-2, "Scan for plugins...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (drumPanel.get()).withMousePosition(), [this, instruments] (int result)
    {
        if (result == -2) { pluginPanel->showScanner(); return; }
        const int idx = juce::KnownPluginList::getIndexChosenByMenu (*instruments, result);
        if (idx < 0) return;
        const auto desc = (*instruments)[idx];
        if (auto* old = engine.getDrumPlugin()) pluginPanel->closeEditorFor (old);
        st.say ("Loading " + desc.name + "...");
        parkDrumPlugin();
        const auto uid = newId();
        engine.setDrumPlugin (desc, {}, [this, desc, uid] (juce::String err)
        {
            if (err.isNotEmpty()) { st.say (err); return; }
            st.project.drumKit = Kits::pluginKit;
            if (auto xml = desc.createXml()) st.project.drumPlugin = { xml->toString (juce::XmlElement::TextFormat().singleLine()), desc.name, {}, false, uid };
            st.history.name ("Drum plugin " + desc.name);
            st.changed (R_DRUMS);
            st.say ("The Virtual Drummer now plays " + desc.name + ". Load a kit in its window.");
            if (auto* p = engine.getDrumPlugin()) pluginPanel->openProcessorEditor (p);
        }, uid);
    });
}

void MainComponent::showKitManager()
{
    if (auto* w = kitWindow.getComponent()) { w->toFront (true); return; }
    auto* panel = new KitManagerPanel (st);
    panel->onClose = [this] { if (auto* w = kitWindow.getComponent()) w->exitModalState (0); };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "Drum Kits";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    kitWindow = o.launchAsync();
    if (auto* w = kitWindow.getComponent()) w->setIcon (appIcon());
}

void MainComponent::showTapTempo()
{
    if (auto* w = tapWindow.getComponent()) { w->toFront (true); return; }
    auto* panel = new TapTempoPanel (st.riff().bpm);
    auto close = [this] { if (auto* w = tapWindow.getComponent()) w->exitModalState (0); };
    panel->onKeep = [close] { close(); };
    panel->onUse = [this, close] (double bpmValue)
    {
        close();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), bpmValue]
        {
            if (! sp) return;
            const double before = sp->st.riff().bpm;
            sp->setBpm (bpmValue);
            if (sp->st.riff().bpm != before) sp->st.say ("Tempo set to " + Project::bpmText (bpmValue) + " BPM (was " + Project::bpmText (before) + ")");
            sp->grabKeyboardFocus();
        });
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "Tap Tempo";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    tapWindow = o.launchAsync();
    if (auto* w = tapWindow.getComponent()) w->setIcon (appIcon());
}

static bool editingText() { return dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr; }

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (mods.isCommandDown())
    {
        const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() >= 32 ? k.getTextCharacter() : (juce::juce_wchar) k.getKeyCode());
        if (c == 's') { cmdSave (mods.isShiftDown()); return true; }
        if (c == 'o') { cmdOpen(); return true; }
        if (c == 'n') { cmdNew(); return true; }
        if (c == 'e') { cmdExport(); return true; }
        // 2.4.5: part of a layer, selected on its lane
        if ((c == 'x' || c == 'c' || c == 'v') && (currentTab == 0 || layerEditor != nullptr) && ! editingText() && ! engine.isRecording()
            && (c == 'v' ? editLanes().sel.riffId == st.selRiff && editLanes().sel.layer >= 0 : editLanes().hasSelection()))
        {
            editLanes().edit (c == 'x' ? LanesComponent::Edit::cut : c == 'c' ? LanesComponent::Edit::copy : LanesComponent::Edit::paste);
            return true;
        }
        if (c == 'z' || c == 'y')
        {
            if (! editingText()) undo (c == 'y' || mods.isShiftDown());   // (a text field undoes its own typing)
            return true;
        }
        return false;
    }
    if (k == juce::KeyPress::spaceKey)
    {
        if (engine.isPlaying() && engine.mode() == PlayMode::song && ! engine.isRecording()) toggleSongPause();   // the song: pause
        else if (engine.isPlaying()) engine.stop();
        else if (st.playsSong()) toggleSongPause();   // and carry on
        else playRiff();
        return true;
    }
    if (k == juce::KeyPress::escapeKey && editLanes().sel.layer >= 0 && ! engine.isPlaying()) { editLanes().edit (LanesComponent::Edit::selectNone); return true; }
    if (k == juce::KeyPress::escapeKey && layerEditor != nullptr && ! engine.isPlaying()) { closeLayerEditor(); return true; }   // 2.4.5
    if (k == juce::KeyPress::escapeKey) { songPaused = {}; engine.stop(); refresh (R_TRANSPORT); return true; }
    // page-turner foot pedals send these
    if (k == juce::KeyPress::rightKey || k == juce::KeyPress::pageDownKey) { stepRiff (1); return true; }
    if (k == juce::KeyPress::leftKey || k == juce::KeyPress::pageUpKey) { stepRiff (-1); return true; }
    // up/down: arm the layer above or below (1-9 only reach the first nine), and show it
    if ((k == juce::KeyPress::upKey || k == juce::KeyPress::downKey) && ! engine.isRecording() && st.riff().numLayers() > 0)
    {
        const int n = st.riff().numLayers();
        st.arm (st.armed < 0 ? (k == juce::KeyPress::upKey ? n - 1 : 0)
                             : juce::jlimit (0, n - 1, st.armed + (k == juce::KeyPress::upKey ? -1 : 1)));
        refresh (R_EDITOR);
        showLayer (st.armed);
        return true;
    }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && (currentTab == 0 || layerEditor != nullptr) && editLanes().hasSelection() && ! engine.isRecording())
    { editLanes().edit (LanesComponent::Edit::silence); return true; }   // 2.4.5: a selected part of a layer: silence it
    // 2.4.6: Alt+Left/Right nudges a selected part a 16th (with Ctrl: 5 ms)
    if ((k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey) && k.getModifiers().isAltDown()
        && (currentTab == 0 || layerEditor != nullptr) && editLanes().hasSelection() && ! engine.isRecording())
    {
        const float dir = k.getKeyCode() == juce::KeyPress::leftKey ? -1.0f : 1.0f;
        if (k.getModifiers().isCtrlDown()) editLanes().edit (LanesComponent::Edit::nudgeMs, 5.0f * dir);
        else editLanes().edit (LanesComponent::Edit::nudge, 0.25f * dir);
        return true;
    }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && currentTab == 0 && layerEditor == nullptr && st.armed >= 0) { st.deleteLayer (st.armed); return true; }
    const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (ch == 'r') { toggleRecord(); return true; }
    if (ch == 'm') { st.project.metronome = ! st.project.metronome; st.changed (R_TRANSPORT); return true; }
    if (ch == 'h' && st.project.loopTakes) { setLoopMute (! st.project.loopMuteTakes); return true; }
    if (ch == 'c' && ! engine.isRecording())
    {
        // the armed layer, or the only layer with takes to comp
        int layer = st.armed;
        if (layer < 0)
            for (int i = 0; i < st.riff().numLayers(); ++i)
                if (CompEditor::hasTakes (st, st.selRiff, i)) { if (layer >= 0) { layer = -2; break; } layer = i; }
        if (layer >= 0) { st.openComp (layer); return true; }
        toast.show (layer == -2 ? "Arm the layer to comp (1-9), then press C" : "Nothing to comp yet: record a few takes with TAKES: LOOP");
        return true;
    }
    if (ch >= '1' && ch <= '9' && (int) (ch - '1') < st.riff().numLayers())
    {   // the armed layer's number again disarms it
        st.arm (st.armed == (int) (ch - '1') ? -1 : (int) (ch - '1'));
        refresh (R_EDITOR);
        showLayer (st.armed);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- undo and redo (History.h)
void MainComponent::historyTick()
{
    // a knob being turned, a take being recorded: the step is made once it's over
    if (! engine.isRecording() && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
        st.history.settle (st, editingText());

    // a message's UNDO button is for the edit it tells of: it goes when there's a newer one
    if (undoToast.message != 0)
    {
        if (toast.message() != undoToast.message) undoToast = {};
        else if (undoToast.step == 0) { if (! st.history.pending (st) && ! st.history.held()) undoToast.step = st.history.serial(); }
        else if (undoToast.step != st.history.serial()) { toast.hide(); undoToast = {}; }
    }

    const auto now = juce::String (st.history.serial()) + " " + juce::String (st.history.position()) + " " + juce::String ((int) st.history.canRedo()) + " " + juce::String ((int) historyBusy());
    if (now == historyShown) return;
    historyShown = now;
    bUndo.setEnabled (! historyBusy() && st.history.canUndo());
    bRedo.setEnabled (! historyBusy() && st.history.canRedo());
    bHistory.setEnabled (! historyBusy() && (st.history.canUndo() || st.history.canRedo()));
    bUndo.setTooltip (st.history.undoTip (false));
    bRedo.setTooltip (st.history.undoTip (true));
    ampPanel->updateUndo();
}

void MainComponent::sayWithUndo (const juce::String& message, const juce::String& action, std::function<void()> fn, int showForMs)
{
    const int from = st.history.serial();
    auto undoIt = [this, from]
    {
        st.history.settle (st);
        if (st.history.serial() == from) st.say ("Nothing to undo");   // (it changed nothing)
        else undo (false);
    };
    if (action.isNotEmpty()) toast.show (message, action, std::move (fn), "Undo", undoIt, showForMs);
    else toast.show (message, "Undo", undoIt, {}, {}, showForMs);
    undoToast = { toast.message(), 0 };
}

void MainComponent::undo (bool redo)
{
    if (engine.isRecording()) { st.say ("Stop recording first"); return; }
    if (st.history.held() || juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()
        || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return;   // (a plugin's loading, a knob's being turned, a window's open)
    grabKeyboardFocus();   // a text field being typed in is done
    st.history.settle (st);
    if (auto s = st.history.step (st, redo)) restore (*s, (redo ? "Redid: " : "Undid: ") + s->label);
    else st.say (redo ? "Nothing to redo" : "Nothing to undo");
}

void MainComponent::showHistory()
{
    if (historyBusy()) return;
    grabKeyboardFocus();
    st.history.settle (st);
    const auto steps = st.history.labels();
    const int here = st.history.position();
    juce::PopupMenu m;
    m.addItem (1, st.history.hasForgotten() ? "As far back as it goes" : "The song as it was opened", true, here == 0);
    for (int i = 0; i < steps.size(); ++i)
    {
        juce::PopupMenu::Item item (steps[i]);
        item.setID (i + 2).setTicked (i + 1 == here);
        if (i + 1 > here) item.setColour (Theme::muted);   // undone
        m.addItem (item);
    }
    const int w = 240;   // opens upwards, over the arrows, in line with their right edge
    const auto area = bUndo.getScreenBounds().getUnion (bHistory.getScreenBounds());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bHistory).withTargetScreenArea (area.withLeft (area.getRight() - w)).withMinimumWidth (w)
                         .withPreferredPopupDirection (juce::PopupMenu::Options::PopupDirection::upwards).withItemThatMustBeVisible (here + 1), [this, steps, serial = st.history.serial()] (int r)
    {
        if (r <= 0 || historyBusy() || serial != st.history.serial()) return;
        if (auto s = st.history.jumpTo (st, r - 1)) restore (*s, r == 1 ? juce::String ("Back to the start") : "At: " + steps[r - 2]);
    });
}

void MainComponent::restore (const History::Step& s, const juce::String& message)
{
    const auto was = st.selRiff;
    const int layersWas = st.riff().numLayers();
    s.state.applyTo (st.project);
    // show the riff the edit was made in
    if (st.project.findRiff (s.riffId) != nullptr) st.selRiff = s.riffId;
    else if (st.project.findRiff (was) == nullptr) st.selRiff = st.project.findRiff (s.selRiff) != nullptr ? s.selRiff : st.project.riffs.front().id;
    const int layers = st.riff().numLayers();
    if (st.selRiff != was || layers != layersWas) st.alsoArmed.clear();   // (they go by the layers there were)
    if (st.selRiff != was || layers != layersWas) st.armed = s.selRiff == st.selRiff ? s.armed : layers > 0 ? 0 : -1;
    st.armed = juce::jlimit (-1, layers - 1, st.armed);
    st.punch = {};                   // (it, and HEAR IT, go by the layers and bars there were)
    engine.setReampPreview (-1);
    selectRiff (st.selRiff);
    engine.rackChanged();            // (and the rest of the song: projectChanged)
    st.changed (R_ALL, false);
    st.history.restored (st);
    handleUpdateNowIfNeeded();       // now, not later: the AMP RACK's knobs point into the riffs there were
    toast.show (message);
    applyPlugins (s.state, message);
    if (st.history.atSaved (st)) { st.dirty = false; Recovery::clear(); updateTitle(); }
}

void MainComponent::parkDrumPlugin() { st.history.park (engine.drumPluginState()); }

void MainComponent::applyPlugins (const History::State& to, const juce::String& message)
{
    auto wanted = [&to] (const juce::String& uid) { return std::any_of (to.plugins.begin(), to.plugins.end(), [&] (auto& p) { return p.uid == uid; }); };
    // ---- the ones that go
    const auto chain = engine.pluginChain();
    for (int i = (int) chain.size(); --i >= 0;)
        if (! wanted (chain[(size_t) i].uid))
        {
            st.history.park (engine.pluginState (i));
            pluginPanel->closeEditorFor (engine.plugin (i));
            engine.removePlugin (i);
        }
    auto& drum = st.project.drumPlugin;
    const bool otherDrum = drum.uid != to.drumPluginUid;
    if (otherDrum)
    {
        parkDrumPlugin();
        if (auto* p = engine.getDrumPlugin()) pluginPanel->closeEditorFor (p);
        engine.clearDrumPlugin();
        const auto* back = st.history.parked (to.drumPluginUid);
        drum = back != nullptr ? *back : PluginSlotState();
    }
    // ---- the ones that come back: loaded one after the other, with the history on hold meanwhile
    struct Loading
    {
        std::vector<std::pair<PluginSlotState, int>> plugins;   // and their places in the chain
        size_t next = 0;
        std::vector<PluginRef> order;
        PluginSlotState drum;
        juce::StringArray failed;
        juce::String message;
        std::unique_ptr<History::Hold> hold;
        std::function<void()> step;
    };
    auto load = std::make_shared<Loading>();
    load->order = to.plugins;
    load->message = message;
    for (size_t i = 0; i < to.plugins.size(); ++i)
        if (std::none_of (chain.begin(), chain.end(), [&] (auto& p) { return p.uid == to.plugins[i].uid; }))
            if (auto* p = st.history.parked (to.plugins[i].uid)) load->plugins.push_back ({ *p, (int) i });
    if (otherDrum) load->drum = drum;

    auto finish = [this] (Loading& l)
    {
        if (engine.pluginChain() != l.order) engine.arrangePlugins (l.order);
        st.history.notePlugins (st);
        l.hold = nullptr;
        refresh (R_PLUGINS | R_DRUMS);
    };
    if (load->plugins.empty() && load->drum.descriptionXml.isEmpty()) { finish (*load); return; }

    load->hold = std::make_unique<History::Hold> (st.history);
    toast.show (message + ". Loading " + (load->plugins.empty() ? load->drum.name : load->plugins.front().first.name) + "...", {}, {}, {}, {}, 60000);
    load->step = [this, finish, weak = std::weak_ptr<Loading> (load)]
    {
        auto l = weak.lock();   // (each load below keeps it alive)
        if (l == nullptr) return;
        auto loaded = [l] (juce::String err)
        {
            if (err.isNotEmpty()) l->failed.add (err);
            l->step();
        };
        if (l->next < l->plugins.size())
        {
            const auto& [plugin, at] = l->plugins[l->next++];
            engine.insertPlugin (plugin, at, loaded);
            return;
        }
        if (l->drum.descriptionXml.isNotEmpty())
        {
            const auto d = std::exchange (l->drum, {});
            juce::PluginDescription desc;
            if (auto xml = juce::parseXML (d.descriptionXml); xml != nullptr && desc.loadFromXml (*xml))
            {
                engine.setDrumPlugin (desc, d.stateBase64, loaded, d.uid);
                return;
            }
            l->failed.add ("Couldn't load " + d.name);
        }
        finish (*l);
        toast.show (l->failed.isEmpty() ? l->message : l->message + ". " + l->failed.joinIntoString (". "));
    };
    load->step();
}

// ---------------------------------------------------------------- files
void MainComponent::confirmDiscard (std::function<void()> then)
{
    if (! st.dirty) { then(); return; }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon, "Unsaved changes",
                                  "You have unsaved changes. Discard them?", "Discard", "Cancel", this),
                                  [then] (int r) { if (r == 1) then(); });
}

void MainComponent::requestQuit (std::function<void()> quit)
{
    if (KitLibrary::get().busy())
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Quit RiffForge",
                                      "A drum kit is still downloading. Quitting stops the download; you can start it again later.",
                                      "Quit", "Keep downloading", this),
                                      [sp = juce::Component::SafePointer<MainComponent> (this), quit] (int r)
                                      {
                                          if (r != 1 || ! sp) return;
                                          KitLibrary::get().cancelAll();
                                          sp->requestQuit (quit);
                                      });
        return;
    }
    // 2.4.5 (issue #23): the song's plugins close first, saying so, then RiffForge quits
    quit = [this, quit] { pluginPanel->closeAllEditors(); engine.closePlugins (quit); };
    if (! st.dirty) { quit(); return; }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsYesNoCancel (juce::MessageBoxIconType::WarningIcon, "Quit RiffForge",
                                  "Save changes to \"" + st.project.name + "\" before quitting?", "Save", "Don't save", "Cancel", this),
                                  [this, quit] (int r)
                                  {
                                      if (r == 2) quit();
                                      else if (r == 1)
                                      {
                                          cmdSave (false);
                                          if (! st.dirty) quit();
                                      }
                                  });
}

void MainComponent::loadProject (Project&& p, const juce::File& f, bool recovering, std::function<void()> after)
{
    // 2.4.5 (issue #23): the song before's plugins close first (one at a time, saying so), then this one opens
    engine.stop();
    pluginPanel->closeAllEditors();
    auto song = std::make_shared<Project> (std::move (p));
    engine.closePlugins ([sp = juce::Component::SafePointer<MainComponent> (this), song, f, recovering, after]
    {
        if (sp == nullptr) return;
        sp->loadProjectNow (std::move (*song), f, recovering);
        if (after) after();
    });
}

void MainComponent::loadProjectNow (Project&& p, const juce::File& f, bool recovering)
{
    if (! recovering && recoveryAsked) Recovery::clear();   // the work before is saved, or was let go
    engine.stop();
    pluginPanel->closeAllEditors();
    st.project = std::move (p);
    st.file = f;
    st.selRiff = st.project.riffs.front().id;
    st.armed = st.riff().numLayers() > 0 ? 0 : -1;
    st.alsoArmed.clear();
    engine.setProject (&st.project);
    st.history.reset (st);
    auto hold = std::make_shared<std::unique_ptr<History::Hold>> (std::make_unique<History::Hold> (st.history));   // (its plugins coming in aren't edits)
    engine.restorePlugins ([this, hold] (juce::StringArray missing)
    {
        st.history.notePlugins (st);
        hold->reset();
        if (! missing.isEmpty()) toast.show ("Missing plugins on this computer: " + missing.joinIntoString (", ") + ". If they're installed, scan for plugins (PLUGINS), then open the song again");
        refresh (R_PLUGINS);
    });
    st.dirty = false;
    applyRefresh (R_ALL);
    updateTitle();
    warnAboutMissingTones();
    loadReference (st.project.referenceFile, false);   // 2.4.5: its reference track, if it has one
}

void MainComponent::warnAboutMissingTones()
{
    juce::StringArray missing;
    for (auto& r : st.project.riffs)
    {
        if (r.rack.amp.source == "nam" && ! ToneLibrary::get().find (r.rack.amp.nam)) missing.addIfNotAlreadyThere (r.rack.amp.namName.isNotEmpty() ? r.rack.amp.namName : juce::String ("a NAM capture"));
        if (r.rack.cab.source == "ir" && ! ToneLibrary::get().find (r.rack.cab.ir)) missing.addIfNotAlreadyThere (r.rack.cab.irName.isNotEmpty() ? r.rack.cab.irName : juce::String ("a cab IR"));
    }
    if (missing.isEmpty()) return;
    st.toast ("Not on this computer: " + missing.joinIntoString (", ") + ". Playing the classic amp / cab instead.", "FIND TONES",
              [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp) sp->showToneBrowser ("my-all"); });
}

void MainComponent::deviceLost (const juce::String& why)
{
    // Windows changed the output under us (Spatial sound on or off, the default device, a driver reset...).
    // Wait a moment (a device type switch in Settings closes the device briefly too); if it's still gone,
    // tell the user and open the same device again; if that fails, point them at Settings.
    if (reopeningDevice || waitingForDevice) return;   // (2.4.6: already waiting for it to come back)
    reopeningDevice = true;
    juce::Timer::callAfterDelay (1500, [sp = juce::Component::SafePointer<MainComponent> (this), why]
    {
        if (sp == nullptr) return;
        auto& dm = sp->engine.deviceManager;
        auto isOpen = [&dm] { auto* d = dm.getCurrentAudioDevice(); return d != nullptr && d->isOpen(); };
        const auto setup = dm.getAudioDeviceSetup();
        if (isOpen() || (setup.outputDeviceName.isEmpty() && setup.inputDeviceName.isEmpty()))   // back already, or switched off on purpose
        {
            sp->reopeningDevice = false;
            if (! isOpen()) sp->lastDeviceName = {};
            return;
        }
        Diagnostics::log ("The audio device went away while RiffForge was running (" + why + "). Reopening it.");
        sp->st.say ("Windows changed the audio output (for example Spatial sound). Reopening your audio device...");
        dm.closeAudioDevice();          // (keeps its settings for restartLastAudioDevice)
        dm.restartLastAudioDevice();
        sp->reopeningDevice = false;
        if (isOpen()) { sp->st.say ("Your audio device is back"); Diagnostics::log ("The audio device is open again"); return; }
        Diagnostics::log ("Couldn't reopen the audio device: waiting for it to come back");
        sp->st.toast ("RiffForge can't reach your audio device. Was it unplugged? It reopens by itself when it's back, or pick another one in Settings.", "SETTINGS",
                      [sp] { if (sp) sp->showTab ("SETTINGS"); });
        sp->waitingForDevice = sp->lastGoodSetup.outputDeviceName.isNotEmpty() || sp->lastGoodSetup.inputDeviceName.isNotEmpty();
        // (some drivers don't say when the device is back: look every few seconds too)
        sp->deviceRetry (200);   // (10 minutes)
    });
}

// 2.4.6: the device that went away (unplugged): open it again with the settings that last ran, once it's really back.
// A dead ASIO driver can still "open" at 0 Hz: that doesn't count, and it's closed again.
void MainComponent::tryDeviceBack()
{
    if (! waitingForDevice || reopeningDevice) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastReopenTry < 2000.0) return;
    lastReopenTry = now;
    auto& dm = engine.deviceManager;
    if (auto* d = dm.getCurrentAudioDevice(); d != nullptr && d->isOpen() && d->getCurrentSampleRate() >= 8000.0) { waitingForDevice = false; return; }
    if (lastGoodType.isNotEmpty() && dm.getCurrentAudioDeviceType() != lastGoodType) { waitingForDevice = false; return; }   // (they picked another kind in Settings)
    for (auto* t : dm.getAvailableDeviceTypes()) if (t->getTypeName() == dm.getCurrentAudioDeviceType()) t->scanForDevices();
    const auto err = dm.setAudioDeviceSetup (lastGoodSetup, true);
    auto* d = dm.getCurrentAudioDevice();
    if (err.isEmpty() && d != nullptr && d->isOpen() && d->getCurrentSampleRate() >= 8000.0)
    {
        waitingForDevice = false;
        lastDeviceName = d->getName();
        Diagnostics::log ("The audio device is back and open again: " + lastDeviceName);
        st.say ("Your audio device is back");
        return;
    }
    if (d != nullptr) dm.closeAudioDevice();   // (not really there yet)
}

void MainComponent::deviceRetry (int left)
{
    if (left <= 0 || ! waitingForDevice) return;
    juce::Timer::callAfterDelay (3000, [sp = juce::Component::SafePointer<MainComponent> (this), left]
    {
        if (sp == nullptr || ! sp->waitingForDevice) return;
        sp->tryDeviceBack();
        sp->deviceRetry (left - 1);
    });
}

void MainComponent::useTone (const ToneInfo& t, const juce::String& slot)
{
    auto& R = st.riff().rack;
    if (slot == "pedal")
    {
        // a new pedal after the others (just before the amp). The AMP RACK holds four; a chain
        // arranged in AMP FORGE, eight.
        const int most = R.isStandard() ? RackSettings::kRackPedals : PedalSettings::kMax;
        if ((int) R.pedals.size() >= most)
        {
            st.say (st.riff().name + " has " + juce::String (most) + " pedals already: take one out first"
                    + (most < PedalSettings::kMax ? juce::String (", or add it in AMP FORGE (up to eight)") : juce::String()));
            return;
        }
        PedalSettings p; p.source = "nam"; p.nam = t.id; p.namName = t.name;
        R.pedals.push_back (p);
        if (! R.order.isEmpty())   // in AMP FORGE's chain: after the last pedal
        {
            const auto c = R.chain();   // (the new pedal is put before the amp; move it after the last of the others)
            int last = -1;
            for (int i = 0; i < c.size(); ++i) if (RackSettings::isPedal (c[i]) && c[i] != "p" + juce::String ((int) R.pedals.size() - 1)) last = i;
            if (last >= 0) R.moveBlock ("p" + juce::String ((int) R.pedals.size() - 1), last + 1);
        }
        st.history.name ("Pedal " + t.name);
        engine.rackChanged();
        st.changed (R_AMP, false);
        st.say (t.name + " is pedal " + juce::String ((int) R.pedals.size()) + " for " + st.riff().name);
        return;
    }
    if (slot == "cab") { R.cab.on = true; R.cab.source = "ir"; R.cab.ir = t.id; R.cab.irName = t.name; }
    else { R.amp.on = true; R.amp.source = "nam"; R.amp.nam = t.id; R.amp.namName = t.name; }
    st.history.name ((slot == "cab" ? "Cab " : "Amp ") + t.name);
    engine.rackChanged();
    st.changed (R_AMP, false);
    st.say (t.name + (slot == "cab" ? " is the cab" : " is the amp") + " for " + st.riff().name);
}

void MainComponent::showToneBrowser (const juce::String& tab)
{
    if (auto* w = toneWindow.getComponent())
    {
        w->toFront (true);
        if (auto* p = dynamic_cast<ToneBrowserPanel*> (w->getContentComponent())) p->showTab (tab);
        return;
    }
    auto* panel = new ToneBrowserPanel (st);
    panel->onClose = [this] { if (auto* w = toneWindow.getComponent()) w->exitModalState (0); };
    panel->onUse = [this] (const ToneInfo& t, const juce::String& slot) { useTone (t, slot); };
    panel->showTab (tab);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "Tones";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.componentToCentreAround = this;
    toneWindow = o.launchAsync();
    if (auto* w = toneWindow.getComponent()) { w->setIcon (appIcon()); w->setResizeLimits (860, 700, 1800, 1400); }
}

void MainComponent::tone3000Returned()
{
    if (auto* w = toneWindow.getComponent()) { w->toFront (true); return; }
    if (T3k::Session::get().isSignedIn()) showToneBrowser ("t3k-trending");
}

std::unique_ptr<juce::Component> MainComponent::toneBrowserForTesting()
{
    auto p = std::make_unique<ToneBrowserPanel> (st);
    p->setLookAndFeel (&getLookAndFeel());
    return p;
}

void MainComponent::openFile (const juce::File& f)
{
    if (RiffWorks::isSongFile (f)) { importRiffWorks (f, false); return; }
    // beta 4: a big song takes a while to open: say so first (drawn before the window stops answering)
    constexpr juce::int64 bigSong = 100 * 1024 * 1024;
    if (f.getSize() > bigSong && ! busyNote.isVisible())
    {
        busyNote.show (*this, "Opening " + f.getFileNameWithoutExtension() + " (" + juce::File::descriptionOfSizeInBytes (f.getSize()) + ")...",
                       "Big songs take a little longer to open. RiffForge isn't frozen.");
        juce::Timer::callAfterDelay (120, [sp = juce::Component::SafePointer<MainComponent> (this), f]
        {
            if (sp == nullptr) return;
            sp->openFileNow (f);
            if (! sp->engine.isClosingPlugins()) sp->busyNote.setVisible (false);   // (else the plugins' card is showing)
        });
        return;
    }
    openFileNow (f);
}

void MainComponent::openFileNow (const juce::File& f)
{
    Project p; juce::String err;
    std::vector<DamagedRecording> damaged;
    if (loadProjectFile (p, f, err, &damaged))
    {
        // 2.4.6: recordings that didn't come back as they were saved (the file got damaged on the disk or on its way)
        const auto damagedWhere = describeDamaged (p, damaged);
        // the song is called what its file is called (it may have been renamed, or saved before
        // songs took their file's name)
        if (f.hasFileExtension ("riffforge")) p.name = f.getFileNameWithoutExtension();
        const bool converted = p.loadedVersion < 3;
        loadProject (std::move (p), f.hasFileExtension ("riffforge") ? f : juce::File(), false, [this, f, converted, damagedWhere, damaged]
        {
            addRecent (f);
            if (! damagedWhere.isEmpty())
            {
                const int shown = juce::jmin (4, damagedWhere.size());
                juce::StringArray list;
                for (int i = 0; i < shown; ++i) list.add (damagedWhere[i]);
                if (damagedWhere.size() > shown) list.add (TRANS ("and N more").replace ("N", juce::String (damagedWhere.size() - shown)));
                Diagnostics::log ("Opened " + f.getFileName() + " with damaged recordings: " + damagedWhere.joinIntoString ("; "));
                const bool anyDry = std::any_of (damaged.begin(), damaged.end(), [] (const DamagedRecording& d) { return d.dry; });
                const bool anyTake = std::any_of (damaged.begin(), damaged.end(), [] (const DamagedRecording& d) { return ! d.dry; });
                auto msg = TRANS ("Opened SONG, but some recordings in it are damaged and may sound wrong: LIST. The file was changed after "
                                  "RiffForge saved it (on the disk, or while it was copied or sent). An older copy or a backup may still have them.")
                               .replace ("SONG", st.project.name).replace ("LIST", list.joinIntoString ("; "));
                const auto bak = f.getSiblingFile (f.getFileName() + ".bak");
                if (bak.existsAsFile()) msg << " " << TRANS ("Its last save before this one is beside it: NAME.").replace ("NAME", bak.getFileName());
                if (anyDry)
                {   // 2.4.6 repair: a copy without the damaged re-amp copies, opened in its place; the original is never touched
                    if (anyTake) msg << " " << TRANS ("Repair a copy removes the damaged re-amp copies; damaged takes stay as they are.");
                    toast.show (msg, TRANS ("Repair a copy"), [this, f, damaged]
                    {
                        const int dropped = dropDamagedDry (st.project, damaged);
                        const auto copy = f.getSiblingFile (f.getFileNameWithoutExtension() + " (repaired).riffforge").getNonexistentSibling();
                        juce::String err;
                        engine.storePluginStates();
                        st.project.name = copy.getFileNameWithoutExtension();
                        if (saveProjectFile (st.project, copy, err))
                        {
                            st.file = copy; st.dirty = false; st.history.markSaved (st); updateTitle(); addRecent (copy);
                            toast.show (TRANS ("Saved a repaired copy, NAME, and opened it. COUNT damaged re-amp copies were removed: those layers play as before, "
                                               "they just can't be re-amped. The original file wasn't changed.")
                                            .replace ("COUNT", juce::String (dropped)).replace ("NAME", copy.getFileName()),
                                        TRANS ("Got it"), [] {}, {}, {}, 15000);
                        }
                        else st.say (TRANS ("Couldn't save the repaired copy: ") + err);
                    }, {}, {}, 30000);
                }
                else toast.show (msg, TRANS ("Got it"), [] {}, {}, {}, 20000);
            }
            else if (converted)   // its layers were the song's: each riff now has its own
                toast.show ("Opened " + st.project.name + ". New in 2.4: each riff has its own layers, so each riff only shows the layers "
                            "it has recordings on.", "Got it", [] {}, {}, {}, 12000);
            else st.say ("Opened " + st.project.name);
        });
    }
    else st.say ("Couldn't open " + f.getFileName() + ": " + err);
}

void MainComponent::openFileAsking (const juce::File& f) { confirmDiscard ([this, f] { openFile (f); }); }

bool MainComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (files.size() > 1)   // several RiffWorks files at once
        return std::all_of (files.begin(), files.end(), [] (const juce::String& p) { return RiffWorks::isSongFile (juce::File (p)); });
    if (files.size() != 1) return false;
    const juce::File f (files[0]);
    return f.hasFileExtension ("riffforge") || RiffWorks::isSongFile (f) || f.isDirectory()   // a folder: its RiffWorks songs
        || AudioImport::isAudioFile (f);   // audio or a REX loop: into a layer of this riff
}

void MainComponent::filesDropped (const juce::StringArray& files, int, int)
{
    if (! isInterestedInFileDrag (files)) return;
    if (files.size() > 1)
    {
        juce::Array<juce::File> list;
        for (auto& p : files) list.add (juce::File (p));
        importRiffWorksFiles (list, list[0].getParentDirectory());
        return;
    }
    const juce::File f (files[0]);
    if (f.isDirectory()) { importRiffWorksFolder (f); return; }
    if (AudioImport::isAudioFile (f)) { if (st.importAudio) st.importAudio (f, -1); return; }
    openFileAsking (f);
}

namespace
{
// Imports RiffWorks songs on a background thread, with a progress bar and the step it's on.
// One song opens; a folder's songs are each saved as RiffForge songs in `saveTo`.
struct RiffWorksImportJob : juce::ThreadWithProgressWindow
{
    static juce::int64 songSize (const juce::File& f) { return f.getSize(); }   // (a .rws holds its audio)
    struct Result
    {
        juce::File file, saved;
        std::shared_ptr<RiffWorks::Import> import;   // (project emptied once saved, to free its audio)
        juce::String error;
        int files = 1;   // more than one: riffs put together in one song
    };
    RiffWorksImportJob (std::vector<juce::File> songs, juce::File saveFolder, juce::Component* over, std::function<void (std::vector<Result>&, bool cancelled)> whenDone)
        : juce::ThreadWithProgressWindow ("Importing from RiffWorks", true, true, 10000, "Cancel", over),
          saveTo (saveFolder), done (std::move (whenDone))
    {
        for (auto& f : songs) groups.push_back ({ f });
    }
    // Several .rwr riffs as one song (2.4.2): the group's files, in order, become one song called `name`.
    void addGroup (std::vector<juce::File> riffs, const juce::String& name) { groups.push_back (std::move (riffs)); groupNames[(int) groups.size() - 1] = name; }

    void run() override
    {
        int total = 0, done_ = 0;
        for (auto& g : groups) total += (int) g.size();
        for (int gi = 0; gi < (int) groups.size() && ! threadShouldExit(); ++gi)
        {
            const auto& group = groups[(size_t) gi];
            const bool together = group.size() > 1;
            const auto name = together ? groupNames[gi] : group.front().getFileNameWithoutExtension();
            Result r;
            r.files = (int) group.size();
            r.file = together ? group.front().getParentDirectory().getChildFile (name) : group.front();
            std::vector<RiffWorks::Import> parts;
            for (auto& f : group)
            {
                if (threadShouldExit()) break;
                const int k = done_++;
                const auto who = total > 1 ? f.getFileNameWithoutExtension() + " (" + juce::String (k + 1) + " of " + juce::String (total) + "): " : juce::String();
                // beta 4: a big song says up front that it takes a while
                const bool big = songSize (f) > 100 * 1024 * 1024;
                const auto bigNote = big ? "\nThis is a big song (" + juce::File::descriptionOfSizeInBytes (songSize (f)) + "): importing it can take a few minutes."
                                         : juce::String();
                juce::String err;
                auto im = RiffWorks::importSong (f, err, [&] (float p, const juce::String& what)
                {
                    setProgress ((k + p * (saveTo == juce::File() ? 1.0 : 0.85)) / total);
                    setStatusMessage (who + what + bigNote);
                }, total == 1 ? songExport : juce::File());
                if (im) parts.push_back (std::move (*im));
                else if (together) r.error << (r.error.isEmpty() ? "" : "; ") << f.getFileName() << ": " << err;
                else r.error = err;
            }
            if (! parts.empty())
            {
                r.import = std::make_shared<RiffWorks::Import> (together ? RiffWorks::combine (std::move (parts), name) : std::move (parts.front()));
                if (together && r.error.isNotEmpty()) r.import->notes.add ("Not imported: " + r.error);
                if (saveTo != juce::File() && ! threadShouldExit())
                {
                    setStatusMessage (name + ": Saving" + (r.import->project.audioBytes() > 100 * 1024 * 1024 ? juce::String ("\nBig songs take a minute to save.") : juce::String()));
                    setProgress (-1.0);   // (the bar keeps moving while it saves)
                    auto target = saveTo.getNonexistentChildFile (juce::File::createLegalFileName (name), ".riffforge", false);
                    juce::String err;
                    r.import->project.name = target.getFileNameWithoutExtension();
                    if (saveProjectFile (r.import->project, target, err)) r.saved = target;
                    else r.error = "couldn't save it: " + err;
                    r.import->project = {};
                }
            }
            results.push_back (std::move (r));
        }
        setProgress (1.0);
    }
    void threadComplete (bool userPressedCancel) override
    {
        if (done) done (results, userPressedCancel);
        delete this;
    }
    std::vector<std::vector<juce::File>> groups;   // each becomes one song
    std::map<int, juce::String> groupNames;
    juce::File saveTo;
    juce::File songExport;   // one song: its RiffWorks export, chosen by hand (otherwise looked for next to it)
    std::function<void (std::vector<Result>&, bool)> done;
    std::vector<Result> results;
};
}

void MainComponent::cmdImportRiffWorksFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose the folder with your RiffWorks songs", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
    {
        if (fc.getResult().isDirectory()) importRiffWorksFolder (fc.getResult());
    });
}

void MainComponent::cmdOpenRiffWorksSong()
{
    confirmDiscard ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a RiffWorks song or riff", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.rws;*.rwr");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
        {
            const auto picked = fc.getResults();
            if (picked.size() == 1) openFile (picked[0]);
            else if (picked.size() > 1) importRiffWorksFiles (picked, picked[0].getParentDirectory());
        });
    });
}

// Riffs exported from RiffWorks one at a time (.rwr): all in one song, or a song each? (asked when there's more than one)
void MainComponent::askHowToImportRiffs (const juce::StringArray& riffs, const juce::String& songName, bool opens, int songsToo, std::function<void (bool together)> then)
{
    auto* box = new RiffImportChoice (riffs, songName, opens, songsToo);
    box->onChoice = [sp = juce::Component::SafePointer<MainComponent> (this), then] (int r)
    {
        // (after the window has gone: the next step may ask to save the song that's open)
        juce::MessageManager::callAsync ([sp, then, r] { if (sp && (r == 1 || r == 2)) then (r == 1); });
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (box);
    o.dialogTitle = "Import RiffWorks riffs";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    if (auto* w = o.launchAsync()) { w->setIcon (appIcon()); box->grabKeyboardFocus(); }
}

// Several files picked or dropped: songs (.rws) are saved one each; riffs (.rwr) are asked about.
// Riffs only, all in one song: the song opens, with its import summary, like importing one song.
void MainComponent::importRiffWorksFiles (juce::Array<juce::File> files, const juce::File& folder)
{
    if (importing) return;
    std::vector<juce::File> songs, riffs;
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    for (auto& f : files)
        if (RiffWorks::isRiffFile (f)) riffs.push_back (f);
        else if (RiffWorks::isSongFile (f)) songs.push_back (f);
    if (songs.empty() && riffs.empty()) { st.say ("No RiffWorks songs or riffs there"); return; }
    auto go = [sp = juce::Component::SafePointer<MainComponent> (this), songs, riffs, folder] (bool together)
    {
        if (! sp) return;
        const auto name = folder.getFileName().isNotEmpty() ? folder.getFileName() : juce::String ("RiffWorks riffs");
        if (together && songs.empty())
        {
            sp->confirmDiscard ([sp, riffs, name] { if (sp) sp->importRiffWorks (riffs.front(), false, {}, riffs, name); });
            return;
        }
        std::vector<std::vector<juce::File>> groups;
        std::vector<juce::String> names;
        for (auto& s : songs) { groups.push_back ({ s }); names.push_back ({}); }
        if (together) { groups.push_back (riffs); names.push_back (name); }
        else for (auto& r : riffs) { groups.push_back ({ r }); names.push_back ({}); }
        sp->importRiffWorksBatch (std::move (groups), std::move (names), folder);
    };
    juce::StringArray names;
    for (auto& r : riffs) names.add (r.getFileName());
    if (riffs.size() > 1) askHowToImportRiffs (names, folder.getFileName().isNotEmpty() ? folder.getFileName() : juce::String ("RiffWorks riffs"), songs.empty(), (int) songs.size(), go);
    else go (false);
}

void MainComponent::importRiffWorksFolder (const juce::File& folder)
{
    if (importing) return;
    auto found = folder.findChildFiles (juce::File::findFiles, true, "*.rws;*.RWS;*.rwr;*.RWR");   // its subfolders too
    std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    if (found.isEmpty()) { st.say ("No RiffWorks songs (.rws) or riffs (.rwr) in " + folder.getFileName()); return; }
    std::vector<juce::File> songs;
    std::map<juce::String, std::vector<juce::File>> riffsIn;   // by the folder they're in
    int riffs = 0;
    for (auto& f : found)
        if (RiffWorks::isRiffFile (f)) { riffsIn[f.getParentDirectory().getFullPathName()].push_back (f); ++riffs; }
        else songs.push_back (f);
    auto go = [sp = juce::Component::SafePointer<MainComponent> (this), songs, riffsIn, folder] (bool together)
    {
        if (! sp) return;
        if (together && songs.empty() && riffsIn.size() == 1)   // just riffs, in one folder: that song opens, with its summary
        {
            const auto list = riffsIn.begin()->second;
            const auto name = juce::File (riffsIn.begin()->first).getFileName();
            sp->confirmDiscard ([sp, list, name] { if (sp) sp->importRiffWorks (list.front(), false, {}, list, name); });
            return;
        }
        std::vector<std::vector<juce::File>> groups;
        std::vector<juce::String> names;
        for (auto& s : songs) { groups.push_back ({ s }); names.push_back ({}); }
        for (auto& [dir, list] : riffsIn)   // together: the riffs in each folder make one song, named after the folder
            if (together && list.size() > 1) { groups.push_back (list); names.push_back (juce::File (dir).getFileName()); }
            else for (auto& r : list) { groups.push_back ({ r }); names.push_back ({}); }
        sp->importRiffWorksBatch (std::move (groups), std::move (names), folder);
    };
    juce::StringArray names;
    for (auto& [dir, list] : riffsIn) for (auto& f : list) names.add (f.getFileName());
    if (riffs > 1) askHowToImportRiffs (names, riffsIn.size() == 1 ? juce::File (riffsIn.begin()->first).getFileName() : juce::String(),
                                        songs.empty() && riffsIn.size() == 1, (int) songs.size(), go);
    else go (false);
}

void MainComponent::importRiffWorksBatch (std::vector<std::vector<juce::File>> groups, std::vector<juce::String> names, const juce::File& folder)
{
    if (importing || groups.empty()) return;
    const auto saveTo = projectsFolder().getChildFile ("From RiffWorks");
    saveTo.createDirectory();
    importing = true;
    auto* job = new RiffWorksImportJob ({}, saveTo, this, [sp = juce::Component::SafePointer<MainComponent> (this), saveTo, folder] (std::vector<RiffWorksImportJob::Result>& results, bool cancelled)
    {
        if (! sp) return;
        sp->importing = false;
        int ok = 0;
        juce::String msg, log;
        for (auto& r : results)
        {
            if (r.saved.existsAsFile()) { ++ok; sp->addRecent (r.saved); }
            msg << "\n  " << r.file.getFileNameWithoutExtension() << ": "
                << (r.saved.existsAsFile() ? r.import->summary().upToFirstOccurrenceOf (".", false, false) + (r.import->notes.isEmpty() ? "" : " (see the log)") : "not imported, " + r.error);
            log << "======== " << r.file.getFileName() << "\n" << (r.import ? r.import->log.joinIntoString ("\n") : "Not imported: " + r.error) << "\n\n";
        }
        if (Diagnostics::isOn()) Diagnostics::log ("RiffWorks folder import of " + folder.getFullPathName() + ":\n" + log);
        std::vector<RiffImportResults::Row> rows;
        for (auto& r : results)
        {
            RiffImportResults::Row row;
            row.kind = r.files > 1 ? RiffImportResults::Row::Kind::riffsTogether
                     : RiffWorks::isRiffFile (r.file) ? RiffImportResults::Row::Kind::riff : RiffImportResults::Row::Kind::song;
            row.riffs = r.files;
            row.ok = r.saved.existsAsFile();
            row.name = row.ok ? r.saved.getFileNameWithoutExtension() : r.file.getFileNameWithoutExtension();
            const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
            row.detail = row.ok ? r.import->summary().upToFirstOccurrenceOf (".", false, false)
                                      + (r.files > 1 ? dot + "from " + juce::String (r.files) + " .rwr riffs" : juce::String())
                                      + (r.import->notes.isEmpty() ? juce::String() : dot + "notes in the import log")
                                : "Not imported: " + r.error;
            rows.push_back (row);
        }
        auto* box = new RiffImportResults (std::move (rows), saveTo.getFullPathName(), cancelled);
        box->onDone = [sp, saveTo, folder, log, box] (int r)
        {
            if (r == 1) saveTo.revealToUser();
            else if (r == 2 && sp)
            {
                RiffWorks::Import combined;
                combined.log.addLines (log);
                const auto f = RiffWorks::saveLog (combined, folder, currentAppVersion());
                if (f.existsAsFile()) sp->toast.show ("Import log saved: " + f.getFileName(), "Show", [f] { f.revealToUser(); });
            }
            else if (r == 0)
                if (auto* dw = box->findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0);
        };
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (box);
        o.dialogTitle = "Imported from RiffWorks";
        o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.componentToCentreAround = sp.getComponent();
        if (auto* w = o.launchAsync()) w->setIcon (appIcon());
    });
    for (size_t i = 0; i < groups.size(); ++i) job->addGroup (groups[i], i < names.size() ? names[i] : juce::String());
    job->launchThread();
}

void MainComponent::importRiffWorks (const juce::File& file, bool asRiffs, const juce::File& songExport, std::vector<juce::File> together, const juce::String& togetherName)
{
    if (importing) return;
    importing = true;
    const auto f = together.size() > 1 ? together.front().getParentDirectory().getChildFile (togetherName) : file;
    auto* job = new RiffWorksImportJob (together.size() > 1 ? std::vector<juce::File>() : std::vector<juce::File> { file }, {}, this,
                                        [sp = juce::Component::SafePointer<MainComponent> (this), f, asRiffs] (std::vector<RiffWorksImportJob::Result>& results, bool cancelled)
    {
        {
            if (! sp) return;
            sp->importing = false;
            if (cancelled || results.empty()) { sp->st.say ("Import stopped"); return; }
            auto im = results.front().import;
            const auto error = results.front().error;
            if (im == nullptr)
            {   // (in a box: the reason can be a few sentences, more than a message at the bottom shows)
                juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon, "Couldn't import " + f.getFileName(),
                                                                                    error.isNotEmpty() ? error : juce::String ("Something went wrong reading it."), "OK", sp.getComponent()), nullptr);
                return;
            }
            if (Diagnostics::isOn()) Diagnostics::log ("RiffWorks import of " + f.getFileName() + ":\n  " + im->log.joinIntoString ("\n  "));
            if (asRiffs) { sp->showImport (std::make_shared<Project> (im->project)); return; }
            auto shown = std::make_shared<RiffWorks::Import> (*im);
            shown->project = {};
            sp->loadProject (std::move (im->project), {}, false, [sp, shown, f]
            {
                if (sp == nullptr) return;
                sp->st.dirty = true;      // not saved as a RiffForge song yet
                sp->st.history.neverSaved();
                sp->updateTitle();
                sp->addRecent (f);
                sp->st.say ("Imported " + sp->st.project.name + " from RiffWorks");
                sp->showImportNotes (shown, f);
            });
        }
    });
    if (together.size() > 1) job->addGroup (together, togetherName);
    job->songExport = songExport;
    job->launchThread();
}

static bool offersExport (const RiffWorks::Import& im) { return im.drumsMatched > 0 && ! im.usedExport; }

void MainComponent::setAmpForgeForTesting (bool on, const juce::String& select)
{
    if (ampPanel != nullptr) ampPanel->setForgeForTesting (on, select);
}

bool MainComponent::importRiffWorksForTesting (const juce::File& f, const juce::File& songExport)
{
    if (f.isDirectory()) { importRiffWorksFolder (f); return true; }   // the real thing, with its questions (a folder of riffs)
    juce::String err;
    auto im = RiffWorks::importSong (f, err, {}, songExport);
    if (! im) return false;
    auto keep = std::make_shared<RiffWorks::Import> (*im);
    keep->project = {};
    loadProject (std::move (im->project), {}, false, [this]
    {
        st.dirty = true;
        st.history.neverSaved();
        updateTitle();
    });
    lastImportForTesting = keep;
    return true;
}

std::unique_ptr<juce::Component> MainComponent::importSummaryForTesting()
{
    if (lastImportForTesting == nullptr) return nullptr;
    return std::make_unique<ImportSummary> (*lastImportForTesting, st.project.name, offersExport (*lastImportForTesting) && ! lastImportForTesting->riffFile, st.props.getUserSettings());
}

// The summary after a RiffWorks import (ImportSummary.h): tiles, the song map, tempos, where the
// drums came from and every riff, then the AI choices and what to do next.
void MainComponent::showImportNotes (std::shared_ptr<const RiffWorks::Import> im, const juce::File& songFile)
{
    // (as tall as the screen has room for, less the window's title bar; past that it scrolls)
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
    const int room = display != nullptr ? display->userArea.getHeight() - 60 : 0;
    auto* summary = new ImportSummary (*im, st.project.name, offersExport (*im) && songFile.hasFileExtension ("rws"), st.props.getUserSettings(), room);
    summary->setLookAndFeel (&getLookAndFeel());
    summary->onDone = [sp = juce::Component::SafePointer<MainComponent> (this), im, songFile] (int r, bool aiDrums, bool aiBass)
    {
        juce::MessageManager::callAsync ([sp, im, songFile, r, aiDrums, aiBass]
        {
            if (! sp) return;
            if (r == 2) { sp->chooseSongExport (songFile); return; }   // (imported again with the export, and asked again)
            if (r == 4) { sp->cancelImport(); return; }
            if (r == 3)
            {
                const auto f = RiffWorks::saveLog (*im, songFile, currentAppVersion());
                if (f.existsAsFile()) sp->toast.show ("Import log saved: " + f.getFileName(), "Show", [f] { f.revealToUser(); });
                else sp->toast.show ("Couldn't save the import log");
            }
            const bool save = r == 1;
            if (aiDrums || aiBass) sp->writeAiParts (aiDrums, aiBass, save ? std::function<void()> ([sp] { if (sp) sp->cmdSave (true); }) : std::function<void()>());
            else if (save) sp->cmdSave (true);
        });
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (summary);
    o.dialogTitle = "Imported from RiffWorks";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;   // (closing it is "Later")
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    if (auto* w = o.launchAsync()) w->setIcon (appIcon());
}

// The AI Drummer and/or the Virtual Bassist for every riff (AutoParts.h), in the background, with one Undo
void MainComponent::writeAiParts (bool drums, bool bass, std::function<void()> then)
{
    const auto plan = AutoParts::plan (st.project, drums, bass);
    if (plan.drums.empty() && plan.bass.empty()) { st.say ("No riffs to write parts for"); if (then) then(); return; }
    auto proj = std::make_shared<Project> (st.project);   // (the recordings are shared, not copied)
    const auto* inst = Basses::find (st.project.bassInstrument);
    const int lowest = inst != nullptr ? inst->lowest : 28;
    toast.show ("Listening to " + juce::String ((int) juce::jmax (plan.drums.size(), plan.bass.size())) + " riffs...", {}, {}, {}, {}, 60000);
    juce::Thread::launch ([sp = juce::Component::SafePointer<MainComponent> (this), proj, plan, lowest, then]
    {
        auto written = std::make_shared<AutoParts::Written> (AutoParts::write (*proj, plan, lowest));
        juce::MessageManager::callAsync ([sp, written, then]
        {
            if (! sp) return;
            auto& st = sp->st;
            const int n = AutoParts::apply (st.project, *written);
            st.history.name ("AI parts for " + juce::String (n) + (n == 1 ? " riff" : " riffs"));
            st.changed (R_ALL);
            juce::String msg;
            if (! written->drums.empty()) msg << "The AI Drummer wrote " << (int) written->drums.size() << " drum parts";
            if (! written->bass.empty()) msg << (msg.isEmpty() ? "The Virtual Bassist wrote " : ", the bassist ") << (int) written->bass.size() << " bass lines";
            if (msg.isEmpty()) msg = written->error.isNotEmpty() ? written->error : juce::String ("No parts were written");
            else if (written->failed > 0) msg << " (" << written->failed << " riffs had too little to go on)";
            Diagnostics::log ("AI parts for every riff: " + msg);
            if (n > 0) sp->sayWithUndo (msg, {}, {}, 12000);
            else sp->toast.show (msg, {}, {}, {}, {}, 12000);
            if (then) then();
        });
    });
}

// "Cancel import": nothing of it is kept (the RiffWorks file was never changed), and the start window comes back
void MainComponent::cancelImport()
{
    engine.stop();
    loadProject (Project::createDefault(), {}, false, [this]
    {
        st.dirty = false;
        updateTitle();
        Recovery::clear();   // (no copy of the import to offer next time)
        st.say ("Import cancelled");
        showStartWindow (true);   // (a fresh song is open, as at launch)
    });
}

void MainComponent::chooseSongExport (const juce::File& songFile)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose RiffWorks' export of " + songFile.getFileNameWithoutExtension(), songFile.getParentDirectory(),
                                                   "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, songFile] (const juce::FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) importRiffWorks (songFile, false, fc.getResult());   // (replaces the import just made)
    });
}

void MainComponent::cmdNew()
{
    confirmDiscard ([this] { loadProject (Project::createDefault(), {}); });
}

void MainComponent::cmdOpen()
{
    confirmDiscard ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a RiffForge project or RiffWorks song", projectsFolder(), "*.riffforge;*.rws;*.rwr");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() != juce::File()) openFile (fc.getResult());
        });
    });
}

void MainComponent::saveTo (const juce::File& f)
{
    engine.storePluginStates();
    juce::String err;
    // Saving as "test" makes the song "test": in the title bar, the start window and exported files.
    const auto oldName = st.project.name;
    st.project.name = f.getFileNameWithoutExtension();
    if (saveProjectFile (st.project, f, err, nullptr, true)) { st.file = f; st.dirty = false; st.history.markSaved (st); Recovery::clear(); updateTitle(); addRecent (f); st.say ("Saved " + f.getFileName()); }
    else { st.project.name = oldName; st.say ("Couldn't save: " + err); }
}

void MainComponent::cmdSave (bool saveAs)
{
    if (! saveAs && st.file.existsAsFile()) { saveTo (st.file); return; }
    chooser = std::make_unique<juce::FileChooser> ("Save project", projectsFolder().getChildFile (juce::File::createLegalFileName (st.project.name) + ".riffforge"), "*.riffforge");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f != juce::File()) saveTo (f.withFileExtension ("riffforge"));
                          });
}

void MainComponent::cmdShareRiff()
{
    const auto& r = st.riff();
    const auto name = juce::File::createLegalFileName (st.project.name + " - " + r.name) + ".riffforge";
    chooser = std::make_unique<juce::FileChooser> ("Save this riff to share", projectsFolder().getChildFile (name), "*.riffforge");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              f = f.withFileExtension ("riffforge");
                              engine.storePluginStates();
                              juce::StringArray only { st.selRiff };
                              juce::String err;
                              if (saveProjectFile (st.project, f, err, &only))
                                  toast.show ("Riff saved - send the file to a bandmate", "Show", [f] { f.revealToUser(); });
                              else st.say ("Couldn't save: " + err);
                          });
}

void MainComponent::cmdImport()
{
    chooser = std::make_unique<juce::FileChooser> ("Import riffs from a project, RiffWorks song or riff", projectsFolder(), "*.riffforge;*.rws;*.rwr");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (RiffWorks::isSongFile (f)) { importRiffWorks (f, true); return; }
        auto src = std::make_shared<Project>();
        juce::String err;
        if (! loadProjectFile (*src, f, err)) { st.say ("Couldn't read file: " + err); return; }
        showImport (src);
    });
}

namespace
{
struct ImportList : juce::Component
{
    ImportList (const Project& p)
    {
        for (auto& r : p.riffs)
        {
            auto* t = boxes.add (new juce::ToggleButton (r.name + "   (" + juce::String (r.bars) + " bars, " + juce::String (r.numTakes()) + " tracks, "
                                                         + (r.drums.enabled ? r.drums.style : juce::String ("no drums")) + ")"));
            t->setToggleState (true, juce::dontSendNotification);
            t->setColour (juce::ToggleButton::textColourId, Theme::text);
            addAndMakeVisible (t);
            ids.add (r.id);
        }
        addSong.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (addSong);
        setSize (440, boxes.size() * 28 + 40);
    }
    void resized() override
    {
        int y = 0;
        for (auto* b : boxes) { b->setBounds (0, y, getWidth(), 26); y += 28; }
        addSong.setBounds (0, y + 8, getWidth(), 26);
    }
    juce::OwnedArray<juce::ToggleButton> boxes; juce::StringArray ids;
    juce::ToggleButton addSong { TRANS ("Add them to the end of the song") };
};

struct StemsToggle : juce::Component
{
    StemsToggle()
    {
        for (auto* b : { &t, &dry, &midi }) { addAndMakeVisible (b); b->setColour (juce::ToggleButton::textColourId, Theme::text); }
        t.onClick = [this] { dry.setEnabled (t.getToggleState()); midi.setEnabled (t.getToggleState()); };
        dry.setEnabled (false);
        midi.setEnabled (false);
        midi.setTooltip ("The drums as a MIDI file too, as the Virtual Drummer plays them, to use another drum plugin in your DAW "
                         "(General MIDI notes, or your drum plugin's if the song uses one)");
        dry.setTooltip ("Each layer's clean guitar as you played it, before the amp and effects, to re-amp in another program. "
                        "Takes recorded before RiffForge 2.2, and RiffWorks imports, don't have one.");
        setSize (440, 86);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        t.setBounds (r.removeFromTop (28));
        r.removeFromLeft (24);
        dry.setBounds (r.removeFromTop (28));
        midi.setBounds (r.removeFromTop (28));
    }
    juce::ToggleButton t { TRANS ("Also export stems (one full-length file per layer name, + drums)") };
    juce::ToggleButton dry { TRANS ("Dry stems too (the clean guitar, no amp or effects)") };
    juce::ToggleButton midi { TRANS ("Drums as MIDI too") };
};
}

void MainComponent::showImport (std::shared_ptr<Project> src)
{
    auto* list = new ImportList (*src);
    dialogContent.reset (list);
    auto* aw = new juce::AlertWindow ("Import riffs", "Pick the riffs to bring in. Their recorded tracks and drum parts come with them.", juce::MessageBoxIconType::NoIcon, this);
    aw->addCustomComponent (list);
    aw->addButton ("Import", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, src, list] (int result)
    {
        if (result != 1) { dialogContent.reset(); return; }
        int n = 0;
        // a take comes in under a new id; a comped take brings its pieces' takes too
        std::map<juce::String, juce::String> remap;
        std::function<juce::String (const juce::String&)> bring = [&] (const juce::String& old) -> juce::String
        {
            auto it = src->takes.find (old);
            if (it == src->takes.end()) return {};
            if (auto m = remap.find (old); m != remap.end()) return m->second;
            const auto nid = newId();
            remap[old] = nid;
            st.project.takes[nid] = it->second;
            if (auto c = src->comps.find (old); c != src->comps.end())
            {
                auto pieces = c->second;
                for (auto& pc : pieces) pc.take = bring (pc.take);
                st.project.comps[nid] = pieces;
            }
            if (auto x = src->stretches.find (old); x != src->stretches.end())
                st.project.stretches[nid] = { bring (x->second.from), x->second.ratio };
            return nid;
        };
        for (int i = 0; i < list->boxes.size(); ++i)
        {
            if (! list->boxes[i]->getToggleState()) continue;
            auto* from = src->findRiff (list->ids[i]);
            if (! from) continue;
            Riff r = *from;
            r.id = newId();
            for (auto& t : r.takes)
                if (t.isNotEmpty()) t = bring (t);
            if (st.project.findRiff (r.id) == nullptr && std::any_of (st.project.riffs.begin(), st.project.riffs.end(), [&] (auto& x) { return x.name == r.name; }))
                r.name += " (" + src->name + ")";
            st.project.riffs.push_back (r);
            if (list->addSong.getToggleState()) st.project.song.push_back ({ r.id, 1 });
            ++n;
        }
        dialogContent.reset();
        if (n == 0) return;
        st.project.normalise();          // the other song may have had a different number of layers
        st.history.name ("Import " + juce::String (n) + (n == 1 ? " riff" : " riffs"));
        st.changed (R_RIFFS | R_SONG);
        st.say ("Imported " + juce::String (n) + " riff(s), each with its own tempo and time signature");
    }), true);
}

void MainComponent::cmdExport()
{
    if (exporting) { st.say ("An export is already running"); return; }
    auto* stems = new StemsToggle();
    dialogContent.reset (stems);
    auto* aw = new juce::AlertWindow ("Export", {}, juce::MessageBoxIconType::NoIcon, this);
    aw->addComboBox ("what", { "Whole song arrangement", "Selected riff only (one pass)" }, "What");
    juce::StringArray fmtNames;
    for (auto& i : Export::formats()) fmtNames.add (i.label);
    aw->addComboBox ("fmt", fmtNames, "Format");
    aw->getComboBoxComponent ("fmt")->setSelectedItemIndex (juce::jlimit (0, fmtNames.size() - 1, st.props.getUserSettings()->getIntValue ("exportFormatIndex", 0)));
    // 2.4.5: loudness normalising (the mix only; stems stay as mixed so they still add up to it)
    juce::StringArray loudNames;
    for (auto& t : Loudness::targets()) loudNames.add (t.label);
    aw->addComboBox ("loud", loudNames, "Loudness");
    aw->getComboBoxComponent ("loud")->setSelectedItemIndex (juce::jlimit (0, loudNames.size() - 1, st.props.getUserSettings()->getIntValue ("exportLoudnessIndex", 0)));
    aw->getComboBoxComponent ("loud")->setTooltip ("Turns the whole mix up or down to that loudness, so it sounds as loud as other songs on that site. "
                                                   "Peaks that would go over -1 dB are held down. Stems stay as mixed.");
    // 2.4.5: how the file ends (a render runs 2 s past the last bar for echoes)
    aw->addComboBox ("end", Export::endingNames(), "Ending");
    aw->getComboBoxComponent ("end")->setSelectedItemIndex (juce::jlimit (0, Export::endingNames().size() - 1, st.props.getUserSettings()->getIntValue ("exportEnding", 0)));
    aw->getComboBoxComponent ("end")->setTooltip ("Exact length: stops at the end of the last bar, exactly what's in the song, so a riff loops cleanly (echoes past it are cut). "
                                                  "Ring out: echoes and reverb play on past the last bar until they've died away, 2 seconds at most, with a short fade. "
                                                  "Ring out in full: for long echoes, until they've died away, 20 seconds at most. "
                                                  "Stems always end where the mix does.");
    if (st.project.song.empty()) aw->getComboBoxComponent ("what")->setSelectedItemIndex (1);
    aw->addCustomComponent (stems);
    aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    ShareCloudForge::addShareKey (*aw, 2);   // (for everyone from final 2.4.5; the test switch is gone)
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, stems] (int result)
    {
        const int what = aw->getComboBoxComponent ("what")->getSelectedItemIndex();
        const int fmt = aw->getComboBoxComponent ("fmt")->getSelectedItemIndex();
        const int loud = juce::jmax (0, aw->getComboBoxComponent ("loud")->getSelectedItemIndex());
        const int end = juce::jmax (0, aw->getComboBoxComponent ("end")->getSelectedItemIndex());
        const bool wantStems = stems->t.getToggleState();
        const bool wantDry = wantStems && stems->dry.getToggleState();
        const bool wantMidi = wantStems && stems->midi.getToggleState();
        dialogContent.reset();
        if (result == 2) st.props.getUserSettings()->setValue ("exportEnding", end);   // (Share ends the upload the way the Ending menu says)
        if (result == 2) { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp) sp->showShareCloudForge(); }); return; }
        if (result != 1) return;
        if (what == 0 && st.project.song.empty()) { st.say ("The song is empty - add riffs to it or export the selected riff"); return; }
        st.props.getUserSettings()->setValue ("exportFormatIndex", fmt);
        st.props.getUserSettings()->setValue ("exportLoudnessIndex", loud);
        st.props.getUserSettings()->setValue ("exportEnding", end);
        const double lufs = Loudness::targets()[(size_t) juce::jmin (loud, (int) Loudness::targets().size() - 1)].lufs;
        const juce::String ext = Export::formats()[(size_t) juce::jlimit (0, (int) Export::formats().size() - 1, fmt)].ext;
        const auto base = juce::File::createLegalFileName (what == 0 ? st.project.name : st.project.name + " - " + st.riff().name);
        chooser = std::make_unique<juce::FileChooser> ("Export audio", Folders::exports (st.props.getUserSettings()).getChildFile (base + ext), "*" + ext);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, what, fmt, wantStems, wantDry, wantMidi, ext, lufs, end] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != juce::File()) runExport (f.withFileExtension (ext), what, fmt, wantStems, wantDry, wantMidi, lufs, (Export::Ending) end);
                              });
    }), true);
}

namespace
{
// Renders and writes an export on a background thread, in a window with a progress bar, what it's
// on ("Rendering stem 3 of 8: Rhythm") and Cancel. Each file is one render; the bar moves through
// each as it plays the song.
struct ExportJob : juce::ThreadWithProgressWindow
{
    struct Plan
    {
        std::shared_ptr<Project> proj;
        std::vector<juce::String> segs;
        juce::File target;
        Export::Info info;
        bool stems = false, dryStems = false, drumMidi = false;
        double targetLufs = 0;   // 2.4.5: the mix normalised to this loudness (0: as mixed; stems always stay as mixed)
        Export::Ending ending = Export::Ending::exactLength;   // 2.4.5: how the files end
    };
    using Done = std::function<void (bool ok, bool cancelled, int files, const juce::String& error, const Loudness::Result& loudness)>;
    ExportJob (Plan p, AudioEngine& e, juce::Component* over, Done whenDone)
        : juce::ThreadWithProgressWindow ("Exporting", true, true, -1, "Cancel", over),   // (cancel waits for the render to stop: it checks often)
          plan (std::move (p)), engine (e), done (std::move (whenDone)) {}

    void run() override
    {
        auto& proj = *plan.proj;
        const auto& segs = plan.segs;
        const double sr = plan.info.sampleRate > 0 ? plan.info.sampleRate : proj.nativeRate();   // lossless: the rate it was recorded at
        auto anyRiff = [&] (auto pred) { return std::any_of (segs.begin(), segs.end(), [&] (auto& id) { auto* r = proj.findRiff (id); return r && pred (*r); }); };

        // what will be rendered, so the bar knows how far along it is
        struct Step { juce::String label; std::function<bool (const RenderProgress&)> run; };
        std::vector<Step> steps;
        juce::AudioBuffer<float> buf;
        // 2.4.5: the files end as MIX DOWN's Ending menu says. Ring out: the mix renders on until its echoes and reverb
        // have died away (2 s at most), then ends a second after the last sound with a short fade. Every stem renders
        // as long as the mix did and is cut where the mix is, so they all stay the same length and line up in a DAW.
        const bool ringOut = plan.ending != Export::Ending::exactLength;
        int cutAt = -1;
        juce::int64 mixLength = -1;
        auto writeFile = [&] (const juce::File& f)
        {
            ++files;
            setStatusMessage ("Writing " + f.getFileName());
            if (cutAt > 0) Export::cutTo (buf, cutAt, sr, ringOut);
            return Export::write (buf, sr, f, plan.info.format, error);
        };
        auto render = [&] (const Project& p, int only, const RenderProgress& pr)
        {
            RenderTail tail;
            tail.untilQuiet = ringOut && only == -1;
            if (plan.ending == Export::Ending::ringOutFull) tail.ringOutInFull();
            if (ringOut && only != -1) tail.totalSamples = mixLength;
            return engine.renderSong (p, segs, only, sr, buf, pr, &tail);
        };
        steps.push_back ({ "Rendering the mix", [&] (const RenderProgress& pr)
        {
            RenderTail tail;
            tail.untilQuiet = ringOut;
            if (plan.ending == Export::Ending::ringOutFull) tail.ringOutInFull();
            if (! engine.renderSong (proj, segs, -1, sr, buf, pr, &tail)) return false;
            mixLength = buf.getNumSamples();
            cutAt = Export::endingLength (buf, sr, tail.musicEnds, plan.ending);
            setStatusMessage (plan.targetLufs != 0 ? "Normalising to " + Loudness::text (plan.targetLufs) : juce::String ("Measuring the loudness"));
            if (plan.targetLufs != 0) loudness = Loudness::normalise (buf, sr, plan.targetLufs);
            else loudness.before = loudness.after = Loudness::integrated (buf, sr);
            return writeFile (plan.target);
        } });
        std::optional<Project> dryProj;
        if (plan.stems)
        {
            const auto base = plan.target.getFileNameWithoutExtension(), ext = plan.target.getFileExtension();
            // one stem per layer name: "Rhythm" in the verse and in the chorus is one Rhythm stem
            const auto names = proj.layerNamesInSong();
            std::set<int> used;
            for (auto& id : segs)
                if (auto* r = proj.findRiff (id))
                    for (int i = 0; i < r->numLayers(); ++i)
                        if (r->takes[(size_t) i].isNotEmpty()) used.insert (names.indexOf (r->names[(size_t) i]));
            used.erase (-1);
            if (plan.dryStems) dryProj = proj.withDryTakes();
            int stemNo = 0;
            for (int i : used)
            {
                const auto num = juce::String (++stemNo).paddedLeft ('0', 2);
                const auto name = names[i];
                const auto f = plan.target.getSiblingFile (base + " - " + num + " " + juce::File::createLegalFileName (name) + ext);
                steps.push_back ({ "Rendering the " + name + " stem", [&, i, f] (const RenderProgress& pr) { return render (proj, i, pr) && writeFile (f); } });
                if (dryProj)
                {
                    const auto fd = plan.target.getSiblingFile (base + " - " + num + " " + juce::File::createLegalFileName (name) + " (dry)" + ext);
                    steps.push_back ({ "Rendering the dry " + name + " stem", [&, i, fd] (const RenderProgress& pr)
                    {
                        if (! render (*dryProj, i, pr)) return ! threadShouldExit();   // (a layer with no clean guitar gets no dry stem)
                        return buf.getMagnitude (0, buf.getNumSamples()) <= 0.0f || writeFile (fd);
                    } });
                }
            }
            if (anyRiff ([] (const Riff& r) { return r.drums.enabled; }))
            {
                const auto f = plan.target.getSiblingFile (base + " - Drums" + ext);
                steps.push_back ({ "Rendering the drums stem", [&, f] (const RenderProgress& pr) { return render (proj, -2, pr) && writeFile (f); } });
                if (plan.drumMidi)
                {
                    const auto fm = plan.target.getSiblingFile (base + " - Drums.mid");
                    steps.push_back ({ "Writing the drums as MIDI", [&, fm] (const RenderProgress&)
                    {
                        const auto map = proj.drumKit == Kits::pluginKit ? SongMidi::Mapping::drumPlugin : SongMidi::Mapping::generalMidi;
                        ++files;
                        return SongMidi::write (SongMidi::drums (proj, segs, map), fm, error);
                    } });
                }
            }
            if (anyRiff ([] (const Riff& r) { return r.bass.enabled && ! r.bass.notes.empty(); }))
            {
                const auto f = plan.target.getSiblingFile (base + " - Virtual Bassist" + ext);
                steps.push_back ({ "Rendering the Virtual Bassist stem", [&, f] (const RenderProgress& pr) { return render (proj, -3, pr) && writeFile (f); } });
            }
        }

        const int n = (int) steps.size();
        for (int k = 0; k < n && ok && ! threadShouldExit(); ++k)
        {
            setStatusMessage (steps[(size_t) k].label + (n > 1 ? " (" + juce::String (k + 1) + " of " + juce::String (n) + ")" : juce::String()));
            setProgress ((double) k / n);
            const bool stepOk = steps[(size_t) k].run ([this, k, n] (double f)
            {
                setProgress ((k + juce::jlimit (0.0, 1.0, f)) / n);
                return ! threadShouldExit();
            });
            if (threadShouldExit()) break;
            ok = stepOk;
        }
        setProgress (1.0);
    }
    void threadComplete (bool userPressedCancel) override
    {
        if (done) done (ok && ! userPressedCancel, userPressedCancel, files, error, loudness);
        delete this;
    }

    Plan plan;
    AudioEngine& engine;
    Done done;
    Loudness::Result loudness;
    bool ok = true;
    int files = 0;
    juce::String error;
};
}

// 2.4.5: Share to CloudForge
void MainComponent::showShareCloudForge()
{
    if (shareWindow != nullptr) { shareWindow->toFront (true); return; }
    auto* screen = new ShareCloudForge (st, engine);
    screen->onClose = [sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (sp) if (auto* w = sp->shareWindow.getComponent()) w->exitModalState (0);
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (screen);
    o.dialogTitle = "Share to CloudForge";
    o.dialogBackgroundColour = Theme::bg;
    o.escapeKeyTriggersCloseButton = false;   // (a share under way is stopped with its own Cancel)
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    shareWindow = o.launchAsync();
    if (auto* w = shareWindow.getComponent()) w->setIcon (appIcon());
}

void MainComponent::showSendFeedback()
{
    if (feedbackWindow != nullptr) { feedbackWindow->toFront (true); return; }
    auto* screen = new SendFeedback (st, engine);
    screen->onClose = [sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (sp) if (auto* w = sp->feedbackWindow.getComponent()) w->exitModalState (0);
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (screen);
    o.dialogTitle = "Send feedback";
    o.dialogBackgroundColour = Theme::bg;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    feedbackWindow = o.launchAsync();
    if (auto* w = feedbackWindow.getComponent()) w->setIcon (appIcon());
}

std::unique_ptr<juce::Component> MainComponent::sendFeedbackForTesting()
{
    return std::make_unique<SendFeedback> (st, engine);
}

std::unique_ptr<juce::Component> MainComponent::shareCloudForgeForTesting()
{
    return std::make_unique<ShareCloudForge> (st, engine);
}

void MainComponent::runExport (const juce::File& target, int what, int fmt, bool stems, bool dryStems, bool drumMidi, double targetLufs, Export::Ending ending)
{
    ExportJob::Plan plan;
    plan.proj = std::make_shared<Project> (st.project);
    plan.segs = what == 0 ? plan.proj->songSegments() : std::vector<juce::String> { st.selRiff };
    plan.target = target;
    plan.info = Export::formats()[(size_t) juce::jlimit (0, (int) Export::formats().size() - 1, fmt)];
    plan.stems = stems; plan.dryStems = dryStems; plan.drumMidi = drumMidi;
    plan.targetLufs = targetLufs;
    plan.ending = ending;
    exporting = true;
    auto* job = new ExportJob (std::move (plan), engine, this, [sp = juce::Component::SafePointer<MainComponent> (this), target]
                               (bool ok, bool cancelled, int files, const juce::String& error, const Loudness::Result& loud)
    {
        if (! sp) return;
        sp->exporting = false;
        if (cancelled) sp->toast.show ("Export cancelled" + (files > 0 ? " (" + juce::String (files) + (files == 1 ? " file was" : " files were") + " already written)" : juce::String()),
                                       files > 0 ? "Show" : juce::String(), [target] { target.revealToUser(); });
        else if (ok)
        {
            // the mix's loudness: as mixed, or where normalising took it (and from where)
            juce::String l = "the mix is " + Loudness::text (loud.after);
            if (std::isfinite (loud.before) && std::abs (loud.gainDb) >= 0.05f)
                l << " (was " << Loudness::text (loud.before) << (loud.limited ? ", peaks held under -1 dB" : "") << ")";
            sp->toast.show ("Exported " + juce::String (files) + (files == 1 ? " file" : " files") + ": " + l, "Show", [target] { target.revealToUser(); });
        }
        else sp->toast.show ("Export failed: " + (error.isNotEmpty() ? error : juce::String ("check the folder is writable")));
    });
    job->launchThread();
}

void MainComponent::showLayer (int layer)
{
    // scroll the LAYERS list just enough to show the layer's row (rows: drums and bass when they're on, then the layers)
    const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
    if (maxY == 0 || layer < 0) return;
    const int top = lanes.layerTop (layer), bottom = top + LanesComponent::rowH();
    int y = lanesView.getViewPositionY();
    if (top < y) y = top;
    else if (bottom > y + lanesView.getHeight()) y = bottom - lanesView.getHeight();
    laneScroll.setValue ((double) juce::jlimit (0, maxY, y) / maxY);
}

// The layer list grows with the number of layers; it used to be sized only when the window was,
// so layers past the ones that fit (and the add button) were drawn out of reach.
// 2.4.6: the tape's ruler starts and ends where the lanes' waveforms do, so a beat on the ruler is right above it
void MainComponent::lineUpTape()
{
    if (lanes.getWidth() <= lanes.headW) { progress.setWaveColumn (-1, -1); return; }
    const auto l = getLocalPoint (&lanes, juce::Point<int> (lanes.headW, 0)).x - progress.getX();
    const auto r = getLocalPoint (&lanes, juce::Point<int> (lanes.getWidth(), 0)).x - progress.getX();
    progress.setWaveColumn (l, r);
}

void MainComponent::sizeLanes()
{
    lanes.setSize (lanesView.getWidth() - lanesView.getScrollBarThickness(), lanes.preferredHeight());
    const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
    lanesView.setViewPosition (0, (int) std::lround (laneScroll.getValue() * maxY));
}

// Punch-in: the new pass replaces only the punch range of the layer's take (or of its comp), joined
// with the comp crossfades. The whole pass is kept, so COMP TAKES can move or widen the punch later.
void MainComponent::punchIn (const juce::String& riffId, int track, const juce::String& passId, const juce::String& old)
{
    const auto punch = pendingPunch;
    pendingPunch = {};
    auto* r = st.project.findRiff (riffId);
    auto pass = st.project.takes.find (passId);
    if (r == nullptr || pass == st.project.takes.end()) return;
    std::vector<CompPiece> pieces;
    if (auto c = st.project.comps.find (old); c != st.project.comps.end()) pieces = c->second;
    else pieces = { { old, 0, pass->second.audio->getNumSamples() } };
    pieces = Comp::assign (pieces, passId, punch.from, juce::jmin (punch.to, (juce::int64) pass->second.audio->getNumSamples()));
    Take comped; juce::String err;
    if (! Comp::render (st.project.takes, pieces, pass->second.audio->getNumSamples(), comped, err))
    {   // e.g. the old take was recorded at another sample rate: keep the whole pass instead
        st.say ("Couldn't punch in (" + err + ") - kept the whole new take");
        refresh (R_EDITOR | R_RIFFS);
        return;
    }
    const auto cid = newId();
    st.project.takes[cid] = comped;
    st.project.comps[cid] = pieces;
    r->takes[(size_t) track] = cid;
    st.history.name ("Punch in " + r->layerName (track));
    st.changed (R_EDITOR | R_RIFFS);
    const auto& rf = *r;
    const double beat = comped.sampleRate * 60.0 / rf.beatBpm();
    auto beatName = [&] (juce::int64 s) { const int b = (int) std::llround (s / beat); return juce::String (b / rf.beatsPerBar + 1) + "." + juce::String (b % rf.beatsPerBar + 1); };
    sayWithUndo ("Punched in " + rf.layerName (track) + ", beats " + beatName (punch.from) + " to " + beatName (punch.to - (juce::int64) beat));
}

void MainComponent::stepRiff (int delta)
{
    const auto& riffs = st.project.riffs;
    if (riffs.empty()) return;
    int i = 0;
    for (int k = 0; k < (int) riffs.size(); ++k) if (riffs[(size_t) k].id == st.selRiff) i = k;
    i = (i + delta + (int) riffs.size()) % (int) riffs.size();
    selectRiff (riffs[(size_t) i].id);
}

void MainComponent::footAction (FootSwitch::Action a)
{
    using A = FootSwitch::Action;
    switch (a)
    {
        case A::record:   toggleRecord(); break;
        case A::playStop:
            if (engine.isPlaying() && engine.mode() == PlayMode::song && ! engine.isRecording()) toggleSongPause();
            else if (engine.isPlaying()) engine.stop();
            else if (st.playsSong()) toggleSongPause();
            else playRiff();
            break;
        case A::stop:     engine.stop(); break;
        case A::nextRiff: stepRiff (1); break;
        case A::prevRiff: stepRiff (-1); break;
        case A::armNext:
            if (st.riff().numLayers() > 0)
            {
                st.arm ((st.armed + 1) % st.riff().numLayers());
                refresh (R_EDITOR);
                showLayer (st.armed);
                toast.show ("Armed " + st.riff().layerName (st.armed));
            }
            break;
        case A::metronome: st.project.metronome = ! st.project.metronome; st.changed (R_TRANSPORT); break;
        case A::loopMute:  if (st.project.loopTakes) setLoopMute (! st.project.loopMuteTakes); break;
        case A::undo:      undo (false); break;
        case A::redo:      undo (true); break;
        case A::count: break;
    }
}

// ============================================================ 2.4.5: REFERENCE TRACK
bool MainComponent::referenceMatched() const { return st.props.getUserSettings()->getBoolValue ("referenceMatch", true); }

void MainComponent::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> ("Reference track: a finished song to compare yours with",
                                                   Folders::projects (st.props.getUserSettings()), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult().existsAsFile()) loadReference (fc.getResult().getFullPathName(), true);
                          });
}

void MainComponent::loadReference (const juce::String& path, bool turnOn)
{
    const int gen = ++refGen;
    engine.setReference (nullptr, 0);
    refLoaded = false; refLufs = 0;
    bRef.setToggleState (false, juce::dontSendNotification);
    if (path != st.project.referenceFile) { st.project.referenceFile = path; st.changed (0, false); }
    if (path.isEmpty()) return;
    if (! turnOn && path.replaceCharacter ('\\', '/').startsWith ("//"))
    {   // (a song being opened doesn't go looking on the network by itself)
        st.say ("This song's reference track is on a network folder. Right-click REF to load it");
        return;
    }
    const juce::File f (path);
    if (! f.existsAsFile())
    {
        st.say ("This song's reference track, " + f.getFileName() + ", isn't there any more. Right-click REF to load another");
        return;
    }
    if (turnOn) toast.show ("Loading the reference track " + f.getFileName() + "...");
    juce::Thread::launch ([sp = juce::Component::SafePointer<MainComponent> (this), f, gen, turnOn]
    {
        juce::String err;
        auto a = AudioImport::read (f, 0, 0, err);
        const double lufs = a != nullptr ? Loudness::integrated (a->audio, a->sampleRate) : 0.0;
        std::shared_ptr<const juce::AudioBuffer<float>> buf;
        if (a != nullptr) buf = std::make_shared<const juce::AudioBuffer<float>> (std::move (a->audio));
        const double rate = a != nullptr ? a->sampleRate : 0;
        juce::MessageManager::callAsync ([sp, f, gen, turnOn, err, lufs, buf, rate]
        {
            if (sp == nullptr || sp->refGen != gen) return;
            if (buf == nullptr) { sp->st.say ("Couldn't load the reference track " + f.getFileName() + ": " + err); return; }
            sp->engine.setReference (buf, rate);
            sp->refLoaded = true;
            sp->refLufs = std::isfinite (lufs) ? lufs : 0.0;
            sp->applyReferenceGain();
            if (turnOn)
            {
                sp->toast.show ("Reference track: " + f.getFileName() + " (" + Loudness::text (lufs) + "). Click REF to switch between it and your song");
                if (sp->referenceMatched()) sp->measureMixLoudness();
            }
        });
    });
}

void MainComponent::toggleReference()
{
    if (! refLoaded) { chooseReference(); return; }
    const bool on = ! engine.referenceOn();
    engine.setReferenceOn (on);
    bRef.setToggleState (on, juce::dontSendNotification);
    if (on && referenceMatched() && mixLufs == 0) measureMixLoudness();
    toast.show (on ? "Listening to the reference: " + juce::File (st.project.referenceFile).getFileName() + (engine.isPlaying() ? juce::String() : juce::String (" (press play)"))
                   : juce::String ("Listening to your song"));
}

void MainComponent::applyReferenceGain()
{
    float db = 0;
    if (referenceMatched() && refLufs != 0 && mixLufs != 0) db = (float) juce::jlimit (-30.0, 12.0, mixLufs - refLufs);
    engine.setReferenceGain (juce::Decibels::decibelsToGain (db));
}

// The song's loudness (its mix, rendered in the background), so the reference can be played as loud as it
void MainComponent::measureMixLoudness()
{
    auto proj = std::make_shared<Project> (st.project);
    auto segs = proj->songSegments();
    if (segs.empty()) segs = { st.selRiff };
    const int gen = refGen;
    juce::Thread::launch ([sp = juce::Component::SafePointer<MainComponent> (this), proj, segs, gen, eng = &engine]
    {
        juce::AudioBuffer<float> buf;
        const double sr = 48000;
        const bool ok = eng->renderSong (*proj, segs, -1, sr, buf);
        const double lufs = ok ? Loudness::integrated (buf, sr) : 0.0;
        juce::MessageManager::callAsync ([sp, gen, lufs]
        {
            if (sp == nullptr || sp->refGen != gen || ! std::isfinite (lufs) || lufs == 0) return;
            sp->mixLufs = lufs;
            sp->applyReferenceGain();
        });
    });
}

void MainComponent::showReferenceMenu()
{
    const auto file = juce::File (st.project.referenceFile);
    juce::PopupMenu m;
    m.addSectionHeader (TRANS ("REFERENCE TRACK"));
    if (refLoaded)
    {
        m.addItem (1, "Listen to it (A/B)", true, engine.referenceOn());
        m.addItem (2, "As loud as my song" + (mixLufs != 0 && refLufs != 0 ? juce::String ("  (it's ") + Loudness::text (refLufs) + ", the song " + Loudness::text (mixLufs) + ")" : juce::String()),
                   true, referenceMatched());
        m.addItem (3, "Measure my song again (after mixing)", referenceMatched());
        m.addSeparator();
    }
    m.addItem (4, refLoaded ? "Load another..." : "Load a reference track...");
    m.addItem (5, "Remove " + (file.getFileName().isNotEmpty() ? file.getFileName() : juce::String ("it")), st.project.referenceFile.isNotEmpty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bRef), [this] (int r)
    {
        if (r == 1) toggleReference();
        else if (r == 2)
        {
            st.props.getUserSettings()->setValue ("referenceMatch", ! referenceMatched());
            if (referenceMatched() && mixLufs == 0) measureMixLoudness();
            applyReferenceGain();
        }
        else if (r == 3) { mixLufs = 0; measureMixLoudness(); toast.show ("Measuring your song's loudness..."); }
        else if (r == 4) chooseReference();
        else if (r == 5) { engine.setReferenceOn (false); loadReference ({}, false); toast.show ("Reference track removed"); }
    });
}
