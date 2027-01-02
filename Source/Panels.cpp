// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Folders.h"
#include "Language.h"
#include "Recovery.h"
#include "SongMidi.h"
#include "DrumsFromAudio.h"
#include "AudioImport.h"
#include "GroovePacks.h"
#include "InstantDrummer.h"
#include "Hydrogen.h"
#include "GuitarPro.h"
#include "Panels.h"
#include "VstFormat.h"
#include "PluginScanner.h"
#include "LayerIcons.h"
#include "Diagnostics.h"
#include "AiDrummerBox.h"
#include "KitLibrary.h"
#include "Drums.h"
#include "ToneLibrary.h"
#include "DrumRoom.h"
#include "ToneBrowser.h"
#include "RigView.h"

static void styleHeading (juce::Label& l, const juce::String& t)
{
    l.setText (t.toUpperCase(), juce::dontSendNotification);
    l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, Theme::muted);
}
static void small (juce::TextButton& b, bool ghost = true) { b.getProperties().set ("ghost", ghost); }

static juce::String pluginFormats()
{
   #if JUCE_MAC
    return "VST3 / Audio Unit";
   #else
    return VstFormat::isAvailable() ? "VST3 / Legacy VST" : "VST3";
   #endif
}

static juce::String latencyTip()
{
   #if JUCE_WINDOWS
    return "Tip: for the lowest latency pick your interface's ASIO driver, or \"Windows Audio (Exclusive Mode)\", and a buffer of 64-256 samples.";
   #else
    return "Tip: a buffer size of 64-256 samples keeps the delay you hear while playing low.";
   #endif
}

// ================================================================ preset column (shared look)
static void paintPresetColumn (juce::Graphics& g, Skin::Texture& tex, juce::Rectangle<int> r, const juce::String& title)
{
    tex.draw (g, r, Theme::beigeHi, Theme::beigeLo, 77, 0.05f);
    g.setColour (Theme::soft() ? Theme::line : juce::Colours::black.withAlpha (0.5f)); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    Skin::engrave (g, title, r.withHeight (30).translated (0, 6), juce::Justification::centred, 12.0f);
}

// ================================================================ AmpPanel
namespace
{
struct Unit : juce::Component
{
    Unit (const juce::String& t, bool on, std::function<void (bool)> onToggle, bool isAmp = false) : title (t), amp (isAmp), toggleFn (onToggle)
    {
        led.setToggleState (on, juce::dontSendNotification);
        led.onClick = [this, onToggle] { onToggle (led.getToggleState()); repaint(); };
        addAndMakeVisible (led);
    }
    // small buttons in the title bar, left of the switch (a pedal's move and remove)
    void addHeaderButton (juce::Button* b) { header.add (b); addAndMakeVisible (b); }
    void hideSwitch() { led.setVisible (false); led.setToggleState (true, juce::dontSendNotification); }
    // isCombo: a drop-down (116 wide, or comboWidth)
    void add (juce::Component* c, bool isCombo = false, int comboWidth = 116) { kids.add (c); combos.push_back (isCombo ? comboWidth : 0); addAndMakeVisible (c); }
    int preferredWidth() const
    {
        int w = 22;
        for (size_t i = 0; i < combos.size(); ++i) w += combos[i] > 0 ? combos[i] + 8 : 56;
        return juce::jmax (118, w);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        if (Theme::modern())
        {
            if (amp) g.setGradientFill (juce::ColourGradient (Theme::ampHi, 0, r.getY(), Theme::ampLo, 0, r.getBottom(), false));
            else g.setColour (Theme::panel);
            g.fillRoundedRectangle (r, 12);
            g.setColour (amp ? Theme::ampBorder : Theme::line2); g.drawRoundedRectangle (r, 12, 1);
            g.setColour (amp ? Theme::ampTitle : Theme::muted);
            g.setFont (Theme::soft() ? Skin::ui (13.0f, true) : juce::Font (juce::FontOptions (11.5f, juce::Font::bold).withKerningFactor (0.08f)));
            g.drawText (Theme::label (title.toUpperCase()), 16, 6, getWidth() - (mark.isValid() ? 110 : 70) - header.size() * 26, 18, juce::Justification::centredLeft);
            g.setColour ((amp ? Theme::ampBorder : Theme::line2).withAlpha (0.6f));
            g.fillRect (juce::Rectangle<float> (12, 29, r.getWidth() - 24, 1));   // under the title
            if (mark.isValid()) T3kBrand::draw (g, mark, juce::Rectangle<float> ((float) getWidth() - 88, 8, 34, 14));
            if (! led.getToggleState()) { g.setColour (Theme::bg.withAlpha (0.45f)); g.fillRoundedRectangle (r.withTrimmedTop (28), 12); }
            return;
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r.translated (0, 2), 6);
        if (amp) g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc8231b), 0, r.getY(), juce::Colour (0xff6e0d08), 0, r.getBottom(), false));
        else g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2b2a), 0, r.getY(), juce::Colour (0xff121212), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6);
        // tolex / leather grain
        juce::Random rnd (amp ? 3 : 9);
        for (int i = 0; i < (int) (r.getWidth() * r.getHeight() / 60); ++i)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f));
            g.fillRect (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY() + rnd.nextFloat() * r.getHeight(), 1.5f, 1.5f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe6e3dc), 0, r.getY(), juce::Colour (0xff5a5752), 0, r.getBottom(), false));
        g.drawRoundedRectangle (r, 6, 2.0f);
        for (auto p : { juce::Point<float> (r.getX() + 9, r.getY() + 9), juce::Point<float> (r.getRight() - 9, r.getY() + 9),
                        juce::Point<float> (r.getX() + 9, r.getBottom() - 9), juce::Point<float> (r.getRight() - 9, r.getBottom() - 9) })
            Skin::screw (g, p, 3.5f, p.x * 0.1f);
        // the title strip: a touch darker, with a fine line under it
        g.setColour (juce::Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (r.withHeight (28).reduced (3, 3), 4);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (r.getX() + 6, r.getY() + 28, r.getWidth() - 12, 1));
        g.setColour (juce::Colour (0xfff4efe2));
        g.setFont (Skin::caption (amp ? 15.0f : 13.0f, 0.08f));
        g.drawText (title.toUpperCase(), 20, 6, getWidth() - (mark.isValid() ? 110 : 70) - header.size() * 26, 18, juce::Justification::centredLeft);
        if (mark.isValid())
        {
            auto mr = juce::Rectangle<float> ((float) getWidth() - 90, 7, 38, 16);
            g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (mr, 3);
            T3kBrand::draw (g, mark, mr.reduced (2.0f, 1.5f), true);
        }
        if (! led.getToggleState()) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.withTrimmedTop (26).reduced (4), 4); }
    }
    void resized() override
    {
        led.setBounds (getWidth() - 46, 7, 26, 16);
        for (int i = 0; i < header.size(); ++i)
            header[i]->setBounds (getWidth() - (led.isVisible() ? 52 : 22) - (header.size() - i) * 26, 6, 24, 18);
        // the controls, centred when the unit's wider than they need (the AMP RACK fills its rows)
        int x = juce::jmax (14, (getWidth() - (preferredWidth() - 22)) / 2 - 3);
        for (int i = 0; i < kids.size(); ++i)
        {
            if (combos[(size_t) i] > 0) { kids[i]->setBounds (x, 46, combos[(size_t) i], 24); x += combos[(size_t) i] + 8; }
            else { kids[i]->setBounds (x, 30, 56, 90); x += 56; }
        }
    }
    juce::String title; bool amp; std::function<void (bool)> toggleFn; LedToggle led;
    juce::Image mark;   // the T3K mark, when this unit plays a tone from TONE3000
    juce::OwnedArray<juce::Component> kids; std::vector<int> combos;
    juce::OwnedArray<juce::Button> header;
};

juce::var loadUserPresets (juce::ApplicationProperties& p)
{
    auto v = juce::JSON::parse (p.getUserSettings()->getValue ("userPresets", "{}"));
    return v.isObject() ? v : juce::var (new juce::DynamicObject());
}
}

AmpPanel::~AmpPanel() { ToneLibrary::get().removeChangeListener (this); }

void AmpPanel::changeListenerCallback (juce::ChangeBroadcaster*) { rebuild(); }

void AmpPanel::addToneFile (bool cab, int pedal, bool second)
{
    chooser = std::make_unique<juce::FileChooser> (cab ? "Add a cab impulse response (.wav)" : "Add a NAM capture (.nam)",
                                                   juce::File::getSpecialLocation (juce::File::userHomeDirectory), cab ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam");
    juce::Component::SafePointer<AmpPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, cab, pedal, second] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File()) return;
        juce::String err;
        const auto id = ToneLibrary::get().importFile (fc.getResult(), err);
        if (id.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't add " + fc.getResult().getFileName(), err); return; }
        const auto info = ToneLibrary::get().find (id);
        if (! info) return;
        if ((info->type == "ir") != cab) { safe->st.say ("Added " + info->name + " to your tones"); return; }
        auto& R = safe->st.riff().rack;
        auto& C = second ? R.cab2 : R.cab;
        auto& A = second ? R.amp2 : R.amp;
        if (cab) { C.on = true; C.source = "ir"; C.ir = id; C.irName = info->name; }
        else if (pedal >= 0 && pedal < (int) R.pedals.size()) { auto& Pd = R.pedals[(size_t) pedal]; Pd.on = true; Pd.source = "nam"; Pd.nam = id; Pd.namName = info->name; }
        else { A.on = true; A.source = "nam"; A.nam = id; A.namName = info->name; }
        safe->st.history.name ("Tone " + info->name);
        safe->st.engine.rackChanged();
        safe->st.changed (R_AMP, false);
        safe->st.say ("Now playing through " + info->name);
    });
}

AmpPanel::AmpPanel (AppState& s) : st (s)
{
    for (auto* c : std::initializer_list<juce::Component*> { &presets, &savePresetBtn, &reloadBtn, &storeA, &loadA, &storeB, &loadB, &toAll, &browseBtn, &myTonesBtn, &view,
                                                             &reampLayer, &reampIcon, &hearIt, &printBtn, &withPlugins, &reampInfo }) addAndMakeVisible (c);
    reampIcon.setInterceptsMouseClicks (false, false);
    // ---- RE-AMP
    reampLayer.getProperties().set ("lcd", true);
    reampLayer.setTooltip (TRANS ("The layer to re-amp. Takes recorded with RiffForge 2.2 or later keep your dry guitar."));
    reampLayer.onChange = [this] { showReampIcon(); if (hearIt.getToggleState()) setHearIt (true); };
    hearIt.setClickingTogglesState (true);
    hearIt.setTooltip ("Loop this riff with the layer's dry guitar going through the AMP RACK (and PLUGINS) live, "
                       "instead of its take. Change the tone while it plays, then PRINT TONE to keep it.");
    hearIt.onClick = [this] { setHearIt (hearIt.getToggleState()); };
    printBtn.getProperties().set ("bold", true);
    printBtn.setTooltip ("Make the layer's take this tone: its dry guitar through the AMP RACK (and PLUGINS, if ticked). "
                         "The dry guitar is kept, so you can re-amp again any time.");
    printBtn.onClick = [this] { printTone(); };
    withPlugins.setTooltip (TRANS ("Include the PLUGINS chain when re-amping, as when you play"));
    withPlugins.setToggleState (true, juce::dontSendNotification);
    reampInfo.setColour (juce::Label::textColourId, Theme::muted);
    reampInfo.setFont (juce::FontOptions (12.0f));
    reampInfo.setMinimumHorizontalScale (0.8f);
    browseBtn.getProperties().set ("bold", true);
    browseBtn.setTooltip (TRANS ("Find NAM and NAM2 amp captures and cab IRs on TONE3000, by genre"));
    browseBtn.onClick = [this] { if (onBrowseTones) onBrowseTones ("t3k-trending"); };
    myTonesBtn.setTooltip (TRANS ("Your captures and IRs: add your own .nam and .wav files"));
    myTonesBtn.onClick = [this] { if (onBrowseTones) onBrowseTones ("my-all"); };
    ToneLibrary::get().addChangeListener (this);
    toAll.setTooltip (TRANS ("Give every riff this riff's tone"));
    toAll.onClick = [this]
    {
        const auto tone = st.riff().rack;
        for (auto& r : st.project.riffs) r.rack = tone;
        st.engine.rackChanged();
        st.history.name ("Tone to every riff");
        st.changed (R_AMP, false);
        st.sayWithUndo ("Every riff now has this tone");
    };
    presets.getProperties().set ("lcd", true);
    view.setViewedComponent (&rack, false);
    view.setScrollBarsShown (true, false);
    presets.setTextWhenNothingSelected ("SELECT...");
    presets.onChange = [this] { if (presets.getSelectedId() > 0) applyPreset (presets.getSelectedId()); };
    savePresetBtn.onClick = [this] { savePreset(); };
    previous = slotA = slotB = st.riff().rack;
    auto load = [this] (const RackSettings& r, const juce::String& what)
    {
        previous = st.riff().rack;
        st.riff().rack = r; st.history.name ("Load " + what); st.engine.rackChanged(); st.changed (R_AMP, false); st.say ("Loaded " + what);
    };
    reloadBtn.onClick = [this, load] { load (previous, "previous settings"); };
    storeA.onClick = [this] { slotA = st.riff().rack; hasA = true; st.say ("Stored tone in A"); };
    storeB.onClick = [this] { slotB = st.riff().rack; hasB = true; st.say ("Stored tone in B"); };
    loadA.onClick = [this, load] { if (hasA) load (slotA, "tone A"); else st.say ("Nothing stored in A yet"); };
    loadB.onClick = [this, load] { if (hasB) load (slotB, "tone B"); else st.say ("Nothing stored in B yet"); };
    reloadBtn.setTooltip (TRANS ("Back to the tone before the last preset load"));
    storeA.setTooltip (TRANS ("Remember this tone so you can flip between A and B"));
    storeA.setVisible (false); storeB.setVisible (false);
    addAndMakeVisible (storeBtn);
    storeBtn.setTooltip (TRANS ("Remember this tone in A or B, to flip between the two"));
    loadA.setTooltip (TRANS ("Load the tone stored in A (STORE puts one there)"));
    loadB.setTooltip (TRANS ("Load the tone stored in B (STORE puts one there)"));
    toAll.setTooltip (TRANS ("Give every riff this riff's tone"));
    storeBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "Store this tone in A");
        m.addItem (2, "Store this tone in B");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&storeBtn), [this] (int r)
        {
            if (r == 1) storeA.onClick();
            else if (r == 2) storeB.onClick();
        });
    };

    // ---- AMP RACK | AMP FORGE
    chainView = std::make_unique<ForgeChain> (st);
    addChildComponent (*chainView);
    chainView->onSelect = [this] (const juce::String& id) { forgeSel = id; resized(); repaint(); };
    chainView->onEdited = [this] (const juce::String& what)
    {
        st.engine.rackChanged();
        st.changed (R_AMP, false);
        st.sayWithUndo (what);
    };
    chainView->onSound = [this] { st.engine.rackChanged(); st.changed (0, false); rebuild(); };
    for (auto* b : { &rackView, &forgeView })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (false);
        b->setRadioGroupId (0);
    }
    rackView.setConnectedEdges (juce::Button::ConnectedOnRight);
    forgeView.setConnectedEdges (juce::Button::ConnectedOnLeft);
    rackView.setTooltip (TRANS ("Every block in a fixed order, all knobs at once"));
    forgeView.setTooltip (TRANS ("Arrange the chain yourself: drag blocks to move them, add a second amp or cab, pedals after the amp, up to eight pedals"));
    rackView.onClick = [this] { setForge (false); };
    forgeView.onClick = [this] { setForge (true); };
    for (auto* l : { &forgeHint, &customNote })
    {
        addChildComponent (l);
        l->setColour (juce::Label::textColourId, Theme::muted);
        l->setFont (juce::FontOptions (12.0f));
    }
    forgeHint.setText ("Click a block for its knobs. Drag to move it, down to take it out, + to add one.", juce::dontSendNotification);
    forgeHint.setTooltip ("Keys, once a block's clicked: Left / Right move it, Space switches it on or off, Delete takes it out, Ctrl/Cmd+D duplicates it. "
                          "Right-click a block for more. Ctrl/Cmd+Z undoes.");
    customNote.setJustificationType (juce::Justification::centred);
    customNote.setFont (juce::FontOptions (13.5f));
    addChildComponent (openForge);
    addChildComponent (standardOrder);
    openForge.getProperties().set ("bold", true);
    openForge.onClick = [this] { setForge (true); };
    standardOrder.setTooltip (TRANS ("Put the blocks back in the AMP RACK's order (a second amp and cab, and pedals past four, are taken out)"));
    standardOrder.onClick = [this]
    {
        auto& R = st.riff().rack;
        R.removeBlock ("amp2");
        R.removeBlock ("cab2");
        while ((int) R.pedals.size() > RackSettings::kRackPedals) R.removePedal ((int) R.pedals.size() - 1);
        R.order.clear();
        st.history.name ("Back to the standard order");
        st.engine.rackChanged();
        st.changed (R_AMP, false);
        st.sayWithUndo ("The tone's blocks are back in the standard order");
    };
    for (auto* b : { &undoBtn, &redoBtn }) { addAndMakeVisible (b); small (*b); }
    undoBtn.onClick = [this] { if (st.undo) st.undo (false); };   // (the song's: the same as under MIX TO ALL RIFFS)
    redoBtn.onClick = [this] { if (st.undo) st.undo (true); };
    forge = st.props.getUserSettings()->getValue ("ampView") == "forge";
    rebuild();
}

void AmpPanel::updateUndo()
{
    const bool ready = ! st.history.held() && ! st.engine.isRecording();
    undoBtn.setEnabled (ready && st.history.canUndo());
    redoBtn.setEnabled (ready && st.history.canRedo());
    undoBtn.setTooltip (st.history.undoTip (false));
    redoBtn.setTooltip (st.history.undoTip (true));
}

void AmpPanel::setForge (bool on)
{
    forge = on;
    st.props.getUserSettings()->setValue ("ampView", on ? "forge" : "rack");
    rebuild();
    repaint();
}

void AmpPanel::applyPreset (int id)
{
    previous = st.riff().rack;
    if (id <= (int) factoryPresets().size()) st.riff().rack = factoryPresets()[(size_t) id - 1].second;
    else
    {
        auto user = loadUserPresets (st.props);
        auto& props = user.getDynamicObject()->getProperties();
        const int k = id - 1001;
        if (k < 0 || k >= props.size()) return;
        st.riff().rack = RackSettings::fromVar (props.getValueAt (k));
    }
    const auto name = presets.getText();
    st.history.name ("Preset " + name);
    st.engine.rackChanged();
    st.changed (R_AMP, false);
    st.say ("Loaded \"" + name + "\"");
}

void AmpPanel::savePreset()
{
    auto* aw = new juce::AlertWindow ("Save preset", "Name this tone:", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", "My Tone");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        const auto name = aw->getTextEditorContents ("name").trim();
        if (r != 1 || name.isEmpty()) return;
        auto user = loadUserPresets (st.props);
        user.getDynamicObject()->setProperty (name, st.riff().rack.toVar());
        st.props.getUserSettings()->setValue ("userPresets", juce::JSON::toString (user));
        st.props.saveIfNeeded();
        rebuild();
        st.say ("Saved preset \"" + name + "\"");
    }), true);
}

void AmpPanel::rebuild()
{
    presets.clear (juce::dontSendNotification);
    int id = 1;
    presets.addSectionHeading ("Factory");
    for (auto& [name, s] : factoryPresets()) presets.addItem (name, id++);
    auto user = loadUserPresets (st.props);
    if (auto* o = user.getDynamicObject(); o && o->getProperties().size() > 0)
    {
        presets.addSectionHeading ("My presets");
        for (int i = 0; i < o->getProperties().size(); ++i) presets.addItem (o->getProperties().getName (i).toString(), 1001 + i);
    }

    units.clear();
    updateUndo();
    auto& R = st.riff().rack;
    // AMP RACK or AMP FORGE (2.4.3). The AMP RACK shows the standard order only: a chain arranged in
    // AMP FORGE gets a note instead, with the way to it (or back to the standard order).
    const bool custom = ! R.isStandard();
    rackView.setToggleState (! forge, juce::dontSendNotification);
    forgeView.setToggleState (forge, juce::dontSendNotification);
    chainView->setVisible (forge);
    forgeHint.setVisible (forge);
    customNote.setVisible (! forge && custom);
    openForge.setVisible (! forge && custom);
    standardOrder.setVisible (! forge && custom);
    view.setVisible (forge || ! custom);
    if (forge)
    {
        const auto c = R.chain();
        if (! c.contains (forgeSel)) forgeSel = c.contains ("amp") ? juce::String ("amp") : c.isEmpty() ? juce::String() : c[0];
        chainView->setSelected (forgeSel);
        chainView->repaint();
    }
    if (! forge && custom)
    {
        juce::StringArray why;
        if (R.chain().contains ("amp2")) why.add ("a second amp");
        if (R.chain().contains ("cab2")) why.add ("a second cab");
        if ((int) R.pedals.size() > RackSettings::kRackPedals) why.add (juce::String ((int) R.pedals.size()) + " pedals");
        if (why.isEmpty())
        {
            // only re-ordered: say what plays out of its usual place ("Chorus after Delay")
            const auto c = R.chain();
            const auto stdOrder = RackSettings::standardChain ((int) R.pedals.size());
            auto sorted = c;
            std::stable_sort (sorted.begin(), sorted.end(), [&] (const juce::String& a, const juce::String& b) { return stdOrder.indexOf (a) < stdOrder.indexOf (b); });
            auto name = [&R] (const juce::String& id) { return RackSettings::isPedal (id) ? ForgeChain::lookFor (R, id).title : ForgeChain::kindLabel (id); };
            for (int i = 0; i < c.size(); ++i)
                if (c[i] != sorted[i]) { why.add (name (sorted[i]) + " after " + name (c[i])); break; }   // ("Boost after Amp")
            if (why.isEmpty()) why.add ("its blocks in an order of its own");
        }
        customNote.setText ("This riff's tone was built in AMP FORGE, with " + (why.size() > 1 ? why.joinIntoString (", ", 0, why.size() - 1) + " and " + why[why.size() - 1] : why[0]) + ".\nThe AMP RACK only shows the standard order, so edit it in AMP FORGE.",
                            juce::dontSendNotification);
        resized();
        return;
    }
    // what: how undo names the edit
    auto push = [this] (const juce::String& what = "Tone change") { st.history.name (what); st.engine.rackChanged(); st.changed (0, false); if (forge) chainView->repaint(); };
    // each unit is a block of the chain (its id, for AMP FORGE: it shows the clicked block's only)
    juce::String unitId;
    auto blockName = [] (const juce::String& id) { return RackSettings::isPedal (id) ? "Pedal " + juce::String (id.getTrailingIntValue() + 1) : ForgeChain::kindLabel (id); };
    auto knob = [&] (const char* name, float& ref, double mn, double mx, double step, double def, std::function<juce::String (double)> fmt = {}, Knob::Style ks = Knob::red)
    {
        auto* k = new Knob (name, mn, mx, step, def, fmt, ks);
        k->setValue (ref);
        const auto what = blockName (unitId) + " " + juce::String (name).toLowerCase();
        k->onChange = [&ref, push, what] (double v) { ref = (float) v; push (what); };
        return k;
    };
    auto unit = [&] (const juce::String& t, bool& on, bool amp = false)
    {
        const auto what = blockName (unitId);
        auto* u = new Unit (t, on, [&on, push, what] (bool b) { on = b; push (what + (b ? " on" : " off")); }, amp);
        u->getProperties().set ("block", unitId);
        units.add (u);
        rack.addAndMakeVisible (u);
        return u;
    };
    auto dB = [] (double v) { return juce::String ((int) v) + " dB"; };

    // each of gate, chorus, delay and reverb has a TYPE (the classic one, or another: RackEffects.h)
    auto typeBox = [this, push] (const std::vector<RackFx::Type>& types, juce::String& field)
    {
        auto* cb = new juce::ComboBox();
        cb->getProperties().set ("lcd", true);
        for (int i = 0; i < (int) types.size(); ++i)
        {
            cb->addItem (types[(size_t) i].name, i + 1);
            if (field == types[(size_t) i].id) { cb->setSelectedId (i + 1, juce::dontSendNotification); cb->setTooltip (types[(size_t) i].about); }
        }
        if (cb->getSelectedId() == 0) cb->setSelectedId (1, juce::dontSendNotification);
        cb->onChange = [cb, &types, &field, push]
        {
            const int i = cb->getSelectedId() - 1;
            if (i < 0 || i >= (int) types.size()) return;
            field = types[(size_t) i].id;
            cb->setTooltip (types[(size_t) i].about);
            push();
        };
        return cb;
    };
    unitId = "gate";
    auto* gt = unit ("Gate", R.gate.on);
    gt->add (typeBox (RackFx::gateTypes(), R.gate.type), true, 92);
    gt->add (knob ("Thresh", R.gate.threshold, -90, -20, 1, -58, dB));
    unitId = "comp";
    unit ("Comp", R.comp.on)->add (knob ("Squeeze", R.comp.amount, 0, 10, 0.1, 4));

    // ---- pedals (2.4.2): up to four before the amp, built in or NAM captures (Pedals.h)
    auto later = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); }); };
    const auto pedalCaps = ToneLibrary::get().list ("nam");
    for (int pi = 0; pi < (int) R.pedals.size() && pi < PedalSettings::kMax; ++pi)
    {
        auto& P = R.pedals[(size_t) pi];
        unitId = "p" + juce::String (pi);
        const auto capTone = P.isNam() ? ToneLibrary::get().find (P.nam) : std::optional<ToneInfo>();
        const bool capMissing = P.isNam() && ! capTone;
        auto* u = unit ("Pedal " + juce::String (pi + 1) + "  /  " + (capMissing ? juce::String ("capture missing") : pedalLabel (P)), P.on);
        if (capTone && capTone->source == "tone3000") u->mark = T3kBrand::mark();
        // title bar: move it earlier or later in the chain, or take it out (AMP FORGE: by dragging it)
        auto headerBtn = [&] (const juce::String& text, const juce::String& tip, bool enabled, std::function<void (RackSettings&)> fn)
        {
            auto* b = new juce::TextButton (text);
            small (*b);
            b->setTooltip (tip);
            b->setEnabled (enabled);
            b->onClick = [this, fn, push, later] { fn (st.riff().rack); push(); later(); };
            u->addHeaderButton (b);
        };
        if (! forge)
        {
            headerBtn (juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x80")), "Earlier in the chain (closer to your guitar)", pi > 0,
                       [pi] (RackSettings& rs) { rs.swapPedals (pi, pi - 1); });
            headerBtn (juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")), "Later in the chain (closer to the amp)", pi + 1 < (int) R.pedals.size(),
                       [pi] (RackSettings& rs) { rs.swapPedals (pi, pi + 1); });
            headerBtn (juce::String (juce::CharPointer_UTF8 ("\xc3\x97")), "Take this pedal out", true,
                       [pi] (RackSettings& rs) { rs.removePedal (pi); });
            if (false && pi == (int) R.pedals.size() - 1 && (int) R.pedals.size() < RackSettings::kRackPedals)
                headerBtn ("+", "Add a pedal after this one (up to " + juce::String (RackSettings::kRackPedals) + "; eight, anywhere in the chain, in AMP FORGE)", true,
                           [] (RackSettings& rs) { if ((int) rs.pedals.size() < RackSettings::kRackPedals) rs.pedals.push_back ({}); });
        }

        auto* pick = new juce::ComboBox();
        pick->getProperties().set ("lcd", true);
        pick->setTooltip (capMissing ? "\"" + P.namName + "\" isn't in your tones on this computer, so this pedal is bypassed. Add it (or get it from TONE3000) to hear it."
                                     : "Pick a built-in pedal, or a NAM capture of a pedal from your tones");
        pick->addSectionHeading ("Pedals");
        for (int i = 0; i < (int) pedalTypes().size(); ++i)
        {
            pick->addItem (pedalTypes()[(size_t) i].label, i + 1);
            if (! P.isNam() && P.type == pedalTypes()[(size_t) i].id) pick->setSelectedId (i + 1, juce::dontSendNotification);
        }
        // pedal captures first (TONE3000 says what gear a capture is), then any other capture
        for (int pass = 0; pass < 2; ++pass)
        {
            bool heading = false;
            for (int i = 0; i < (int) pedalCaps.size(); ++i)
            {
                const auto& t = pedalCaps[(size_t) i];
                if ((t.gear == "pedal") != (pass == 0)) continue;
                if (! heading) { pick->addSectionHeading (pass == 0 ? "Pedal captures" : "Other captures"); heading = true; }
                pick->addItem (t.name + (t.arch == "A2" ? "  [NAM2]" : ""), 100 + i);
                if (capTone && capTone->id == t.id) pick->setSelectedId (100 + i, juce::dontSendNotification);
            }
        }
        if (capMissing) { pick->addItem ((P.namName.isNotEmpty() ? P.namName : juce::String ("Capture")) + " (missing)", 50); pick->setSelectedId (50, juce::dontSendNotification); }
        pick->addSeparator();
        pick->addItem ("Add a .nam file...", 900);
        pick->addItem ("Browse TONE3000 pedals...", 901);
        pick->onChange = [this, pick, pi, push, later, pedalCaps]
        {
            const int id = pick->getSelectedId();
            auto& v = st.riff().rack.pedals;
            if (pi >= (int) v.size()) return;
            auto& Pd = v[(size_t) pi];
            if (id >= 1 && id <= (int) pedalTypes().size()) { Pd.source = "classic"; Pd.type = pedalTypes()[(size_t) id - 1].id; Pd.nam = {}; Pd.namName = {}; }
            else if (id >= 100 && id < 100 + (int) pedalCaps.size()) { const auto& t = pedalCaps[(size_t) id - 100]; Pd.source = "nam"; Pd.nam = t.id; Pd.namName = t.name; Pd.on = true; }
            else if (id == 900) addToneFile (false, pi);
            else if (id == 901) { if (onBrowseTones) onBrowseTones ("t3k-pedals"); }
            if (id < 900 && id != 50) push();
            later();
        };
        u->add (pick, true, 150);
        u->add (knob ("Drive", P.drive, 0, 10, 0.1, 5));
        u->add (knob ("Tone", P.tone, 0, 10, 0.1, 5));
        u->add (knob ("Level", P.level, 0, 10, 0.1, 5));
    }
    if (false)   // (the Rig's pedalboard has a + slot of its own)
    {
        static bool always = true;   // (no switch on this one)
        unitId = "add-pedal";
        auto* addU = unit ("Pedals", always);
        addU->hideSwitch();
        auto* addBtn = new juce::TextButton ("+ ADD PEDAL");
        addBtn->setTooltip ("Add a pedal before the amp: a boost, overdrive, distortion or fuzz, or a NAM capture of a pedal (up to "
                            + juce::String (RackSettings::kRackPedals) + "; up to eight anywhere in the chain in AMP FORGE)");
        addBtn->onClick = [this, push, later]
        {
            auto& v = st.riff().rack.pedals;
            if ((int) v.size() >= RackSettings::kRackPedals) return;
            v.push_back ({});
            push();
            later();
        };
        addU->add (addBtn, true, 104);
    }

    // ---- amp: a classic model or a NAM capture from the tone library (AMP FORGE can have a second)
    const auto namList = ToneLibrary::get().list ("nam");
    auto ampUnit = [&] (bool second)
    {
        auto& A = second ? R.amp2 : R.amp;
        const auto namTone = A.source == "nam" ? ToneLibrary::get().find (A.nam) : std::optional<ToneInfo>();
        const bool namMissing = A.source == "nam" && ! namTone;
        juce::String modelLabel = "Crunch";
        for (auto& m : ampModels()) if (A.model == m.id) modelLabel = m.label;
        const juce::String name = second ? "Second amp" : "Amp";
        juce::String ampTitle = name + "  /  " + modelLabel;
        if (namTone) ampTitle = name + "  /  " + juce::String (namTone->arch == "A2" ? "NAM2" : "NAM") + (namTone->creator.isNotEmpty() ? "  by " + namTone->creator : juce::String());
        if (namMissing) ampTitle = name + "  /  capture missing: playing " + modelLabel;
        unitId = second ? "amp2" : "amp";
        auto* amp = unit (ampTitle, A.on, true);
        if (namTone && namTone->source == "tone3000") amp->mark = T3kBrand::mark();
        auto* model = new juce::ComboBox();
        model->getProperties().set ("lcd", true);
        model->setTooltip (namMissing ? "\"" + A.namName + "\" isn't in your tones on this computer. Add it (or get it from TONE3000) to hear it."
                                      : "Pick a classic amp, or a NAM / NAM2 capture from your tones");
        model->addSectionHeading ("Classic amps");
        int mi = 1;
        for (auto& m : ampModels()) { model->addItem (m.label, mi); if (A.source != "nam" && A.model == m.id) model->setSelectedId (mi, juce::dontSendNotification); ++mi; }
        model->addSectionHeading ("NAM captures");
        if (namMissing) { model->addItem ((A.namName.isNotEmpty() ? A.namName : juce::String ("Capture")) + " (missing)", 50); model->setSelectedId (50, juce::dontSendNotification); }
        for (int i = 0; i < (int) namList.size(); ++i)
        {
            model->addItem (namList[(size_t) i].name + (namList[(size_t) i].arch == "A2" ? "  [NAM2]" : ""), 100 + i);
            if (namTone && namTone->id == namList[(size_t) i].id) model->setSelectedId (100 + i, juce::dontSendNotification);
        }
        model->addSeparator();
        model->addItem ("Add a .nam file...", 900);
        model->addItem ("Browse TONE3000...", 901);
        model->onChange = [this, model, push, namList, second]
        {
            const int id = model->getSelectedId();
            auto& Am = second ? st.riff().rack.amp2 : st.riff().rack.amp;
            if (id >= 1 && id <= (int) ampModels().size()) { Am.source = "classic"; Am.model = ampModels()[(size_t) id - 1].id; }
            else if (id >= 100 && id < 100 + (int) namList.size()) { const auto& t = namList[(size_t) id - 100]; Am.source = "nam"; Am.nam = t.id; Am.namName = t.name; Am.on = true; }
            else if (id == 900) { addToneFile (false, -1, second); }
            else if (id == 901) { if (onBrowseTones) onBrowseTones ("t3k-trending"); }
            if (id < 900 && id != 50) push();
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); });
        };
        amp->add (model, true, 190);
        for (auto [n, ref, def] : { std::tuple<const char*, float*, double> { "Gain", &A.gain, 5 }, { "Bass", &A.bass, 5 }, { "Mid", &A.mid, 5 },
                                     { "Treble", &A.treble, 5 }, { "Presence", &A.presence, 5 }, { "Master", &A.volume, 6 } })
            amp->add (knob (n, *ref, 0, 10, 0.1, def, {}, Knob::black));
    };

    // ---- cab: a classic voicing or an impulse response (AMP FORGE can have a second)
    const auto irList = ToneLibrary::get().list ("ir");
    auto cabUnit = [&] (bool second)
    {
        auto& Cb = second ? R.cab2 : R.cab;
        const auto irTone = Cb.source == "ir" ? ToneLibrary::get().find (Cb.ir) : std::optional<ToneInfo>();
        const bool irMissing = Cb.source == "ir" && ! irTone;
        const juce::String name = second ? "Second cab" : "Cab";
        unitId = second ? "cab2" : "cab";
        auto* cab = unit (irMissing ? name + "  /  IR missing" : irTone ? name + "  /  IR" : name, Cb.on);
        if (irTone && irTone->source == "tone3000") cab->mark = T3kBrand::mark();
        auto* cabSel = new juce::ComboBox();
        cabSel->getProperties().set ("lcd", true);
        cabSel->setTooltip (irMissing ? "\"" + Cb.irName + "\" isn't in your tones on this computer, so the classic 4x12 plays instead."
                                      : "Pick a classic cab, or a cab impulse response (IR) from your tones");
        cabSel->addSectionHeading ("Classic cabs");
        int ci = 1;
        for (auto& c : cabTypes()) { cabSel->addItem (c.label, ci); if (Cb.source != "ir" && Cb.type == c.id) cabSel->setSelectedId (ci, juce::dontSendNotification); ++ci; }
        cabSel->addSectionHeading ("Impulse responses");
        if (irMissing) { cabSel->addItem ((Cb.irName.isNotEmpty() ? Cb.irName : juce::String ("IR")) + " (missing)", 50); cabSel->setSelectedId (50, juce::dontSendNotification); }
        for (int i = 0; i < (int) irList.size(); ++i)
        {
            cabSel->addItem (irList[(size_t) i].name, 100 + i);
            if (irTone && irTone->id == irList[(size_t) i].id) cabSel->setSelectedId (100 + i, juce::dontSendNotification);
        }
        cabSel->addSeparator();
        cabSel->addItem ("Add a .wav IR...", 900);
        cabSel->addItem ("Browse TONE3000...", 901);
        cabSel->onChange = [this, cabSel, push, irList, second]
        {
            const int id = cabSel->getSelectedId();
            auto& C = second ? st.riff().rack.cab2 : st.riff().rack.cab;
            if (id >= 1 && id <= (int) cabTypes().size()) { C.source = "classic"; C.type = cabTypes()[(size_t) id - 1].id; }
            else if (id >= 100 && id < 100 + (int) irList.size()) { const auto& t = irList[(size_t) id - 100]; C.source = "ir"; C.ir = t.id; C.irName = t.name; C.on = true; }
            else if (id == 900) addToneFile (true, -1, second);
            else if (id == 901) { if (onBrowseTones) onBrowseTones ("t3k-trending"); }
            if (id < 900 && id != 50) push();
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); });
        };
        cab->add (cabSel, true, 170);
    };
    ampUnit (false);
    cabUnit (false);
    if (forge && R.chain().contains ("amp2")) ampUnit (true);
    if (forge && R.chain().contains ("cab2")) cabUnit (true);

    unitId = "chorus";
    auto* ch = unit ("Chorus", R.chorus.on);
    ch->add (typeBox (RackFx::chorusTypes(), R.chorus.type), true, 100);
    ch->add (knob ("Rate", R.chorus.rate, 0, 10, 0.1, 3)); ch->add (knob ("Depth", R.chorus.depth, 0, 10, 0.1, 4)); ch->add (knob ("Mix", R.chorus.mix, 0, 10, 0.1, 4));

    unitId = "delay";
    auto* dl = unit ("Delay", R.delay.on);
    dl->add (typeBox (RackFx::delayTypes(), R.delay.type), true, 104);
    auto* sync = new juce::ComboBox();
    sync->getProperties().set ("lcd", true);
    const juce::StringArray syncs { "off", "1/4", "1/8.", "1/8", "1/16" };
    for (int i = 0; i < syncs.size(); ++i) { sync->addItem (i == 0 ? "FREE TIME" : "SYNC " + syncs[i], i + 1); if (R.delay.sync == syncs[i]) sync->setSelectedId (i + 1, juce::dontSendNotification); }
    sync->onChange = [this, sync, syncs, push]
    {
        st.riff().rack.delay.sync = syncs[sync->getSelectedId() - 1];
        push();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); });
    };
    dl->add (sync, true);
    if (R.delay.sync == "off") dl->add (knob ("Time", R.delay.time, 40, 1200, 5, 380, [] (double v) { return juce::String ((int) v) + " ms"; }));
    dl->add (knob ("Repeats", R.delay.feedback, 0, 10, 0.1, 3)); dl->add (knob ("Mix", R.delay.mix, 0, 10, 0.1, 3));

    unitId = "reverb";
    auto* rv = unit ("Reverb", R.reverb.on);
    rv->add (typeBox (RackFx::reverbTypes(), R.reverb.type), true, 96);
    rv->add (knob ("Size", R.reverb.size, 0, 10, 0.1, 4)); rv->add (knob ("Mix", R.reverb.mix, 0, 10, 0.1, 2));

    // ---- the AMP RACK view: "The Rig" (RigView.h). The same controls, moved from the units into a
    // pedalboard of stompboxes, the amp head and cab, and a rack of effects units.
    if (! forge)
    {
        auto* rig = new RigView();
        for (auto* c : units)
        {
            auto* u = static_cast<Unit*> (c);
            const auto id = u->getProperties()["block"].toString();
            const auto look = ForgeChain::lookFor (R, id);
            RigPart::Kind kind = RigPart::Kind::fx;
            if (id == "gate" || id == "comp" || RackSettings::isPedal (id)) kind = RigPart::Kind::stomp;
            else if (id == "amp" || id == "amp2") kind = RigPart::Kind::amp;
            else if (id == "cab" || id == "cab2") kind = RigPart::Kind::cab;
            auto* part = rig->add (new RigPart (kind, kind == RigPart::Kind::stomp ? look.title : ForgeChain::kindLabel (id)));
            part->on = u->led.getToggleState();
            part->onToggle = u->toggleFn;
            part->mark = u->mark;
            part->colour = look.colour;
            part->speakers = look.speakers;
            if (id == "gate") { part->colour = juce::Colour (0xff8e95a1); part->sub = "Noise gate"; }
            else if (id == "comp") { part->colour = juce::Colour (0xffcdbb95); part->title = "Comp"; part->sub = "Compressor"; }
            else if (RackSettings::isPedal (id)) part->sub = look.sub;
            else if (kind == RigPart::Kind::amp)
            {
                const auto& A = id == "amp" ? R.amp : R.amp2;
                part->sub = A.source == "nam" ? u->title.fromFirstOccurrenceOf ("/", false, false).trim().replace ("capture missing: ", "Capture missing: ")
                                              : juce::String (juce::CharPointer_UTF8 ("A classic model, or pick a NAM capture"));
            }
            part->setTooltip (kind == RigPart::Kind::stomp ? "Click the footswitch to switch it on or off" : juce::String());
            // the unit's controls move into the part
            while (u->kids.size() > 0)
            {
                auto* kid = u->kids.removeAndReturn (0);
                u->removeChildComponent (kid);
                if (auto* cb = dynamic_cast<juce::ComboBox*> (kid)) part->addMenu (cb);
                else part->addKnob (kid);
            }
            while (u->header.size() > 0)
            {
                auto* b = u->header.removeAndReturn (0);
                u->removeChildComponent (b);
                part->addButton (b);
            }
            if (RackSettings::isPedal (id) && id.getTrailingIntValue() == (int) R.pedals.size() - 1 && (int) R.pedals.size() < RackSettings::kRackPedals) {}
        }
        // + : another pedal, after the others (the AMP RACK holds four)
        if ((int) R.pedals.size() < RackSettings::kRackPedals)
        {
            // (before the amp, after the last stompbox)
            auto* add = new RigPart (RigPart::Kind::addSlot, "+");
            add->setTooltip ("Add a pedal: a boost, overdrive, distortion or fuzz, or a NAM capture of a pedal (up to four here; eight, anywhere in the chain, in AMP FORGE)");
            add->onClick = [this, push, later]
            {
                auto& v = st.riff().rack.pedals;
                if ((int) v.size() >= RackSettings::kRackPedals) return;
                v.push_back ({});
                push ("Added a pedal");
                later();
            };
            rig->add (add);
        }
        units.clear();
        units.add (rig);
        rack.addAndMakeVisible (rig);
    }

    resized();
}

void AmpPanel::RackCanvas::paint (juce::Graphics& g)
{
    for (auto& l : labels)
    {
        g.setColour (Theme::accent.withAlpha (0.85f));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.16f));
        const int tw = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.16f), l.text) + 10;
        g.drawText (l.text, l.area.withWidth (tw), juce::Justification::centredLeft);
        g.setColour (Theme::text.withAlpha (0.12f));
        g.fillRect (l.area.getX() + tw, l.area.getCentreY(), juce::jmax (0, l.area.getWidth() - tw), 1);
    }
    // the guitar's way through: a chevron between one unit and the next
    g.setColour (Theme::text.withAlpha (0.35f));
    for (auto p : arrows)
    {
        juce::Path a;
        a.startNewSubPath ((float) p.x - 2.5f, (float) p.y - 5);
        a.lineTo ((float) p.x + 2.5f, (float) p.y);
        a.lineTo ((float) p.x - 2.5f, (float) p.y + 5);
        g.strokePath (a, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void AmpPanel::paint (juce::Graphics& g)
{
    for (auto& [area, text] : columnHeadings)
    {
        g.setColour (Theme::modern() ? Theme::muted : Theme::ink.withAlpha (0.7f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText (text, area, juce::Justification::centredLeft);
    }
    if (! reampStrip.isEmpty())
    {
        g.setColour (Theme::text.withAlpha (0.08f));
        g.fillRect (reampStrip.withHeight (1).translated (0, -6));
        g.setColour (Theme::text.withAlpha (0.85f));
        g.setFont (Skin::font (12.5f, true));
        g.drawText (Theme::label ("RE-AMP"), reampStrip.withWidth (64), juce::Justification::centredLeft);
    }
}

// ---- RE-AMP
void AmpPanel::LayerIconView::paint (juce::Graphics& g)
{
    if (icon.isNotEmpty()) LayerIcons::draw (g, getLocalBounds().toFloat().reduced (1.0f), icon, ink, Theme::panel.withAlpha (1.0f));
}

void AmpPanel::showReampIcon()
{
    const auto& r = st.riff();
    const int i = reampLayer.getSelectedId() - 1;   // (ALL LAYERS and NO DRY TAKES: no icon)
    reampIcon.icon = i >= 0 && i < r.numLayers() ? LayerIcons::shown (r.mix[(size_t) i].icon, r.names[(size_t) i]) : juce::String();
    reampIcon.ink = Theme::trackColour (juce::jmax (0, i));
    reampIcon.repaint();
}

void AmpPanel::updateReamp()
{
    const auto& r = st.riff();
    const int prev = reampLayer.getSelectedId();
    reampLayer.clear (juce::dontSendNotification);
    int withDry = 0, withoutDry = 0;
    for (int i = 0; i < r.numLayers(); ++i)
    {
        const auto& id = r.takes[(size_t) i];
        if (id.isEmpty()) continue;
        auto it = st.project.takes.find (id);
        if (it == st.project.takes.end()) continue;
        if (it->second.dry != nullptr)
        {   // the layer with its icon, as on its lane
            const auto icon = LayerIcons::shown (r.mix[(size_t) i].icon, r.names[(size_t) i]);
            juce::Image img (juce::Image::ARGB, 40, 40, true);
            {
                juce::Graphics g (img);
                LayerIcons::draw (g, { 2.0f, 2.0f, 36.0f, 36.0f }, icon, Theme::trackColour (i), Theme::panel.withAlpha (1.0f));
            }
            auto pic = std::make_unique<juce::DrawableImage>();
            pic->setImage (img);
            reampLayer.getRootMenu()->addItem (juce::PopupMenu::Item (juce::String (i + 1) + "  " + r.names[(size_t) i].toUpperCase()).setID (i + 1).setImage (std::move (pic)));
            ++withDry;
        }
        else ++withoutDry;
    }
    if (withDry > 1) reampLayer.addItem ("ALL " + juce::String (withDry) + " LAYERS", kAllLayers);
    const bool any = withDry > 0;
    if (any) reampLayer.setSelectedId (reampLayer.indexOfItemId (prev) >= 0 ? prev : reampLayer.getItemId (0), juce::dontSendNotification);
    else reampLayer.setText ("NO DRY TAKES", juce::dontSendNotification);
    showReampIcon();
    reampLayer.setEnabled (any && ! printing);
    hearIt.setEnabled (any && ! printing && reampLayer.getSelectedId() != kAllLayers);
    printBtn.setEnabled (any && ! printing);
    withPlugins.setEnabled (any && ! printing && st.engine.numPlugins() > 0);
    if (hearIt.getToggleState() && (! hearIt.isEnabled() || st.engine.reampPreview() < 0))   // recording ends HEAR IT too
    { hearIt.setToggleState (false, juce::dontSendNotification); st.engine.setReampPreview (-1); }
    reampInfo.setText (printing ? juce::String ("Printing the tone...")
                       : any ? juce::String ("HEAR IT to try tones on a take, PRINT TONE to keep one")
                       : withoutDry > 0 ? juce::String ("These takes were recorded before RiffForge 2.2, without a dry guitar to re-amp")
                       : juce::String ("Record a layer: RiffForge keeps your dry guitar, so you can change its tone later"),
                       juce::dontSendNotification);
}

void AmpPanel::setHearIt (bool on)
{
    const int id = reampLayer.getSelectedId();
    if (! on || id <= 0 || id == kAllLayers)
    {
        st.engine.setReampPreview (-1);
        hearIt.setToggleState (false, juce::dontSendNotification);
        return;
    }
    st.engine.setReampPreview (id - 1);
    if (! st.engine.isPlaying()) st.engine.play (PlayMode::loop, st.selRiff);
    st.say ("Hearing " + st.riff().layerName (id - 1) + " through this tone - change it while it plays, then PRINT TONE to keep it");
}

void AmpPanel::printTone()
{
    auto* riff = st.project.findRiff (st.selRiff);
    if (riff == nullptr || printing) return;
    const int sel = reampLayer.getSelectedId();
    struct Job { int track; juce::String oldId; Take in, out; };
    auto jobs = std::make_shared<std::vector<Job>>();
    for (int i = 0; i < (int) riff->takes.size(); ++i)
    {
        if (sel != kAllLayers && i != sel - 1) continue;
        auto it = st.project.takes.find (riff->takes[(size_t) i]);
        if (it != st.project.takes.end() && it->second.dry != nullptr) jobs->push_back ({ i, it->first, it->second, {} });
    }
    if (jobs->empty()) return;
    // the plugins are copied here (on the message thread), at the take's rate, and used on the background thread
    juce::String pluginError;
    auto plugins = std::make_shared<std::vector<std::unique_ptr<juce::AudioPluginInstance>>>();
    if (withPlugins.getToggleState() && withPlugins.isEnabled())
        *plugins = st.engine.copyPluginChain (jobs->front().in.sampleRate, 512, pluginError);
    const auto rack = riff->rack;
    const double bpm = riff->bpm;
    const auto riffId = riff->id, riffName = riff->name;
    setHearIt (false);
    printing = true;
    updateReamp();
    juce::Thread::launch ([safe = juce::Component::SafePointer<AmpPanel> (this), jobs, plugins, rack, bpm, riffId, riffName, pluginError]
    {
        std::vector<juce::AudioPluginInstance*> chain;
        for (auto& p : *plugins) chain.push_back (p.get());
        juce::String err;
        bool ok = true;
        for (auto& j : *jobs) ok = ok && AudioEngine::reamp (j.in, rack, bpm, chain, j.out, err);
        juce::MessageManager::callAsync ([safe, jobs, plugins, ok, err, riffId, riffName, pluginError]
        {
            plugins->clear();   // plugin instances go on the message thread
            if (safe == nullptr) return;
            auto& self = *safe;
            self.printing = false;
            auto* r = self.st.project.findRiff (riffId);
            if (! ok || r == nullptr) { self.updateReamp(); self.st.say ("Couldn't print the tone: " + err); return; }
            juce::StringArray names;
            for (auto& j : *jobs)
            {
                if (j.track >= (int) r->takes.size() || r->takes[(size_t) j.track] != j.oldId) continue;   // changed meanwhile
                const auto id = newId();
                self.st.project.takes[id] = j.out;
                r->takes[(size_t) j.track] = id;
                names.add (r->layerName (j.track));
            }
            if (! names.isEmpty())
            {
                self.st.history.name ("Re-amp " + names.joinIntoString (", "));
                self.st.changed (R_EDITOR | R_RIFFS);
            }
            self.updateReamp();
            if (names.isEmpty()) return;
            self.st.sayWithUndo ("Re-amped " + names.joinIntoString (", ") + " in " + riffName + (pluginError.isNotEmpty() ? " (" + pluginError + ")" : juce::String()));
        });
    });
}

// The AMP RACK view: the units in signal-flow sections, each section kept on one row when it fits,
// every row filled edge to edge, a label over each section and a chevron between units.
void AmpPanel::layoutRack()
{
    const int avail = juce::jmax (200, view.getWidth() - view.getScrollBarThickness() - 4);
    if (units.size() == 1)
        if (auto* rig = dynamic_cast<RigView*> (units[0]))
        {
            rack.labels.clear(); rack.arrows.clear();
            // all of it in view when the window allows (drawn a little smaller if need be); it scrolls only below that
            const int h = rig->layout (avail, view.getHeight() - 2);
            rig->setBounds (0, 0, avail, h);
            rack.setSize (avail, h);
            return;
        }
    constexpr int gap = 14, unitH = 124, labelH = 16, rowGap = 6;
    static const char* names[] = { "INPUT", "PEDALS", "AMP & CAB", "EFFECTS" };
    auto groupOf = [] (const juce::String& id)
    {
        if (id == "gate" || id == "comp") return 0;
        if (RackSettings::isPedal (id) || id == "add-pedal") return 1;
        if (id == "amp" || id == "cab" || id == "amp2" || id == "cab2") return 2;
        return 3;
    };
    struct Item { Unit* u; int group; int w; };
    std::vector<std::vector<Item>> rows (1);
    int x = 0;
    for (int g = 0; g < 4; ++g)
    {
        std::vector<Item> items;
        for (auto* c : units)
        {
            auto* u = static_cast<Unit*> (c);
            u->setVisible (true);
            if (groupOf (u->getProperties()["block"].toString()) == g) items.push_back ({ u, g, u->preferredWidth() });
        }
        if (items.empty()) continue;
        for (auto& it : items)   // (one after another, a new row when the next won't fit)
        {
            if (x > 0 && x + it.w > avail) { rows.push_back ({}); x = 0; }
            rows.back().push_back (it);
            x += it.w + gap;
        }
    }
    rack.labels.clear(); rack.arrows.clear();
    int y = 0;
    for (auto& row : rows)
    {
        if (row.empty()) continue;
        int used = -gap;
        for (auto& it : row) used += it.w + gap;
        // spread the room left over the row (each unit grows by at most a third; the last row only a little)
        const int extra = &row == &rows.back() ? juce::jmin (avail - used, used / 6) : avail - used;
        int rx = 0;
        for (size_t i = 0; i < row.size(); ++i)
        {
            auto& it = row[i];
            const int grow = juce::jmin (it.w / 3, (int) std::lround ((double) extra * it.w / juce::jmax (1, used)));
            it.u->setBounds (rx, y + labelH, it.w + grow, unitH);
            if (i == 0 || row[i - 1].group != it.group)
            {
                int span = 0;
                for (size_t j = i; j < row.size() && row[j].group == it.group; ++j) span += row[j].w + gap;
                rack.labels.push_back ({ { rx, y, span, labelH - 4 }, names[it.group] });
            }
            if (i > 0) rack.arrows.push_back ({ rx - gap / 2, y + labelH + unitH / 2 });
            rx += it.w + grow + gap;
        }
        // the labels follow the grown units
        for (auto& l : rack.labels)
            if (l.area.getY() == y)
            {
                int right = l.area.getX();
                for (auto& it : row) if (it.u->getX() >= l.area.getX() && l.text == names[it.group]) right = juce::jmax (right, it.u->getRight());
                l.area.setRight (right);
            }
        y += labelH + unitH + rowGap;
    }
    rack.setSize (avail, juce::jmax (y, 100));
    rack.repaint();
}

void AmpPanel::resized()
{
    auto r = getLocalBounds();
    columnHeadings.clear();
    // RE-AMP strip along the bottom
    auto strip = r.removeFromBottom (40).reduced (12, 6);
    reampStrip = strip;
    strip.removeFromLeft (66);
    reampIcon.setBounds (strip.removeFromLeft (26).withSizeKeepingCentre (26, 26)); strip.removeFromLeft (4);
    reampLayer.setBounds (strip.removeFromLeft (170)); strip.removeFromLeft (8);
    hearIt.setBounds (strip.removeFromLeft (90)); strip.removeFromLeft (6);
    printBtn.setBounds (strip.removeFromLeft (110)); strip.removeFromLeft (8);
    withPlugins.setBounds (strip.removeFromLeft (100)); strip.removeFromLeft (8);
    reampInfo.setBounds (strip);

    // the top bar: the preset, comparing, sharing | undo, tones, AMP RACK | AMP FORGE
    auto area = r.reduced (12, 10);
    auto top = area.removeFromTop (28);
    auto place = [&top] (juce::Component& c, int w, bool right = false, int gapAfter = 6)
    {
        c.setBounds (right ? top.removeFromRight (w) : top.removeFromLeft (w));
        if (right) top.removeFromRight (gapAfter); else top.removeFromLeft (gapAfter);
    };
    place (forgeView, 98, true, 0);
    place (rackView, 90, true, 14);
    place (myTonesBtn, 84, true);
    place (browseBtn, 84, true, 14);
    place (redoBtn, 52, true, 4);
    place (undoBtn, 52, true, 14);
    place (presets, juce::jlimit (110, 180, top.getWidth() - 380));
    place (savePresetBtn, 52);
    place (reloadBtn, 78, false, 14);
    place (loadA, 30, false, 4);
    place (loadB, 30, false, 4);
    place (storeBtn, 58, false, 14);
    place (toAll, juce::jmin (96, juce::jmax (0, top.getWidth())));
    area.removeFromTop (8);
    if (forge) { forgeHint.setBounds (area.removeFromTop (18)); area.removeFromTop (4); }
    if (customNote.isVisible())   // a Forge chain, in the AMP RACK view
    {
        auto box = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 640), 120);
        customNote.setBounds (box.removeFromTop (60));
        auto b = box.removeFromTop (30).withSizeKeepingCentre (400, 30);
        openForge.setBounds (b.removeFromLeft (170));
        b.removeFromLeft (10);
        standardOrder.setBounds (b);
        return;
    }
    if (forge)
    {
        // the chain on top, the clicked block's knobs under it
        // (both grow with the window: on a full screen the cards get bigger and the knobs are scaled up)
        chainView->setBounds (area.removeFromTop (juce::jlimit (130, 380, juce::jmin (area.getHeight() - 138, (int) (area.getHeight() * 0.5f)))));
        area.removeFromTop (10);
        view.setBounds (area);
        const int avail = view.getWidth() - view.getScrollBarThickness() - 4;
        int rackH = 134;
        for (auto* u : units)
        {
            auto* unit = static_cast<Unit*> (u);
            const bool shown = unit->getProperties()["block"].toString() == forgeSel;
            unit->setVisible (shown);
            unit->setTransform ({});
            if (! shown) continue;
            const int pw = unit->preferredWidth();
            const float s = juce::jlimit (1.0f, 2.0f, juce::jmin ((float) (avail - 20) / (float) pw, (float) (view.getHeight() - 8) / 130.0f));
            unit->setBounds (0, 0, pw, 130);
            // centred in the room under the chain (a little above the middle)
            const float spare = juce::jmax (0.0f, (float) view.getHeight() - 4 - 130.0f * s);
            unit->setTransform (juce::AffineTransform::scale (s).translated ((float) juce::jmax (0, (int) ((float) avail - (float) pw * s) / 2), std::floor (spare * 0.4f)));
            rackH = (int) std::ceil (130.0f * s + spare * 0.4f) + 4;
        }
        rack.labels.clear(); rack.arrows.clear();
        rack.setSize (juce::jmax (avail, 100), rackH);
        return;
    }
    for (auto* u : units) u->setTransform ({});
    view.setBounds (area);
    layoutRack();
}

// ================================================================ PluginPanel
namespace
{
struct ClosingWindow : juce::DocumentWindow
{
    ClosingWindow (const juce::String& name, std::function<void()> onClose)
        : DocumentWindow (name, Theme::panel, DocumentWindow::closeButton), closeFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
    }
    void closeButtonPressed() override { if (closeFn) closeFn(); }
    std::function<void()> closeFn;
};

struct PluginRow : juce::Component
{
    PluginRow (AppState& s, int i, std::function<void()> edit, std::function<void()> remove) : st (s), index (i)
    {
        auto* p = st.engine.plugin (i);
        name = p ? p->getName() : "?";
        maker = p ? p->getPluginDescription().manufacturerName + "  " + p->getPluginDescription().pluginFormatName : "";
        active.setToggleState (! st.engine.isPluginBypassed (i), juce::dontSendNotification);
        active.setTooltip (TRANS ("On / bypassed"));
        active.onClick = [this] { st.engine.setPluginBypassed (index, ! active.getToggleState()); st.changed (0, false); repaint(); };
        editBtn.onClick = edit;
        removeBtn.onClick = remove;
        upBtn.onClick = [this] { st.engine.movePlugin (index, index - 1); st.changed (0, false); };
        downBtn.onClick = [this] { st.engine.movePlugin (index, index + 1); st.changed (0, false); };
        upBtn.setEnabled (i > 0);
        downBtn.setEnabled (i + 1 < st.engine.numPlugins());
        for (auto* b : { &editBtn, &removeBtn, &upBtn, &downBtn }) { small (*b); addAndMakeVisible (b); }
        addAndMakeVisible (active);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0, 2);
        g.setColour (Theme::panel); g.fillRoundedRectangle (r, 10);
        g.setColour (Theme::line2); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
        g.drawText (juce::String (index + 1), 12, 0, 20, getHeight(), juce::Justification::centredLeft);
        g.setColour (active.getToggleState() ? Theme::text : Theme::muted); g.setFont (Skin::font (14.0f, true));
        g.drawText (name, 34, 0, 300, getHeight(), juce::Justification::centredLeft);
        g.setColour (Theme::muted); g.setFont (Skin::font (12.0f));
        g.drawText (maker, 340, 0, 260, getHeight(), juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 10);
        removeBtn.setBounds (r.removeFromRight (70)); r.removeFromRight (6);
        downBtn.setBounds (r.removeFromRight (54)); r.removeFromRight (4);
        upBtn.setBounds (r.removeFromRight (44)); r.removeFromRight (10);
        editBtn.setBounds (r.removeFromRight (90)); r.removeFromRight (10);
        active.setBounds (r.removeFromRight (34).withSizeKeepingCentre (30, 16));
    }
    AppState& st; int index; juce::String name, maker;
    LedToggle active; juce::TextButton editBtn { TRANS ("Open editor") }, removeBtn { TRANS ("Remove") }, upBtn { TRANS ("Up") }, downBtn { TRANS ("Down") };
};
}

PluginPanel::PluginPanel (AppState& s) : st (s)
{
    addAndMakeVisible (addBtn); addAndMakeVisible (scanBtn); addAndMakeVisible (info);
    addBtn.getProperties().set ("bold", true);
    small (scanBtn);
    info.setColour (juce::Label::textColourId, Theme::muted);
    info.setFont (juce::FontOptions (13.0f));
    addBtn.onClick = [this] { showAddMenu(); };
    scanBtn.onClick = [this] { showScanner(); };
    st.engine.knownPlugins.addChangeListener (this);
    rebuild();
}

PluginPanel::~PluginPanel()
{
    st.engine.knownPlugins.removeChangeListener (this);
    closeAllEditors();
}

void PluginPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (auto xml = st.engine.knownPlugins.createXml()) { st.props.getUserSettings()->setValue ("pluginList", xml.get()); st.props.saveIfNeeded(); }
    rebuild();
}

void PluginPanel::closeAllEditors() { editors.clear(); }

void PluginPanel::rebuild()
{
    rows.clear();
    for (int i = 0; i < st.engine.numPlugins(); ++i)
    {
        auto* p = st.engine.plugin (i);
        auto* row = rows.add (new PluginRow (st, i,
            [this, i] { openEditor (i); },
            [this, i, p]
            {
                editors.erase (p);
                st.history.park (st.engine.pluginState (i));   // (so undo can load it again as it was)
                st.engine.removePlugin (i);
                st.changed (0, false);
            }));
        addAndMakeVisible (row);
    }
    const int known = st.engine.knownPlugins.getNumTypes();
    info.setText (juce::String (st.engine.numPlugins()) + " plugin(s) in the chain after the built-in rack.   "
                  + (known ? juce::String (known) + " plugins found on this computer." : juce::String ("No plugins scanned yet - click \"Scan for plugins...\" first.")),
                  juce::dontSendNotification);
    resized();
    repaint();
}

void PluginPanel::paint (juce::Graphics& g)
{
    if (rows.isEmpty())
    {
        g.setColour (Theme::muted);
        g.setFont (Skin::font (14.0f));
        g.drawFittedText ("Your guitar runs through: Input  ->  Built-in rack  ->  [your plugins]  ->  Track\n"
                          "Add amp sims, pedals or reverbs (" + pluginFormats() + "). "
                          "To use only a plugin amp, pick the \"DI (No Amp)\" preset on the Amp tab.",
                          getLocalBounds().reduced (14).withTrimmedTop (50), juce::Justification::topLeft, 3);
    }
}

void PluginPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (28);
    addBtn.setBounds (top.removeFromLeft (130)); top.removeFromLeft (8);
    scanBtn.setBounds (top.removeFromLeft (150)); top.removeFromLeft (14);
    info.setBounds (top);
    r.removeFromTop (10);
    for (auto* row : rows) row->setBounds (r.removeFromTop (48));
}

void PluginPanel::showAddMenu()
{
    chooseEffect (addBtn, [this] (const juce::PluginDescription& desc)
    {
        st.say ("Loading " + desc.name + "...");
        st.engine.addPlugin (desc, [this, desc] (juce::String err)
        {
            if (err.isNotEmpty()) { st.say (err); return; }
            st.changed (0, false);
            st.say ("Added " + desc.name);
            openEditor (st.engine.numPlugins() - 1);
        });
    });
}

void PluginPanel::chooseEffect (juce::Component& anchor, std::function<void (const juce::PluginDescription&)> picked)
{
    menuPlugins.clear();
    for (auto& d : st.engine.knownPlugins.getTypes()) if (! d.isInstrument) menuPlugins.add (d);
    menuPlugins = PluginScan::forMenus (menuPlugins);   // (64-bit plugins preferred: not the 32-bit copy of one that's there in 64 bits)
    if (menuPlugins.isEmpty()) { showScanner(); st.say ("Scan for plugins first"); return; }
    juce::PopupMenu m;
    juce::KnownPluginList::addToMenu (m, PluginScan::withMenuNames (menuPlugins), juce::KnownPluginList::sortByManufacturer);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor), [this, picked] (int result)
    {
        const int idx = juce::KnownPluginList::getIndexChosenByMenu (menuPlugins, result);
        if (idx >= 0 && picked) picked (menuPlugins[idx]);
    });
}

void PluginPanel::showScanner()
{
    if (scanner) { scanner->toFront (true); return; }
    auto dead = st.props.getUserSettings()->getFile().getSiblingFile ("RecentlyCrashedPluginsList");
    scanner = std::make_unique<ClosingWindow> ("Plugins on this computer", [this]
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PluginPanel> (this)] { if (sp) sp->scanner.reset(); });
    });
    auto* list = new juce::PluginListComponent (st.engine.formatManager, st.engine.knownPlugins, dead, st.props.getUserSettings(), true);
    // As big as fits on this screen, so the whole list shows (it scrolls when it's longer).
    auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                    ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea : juce::Rectangle<int> (0, 0, 1280, 800);
    if (auto* top = getTopLevelComponent())
        if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (top->getScreenBounds())) area = d->userArea;
    const int w = juce::jmin (980, area.getWidth() - 80), h = juce::jmin (720, area.getHeight() - 100);
    list->setSize (w, h);
    scanner->setContentOwned (list, true);
    scanner->setResizable (true, true);
    scanner->setResizeLimits (520, 320, area.getWidth(), area.getHeight());
    scanner->setBounds (juce::Rectangle<int> (w, h).withCentre (area.getCentre()));
    scanner->setVisible (true);
}

void PluginPanel::openEditor (int i) { openProcessorEditor (st.engine.plugin (i)); }

void PluginPanel::openProcessorEditor (juce::AudioProcessor* p)
{
    if (! p) return;
    if (auto it = editors.find (p); it != editors.end()) { it->second->toFront (true); return; }
    auto w = std::make_unique<ClosingWindow> (p->getName(), [this, p]
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PluginPanel> (this), p] { if (sp) sp->editors.erase (p); });
    });
    juce::AudioProcessorEditor* ed = p->hasEditor() ? p->createEditorIfNeeded() : nullptr;
    if (! ed) ed = new juce::GenericAudioProcessorEditor (*p);
    w->setContentOwned (ed, true);
    w->setResizable (ed->isResizable(), false);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    editors[p] = std::move (w);
}

// ================================================================ DrumPanel
// 2.4.6: KIT MIXER: a fader for each part of the kit, and the room. Saved with the song.
namespace
{
class KitMixer : public juce::Component
{
public:
    explicit KitMixer (AppState& s) : st (s)
    {
        static const char* names[] { "KICK", "SNARE", "HATS", "TOMS", "CYMBALS" };
        const bool plugin = st.project.drumKit == Kits::pluginKit;
        for (int g = 0; g <= Lane::mixCount; ++g)
        {
            auto* f = faders.add (new juce::Slider (juce::Slider::LinearVertical, juce::Slider::TextBoxBelow));
            auto* l = labels.add (new juce::Label ({}, g < Lane::mixCount ? names[g] : "ROOM"));
            l->setJustificationType (juce::Justification::centred);
            l->setFont (Skin::font (11.0f, true));
            l->setColour (juce::Label::textColourId, Theme::text);
            if (g < Lane::mixCount)
            {
                f->setRange (-12.0, 12.0, 0.5);   // (0 dB in the middle, at the fader's mark)
                f->setDoubleClickReturnValue (true, 0.0);
                f->setTextValueSuffix (" dB");
                f->setValue (juce::jlimit (-12.0f, 12.0f, st.project.kitMix[(size_t) g]), juce::dontSendNotification);
                f->onValueChange = [this, g, f] { st.project.kitMix[(size_t) g] = (float) f->getValue(); st.changed (0); };
                f->setTooltip ("12 dB softer to 12 dB louder. Double-click: back to 0 dB.");
                f->setEnabled (! plugin);
            }
            else
            {
                f->setRange (0.0, 1.0, 0.01);
                f->setDoubleClickReturnValue (true, 0.35);
                f->setValue (st.project.drumRoomLevel, juce::dontSendNotification);
                f->onValueChange = [this, f] { st.project.drumRoomLevel = (float) f->getValue(); st.changed (R_DRUMS); };
                f->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
                f->updateText();
                f->setEnabled (st.project.drumRoom != juce::String ("dry") && ! plugin);
            }
            f->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
            addAndMakeVisible (f); addAndMakeVisible (l);
        }
        reset.setButtonText (TRANS ("RESET"));
        reset.setTooltip (TRANS ("All the kit's faders back to 0 dB"));
        reset.onClick = [this] { for (int g = 0; g < Lane::mixCount; ++g) faders[g]->setValue (0.0, juce::sendNotificationSync); };
        reset.setEnabled (! plugin);
        addAndMakeVisible (reset);
        note.setText (plugin ? "The drum plugin has a mixer of its own: open it with OPEN PLUGIN."
                             : "Each part of the kit, louder or softer. For this song.", juce::dontSendNotification);
        note.setFont (Skin::font (11.0f, false));
        note.setColour (juce::Label::textColourId, Theme::muted);
        note.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (note);
        setSize (6 * 70 + 20, 300);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        note.setBounds (r.removeFromTop (20));
        auto bottom = r.removeFromBottom (26);
        reset.setBounds (bottom.withSizeKeepingCentre (90, 24));
        r.removeFromBottom (6);
        const int w = r.getWidth() / faders.size();
        for (int g = 0; g < faders.size(); ++g)
        {
            auto c = r.removeFromLeft (w);
            labels[g]->setBounds (c.removeFromTop (18));
            faders[g]->setBounds (c.reduced (6, 2));
        }
    }
private:
    AppState& st;
    juce::OwnedArray<juce::Slider> faders;
    juce::OwnedArray<juce::Label> labels;
    juce::TextButton reset;
    juce::Label note;
};
}

std::unique_ptr<juce::Component> makeKitMixer (AppState& st) { return std::make_unique<KitMixer> (st); }

DrumPanel::DrumPanel (AppState& s) : st (s)
{
    swing = std::make_unique<Knob> ("Swing", 0.0, 1.0, 0.05, 0.0, [] (double v) { return juce::String ((int) std::lround (v * 100)) + "%"; }, Knob::black);
    intensity = std::make_unique<Knob> ("Intensity", 0.0, 1.0, 0.01, 0.5, [] (double v)
    {
        const int n = (int) std::lround ((v - 0.5) * 10.0);   // -5 .. +5
        return n == 0 ? juce::String ("As written") : n < 0 ? "Softer " + juce::String (n) : "Harder +" + juce::String (n);
    }, Knob::black);
    intensity->slider.setTooltip ("How hard the drummer plays this riff. Turn it down for softer, simpler drums (no ghost notes, 8ths on the hats, "
                           "no open hats or toms); up for louder, busier drums (accents on the beat, fuller hats, a crash on every bar). "
                           "In the middle the pattern plays as written. Double-click to go back to the middle.");
    variation = std::make_unique<Knob> ("Variation", 0.0, 1.0, 0.1, 0.0, [] (double v)
    {
        const int n = (int) std::lround (v * 10.0);
        return n == 0 ? juce::String ("Off") : juce::String (n);
    }, Knob::black);
    variation->slider.setTooltip ("How much each pass of the riff varies, like a real drummer: an extra kick, ghost notes, an open hat, "
                                  "now and then a little fill. Off: the same every time. The first pass always plays as written.");
    volume = std::make_unique<Knob> ("Volume", 0.0, Riff::maxDrumVolume, 0.01, 0.8, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; }, Knob::black);
    for (auto* c : std::initializer_list<juce::Component*> { &enabled, &style, &unit, &partBox, &kit, &length, &importBtn, &aiBtn, &compactBtn, &gridRes, &room, &roomLevel, swing.get(), intensity.get(), variation.get(), volume.get(), &crash, &fill, &songFill, &reset, &copyAll, &moreKits, &grid }) addAndMakeVisible (c);
    partBox.getProperties().set ("lcd", true);
    for (int i = 0; i < DrumParts::names().size(); ++i) partBox.addItem (DrumParts::names()[i].toUpperCase(), i + 1);
    partBox.setTooltip ("PART: the part of the song the drummer plays, made from the session's groove: a sparse Intro, the Verse groove, "
                        "a bigger Chorus on the ride, a half-time Bridge, a heavy Breakdown with crashes, a one-bar Fill, or an Ending");
    partBox.onChange = [this] { if (partBox.getSelectedId() > 0) choosePart (DrumParts::names()[partBox.getSelectedId() - 1]); };

    DrumPatterns::get().addChangeListener (this);
    style.setTooltip (TRANS ("Pick a pattern by genre. Real drummers' grooves (Groove MIDI Dataset) and RiffForge's own; numbers show the tempo they were played at"));
    length.getProperties().set ("lcd", true);
    length.addItem (TRANS ("1 BAR"), 1); length.addItem (TRANS ("2 BARS"), 2); length.addItem (TRANS ("4 BARS"), 4); length.addItem (TRANS ("WHOLE RIFF"), 99);
    length.setTooltip ("How long the pattern is before it repeats. WHOLE RIFF: a part as long as the riff (up to 64 bars), "
                       "for fills and changes anywhere in it; it follows the riff's length. Long parts show 4 bars at a time");
    length.onChange = [this] { setLength (length.getSelectedId()); };
    importBtn.setTooltip (TRANS ("Add your own MIDI drum grooves (.mid). General MIDI drum notes; the main groove is found and looped"));
    importBtn.onClick = [this] { importMidi(); };
    aiBtn.setTooltip (TRANS ("Play a riff, and the AI Drummer writes a drum part that follows it"));
    aiBtn.onClick = [this] { showAiDrummer(); };
    // 2.4.6: COMPACT folds the 16 lanes back to the seven of before (kept in the app's settings)
    grid.compact = st.props.getUserSettings()->getBoolValue ("drumGridCompact", false);
    compactBtn.setClickingTogglesState (true);
    compactBtn.setToggleState (grid.compact, juce::dontSendNotification);
    compactBtn.setTooltip (TRANS ("COMPACT: the seven drum lanes of before (crashes, toms and hats each on one lane). Off: every drum on a lane of its own"));
    fillGridRes (4);
    groupingBox.setTooltip ("BEAT GROUPING (x/8 and x/16): how the beats bunch up, e.g. 2+2+3 for a 7/8. The click accents the first beat of each group, "
                            "the grid shades them, and x/8 grooves are written to them. Pick \"Click on the groups only\" to count a 6/8 in two");
    groupingBox.onChange = [this]
    {
        auto& r = st.riff();
        const int id = groupingBox.getSelectedId();
        if (id == 900 || id == 901) { r.clickGroups = id == 901; st.changed (0); fillGrouping(); return; }
        const auto choices = groupingChoices (r.beatsPerBar);
        if (id < 1 || id > (int) choices.size()) return;
        const auto text = groupingText (choices[(size_t) id - 1]);
        r.grouping = id == 1 ? juce::String() : text;
        st.history.name ("Beat grouping " + text + " in " + r.name);
        st.changed (R_DRUMS | R_EDITOR);
    };
    addChildComponent (groupingBox);
    gridRes.setTooltip (TRANS ("GRID: the steps of this riff's drum part. 16ths, 8th-note triplets (for shuffles and 6/8 feels), 16th-note triplets, or 32nds for fast fills and rolls. Hits move to the nearest step"));
    gridRes.onChange = [this]
    {
        auto& d = st.riff().drums;
        const int res = gridRes.getSelectedId();
        if (res <= 0 || res == d.res) return;
        setGridRes (d, res);
        d.style = "Custom";
        grid.firstBar = 0;
        st.changed (R_DRUMS | R_EDITOR);
    };
    compactBtn.onClick = [this]
    {
        grid.compact = compactBtn.getToggleState();
        st.props.getUserSettings()->setValue ("drumGridCompact", grid.compact);
        grid.repaint(); resized();   // (fewer rows: may not need to scroll)
    };
    // the room the drummer plays in (for the whole song)
    room.getProperties().set ("lcd", true);
    for (int i = 0; i < (int) DrumRoom::rooms().size(); ++i)
    {
        const auto& d = DrumRoom::rooms()[(size_t) i];
        juce::PopupMenu::Item it (d.name);
        it.itemID = i + 1;
        it.shortcutKeyDescription = d.about;
        room.getRootMenu()->addItem (it);
    }
    room.setTooltip ("The room the drums are played in: a garage rings, a booth is tight, a hall is big. For the whole song. "
                     "(A drum plugin uses its own rooms.)");
    room.onChange = [this]
    {
        const int i = room.getSelectedId() - 1;
        if (i < 0 || i >= (int) DrumRoom::rooms().size()) return;
        st.project.drumRoom = DrumRoom::rooms()[(size_t) i].id;
        roomLevel.setEnabled (st.project.drumRoom != juce::String ("dry"));
        st.changed (R_DRUMS);
    };
    roomLevel.setSliderStyle (juce::Slider::LinearHorizontal);
    roomLevel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    roomLevel.setRange (0.0, 1.0, 0.01);
    roomLevel.setDoubleClickReturnValue (true, 0.35);
    roomLevel.setTooltip (TRANS ("How much of the room you hear (double-click for the default)"));
    roomLevel.onValueChange = [this] { st.project.drumRoomLevel = (float) roomLevel.getValue(); st.changed (0); };
    kit.getProperties().set ("lcd", true);
    kit.setTooltip (TRANS ("The drum kit the Virtual Drummer plays, for the whole song"));
    moreKits.setTooltip (TRANS ("Download more drum kits, or delete ones you don't use"));
    mixerBtn.setTooltip (TRANS ("KIT MIXER: the kick, snare, hats, toms, cymbals and room, each louder or softer (for this song)"));
    mixerBtn.onClick = [this] { juce::CallOutBox::launchAsynchronously (std::make_unique<KitMixer> (st), mixerBtn.getScreenBounds(), nullptr); };
    humanize = std::make_unique<Knob> ("Humanize", 0.0, 1.0, 0.1, 0.0, [] (double v)
    {
        const int n = (int) std::lround (v * 10.0);
        return n == 0 ? juce::String ("Off") : juce::String (n);
    }, Knob::black);
    humanize->slider.setTooltip ("Plays like a person, not a machine: each hit a touch early or late, a touch softer or harder "
                                 "(the kick and snare stay tighter than the hats and cymbals). Off: right on the grid.");
    humanize->onChange = [this] (double v) { st.riff().drums.humanize = (float) v; st.changed (0); };
    addAndMakeVisible (*humanize); addAndMakeVisible (mixerBtn);
    moreKits.onClick = [this] { if (onMoreKits) onMoreKits(); };
    KitLibrary::get().addChangeListener (this);
    kit.onChange = [this]
    {
        const int sel = kit.getSelectedId();
        if (sel == 900)       // "Get more kits..."
        {
            fillKitList();
            if (onMoreKits) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<DrumPanel> (this)] { if (sp && sp->onMoreKits) sp->onMoreKits(); });
            return;
        }
        if (sel == 901)       // "Drum plugin..."
        {
            fillKitList();
            if (onChooseDrumPlugin) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<DrumPanel> (this)] { if (sp && sp->onChooseDrumPlugin) sp->onChooseDrumPlugin(); });
            return;
        }
        const auto name = kitIds[sel - 1];
        if (name.isEmpty() || name == st.project.drumKit) return;
        const bool wasPlugin = st.project.drumKit == Kits::pluginKit;
        st.project.drumKit = name;
        if (wasPlugin && onDrumPluginOff) onDrumPluginOff();
        st.changed (R_DRUMS);
        repaint();
    };
    openPlugin.setTooltip (TRANS ("Show the drum plugin's window (pick its kit there)"));
    notesBtn.setTooltip (TRANS ("Which MIDI note each drum sends to the plugin (General MIDI by default)"));
    openPlugin.onClick = [this] { if (onOpenDrumPlugin) onOpenDrumPlugin(); };
    testBtn.setTooltip (TRANS ("Play a kick, snare and hi-hat through the drum plugin now"));
    testBtn.onClick = [this]
    {
        if (! st.engine.hasDrumPlugin()) { st.say ("The drum plugin isn't loaded"); return; }
        if (! st.engine.isAudioOpen()) { st.say ("No audio device is open - check SETTINGS"); return; }
        st.engine.testDrumPlugin();
        st.say ("Sent kick, snare and hi-hat on MIDI channel " + juce::String (st.project.drumMidiChannel)
                + ". No sound? Check NOTES... and the plugin's MIDI channel.");
    };
    addChildComponent (testBtn);
    notesBtn.onClick = [this] { showNoteMap(); };
    addChildComponent (openPlugin);
    addChildComponent (notesBtn);
    style.getProperties().set ("lcd", true);
    unit.getProperties().set ("lcd", true);
    for (auto* b : { &crash, &fill, &songFill }) { b->getProperties().set ("led", true); b->setClickingTogglesState (true); }
    unit.addItem (TRANS ("16TH SWING"), 16); unit.addItem (TRANS ("8TH SHUFFLE"), 8);

    enabled.setTooltip (TRANS ("Drums on/off for this riff"));
    enabled.onClick = [this] { st.riff().drums.enabled = enabled.getToggleState(); st.changed (R_EDITOR); repaint(); };
    style.onChange = [this]
    {
        const int id = style.getSelectedId();
        auto later = [this] (std::function<void (DrumPanel&)> f)
        {
            // menu actions run after the combo has closed (they can open windows)
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<DrumPanel> (this), f] { if (sp) { sp->fillPatternList(); f (*sp); } });
        };
        if (id >= 1 && id <= (int) shownPatterns.size()) { choosePattern (shownPatterns[(size_t) id - 1]); return; }
        if (id == 9001) later ([] (DrumPanel& p) { p.importMidi(); });
        else if (id == 9002) later ([] (DrumPanel& p) { p.saveAsMine(); });
        else if (id == 9003) later ([] (DrumPanel& p) { p.exportMidi(); });
        else if (id == 9005) later ([] (DrumPanel& p) { p.exportSongMidi(); });
        else if (id == 9006) later ([] (DrumPanel& p) { p.drumsFromAudio(); });
        else if (id == 9007) later ([] (DrumPanel& p) { p.getMoreGrooves(); });
        else if (id == 9008) later ([] (DrumPanel& p) { p.importInstantDrummer(); });
        else if (id == 9009) later ([] (DrumPanel& p) { p.importSongMidi(); });
        else if (id == 9010) later ([] (DrumPanel& p) { p.importHydrogen(); });
        else if (id == 9011) later ([] (DrumPanel& p) { p.importGuitarPro(); });
        else if (id == 9004)
        {
            const auto pid = st.riff().drums.patternId, name = st.riff().drums.style;
            later ([pid, name] (DrumPanel& p)
            {
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete \"" + name + "\"?",
                    "It's removed from My Patterns. Riffs that use it keep playing it.", "DELETE", "KEEP", &p,
                    juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<DrumPanel> (&p), pid, name] (int r)
                    {
                        if (r == 1 && DrumPatterns::get().removeUser (pid) && sp) sp->st.say ("Deleted " + name + " from My Patterns");
                    }));
            });
        }
        else if (id != 9999) fillPatternList();
    };
    swing->onChange = [this] (double v) { st.riff().drums.swing = (float) v; st.changed (0); };
    volume->onChange = [this] (double v) { st.riff().drumVolume = (float) v; st.changed (0); };
    intensity->onChange = [this] (double v) { st.riff().drums.intensity = (float) v; st.changed (R_EDITOR); };
    variation->onChange = [this] (double v) { st.riff().drums.variation = (float) v; st.changed (0); };
    // FEEL is how SWING moves the notes, so with SWING at 0 it changed nothing: picking one then
    // turns SWING up so it's heard
    unit.onChange = [this]
    {
        auto& d = st.riff().drums;
        d.unit = unit.getSelectedId();
        if (d.swing < 0.05f)
        {
            d.swing = 0.5f;
            swing->setValue (d.swing);
            st.say (juce::String (d.unit == 8 ? "8th shuffle" : "16th swing") + ": SWING turned up to 50% so you hear it (FEEL is how SWING moves the notes)");
        }
        st.changed (0);
    };
    unit.setTooltip (TRANS ("How SWING moves the notes: 16th swing, or an 8th-note shuffle. Turn SWING up to hear it."));
    crash.onClick = [this] { st.riff().drums.crashOnStart = crash.getToggleState(); st.changed (0); };
    fill.onClick = [this] { st.riff().drums.fill = fill.getToggleState(); st.changed (0); };
    songFill.setTooltip (TRANS ("In the song: a fill on the last bar before a different riff or the next block (not on every repeat inside a block), and a crash on the first beat after it. Right-click a riff in the song to leave one change plain"));
    songFill.onClick = [this] { st.riff().drums.songFills = songFill.getToggleState(); st.changed (0); };
    reset.setTooltip (TRANS ("Undo your edits: back to the pattern as it came"));
    reset.onClick = [this]
    {
        auto& d = st.riff().drums;
        auto p = DrumPatterns::get().find (d.patternId);
        if (! p) p = DrumPatterns::get().findByName (d.style);
        if (! p) p = DrumPatterns::get().find ("rf:rock");
        if (p) p->applyTo (d, st.riff().beatsPerBar);
        st.changed (R_DRUMS | R_EDITOR);
    };
    copyAll.onClick = [this]
    {
        const auto d = st.riff().drums;
        for (auto& r : st.project.riffs) { r.drums = d; resizeToBeats (r.drums, r.beatsPerBar); fitWholeRiff (r.drums, r.bars); }   // each riff keeps its own metre (and length, for WHOLE RIFF)
        st.changed (R_EDITOR);
        st.say ("Drum part copied to all riffs");
    };
    grid.onEdit = [this]
    {
        if (st.riff().drums.style != "Custom") { st.riff().drums.style = "Custom"; fillPatternList(); }
        st.changed (R_EDITOR);
        repaint();
    };
    // 2.4.6: the left column scrolls when the window is too short for it (a plugin kit adds two rows)
    colBox.painter = [this] (juce::Graphics& g) { paintColumnLabels (g); };
    for (auto* c : std::initializer_list<juce::Component*> { &kit, &mixerBtn, &moreKits, &reset, &copyAll, &crash, &fill, &songFill, &unit }) colBox.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &openPlugin, &notesBtn, &testBtn }) colBox.addChildComponent (c);
    gridView.setViewedComponent (&grid, false);
    gridView.setScrollBarsShown (true, false);
    gridView.setScrollBarThickness (8);
    addAndMakeVisible (gridView);
    colView.setViewedComponent (&colBox, false);
    colView.setScrollBarsShown (true, false);
    colView.setScrollBarThickness (8);
    addAndMakeVisible (colView);
    // KIT MIXER: lit like MIX DOWN, with a fader mark, right under the kit it mixes
    mixerBtn.getProperties().set ("hot", true);
    mixerBtn.getProperties().set ("icon", "mixer");
    mixerBtn.getProperties().set ("bold", true);
    rebuild();
}

void DrumPanel::rebuild()
{
    auto& d = st.riff().drums;
    enabled.setToggleState (d.enabled, juce::dontSendNotification);
    fillKitList();
    fillPatternList();
    for (int i = 0; i < (int) DrumRoom::rooms().size(); ++i)
        if (st.project.drumRoom == DrumRoom::rooms()[(size_t) i].id) room.setSelectedId (i + 1, juce::dontSendNotification);
    roomLevel.setValue (st.project.drumRoomLevel, juce::dontSendNotification);
    roomLevel.setEnabled (st.project.drumRoom != juce::String ("dry"));
    length.setSelectedId (d.wholeRiff ? 99 : d.bars == 2 || d.bars == 4 ? d.bars : 1, juce::dontSendNotification);
    fillGridRes (st.riff().beatUnit);
    gridRes.setSelectedId (d.res, juce::dontSendNotification);
    fillGrouping();
    grid.firstBar = juce::jlimit (0, juce::jmax (0, d.bars - 1), grid.firstBar - grid.firstBar % grid.perPage());
    if (! grid.paged()) grid.firstBar = 0;
    swing->setValue (d.swing);
    intensity->setValue (d.intensity);
    variation->setValue (d.variation);
    humanize->setValue (d.humanize);
    volume->setValue (st.riff().drumVolume);
    {   // PART: for a session from the library (not an imported, transcribed or edited-from-nothing part)
        const bool session = d.patternId.isNotEmpty() && DrumPatterns::get().find (d.patternId).has_value();
        partBox.setEnabled (session);
        const int at = DrumParts::names().indexOf (d.part.isEmpty() ? juce::String ("Verse") : d.part);
        if (session) partBox.setSelectedId (at + 1, juce::dontSendNotification);
        else partBox.setText ("-", juce::dontSendNotification);
    }
    unit.setSelectedId (d.unit == 8 ? 8 : 16, juce::dontSendNotification);
    crash.setToggleState (d.crashOnStart, juce::dontSendNotification);
    fill.setToggleState (d.fill, juce::dontSendNotification);
    songFill.setToggleState (d.songFills, juce::dontSendNotification);
    grid.repaint();
    if (getWidth() > 0) resized();   // (2.4.6: the riff's rows and bars decide whether the grid scrolls)
    repaint();
}

DrumPanel::~DrumPanel()
{
    KitLibrary::get().removeChangeListener (this);
    DrumPatterns::get().removeChangeListener (this);
}

void DrumPanel::fillPatternList()
{
    // Genres as sub-menus, each with the patterns that fit this riff's time signature
    auto& d = st.riff().drums;
    const int beats = st.riff().beatsPerBar, beatUnit = st.riff().beatUnit;
    style.clear (juce::dontSendNotification);
    shownPatterns.clear();
    auto* root = style.getRootMenu();
    int selected = 0, g = 0;
    for (auto& genre : DrumPatterns::genres())
    {
        ++g;
        auto list = DrumPatterns::get().inGenre (genre, beats, beatUnit);
        if (genre == "My Patterns" && list.empty()) continue;
        juce::PopupMenu sub;
        for (auto& p : list)
        {
            shownPatterns.push_back (p);
            juce::PopupMenu::Item it (p.name);
            it.itemID = (int) shownPatterns.size();
            juce::StringArray info;
            if (p.bpm > 0) info.add (juce::String (p.bpm) + " BPM");
            if (p.bars > 1) info.add (juce::String (p.bars) + " bars");
            if (p.swing > 0.05f) info.add (p.unit == 8 ? "shuffle" : "swing");
            it.shortcutKeyDescription = info.joinIntoString ("  ");
            if (p.id == d.patternId && d.style != "Custom") { it.isTicked = true; selected = it.itemID; }
            sub.addItem (it);
        }
        if (list.empty())
            sub.addItem (juce::PopupMenu::Item ("No " + st.riff().meterText() + " patterns here yet").setID (8000 + g).setEnabled (false));
        const bool current = d.genre == genre && d.style != "Custom";
        root->addSubMenu (genre + "  (" + juce::String ((int) list.size()) + ")", sub, true, nullptr, current);
    }
    // downloaded packs (2.4.2): each in its own sub-menu, its patterns by genre
    {
        int pk = 0;
        for (auto& pack : DrumPatterns::get().installedPacks())
        {
            ++pk;
            const auto list = DrumPatterns::get().inPack (pack.id, beats, beatUnit);
            juce::PopupMenu packMenu;
            std::map<juce::String, juce::PopupMenu> byGenre;
            bool current = false;
            for (auto& p : list)
            {
                shownPatterns.push_back (p);
                juce::PopupMenu::Item it (p.name);
                it.itemID = (int) shownPatterns.size();
                juce::StringArray info;
                if (p.bpm > 0) info.add (juce::String (p.bpm) + " BPM");
                if (p.bars > 1) info.add (juce::String (p.bars) + " bars");
                it.shortcutKeyDescription = info.joinIntoString ("  ");
                if (p.id == d.patternId && d.style != "Custom") { it.isTicked = true; selected = it.itemID; current = true; }
                byGenre[p.genre].addItem (it);
            }
            for (auto& genre : DrumPatterns::genres())
                if (byGenre.count (genre)) packMenu.addSubMenu (genre, byGenre[genre]);
            if (list.empty())
                packMenu.addItem (juce::PopupMenu::Item ("No " + juce::String (beats) + "/4 patterns in this pack").setID (8500 + pk).setEnabled (false));
            packMenu.addSeparator();
            packMenu.addItem (juce::PopupMenu::Item (pack.credit + ", " + pack.licence).setID (8600 + pk).setEnabled (false));
            if (pk == 1) root->addSeparator();
            root->addSubMenu (pack.name + "  (" + juce::String ((int) list.size()) + ")", packMenu, true, nullptr, current);
        }
    }
    root->addSeparator();
    if (d.style == "Custom") root->addItem (9999, "Custom (your edits)");
    root->addItem (9007, "Get more grooves... (free packs to download)");
    root->addItem (9006, "Drums from audio... (a recording of drums)");
    root->addItem (9001, "Import MIDI patterns...");
    root->addItem (9009, "Import a whole song's drums (MIDI)...");
    root->addItem (9010, "Import Hydrogen patterns or songs...");
    root->addItem (9011, TRANS ("Import Guitar Pro drums... (GP3-GP8 tabs)"));
    root->addItem (9008, "Import your InstantDrummer sessions... (RiffWorks export)");
    root->addItem (9002, "Save this pattern to My Patterns...");
    root->addItem (9003, "Export this pattern as MIDI...");
    root->addItem (9005, "Export the song's drums as MIDI...");
    if (d.patternId.startsWith ("user:") && DrumPatterns::get().find (d.patternId)) root->addItem (9004, "Delete \"" + d.style + "\" from My Patterns");
    if (d.style == "Custom") style.setSelectedId (9999, juce::dontSendNotification);
    else if (selected > 0) style.setSelectedId (selected, juce::dontSendNotification);
    else style.setText (d.style, juce::dontSendNotification);   // e.g. a pattern from another computer's library
}

void DrumPanel::fillGridRes (int beatUnit)
{
    beatUnit = Riff::validUnit (beatUnit);
    if (beatUnit == gridUnit) return;
    gridUnit = beatUnit;
    gridRes.clear (juce::dontSendNotification);
    // steps to a beat (the bottom number's note): the same note values whatever the beat is
    if (beatUnit == 8) { gridRes.addItem (TRANS ("16THS"), 2); gridRes.addItem (TRANS ("16TH TRIPLETS"), 3); gridRes.addItem (TRANS ("32NDS"), 4); gridRes.addItem (TRANS ("64THS"), 8); }
    else if (beatUnit == 16) { gridRes.addItem (TRANS ("16THS"), 1); gridRes.addItem (TRANS ("32NDS"), 2); gridRes.addItem (TRANS ("64THS"), 4); }
    else { gridRes.addItem (TRANS ("16THS"), 4); gridRes.addItem (TRANS ("TRIPLETS"), 3); gridRes.addItem (TRANS ("16TH TRIPLETS"), 6); gridRes.addItem (TRANS ("32NDS"), 8); }
}

void DrumPanel::fillGrouping()
{
    const auto& r = st.riff();
    const bool show = r.beatUnit != 4 && r.beatsPerBar >= 4;
    if (groupingBox.isVisible() != show) { groupingBox.setVisible (show); resized(); }
    if (! show) return;
    groupingBox.clear (juce::dontSendNotification);
    const auto now = groupingText (r.groups());
    int i = 0;
    for (auto& g : groupingChoices (r.beatsPerBar))
    {
        ++i;
        groupingBox.addItem (groupingText (g), i);
        if (groupingText (g) == now) groupingBox.setSelectedId (i, juce::dontSendNotification);
    }
    groupingBox.addSeparator();
    groupingBox.getRootMenu()->addItem (juce::PopupMenu::Item (TRANS ("Click on every beat")).setID (900).setTicked (! r.clickGroups));
    groupingBox.getRootMenu()->addItem (juce::PopupMenu::Item (TRANS ("Click on the groups only")).setID (901).setTicked (r.clickGroups));
}

void DrumPanel::choosePattern (const DrumPattern& p)
{
    auto& d = st.riff().drums;
    p.applyTo (d, st.riff().beatsPerBar);
    if (p.beatUnit == st.riff().beatUnit && p.beatUnit != 4) st.riff().grouping = p.grouping;   // 2.4.6: an x/8 groove brings its grouping
    d.part = "Verse";   // a new session starts on its Verse (the groove as it is)
    st.changed (R_DRUMS | R_EDITOR);
    if (p.bpm > 0 && std::abs (p.bpm - st.riff().bpm) > 25)
        st.say (p.name + " was played at " + juce::String (p.bpm) + " BPM; this riff is at " + Project::bpmText (st.riff().bpm));
}

// PART: the session's groove made into another part of the song (DrumParts::make), keeping the
// riff's INTENSITY, VARIATION and its crash and fill switches
void DrumPanel::choosePart (const juce::String& part)
{
    auto& r = st.riff();
    auto& d = r.drums;
    const auto base = DrumPatterns::get().find (d.patternId);
    if (! base || part == d.part) return;
    const bool edited = d.style == "Custom";
    DrumParts::make (*base, part).applyTo (d, r.beatsPerBar);
    d.part = part;
    st.history.name ("Drum part " + part + " in " + r.name);
    st.changed (R_DRUMS | R_EDITOR);
    if (edited) st.sayWithUndo (part + ": made from " + base->name + " (your edits to the pattern were replaced)");
}

void DrumPanel::setLength (int bars)
{
    auto& d = st.riff().drums;
    const bool whole = bars == 99;
    if (whole) bars = juce::jlimit (1, 64, st.riff().bars);
    if (bars < 1 || (bars == d.bars && whole == d.wholeRiff)) return;
    d.wholeRiff = whole;
    grid.firstBar = 0;
    if (bars == d.bars) { st.changed (R_DRUMS | R_EDITOR); return; }
    const int spb = d.stepsPerBar();
    for (auto& lane : d.pattern)
    {
        std::vector<uint8_t> n ((size_t) (spb * bars), 0);
        for (int i = 0; i < (int) n.size() && ! lane.empty(); ++i) n[(size_t) i] = lane[(size_t) i % lane.size()];   // longer: repeats
        lane = std::move (n);
    }
    d.bars = bars;
    d.style = "Custom";
    st.changed (R_DRUMS | R_EDITOR);
}

void DrumPanel::showAiDrummer()
{
    auto box = std::make_unique<AiDrummerBox> (st);
    juce::CallOutBox::launchAsynchronously (std::move (box), aiBtn.getScreenBounds(), nullptr);
}

std::unique_ptr<juce::Component> DrumPanel::aiDrummerForTesting() { return std::make_unique<AiDrummerBox> (st); }

void DrumPanel::importMidi()
{
    chooser = std::make_unique<juce::FileChooser> ("Import MIDI drum patterns", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.mid;*.midi;*.smf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            if (sp == nullptr || fc.getResults().isEmpty()) return;
            std::vector<DrumPattern> got; juce::StringArray notes, problems;
            const auto files = fc.getResults();
            for (auto& f : files)
            {
                juce::String err, note;
                if (auto p = MidiDrums::importFile (f, err, note)) { got.push_back (*p); if (note.isNotEmpty()) notes.add (f.getFileName() + ": " + note); }
                else problems.add (f.getFileName() + ": " + err);
            }
            if (got.empty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Nothing imported", problems.joinIntoString ("\n"));
                return;
            }
            // which genre (and, for one file, what name)
            auto* aw = new juce::AlertWindow (got.size() == 1 ? "Import \"" + got[0].name + "\"" : "Import " + juce::String ((int) got.size()) + " patterns",
                                              "They go into My Patterns, and into the genre you pick." + (notes.isEmpty() ? juce::String() : "\n\n" + notes.joinIntoString ("\n"))
                                              + (problems.isEmpty() ? juce::String() : "\n\nSkipped:\n" + problems.joinIntoString ("\n")),
                                              juce::MessageBoxIconType::NoIcon, sp.getComponent());
            if (got.size() == 1) aw->addTextEditor ("name", got[0].name, "Name");
            juce::StringArray genreNames = DrumPatterns::genres();
            aw->addComboBox ("genre", genreNames, "Genre");
            // 2.4.6: whose drum notes the files use (found by itself; pick another if it sounds wrong)
            const auto maps = DrumMaps::all();
            juce::StringArray mapNames { "Found by itself" };
            for (auto& m : maps) mapNames.add (m.name);
            aw->addComboBox ("map", mapNames, "Drum notes from");
            if (auto* cb = aw->getComboBoxComponent ("map")) cb->setSelectedItemIndex (0, juce::dontSendNotification);
            if (auto* cb = aw->getComboBoxComponent ("genre")) cb->setText ("My Patterns", juce::dontSendNotification);
            aw->addButton ("IMPORT", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, got, files, maps] (int r) mutable
            {
                if (r != 1 || sp == nullptr) return;
                if (auto* cb = aw->getComboBoxComponent ("map"); cb != nullptr && cb->getSelectedItemIndex() > 0)
                {   // read again with the map picked
                    const auto mapId = maps[(size_t) cb->getSelectedItemIndex() - 1].id;
                    std::vector<DrumPattern> again;
                    for (auto& f : files) { juce::String e, n; if (auto p = MidiDrums::importFile (f, e, n, mapId)) again.push_back (*p); }
                    if (! again.empty()) got = std::move (again);
                }
                const auto genre = aw->getComboBoxComponent ("genre") != nullptr ? aw->getComboBoxComponent ("genre")->getText() : juce::String ("My Patterns");
                if (got.size() == 1 && aw->getTextEditorContents ("name").trim().isNotEmpty()) got[0].name = aw->getTextEditorContents ("name").trim();
                juce::String firstId, err;
                for (auto& p : got)
                {
                    p.genre = genre;
                    const auto id = DrumPatterns::get().addUser (p, err);
                    if (firstId.isEmpty()) firstId = id;
                }
                if (auto first = DrumPatterns::get().find (firstId))
                {
                    sp->choosePattern (*first);
                    sp->st.say (got.size() == 1 ? "Imported " + first->name + " - it's playing in this riff"
                                                : "Imported " + juce::String ((int) got.size()) + " patterns into " + genre);
                }
            }), true);
        });
}

// 2.4.6: one long MIDI file of a whole song's drums, split into its grooves (verse, chorus...),
// each a pattern in a pack named after the file
void DrumPanel::importSongMidi()
{
    chooser = std::make_unique<juce::FileChooser> ("Import a whole song's drums (MIDI)", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.mid;*.midi;*.smf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (sp == nullptr || ! f.existsAsFile()) return;
            juce::String err;
            auto split = MidiDrums::splitSong (f, err);
            if (! split) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't split " + f.getFileName(), err); return; }
            sp->installSongSplit (*split, f.getFileNameWithoutExtension().replaceCharacter ('_', ' ').trim(), f.getFileName());
        });
}

// a whole song's drums, split into grooves: a pack named after the song
void DrumPanel::installSongSplit (const MidiDrums::SongSplit& split, const juce::String& title, const juce::String& fileName)
{
            juce::String err;
            juce::String slug;
            for (auto ch : title.toLowerCase()) if (juce::CharacterFunctions::isLetterOrDigit (ch) && ch < 128) slug << juce::String::charToString (ch); else if (! slug.endsWithChar ('-')) slug << "-";
            const auto packId = "song-" + slug.trimCharactersAtEnd ("-").substring (0, 40);
            juce::Array<juce::var> patterns;
            juce::StringArray layout;
            for (int k = 0; k < (int) split.grooves.size(); ++k)
            {
                auto p = split.grooves[(size_t) k];
                const auto letter = juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (k, 25)));
                p.id = packId + ":" + letter.toLowerCase();
                p.name = title + " " + letter;
                p.genre = "My Patterns";
                p.source = "user";
                patterns.add (p.toVar());
            }
            for (auto& s : split.sections)
                layout.add (juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (s.groove, 25))) + " (bars " + juce::String (s.fromBar + 1) + "-" + juce::String (s.fromBar + s.bars) + ")");
            DrumPatterns::InstalledPack info;
            info.id = packId; info.name = title; info.credit = "Imported from " + fileName; info.licence = "your own file";
            auto* o = new juce::DynamicObject();
            o->setProperty ("patterns", patterns);
            if (! DrumPatterns::get().installPack (info, juce::JSON::toString (juce::var (o)), err))
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import " + fileName, err);
                return;
            }
            fillPatternList();
            if (auto first = DrumPatterns::get().find (packId + ":a")) choosePattern (*first);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title + ": " + juce::String ((int) split.grooves.size()) + " grooves",
                juce::String (split.bars) + " bars at " + juce::String (split.bpm) + " BPM" + (split.map != "General MIDI" ? ", read as " + split.map + " notes" : juce::String()) + ".\n\n"
                + "The song: " + layout.joinIntoString (", ") + ".\n\nEach groove is in this menu under \"" + title + "\". Groove A is playing in this riff.");
}

// 2.4.6: a Guitar Pro tab's drum track (GP3-8). A long one becomes a pack of its grooves, like a
// whole song's MIDI; a short one becomes a pattern in My Patterns.
void DrumPanel::importGuitarPro()
{
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Import Guitar Pro drums"), juce::File::getSpecialLocation (juce::File::userHomeDirectory), GuitarPro::wildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (sp == nullptr || ! f.existsAsFile()) return;
            juce::String err;
            auto score = GuitarPro::read (f, err);
            if (! score) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Couldn't import") + " " + f.getFileName(), err); return; }
            const auto drums = score->drumTracks();
            if (drums.empty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("No drums in this tab"),
                    f.getFileName() + ": " + TRANS ("none of its tracks is a drum track."));
                return;
            }
            auto s = std::make_shared<GuitarPro::Score> (std::move (*score));
            auto go = [sp, s, f] (int track)
            {
                if (sp == nullptr) return;
                const auto midi = GuitarPro::drumMidi (*s, track);
                auto title = s->title.isNotEmpty() ? s->title : f.getFileNameWithoutExtension();
                if (s->drumTracks().size() > 1) title << " (" << s->tracks[(size_t) track].name << ")";
                juce::String e;
                if (auto split = MidiDrums::splitSong (midi, f.getFileName(), e, "gm"))
                {
                    sp->installSongSplit (*split, title.trim(), f.getFileName());
                    return;
                }
                juce::String note;
                auto p = MidiDrums::importMidi (midi, title.trim(), e, note, "gm");
                if (! p) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Couldn't import") + " " + f.getFileName(), e); return; }
                p->genre = "My Patterns";
                p->credit = s->format + " tab";
                const auto id = DrumPatterns::get().addUser (*p, e);
                sp->fillPatternList();
                if (auto got = DrumPatterns::get().find (id))
                {
                    sp->choosePattern (*got);
                    sp->st.say (TRANS ("Imported") + " " + got->name + (note.isNotEmpty() ? " (" + note + ")" : juce::String()));
                }
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Couldn't import") + " " + f.getFileName(), e);
            };
            if (drums.size() == 1) { go (drums.front()); return; }
            // several drum tracks: which one
            auto* aw = new juce::AlertWindow (TRANS ("Which drum track?"), f.getFileName() + " " + TRANS ("has more than one drum track."), juce::MessageBoxIconType::NoIcon, sp.getComponent());
            juce::StringArray names;
            for (int t : drums) names.add (s->tracks[(size_t) t].name.isNotEmpty() ? s->tracks[(size_t) t].name : TRANS ("Track") + " " + juce::String (t + 1));
            aw->addComboBox ("track", names, TRANS ("Track"));
            aw->addButton (TRANS ("IMPORT"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton (TRANS ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, drums, go] (int r)
            {
                if (r != 1) return;
                const int i = aw->getComboBoxComponent ("track") != nullptr ? aw->getComboBoxComponent ("track")->getSelectedItemIndex() : 0;
                go (drums[(size_t) juce::jlimit (0, (int) drums.size() - 1, i)]);
            }), true);
        });
}

// 2.4.6: Hydrogen's patterns (into My Patterns) and songs (each a pack of its patterns)
void DrumPanel::importHydrogen()
{
    chooser = std::make_unique<juce::FileChooser> ("Import Hydrogen patterns or songs", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.h2pattern;*.h2song");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            if (sp == nullptr || fc.getResults().isEmpty()) return;
            juce::StringArray done, problems;
            juce::String firstId;
            for (auto& f : fc.getResults())
            {
                juce::String err;
                auto h = Hydrogen::read (f, err);
                if (! h) { problems.add (err); continue; }
                juce::String extra;
                if (h->offGrid > 0) extra << ", " << h->offGrid << " notes moved to the nearest 16th";
                if (h->unknownNotes > 0) extra << ", " << h->unknownNotes << " notes on drums the Virtual Drummer doesn't have";
                if (f.hasFileExtension ("h2pattern"))
                {
                    auto p = h->patterns.front();
                    if (p.genre.isEmpty()) p.genre = "My Patterns";
                    p.credit = "Hydrogen pattern";
                    const auto id = DrumPatterns::get().addUser (p, err);
                    if (id.isEmpty()) { problems.add (f.getFileName() + ": " + err); continue; }
                    if (firstId.isEmpty()) firstId = id;
                    done.add (p.name + extra);
                    continue;
                }
                // a song: a pack of its patterns, the song's order in the note
                juce::String slug;
                for (auto ch : h->name.toLowerCase()) if (juce::CharacterFunctions::isLetterOrDigit (ch) && ch < 128) slug << juce::String::charToString (ch); else if (! slug.endsWithChar ('-')) slug << "-";
                const auto packId = "hydrogen-" + slug.trimCharactersAtEnd ("-").substring (0, 40);
                juce::Array<juce::var> pats;
                std::set<juce::String> used;
                for (auto p : h->patterns)
                {
                    juce::String key;
                    for (auto ch : p.name.toLowerCase()) if (juce::CharacterFunctions::isLetterOrDigit (ch) && ch < 128) key << juce::String::charToString (ch); else if (! key.endsWithChar ('-')) key << "-";
                    key = key.trimCharactersAtEnd ("-");
                    for (int n = 2; used.count (key) > 0; ++n) key = key.upToLastOccurrenceOf ("-", false, false) + "-" + juce::String (n);
                    used.insert (key);
                    p.id = packId + ":" + (key.isEmpty() ? juce::String ((int) used.size()) : key);
                    p.name = h->name + " " + p.name;
                    p.genre = "My Patterns";
                    p.source = "user";
                    pats.add (p.toVar());
                    if (firstId.isEmpty()) firstId = p.id;
                }
                DrumPatterns::InstalledPack info;
                info.id = packId; info.name = "Hydrogen: " + h->name; info.credit = "Imported from " + f.getFileName(); info.licence = "your own file";
                auto* o = new juce::DynamicObject();
                o->setProperty ("patterns", pats);
                if (! DrumPatterns::get().installPack (info, juce::JSON::toString (juce::var (o)), err)) { problems.add (f.getFileName() + ": " + err); continue; }
                done.add (h->name + ": " + juce::String ((int) h->patterns.size()) + " patterns" + (h->bpm > 0 ? " at " + juce::String (h->bpm) + " BPM" : juce::String())
                          + (h->sequence.isEmpty() ? juce::String() : " (the song plays " + h->sequence.joinIntoString (", ") + ")") + extra);
            }
            sp->fillPatternList();
            if (auto first = DrumPatterns::get().find (firstId)) sp->choosePattern (*first);
            juce::AlertWindow::showMessageBoxAsync (done.isEmpty() ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon,
                done.isEmpty() ? juce::String ("Nothing imported") : juce::String ("Imported from Hydrogen"),
                done.joinIntoString ("\n") + (problems.isEmpty() ? juce::String() : "\n\nSkipped:\n" + problems.joinIntoString ("\n")));
        });
}

// 2.4.6: the person's own InstantDrummer parts, converted to MIDI (+ REX2) by an export tool:
// pick the folder, every session in it becomes a pack
void DrumPanel::importInstantDrummer()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose the folder with your converted InstantDrummer sessions", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            const auto folder = fc.getResult();
            if (sp == nullptr || ! folder.isDirectory()) return;
            const auto r = InstantDrummer::importFolder (folder);
            if (r.sessions == 0)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Nothing imported", r.problems.joinIntoString ("\n"));
                return;
            }
            sp->fillPatternList();
            juce::String text = "Imported " + juce::String (r.parts) + " parts from " + juce::String (r.sessions) + (r.sessions == 1 ? " session" : " sessions")
                              + (r.loops > 0 ? " (and " + juce::String (r.loops) + " REX2 loops)" : juce::String()) + ".\n\n"
                              + "Each session is in this menu as its own pack. RiffWorks songs you import from now on play these parts "
                                "when their drummer and part match.";
            if (! r.problems.isEmpty()) text << "\n\nSkipped:\n" << r.problems.joinIntoString ("\n");
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "InstantDrummer sessions imported", text);
        });
}

void DrumPanel::saveAsMine()
{
    auto& d = st.riff().drums;
    auto* aw = new juce::AlertWindow ("Save to My Patterns", "Keep this riff's drum part as a pattern you can use in any song.", juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", d.style == "Custom" ? st.riff().name + " groove" : d.style, "Name");
    aw->addComboBox ("genre", DrumPatterns::genres(), "Genre");
    if (auto* cb = aw->getComboBoxComponent ("genre")) cb->setText (DrumPatterns::genres().contains (d.genre) ? d.genre : juce::String ("My Patterns"), juce::dontSendNotification);
    aw->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r != 1) return;
        auto p = DrumPattern::fromPart (st.riff().drums, st.riff().beatsPerBar, st.riff().beatUnit);
        p.name = aw->getTextEditorContents ("name").trim();
        p.genre = aw->getComboBoxComponent ("genre")->getText();
        p.bpm = (int) std::lround (st.riff().bpm);
        juce::String err;
        const auto id = DrumPatterns::get().addUser (p, err);
        if (id.isEmpty()) { st.say (err); return; }
        auto& d = st.riff().drums;
        d.style = p.name.isNotEmpty() ? p.name : juce::String ("My pattern"); d.patternId = id; d.genre = p.genre;
        st.changed (R_EDITOR);
        st.say ("Saved " + d.style + " to My Patterns");
    }), true);
}

// Drums from audio (DrumsFromAudio.h): a drum recording becomes this riff's Virtual Drummer part.
// Reading the file and finding its tempo, then transcribing, run off the message thread.
void DrumPanel::getMoreGrooves()
{
    auto* panel = new GroovePacksPanel();
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "More grooves";
    o.dialogBackgroundColour = Theme::modern() ? Theme::bg : juce::Colour (0xff23252e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.componentToCentreAround = getTopLevelComponent();
    auto* w = o.launchAsync();
    juce::Component::SafePointer<juce::DialogWindow> safe (w);
    panel->onClose = [safe] { if (safe) safe->exitModalState (0); };
}

void DrumPanel::drumsFromAudio()
{
    chooser = std::make_unique<juce::FileChooser> ("Drums from audio: choose a recording of drums or a REX loop", Folders::projects (st.props.getUserSettings()),
                                                   AudioImport::wildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [sp = juce::Component::SafePointer<DrumPanel> (this)] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (sp == nullptr || f == juce::File()) return;
            sp->st.say ("Listening to " + f.getFileName() + "...");
            juce::Thread::launch ([sp, f]
            {
                double sr = 0, loopBpm = 0; juce::String err;
                std::shared_ptr<juce::AudioBuffer<float>> mono (DrumsFromAudio::read (f, sr, err, &loopBpm).release());
                // a REX loop says its tempo, and starts on the bar; 2.4.6: so does a WAV/AIFF loop with an ACID or
                // Apple Loops chunk (one named "... 96bpm" says its tempo, but may not start on the bar)
                const auto info = AudioImport::isLoopFile (f) ? AudioImport::TempoInfo() : AudioImport::tempoInfo (f);
                const bool chunk = info.bpm > 0 && info.from != "its name";
                const double bpm = mono ? (loopBpm > 0 ? loopBpm : info.bpm > 0 ? info.bpm : DrumsFromAudio::estimateTempo (*mono, sr)) : 0.0;
                const double start = mono ? (loopBpm > 0 || chunk ? 0.0 : DrumsFromAudio::firstHit (*mono, sr)) : 0.0;
                juce::MessageManager::callAsync ([sp, f, mono, sr, bpm, start, err, info]
                {
                    if (sp == nullptr) return;
                    if (mono == nullptr) { sp->st.say (err); return; }
                    sp->askDrumsFromAudio (f, mono, sr, bpm, start, info.bpm > 0 ? info.from : juce::String(), info.denominator == 4 ? info.numerator : 0);
                });
            });
        });
}

void DrumPanel::askDrumsFromAudio (const juce::File& f, std::shared_ptr<juce::AudioBuffer<float>> mono, double sr, double detected, double start,
                                   const juce::String& tempoFrom, int numerator)
{
    const auto& r = st.riff();
    const auto seconds = mono->getNumSamples() / sr;
    const bool loop = AudioImport::isLoopFile (f) || tempoFrom.isNotEmpty();
    auto* aw = new juce::AlertWindow ("Drums from audio: " + f.getFileNameWithoutExtension(),
        (AudioImport::isLoopFile (f) ? "A REX loop at " + juce::String (detected, 2) + " BPM (played twice here, " + juce::String (seconds, 1) + " seconds). "
                                      + "Check its time signature, "
        : tempoFrom.isNotEmpty() ? "A loop at " + juce::String (detected, 2) + " BPM (from " + tempoFrom + "), " + juce::String (seconds, 1) + " seconds. Check its time signature, "
        : juce::String (seconds, 1) + " seconds of audio. "
        + (detected > 0 ? "It sounds like about " + juce::String (detected, 1) + " BPM. Check it (half or double is a common mix-up) and its time signature, "
                        : juce::String ("The tempo couldn't be worked out: type it in, with its time signature, ")))
        + "then RiffForge transcribes it into " + r.name + "'s drum part, or puts the loop itself in a new layer at " + r.name + "'s tempo. Drums on their own work best.",
        juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("bpm", (detected > 0 ? juce::String (detected, 1) : Project::bpmText (r.bpm)), "Its tempo (BPM)");
    juce::StringArray sigs; for (int b = 1; b <= 16; ++b) sigs.add (juce::String (b) + " / 4");
    aw->addComboBox ("sig", sigs, "Time signature");
    aw->getComboBoxComponent ("sig")->setSelectedItemIndex (juce::jlimit (0, 15, (numerator > 0 ? numerator : r.beatsPerBar) - 1));
    aw->addComboBox ("start", { "At the first hit (" + juce::String (start, 2) + " s in)", "At the very start of the file" }, "Bar 1 starts");
    aw->addComboBox ("tempo", { "Keep " + r.name + " at " + Project::bpmText (r.bpm) + " BPM", "Set " + r.name + " to the recording's tempo" }, "This riff");
    // 2.4.6: drum loops can also be used as they are, as audio (stretched to the riff's tempo)
    aw->addComboBox ("use", { TRANS ("The drum part (transcribed, plays at any tempo)"), TRANS ("A new layer (the loop itself, at the riff's tempo)"), TRANS ("Both") }, TRANS ("Use it as"));
    aw->getComboBoxComponent ("use")->setEnabled (loop);
    aw->addButton (TRANS ("IMPORT"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<DrumPanel> (this), aw, f, mono, sr, start] (int res)
    {
        if (res != 1 || sp == nullptr) return;
        const double bpm = aw->getTextEditorContents ("bpm").getDoubleValue();
        const int beats = aw->getComboBoxComponent ("sig")->getSelectedItemIndex() + 1;
        const double from = aw->getComboBoxComponent ("start")->getSelectedItemIndex() == 0 ? start : 0.0;
        const bool setTempo = aw->getComboBoxComponent ("tempo")->getSelectedItemIndex() == 1;
        const int use = aw->getComboBoxComponent ("use")->isEnabled() ? aw->getComboBoxComponent ("use")->getSelectedItemIndex() : 0;
        if (setTempo && use > 0 && bpm > 0) { sp->st.riff().bpm = Project::clampBpm (bpm); sp->st.changed (R_TRANSPORT | R_EDITOR); }
        if (use > 0) sp->drumLoopToLayer (f);   // (at the riff's tempo, after any change above)
        if (use == 1) return;
        const auto riffId = sp->st.selRiff;
        const int riffBars = sp->st.riff().bars;
        sp->st.say ("Transcribing " + f.getFileName() + "...");
        juce::Thread::launch ([sp, f, mono, sr, bpm, beats, from, setTempo, riffId, riffBars]
        {
            juce::String err;
            auto got = DrumsFromAudio::transcribe (*mono, sr, bpm, beats, riffBars, from, err);
            juce::MessageManager::callAsync ([sp, f, got, err, bpm, setTempo, riffId]
            {
                if (sp == nullptr) return;
                auto& st = sp->st;
                auto* r = st.project.findRiff (riffId);
                if (r == nullptr) return;
                if (! got) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Drums from audio", err); return; }
                auto pat = got->pattern;
                pat.name = f.getFileNameWithoutExtension();
                pat.id = "audio:" + juce::String::toHexString (pat.name.hashCode64());
                pat.genre = "My Patterns";
                auto& d = r->drums;
                pat.applyTo (d, r->beatsPerBar);
                d.enabled = true;
                d.intensity = 0.5f;   // as it was played
                if (got->wholeRiff) { d.wholeRiff = true; d.crashOnStart = false; fitWholeRiff (d, r->bars); }   // (its crashes are in it)
                if (setTempo) r->bpm = Project::clampBpm (bpm);
                const auto note = "Drums: transcribed from " + f.getFileName() + ".";
                if (! r->notes.contains (note)) r->notes = r->notes.isEmpty() ? note : r->notes + "\n" + note;
                st.history.name ("Drums from " + f.getFileName());
                st.changed (R_EDITOR | R_DRUMS | R_TRANSPORT);
                st.sayWithUndo ("Transcribed " + juce::String (got->hits) + " hits from " + f.getFileName()
                                + (got->wholeRiff ? " (the whole riff, as played)" : " (its main groove, looped)") + ". Undo?");
            });
        });
    }), true);
}

// 2.4.6: a drum loop (REX, or WAV/AIFF that says its tempo) as audio in a new layer, at the riff's tempo,
// repeated through the riff (as a layer's own import does, Lanes.cpp)
void DrumPanel::drumLoopToLayer (const juce::File& f)
{
    const auto& riff = st.riff();
    const auto riffId = riff.id;
    const double bpm = riff.bpm, seconds = st.project.riffSeconds (riff);
    juce::Thread::launch ([sp = juce::Component::SafePointer<DrumPanel> (this), f, riffId, bpm, seconds]
    {
        juce::String err;
        std::shared_ptr<AudioImport::Audio> a (AudioImport::read (f, bpm, seconds, err).release());
        juce::MessageManager::callAsync ([sp, f, riffId, a, err]
        {
            if (sp == nullptr) return;
            auto& st = sp->st;
            if (a == nullptr) { st.say (err); return; }
            auto* r = st.project.findRiff (riffId);
            if (r == nullptr) return;
            const int at = Project::addLayer (*r, f.getFileNameWithoutExtension());
            if (at < 0) { st.say (r->name + " already has " + juce::String (kMaxLayers) + " layers"); return; }
            Take t;
            t.sampleRate = a->sampleRate;
            t.audio = std::make_shared<const juce::AudioBuffer<float>> (a->audio);
            const auto id = newId();
            st.project.takes[id] = std::move (t);
            r->takes[(size_t) at] = id;
            st.history.name ("Drum loop " + f.getFileName());
            st.changed (R_EDITOR | R_RIFFS);
            st.sayWithUndo ("Put the loop " + f.getFileName() + " in " + r->layerName (at)
                            + (a->loopBpm > 0 ? ": " + juce::String (a->loopBpm, 2) + " BPM, playing at " + Project::bpmText (r->bpm) + " BPM" : juce::String()));
        });
    });
}

// The whole arrangement's drums as one MIDI file (SongMidi.h), to play with another drum plugin
void DrumPanel::exportSongMidi()
{
    auto* aw = new juce::AlertWindow ("Export the song's drums as MIDI",
                                      "The drums as the Virtual Drummer plays them, with each riff's tempo and time signature and a marker where each riff starts.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addComboBox ("what", { "Whole song arrangement", "Selected riff only (one pass)" }, "What");
    aw->addComboBox ("map", { "General MIDI notes (most drum plugins)", "My drum plugin's notes (as set under NOTES...)" }, "Notes");
    if (st.project.song.empty()) aw->getComboBoxComponent ("what")->setSelectedItemIndex (1);
    if (st.project.drumKit == Kits::pluginKit) aw->getComboBoxComponent ("map")->setSelectedItemIndex (1);
    aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<DrumPanel> (this), aw] (int result)
    {
        const bool song = aw->getComboBoxComponent ("what")->getSelectedItemIndex() == 0;
        const auto map = aw->getComboBoxComponent ("map")->getSelectedItemIndex() == 1 ? SongMidi::Mapping::drumPlugin : SongMidi::Mapping::generalMidi;
        if (result != 1 || sp == nullptr) return;
        auto& st = sp->st;
        if (song && st.project.song.empty()) { st.say ("The song is empty - add riffs to it or export the selected riff"); return; }
        const auto segs = song ? st.project.songSegments() : std::vector<juce::String> { st.selRiff };
        const auto name = juce::File::createLegalFileName (st.project.name + (song ? juce::String() : " - " + st.riff().name) + " - Drums.mid");
        sp->chooser = std::make_unique<juce::FileChooser> ("Export the drums as MIDI", Folders::exports (st.props.getUserSettings()).getChildFile (name), "*.mid");
        sp->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [sp, segs, map] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (sp == nullptr || f == juce::File()) return;
                if (! f.hasFileExtension ("mid;midi")) f = f.withFileExtension ("mid");
                juce::String err;
                if (SongMidi::write (SongMidi::drums (sp->st.project, segs, map), f, err))
                    sp->st.say ("Exported " + f.getFileName() + (map == SongMidi::Mapping::generalMidi ? " (General MIDI drums)" : " (your drum plugin's notes)"));
                else sp->st.say (err);
            });
    }), true);
}

void DrumPanel::exportMidi()
{
    const auto p = DrumPattern::fromPart (st.riff().drums, st.riff().beatsPerBar, st.riff().beatUnit);
    auto pat = p; pat.bpm = (int) std::lround (st.riff().bpm);
    const auto name = juce::File::createLegalFileName ((st.riff().drums.style == "Custom" ? st.riff().name + " drums" : st.riff().drums.style) + ".mid");
    chooser = std::make_unique<juce::FileChooser> ("Export drum pattern as MIDI", Folders::exports (st.props.getUserSettings()).getChildFile (name), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [sp = juce::Component::SafePointer<DrumPanel> (this), pat] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (sp == nullptr || f == juce::File()) return;
            if (! f.hasFileExtension ("mid;midi")) f = f.withFileExtension ("mid");
            auto mf = MidiDrums::toMidi (pat, 4 / juce::jmax (1, pat.bars));
            f.deleteFile();
            juce::FileOutputStream out (f);
            if (out.openedOk() && mf.writeTo (out)) sp->st.say ("Exported " + f.getFileName() + " (General MIDI drums)");
            else sp->st.say ("Couldn't write " + f.getFullPathName());
        });
}

void DrumPanel::fillKitList()
{
    // Built-in sampled kits, then downloaded ones, then Classic. A song can name a kit that
    // isn't installed here (it plays Black Pearl); it's still listed so the choice shows.
    kitIds.clear();
    for (const auto& n : Kits::names()) if (n != Kits::classic) kitIds.add (n);
    for (const auto& k : KitLibrary::catalogue())
        if (KitLibrary::get().isInstalled (k.id) || k.id == st.project.drumKit) kitIds.add (k.id);
    kitIds.add (Kits::classic);
    const bool usingPlugin = st.project.drumKit == Kits::pluginKit;
    if (usingPlugin) kitIds.add (Kits::pluginKit);
    const auto pluginName = st.engine.drumPluginName().isNotEmpty() ? st.engine.drumPluginName() : st.project.drumPlugin.name;
    kit.clear (juce::dontSendNotification);
    for (int i = 0; i < kitIds.size(); ++i)
    {
        const bool missing = KitLibrary::find (kitIds[i]) != nullptr && ! KitLibrary::get().isInstalled (kitIds[i]);
        if (kitIds[i] == Kits::classic || kitIds[i] == Kits::pluginKit || (i == Kits::names().size() - 1 && kitIds[i] != Kits::classic)) kit.addSeparator();
        kit.addItem (kitIds[i] == Kits::pluginKit ? "Plugin: " + pluginName : kitIds[i] + (missing ? " (not installed)" : ""), i + 1);
    }
    kit.addSeparator();
    kit.addItem (juce::String (juce::CharPointer_UTF8 ("Get more kits\xe2\x80\xa6")), 900);
    kit.addItem (juce::String (juce::CharPointer_UTF8 ("Drum plugin (Kontakt, EZdrummer\xe2\x80\xa6)\xe2\x80\xa6")), 901);
    openPlugin.setVisible (usingPlugin);
    notesBtn.setVisible (usingPlugin);
    testBtn.setVisible (usingPlugin);
    if (getWidth() > 0) resized();   // (the column grows by two rows for a plugin)
    kit.setSelectedId (juce::jmax (0, kitIds.indexOf (st.project.drumKit)) + 1, juce::dontSendNotification);
    if (usingPlugin)
        kit.setTooltip (st.engine.hasDrumPlugin() ? "The Virtual Drummer plays " + pluginName + " over MIDI"
                                                  : pluginName + " isn't loaded, so Black Pearl is playing");
    else if (const auto* k = KitLibrary::find (st.project.drumKit))
        kit.setTooltip (k->description + (KitLibrary::get().isInstalled (k->id) ? juce::String() : juce::String (". Not installed here, so Black Pearl is playing.")));
    else
        kit.setTooltip (Kits::describe (st.project.drumKit));
}

void DrumPanel::showNoteMap()
{
    auto* aw = new juce::AlertWindow ("Drum plugin notes",
        "The MIDI note each drum sends. Most drum plugins use General MIDI (kick 36, snare 38, closed hat 42...). "
        "In Kontakt libraries like Get Good Drums, pick the General MIDI map in the library, or type its notes here. "
        "The MIDI channel must match the plugin's: in Kontakt it's shown in the instrument's header (omni hears every channel).",
        juce::MessageBoxIconType::NoIcon, this);
    auto& m = st.project.drumNotes;
    struct F { const char* key; const char* label; int* ref; };
    const F fields[] = { { "kick", "Kick", &m.kick }, { "snare", "Snare", &m.snare }, { "chh", "Hi-hat (closed)", &m.hatClosed },
                         { "ohh", "Hi-hat (open)", &m.hatOpen }, { "ride", "Ride", &m.ride }, { "c1", "Crash 1", &m.crash1 },
                         { "c2", "Crash 2", &m.crash2 }, { "t1", "Tom (high)", &m.tomHigh }, { "t2", "Tom (mid)", &m.tomMid },
                         { "t3", "Tom (floor)", &m.tomFloor } };
    for (auto& f : fields)
    {
        aw->addTextEditor (f.key, juce::String (*f.ref), f.label);
        if (auto* te = aw->getTextEditor (f.key)) te->setInputRestrictions (3, "0123456789");
    }
    aw->addTextEditor ("ch", juce::String (st.project.drumMidiChannel), "MIDI channel (1-16)");
    if (auto* te = aw->getTextEditor ("ch")) te->setInputRestrictions (2, "0123456789");
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("More drums...", 3);
    aw->addButton ("General MIDI", 2);
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        auto& map = st.project.drumNotes;
        if (r == 2) { map = KitLaneMap(); st.project.drumMidiChannel = 1; st.changed (R_DRUMS); st.say ("Drum notes set to General MIDI, channel 1"); return; }
        if (r != 1 && r != 3) return;
        auto get = [aw] (const char* k, int def) { auto t = aw->getTextEditorContents (k).trim(); return t.isEmpty() ? def : juce::jlimit (0, 127, t.getIntValue()); };
        map.kick = get ("kick", map.kick); map.snare = get ("snare", map.snare); map.hatClosed = get ("chh", map.hatClosed);
        map.hatOpen = get ("ohh", map.hatOpen); map.ride = get ("ride", map.ride); map.crash1 = get ("c1", map.crash1);
        map.crash2 = get ("c2", map.crash2); map.tomHigh = get ("t1", map.tomHigh); map.tomMid = get ("t2", map.tomMid);
        map.tomFloor = get ("t3", map.tomFloor);
        st.project.drumMidiChannel = juce::jlimit (1, 16, get ("ch", st.project.drumMidiChannel));
        st.changed (R_DRUMS);
        if (r == 3) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<DrumPanel> (this)] { if (sp) sp->showMoreNotes(); });
    }), true);
}

// 2.4.6: the notes for the sidestick, rimshot, china, splash, ride bell, hat pedal and the five toms (blank: the plugin's kit hasn't got it)
void DrumPanel::showMoreNotes()
{
    auto* aw = new juce::AlertWindow ("More drum plugin notes",
        "The notes for a sidestick and a rimshot (right-click a snare hit) and the drums of the full drum grid. Leave a box empty if the plugin's kit hasn't got that drum: "
        "its lane is hidden and the nearest drum plays instead.",
        juce::MessageBoxIconType::NoIcon, this);
    auto& m = st.project.drumNotes;
    struct F { const char* key; const char* label; int* ref; };
    const F fields[] = { { "stick", "Sidestick", &m.sidestick }, { "rim", "Rimshot", &m.rimshot }, { "china", "China", &m.china }, { "splash", "Splash", &m.splash }, { "bell", "Ride bell", &m.rideBell },
                         { "pedal", "Hi-hat pedal", &m.hatPedal }, { "t1", "High tom", &m.toms[0] }, { "t2", "Mid tom", &m.toms[1] },
                         { "t3", "Low tom", &m.toms[2] }, { "t4", "Floor tom", &m.toms[3] }, { "t5", "Floor tom 2", &m.toms[4] } };
    for (auto& f : fields)
    {
        aw->addTextEditor (f.key, *f.ref >= 0 ? juce::String (*f.ref) : juce::String(), f.label);
        if (auto* te = aw->getTextEditor (f.key)) te->setInputRestrictions (3, "0123456789");
    }
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r != 1) return;
        auto& map = st.project.drumNotes;
        auto get = [aw] (const char* k) { auto t = aw->getTextEditorContents (k).trim(); return t.isEmpty() ? -1 : juce::jlimit (0, 127, t.getIntValue()); };
        map.sidestick = get ("stick"); map.rimshot = get ("rim"); map.china = get ("china"); map.splash = get ("splash"); map.rideBell = get ("bell"); map.hatPedal = get ("pedal");
        const char* tk[] = { "t1", "t2", "t3", "t4", "t5" };
        for (int i = 0; i < 5; ++i) map.toms[i] = get (tk[i]);
        st.changed (R_DRUMS);
    }), true);
}

void DrumPanel::setPlayStep (int s)
{
    if (s != grid.playStep)
    {
        grid.playStep = s;
        // a long part's page follows the playhead
        if (s >= 0 && grid.paged())
        {
            const int bar = s / juce::jmax (1, st.riff().drums.stepsPerBar());
            if (bar < grid.firstBar || bar >= grid.firstBar + grid.perPage()) grid.firstBar = bar - bar % grid.perPage();
        }
        grid.repaint();
    }
    if (st.project.drumKit == Kits::pluginKit && st.engine.drumNotesSent() != shownNotes) { shownNotes = st.engine.drumNotesSent(); repaint (screen()); }
}

juce::Rectangle<int> DrumPanel::faceplate() const { return getLocalBounds().withTrimmedLeft (150).reduced (12, 10).withHeight (118); }
juce::Rectangle<int> DrumPanel::screen() const
{
    // the display gives up width first when the window is narrow, so the three knobs still fit
    const auto f = faceplate();
    const int w = juce::jlimit (140, 300, f.getWidth() - 180 - 20 - (3 * 84 + 60));
    return f.withTrimmedLeft (180).withWidth (w).reduced (0, 18).translated (0, 4);
}

juce::String DrumPanel::patternLine() const
{
    // genre, length and who played it (Groove MIDI Dataset grooves are credited, CC BY 4.0)
    const auto& d = st.riff().drums;
    const auto dot = juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    juce::StringArray bits;
    if (d.style == "Custom") bits.add ("Your edits");
    else if (d.genre.isNotEmpty()) bits.add (d.genre);
    bits.add (juce::String (d.bars) + (d.bars == 1 ? " bar" : " bars"));
    if (d.style != "Custom")
        if (auto p = DrumPatterns::get().find (d.patternId))
        {
            if (p->source == "groove") bits.add ("Groove MIDI Dataset, CC BY 4.0");
            else if (p->source == "user") bits.add ("My Patterns");
        }
    return bits.joinIntoString (dot);
}

juce::String DrumPanel::kitLine() const
{
    const auto& k = st.project.drumKit;
    if (k == Kits::classic) return "Kit: Classic (synthesized)";
    if (k == Kits::pluginKit)
    {
        if (! st.engine.hasDrumPlugin()) return "Kit: " + st.project.drumPlugin.name + " (not loaded - playing Black Pearl)";
        return "Kit: " + st.engine.drumPluginName() + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + "MIDI ch "
               + juce::String (st.project.drumMidiChannel) + ", " + juce::String (st.engine.drumNotesSent()) + " notes sent";
    }
    if (const auto* d = KitLibrary::find (k))
    {
        if (! KitLibrary::get().isInstalled (k)) return "Kit: " + k + " (not installed - playing Black Pearl)";
        return "Kit: " + k + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + d->shortCredit
               + ", " + d->licence;
    }
    return "Kit: " + k + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + "AVL Drumkits by Glen MacArthur";
}

void DrumPanel::paint (juce::Graphics& g)
{
    paintPresetColumn (g, colTex, getLocalBounds().removeFromLeft (150), "DRUM PRESETS");
    {
        g.setColour (Theme::modern() ? Theme::muted : juce::Colour (0xff2e2a24));
        g.setFont (Skin::caption (10.5f, 0.15f));
        g.setColour (Theme::modern() ? Theme::muted : juce::Colour (0xffd9d0b8));
        g.drawText (Theme::label ("ROOM"), room.getBounds().withWidth (44).translated (-48, 0), juce::Justification::centredRight);
    }
    auto f = faceplate().toFloat();
    const bool md = Theme::modern();
    if (md)
    {
        g.setColour (Theme::panel); g.fillRoundedRectangle (f, 12);
        g.setColour (Theme::line2); g.drawRoundedRectangle (f, 12, 1);
        g.setColour (Theme::muted); g.setFont (Theme::soft() ? Skin::ui (12.0f) : juce::Font (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.15f)));
        auto lab = [&] (juce::Component& c, const char* t) { g.drawText (Theme::label (t), c.getBounds().translated (0, -18).withHeight (16), juce::Justification::centredLeft); };
        lab (style, "PATTERN");
        g.drawText (Theme::soft() ? "On" : "ON", enabled.getBounds().translated (0, Theme::soft() ? -18 : -14), juce::Justification::centred);
        auto sc = screen().toFloat();
        g.setColour (Theme::screen); g.fillRoundedRectangle (sc, 8);
        g.setColour (Theme::line); g.drawRoundedRectangle (sc, 8, 1);
        auto in = sc.reduced (10);
        const auto& d = st.riff().drums;
        g.setColour (Theme::accent); g.setFont (Skin::font (20.0f, true));
        g.drawFittedText (d.enabled ? d.style + (d.part.isNotEmpty() && d.part != "Verse" && d.style != "Custom" ? " " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " " + d.part : juce::String()) : juce::String ("Drums off"), in.removeFromTop (in.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.7f);
        g.setColour (Theme::muted); g.setFont (Skin::font (12.0f));
        g.drawFittedText (patternLine(), in.removeFromTop (16).toNearestInt(), juce::Justification::topLeft, 1, 0.85f);
        g.setFont (Skin::font (10.5f));
        g.drawFittedText (kitLine(), in.toNearestInt(), juce::Justification::topLeft, 1, 0.9f);
        auto gb = gridView.getBounds().toFloat().expanded (6, 6);
        g.setColour (Theme::screen); g.fillRoundedRectangle (gb, 8);
        return;
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (f.translated (0, 2), 6);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd2281f), 0, f.getY(), juce::Colour (0xff7a0f09), 0, f.getBottom(), false));
    g.fillRoundedRectangle (f, 6);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    for (float x = f.getX() + 30; x < f.getRight(); x += 3) g.fillRect (x, f.getY() + 4, 1.0f, 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe6e3dc), 0, f.getY(), juce::Colour (0xff5a5752), 0, f.getBottom(), false));
    g.drawRoundedRectangle (f, 6, 2);
    for (auto p : { juce::Point<float> (f.getX() + 9, f.getY() + 9), juce::Point<float> (f.getRight() - 9, f.getY() + 9),
                    juce::Point<float> (f.getX() + 9, f.getBottom() - 9), juce::Point<float> (f.getRight() - 9, f.getBottom() - 9) })
        Skin::screw (g, p, 3.5f, p.x * 0.1f);
    // vertical brand strip
    {
        juce::Graphics::ScopedSaveState ss (g);
        const auto strip = juce::Rectangle<float> (f.getX() + 14, f.getY(), 18, f.getHeight());
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, strip.getCentreX(), strip.getCentreY()));
        g.setColour (juce::Colour (0xfff4efe2));
        g.setFont (Skin::caption (11.0f, 0.2f));
        g.setFont (Skin::caption (10.0f, 0.12f));
        g.drawText (Theme::label ("VIRTUAL DRUMMER"), juce::Rectangle<float> (strip.getCentreX() - f.getHeight() / 2, strip.getCentreY() - 9, f.getHeight(), 18), juce::Justification::centred);
    }
    // cream label plates
    auto plate = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colour (0xfff1e9d2)); g.fillRoundedRectangle (r.toFloat(), 4);
        g.setColour (juce::Colour (0xff1d1b18)); g.setFont (Skin::font (11.0f, true));
        g.drawText (t, r.withHeight (16).translated (8, 2), juce::Justification::centredLeft);
    };
    plate (style.getBounds().expanded (8, 0).withTop (style.getY() - 20).withBottom (style.getBottom() + 8), "SESSION");
    plate (partBox.getBounds().expanded (8, 0).withTop (partBox.getY() - 20).withBottom (partBox.getBottom() + 8), "PART");
    // display screen
    auto sc = screen().toFloat();
    g.setColour (juce::Colour (0xff141414)); g.fillRoundedRectangle (sc, 5);
    auto in = sc.reduced (4);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff8f8f4), 0, in.getY(), juce::Colour (0xffd9dbe0), 0, in.getBottom(), false));
    g.fillRoundedRectangle (in, 3);
    auto icon = in.removeFromLeft (in.getHeight()).reduced (6);
    g.setColour (juce::Colour (0xff3b78c4)); g.fillRoundedRectangle (icon, 4);
    g.setColour (juce::Colours::white); g.drawEllipse (icon.reduced (icon.getWidth() * 0.22f), 2.5f);
    g.fillEllipse (icon.withSizeKeepingCentre (6, 6));
    const auto& d = st.riff().drums;
    g.setColour (juce::Colour (0xff111111));
    g.setFont (Skin::font (16.0f, true));
    g.drawFittedText (d.enabled ? d.style + (d.part.isNotEmpty() && d.part != "Verse" && d.style != "Custom" ? " " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " " + d.part : juce::String()) : juce::String ("Drums off"), in.removeFromTop (in.getHeight() * 0.5f).reduced (8, 0).toNearestInt(), juce::Justification::bottomLeft, 1, 0.7f);
    g.setFont (Skin::font (11.5f));
    g.setColour (juce::Colour (0xff444444));
    auto info = in.reduced (8, 0);
    g.drawFittedText (patternLine(), info.removeFromTop (15).toNearestInt(), juce::Justification::topLeft, 1, 0.85f);
    g.setFont (Skin::font (10.0f));
    g.drawFittedText (kitLine(), info.toNearestInt(), juce::Justification::topLeft, 1, 0.9f);
    // power label
    g.setColour (juce::Colour (0xfff4efe2)); g.setFont (Skin::font (10.0f, true));
    g.drawText (TRANS ("ON"), enabled.getBounds().translated (0, -14), juce::Justification::centred);
    // grid backdrop
    auto gb = gridView.getBounds().toFloat().expanded (6, 6);
    g.setColour (juce::Colour (0xff0e1018)); g.fillRoundedRectangle (gb, 5);
}

// the KIT label over its drop-down, FEEL beside its own (in the scrolling column)
void DrumPanel::paintColumnLabels (juce::Graphics& g)
{
    g.setColour (Theme::modern() ? Theme::muted : juce::Colour (0xff2e2a24));
    g.setFont (Skin::caption (10.5f, 0.15f));
    g.drawText (Theme::label ("KIT"), kit.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft);
    g.drawText (Theme::label ("FEEL"), unit.getBounds().withX (12).withRight (unit.getX() - 4), juce::Justification::centredLeft);
}

// 2.4.6: lays out the left column in a box w wide; gives back the height it needs
int DrumPanel::layoutColumn (int w)
{
    auto col = juce::Rectangle<int> (0, 0, w, 100000).reduced (12, 0);
    col.removeFromTop (2);
    col.removeFromTop (16);                                   // "KIT" label
    kit.setBounds (col.removeFromTop (24)); col.removeFromTop (6);
    mixerBtn.setBounds (col.removeFromTop (24)); col.removeFromTop (4);
    moreKits.setBounds (col.removeFromTop (22));
    if (openPlugin.isVisible())
    {
        col.removeFromTop (4);
        auto pr = col.removeFromTop (22);
        openPlugin.setBounds (pr.removeFromLeft (pr.getWidth() / 2 - 3)); pr.removeFromLeft (6);
        notesBtn.setBounds (pr);
        col.removeFromTop (4);
        testBtn.setBounds (col.removeFromTop (22));
    }
    col.removeFromTop (8);
    reset.setBounds (col.removeFromTop (20)); col.removeFromTop (4);
    copyAll.setBounds (col.removeFromTop (20)); col.removeFromTop (8);
    crash.setBounds (col.removeFromTop (20)); col.removeFromTop (4);
    fill.setBounds (col.removeFromTop (20)); col.removeFromTop (4);
    songFill.setBounds (col.removeFromTop (20)); col.removeFromTop (8);   // 2.4.6
    unit.setBounds (col.removeFromTop (24).withTrimmedLeft (36));    // ("FEEL" beside it)
    return col.getY() + 4;
}

void DrumPanel::resized()
{
    {   // the left column: its own box, which scrolls when the window is too short for it
        const auto area = getLocalBounds().removeFromLeft (150).withTrimmedTop (36).withTrimmedBottom (2);
        colView.setBounds (area);
        int need = layoutColumn (area.getWidth());
        const bool scroll = need > area.getHeight();
        if (scroll) need = layoutColumn (area.getWidth() - colView.getScrollBarThickness());
        colBox.setSize (area.getWidth() - (scroll ? colView.getScrollBarThickness() : 0), juce::jmax (need, area.getHeight()));
    }

    // above the grid: the pattern's length and importing on the left, the room on the right
    auto tb = toolbar();
    length.setBounds (tb.removeFromLeft (96)); tb.removeFromLeft (8);
    importBtn.setBounds (tb.removeFromLeft (124)); tb.removeFromLeft (8);
    aiBtn.setBounds (tb.removeFromLeft (122)); tb.removeFromLeft (8);
    compactBtn.setBounds (tb.removeFromLeft (84)); tb.removeFromLeft (8);
    gridRes.setBounds (tb.removeFromLeft (juce::jmin (138, juce::jmax (90, tb.getWidth() - 320))));
    if (groupingBox.isVisible()) { tb.removeFromLeft (8); groupingBox.setBounds (tb.removeFromLeft (juce::jmin (96, juce::jmax (70, tb.getWidth() - 330)))); }
    roomLevel.setBounds (tb.removeFromRight (juce::jmin (130, juce::jmax (60, tb.getWidth() / 4))));
    tb.removeFromRight (6);
    room.setBounds (tb.removeFromRight (170));

    auto f = faceplate();
    auto inner = f.withTrimmedLeft (40).reduced (8, 0);
    auto left = inner.removeFromLeft (110);
    style.setBounds (left.withSizeKeepingCentre (110, 24).translated (0, -22));
    partBox.setBounds (left.withSizeKeepingCentre (110, 24).translated (0, 30));
    auto sc = screen();
    auto knobs = f.withTrimmedLeft (sc.getRight() - f.getX() + 20).reduced (0, 8);
    const int slot = juce::jlimit (56, 84, (knobs.getWidth() - 60) / 5), kw = slot - 6;
    swing->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    intensity->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    variation->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    humanize->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    volume->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    enabled.setBounds (knobs.removeFromLeft (60).withSizeKeepingCentre (26, 16));
    {   // 2.4.6: the rows stay at least 11 high; a short window scrolls them
        const auto ga = getLocalBounds().withTrimmedLeft (150).reduced (18, 0).withTrimmedTop (toolbar().getBottom() + 8).withTrimmedBottom (14);
        gridView.setBounds (ga);
        const int need = (int) grid.rows().size() * 11 + (st.riff().drums.bars > 1 ? 14 : 0);
        const bool scroll = need > ga.getHeight();
        grid.setSize (ga.getWidth() - (scroll ? gridView.getScrollBarThickness() + 2 : 0), juce::jmax (need, ga.getHeight()));
    }
}

juce::Rectangle<int> DrumPanel::toolbar() const
{
    return getLocalBounds().withTrimmedLeft (150).reduced (18, 0).withTrimmedTop (faceplate().getBottom() + 10).withHeight (24);
}

void DrumPanel::Grid::turnPage (int delta)
{
    const auto& d = st.riff().drums;
    const int pp = perPage(), pages = (d.bars + pp - 1) / pp;
    firstBar = juce::jlimit (0, juce::jmax (0, pages - 1), firstBar / pp + delta) * pp;
    repaint();
}

// 2.4.6: does the song's kit have a drum of its own for this lane? (Else a stand-in plays it.)
static bool kitHasOwn (const Project& p, int lane)
{
    if (lane < Lane::legacyCount) return true;
    if (p.drumKit == Kits::pluginKit) return p.drumNotes.hasOwn (lane);
    if (p.drumKit == Kits::classic) return true;    // the classic kit makes every drum
    if (auto* k = Kits::get (p.drumKit)) return k->hasKey (Lane::gmNote[lane]);
    if (auto* d = KitLibrary::find (p.drumKit)) return d->map.hasOwn (lane);
    return true;
}

static const char* gridLabel (int lane)
{
    static const char* names[] = { "CRASH", "RIDE", "OPEN HAT", "HI-HAT", "TOMS", "SNARE", "KICK",
                                   "CRASH 2", "CHINA", "SPLASH", "BELL", "PEDAL", "HIGH TOM", "MID TOM", "LOW TOM", "FLOOR", "FLOOR 2" };
    return names[juce::jlimit (0, Lane::count - 1, lane)];
}

std::vector<int> DrumPanel::Grid::rows() const
{
    if (compact) return { std::begin (Lane::compactOrder), std::end (Lane::compactOrder) };
    const auto& d = st.riff().drums;
    auto used = [&d] (int l) { auto& p = d.pattern[(size_t) l]; return std::any_of (p.begin(), p.end(), [] (uint8_t v) { return v != 0; }); };
    std::vector<int> r;
    for (int l : Lane::fullOrder)
    {
        if (kitHasOwn (st.project, l) || used (l)) r.push_back (l);
        if (l == Lane::tom5 && used (Lane::tom)) r.push_back (Lane::tom);   // a pattern from before 2.4.6: its toms walk round the kit
    }
    return r;
}

int DrumPanel::Grid::shown (int lane, int step) const
{
    const auto& d = st.riff().drums;
    const int own = d.pattern[(size_t) lane][(size_t) step];
    if (! compact || own) return own;
    auto rank = [] (int x) { return x == Step::accent ? 3 : x == Step::hit ? 2 : x == Step::ghost ? 1 : 0; };
    int v = 0;   // the strongest hit of the family's other drums
    for (int l = Lane::legacyCount; l < Lane::count; ++l)
        if (Lane::family (l) == lane && rank (d.pattern[(size_t) l][(size_t) step]) > rank (v)) v = d.pattern[(size_t) l][(size_t) step];
    return v;
}

void DrumPanel::Grid::paint (juce::Graphics& g)
{
    const auto& d = st.riff().drums;
    const int spb = juce::jmax (1, d.stepsPerBar()), first = paged() ? firstBar * spb : 0;
    const int steps = juce::jmin (d.length() - first, barsShown() * spb);   // the steps on this page
    if (steps <= 0) return;
    auto area = cellArea();
    const auto lanes = rows();
    const float rowH = (float) area.getHeight() / (float) juce::jmax (1, (int) lanes.size());
    const float colW = (float) area.getWidth() / (barsShown() * spb);
    const float labelSize = juce::jlimit (7.5f, 11.0f, rowH * 0.85f);   // smaller rows, smaller labels
    g.setFont (Theme::soft() ? Skin::ui (labelSize) : juce::Font (juce::FontOptions (labelSize, juce::Font::bold)));
    for (int row = 0; row < (int) lanes.size(); ++row)
    {
        const int l = lanes[(size_t) row];
        const float y = (float) area.getY() + row * rowH;
        g.setColour (Theme::muted);
        g.drawFittedText (Theme::label (compact ? juce::String (laneLabel (l)).toUpperCase() : juce::String (gridLabel (l))), 0, (int) y, 64, (int) rowH,
                          juce::Justification::centredRight, 1, 0.8f);
        for (int i = 0; i < steps; ++i)
        {
            auto cell = juce::Rectangle<float> ((float) area.getX() + i * colW, y, colW, rowH).reduced (colW > 14 ? 1.5f : 1.0f);
            const int v = shown (l, first + i);
            const int ownVel = d.velAt (l, first + i);
            // (2.4.6: in x/8, the first beat of each group is the shaded one)
            const bool beatCol = onDiv (i % spb, 1, juce::jmax (1, d.res))
                                 && (st.riff().beatUnit == 4 || [&] { const auto gs = st.riff().groupStarts(); const int b = (i % spb) / juce::jmax (1, d.res); return b < (int) gs.size() && gs[(size_t) b]; }());
            const bool barStart = i % spb == 0 && i > 0;
            if (barStart) cell.removeFromLeft (2.0f);   // a gap between bars
            if (v == Step::ghost)
            {
                // a ghost note: a small, dim mark
                auto c = cell.withSizeKeepingCentre (cell.getWidth() * 0.6f, cell.getHeight() * 0.5f);
                g.setColour (Theme::modern() ? (beatCol ? Theme::stepOffBeat : Theme::stepOff) : juce::Colour (0xff22263a));
                g.fillRoundedRectangle (cell, 2);
                g.setColour ((Theme::modern() ? Theme::stepSoft : juce::Colour (0xffff8a3d)).withAlpha (0.55f));
                g.fillRoundedRectangle (c, 2);
            }
            else if (v && ownVel > 0)
            {
                // 2.4.6: a hit with its own loudness: filled up from the bottom as far as it's loud
                const auto c = v == Step::accent ? (Theme::modern() ? Theme::accent : Theme::rec) : (Theme::modern() ? Theme::stepSoft : juce::Colour (0xffff8a3d));
                g.setColour (Theme::modern() ? (beatCol ? Theme::stepOffBeat : Theme::stepOff) : juce::Colour (0xff2c3044));
                g.fillRoundedRectangle (cell, 2);
                auto f = cell;
                g.setColour (c); g.fillRoundedRectangle (f.removeFromBottom (juce::jmax (3.0f, cell.getHeight() * (float) ownVel / 127.0f)), 2);
            }
            else if (v && Theme::modern()) { g.setColour (v == Step::accent ? Theme::accent : Theme::stepSoft); g.fillRoundedRectangle (cell, 4); }
            else if (v) { Skin::led (g, cell.reduced (1), true, v == Step::accent ? Theme::rec : juce::Colour (0xffff8a3d)); }
            else
            {
                g.setColour (Theme::modern() ? (beatCol ? Theme::stepOffBeat : Theme::stepOff) : (beatCol ? juce::Colour (0xff2c3044) : juce::Colour (0xff22263a)));
                g.fillRoundedRectangle (cell, 2);
            }
            if (const int art = v ? d.artAt (l, first + i) : 0; art != 0)
            {   // 2.4.6: how it's played: a half-filled ring (half open), a ring with a dot (just a crack), a bar at the end (choked), an X (a sidestick, as in drum notation), a slash (a rimshot)
                const float sz = juce::jlimit (4.0f, 8.0f, juce::jmin (cell.getWidth(), cell.getHeight()) * 0.55f);
                const auto mark = juce::Rectangle<float> (sz, sz).withCentre ({ cell.getRight() - sz * 0.5f - 1.0f, cell.getY() + sz * 0.5f + 1.0f });
                const auto ink = Theme::isLight ? Theme::text : juce::Colours::white;
                g.setColour (ink);
                if (art == Art::choke) { g.fillRect (cell.getRight() - 3.0f, cell.getY() + 2.0f, 2.0f, cell.getHeight() - 4.0f); }
                else if (art == Art::stick || art == Art::rim)
                {
                    const float xs = juce::jlimit (5.0f, 11.0f, juce::jmin (cell.getWidth(), cell.getHeight()) - 2.0f);   // (in the middle, as big as fits)
                    const auto x = juce::Rectangle<float> (xs, xs).withCentre (cell.getCentre());
                    if (art == Art::stick) g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 2.0f);
                    g.drawLine ({ x.getBottomLeft(), x.getTopRight() }, 2.0f);
                }
                else
                {
                    g.drawEllipse (mark.reduced (0.5f), 1.2f);
                    if (art == Art::half) { juce::Path p; p.addPieSegment (mark, juce::MathConstants<float>::pi, juce::MathConstants<float>::twoPi, 0.0f); g.fillPath (p); }
                    else g.fillEllipse (mark.withSizeKeepingCentre (sz * 0.35f, sz * 0.35f));
                }
            }
            if (velShown >= 0 && l == lastLane && first + i == lastStep)
            {   // the loudness being dragged
                g.setColour (Theme::isLight ? Theme::text : juce::Colours::white);
                g.setFont (Skin::font (juce::jlimit (8.0f, 11.0f, rowH * 0.8f), true));
                g.drawText (juce::String (velShown), cell.expanded (12, 0).translated (0, -rowH), juce::Justification::centred);
            }
            if (first + i == playStep) { g.setColour (Theme::isLight ? Theme::text : juce::Colours::white); g.drawRoundedRectangle (cell, 2, 1.5f); }
        }
    }
    // bar lines, and bar numbers when the pattern is longer than a bar
    if (d.bars > 1)
        for (int b = 0; b < (steps + spb - 1) / spb; ++b)
        {
            const float x = (float) area.getX() + b * spb * colW;
            if (b > 0) { g.setColour ((Theme::modern() ? Theme::accent : juce::Colour (0xfff1e9d2)).withAlpha (0.7f)); g.fillRect (x - 1.0f, (float) area.getY(), 2.0f, (float) area.getHeight()); }
            g.setColour (Theme::muted);
            g.setFont (Skin::font (9.5f, true));
            const int bar = first / spb + b + 1;
            g.drawText (Theme::label ("BAR ") + juce::String (bar) + (paged() && b == 0 ? (Theme::soft() ? " of " : " OF ") + juce::String (d.bars) : juce::String()),
                        juce::Rectangle<float> (x + 3, (float) area.getY() - 13, 90, 12), juce::Justification::centredLeft);
        }
    if (paged())
    {
        // page arrows in the corner above the lane names
        const int pages = (d.bars + perPage() - 1) / perPage(), page = firstBar / perPage();
        for (bool next : { false, true })
        {
            const auto r = pageArrow (next);
            const bool can = next ? page < pages - 1 : page > 0;
            g.setColour ((Theme::modern() ? Theme::stepOff : juce::Colour (0xff2c3044)).withAlpha (can ? 1.0f : 0.4f));
            g.fillRoundedRectangle (r, 3);
            juce::Path tri;
            const auto c = r.getCentre();
            if (next) tri.addTriangle (c.x - 3, c.y - 4, c.x - 3, c.y + 4, c.x + 4, c.y);
            else      tri.addTriangle (c.x + 3, c.y - 4, c.x + 3, c.y + 4, c.x - 4, c.y);
            g.setColour ((Theme::modern() ? Theme::text : juce::Colour (0xfff1e9d2)).withAlpha (can ? 0.95f : 0.35f));
            g.fillPath (tri);
        }
    }
}

bool DrumPanel::Grid::cellAt (juce::Point<float> pt, int& lane, int& step) const
{
    const auto& d = st.riff().drums;
    const int spb = juce::jmax (1, d.stepsPerBar()), first = paged() ? firstBar * spb : 0, shown = barsShown() * spb;
    auto area = cellArea();
    if (d.length() <= 0 || ! area.toFloat().contains (pt)) return false;
    const auto lanes = rows();
    const int row = (int) ((pt.y - (float) area.getY()) / ((float) area.getHeight() / (float) juce::jmax (1, (int) lanes.size())));
    if (row < 0 || row >= (int) lanes.size()) return false;
    lane = lanes[(size_t) row];
    step = first + (int) ((pt.x - (float) area.getX()) / ((float) area.getWidth() / shown));
    return step >= first && step < juce::jmin (d.length(), first + shown);
}

void DrumPanel::Grid::mouseDown (const juce::MouseEvent& e)
{
    // click: off > hit > accent > off. Right-click (or Alt/Option-click): a ghost note.
    // Drag along to paint the same step into the next cells.
    int lane, step;
    dragValue = -1;
    if (paged())
        for (bool next : { false, true })
            if (pageArrow (next).expanded (2).contains (e.position)) { turnPage (next ? 1 : -1); return; }
    if (! cellAt (e.position, lane, step)) return;
    auto& pat = st.riff().drums.pattern;
    if (compact && pat[(size_t) lane][(size_t) step] == Step::off && shown (lane, step) != 0)
    {
        // COMPACT, on a hit of another drum of the family (a china on the crash lane...): clear it
        for (int l = Lane::legacyCount; l < Lane::count; ++l)
            if (Lane::family (l) == lane) pat[(size_t) l][(size_t) step] = Step::off;
        dragValue = Step::off; lastLane = lane; lastStep = step;
        repaint();
        if (onEdit) onEdit();
        return;
    }
    auto& v = pat[(size_t) lane][(size_t) step];
    velDrag = velMoved = false; velShown = -1;
    if (v != Step::off && ! e.mods.isPopupMenu() && ! e.mods.isAltDown())
    {   // a hit: a drag up or down sets its loudness; a click (on mouse up) steps it on as before
        velDrag = true; lastLane = lane; lastStep = step;
        const int own = st.riff().drums.velAt (lane, step);
        velStart = own > 0 ? own : juce::roundToInt (stepVelocity (v) * 127.0f);
        return;
    }
    if (v != Step::off && e.mods.isPopupMenu() && (lane == Lane::ohh || lane == Lane::snare || Lane::isCrash (lane) || Lane::family (lane) == Lane::ride))
    {   // 2.4.6: right-click on an open hat, a snare or a cymbal: how it's played (and the ghost note, as before)
        showArtMenu (lane, step);
        return;
    }
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) v = v == Step::ghost ? Step::off : Step::ghost;
    else v = (uint8_t) (v == Step::off ? Step::hit : v == Step::hit ? Step::accent : Step::off);
    if (auto& lv = st.riff().drums.vel[(size_t) lane]; step < (int) lv.size()) lv[(size_t) step] = 0;   // (a new hit: as its step says)
    if (auto& la = st.riff().drums.art[(size_t) lane]; step < (int) la.size()) la[(size_t) step] = 0;
    if (auto& lf = st.riff().drums.feel[(size_t) lane]; step < (int) lf.size()) lf[(size_t) step] = 0;   // (2.4.6: and on the grid)
    dragValue = v; lastLane = lane; lastStep = step;
    repaint();
    if (onEdit) onEdit();
}

void DrumPanel::Grid::showArtMenu (int lane, int step)
{
    const int now = st.riff().drums.artAt (lane, step);
    const bool ghost = st.riff().drums.pattern[(size_t) lane][(size_t) step] == Step::ghost;
    juce::PopupMenu m;
    if (lane == Lane::ohh)
    {
        m.addItem (1, "Open", true, now == Art::normal);
        m.addItem (2, "Half open", true, now == Art::half);
        m.addItem (3, "Just a crack", true, now == Art::crack);
    }
    else if (lane == Lane::snare)
    {
        m.addItem (1, TRANS ("Snare"), true, now == Art::normal);
        m.addItem (5, st.engine.kitHasSidestick (st.project) ? TRANS ("Sidestick") : TRANS ("Sidestick (this kit has none: it plays a softer snare)"),
                   true, now == Art::stick);
        const bool noNote = st.project.drumKit == Kits::pluginKit && st.project.drumNotes.rimshot < 0;   // (every other kit plays one)
        m.addItem (6, noNote ? TRANS ("Rimshot (no note set for it: it plays the snare)") : TRANS ("Rimshot"), true, now == Art::rim);
    }
    else
    {
        m.addItem (1, "Let it ring", true, now == Art::normal);
        m.addItem (4, "Choke (grab it on the next step)", true, now == Art::choke);
    }
    m.addSeparator();
    m.addItem (10, "Ghost note", true, ghost);
    m.addItem (11, "Clear");
    juce::Component::SafePointer<Grid> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, lane, step] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& d = safe->st.riff().drums;
        if (step >= d.length()) return;
        auto& v = d.pattern[(size_t) lane][(size_t) step];
        auto& a = d.art[(size_t) lane];
        if (r == 10) v = (uint8_t) (v == Step::ghost ? Step::hit : Step::ghost);
        else if (r == 11) { v = Step::off; if (step < (int) a.size()) a[(size_t) step] = 0; }
        else
        {
            const uint8_t art = r == 2 ? Art::half : r == 3 ? Art::crack : r == 4 ? Art::choke : r == 5 ? Art::stick : r == 6 ? Art::rim : Art::normal;
            if (a.size() != (size_t) d.length()) a.resize ((size_t) d.length(), 0);
            a[(size_t) step] = art;
        }
        d.style = "Custom";
        safe->repaint();
        if (safe->onEdit) safe->onEdit();
    });
}

void DrumPanel::Grid::mouseUp (const juce::MouseEvent&)
{
    if (! velDrag) return;
    velDrag = false;
    auto& d = st.riff().drums;
    if (! velMoved && lastLane >= 0 && lastStep >= 0)
    {   // a click on a hit: hit > accent > off
        auto& v = d.pattern[(size_t) lastLane][(size_t) lastStep];
        v = (uint8_t) (v == Step::hit ? Step::accent : Step::off);
        if (v == Step::off && lastStep < (int) d.vel[(size_t) lastLane].size()) d.vel[(size_t) lastLane][(size_t) lastStep] = 0;
        if (v == Step::off && lastStep < (int) d.art[(size_t) lastLane].size()) d.art[(size_t) lastLane][(size_t) lastStep] = 0;
        if (onEdit) onEdit();
    }
    else if (velMoved && onEdit) onEdit();
    velShown = -1;
    repaint();
}

void DrumPanel::Grid::mouseDrag (const juce::MouseEvent& e)
{
    if (velDrag)
    {
        const int dy = e.getDistanceFromDragStartY();
        if (! velMoved && std::abs (dy) < 4) return;
        velMoved = true;
        auto& d = st.riff().drums;
        auto& lv = d.vel[(size_t) lastLane];
        if (lv.size() != (size_t) d.length()) lv.resize ((size_t) d.length(), 0);
        velShown = juce::jlimit (1, 127, velStart - dy);   // up is louder, a pixel a step
        lv[(size_t) lastStep] = (uint8_t) velShown;
        d.style = "Custom";
        repaint();
        return;
    }
    int lane, step;
    if (dragValue < 0 || ! cellAt (e.position, lane, step) || lane != lastLane || step == lastStep) return;
    auto& lanePat = st.riff().drums.pattern[(size_t) lane];
    for (int i = juce::jmin (step, lastStep); i <= juce::jmax (step, lastStep); ++i) lanePat[(size_t) i] = (uint8_t) dragValue;
    lastStep = step;
    repaint();
    if (onEdit) onEdit();
}

// ================================================================ TunerPanel
TunerPanel::TunerPanel (AppState& s) : st (s)
{
    addAndMakeVisible (muteOut);
    muteOut.onClick = [this] { st.engine.setMasterMute (muteOut.getToggleState() && isShowing()); };
    // 2.4.5: tunings, A4 and the strobe
    auto* us = st.props.getUserSettings();
    int id = 1;
    for (auto& t : Tuner::tunings()) tuning.addItem (t.name, id++);
    tuning.setSelectedItemIndex (juce::jlimit (0, (int) Tuner::tunings().size() - 1, us->getIntValue ("tunerTuning", 1)), juce::dontSendNotification);
    tuning.setTooltip (TRANS ("The strings to tune to: each note shows which string it's for. Chromatic: any note"));
    tuning.onChange = [this] { st.props.getUserSettings()->setValue ("tunerTuning", tuning.getSelectedItemIndex()); has = false; repaint(); };
    a4.setSliderStyle (juce::Slider::IncDecButtons);
    a4.setRange (430, 450, 1);
    a4.setValue (us->getIntValue ("tunerA4", 440), juce::dontSendNotification);
    a4.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 56, 24);
    a4.setTextValueSuffix (" Hz");
    a4.setTooltip (TRANS ("The pitch A is tuned to: 440 Hz is standard. Match a piano or a recording that's a little sharp or flat"));
    a4.onValueChange = [this] { st.props.getUserSettings()->setValue ("tunerA4", (int) a4.getValue()); };
    a4Label.setText ("A4 =", juce::dontSendNotification);
    a4Label.setJustificationType (juce::Justification::centredRight);
    a4Label.setColour (juce::Label::textColourId, Theme::text);
    strobeBtn.setClickingTogglesState (true);
    strobeBtn.setToggleState (us->getBoolValue ("tunerStrobe", false), juce::dontSendNotification);
    strobeBtn.setTooltip (TRANS ("STROBE: bands that drift left when flat and right when sharp, and stand still in tune. Finer than the needle"));
    strobeBtn.onClick = [this] { st.props.getUserSettings()->setValue ("tunerStrobe", strobeBtn.getToggleState()); repaint(); };
    for (auto* c : std::initializer_list<juce::Component*> { &tuning, &a4, &a4Label, &strobeBtn }) addAndMakeVisible (c);
}
TunerPanel::~TunerPanel() { st.engine.setMasterMute (false); }

const Tuner::Tuning& TunerPanel::currentTuning() const
{
    const auto& all = Tuner::tunings();
    return all[(size_t) juce::jlimit (0, (int) all.size() - 1, tuning.getSelectedItemIndex())];
}

void TunerPanel::visibilityChanged()
{
    if (isShowing()) startTimerHz (30); else stopTimer();
    st.engine.setMasterMute (muteOut.getToggleState() && isShowing());
}

void TunerPanel::timerCallback()
{
    if (! isShowing()) { stopTimer(); st.engine.setMasterMute (false); return; }
    // the strobe moves between readings too
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    const double dt = lastTick > 0 ? juce::jlimit (0.0, 0.2, now - lastTick) : 0.0;
    lastTick = now;
    if (strobeBtn.getToggleState() && has) { strobePhase += cents / 50.0 * 1.5 * dt; repaint(); }
    const int n = st.engine.readTuner (tmp.data(), (int) tmp.size());
    if (n <= 0) return;
    const int keep = (int) hist.size();
    if (n >= keep) std::copy (tmp.begin() + (n - keep), tmp.begin() + n, hist.begin());
    else { std::move (hist.begin() + n, hist.end(), hist.begin()); std::copy (tmp.begin(), tmp.begin() + n, hist.end() - n); }
    if (! st.engine.isInputEnabled()) { has = false; detail = "turn on the input to tune"; repaint(); return; }
    const auto& t = currentTuning();
    const double ref = a4.getValue();
    const double lowest = Tuner::lowestHz (t, ref);
    double sr = st.engine.getSampleRate();
    // about four periods of the lowest note; low tunings (bass, 7-string) are read at half the rate, which is plenty for them
    const bool halve = lowest < 55.0;
    std::vector<float> work;
    const float* buf = nullptr; int len = 0;
    if (halve)
    {
        const int want = juce::jmin (keep, juce::jmax (4096, (int) (sr / lowest * 5)));
        work.resize ((size_t) want / 2);
        const float* src = hist.data() + (keep - want);
        for (size_t k = 0; k < work.size(); ++k) work[k] = 0.5f * (src[2 * k] + src[2 * k + 1]);
        buf = work.data(); len = (int) work.size(); sr /= 2;
    }
    else { len = 4096; buf = hist.data() + (keep - len); }
    const float f = Tuner::detect (buf, len, sr, lowest);
    if (f > 0)
    {
        const auto m = Tuner::matchString (t, f, ref);
        if (m.string >= 0)
        {   // a tuning: how far off the string it's for
            note = Tuner::noteName (m.target); octave = m.target / 12 - 1; cents = (float) m.cents; stringIdx = m.string;
        }
        else
        {
            auto nn = Tuner::noteFor (f, ref);
            note = nn.name; octave = nn.octave; cents = (float) nn.cents; stringIdx = -1;
        }
        has = true;
        const int c = (int) std::lround (cents);
        detail = (c > 0 ? "+" : "") + juce::String (c) + " cents   " + juce::String (f, 1) + " Hz"
               + (stringIdx >= 0 ? "   string " + juce::String ((int) t.strings.size() - stringIdx) : juce::String());
        repaint();
    }
}

void TunerPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (20);
    r.removeFromTop (36);   // (the tuning, A4 and STROBE)
    const bool inTune = has && std::abs (cents) <= 4;
    g.setColour (inTune ? Theme::ok : (has ? Theme::text : Theme::muted));
    g.setFont (Skin::font (64.0f, true));
    auto noteArea = r.removeFromTop (76);
    g.drawText (has ? note + juce::String (octave) : "-", noteArea, juce::Justification::centred);
    auto scale = r.removeFromTop (44).withSizeKeepingCentre (460, 40).toFloat();
    g.setColour (Theme::modern() ? Theme::screen : juce::Colour (0xff0b0b0c)); g.fillRoundedRectangle (scale, 8);
    g.setColour (Theme::line); g.drawRoundedRectangle (scale, 8, 1);
    if (strobeBtn.getToggleState())
    {   // STROBE: bands that drift with the error (still when in tune); three rows, each twice as fine
        g.saveState();
        g.reduceClipRegion (scale.reduced (2).toNearestInt());
        const auto col = ! has ? Theme::muted.withAlpha (0.35f) : inTune ? Theme::ok : Theme::accent;
        const float rowH = (scale.getHeight() - 8) / 3.0f;
        for (int row = 0; row < 3; ++row)
        {
            const float band = 40.0f / (float) (1 << row);
            const float off = (float) std::fmod (strobePhase * (1 << row) * band * 2, band * 2);
            g.setColour (col.withAlpha (row == 0 ? 0.9f : row == 1 ? 0.7f : 0.5f));
            for (float x = scale.getX() - band * 2 + off; x < scale.getRight(); x += band * 2)
                g.fillRect (x, scale.getY() + 4 + row * rowH, band, rowH - 1);
        }
        g.restoreState();
    }
    else
    {
        for (int c = -50; c <= 50; c += 10)
        {
            const float x = scale.getCentreX() + c / 50.0f * (scale.getWidth() / 2 - 8);
            g.setColour (c == 0 ? Theme::ok.withAlpha (0.6f) : Theme::line2);
            g.fillRect (x - (c == 0 ? 1.0f : 0.5f), scale.getY() + 4, c == 0 ? 2.0f : 1.0f, scale.getHeight() - 8);
        }
        if (has)
        {
            const float x = scale.getCentreX() + juce::jlimit (-50.0f, 50.0f, cents) / 50.0f * (scale.getWidth() / 2 - 8);
            g.setColour (inTune ? Theme::ok : Theme::accent);
            g.fillRoundedRectangle (x - 2, scale.getY() + 4, 4, scale.getHeight() - 8, 2);
        }
    }
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    g.drawText (detail, r.removeFromTop (28), juce::Justification::centred);
    // the tuning's strings, lowest on the left; the one playing is lit
    const auto& t = currentTuning();
    if (! t.strings.empty())
    {
        const int ns = (int) t.strings.size();
        auto row = r.removeFromTop (40).withSizeKeepingCentre (ns * 54, 34);
        for (int i = 0; i < ns; ++i)
        {
            auto cell = row.removeFromLeft (54).reduced (4, 0).toFloat();
            const bool on = has && i == stringIdx;
            g.setColour (on ? (inTune ? Theme::ok : Theme::accent) : Theme::line);
            g.drawRoundedRectangle (cell, 6, on ? 2.0f : 1.0f);
            g.setColour (on ? Theme::text : Theme::muted);
            g.setFont (Skin::font (15.0f, on));
            g.drawText (Tuner::noteName (t.strings[(size_t) i]), cell, juce::Justification::centred);
        }
    }
}

void TunerPanel::resized()
{
    auto r = getLocalBounds();
    muteOut.setBounds (r.removeFromBottom (40).withSizeKeepingCentre (230, 24));
    auto top = r.reduced (20, 0).withTrimmedTop (16).removeFromTop (26).withSizeKeepingCentre (620, 26);
    tuning.setBounds (top.removeFromLeft (300));
    top.removeFromLeft (16);
    a4Label.setBounds (top.removeFromLeft (46));
    a4.setBounds (top.removeFromLeft (140));
    top.removeFromLeft (16);
    strobeBtn.setBounds (top.removeFromLeft (100));
}

// ================================================================ SetupPanel

// ---------------------------------------------------------------- the foot switch pop-up
namespace
{
struct FootSwitchBox : juce::Component
{
    explicit FootSwitchBox (FootSwitch& f) : fs (f)
    {
        title.setText ("FOOT SWITCH", juce::dontSendNotification);
        title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, Theme::text);
        inputLabel.setText ("MIDI input", juce::dontSendNotification);
        inputLabel.setColour (juce::Label::textColourId, Theme::text);
        input.addItem (TRANS ("Off"), 1);
        input.addItem (TRANS ("All MIDI inputs"), 2);
        int id = 10;
        for (auto& d : juce::MidiInput::getAvailableDevices()) { input.addItem (d.name, id); ids.set (id, d.identifier); ++id; }
        input.setSelectedId (fs.input().isEmpty() ? 1 : fs.input() == FootSwitch::allInputs ? 2 : 1, juce::dontSendNotification);
        for (auto it = ids.begin(); it != ids.end(); ++it) if (it.getValue() == fs.input()) input.setSelectedId (it.getKey(), juce::dontSendNotification);
        input.onChange = [this]
        {
            const int sel = input.getSelectedId();
            fs.setInput (sel == 1 ? juce::String() : sel == 2 ? juce::String (FootSwitch::allInputs) : ids[sel]);
        };
        latching.setButtonText (TRANS ("Latching pedal (each press switches between on and off)"));
        latching.setToggleState (fs.latching(), juce::dontSendNotification);
        latching.onClick = [this] { fs.setLatching (latching.getToggleState()); };
        for (auto* c : std::initializer_list<juce::Component*> { &title, &inputLabel, &input, &latching, &last, &hint }) addAndMakeVisible (c);
        for (int a = 0; a < (int) FootSwitch::Action::count; ++a)
        {
            auto* row = rows.add (new Row());
            row->name.setText (FootSwitch::actionName ((FootSwitch::Action) a), juce::dontSendNotification);
            row->name.setColour (juce::Label::textColourId, Theme::text);
            row->binding.setColour (juce::Label::textColourId, Theme::accent);
            row->learn.setClickingTogglesState (true);
            row->learn.setTooltip (TRANS ("Then press the pedal (or key, or button) to use for this"));
            row->learn.onClick = [this, a]
            {
                const bool on = rows[a]->learn.getToggleState();
                for (int k = 0; k < rows.size(); ++k) if (k != a) rows[k]->learn.setToggleState (false, juce::dontSendNotification);
                fs.learn (on ? (FootSwitch::Action) a : FootSwitch::Action::count);
                update();
            };
            row->clear.setTooltip (TRANS ("Forget this pedal"));
            row->clear.onClick = [this, a] { fs.setBinding ((FootSwitch::Action) a, {}); update(); };
            for (auto* c : std::initializer_list<juce::Component*> { &row->name, &row->binding, &row->learn, &row->clear }) addAndMakeVisible (c);
        }
        last.setColour (juce::Label::textColourId, Theme::muted);
        last.setFont (juce::FontOptions (12.5f));
        hint.setText ("Pedals that work like a keyboard need no setup: Space plays and stops, R records, and the arrow or Page Up/Down keys switch riffs.",
                      juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, Theme::muted);
        hint.setFont (juce::FontOptions (12.5f));
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setMinimumHorizontalScale (1.0f);   // wrap, don't squeeze
        fs.onLearned = [this] { for (auto* r : rows) r->learn.setToggleState (false, juce::dontSendNotification); update(); };
        fs.onMessage = [this] { last.setText ("Last from the pedal: " + fs.lastMessage(), juce::dontSendNotification); };
        update();
        setSize (520, 160 + (int) FootSwitch::Action::count * 32 + 60);
    }
    ~FootSwitchBox() override
    {
        fs.learn (FootSwitch::Action::count);
        fs.onLearned = nullptr; fs.onMessage = nullptr;
        if (onClose) onClose();
    }
    void update()
    {
        for (int a = 0; a < rows.size(); ++a)
        {
            const auto b = fs.binding ((FootSwitch::Action) a);
            const bool learning = fs.learningAction() == (FootSwitch::Action) a;
            rows[a]->binding.setText (learning ? juce::String ("Press the pedal...") : FootSwitch::describe (b), juce::dontSendNotification);
            rows[a]->binding.setColour (juce::Label::textColourId, learning ? Theme::rec : b.type == FootSwitch::Binding::none ? Theme::muted : Theme::accent);
            rows[a]->clear.setEnabled (b.type != FootSwitch::Binding::none);
        }
    }
    void paint (juce::Graphics& g) override { g.fillAll (Theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        title.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        auto in = r.removeFromTop (28);
        inputLabel.setBounds (in.removeFromLeft (90));
        input.setBounds (in.removeFromLeft (260));
        latching.setBounds (r.removeFromTop (28));
        r.removeFromTop (8);
        for (auto* row : rows)
        {
            auto line = r.removeFromTop (32).reduced (0, 2);
            row->clear.setBounds (line.removeFromRight (30)); line.removeFromRight (6);
            row->learn.setBounds (line.removeFromRight (80)); line.removeFromRight (10);
            row->name.setBounds (line.removeFromLeft (200));
            row->binding.setBounds (line);
        }
        r.removeFromTop (6);
        last.setBounds (r.removeFromTop (22));
        hint.setBounds (r);
    }
    struct Row { juce::Label name, binding; juce::TextButton learn { TRANS ("LEARN") }, clear { TRANS ("X") }; };
    FootSwitch& fs;
    juce::Label title, inputLabel, last, hint;
    juce::ComboBox input;
    juce::ToggleButton latching;
    juce::OwnedArray<Row> rows;
    juce::HashMap<int, juce::String> ids;
    std::function<void()> onClose;
};
}

std::unique_ptr<juce::Component> makeFootSwitchBox (FootSwitch& f) { return std::make_unique<FootSwitchBox> (f); }

SetupPanel::SetupPanel (AppState& s) : st (s)
{
    selector = std::make_unique<juce::AudioDeviceSelectorComponent> (st.engine.deviceManager, 1, 16, 2, 2, false, false, false, false);
    selector->setSize (520, 360);
    selView.setViewedComponent (selector.get(), false);
    selView.setScrollBarsShown (true, false);
    hookDeviceTypeBox();
    styleHeading (inHead, TRANS ("Guitar input")); styleHeading (latHead, TRANS ("Latency compensation"));
    chanLabel.setText ("Input channel", juce::dontSendNotification);
    gain = std::make_unique<Knob> ("Input gain", 0.0, 4.0, 0.05, 1.0, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; });
    gain->setValue (st.props.getUserSettings()->getDoubleValue ("inputGain", 1.0));
    gain->onChange = [this] (double v) { st.engine.setInputGain ((float) v); st.props.getUserSettings()->setValue ("inputGain", v); st.refresh (R_SETUP); };
    monitor.setToggleState (st.engine.getMonitor(), juce::dontSendNotification);
    monitor.onClick = [this] { st.engine.setMonitor (monitor.getToggleState()); st.refresh (R_TRANSPORT); };
    channel.onChange = [this]
    {
        const int id = channel.getSelectedId();
        st.engine.setInputChannel (id == 1000 ? -1 : id - 1);
        st.refresh (R_SETUP | R_EDITOR);   // (2.4.6: the layers without an input of their own have this one)
    };
    offset.setSliderStyle (juce::Slider::LinearHorizontal);
    offset.setRange (-50, 200, 1);
    offset.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    offset.setTextValueSuffix (" ms");
    offset.onValueChange = [this]
    {   // a calibrated device keeps its own (in the settings, for every song); otherwise it's the song's
        auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
        if (dev != nullptr && st.engine.hasDeviceOffset())
        {
            st.engine.deviceOffsetMs.store ((int) offset.getValue());
            st.props.getUserSettings()->setValue (AudioEngine::calibrationKey (*dev), (int) offset.getValue());
            return;
        }
        st.project.latencyOffsetMs = (int) offset.getValue(); st.changed (0, false);
        forgetCal.setEnabled (st.engine.hasDeviceOffset() || st.project.latencyOffsetMs != 0);
    };
    calibrate.setTooltip (TRANS ("Measure the real delay: RiffForge plays clicks and listens for them on the guitar input, then sets the extra offset for this audio device"));
    calibrate.onClick = [this] { startCalibration(); };
    // 2.4.5: was FORGET, and only showed after calibrating, so people couldn't find their way back
    forgetCal.setTooltip (TRANS ("Go back to the latency your audio driver reports: forgets this device's calibration and sets the extra offset to 0"));
    forgetCal.onClick = [this]
    {
        if (auto* dev = st.engine.deviceManager.getCurrentAudioDevice()) st.props.getUserSettings()->removeValue (AudioEngine::calibrationKey (*dev));
        if (st.project.latencyOffsetMs != 0) { st.project.latencyOffsetMs = 0; st.changed (0, false); }
        loadDeviceOffset();
        rebuild();
    };
    offset.onDragEnd = [this] { if (Diagnostics::isOn()) Diagnostics::log ("Extra offset set to " + juce::String (st.project.latencyOffsetMs) + " ms\n" + st.engine.latencyReport (st.engine.effectiveOffsetMs (st.project.latencyOffsetMs))); };
    offsetLabel.setText ("Extra offset", juce::dontSendNotification);
    latInfo.setColour (juce::Label::textColourId, Theme::text);
    latInfo.setJustificationType (juce::Justification::topLeft);
    help.setColour (juce::Label::textColourId, Theme::muted);
    help.setFont (juce::FontOptions (12.5f));
    help.setJustificationType (juce::Justification::topLeft);
    help.setText (juce::String ("Recorded takes are shifted earlier by the round-trip latency your driver reports, plus any plugin latency. "
                                "If takes still sound late against the drums, raise the extra offset; if early, lower it.\n\n")
                  + latencyTip(),
                  juce::dontSendNotification);
    styleHeading (updHead, TRANS ("App updates"));
    updVersion.setText (TRANS ("Version") + " " + (juce::JUCEApplicationBase::getInstance() != nullptr ? juce::JUCEApplicationBase::getInstance()->getApplicationVersion() : juce::String()),
                        juce::dontSendNotification);
    updVersion.setColour (juce::Label::textColourId, Theme::text);
    autoUpdate.setTooltip (TRANS ("When on, RiffForge looks for a newer version on GitHub each time it starts and offers to install it"));
    autoUpdate.onClick = [this] { st.props.getUserSettings()->setValue ("autoCheckUpdates", autoUpdate.getToggleState()); };
    checkNow.setTooltip (TRANS ("Look for a newer version of RiffForge now"));
    checkNow.onClick = [this] { if (onCheckForUpdates) onCheckForUpdates(); };
    // 2.4.6: LANGUAGE. English for now; translations arrive in 2.5.1 (or as a file of your own: Language.h)
    langLabel.setText (TRANS ("LANGUAGE"), juce::dontSendNotification);
    langLabel.setFont (Skin::caption (11.5f, 0.06f));
    langLabel.setColour (juce::Label::textColourId, Theme::muted);
    language.setTooltip (TRANS ("The language RiffForge's screens are in. Automatic: your computer's language, when there's a translation for it (English otherwise). It changes the next time RiffForge starts"));
    {
        const auto chosen = Language::chosen (*st.props.getUserSettings());
        language.addItem (TRANS ("Auto language"), 1);
        langCodes = { "auto" };
        for (auto& l : Language::available()) { language.addItem (l.name, (int) langCodes.size() + 1); langCodes.add (l.code); }
        language.setSelectedId (juce::jmax (0, langCodes.indexOf (chosen)) + 1, juce::dontSendNotification);
    }
    language.onChange = [this]
    {
        const int i = language.getSelectedId() - 1;
        if (i < 0 || i >= langCodes.size()) return;
        Language::choose (*st.props.getUserSettings(), langCodes[i]);
        st.props.saveIfNeeded();
        st.say (TRANS ("The new language is used the next time RiffForge starts"));
    };
    styleHeading (diagHead, TRANS ("Troubleshooting"));
    diagToggle.setTooltip (TRANS ("Keep a log of your computer and audio devices in a text file on your Desktop, to help track down problems"));
    diagToggle.onClick = [this] { setDiagnostics (diagToggle.getToggleState()); };
    diagInfo.setColour (juce::Label::textColourId, Theme::muted);
    diagInfo.setFont (juce::FontOptions (12.5f));
    diagInfo.setJustificationType (juce::Justification::topLeft);
    diagShow.setTooltip ("Show the diagnostic log file in " + juce::String (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX ? "Finder" : "your file manager"));
    diagShow.onClick = [] { auto f = Diagnostics::logFile(); if (f.existsAsFile()) f.revealToUser(); else f.getParentDirectory().revealToUser(); };
    updateDiagnostics();
    styleHeading (communityHead, TRANS ("Community"));
    communityText.setText ("Share riffs, get help, suggest ideas.", juce::dontSendNotification);
    communityText.setColour (juce::Label::textColourId, Theme::muted);
    discord.setTooltip (TRANS ("Share riffs, get help and suggest ideas: opens the RiffForge Discord in your web browser"));
    styleHeading (footHead, TRANS ("Foot switch"));
    footStatus.setColour (juce::Label::textColourId, Theme::muted);
    footStatus.setFont (juce::FontOptions (12.5f));
    footStatus.setMinimumHorizontalScale (0.8f);
    footSetup.setTooltip (TRANS ("Record, play and switch riffs with a MIDI foot switch or controller: choose its input and teach RiffForge its pedals"));
    footSetup.onClick = [this]
    {
        if (st.footSwitch == nullptr) return;
        auto box = std::make_unique<FootSwitchBox> (*st.footSwitch);
        box->onClose = [safe = juce::Component::SafePointer<SetupPanel> (this)] { if (safe) safe->updateFootStatus(); };
        juce::CallOutBox::launchAsynchronously (std::move (box), footSetup.getScreenBounds(), nullptr);
    };
    discord.onClick = [] { juce::URL ("https://discord.gg/MGCbetZPn8").launchInDefaultBrowser(); };
    feedbackBtn.setTooltip (TRANS ("Report a bug or suggest an idea to the RiffForge team (sends your RiffForge version, system and audio settings with it)"));
    feedbackBtn.onClick = [this] { if (onSendFeedback) onSendFeedback(); };
    styleHeading (folderHead, TRANS ("Folders"));
    projName.setText ("Projects", juce::dontSendNotification);
    expName.setText ("Exports", juce::dontSendNotification);
    recName.setText ("Crash recovery", juce::dontSendNotification);
    takName.setText ("Recordings", juce::dontSendNotification);
    recNote.setText ("Keep it on an internal drive. On a USB or network drive that isn't connected when RiffForge closes unexpectedly, "
                     "there's no copy to bring back (RiffForge uses the default folder while the chosen one is missing).", juce::dontSendNotification);
    recNote.setColour (juce::Label::textColourId, Theme::muted);
    recNote.setFont (juce::FontOptions (11.5f));
    recNote.setJustificationType (juce::Justification::topLeft);
    for (auto* l : { &projPath, &expPath, &recPath, &takPath })
    {
        l->setColour (juce::Label::textColourId, Theme::muted);
        l->setFont (juce::FontOptions (12.5f));
        l->setMinimumHorizontalScale (1.0f);
    }
    projChoose.setTooltip (TRANS ("Choose where Save, Open and RiffWorks imports start"));
    expChoose.setTooltip (TRANS ("Choose where audio, stem and MIDI exports start"));
    projDefault.setTooltip (TRANS ("Go back to the default: Documents/RiffForge"));
    expDefault.setTooltip (TRANS ("Go back to the default: exports start in the projects folder"));
    recChoose.setTooltip ("Choose where RiffForge keeps the copy of unsaved work it offers back after a crash. Keep it on an internal drive: "
                          "on a USB or network drive that isn't connected after a crash, there's no copy to bring back");
    recDefault.setTooltip (TRANS ("Go back to the default: RiffForge's own folder on this computer"));
    recChoose.onClick = [this] { chooseFolder (Folders::recoveryKey); };
    recDefault.onClick = [this]
    {
        Recovery::clear();   // (the next copy goes to the default folder)
        Folders::choose (st.props.getUserSettings(), Folders::recoveryKey, {});
        Recovery::setChosenFolder ({});
        Diagnostics::log ("Crash recovery folder: back to the default");
        updateFolders();
    };
    takChoose.setTooltip ("Choose a folder (an external drive is fine) where every take is also written as a WAV while you record it, "
                          "with its dry guitar beside it. The take still goes into the song as always");
    takDefault.setTooltip (TRANS ("Stop writing takes to a folder (they're kept in the song only, as before)"));
    takChoose.onClick = [this] { chooseFolder (Folders::recordingsKey); };
    takDefault.onClick = [this] { Folders::choose (st.props.getUserSettings(), Folders::recordingsKey, {}); Diagnostics::log ("Recordings folder: off"); updateFolders(); };
    projChoose.onClick = [this] { chooseFolder (Folders::projectsKey); };
    expChoose.onClick = [this] { chooseFolder (Folders::exportsKey); };
    projDefault.onClick = [this] { Folders::choose (st.props.getUserSettings(), Folders::projectsKey, {}); Diagnostics::log ("Projects folder: back to the default"); updateFolders(); };
    expDefault.onClick = [this] { Folders::choose (st.props.getUserSettings(), Folders::exportsKey, {}); Diagnostics::log ("Exports folder: back to the default"); updateFolders(); };
    updateFolders();
    for (auto* c : std::initializer_list<juce::Component*> { &inHead, &latHead, &chanLabel, &channel, gain.get(), &monitor, &latInfo, &offset, &offsetLabel, &calibrate, &forgetCal, &help,
                                                             &updHead, &updVersion, &autoUpdate, &checkNow, &langLabel, &language, &communityHead, &discord, &feedbackBtn, &footHead, &footStatus, &footSetup,
                                                             &diagHead, &diagToggle, &diagInfo, &diagShow,
                                                             &folderHead, &projName, &projPath, &projChoose, &projDefault, &expName, &expPath, &expChoose, &expDefault,
                                                             &recName, &recPath, &recChoose, &recDefault, &recNote, &takName, &takPath, &takChoose, &takDefault })
        settingsBody.addAndMakeVisible (c);
    settingsView.setViewedComponent (&settingsBody, false);
    settingsView.setScrollBarsShown (true, false);
    addAndMakeVisible (settingsView);
    updateDiagnostics();     // after addAndMakeVisible: SHOW LOG FILE only appears once there's a file
    // 2.4.4: design B
    settingsBody.addAndMakeVisible (selView);
    styleHeading (liveLabel, TRANS ("Live level"));
    liveLabel.setText ("Live level", juce::dontSendNotification);
    settingsBody.addAndMakeVisible (liveLabel);
    settingsBody.addAndMakeVisible (liveLevel);
    for (auto* h : { &inHead, &latHead, &updHead, &communityHead, &footHead, &diagHead, &folderHead }) h->setVisible (false);   // the cards have titles
    communityText.setVisible (false);
    selector->setItemHeight (22);   // beta 3: a little tighter, so the whole page fits the default window
    st.engine.deviceManager.addChangeListener (this);
    rebuild();
}

void SetupPanel::hookDeviceTypeBox()
{
    // JUCE's selector switches the device type as soon as its box changes, on the message thread, and the
    // window stops answering until the new driver is open. Put a note up first, then switch once it's drawn.
    const auto& types = st.engine.deviceManager.getAvailableDeviceTypes();
    for (auto* c : selector->getChildren())
        if (auto* box = dynamic_cast<juce::ComboBox*> (c); box != nullptr && box->getNumItems() == types.size() && types.size() > 1
                                                          && box->getItemText (0) == types[0]->getTypeName())
        {
            auto switchType = box->onChange;
            box->onChange = [this, box, switchType]
            {
                if (box->getText() == st.engine.deviceManager.getCurrentAudioDeviceType()) { if (switchType) switchType(); return; }
                busy.show (*this, "Changing device type to " + box->getText() + "...");
                if (Diagnostics::isOn()) Diagnostics::log ("Changing the audio device type to " + box->getText());
                juce::Timer::callAfterDelay (120, [sp = juce::Component::SafePointer<SetupPanel> (this), switchType]
                {
                    if (sp == nullptr) return;
                    if (switchType) switchType();
                    sp->busy.setVisible (false);
                    sp->resized();
                });
            };
            return;
        }
}

SetupPanel::~SetupPanel() { stopTimer(); st.engine.deviceManager.removeChangeListener (this); }

void SetupPanel::updateDiagnostics()
{
    const bool on = Diagnostics::isOn();
    diagToggle.setToggleState (on, juce::dontSendNotification);
    diagInfo.setText (on ? "On: writing to \"" + Diagnostics::logFile().getFileName() + "\" on your " + Diagnostics::logFile().getParentDirectory().getFileName()
                               + ". Share it on the Discord if you report a problem, then switch it off."
                         : juce::String ("Off. Switch it on if you're reporting a problem with your audio device or setup."),
                      juce::dontSendNotification);
    diagShow.setVisible (on || Diagnostics::logFile().existsAsFile());
}

void SetupPanel::setDiagnostics (bool on)
{
    if (! on)
    {
        Diagnostics::setOn (false, st.props.getUserSettings());
        updateDiagnostics();
        st.say ("Diagnostic log switched off - the file is still on your " + Diagnostics::logFile().getParentDirectory().getFileName());
        return;
    }
    diagToggle.setToggleState (false, juce::dontSendNotification);    // until they agree
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::InfoIcon, "Turn on the diagnostic log?",
                                                                                Diagnostics::whatItCollects(), "Start logging", "Cancel", this),
                                  [safe = juce::Component::SafePointer<SetupPanel> (this)] (int result)
                                  {
                                      if (safe == nullptr || result != 1) return;
                                      Diagnostics::setOn (true, safe->st.props.getUserSettings());
                                      safe->updateDiagnostics();
                                      safe->logDeviceSoon ("Diagnostic logging switched on");
                                      safe->st.say ("Diagnostic log started: \"" + Diagnostics::logFile().getFileName() + "\" on your "
                                                    + Diagnostics::logFile().getParentDirectory().getFileName());
                                  });
}

// the window's size and the scale of the screen it's on, for the diagnostic log
juce::String lookOfWindow (juce::Component& c)
{
    auto* top = c.getTopLevelComponent();
    if (top == nullptr) return {};
    juce::String r = "\nWindow: " + juce::String (top->getWidth()) + " x " + juce::String (top->getHeight());
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (top->getScreenBounds()))
        r << " on a screen at scale " << d->scale;
    return r;
}

void SetupPanel::logDeviceSoon (const juce::String& why)
{
    if (! Diagnostics::isOn()) return;
    juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<SetupPanel> (this), why]
    {
        if (safe == nullptr || ! Diagnostics::isOn()) return;
        Diagnostics::log (why + "\n" + Diagnostics::audioReport (safe->st.engine.deviceManager)
                          + safe->st.engine.latencyReport (safe->st.engine.effectiveOffsetMs (safe->st.project.latencyOffsetMs))
                          + "SETTINGS page:\n" + Diagnostics::settingsPageReport (*safe->selector)
                          + "  RiffForge input channel: " + safe->channel.getText()
                          + ", INPUT strip: " + juce::String (safe->st.engine.activeInputNames().size()) + " input(s)"
                          + "\nLook: " + Theme::describe() + lookOfWindow (*safe));
    });
}

void SetupPanel::loadDeviceOffset()
{
    auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
    auto* s = st.props.getUserSettings();
    const auto key = dev != nullptr ? AudioEngine::calibrationKey (*dev) : juce::String();
    st.engine.deviceOffsetMs.store (dev != nullptr && s->containsKey (key) ? s->getIntValue (key) : std::numeric_limits<int>::min());
}

void SetupPanel::startCalibration()
{
    auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
    if (dev == nullptr || ! dev->isOpen()) { st.say ("Open an audio device first"); return; }
    auto* aw = new juce::AlertWindow ("Calibrate latency",
        "RiffForge will play " + juce::String (AudioEngine::calClicks) + " short clicks and listen for them on the guitar input, to measure the real delay "
        "of " + dev->getName() + ".\n\n"
        "Connect a cable from an output of your interface to the guitar input (best), or hold the tip of your guitar cable against "
        "a headphone earpiece with the headphones turned up a little.\n\nIt takes about 4 seconds; nothing else plays meanwhile.",
        juce::MessageBoxIconType::NoIcon);
    aw->addButton ("START", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this)] (int r)
    {
        if (safe == nullptr || r != 1) return;
        if (! safe->st.engine.startCalibration()) { safe->st.say ("Couldn't start: no audio device is open"); return; }
        safe->calWaiting = true;
        safe->calibrate.setEnabled (false);
        safe->calibrate.setButtonText (TRANS ("LISTENING..."));
        if (! safe->isTimerRunning()) safe->startTimerHz (25);
        safe->st.refresh (R_TRANSPORT);   // (playback stopped)
    }), true);
}

void SetupPanel::finishCalibration()
{
    calWaiting = false;
    calibrate.setEnabled (true);
    calibrate.setButtonText (TRANS ("CALIBRATE..."));
    const auto c = st.engine.finishCalibration();
    auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
    const double sr = st.engine.getSampleRate();
    Diagnostics::log ("Latency calibration: " + juce::String (c.ok ? "ok" : "failed") + ", measured " + juce::String (c.measured) + " samples, driver says "
                      + juce::String (c.reported) + ", " + juce::String (c.heard) + " of " + juce::String (c.sent) + " clicks agree" + (c.ok ? juce::String() : ": " + c.why));
    if (! c.ok || dev == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Latency calibration", c.why.isNotEmpty() ? c.why : juce::String ("The audio device closed."));
        return;
    }
    const int ms = juce::jlimit ((int) offset.getMinimum(), (int) offset.getMaximum(), c.offsetMs);
    st.props.getUserSettings()->setValue (AudioEngine::calibrationKey (*dev), ms);
    loadDeviceOffset();
    rebuild();
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Latency calibration",
        "The clicks took " + juce::String (c.measured * 1000.0 / sr, 1) + " ms to come back; the driver says " + juce::String (c.reported * 1000.0 / sr, 1) + " ms.\n\n"
        "Extra offset for " + dev->getName() + ": " + (ms >= 0 ? "+" : "") + juce::String (ms) + " ms (" + juce::String (c.heard) + " of " + juce::String (c.sent)
        + " clicks agreed). RiffForge remembers it for this device, in every song.");
}

void SetupPanel::rebuild()
{
    if (st.footSwitch != nullptr) st.footSwitch->setInput (st.footSwitch->input());   // a pedal plugged in since
    updateFootStatus();
    channel.clear (juce::dontSendNotification);
    auto names = st.engine.activeInputNames();
    for (int i = 0; i < names.size(); ++i) channel.addItem (names[i], i + 1);
    if (names.size() > 1) channel.addItem (TRANS ("Mix of first two"), 1000);
    if (names.isEmpty()) channel.addItem (TRANS ("No inputs enabled"), 999);
    const int ch = st.engine.getInputChannel();
    channel.setSelectedId (ch < 0 ? 1000 : juce::jmin (ch, names.size() - 1) + 1, juce::dontSendNotification);
    const double sr = st.engine.getSampleRate();
    const int lat = st.engine.roundTripLatency();
    auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
    latInfo.setText ((dev ? "Driver + plugins: " + juce::String (lat * 1000.0 / sr, 1) + " ms round trip  (" + dev->getTypeName() + ", "
                           + juce::String (dev->getCurrentBufferSizeSamples()) + " samples @ " + juce::String ((int) sr) + " Hz)"
                         : juce::String ("No audio device open"))
                     + "\nSong audio in memory: " + juce::String (juce::roundToInt ((double) st.project.audioBytes() / (1024.0 * 1024.0))) + " MB",
                     juce::dontSendNotification);
    loadDeviceOffset();
    offset.setValue (st.engine.effectiveOffsetMs (st.project.latencyOffsetMs), juce::dontSendNotification);
    forgetCal.setEnabled (st.engine.hasDeviceOffset() || st.project.latencyOffsetMs != 0);   // (always shown, so it can be found)
    offsetLabel.setText (st.engine.hasDeviceOffset() ? "Calibrated" : "Extra offset", juce::dontSendNotification);
    offsetLabel.setTooltip (st.engine.hasDeviceOffset() && dev != nullptr ? "Measured for " + dev->getName() + ": used for every song on this device" : juce::String ("Added to the driver's latency, for this song"));
    gain->setValue (st.engine.getInputGain());
    monitor.setToggleState (st.engine.getMonitor(), juce::dontSendNotification);
    autoUpdate.setToggleState (st.props.getUserSettings()->getBoolValue ("autoCheckUpdates", true), juce::dontSendNotification);
}

void SetupPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::accent);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText (TRANS ("SETTINGS"), 14, 4, 130, 26, juce::Justification::centredLeft, false);
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText (TRANS ("Changes save automatically"), getLocalBounds().reduced (14, 0).withY (4).withHeight (26), juce::Justification::centredRight, false);
}

// The cards are drawn on the scrolling body, behind their controls
struct SetupCardsPainter : juce::Component
{
    std::function<void (juce::Graphics&)> draw;
    void paint (juce::Graphics& g) override { if (draw) draw (g); }
};

void SetupPanel::resized()
{
    // beta 3: no search box; everything fits at the default window size, and scrolls (wheel too) when smaller
    auto r = getLocalBounds().reduced (10, 0).withTrimmedTop (34).withTrimmedBottom (6);
    settingsView.setBounds (r);
    const bool scrollsY = r.getHeight() < settingsHeight, scrollsX = r.getWidth() < settingsMinWidth;
    settingsView.setScrollBarsShown (scrollsY, scrollsX);
    settingsBody.setSize (juce::jmax (settingsMinWidth, r.getWidth() - (scrollsY ? settingsView.getScrollBarThickness() + 4 : 0)),
                          juce::jmax (r.getHeight() - (scrollsX ? settingsView.getScrollBarThickness() + 4 : 0), settingsHeight));
    // three columns, two rows; AUDIO DEVICE is the whole first column
    auto b = settingsBody.getLocalBounds().reduced (2);
    const int gap = 8, colW = (b.getWidth() - 2 * gap) / 3;
    const int inputH = 162, foldersH = juce::jmax (210, (b.getHeight() - gap) / 2);
    auto c1 = b.removeFromLeft (colW); b.removeFromLeft (gap);
    auto c2 = b.removeFromLeft (colW); b.removeFromLeft (gap);
    auto c3 = b;
    cards.clear();
    const auto amber = juce::Colour (0xfff5c542), green = juce::Colour (0xff3ddc84), blue = juce::Colour (0xff7aa7ff), purple = juce::Colour (0xffc08bff), orange = juce::Colour (0xffff9f5a);
    cards.push_back ({ c1, "AUDIO DEVICE", "output input device driver test channels sample rate buffer size asio wasapi coreaudio alsa interface", amber });
    cards.push_back ({ c2.removeFromTop (inputH), "GUITAR INPUT", "input channel gain level meter monitor amp", green });
    c2.removeFromTop (gap);
    cards.push_back ({ c3.removeFromTop (foldersH), "FOLDERS", "folders projects exports crash recovery recordings scratch disk takes external drive save open choose reset", purple });
    c3.removeFromTop (gap);
    cards.push_back ({ c2, "LATENCY", "latency compensation round trip offset delay late early memory", blue });
    cards.push_back ({ c3, "APP & HELP", "version updates check now diagnostic log troubleshooting foot switch pedal midi discord community help feedback bug report idea", orange });
    auto inner = [] (juce::Rectangle<int> box) { return box.reduced (12, 8).withTrimmedTop (26); };

    // AUDIO DEVICE: JUCE's device selector
    {
        auto a = inner (cards[0].box);
        selView.setBounds (a);
        selector->setSize (a.getWidth() - (selector->getHeight() > a.getHeight() ? selView.getScrollBarThickness() : 0), juce::jmax (100, selector->getHeight()));
    }
    // GUITAR INPUT
    {
        auto a = inner (cards[1].box);
        auto row = a.removeFromTop (56);
        gain->setBounds (row.removeFromLeft (64));
        row.removeFromLeft (8);
        chanLabel.setBounds (row.removeFromTop (20));
        channel.setBounds (row.removeFromTop (28).reduced (0, 2));
        a.removeFromTop (4);
        liveLabel.setBounds (a.removeFromTop (16));
        liveLevel.setBounds (a.removeFromTop (14));
        a.removeFromTop (6);
        monitor.setBounds (a.removeFromTop (24));
    }
    // LATENCY
    {
        auto a = inner (cards[3].box);
        latInfo.setBounds (a.removeFromTop (36));
        auto orow = a.removeFromTop (28);
        offsetLabel.setBounds (orow.removeFromLeft (86));
        offset.setBounds (orow);
        a.removeFromTop (4);
        auto crow = a.removeFromTop (26);
        calibrate.setBounds (crow.removeFromLeft (120));
        crow.removeFromLeft (6);
        forgetCal.setBounds (crow.removeFromLeft (juce::jmin (crow.getWidth(), 140)));
        a.removeFromTop (4);
        help.setBounds (a);
    }
    // FOLDERS
    {
        auto a = inner (cards[2].box);
        for (auto [name, path, choose, def] : { std::tuple { &projName, &projPath, &projChoose, &projDefault }, std::tuple { &expName, &expPath, &expChoose, &expDefault },
                                                std::tuple { &takName, &takPath, &takChoose, &takDefault }, std::tuple { &recName, &recPath, &recChoose, &recDefault } })
        {
            auto row = a.removeFromTop (24);
            def->setBounds (row.removeFromRight (58).reduced (0, 1));
            row.removeFromRight (6);
            choose->setBounds (row.removeFromRight (70).reduced (0, 1));
            name->setBounds (row);
            path->setBounds (a.removeFromTop (16));
            a.removeFromTop (2);
        }
        recNote.setBounds (a);   // (under crash recovery, the last row: it's about that one; shown only when there's room)
        recNote.setVisible (a.getHeight() >= 28);
    }
    // APP & HELP: version and CHECK NOW; updates at start; diagnostic log right under it; then FOOT SWITCH and DISCORD
    {
        auto a = inner (cards[4].box);
        auto urow = a.removeFromTop (28);
        checkNow.setBounds (urow.removeFromRight (100).reduced (0, 1));
        urow.removeFromRight (6);
        language.setBounds (urow.removeFromRight (juce::jmax (90, urow.getWidth() - 92)).reduced (0, 2));   // 2.4.6: LANGUAGE
        langLabel.setVisible (false);
        updVersion.setBounds (urow);
        autoUpdate.setBounds (a.removeFromTop (22));
        auto drow = a.removeFromTop (22);
        diagShow.setBounds (drow.removeFromRight (120).reduced (0, 1));
        diagToggle.setBounds (drow);
        diagInfo.setBounds (a.removeFromTop (18));   // (one line: room for FOLDERS' RECORDINGS row)
        a.removeFromTop (2);
        auto brow = a.removeFromTop (28);
        const int third = (brow.getWidth() - 12) / 3;
        footSetup.setBounds (brow.removeFromLeft (third));
        brow.removeFromLeft (6);
        discord.setBounds (brow.removeFromLeft (third));
        brow.removeFromLeft (6);
        feedbackBtn.setBounds (brow);
        footStatus.setVisible (false);
        communityText.setVisible (false);
    }
    // the cards behind the controls
    if (cardsPainter == nullptr)
    {
        cardsPainter = std::make_unique<SetupCardsPainter>();
        cardsPainter->setInterceptsMouseClicks (false, false);
        settingsBody.addAndMakeVisible (*cardsPainter);
        cardsPainter->toBack();
    }
    cardsPainter->setBounds (settingsBody.getLocalBounds());
    static_cast<SetupCardsPainter*> (cardsPainter.get())->draw = [this] (juce::Graphics& g)
    {
        for (auto& c : cards)
        {
            auto box = c.box.toFloat().reduced (0.5f);
            const float rad = Theme::corner (10.0f, 40.0f);
            g.setColour (Theme::panel2); g.fillRoundedRectangle (box, rad);
            g.setColour (Theme::line2); g.drawRoundedRectangle (box, rad, 1.0f);
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path clip; clip.addRoundedRectangle (box, rad);
                g.reduceClipRegion (clip);
                g.setColour (c.colour); g.fillRect (box.withHeight (3.0f));
            }
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (TRANS (c.title), c.box.reduced (12, 8).withHeight (24), juce::Justification::centredLeft, false);
        }
    };
    cardsPainter->repaint();
    updateFolders();   // (the paths are shortened to fit)
}

void SetupPanel::updateFolders()
{
    auto* s = st.props.getUserSettings();
    auto show = [&] (juce::Label& path, juce::TextButton& def, const char* key, const juce::String& defaultText)
    {
        const auto chosen = Folders::chosen (s, key);
        const int chars = juce::jmax (16, path.getWidth() / 7);
        juce::String text, tip;
        if (chosen == juce::File())               { text = defaultText; tip = juce::String (key) == Folders::projectsKey ? Folders::defaultProjects().getFullPathName()
                                                                         : juce::String (key) == Folders::recoveryKey ? Folders::defaultRecovery().getFullPathName()
                                                                         : juce::String (key) == Folders::recordingsKey ? juce::String ("Choose a folder to have every take written there as a WAV while you record")
                                                                         : "The projects folder"; }
        else if (Folders::isMissing (s, key))     { text = "Not found: " + Folders::shortPath (chosen, chars - 11); tip = chosen.getFullPathName() + " can't be found (an unplugged drive?), so the default is used until it's back"; }
        else                                      { text = Folders::shortPath (chosen, chars); tip = chosen.getFullPathName(); }
        path.setText (text, juce::dontSendNotification);
        path.setTooltip (tip);
        path.setColour (juce::Label::textColourId, Folders::isMissing (s, key) ? Theme::rec : Theme::muted);
        def.setEnabled (chosen != juce::File());
    };
    show (projPath, projDefault, Folders::projectsKey, Folders::shortPath (Folders::defaultProjects(), 40) + "  (default)");
    show (expPath, expDefault, Folders::exportsKey, "Same as projects  (default)");
    show (recPath, recDefault, Folders::recoveryKey, "RiffForge's own folder  (default)");
    show (takPath, takDefault, Folders::recordingsKey, "Off: takes are kept in the song  (default)");
}

void SetupPanel::chooseFolder (const char* key)
{
    const bool projects = juce::String (key) == Folders::projectsKey, recovery = juce::String (key) == Folders::recoveryKey,
               recordings = juce::String (key) == Folders::recordingsKey;
    auto* s = st.props.getUserSettings();
    folderChooser = std::make_unique<juce::FileChooser> (recordings ? "Choose where your takes are written while you record (an external drive is fine)"
                                                         : recovery ? "Choose where crash recovery keeps its copy (an internal drive is best)"
                                                         : projects ? "Choose the folder for your projects" : "Choose the folder for your exports",
                                                         recovery ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory) : projects ? Folders::projects (s) : Folders::exports (s));
    folderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe = juce::Component::SafePointer<SetupPanel> (this), key, projects, recovery, recordings] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe == nullptr || f == juce::File() || ! f.isDirectory()) return;
            auto* settings = safe->st.props.getUserSettings();
            if (recovery) Recovery::clear();   // (the next copy goes to the new folder)
            Folders::choose (settings, key, f);
            if (recovery) Recovery::setChosenFolder (f);
            Diagnostics::log (juce::String (recordings ? "Recordings" : recovery ? "Crash recovery" : projects ? "Projects" : "Exports") + " folder: " + f.getFullPathName());
            safe->updateFolders();
            if (recordings) { safe->st.say ("Takes are now also written to " + Folders::shortPath (f, 60) + " while you record"); return; }
            if (recovery) { safe->st.say ("Crash recovery now keeps its copy in " + Folders::shortPath (f.getChildFile ("RiffForge Recovery"), 60)); return; }
            safe->st.say (juce::String (projects ? "Projects" : "Exports") + " now start in " + Folders::shortPath (f, 60));
        });
}

void SetupPanel::updateFootStatus()
{
    auto* fs = st.footSwitch;
    if (fs == nullptr) { footStatus.setText ({}, juce::dontSendNotification); return; }
    int set = 0;
    for (int a = 0; a < (int) FootSwitch::Action::count; ++a) set += fs->binding ((FootSwitch::Action) a).type != FootSwitch::Binding::none;
    footStatus.setText (fs->input().isEmpty() ? juce::String ("Off") : juce::String (set) + (set == 1 ? " pedal set" : " pedals set"), juce::dontSendNotification);
    footSetup.setButtonText (fs->input().isEmpty() ? juce::String ("FOOT SWITCH") : "FOOT SWITCH (" + juce::String (set) + ")");
    footStatus.setTooltip (fs->input().isEmpty() ? juce::String ("Not listening to any MIDI input") : "Listening to: " + fs->inputName());
}
