#pragma once
#include <JuceHeader.h>

// Foot switch: RiffForge's transport from a MIDI pedal or controller, hands-free. Each action is
// learned from whatever the pedal sends (a CC, a note or a program change). Settings are the
// app's, not the song's. (Pedals that act as a keyboard need none of this: Space, R and the arrow
// keys already work.)
class FootSwitch : private juce::MidiInputCallback
{
public:
    enum class Action { record, playStop, stop, nextRiff, prevRiff, armNext, metronome, loopMute, undo, redo, count };   // (new ones last: saved by number)
    struct Binding
    {
        enum Type { none = 0, cc = 1, note = 2, program = 3 };
        int type = none, number = 0;
        bool operator== (const Binding& o) const { return type == o.type && number == o.number; }
    };

    FootSwitch (juce::AudioDeviceManager&, juce::PropertiesFile* settings);
    ~FootSwitch() override;

    static juce::String actionName (Action);
    static juce::String describe (const Binding&);

    // The MIDI input to listen to: a device identifier, allInputs, or empty for none.
    static constexpr const char* allInputs = "*";
    void setInput (const juce::String& identifier);
    juce::String input() const { return inputId; }
    juce::String inputName() const;        // for the SETTINGS page
    // Latching pedals send "on" on one press and "off" on the next: with this, both count as presses.
    void setLatching (bool);
    bool latching() const { return latch; }

    Binding binding (Action a) const { return bindings[(size_t) a]; }
    void setBinding (Action, Binding);     // (a binding used by another action moves here)
    // The next press is learned for this action (Action::count: stop learning).
    void learn (Action a) { learning = a; }
    Action learningAction() const { return learning; }

    // Message thread: what happens when a message comes in (also used by tests).
    // Returns the action it fires, or Action::count for none.
    Action handle (const juce::MidiMessage&);

    std::function<void (Action)> onAction;       // message thread
    // 2.4.5: a CC goes here first (MIDI learn); true: it was used there, so it isn't a pedal press
    std::function<bool (const juce::MidiMessage&)> onControl;
    std::function<void()> onLearned, onMessage;  // a binding was learned; any message came in
    juce::String lastMessage() const { return last; }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void save();
    juce::AudioDeviceManager& dm;
    juce::PropertiesFile* props;
    juce::String inputId, last;
    bool latch = false;
    std::array<Binding, (size_t) Action::count> bindings {};
    Action learning = Action::count;
    std::array<int, 16 * 128> ccValue {};        // last value of each CC on each channel
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
