// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <map>

// 2.4.5: MIDI LEARN. Right-click a knob or fader that can learn (MASTER, the metronome's CLICK, each layer's volume and
// pan, the drum and bass lanes' volumes), choose "MIDI learn", then move a knob, fader or expression pedal on a MIDI
// controller: that CC moves it from then on. The MIDI input is the one chosen under SETTINGS > Foot switch (the foot
// switch hands every CC it doesn't use itself to this).
//
// A control is learned by its key ("master", "layer3.vol"...), not by the slider itself, so a layer's fader follows its
// CC in every riff. Bindings are the app's, not the song's (like the foot switch's). Message thread only.
class MidiLearn : private juce::MouseListener
{
public:
    static MidiLearn& get();

    void setSettings (juce::PropertiesFile*);   // loads the bindings; saves them there from then on

    // A slider that can be learned, under `key`; `name` is what messages call it ("Volume Lead"). The newest slider for
    // a key is the one that moves (a riff's lanes are made again for each riff). Right-click on it shows the menu.
    void add (juce::Slider&, const juce::String& key, const juce::String& name);

    // A MIDI message: true if it was a CC used here (learned now, or moving a control)
    bool handle (const juce::MidiMessage&);

    struct Binding { int channel = 0, cc = -1; };   // channel 0: any
    Binding bindingFor (const juce::String& key) const;
    void bind (const juce::String& key, Binding);     // (another control on that CC lets go of it)
    void forget (const juce::String& key);
    void learn (const juce::String& key) { learning = key; }   // empty: stop
    juce::String learningKey() const { return learning; }
    static juce::String describe (Binding);           // "CC 11"

    std::function<void (const juce::String& message)> onMessage;   // "Volume Lead: learned CC 7"
    std::function<bool()> hasInput;                                 // whether a MIDI input is chosen (for the hint)

private:
    void mouseDown (const juce::MouseEvent&) override;
    void showMenu (juce::Slider&);
    void save();
    struct Control { juce::Component::SafePointer<juce::Slider> slider; juce::String name; };
    std::map<juce::String, Control> controls;
    std::map<juce::String, Binding> bindings;
    juce::String learning;
    juce::PropertiesFile* props = nullptr;
};
