// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MidiLearn.h"

MidiLearn& MidiLearn::get()
{
    static MidiLearn m;
    return m;
}

void MidiLearn::setSettings (juce::PropertiesFile* p)
{
    props = p;
    bindings.clear();
    if (props == nullptr) return;
    const auto parsed = juce::JSON::parse (props->getValue ("midiLearn"));   // (kept alive while it's read)
    if (auto* o = parsed.getDynamicObject())
        for (auto& prop : o->getProperties())
            if (auto* a = prop.value.getArray(); a != nullptr && a->size() == 2)
                bindings[prop.name.toString()] = { juce::jlimit (0, 16, (int) (*a)[0]), juce::jlimit (0, 127, (int) (*a)[1]) };
}

void MidiLearn::save()
{
    if (props == nullptr) return;
    auto* o = new juce::DynamicObject();
    for (auto& [key, b] : bindings) o->setProperty (key, juce::Array<juce::var> { b.channel, b.cc });
    props->setValue ("midiLearn", juce::JSON::toString (juce::var (o), true));
    props->saveIfNeeded();
}

void MidiLearn::add (juce::Slider& s, const juce::String& key, const juce::String& name)
{
    s.getProperties().set ("midiLearnKey", key);
    s.removeMouseListener (this);
    s.addMouseListener (this, false);
    controls[key] = { &s, name };
}

MidiLearn::Binding MidiLearn::bindingFor (const juce::String& key) const
{
    auto it = bindings.find (key);
    return it != bindings.end() ? it->second : Binding();
}

void MidiLearn::bind (const juce::String& key, Binding b)
{
    for (auto it = bindings.begin(); it != bindings.end();)
        if (it->second.cc == b.cc && (it->second.channel == 0 || b.channel == 0 || it->second.channel == b.channel)) it = bindings.erase (it);
        else ++it;
    bindings[key] = b;
    save();
}

void MidiLearn::forget (const juce::String& key)
{
    bindings.erase (key);
    save();
}

juce::String MidiLearn::describe (Binding b)
{
    if (b.cc < 0) return {};
    return "CC " + juce::String (b.cc) + (b.channel > 0 ? " (channel " + juce::String (b.channel) + ")" : juce::String());
}

bool MidiLearn::handle (const juce::MidiMessage& m)
{
    if (! m.isController()) return false;
    const int cc = m.getControllerNumber(), ch = m.getChannel();
    if (learning.isNotEmpty())
    {
        const auto key = learning;
        learning.clear();
        bind (key, { ch, cc });
        auto c = controls.find (key);
        if (onMessage) onMessage ((c != controls.end() ? c->second.name : key) + ": learned " + describe ({ ch, cc }) + ". Move it to move this");
        return true;
    }
    bool used = false;
    for (auto& [key, b] : bindings)
    {
        if (b.cc != cc || (b.channel != 0 && b.channel != ch)) continue;
        used = true;
        auto c = controls.find (key);
        if (c == controls.end() || c->second.slider == nullptr || ! c->second.slider->isEnabled()) continue;
        auto& s = *c->second.slider;
        // 0..127 over the control's whole travel (as dragging it does, skew included)
        s.setValue (s.proportionOfLengthToValue (m.getControllerValue() / 127.0), juce::sendNotificationSync);
    }
    return used;
}

void MidiLearn::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    if (auto* s = dynamic_cast<juce::Slider*> (e.eventComponent)) showMenu (*s);
}

void MidiLearn::showMenu (juce::Slider& s)
{
    const auto key = s.getProperties()["midiLearnKey"].toString();
    if (key.isEmpty()) return;
    const auto name = controls.count (key) ? controls[key].name : key;
    const auto b = bindingFor (key);
    juce::PopupMenu m;
    m.addSectionHeader ("MIDI: " + name);
    m.addItem (1, learning == key ? juce::String ("Stop learning") : "MIDI learn" + juce::String (b.cc >= 0 ? " (now " + describe (b) + ")" : juce::String()));
    m.addItem (2, "Forget its MIDI control", b.cc >= 0);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, key, name] (int r)
    {
        if (r == 1)
        {
            if (learning == key) { learning.clear(); return; }
            learning = key;
            const bool input = ! hasInput || hasInput();
            if (onMessage) onMessage (input ? "MIDI learn: move a knob, fader or pedal on your controller for " + name
                                            : "MIDI learn for " + name + ": first choose your controller under SETTINGS > Foot switch > SET UP... > MIDI input");
        }
        else if (r == 2) { forget (key); if (onMessage) onMessage (name + ": no MIDI control"); }
    });
}
