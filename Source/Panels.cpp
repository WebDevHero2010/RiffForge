// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Panels.h"
#include "AiDrummerBox.h"
#include "KitLibrary.h"
#include "Drums.h"
#include "ToneLibrary.h"
#include "DrumRoom.h"
#include "ToneBrowser.h"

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
    return "VST3";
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
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    Skin::engrave (g, title, r.withHeight (30).translated (0, 6), juce::Justification::centred, 12.0f);
}

// ================================================================ AmpPanel
namespace
{
struct Unit : juce::Component
{
    Unit (const juce::String& t, bool on, std::function<void (bool)> onToggle, bool isAmp = false) : title (t), amp (isAmp)
    {
        led.setToggleState (on, juce::dontSendNotification);
        led.onClick = [this, onToggle] { onToggle (led.getToggleState()); repaint(); };
        addAndMakeVisible (led);
    }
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
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold).withKerningFactor (0.08f));
            g.drawText (title.toUpperCase(), 16, 6, getWidth() - (mark.isValid() ? 110 : 70), 18, juce::Justification::centredLeft);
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
        g.setColour (juce::Colour (0xfff4efe2));
        g.setFont (juce::FontOptions (amp ? 15.0f : 13.0f, juce::Font::bold).withKerningFactor (0.08f));
        g.drawText (title.toUpperCase(), 20, 6, getWidth() - (mark.isValid() ? 110 : 70), 18, juce::Justification::centredLeft);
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
        int x = 14;
        for (int i = 0; i < kids.size(); ++i)
        {
            if (combos[(size_t) i] > 0) { kids[i]->setBounds (x, 46, combos[(size_t) i], 24); x += combos[(size_t) i] + 8; }
            else { kids[i]->setBounds (x, 30, 56, 90); x += 56; }
        }
    }
    juce::String title; bool amp; LedToggle led;
    juce::Image mark;   // the T3K mark, when this unit plays a tone from TONE3000
    juce::OwnedArray<juce::Component> kids; std::vector<int> combos;
};

juce::var loadUserPresets (juce::ApplicationProperties& p)
{
    auto v = juce::JSON::parse (p.getUserSettings()->getValue ("userPresets", "{}"));
    return v.isObject() ? v : juce::var (new juce::DynamicObject());
}
}

AmpPanel::~AmpPanel() { ToneLibrary::get().removeChangeListener (this); }

void AmpPanel::changeListenerCallback (juce::ChangeBroadcaster*) { rebuild(); }

void AmpPanel::addToneFile (bool cab)
{
    chooser = std::make_unique<juce::FileChooser> (cab ? "Add a cab impulse response (.wav)" : "Add a NAM capture (.nam)",
                                                   juce::File::getSpecialLocation (juce::File::userHomeDirectory), cab ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam");
    juce::Component::SafePointer<AmpPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, cab] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File()) return;
        juce::String err;
        const auto id = ToneLibrary::get().importFile (fc.getResult(), err);
        if (id.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't add " + fc.getResult().getFileName(), err); return; }
        const auto info = ToneLibrary::get().find (id);
        if (! info) return;
        if ((info->type == "ir") != cab) { safe->st.say ("Added " + info->name + " to your tones"); return; }
        auto& R = safe->st.riff().rack;
        if (cab) { R.cab.on = true; R.cab.source = "ir"; R.cab.ir = id; R.cab.irName = info->name; }
        else { R.amp.on = true; R.amp.source = "nam"; R.amp.nam = id; R.amp.namName = info->name; }
        safe->st.engine.rackChanged();
        safe->st.changed (R_AMP, false);
        safe->st.say ("Now playing through " + info->name);
    });
}

AmpPanel::AmpPanel (AppState& s) : st (s)
{
    for (auto* c : std::initializer_list<juce::Component*> { &presets, &savePresetBtn, &reloadBtn, &storeA, &loadA, &storeB, &loadB, &toAll, &browseBtn, &myTonesBtn, &view }) addAndMakeVisible (c);
    browseBtn.getProperties().set ("bold", true);
    browseBtn.setTooltip ("Find NAM and NAM2 amp captures and cab IRs on TONE3000, by genre");
    browseBtn.onClick = [this] { if (onBrowseTones) onBrowseTones ("t3k-trending"); };
    myTonesBtn.setTooltip ("Your captures and IRs: add your own .nam and .wav files");
    myTonesBtn.onClick = [this] { if (onBrowseTones) onBrowseTones ("my-all"); };
    ToneLibrary::get().addChangeListener (this);
    toAll.setTooltip ("Give every riff this riff's tone");
    toAll.onClick = [this]
    {
        const auto tone = st.riff().rack;
        std::vector<std::pair<juce::String, RackSettings>> before;
        for (auto& r : st.project.riffs) { before.push_back ({ r.id, r.rack }); r.rack = tone; }
        st.engine.rackChanged();
        st.changed (R_AMP, false);
        st.toast ("Every riff now has this tone", "Undo", [s = &st, before]
        {
            for (auto& [id, old] : before) if (auto* r = s->project.findRiff (id)) r->rack = old;
            s->engine.rackChanged();
            s->changed (R_AMP, false);
        });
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
        st.riff().rack = r; st.engine.rackChanged(); st.changed (R_AMP, false); st.say ("Loaded " + what);
    };
    reloadBtn.onClick = [this, load] { load (previous, "previous settings"); };
    storeA.onClick = [this] { slotA = st.riff().rack; hasA = true; st.say ("Stored tone in A"); };
    storeB.onClick = [this] { slotB = st.riff().rack; hasB = true; st.say ("Stored tone in B"); };
    loadA.onClick = [this, load] { if (hasA) load (slotA, "tone A"); else st.say ("Nothing stored in A yet"); };
    loadB.onClick = [this, load] { if (hasB) load (slotB, "tone B"); else st.say ("Nothing stored in B yet"); };
    reloadBtn.setTooltip ("Undo the last preset load");
    storeA.setTooltip ("Remember this tone so you can flip between A and B");
    rebuild();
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
    auto& R = st.riff().rack;
    auto push = [this] { st.engine.rackChanged(); st.changed (0, false); };
    auto knob = [&] (const char* name, float& ref, double mn, double mx, double step, double def, std::function<juce::String (double)> fmt = {}, Knob::Style ks = Knob::red)
    {
        auto* k = new Knob (name, mn, mx, step, def, fmt, ks);
        k->setValue (ref);
        k->onChange = [&ref, push] (double v) { ref = (float) v; push(); };
        return k;
    };
    auto unit = [&] (const juce::String& t, bool& on, bool amp = false)
    {
        auto* u = new Unit (t, on, [&on, push] (bool b) { on = b; push(); }, amp);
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
    auto* gt = unit ("Gate", R.gate.on);
    gt->add (typeBox (RackFx::gateTypes(), R.gate.type), true, 92);
    gt->add (knob ("Thresh", R.gate.threshold, -90, -20, 1, -58, dB));
    unit ("Comp", R.comp.on)->add (knob ("Squeeze", R.comp.amount, 0, 10, 0.1, 4));

    // ---- amp: a classic model or a NAM capture from the tone library
    const auto namTone = R.amp.source == "nam" ? ToneLibrary::get().find (R.amp.nam) : std::optional<ToneInfo>();
    const bool namMissing = R.amp.source == "nam" && ! namTone;
    juce::String modelLabel = "Crunch";
    for (auto& m : ampModels()) if (R.amp.model == m.id) modelLabel = m.label;
    juce::String ampTitle = "Amp  /  " + modelLabel;
    if (namTone) ampTitle = "Amp  /  " + juce::String (namTone->arch == "A2" ? "NAM2" : "NAM") + (namTone->creator.isNotEmpty() ? "  by " + namTone->creator : juce::String());
    if (namMissing) ampTitle = "Amp  /  capture missing: playing " + modelLabel;
    auto* amp = unit (ampTitle, R.amp.on, true);
    if (namTone && namTone->source == "tone3000") amp->mark = T3kBrand::mark();
    auto* model = new juce::ComboBox();
    model->getProperties().set ("lcd", true);
    model->setTooltip (namMissing ? "\"" + R.amp.namName + "\" isn't in your tones on this computer. Add it (or get it from TONE3000) to hear it."
                                  : "Pick a classic amp, or a NAM / NAM2 capture from your tones");
    const auto namList = ToneLibrary::get().list ("nam");
    model->addSectionHeading ("Classic amps");
    int mi = 1;
    for (auto& m : ampModels()) { model->addItem (m.label, mi); if (R.amp.source != "nam" && R.amp.model == m.id) model->setSelectedId (mi, juce::dontSendNotification); ++mi; }
    model->addSectionHeading ("NAM captures");
    if (namMissing) { model->addItem ((R.amp.namName.isNotEmpty() ? R.amp.namName : juce::String ("Capture")) + " (missing)", 50); model->setSelectedId (50, juce::dontSendNotification); }
    for (int i = 0; i < (int) namList.size(); ++i)
    {
        model->addItem (namList[(size_t) i].name + (namList[(size_t) i].arch == "A2" ? "  [NAM2]" : ""), 100 + i);
        if (namTone && namTone->id == namList[(size_t) i].id) model->setSelectedId (100 + i, juce::dontSendNotification);
    }
    model->addSeparator();
    model->addItem ("Add a .nam file...", 900);
    model->addItem ("Browse TONE3000...", 901);
    model->onChange = [this, model, push, namList]
    {
        const int id = model->getSelectedId();
        auto& A = st.riff().rack.amp;
        if (id >= 1 && id <= (int) ampModels().size()) { A.source = "classic"; A.model = ampModels()[(size_t) id - 1].id; }
        else if (id >= 100 && id < 100 + (int) namList.size()) { const auto& t = namList[(size_t) id - 100]; A.source = "nam"; A.nam = t.id; A.namName = t.name; A.on = true; }
        else if (id == 900) { addToneFile (false); }
        else if (id == 901) { if (onBrowseTones) onBrowseTones ("t3k-trending"); }
        if (id < 900 && id != 50) push();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); });
    };
    amp->add (model, true, 190);
    for (auto [n, ref, def] : { std::tuple<const char*, float*, double> { "Gain", &R.amp.gain, 5 }, { "Bass", &R.amp.bass, 5 }, { "Mid", &R.amp.mid, 5 },
                                 { "Treble", &R.amp.treble, 5 }, { "Presence", &R.amp.presence, 5 }, { "Master", &R.amp.volume, 6 } })
        amp->add (knob (n, *ref, 0, 10, 0.1, def, {}, Knob::black));

    // ---- cab: a classic voicing or an impulse response
    const auto irTone = R.cab.source == "ir" ? ToneLibrary::get().find (R.cab.ir) : std::optional<ToneInfo>();
    const bool irMissing = R.cab.source == "ir" && ! irTone;
    auto* cab = unit (irMissing ? juce::String ("Cab  /  IR missing") : irTone ? juce::String ("Cab  /  IR") : juce::String ("Cab"), R.cab.on);
    if (irTone && irTone->source == "tone3000") cab->mark = T3kBrand::mark();
    auto* cabSel = new juce::ComboBox();
    cabSel->getProperties().set ("lcd", true);
    cabSel->setTooltip (irMissing ? "\"" + R.cab.irName + "\" isn't in your tones on this computer, so the classic 4x12 plays instead."
                                  : "Pick a classic cab, or a cab impulse response (IR) from your tones");
    const auto irList = ToneLibrary::get().list ("ir");
    cabSel->addSectionHeading ("Classic cabs");
    int ci = 1;
    for (auto& c : cabTypes()) { cabSel->addItem (c.label, ci); if (R.cab.source != "ir" && R.cab.type == c.id) cabSel->setSelectedId (ci, juce::dontSendNotification); ++ci; }
    cabSel->addSectionHeading ("Impulse responses");
    if (irMissing) { cabSel->addItem ((R.cab.irName.isNotEmpty() ? R.cab.irName : juce::String ("IR")) + " (missing)", 50); cabSel->setSelectedId (50, juce::dontSendNotification); }
    for (int i = 0; i < (int) irList.size(); ++i)
    {
        cabSel->addItem (irList[(size_t) i].name, 100 + i);
        if (irTone && irTone->id == irList[(size_t) i].id) cabSel->setSelectedId (100 + i, juce::dontSendNotification);
    }
    cabSel->addSeparator();
    cabSel->addItem ("Add a .wav IR...", 900);
    cabSel->addItem ("Browse TONE3000...", 901);
    cabSel->onChange = [this, cabSel, push, irList]
    {
        const int id = cabSel->getSelectedId();
        auto& C = st.riff().rack.cab;
        if (id >= 1 && id <= (int) cabTypes().size()) { C.source = "classic"; C.type = cabTypes()[(size_t) id - 1].id; }
        else if (id >= 100 && id < 100 + (int) irList.size()) { const auto& t = irList[(size_t) id - 100]; C.source = "ir"; C.ir = t.id; C.irName = t.name; C.on = true; }
        else if (id == 900) addToneFile (true);
        else if (id == 901) { if (onBrowseTones) onBrowseTones ("t3k-trending"); }
        if (id < 900 && id != 50) push();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<AmpPanel> (this)] { if (sp) sp->rebuild(); });
    };
    cab->add (cabSel, true, 170);

    auto* ch = unit ("Chorus", R.chorus.on);
    ch->add (typeBox (RackFx::chorusTypes(), R.chorus.type), true, 100);
    ch->add (knob ("Rate", R.chorus.rate, 0, 10, 0.1, 3)); ch->add (knob ("Depth", R.chorus.depth, 0, 10, 0.1, 4)); ch->add (knob ("Mix", R.chorus.mix, 0, 10, 0.1, 4));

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

    auto* rv = unit ("Reverb", R.reverb.on);
    rv->add (typeBox (RackFx::reverbTypes(), R.reverb.type), true, 96);
    rv->add (knob ("Size", R.reverb.size, 0, 10, 0.1, 4)); rv->add (knob ("Mix", R.reverb.mix, 0, 10, 0.1, 2));

    resized();
}

void AmpPanel::paint (juce::Graphics& g)
{
    paintPresetColumn (g, colTex, getLocalBounds().removeFromLeft (150), "AMP RACK PRESETS");
}

void AmpPanel::resized()
{
    auto r = getLocalBounds();
    auto col = r.removeFromLeft (150).reduced (12, 0);
    col.removeFromTop (40);
    presets.setBounds (col.removeFromTop (24)); col.removeFromTop (8);
    savePresetBtn.setBounds (col.removeFromTop (24)); col.removeFromTop (6);
    reloadBtn.setBounds (col.removeFromTop (24)); col.removeFromTop (16);
    auto ab = col.removeFromTop (24);
    storeA.setBounds (ab.removeFromLeft (ab.getWidth() / 2 - 3)); ab.removeFromLeft (6); loadA.setBounds (ab);
    col.removeFromTop (6);
    auto bb = col.removeFromTop (24);
    storeB.setBounds (bb.removeFromLeft (bb.getWidth() / 2 - 3)); bb.removeFromLeft (6); loadB.setBounds (bb);
    col.removeFromTop (16);
    toAll.setBounds (col.removeFromTop (24));
    col.removeFromTop (22);
    browseBtn.setBounds (col.removeFromTop (28)); col.removeFromTop (6);
    myTonesBtn.setBounds (col.removeFromTop (24));

    view.setBounds (r.reduced (12, 10));
    const int avail = view.getWidth() - view.getScrollBarThickness() - 4;
    int x = 0, y = 0;
    for (auto* u : units)
    {
        auto* unit = static_cast<Unit*> (u);
        const int w = unit->preferredWidth();
        if (x > 0 && x + w > avail) { x = 0; y += 140; }
        unit->setBounds (x, y, w, 130);
        x += w + 10;
    }
    rack.setSize (juce::jmax (avail, 100), y + 134);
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
        active.setTooltip ("On / bypassed");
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
        g.setColour (active.getToggleState() ? Theme::text : Theme::muted); g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (name, 34, 0, 300, getHeight(), juce::Justification::centredLeft);
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (12.0f));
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
    LedToggle active; juce::TextButton editBtn { "Open editor" }, removeBtn { "Remove" }, upBtn { "Up" }, downBtn { "Down" };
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
        g.setFont (juce::FontOptions (14.0f));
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
    menuPlugins.clear();
    for (auto& d : st.engine.knownPlugins.getTypes()) if (! d.isInstrument) menuPlugins.add (d);
    if (menuPlugins.isEmpty()) { showScanner(); st.say ("Scan for plugins first"); return; }
    juce::PopupMenu m;
    juce::KnownPluginList::addToMenu (m, menuPlugins, juce::KnownPluginList::sortByManufacturer);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn), [this] (int result)
    {
        const int idx = juce::KnownPluginList::getIndexChosenByMenu (menuPlugins, result);
        if (idx < 0) return;
        const auto desc = menuPlugins[idx];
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
    volume = std::make_unique<Knob> ("Volume", 0.0, 1.2, 0.01, 0.8, [] (double v) { return juce::String (20 * std::log10 (juce::jmax (v, 0.001)), 1) + " dB"; }, Knob::black);
    for (auto* c : std::initializer_list<juce::Component*> { &enabled, &style, &unit, &kit, &length, &importBtn, &aiBtn, &room, &roomLevel, swing.get(), intensity.get(), volume.get(), &crash, &fill, &reset, &copyAll, &moreKits, &grid }) addAndMakeVisible (c);
    DrumPatterns::get().addChangeListener (this);
    style.setTooltip ("Pick a pattern by genre. Real drummers' grooves (Groove MIDI Dataset) and RiffForge's own; numbers show the tempo they were played at");
    length.getProperties().set ("lcd", true);
    length.addItem ("1 BAR", 1); length.addItem ("2 BARS", 2); length.addItem ("4 BARS", 4);
    length.setTooltip ("How long the pattern is before it repeats");
    length.onChange = [this] { setLength (length.getSelectedId()); };
    importBtn.setTooltip ("Add your own MIDI drum grooves (.mid). General MIDI drum notes; the main groove is found and looped");
    importBtn.onClick = [this] { importMidi(); };
    aiBtn.setTooltip ("Play a riff, and the AI Drummer writes a drum part that follows it");
    aiBtn.onClick = [this] { showAiDrummer(); };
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
    roomLevel.setTooltip ("How much of the room you hear (double-click for the default)");
    roomLevel.onValueChange = [this] { st.project.drumRoomLevel = (float) roomLevel.getValue(); st.changed (0); };
    kit.getProperties().set ("lcd", true);
    kit.setTooltip ("The drum kit the Virtual Drummer plays, for the whole song");
    moreKits.setTooltip ("Download more drum kits, or delete ones you don't use");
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
    openPlugin.setTooltip ("Show the drum plugin's window (pick its kit there)");
    notesBtn.setTooltip ("Which MIDI note each drum sends to the plugin (General MIDI by default)");
    openPlugin.onClick = [this] { if (onOpenDrumPlugin) onOpenDrumPlugin(); };
    testBtn.setTooltip ("Play a kick, snare and hi-hat through the drum plugin now");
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
    for (auto* b : { &crash, &fill }) { b->getProperties().set ("led", true); b->setClickingTogglesState (true); }
    unit.addItem ("16TH SWING", 16); unit.addItem ("8TH SHUFFLE", 8);

    enabled.setTooltip ("Drums on/off for this riff");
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
    unit.onChange = [this] { st.riff().drums.unit = unit.getSelectedId(); st.changed (0); };
    crash.onClick = [this] { st.riff().drums.crashOnStart = crash.getToggleState(); st.changed (0); };
    fill.onClick = [this] { st.riff().drums.fill = fill.getToggleState(); st.changed (0); };
    reset.setTooltip ("Undo your edits: back to the pattern as it came");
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
        for (auto& r : st.project.riffs) { r.drums = d; resizePattern (r.drums, r.beatsPerBar * 4); }   // each riff keeps its own metre
        st.changed (R_EDITOR);
        st.say ("Drum part copied to all riffs");
    };
    grid.onEdit = [this]
    {
        if (st.riff().drums.style != "Custom") { st.riff().drums.style = "Custom"; fillPatternList(); }
        st.changed (R_EDITOR);
        repaint();
    };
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
    length.setSelectedId (d.bars == 2 || d.bars == 4 ? d.bars : 1, juce::dontSendNotification);
    swing->setValue (d.swing);
    intensity->setValue (d.intensity);
    volume->setValue (st.riff().drumVolume);
    unit.setSelectedId (d.unit == 8 ? 8 : 16, juce::dontSendNotification);
    crash.setToggleState (d.crashOnStart, juce::dontSendNotification);
    fill.setToggleState (d.fill, juce::dontSendNotification);
    grid.repaint();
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
    const int beats = st.riff().beatsPerBar;
    style.clear (juce::dontSendNotification);
    shownPatterns.clear();
    auto* root = style.getRootMenu();
    int selected = 0, g = 0;
    for (auto& genre : DrumPatterns::genres())
    {
        ++g;
        auto list = DrumPatterns::get().inGenre (genre, beats);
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
            sub.addItem (juce::PopupMenu::Item ("No " + juce::String (beats) + "/4 patterns here yet").setID (8000 + g).setEnabled (false));
        const bool current = d.genre == genre && d.style != "Custom";
        root->addSubMenu (genre + "  (" + juce::String ((int) list.size()) + ")", sub, true, nullptr, current);
    }
    root->addSeparator();
    if (d.style == "Custom") root->addItem (9999, "Custom (your edits)");
    root->addItem (9001, "Import MIDI patterns...");
    root->addItem (9002, "Save this pattern to My Patterns...");
    root->addItem (9003, "Export this pattern as MIDI...");
    if (d.patternId.startsWith ("user:") && DrumPatterns::get().find (d.patternId)) root->addItem (9004, "Delete \"" + d.style + "\" from My Patterns");
    if (d.style == "Custom") style.setSelectedId (9999, juce::dontSendNotification);
    else if (selected > 0) style.setSelectedId (selected, juce::dontSendNotification);
    else style.setText (d.style, juce::dontSendNotification);   // e.g. a pattern from another computer's library
}

void DrumPanel::choosePattern (const DrumPattern& p)
{
    auto& d = st.riff().drums;
    p.applyTo (d, st.riff().beatsPerBar);
    st.changed (R_DRUMS | R_EDITOR);
    if (p.bpm > 0 && std::abs (p.bpm - st.riff().bpm) > 25)
        st.say (p.name + " was played at " + juce::String (p.bpm) + " BPM; this riff is at " + juce::String (st.riff().bpm));
}

void DrumPanel::setLength (int bars)
{
    auto& d = st.riff().drums;
    if (bars < 1 || bars == d.bars) return;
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
            for (auto& f : fc.getResults())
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
            if (auto* cb = aw->getComboBoxComponent ("genre")) cb->setText ("My Patterns", juce::dontSendNotification);
            aw->addButton ("IMPORT", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, got] (int r) mutable
            {
                if (r != 1 || sp == nullptr) return;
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
        auto p = DrumPattern::fromPart (st.riff().drums, st.riff().beatsPerBar);
        p.name = aw->getTextEditorContents ("name").trim();
        p.genre = aw->getComboBoxComponent ("genre")->getText();
        p.bpm = st.riff().bpm;
        juce::String err;
        const auto id = DrumPatterns::get().addUser (p, err);
        if (id.isEmpty()) { st.say (err); return; }
        auto& d = st.riff().drums;
        d.style = p.name.isNotEmpty() ? p.name : juce::String ("My pattern"); d.patternId = id; d.genre = p.genre;
        st.changed (R_EDITOR);
        st.say ("Saved " + d.style + " to My Patterns");
    }), true);
}

void DrumPanel::exportMidi()
{
    const auto p = DrumPattern::fromPart (st.riff().drums, st.riff().beatsPerBar);
    auto pat = p; pat.bpm = st.riff().bpm;
    const auto name = juce::File::createLegalFileName ((st.riff().drums.style == "Custom" ? st.riff().name + " drums" : st.riff().drums.style) + ".mid");
    chooser = std::make_unique<juce::FileChooser> ("Export drum pattern as MIDI", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name), "*.mid");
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
    aw->addButton ("General MIDI", 2);
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        auto& map = st.project.drumNotes;
        if (r == 2) { map = KitLaneMap(); st.project.drumMidiChannel = 1; st.changed (R_DRUMS); st.say ("Drum notes set to General MIDI, channel 1"); return; }
        if (r != 1) return;
        auto get = [aw] (const char* k, int def) { auto t = aw->getTextEditorContents (k).trim(); return t.isEmpty() ? def : juce::jlimit (0, 127, t.getIntValue()); };
        map.kick = get ("kick", map.kick); map.snare = get ("snare", map.snare); map.hatClosed = get ("chh", map.hatClosed);
        map.hatOpen = get ("ohh", map.hatOpen); map.ride = get ("ride", map.ride); map.crash1 = get ("c1", map.crash1);
        map.crash2 = get ("c2", map.crash2); map.tomHigh = get ("t1", map.tomHigh); map.tomMid = get ("t2", map.tomMid);
        map.tomFloor = get ("t3", map.tomFloor);
        st.project.drumMidiChannel = juce::jlimit (1, 16, get ("ch", st.project.drumMidiChannel));
        st.changed (R_DRUMS);
    }), true);
}

void DrumPanel::setPlayStep (int s)
{
    if (s != grid.playStep) { grid.playStep = s; grid.repaint(); }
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
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.15f));
        g.drawText ("KIT", kit.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft);
        g.setColour (Theme::modern() ? Theme::muted : juce::Colour (0xffd9d0b8));
        g.drawText ("ROOM", room.getBounds().withWidth (44).translated (-48, 0), juce::Justification::centredRight);
    }
    auto f = faceplate().toFloat();
    const bool md = Theme::modern();
    if (md)
    {
        g.setColour (Theme::panel); g.fillRoundedRectangle (f, 12);
        g.setColour (Theme::line2); g.drawRoundedRectangle (f, 12, 1);
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.15f));
        auto lab = [&] (juce::Component& c, const char* t) { g.drawText (t, c.getBounds().translated (0, -18).withHeight (16), juce::Justification::centredLeft); };
        lab (style, "PATTERN"); lab (unit, "FEEL");
        g.drawText ("ON", enabled.getBounds().translated (0, -14), juce::Justification::centred);
        auto sc = screen().toFloat();
        g.setColour (Theme::screen); g.fillRoundedRectangle (sc, 8);
        g.setColour (Theme::line); g.drawRoundedRectangle (sc, 8, 1);
        auto in = sc.reduced (10);
        const auto& d = st.riff().drums;
        g.setColour (Theme::accent); g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        g.drawFittedText (d.enabled ? d.style : juce::String ("Drums off"), in.removeFromTop (in.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.7f);
        g.setColour (Theme::muted); g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (patternLine(), in.removeFromTop (16).toNearestInt(), juce::Justification::topLeft, 1, 0.85f);
        g.setFont (juce::FontOptions (10.5f));
        g.drawFittedText (kitLine(), in.toNearestInt(), juce::Justification::topLeft, 1, 0.9f);
        auto gb = grid.getBounds().toFloat().expanded (6, 6);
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
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.2f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.12f));
        g.drawText ("VIRTUAL DRUMMER", juce::Rectangle<float> (strip.getCentreX() - f.getHeight() / 2, strip.getCentreY() - 9, f.getHeight(), 18), juce::Justification::centred);
    }
    // cream label plates
    auto plate = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colour (0xfff1e9d2)); g.fillRoundedRectangle (r.toFloat(), 4);
        g.setColour (juce::Colour (0xff1d1b18)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (t, r.withHeight (16).translated (8, 2), juce::Justification::centredLeft);
    };
    plate (style.getBounds().expanded (8, 0).withTop (style.getY() - 20).withBottom (style.getBottom() + 8), "PATTERN");
    plate (unit.getBounds().expanded (8, 0).withTop (unit.getY() - 20).withBottom (unit.getBottom() + 8), "FEEL");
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
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawFittedText (d.enabled ? d.style : juce::String ("Drums off"), in.removeFromTop (in.getHeight() * 0.5f).reduced (8, 0).toNearestInt(), juce::Justification::bottomLeft, 1, 0.7f);
    g.setFont (juce::FontOptions (11.5f));
    g.setColour (juce::Colour (0xff444444));
    auto info = in.reduced (8, 0);
    g.drawFittedText (patternLine(), info.removeFromTop (15).toNearestInt(), juce::Justification::topLeft, 1, 0.85f);
    g.setFont (juce::FontOptions (10.0f));
    g.drawFittedText (kitLine(), info.toNearestInt(), juce::Justification::topLeft, 1, 0.9f);
    // power label
    g.setColour (juce::Colour (0xfff4efe2)); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("ON", enabled.getBounds().translated (0, -14), juce::Justification::centred);
    // grid backdrop
    auto gb = grid.getBounds().toFloat().expanded (6, 6);
    g.setColour (juce::Colour (0xff0e1018)); g.fillRoundedRectangle (gb, 5);
}

void DrumPanel::resized()
{
    auto r = getLocalBounds();
    auto col = r.removeFromLeft (150).reduced (12, 0);
    col.removeFromTop (40);
    col.removeFromTop (16);                                   // "KIT" label
    kit.setBounds (col.removeFromTop (24)); col.removeFromTop (6);
    moreKits.setBounds (col.removeFromTop (22));
    if (openPlugin.isVisible())
    {
        col.removeFromTop (6);
        auto pr = col.removeFromTop (22);
        openPlugin.setBounds (pr.removeFromLeft (pr.getWidth() / 2 - 3)); pr.removeFromLeft (6);
        notesBtn.setBounds (pr);
        col.removeFromTop (6);
        testBtn.setBounds (col.removeFromTop (22));
    }
    col.removeFromTop (12);
    reset.setBounds (col.removeFromTop (24)); col.removeFromTop (6);
    copyAll.setBounds (col.removeFromTop (24)); col.removeFromTop (12);
    crash.setBounds (col.removeFromTop (24)); col.removeFromTop (6);
    fill.setBounds (col.removeFromTop (24));

    // above the grid: the pattern's length and importing on the left, the room on the right
    auto tb = toolbar();
    length.setBounds (tb.removeFromLeft (96)); tb.removeFromLeft (8);
    importBtn.setBounds (tb.removeFromLeft (124)); tb.removeFromLeft (8);
    aiBtn.setBounds (tb.removeFromLeft (122));
    roomLevel.setBounds (tb.removeFromRight (juce::jmin (130, juce::jmax (60, tb.getWidth() / 4))));
    tb.removeFromRight (6);
    room.setBounds (tb.removeFromRight (170));

    auto f = faceplate();
    auto inner = f.withTrimmedLeft (40).reduced (8, 0);
    auto left = inner.removeFromLeft (110);
    style.setBounds (left.withSizeKeepingCentre (110, 24).translated (0, -22));
    unit.setBounds (left.withSizeKeepingCentre (110, 24).translated (0, 30));
    auto sc = screen();
    auto knobs = f.withTrimmedLeft (sc.getRight() - f.getX() + 20).reduced (0, 8);
    const int slot = juce::jlimit (60, 84, (knobs.getWidth() - 60) / 3), kw = slot - 6;
    swing->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    intensity->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    volume->setBounds (knobs.removeFromLeft (slot).withSizeKeepingCentre (kw, 98));
    enabled.setBounds (knobs.removeFromLeft (60).withSizeKeepingCentre (26, 16));
    grid.setBounds (getLocalBounds().withTrimmedLeft (150).reduced (18, 0).withTrimmedTop (toolbar().getBottom() + 8).withTrimmedBottom (14));
}

juce::Rectangle<int> DrumPanel::toolbar() const
{
    return getLocalBounds().withTrimmedLeft (150).reduced (18, 0).withTrimmedTop (faceplate().getBottom() + 10).withHeight (24);
}

void DrumPanel::Grid::paint (juce::Graphics& g)
{
    const auto& d = st.riff().drums;
    const int steps = d.length(), spb = juce::jmax (1, d.stepsPerBar());
    if (steps <= 0) return;
    auto area = cellArea();
    const float rowH = (float) area.getHeight() / Lane::count;
    const float colW = (float) area.getWidth() / steps;
    g.setFont (juce::FontOptions (juce::jlimit (7.5f, 11.0f, rowH * 0.85f), juce::Font::bold));   // smaller rows, smaller labels
    for (int l = 0; l < Lane::count; ++l)
    {
        const float y = (float) area.getY() + l * rowH;
        g.setColour (Theme::muted);
        g.drawText (juce::String (laneLabel (l)).toUpperCase(), 0, (int) y, 64, (int) rowH, juce::Justification::centredRight);
        for (int i = 0; i < steps; ++i)
        {
            auto cell = juce::Rectangle<float> ((float) area.getX() + i * colW, y, colW, rowH).reduced (colW > 14 ? 1.5f : 1.0f);
            const int v = d.pattern[(size_t) l][(size_t) i];
            const bool barStart = i % spb == 0 && i > 0;
            if (barStart) cell.removeFromLeft (2.0f);   // a gap between bars
            if (v == Step::ghost)
            {
                // a ghost note: a small, dim mark
                auto c = cell.withSizeKeepingCentre (cell.getWidth() * 0.6f, cell.getHeight() * 0.5f);
                g.setColour (Theme::modern() ? (i % 4 == 0 ? Theme::stepOffBeat : Theme::stepOff) : juce::Colour (0xff22263a));
                g.fillRoundedRectangle (cell, 2);
                g.setColour ((Theme::modern() ? Theme::stepSoft : juce::Colour (0xffff8a3d)).withAlpha (0.55f));
                g.fillRoundedRectangle (c, 2);
            }
            else if (v && Theme::modern()) { g.setColour (v == Step::accent ? Theme::accent : Theme::stepSoft); g.fillRoundedRectangle (cell, 4); }
            else if (v) { Skin::led (g, cell.reduced (1), true, v == Step::accent ? Theme::rec : juce::Colour (0xffff8a3d)); }
            else
            {
                g.setColour (Theme::modern() ? (i % 4 == 0 ? Theme::stepOffBeat : Theme::stepOff) : (i % 4 == 0 ? juce::Colour (0xff2c3044) : juce::Colour (0xff22263a)));
                g.fillRoundedRectangle (cell, 2);
            }
            if (i == playStep) { g.setColour (Theme::isLight ? Theme::text : juce::Colours::white); g.drawRoundedRectangle (cell, 2, 1.5f); }
        }
    }
    // bar lines, and bar numbers when the pattern is longer than a bar
    if (d.bars > 1)
        for (int b = 0; b < d.bars; ++b)
        {
            const float x = (float) area.getX() + b * spb * colW;
            if (b > 0) { g.setColour ((Theme::modern() ? Theme::accent : juce::Colour (0xfff1e9d2)).withAlpha (0.7f)); g.fillRect (x - 1.0f, (float) area.getY(), 2.0f, (float) area.getHeight()); }
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText ("BAR " + juce::String (b + 1), juce::Rectangle<float> (x + 3, (float) area.getY() - 13, 60, 12), juce::Justification::centredLeft);
        }
}

bool DrumPanel::Grid::cellAt (juce::Point<float> pt, int& lane, int& step) const
{
    const auto& d = st.riff().drums;
    const int steps = d.length();
    auto area = cellArea();
    if (steps <= 0 || ! area.toFloat().contains (pt)) return false;
    lane = (int) ((pt.y - (float) area.getY()) / ((float) area.getHeight() / Lane::count));
    step = (int) ((pt.x - (float) area.getX()) / ((float) area.getWidth() / steps));
    return lane >= 0 && lane < Lane::count && step >= 0 && step < steps;
}

void DrumPanel::Grid::mouseDown (const juce::MouseEvent& e)
{
    // click: off > hit > accent > off. Right-click (or Alt/Option-click): a ghost note.
    // Drag along to paint the same step into the next cells.
    int lane, step;
    dragValue = -1;
    if (! cellAt (e.position, lane, step)) return;
    auto& v = st.riff().drums.pattern[(size_t) lane][(size_t) step];
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) v = v == Step::ghost ? Step::off : Step::ghost;
    else v = (uint8_t) (v == Step::off ? Step::hit : v == Step::hit ? Step::accent : Step::off);
    dragValue = v; lastLane = lane; lastStep = step;
    repaint();
    if (onEdit) onEdit();
}

void DrumPanel::Grid::mouseDrag (const juce::MouseEvent& e)
{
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
}
TunerPanel::~TunerPanel() { st.engine.setMasterMute (false); }

void TunerPanel::visibilityChanged()
{
    if (isShowing()) startTimerHz (20); else stopTimer();
    st.engine.setMasterMute (muteOut.getToggleState() && isShowing());
}

void TunerPanel::timerCallback()
{
    if (! isShowing()) { stopTimer(); st.engine.setMasterMute (false); return; }
    const int n = st.engine.readTuner (tmp.data(), (int) tmp.size());
    if (n <= 0) return;
    const int keep = (int) hist.size();
    if (n >= keep) std::copy (tmp.begin() + (n - keep), tmp.begin() + n, hist.begin());
    else { std::move (hist.begin() + n, hist.end(), hist.begin()); std::copy (tmp.begin(), tmp.begin() + n, hist.end() - n); }
    if (! st.engine.isInputEnabled()) { has = false; detail = "turn on the input to tune"; repaint(); return; }
    const float f = Tuner::detect (hist.data(), (int) hist.size(), st.engine.getSampleRate());
    if (f > 0)
    {
        auto nn = Tuner::noteFor (f);
        note = nn.name; octave = nn.octave; cents = (float) nn.cents; has = true;
        detail = (nn.cents > 0 ? "+" : "") + juce::String (nn.cents) + " cents   " + juce::String (f, 1) + " Hz";
        repaint();
    }
}

void TunerPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (20);
    const bool inTune = has && std::abs (cents) <= 4;
    g.setColour (inTune ? Theme::ok : (has ? Theme::text : Theme::muted));
    g.setFont (juce::FontOptions (64.0f, juce::Font::bold));
    auto noteArea = r.removeFromTop (76);
    g.drawText (has ? note + juce::String (octave) : "-", noteArea, juce::Justification::centred);
    auto scale = r.removeFromTop (44).withSizeKeepingCentre (460, 40).toFloat();
    g.setColour (Theme::modern() ? Theme::screen : juce::Colour (0xff0b0b0c)); g.fillRoundedRectangle (scale, 8);
    g.setColour (Theme::line); g.drawRoundedRectangle (scale, 8, 1);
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
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    g.drawText (detail, r.removeFromTop (28), juce::Justification::centred);
}

void TunerPanel::resized() { muteOut.setBounds (getLocalBounds().removeFromBottom (40).withSizeKeepingCentre (230, 24)); }

// ================================================================ SetupPanel
SetupPanel::SetupPanel (AppState& s) : st (s)
{
    selector = std::make_unique<juce::AudioDeviceSelectorComponent> (st.engine.deviceManager, 1, 16, 2, 2, false, false, false, false);
    selector->setSize (520, 360);
    selView.setViewedComponent (selector.get(), false);
    selView.setScrollBarsShown (true, false);
    addAndMakeVisible (selView);
    styleHeading (inHead, "Guitar input"); styleHeading (latHead, "Latency compensation");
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
    };
    offset.setSliderStyle (juce::Slider::LinearHorizontal);
    offset.setRange (-50, 200, 1);
    offset.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    offset.setTextValueSuffix (" ms");
    offset.onValueChange = [this] { st.project.latencyOffsetMs = (int) offset.getValue(); st.changed (0, false); };
    offsetLabel.setText ("Extra offset", juce::dontSendNotification);
    latInfo.setColour (juce::Label::textColourId, Theme::text);
    help.setColour (juce::Label::textColourId, Theme::muted);
    help.setFont (juce::FontOptions (12.5f));
    help.setJustificationType (juce::Justification::topLeft);
    help.setText (juce::String ("Recorded takes are shifted earlier by the round-trip latency your driver reports, plus any plugin latency. "
                                "If takes still sound late against the drums, raise the extra offset; if early, lower it.\n\n")
                  + latencyTip(),
                  juce::dontSendNotification);
    styleHeading (updHead, "App updates");
    updVersion.setText ("You have RiffForge " + (juce::JUCEApplicationBase::getInstance() != nullptr ? juce::JUCEApplicationBase::getInstance()->getApplicationVersion() : juce::String()),
                        juce::dontSendNotification);
    updVersion.setColour (juce::Label::textColourId, Theme::text);
    autoUpdate.setTooltip ("When on, RiffForge looks for a newer version on GitHub each time it starts and offers to install it");
    autoUpdate.onClick = [this] { st.props.getUserSettings()->setValue ("autoCheckUpdates", autoUpdate.getToggleState()); };
    checkNow.setTooltip ("Look for a newer version of RiffForge now");
    checkNow.onClick = [this] { if (onCheckForUpdates) onCheckForUpdates(); };
    styleHeading (communityHead, "Community");
    communityText.setText ("Share riffs, get help, suggest ideas.", juce::dontSendNotification);
    communityText.setColour (juce::Label::textColourId, Theme::muted);
    discord.setTooltip ("Opens the RiffForge Discord server in your web browser");
    discord.onClick = [] { juce::URL ("https://discord.gg/MGCbetZPn8").launchInDefaultBrowser(); };
    for (auto* c : std::initializer_list<juce::Component*> { &inHead, &latHead, &chanLabel, &channel, gain.get(), &monitor, &latInfo, &offset, &offsetLabel, &help,
                                                             &updHead, &updVersion, &autoUpdate, &checkNow, &communityHead, &communityText, &discord })
        addAndMakeVisible (c);
    st.engine.deviceManager.addChangeListener (this);
    rebuild();
}

SetupPanel::~SetupPanel() { st.engine.deviceManager.removeChangeListener (this); }

void SetupPanel::rebuild()
{
    channel.clear (juce::dontSendNotification);
    auto names = st.engine.activeInputNames();
    for (int i = 0; i < names.size(); ++i) channel.addItem (names[i], i + 1);
    if (names.size() > 1) channel.addItem ("Mix of first two", 1000);
    if (names.isEmpty()) channel.addItem ("No inputs enabled", 999);
    const int ch = st.engine.getInputChannel();
    channel.setSelectedId (ch < 0 ? 1000 : juce::jmin (ch, names.size() - 1) + 1, juce::dontSendNotification);
    const double sr = st.engine.getSampleRate();
    const int lat = st.engine.roundTripLatency();
    auto* dev = st.engine.deviceManager.getCurrentAudioDevice();
    latInfo.setText (dev ? "Driver + plugins: " + juce::String (lat * 1000.0 / sr, 1) + " ms round trip  (" + dev->getTypeName() + ", "
                           + juce::String (dev->getCurrentBufferSizeSamples()) + " samples @ " + juce::String ((int) sr) + " Hz)"
                         : juce::String ("No audio device open"),
                     juce::dontSendNotification);
    offset.setValue (st.project.latencyOffsetMs, juce::dontSendNotification);
    gain->setValue (st.engine.getInputGain());
    monitor.setToggleState (st.engine.getMonitor(), juce::dontSendNotification);
    autoUpdate.setToggleState (st.props.getUserSettings()->getBoolValue ("autoCheckUpdates", true), juce::dontSendNotification);
}

void SetupPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::line);
    g.fillRect (selView.getRight() + 12, 12, 1, getHeight() - 24);
}

void SetupPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto left = r.removeFromLeft (juce::jmin (560, r.getWidth() / 2));
    selView.setBounds (left);
    selector->setSize (left.getWidth() - 12, juce::jmax (360, selector->getHeight()));
    r.removeFromLeft (28);
    auto col1 = r.removeFromLeft (r.getWidth() / 2 - 10);
    inHead.setBounds (col1.removeFromTop (22));
    auto row = col1.removeFromTop (30);
    chanLabel.setBounds (row.removeFromLeft (110));
    channel.setBounds (row.removeFromLeft (220).reduced (0, 2));
    col1.removeFromTop (6);
    gain->setBounds (col1.removeFromTop (76).removeFromLeft (80));
    monitor.setBounds (col1.removeFromTop (28));
    col1.removeFromTop (22);
    updHead.setBounds (col1.removeFromTop (22));
    updVersion.setBounds (col1.removeFromTop (24));
    autoUpdate.setBounds (col1.removeFromTop (28));
    col1.removeFromTop (6);
    checkNow.setBounds (col1.removeFromTop (28).removeFromLeft (130));
    col1.removeFromTop (22);
    communityHead.setBounds (col1.removeFromTop (22));
    communityText.setBounds (col1.removeFromTop (22));
    col1.removeFromTop (4);
    discord.setBounds (col1.removeFromTop (28).removeFromLeft (170));
    r.removeFromLeft (20);
    latHead.setBounds (r.removeFromTop (22));
    latInfo.setBounds (r.removeFromTop (40));
    auto orow = r.removeFromTop (30);
    offsetLabel.setBounds (orow.removeFromLeft (90));
    offset.setBounds (orow.removeFromLeft (260));
    r.removeFromTop (8);
    help.setBounds (r);
}
