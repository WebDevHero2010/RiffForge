#include "FootSwitch.h"

FootSwitch::FootSwitch (juce::AudioDeviceManager& d, juce::PropertiesFile* s) : dm (d), props (s)
{
    // a keyboard's sustain pedal (CC 64) records and its soft pedal (CC 67) plays, until you learn others
    bindings[(size_t) Action::record] = { Binding::cc, 64 };
    bindings[(size_t) Action::playStop] = { Binding::cc, 67 };
    auto v = props != nullptr ? juce::JSON::parse (props->getValue ("footSwitch")) : juce::var();
    if (! v.isObject()) inputId = allInputs;   // out of the box: listen to every MIDI input
    {
        if (v.isObject())
        {
            latch = v["latching"];
            if (auto* arr = v["bindings"].getArray())
            {
                bindings = {};
                for (auto& b : *arr)
                {
                    const int a = b["action"];
                    if (a >= 0 && a < (int) Action::count) bindings[(size_t) a] = { (int) b["type"], (int) b["number"] };
                }
            }
            inputId = v["input"].toString();
        }
    }
    setInput (inputId);
    dm.addMidiInputDeviceCallback ({}, this);
}

FootSwitch::~FootSwitch()
{
    alive->store (false);
    dm.removeMidiInputDeviceCallback ({}, this);
}

juce::String FootSwitch::actionName (Action a)
{
    switch (a)
    {
        case Action::record:    return "Record / stop recording";
        case Action::playStop:  return "Play / stop the riff";
        case Action::stop:      return "Stop";
        case Action::nextRiff:  return "Next riff";
        case Action::prevRiff:  return "Previous riff";
        case Action::armNext:   return "Arm the next layer";
        case Action::metronome: return "Metronome on / off";
        case Action::loopMute:  return "Mute / hear loop takes";
        case Action::undo:      return "Undo";
        case Action::redo:      return "Redo";
        case Action::count:     break;
    }
    return {};
}

juce::String FootSwitch::describe (const Binding& b)
{
    switch (b.type)
    {
        case Binding::cc:      return "CC " + juce::String (b.number) + (b.number == 64 ? " (sustain pedal)" : b.number == 67 ? " (soft pedal)" : "");
        case Binding::note:    return "Note " + juce::MidiMessage::getMidiNoteName (b.number, true, true, 4);
        case Binding::program: return "Program " + juce::String (b.number + 1);
        default:               return "Not set";
    }
}

void FootSwitch::setInput (const juce::String& id)
{
    for (auto& d : juce::MidiInput::getAvailableDevices())
    {
        const bool want = id == allInputs || d.identifier == id;
        if (want != dm.isMidiInputDeviceEnabled (d.identifier)) dm.setMidiInputDeviceEnabled (d.identifier, want);
    }
    inputId = id;
    save();
}

juce::String FootSwitch::inputName() const
{
    if (inputId.isEmpty()) return {};
    if (inputId == allInputs) return "All MIDI inputs";
    for (auto& d : juce::MidiInput::getAvailableDevices()) if (d.identifier == inputId) return d.name;
    return "(not connected)";
}

void FootSwitch::setLatching (bool b) { latch = b; save(); }

void FootSwitch::setBinding (Action a, Binding b)
{
    if (b.type != Binding::none)
        for (auto& other : bindings) if (other == b) other = {};
    bindings[(size_t) a] = b;
    save();
}

void FootSwitch::save()
{
    if (props == nullptr) return;
    auto* o = new juce::DynamicObject();
    o->setProperty ("input", inputId);
    o->setProperty ("latching", latch);
    juce::Array<juce::var> arr;
    for (int a = 0; a < (int) Action::count; ++a)
    {
        auto* b = new juce::DynamicObject();
        b->setProperty ("action", a); b->setProperty ("type", bindings[(size_t) a].type); b->setProperty ("number", bindings[(size_t) a].number);
        arr.add (juce::var (b));
    }
    o->setProperty ("bindings", arr);
    props->setValue ("footSwitch", juce::JSON::toString (juce::var (o), true));
}

FootSwitch::Action FootSwitch::handle (const juce::MidiMessage& m)
{
    // what came in, and whether it's a press
    Binding b;
    bool press = false;
    if (m.isController() && learning == Action::count && onControl && onControl (m))
    {
        last = "CC " + juce::String (m.getControllerNumber()) + " = " + juce::String (m.getControllerValue()) + " (MIDI learn)";
        if (onMessage) onMessage();
        return Action::count;
    }
    if (m.isController())
    {
        const int key = (m.getChannel() - 1) * 128 + m.getControllerNumber();
        const int was = ccValue[(size_t) key], now = m.getControllerValue();
        ccValue[(size_t) key] = now;
        b = { Binding::cc, m.getControllerNumber() };
        press = (now >= 64 && was < 64) || (latch && now < 64 && was >= 64);
        last = "CC " + juce::String (m.getControllerNumber()) + " = " + juce::String (now);
    }
    else if (m.isNoteOn())
    {
        b = { Binding::note, m.getNoteNumber() }; press = true;
        last = "Note " + juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 4);
    }
    else if (m.isProgramChange())
    {
        b = { Binding::program, m.getProgramChangeNumber() }; press = true;
        last = "Program " + juce::String (m.getProgramChangeNumber() + 1);
    }
    else return Action::count;
    last << " (channel " << m.getChannel() << ")";
    if (onMessage) onMessage();
    if (! press) return Action::count;

    if (learning != Action::count)
    {
        setBinding (learning, b);
        learning = Action::count;
        if (onLearned) onLearned();
        return Action::count;
    }
    for (int a = 0; a < (int) Action::count; ++a)
        if (bindings[(size_t) a].type != Binding::none && bindings[(size_t) a] == b)
        {
            if (onAction) onAction ((Action) a);
            return (Action) a;
        }
    return Action::count;
}

void FootSwitch::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    // MIDI thread: hand it to the message thread
    juce::MessageManager::callAsync ([this, m, alive = alive] { if (alive->load()) handle (m); });
}
