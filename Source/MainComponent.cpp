// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MainComponent.h"
#include "ToneBrowser.h"
#include "KitManager.h"
#include "PluginScanner.h"
#include "Drums.h"
#include "MicAccess.h"
#include "StartScreen.h"
#include "Encoders.h"
#include "TapTempoWindow.h"
#include <BinaryData.h>

static juce::String currentAppVersion();

// ================================================================ monitor button (guitar icon)
void MonitorButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (1);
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

static constexpr double kDefaultMasterGain = 0.5623;   // -5 dB: headroom for drums + click + guitar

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
    engine.setMasterGain ((float) props.getUserSettings()->getDoubleValue ("masterGain", kDefaultMasterGain));
    engine.setClickLevel ((float) props.getUserSettings()->getDoubleValue ("clickLevel", 0.5));

    recent.setMaxNumberOfItems (10);
    recent.restoreFromString (props.getUserSettings()->getValue ("recentProjects"));

    st.onDirty = [this] { updateTitle(); };
    st.refresh = [this] (int f) { refresh (f); };
    st.toast = [this] (const juce::String& m, const juce::String& a, std::function<void()> fn) { toast.show (m, a, std::move (fn)); };
    st.selectRiff = [this] (const juce::String& id) { selectRiff (id); };
    st.playSong = [this] (int b) { playSong (b); };
    st.showTab = [this] (const juce::String& n) { showTab (n); };

    engine.onTransportChanged = [this] { refresh (R_TRANSPORT); };
    engine.onPluginsChanged = [this] { refresh (R_PLUGINS); };
    engine.onTakeRecorded = [this] (juce::String riffId, int track, juce::String, juce::String old)
    {
        st.dirty = true; updateTitle();
        refresh (R_EDITOR | R_RIFFS);
        auto* r = st.project.findRiff (riffId);
        const auto msg = "Recorded " + st.project.tracks[(size_t) track].name + " on " + (r ? r->name : juce::String());
        if (old.isNotEmpty())
            toast.show (msg, "Undo", [this, riffId, track, old] { if (auto* rr = st.project.findRiff (riffId)) { rr->takes[(size_t) track] = old; st.changed (R_EDITOR | R_RIFFS); } });
        else toast.show (msg);
    };

    // ---------------- SONG section
    bRewind.setTooltip ("Back to the start of the song");
    bSongStop.setTooltip ("Stop (Esc)");
    bSongPlay.setTooltip ("Play the song arrangement");
    bForward.setTooltip ("Skip to the next block of the song");
    bRewind.onClick = [this] { if (engine.isPlaying() && engine.mode() == PlayMode::song) playSong (0); else { engine.stop(); timeline.setPlayhead (0); } };
    bSongStop.onClick = [this] { engine.stop(); };
    bSongPlay.onClick = [this] { if (engine.isPlaying() && engine.mode() == PlayMode::song) engine.stop(); else playSong (0); };
    bForward.onClick = [this] { const int b = currentBlock(); if (b + 1 < (int) st.project.song.size()) playSong (b + 1); };
    bNew.onClick = [this] { cmdNew(); };
    bOpen.onClick = [this] { cmdOpen(); };
    bSave.onClick = [this] { cmdSave (false); };
    bSaveAs.onClick = [this] { cmdSave (true); };
    bMix.onClick = [this] { cmdExport(); };
    bNew.setTooltip ("New project (Ctrl/Cmd+N)"); bOpen.setTooltip ("Open project (Ctrl/Cmd+O)"); bSave.setTooltip ("Save (Ctrl/Cmd+S)");
    bMix.setTooltip ("Render the song to WAV / FLAC / OGG, with optional stems (Ctrl/Cmd+E)");
    masterKnob = std::make_unique<Knob> ("Gain", 0.0, 1.6, 0.001, kDefaultMasterGain, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; });
    masterKnob->setValue (engine.getMasterGain());
    masterKnob->onChange = [this] (double v) { engine.setMasterGain ((float) v); st.props.getUserSettings()->setValue ("masterGain", v); };
    for (auto* c : std::initializer_list<juce::Component*> { &bRewind, &bSongStop, &bSongPlay, &bForward, &bNew, &bOpen, &bSave, &bSaveAs, &bMix,
                                                             &timeline, masterKnob.get(), &vuL, &vuR })
        addAndMakeVisible (c);

    // ---------------- RIFFS section
    bImport.onClick = [this] { cmdImport(); };
    bCreate.onClick = [this] { createRiff(); };
    bDelete.onClick = [this] { deleteRiff(); };
    bExportRiff.onClick = [this] { cmdShareRiff(); };
    bDuplicate.onClick = [this] { duplicateRiff(); };
    bImport.setTooltip ("Bring riffs (with their tracks) in from another project or a shared riff file");
    bExportRiff.setTooltip ("Save the selected riff as its own file to send to a bandmate");
    grid.onCreate = [this] { createRiff(); };
    gridScroll.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gridScroll.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    gridScroll.getProperties().set ("knob", "black");
    gridScroll.getProperties().set ("ticks", true);
    gridScroll.setTooltip ("Scroll the riff bank");
    gridScroll.onValueChange = [this] { grid.setRowOffset ((int) std::lround (gridScroll.getValue())); };
    for (auto* c : std::initializer_list<juce::Component*> { &bImport, &bCreate, &bDelete, &bExportRiff, &bDuplicate, &grid, &gridScroll }) addAndMakeVisible (c);

    // ---------------- RIFF RECORDER section
    rStop.setTooltip ("Stop (Esc)"); rPlay.setTooltip ("Loop the selected riff (Space)"); rRec.setTooltip ("Record the armed track (R)");
    rStop.onClick = [this] { engine.stop(); };
    rPlay.onClick = [this] { if (engine.isPlaying() && engine.mode() == PlayMode::loop) engine.stop(); else playRiff(); };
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
    tempo.setTooltip ("Tempo - drag, scroll, or double-click to type");
    tempo.onChange = [this] (double v) { setBpm ((int) v); };
    length.setTooltip ("Riff length in bars");
    length.onChange = [this] (double v) { st.riff().bars = (int) v; st.changed (R_EDITOR | R_RIFFS | R_SONG | R_DRUMS); };
    signature.setTooltip ("Beats per bar");
    signature.onChange = [this] (double v) { setMeter ((int) v); };
    for (auto* cb : { &leadIn, &armSel }) cb->getProperties().set ("lcd", true);
    leadIn.addItem ("NONE", 1); leadIn.addItem ("1 BAR COUNT-IN", 2);
    leadIn.onChange = [this] { st.project.countIn = leadIn.getSelectedId() == 2; st.changed (0, false); };
    armSel.onChange = [this] { st.armed = armSel.getSelectedId() - 1; refresh (R_EDITOR); };
    ledKey (tMetro, Theme::ok);
    tMetro.setClickingTogglesState (false);
    tMetro.onClick = [this] { st.project.metronome = ! st.project.metronome; st.changed (R_TRANSPORT); };
    tTap.onClick = [this] { showTapTempo(); };
    tTap.setTooltip ("Open the Tap Tempo window: tap along to set the tempo");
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
    tunerPanel = std::make_unique<TunerPanel> (st);
    setupPanel = std::make_unique<SetupPanel> (st);
    setupPanel->onCheckForUpdates = [this] { checkForUpdates (true); };
    bassPanel = std::make_unique<BassPanel> (st);
    bassPanel->onDeleteBass = [this] (const juce::String& id) { engine.releaseBass (id); };
    tabPanels = { &lanesView, drumPanel.get(), bassPanel.get(), ampPanel.get(), pluginPanel.get(), tunerPanel.get(), setupPanel.get() };
    const juce::StringArray tabNames { "LAYERS", "VIRTUAL DRUMMER", "VIRTUAL BASSIST", "AMP RACK", "PLUGINS", "TUNER", "SETTINGS" };
    for (int i = 0; i < tabNames.size(); ++i)
    {
        auto* b = tabButtons.add (new juce::TextButton (tabNames[i]));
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
    tabButtons[0]->setToggleState (true, juce::dontSendNotification);
    lanesView.setVisible (true);

    laneScroll.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    laneScroll.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    laneScroll.getProperties().set ("knob", "black");
    laneScroll.getProperties().set ("ticks", true);
    laneScroll.setRange (0, 1, 0.001);
    laneScroll.setTooltip ("Scroll the layers");
    laneScroll.onValueChange = [this]
    {
        const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
        lanesView.setViewPosition (0, (int) std::lround (laneScroll.getValue() * maxY));
    };
    bDeleteAll.setTooltip ("Clear every recorded track in this riff");
    bUnsoloAll.setTooltip ("Turn off solo on every layer, in every riff");
    bMixToAll.setTooltip ("Give every riff this riff's layer volumes, pans, mutes and solos (and its drum lane settings)");
    bMixToAll.onClick = [this]
    {
        const auto& src = st.riff();
        std::vector<std::pair<juce::String, Riff>> before;
        for (auto& r : st.project.riffs) before.push_back ({ r.id, r });
        for (auto& r : st.project.riffs)
        {
            if (r.id == src.id) continue;
            r.mix = src.mix; r.drumVolume = src.drumVolume; r.drumMute = src.drumMute; r.drumSolo = src.drumSolo;
        }
        st.changed (R_EDITOR);
        toast.show ("Copied the mix of " + src.name + " to every riff", "Undo", [this, before]
        {
            for (auto& [id, old] : before)
                if (auto* r = st.project.findRiff (id)) { r->mix = old.mix; r->drumVolume = old.drumVolume; r->drumMute = old.drumMute; r->drumSolo = old.drumSolo; }
            st.changed (R_EDITOR);
        });
    };
    bDeleteAll.onClick = [this]
    {
        auto& r = st.riff();
        if (r.numTakes() == 0) return;
        const auto old = r.takes; const auto id = r.id;
        for (auto& t : r.takes) t = {};
        st.changed (R_EDITOR | R_RIFFS);
        toast.show ("Cleared all layers in " + r.name, "Undo", [this, old, id] { if (auto* x = st.project.findRiff (id)) { x->takes = old; st.changed (R_EDITOR | R_RIFFS); } });
    };
    bUnsoloAll.onClick = [this]
    {   // every riff, so no solo stays hidden in another one
        for (auto& r : st.project.riffs) { for (auto& m : r.mix) m.solo = false; r.drumSolo = false; }
        st.changed (R_EDITOR);
    };
    for (auto* c : std::initializer_list<juce::Component*> { &rStop, &rPlay, &rRec, &riffName, &tempo, &length, &signature, &leadIn, &armSel,
                                                             &tMetro, &tTap, &notes, &progress, &laneScroll, &bDeleteAll, &bUnsoloAll, &bMixToAll })
        addAndMakeVisible (c);

    // ---------------- INPUT / MONITOR strip
    ledKey (bInput, Theme::ok);
    bInput.setTooltip ("Turn your guitar input on or off");
    bInput.onClick = [this] { toggleInput(); };
    inChannel.getProperties().set ("lcd", true);
    inChannel.setTooltip ("Which input your guitar is plugged into");
    inChannel.onChange = [this] { const int id = inChannel.getSelectedId(); if (id > 0 && id != 999) { engine.setInputChannel (id == 1000 ? -1 : id - 1); refresh (R_SETUP); } };
    bMonitor.setTooltip ("Monitor: hear your guitar through the amp and plugins");
    bMonitor.onClick = [this] { engine.setMonitor (bMonitor.getToggleState()); refresh (R_SETUP); };
    clickKnob = std::make_unique<Knob> ("Click", 0.0, 1.0, 0.01, 0.5, [] (double v) { return juce::String ((int) std::lround (v * 100)) + "%"; });
    clickKnob->setValue (engine.getClickLevel());
    clickKnob->onChange = [this] (double v) { engine.setClickLevel ((float) v); st.props.getUserSettings()->setValue ("clickLevel", v); };
    inGainKnob = std::make_unique<Knob> ("Gain", 0.0, 4.0, 0.05, 1.0, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; });
    inGainKnob->setValue (engine.getInputGain());
    inGainKnob->onChange = [this] (double v) { engine.setInputGain ((float) v); st.props.getUserSettings()->setValue ("inputGain", v); setupPanel->rebuild(); };
    themeSel.getProperties().set ("lcd", true);
    for (auto s : Theme::allStyles()) themeSel.addItem (Theme::nameOf (s), (int) s);
    themeSel.setSelectedId ((int) Theme::style, juce::dontSendNotification);
    themeSel.setTooltip ("Theme - same layout, different look");
    themeSel.onChange = [this] { applyTheme ((Theme::Style) themeSel.getSelectedId()); };
    addAndMakeVisible (themeSel);
    bPanels.setTooltip ("Panel style: solid, glass or frosted glass");
    bPanels.onClick = [this] { showPanelPicker(); };
    addAndMakeVisible (bPanels);
    glowToggle.setTooltip ("Glow: light up the riff bank, meters, monitor and input");
    glowToggle.onClick = [this] { setGlow (glowToggle.getToggleState(), Theme::glowLevel); };
    glowLevel.setTooltip ("Glow intensity, 1 (faint) to 10 (brightest) - drag, scroll or click the arrows");
    glowLevel.onChange = [this] (double v) { setGlow (Theme::glowOn, (int) v); };
    addAndMakeVisible (glowToggle);
    addAndMakeVisible (glowLevel);
    {
        auto* us = st.props.getUserSettings();
        setGlow (us->getBoolValue ("glowOn", true), us->getIntValue ("glowLevel", 5), false);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &bInput, &inChannel, &inMeter, &bMonitor, clickKnob.get(), inGainKnob.get(), &levels })
        addAndMakeVisible (c);

    // The animated background repaints the window every frame; cache the bigger panels as
    // images so they are only redrawn when they change themselves.
    for (auto* c : std::initializer_list<juce::Component*> { &timeline, &grid, &lanes, &progress, &notes, drumPanel.get(), bassPanel.get(), ampPanel.get(),
                                                             pluginPanel.get(), tunerPanel.get(), setupPanel.get(), masterKnob.get(), clickKnob.get(),
                                                             inGainKnob.get(), &gridScroll, &laneScroll })
        c->setBufferedToImage (true);
    refreshAmbient();
    addChildComponent (toast);
    setWantsKeyboardFocus (true);
    applyRefresh (R_ALL);
    setSize (1440, 900);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    KitLibrary::get().removeChangeListener (&kitWatcher);
    if (auto* w = kitWindow.getComponent()) delete w;
    engine.onKitMessage = nullptr;
    engine.onTransportChanged = nullptr; engine.onPluginsChanged = nullptr; engine.onTakeRecorded = nullptr;
    engine.stop();
    pluginPanel->closeAllEditors();
    for (auto* p : tabPanels) removeChildComponent (p);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

juce::File MainComponent::projectsFolder() const
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RiffForge");
    d.createDirectory();
    return d;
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
    if (f & R_RIFFS) f |= R_AMP;             // the effects panel edits the shown riff's settings directly
    if (f & R_TRANSPORT)
    {
        const bool playing = engine.isPlaying(), rec = engine.isRecording();
        const bool song = playing && ! rec && engine.mode() == PlayMode::song;
        const bool loop = playing && ! rec && engine.mode() == PlayMode::loop;
        bSongPlay.setToggleState (song, juce::dontSendNotification);
        bSongStop.setToggleState (! playing, juce::dontSendNotification);
        rPlay.setToggleState (loop, juce::dontSendNotification);
        rStop.setToggleState (! playing, juce::dontSendNotification);
        rRec.setToggleState (rec, juce::dontSendNotification);
        tMetro.setToggleState (p.metronome, juce::dontSendNotification);
        tempo.setValue (st.riff().bpm);
        signature.setValue (st.riff().beatsPerBar);
        leadIn.setSelectedId (p.countIn ? 2 : 1, juce::dontSendNotification);
        bInput.setToggleState (engine.isInputEnabled(), juce::dontSendNotification);
        bMonitor.setToggleState (engine.getMonitor(), juce::dontSendNotification);
    }
    if (f & (R_RIFFS | R_SONG))
    {
        gridScroll.setRange (0, juce::jmax (1, grid.maxRowOffset()), 1);
        gridScroll.setEnabled (grid.maxRowOffset() > 0);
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
        st.armed = juce::jlimit (0, p.numTracks() - 1, st.armed);
        for (int i = 0; i < p.numTracks(); ++i) armSel.addItem (juce::String (i + 1) + "  " + p.tracks[(size_t) i].name.toUpperCase(), i + 1);
        armSel.setSelectedId (st.armed + 1, juce::dontSendNotification);
        const int before = lanes.getNumLayers();
        lanes.rebuild();
        sizeLanes();
        if (p.numTracks() > before && before > 0) laneScroll.setValue (1.0);   // show the new layer (and the add button)
        progress.repaint();
        grid.repaint();
    }
    if (f & R_AMP) ampPanel->rebuild();
    if (f & R_DRUMS) drumPanel->rebuild();
    if (f & (R_DRUMS | R_EDITOR | R_RIFFS)) bassPanel->rebuild();
    if (f & R_PLUGINS) pluginPanel->rebuild();
    if (f & R_SETUP)
    {
        setupPanel->rebuild();
        inChannel.clear (juce::dontSendNotification);
        auto names = engine.activeInputNames();
        for (int i = 0; i < names.size(); ++i) inChannel.addItem (names[i].toUpperCase(), i + 1);
        if (names.size() > 1) inChannel.addItem ("MIX 1+2", 1000);
        if (names.isEmpty()) inChannel.addItem ("NO INPUT", 999);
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
void MainComponent::resized()
{
    engravings.clear();
    ambient.setSize (getWidth(), getHeight());
    auto r = getLocalBounds().reduced (6);
    const int labelW = 24;

    // ---- SONG
    songArea = r.removeFromTop (150);
    rail1 = r.removeFromTop (12);
    ioArea = r.removeFromBottom (70);
    riffsArea = r.removeFromTop (104);
    rail2 = r.removeFromTop (12);
    recArea = r;

    {
        auto a = songArea;
        songLabel = a.removeFromLeft (labelW);
        a.reduce (10, 10);
        brandBox = a.removeFromRight (344);
        {
            auto row = brandBox.removeFromBottom (24).reduced (8, 0);
            auto lvl = row.removeFromRight (52);
            row.removeFromRight (4);
            auto tog = row.removeFromRight (30);
            row.removeFromRight (10);
            auto pan = row.removeFromRight (88);
            row.removeFromRight (8);
            themeSel.setBounds (row);
            bPanels.setBounds (pan);
            glowToggle.setBounds (tog);
            glowLevel.setBounds (lvl);
            engraving (row.translated (0, -16).withHeight (14), "THEME", 10.0f, true);
            engraving (pan.translated (0, -16).withHeight (14), "PANELS", 10.0f, true);
            engraving (tog.getUnion (lvl).translated (0, -16).withHeight (14), "GLOW", 10.0f, true);
        }
        brandBox.removeFromBottom (14);
        auto meters = a.removeFromRight (236);
        auto knobArea = a.removeFromRight (90);
        masterKnob->setBounds (knobArea.withSizeKeepingCentre (76, 100));
        engraving (meters.withHeight (16), "MASTER", 12.0f, true, juce::Justification::centred);
        auto vu = meters.withTrimmedTop (18).reduced (4, 0);
        vuL.setBounds (vu.removeFromLeft (vu.getWidth() / 2).reduced (3, 4));
        vuR.setBounds (vu.reduced (3, 4));
        a.removeFromRight (10);
        transportBox = a.removeFromLeft (220).withTrimmedTop (34).withTrimmedBottom (4);
        auto tb = transportBox.reduced (10, 8);
        const int bw = tb.getWidth() / 4;
        for (auto* b : std::initializer_list<juce::Component*> { &bRewind, &bSongStop, &bSongPlay, &bForward })
            b->setBounds (tb.removeFromLeft (bw).withSizeKeepingCentre (juce::jmin (bw, tb.getHeight()), juce::jmin (bw, tb.getHeight())));
        a.removeFromLeft (12);
        fileBox = a.removeFromTop (30);
        auto fb = fileBox.reduced (6, 4);
        for (auto* b : { &bNew, &bOpen, &bSave, &bSaveAs, &bMix })
        { b->setBounds (fb.removeFromLeft (b == &bSaveAs || b == &bMix ? 88 : 60)); fb.removeFromLeft (6); }
        a.removeFromTop (8);
        timelineBox = a;
        timeline.setBounds (timelineBox.reduced (5));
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
        bDuplicate.setBounds (row2.removeFromLeft (kw + 30));
        auto knob = a.removeFromRight (84);
        gridScroll.setBounds (knob.withSizeKeepingCentre (72, 72));
        engraving (knob.removeFromBottom (12).translated (0, 4), "SCROLL", 9.0f, false, juce::Justification::centred);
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
        leftPanelA = left.removeFromTop (100);
        {
            auto pa = leftPanelA.reduced (10, 8);
            for (auto [lc, label] : { std::pair<LcdNumber*, const char*> { &tempo, "TEMPO (BPM)" }, { &length, "LENGTH (BARS)" }, { &signature, "SIGNATURE" } })
            {
                auto row = pa.removeFromTop (26);
                engraving (row.removeFromLeft (108), label, 12.0f, true);
                lc->setBounds (row.reduced (0, 2));
                pa.removeFromTop (2);
            }
        }
        left.removeFromTop (8);
        leftPanelB = left.removeFromTop (150);
        {
            auto pb = leftPanelB.reduced (10, 8);
            auto row = pb.removeFromTop (24);
            engraving (row.removeFromLeft (64), "LEAD IN", 12.0f, true);
            leadIn.setBounds (row);
            pb.removeFromTop (6);
            row = pb.removeFromTop (24);
            engraving (row.removeFromLeft (64), "ARM", 12.0f, true);
            armSel.setBounds (row);
            pb.removeFromTop (8);
            tMetro.setBounds (pb.removeFromTop (26));
            pb.removeFromTop (8);
            tTap.setBounds (pb.removeFromTop (26));
        }
        left.removeFromTop (8);
        notesBox = left;
        notes.setBounds (notesBox.reduced (10).withTrimmedTop (18));

        auto right = a.removeFromRight (110);
        a.removeFromLeft (12); a.removeFromRight (10);
        progressBox = a.removeFromTop (44);
        progress.setBounds (progressBox.reduced (4));
        a.removeFromTop (8);
        auto tabsRow = a.removeFromTop (30);
        // each tab as wide as its label (+ room for the status light), shrunk evenly if space is short
        std::vector<int> widths;
        int total = 0;
        for (auto* b : tabButtons)
        {
            const int w = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)), b->getButtonText()) + 52;
            widths.push_back (juce::jmax (110, w)); total += widths.back();
        }
        const int avail = tabsRow.getWidth() - 6 * (tabButtons.size() - 1);
        const float squeeze = total > avail ? (float) avail / (float) total : 1.0f;
        for (int i = 0; i < tabButtons.size(); ++i) { tabButtons[i]->setBounds (tabsRow.removeFromLeft ((int) ((float) widths[(size_t) i] * squeeze))); tabsRow.removeFromLeft (6); }
        a.removeFromTop (8);
        contentBox = a;
        for (auto* p : tabPanels) p->setBounds (contentBox.reduced (6));
        sizeLanes();

        auto k = right.removeFromTop (130).withTrimmedTop (44);
        laneScroll.setBounds (k.withSizeKeepingCentre (76, 76));
        engraving (k.removeFromBottom (12).translated (0, 6), "SCROLL", 9.0f, false, juce::Justification::centred);
        right.removeFromTop (24);
        bDeleteAll.setBounds (right.removeFromTop (26).reduced (6, 0)); right.removeFromTop (8);
        bUnsoloAll.setBounds (right.removeFromTop (26).reduced (6, 0)); right.removeFromTop (8);
        bMixToAll.setBounds (right.removeFromTop (26).reduced (6, 0));
    }
    // ---- INPUT / MONITOR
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
        engraving (lv.removeFromLeft (56), "LEVELS", 12.0f, true);
        levels.setBounds (lv.withSizeKeepingCentre (lv.getWidth(), 26));
    }
    if (toast.isVisible()) toast.setCentrePosition (getWidth() / 2, getHeight() - 110);
}

void MainComponent::paint (juce::Graphics& g)
{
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
    auto section = [&] (juce::Rectangle<int> r, Skin::Texture& tex, juce::Colour hi, juce::Colour lo, juce::uint32 seed)
    {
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

    paintGlow (g);

    // recessed bays
    Skin::bezel (g, transportBox.toFloat(), 10, juce::Colour (0xff17181d));
    Skin::bezel (g, fileBox.toFloat(), 6, juce::Colour (0xff17181d));
    Skin::bezel (g, timelineBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, gridBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, progressBox.toFloat(), 6, juce::Colour (0xff07080c));
    Skin::bezel (g, contentBox.toFloat(), 8, Theme::panel);
    for (auto box : { leftPanelA, leftPanelB })
    {
        if (! Theme::glassy()) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (box.toFloat().translated (0, 1.5f), 8); }
        g.setGradientFill (juce::ColourGradient (Theme::sidePanelHi, 0, (float) box.getY(), Theme::sidePanelLo, 0, (float) box.getBottom(), false));
        g.fillRoundedRectangle (box.toFloat(), Theme::modern() ? 10.0f : 8.0f);
        g.setColour (Theme::sidePanelLine); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), Theme::modern() ? 10.0f : 8.0f, 1);
    }
    {
        auto nb = notesBox.toFloat();
        if (! Theme::glassy()) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (nb.translated (0, 1.5f), 8); }
        g.setColour (Theme::modern() ? Theme::panel : juce::Colour (0xff1a1d2e)); g.fillRoundedRectangle (nb, Theme::modern() ? 10.0f : 8.0f);
        if (Theme::modern()) { g.setColour (Theme::line); g.drawRoundedRectangle (nb.reduced (0.5f), 10, 1); }
        Skin::engrave (g, "RIFF NOTES", notesBox.reduced (12, 6).withHeight (14), juce::Justification::centredLeft, 12.0f, Theme::text);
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
        auto b = brandBox.toFloat();
        g.drawImage (appIcon(), juce::Rectangle<float> (b.getX() - 4, b.getCentreY() - 28, 48, 48), juce::RectanglePlacement::centred);
        g.setColour (Theme::modern() ? Theme::text : juce::Colour (0xfff2ede2));
        g.setFont (juce::FontOptions (30.0f, juce::Font::bold | juce::Font::italic));
        g.drawText ("RiffForge", b.withTrimmedLeft (46).withHeight (40).translated (0, b.getHeight() / 2 - 30), juce::Justification::centredLeft);
        g.setColour (Theme::modern() ? Theme::accent : Theme::lcd);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.3f));
        g.drawText ("RIFF RECORDER", b.withTrimmedLeft (48).withHeight (16).translated (0, b.getHeight() / 2 + 8), juce::Justification::centredLeft);
    }
    for (auto& e : engravings)
        Skin::engrave (g, e.text, e.r, e.just, e.size, e.light ? Theme::text : Theme::ink);
}

// ================================================================ glow + tab lights
void MainComponent::paintGlow (juce::Graphics& g)
{
    if (Theme::glow() <= 0) return;
    const auto warm = Theme::modern() ? Theme::accent : juce::Colour (0xffff9d00);
    // riff bank: a steady glow, a little stronger while something plays
    Skin::glow (g, gridBox.toFloat(), warm, (engine.isPlaying() ? 0.9f : 0.65f) * (Theme::modern() ? 1.0f : 1.4f), 6.0f);
    // master VU meters breathe with the signal
    for (auto* vu : { &vuL, &vuR })
    {
        auto b = vu->getBounds().toFloat().reduced (1);
        Skin::glow (g, b, Theme::modern() ? Theme::accent : juce::Colour (0xffffd36a), 0.3f + 0.7f * vu->level(), b.getHeight() * 0.5f);
    }
    // input: key and meter light up while the input is on
    if (engine.isInputEnabled())
    {
        Skin::glow (g, bInput.getBounds().toFloat(), Theme::ok, 0.8f, 4.0f);
        Skin::glow (g, inMeter.getBounds().toFloat(), inMeter.levelColour(), 0.25f + 0.75f * inMeter.level(), 4.0f);
    }
    if (bMonitor.getToggleState()) Skin::glow (g, bMonitor.getBounds().toFloat().reduced (1), Theme::ok, 0.9f, 6.0f);
    Skin::glow (g, levels.getBounds().toFloat(), levels.levelColour(), 0.15f + 0.85f * levels.level(), 4.0f);
}

void MainComponent::repaintGlowAreas()
{
    if (Theme::glow() <= 0) return;
    const int m = Theme::glowReach() + 2;
    for (auto* c : std::initializer_list<juce::Component*> { &vuL, &vuR, &inMeter, &levels, &bInput, &bMonitor })
        repaint (c->getBounds().expanded (m));
    repaint (gridBox.expanded (m));
}

void MainComponent::setGlow (bool on, int level, bool save)
{
    Theme::glowOn = on;
    Theme::glowLevel = juce::jlimit (1, 10, level);
    glowToggle.setToggleState (on, juce::dontSendNotification);
    glowLevel.setValue (Theme::glowLevel);
    glowLevel.setAlpha (on ? 1.0f : 0.45f);
    if (save)
    {
        st.props.getUserSettings()->setValue ("glowOn", on);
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

void MainComponent::timerCallback()
{
    inMeter.push (engine.takeInputPeak());
    const float l = engine.takeOutputPeakL(), r = engine.takeOutputPeakR();
    engine.takeOutputPeak();
    vuL.push (l); vuR.push (r);
    levels.push (l, 0); levels.push (r, 1);
    repaintGlowAreas();
    updateTabLights();
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = lastFrameMs > 0 ? (float) ((now - lastFrameMs) / 1000.0) : 1.0f / 30.0f;
        lastFrameMs = now;
        auto* peer = getPeer();
        if (ambient.isAnimated() && isShowing() && ! (peer != nullptr && peer->isMinimised()))
        {
            ambient.step (dt);
            repaint();
        }
    }

    const auto pos = engine.getPosition();
    if (! pos.playing)
    {
        progress.set (-1, false, false);
        lanes.setPlayhead (-1, false);
        grid.setLive ({});
        drumPanel->setPlayStep (-1);
        bassPanel->setPlayStep (-1);
        timeline.setPlayhead (-1);
        return;
    }
    if (pos.countIn) { progress.set (0, true, true); return; }
    const bool here = pos.riffId == st.selRiff && pos.riffId.isNotEmpty();
    progress.set (here ? pos.progress : -1, engine.isRecording(), false);
    lanes.setPlayhead (here ? pos.progress : -1, engine.isRecording());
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
        timeline.setPlayhead (t + pos.seconds);
    }
    else timeline.setPlayhead (-1);
}

// ================================================================ transport actions
void MainComponent::playRiff()
{
    st.mode = PlayMode::loop;
    engine.play (PlayMode::loop, st.selRiff);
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
    if (engine.isRecording()) { engine.stop(); return; }
    if (! engine.isInputEnabled()) toggleInput();
    if (! engine.isInputEnabled()) return;
    juce::String err;
    st.mode = PlayMode::loop;
    if (! engine.record (st.armed, st.selRiff, err)) st.say (err);
}

juce::Image MainComponent::appIcon()
{
    return juce::ImageCache::getFromMemory (BinaryData::icon_png, BinaryData::icon_pngSize);
}

void MainComponent::addRecent (const juce::File& f)
{
    recent.addFile (f);
    saveRecent();
}

void MainComponent::saveRecent()
{
    st.props.getUserSettings()->setValue ("recentProjects", recent.toString());
    st.props.saveIfNeeded();
}

void MainComponent::showStartWindow()
{
    if (startWindow != nullptr) return;
    auto* screen = new StartScreen (recent.getAllFilenames(), appIcon());
    auto finish = [this] (std::function<void()> then)
    {
        if (auto* w = startWindow.getComponent()) w->exitModalState (0);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), then]
        {
            if (sp) { if (then) then(); sp->grabKeyboardFocus(); }
        });
    };
    screen->onNew = [finish] { finish ({}); };   // a fresh project is already loaded
    screen->onBrowse = [this, finish] { finish ([this] { cmdOpen(); }); };
    screen->onOpenRecent = [this, finish] (const juce::File& f) { finish ([this, f] { openFile (f); }); };
    screen->onRemoveRecent = [this] (const juce::File& f) { recent.removeFile (f); saveRecent(); };
    screen->currentVersion = currentAppVersion();
    screen->onUpdateButton = [this]
    {
        if (updateCheckState == (int) StartScreen::UpdateState::available && latestRelease != nullptr) showUpdateWindow (latestRelease.get());
        else startUpdateCheck (true);
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (screen);
    o.dialogTitle = "Welcome to RiffForge";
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
        r.bpm = cur->bpm; r.beatsPerBar = cur->beatsPerBar; r.bars = cur->bars;
        r.drums = defaultDrums (r.beatsPerBar);
    }
    st.project.riffs.push_back (r);
    st.changed (R_RIFFS | R_SONG);
    selectRiff (r.id);
}

void MainComponent::duplicateRiff()
{
    auto copy = st.riff();
    copy.id = newId(); copy.name += " copy";
    auto it = std::find_if (st.project.riffs.begin(), st.project.riffs.end(), [this] (auto& r) { return r.id == st.selRiff; });
    st.project.riffs.insert (it + 1, copy);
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
        rs.erase (it);
        auto& song = st.project.song;
        song.erase (std::remove_if (song.begin(), song.end(), [&] (auto& b) { return b.riffId == id; }), song.end());
        st.changed (R_RIFFS | R_SONG);
        selectRiff (rs[idx > 0 ? idx - 1 : 0].id);
    };
    if (st.riff().numTakes() == 0) { doDelete(); return; }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete riff",
                                  "Delete \"" + st.riff().name + "\" and its recorded tracks?", "Delete", "Cancel", this),
                                  [doDelete] (int r) { if (r == 1) doDelete(); });
}

void MainComponent::setBpm (int v)
{
    v = juce::jlimit (40, 300, v);
    auto& r = st.riff();
    if (v == r.bpm) return;
    r.bpm = v;
    st.project.bpm = v;   // new riffs start from the last tempo used
    st.changed (R_TRANSPORT | R_EDITOR | R_SONG | R_DRUMS | R_RIFFS);
    // Only this riff changes; warn only if it already has recordings that won't follow.
    if (r.numTakes() > 0) st.say ("Heads up: " + r.name + "'s recorded takes don't stretch to the new tempo");
}

void MainComponent::setMeter (int n)
{
    auto& r = st.riff();
    if (n < 2 || n == r.beatsPerBar) return;
    r.beatsPerBar = n;
    st.project.beatsPerBar = n;   // new riffs start from the last time signature used
    resizePattern (r.drums, n * 4);
    st.changed (R_EDITOR | R_SONG | R_DRUMS | R_TRANSPORT | R_RIFFS);
    if (r.numTakes() > 0) st.say ("Heads up: " + r.name + " is now a different length; its recorded takes don't stretch");
}

void MainComponent::applyTheme (Theme::Style s, bool save)
{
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
    Theme::apply (s);
    refreshAmbient();
    look.refresh();
    if (save) { st.props.getUserSettings()->setValue ("theme", (int) s); st.props.saveIfNeeded(); }
    riffName.setColour (juce::TextEditor::textColourId, Theme::lcdText);
    notes.setColour (juce::TextEditor::textColourId, Theme::notesText);
    notes.setTextToShowWhenEmpty ("Enter notes here", Theme::notesText.withAlpha (0.45f));
    themeSel.setSelectedId ((int) s, juce::dontSendNotification);
    if (auto* w = getTopLevelComponent()) if (auto* dw = dynamic_cast<juce::DocumentWindow*> (w)) dw->setBackgroundColour (Theme::bg);
    sendLookAndFeelChange();
    applyRefresh (R_ALL);
    resized();
    repaint();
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
                    : Theme::glassy() ? Ambient::Kind::backdrop : Ambient::Kind::none;
    ambient.setKind (kind, c);
    ambient.setSize (getWidth(), getHeight());
    const char* names[] = { "SOLID", "GLASS", "FROSTED" };
    bPanels.setButtonText (Theme::modern() ? names[(int) Theme::panelStyle] : "SOLID");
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
    juce::CallOutBox::launchAsynchronously (std::move (picker), bPanels.getScreenBounds(), nullptr);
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
    m.addSectionHeader ("Play the Virtual Drummer through...");
    juce::KnownPluginList::addToMenu (m, *instruments, juce::KnownPluginList::sortByManufacturer);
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
        engine.setDrumPlugin (desc, {}, [this, desc] (juce::String err)
        {
            if (err.isNotEmpty()) { st.say (err); return; }
            st.project.drumKit = Kits::pluginKit;
            if (auto xml = desc.createXml()) st.project.drumPlugin = { xml->toString (juce::XmlElement::TextFormat().singleLine()), desc.name, {}, false };
            st.changed (R_DRUMS);
            st.say ("The Virtual Drummer now plays " + desc.name + ". Load a kit in its window.");
            if (auto* p = engine.getDrumPlugin()) pluginPanel->openProcessorEditor (p);
        });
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
    panel->onUse = [this, close] (int bpmValue)
    {
        close();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), bpmValue]
        {
            if (! sp) return;
            const int before = sp->st.riff().bpm;
            sp->setBpm (bpmValue);
            if (sp->st.riff().bpm != before) sp->st.say ("Tempo set to " + juce::String (bpmValue) + " BPM (was " + juce::String (before) + ")");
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

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (mods.isCommandDown())
    {
        const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() ? k.getTextCharacter() : (juce::juce_wchar) k.getKeyCode());
        if (c == 's') { cmdSave (mods.isShiftDown()); return true; }
        if (c == 'o') { cmdOpen(); return true; }
        if (c == 'n') { cmdNew(); return true; }
        if (c == 'e') { cmdExport(); return true; }
        return false;
    }
    if (k == juce::KeyPress::spaceKey)
    {
        if (engine.isPlaying()) engine.stop();
        else if (st.mode == PlayMode::song) playSong (0);
        else playRiff();
        return true;
    }
    if (k == juce::KeyPress::escapeKey) { engine.stop(); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && currentTab == 0) { st.deleteLayer (st.armed); return true; }
    const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (ch == 'r') { toggleRecord(); return true; }
    if (ch == 'm') { st.project.metronome = ! st.project.metronome; st.changed (R_TRANSPORT); return true; }
    if (ch >= '1' && ch <= '9' && (int) (ch - '1') < st.project.numTracks()) { st.armed = (int) (ch - '1'); refresh (R_EDITOR); return true; }
    return false;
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

void MainComponent::loadProject (Project&& p, const juce::File& f)
{
    engine.stop();
    pluginPanel->closeAllEditors();
    st.project = std::move (p);
    st.file = f;
    st.selRiff = st.project.riffs.front().id;
    st.armed = 0;
    engine.setProject (&st.project);
    engine.restorePlugins ([this] (juce::StringArray missing)
    {
        if (! missing.isEmpty()) toast.show ("Missing plugins on this computer: " + missing.joinIntoString (", "));
        refresh (R_PLUGINS);
    });
    st.dirty = false;
    applyRefresh (R_ALL);
    updateTitle();
    warnAboutMissingTones();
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

void MainComponent::useTone (const ToneInfo& t, const juce::String& slot)
{
    auto& R = st.riff().rack;
    if (slot == "cab") { R.cab.on = true; R.cab.source = "ir"; R.cab.ir = t.id; R.cab.irName = t.name; }
    else { R.amp.on = true; R.amp.source = "nam"; R.amp.nam = t.id; R.amp.namName = t.name; }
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
    Project p; juce::String err;
    if (loadProjectFile (p, f, err)) { loadProject (std::move (p), f.hasFileExtension ("riffforge") ? f : juce::File()); addRecent (f); st.say ("Opened " + st.project.name); }
    else st.say ("Couldn't open " + f.getFileName() + ": " + err);
}

void MainComponent::cmdNew()
{
    confirmDiscard ([this] { loadProject (Project::createDefault(), {}); });
}

void MainComponent::cmdOpen()
{
    confirmDiscard ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a RiffForge project", projectsFolder(), "*.riffforge");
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
    if (saveProjectFile (st.project, f, err)) { st.file = f; st.dirty = false; updateTitle(); addRecent (f); st.say ("Saved " + f.getFileName()); }
    else st.say ("Couldn't save: " + err);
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
    chooser = std::make_unique<juce::FileChooser> ("Import riffs from a project", projectsFolder(), "*.riffforge");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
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
    juce::ToggleButton addSong { "Add them to the end of the song" };
};

struct StemsToggle : juce::Component
{
    StemsToggle() { addAndMakeVisible (t); t.setColour (juce::ToggleButton::textColourId, Theme::text); setSize (380, 30); }
    void resized() override { t.setBounds (getLocalBounds()); }
    juce::ToggleButton t { "Also export stems (one file per track + drums)" };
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
        for (int i = 0; i < list->boxes.size(); ++i)
        {
            if (! list->boxes[i]->getToggleState()) continue;
            auto* from = src->findRiff (list->ids[i]);
            if (! from) continue;
            Riff r = *from;
            r.id = newId();
            for (auto& t : r.takes)
            {
                if (t.isEmpty()) continue;
                auto it = src->takes.find (t);
                if (it == src->takes.end()) { t = {}; continue; }
                const auto nid = newId();
                st.project.takes[nid] = it->second;
                t = nid;
            }
            if (st.project.findRiff (r.id) == nullptr && std::any_of (st.project.riffs.begin(), st.project.riffs.end(), [&] (auto& x) { return x.name == r.name; }))
                r.name += " (" + src->name + ")";
            st.project.riffs.push_back (r);
            if (list->addSong.getToggleState()) st.project.song.push_back ({ r.id, 1 });
            ++n;
        }
        dialogContent.reset();
        if (n == 0) return;
        st.project.normalise();          // the other song may have had a different number of layers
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
    if (st.project.song.empty()) aw->getComboBoxComponent ("what")->setSelectedItemIndex (1);
    aw->addCustomComponent (stems);
    aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, stems] (int result)
    {
        const int what = aw->getComboBoxComponent ("what")->getSelectedItemIndex();
        const int fmt = aw->getComboBoxComponent ("fmt")->getSelectedItemIndex();
        const bool wantStems = stems->t.getToggleState();
        dialogContent.reset();
        if (result != 1) return;
        if (what == 0 && st.project.song.empty()) { st.say ("The song is empty - add riffs to it or export the selected riff"); return; }
        st.props.getUserSettings()->setValue ("exportFormatIndex", fmt);
        const juce::String ext = Export::formats()[(size_t) juce::jlimit (0, (int) Export::formats().size() - 1, fmt)].ext;
        const auto base = juce::File::createLegalFileName (what == 0 ? st.project.name : st.project.name + " - " + st.riff().name);
        chooser = std::make_unique<juce::FileChooser> ("Export audio", projectsFolder().getChildFile (base + ext), "*" + ext);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, what, fmt, wantStems, ext] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != juce::File()) runExport (f.withFileExtension (ext), what, fmt, wantStems);
                              });
    }), true);
}

void MainComponent::runExport (const juce::File& target, int what, int fmt, bool stems)
{
    auto proj = std::make_shared<Project> (st.project);
    const auto segs = what == 0 ? proj->songSegments() : std::vector<juce::String> { st.selRiff };
    exporting = true;
    toast.show ("Rendering...");
    const auto info = Export::formats()[(size_t) juce::jlimit (0, (int) Export::formats().size() - 1, fmt)];
    auto* eng = &engine;
    juce::Thread::launch ([proj, segs, target, info, stems, eng, sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        auto renderOffline = [eng] (const Project& p, const std::vector<juce::String>& sg, int only, double rate, juce::AudioBuffer<float>& out)
        { return eng->renderSong (p, sg, only, rate, out); };    // plays the drum plugin too, if the song uses one
        const double sr = info.sampleRate;
        int files = 0; bool ok = true;
        juce::String error;
        auto writeAudioFile = [&] (const juce::AudioBuffer<float>& b, double rate, const juce::File& f, int) { return Export::write (b, rate, f, info.format, error); };
        juce::AudioBuffer<float> buf;
        if (renderOffline (*proj, segs, -1, sr, buf)) { ok &= writeAudioFile (buf, sr, target, 0); ++files; }
        if (stems && ok)
        {
            const auto base = target.getFileNameWithoutExtension();
            const auto ext = target.getFileExtension();
            std::set<int> used;
            for (auto& id : segs) if (auto* r = proj->findRiff (id)) for (int i = 0; i < (int) r->takes.size(); ++i) if (r->takes[(size_t) i].isNotEmpty()) used.insert (i);
            for (int i : used)
                if (renderOffline (*proj, segs, i, sr, buf))
                {
                    auto f = target.getSiblingFile (base + " - " + juce::String (i + 1).paddedLeft ('0', 2) + " "
                                                    + juce::File::createLegalFileName (proj->tracks[(size_t) i].name) + ext);
                    ok &= writeAudioFile (buf, sr, f, 0); ++files;
                }
            if (std::any_of (segs.begin(), segs.end(), [&] (auto& id) { auto* r = proj->findRiff (id); return r && r->drums.enabled; })
                && renderOffline (*proj, segs, -2, sr, buf))
            { ok &= writeAudioFile (buf, sr, target.getSiblingFile (base + " - Drums" + ext), 0); ++files; }
        }
        juce::MessageManager::callAsync ([sp, ok, files, target, error]
        {
            if (! sp) return;
            sp->exporting = false;
            if (ok) sp->toast.show ("Exported " + juce::String (files) + (files == 1 ? " file" : " files"), "Show", [target] { target.revealToUser(); });
            else sp->toast.show ("Export failed: " + (error.isNotEmpty() ? error : juce::String ("check the folder is writable")));
        });
    });
}

// The layer list grows with the number of layers; it used to be sized only when the window was,
// so layers past the ones that fit (and the add button) were drawn out of reach.
void MainComponent::sizeLanes()
{
    lanes.setSize (lanesView.getWidth() - lanesView.getScrollBarThickness(), lanes.preferredHeight());
    const int maxY = juce::jmax (0, lanes.getHeight() - lanesView.getHeight());
    lanesView.setViewPosition (0, (int) std::lround (laneScroll.getValue() * maxY));
}
