// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <vector>

// The instrument shown on each layer (2.4.3), as in RiffWorks. A layer keeps the id of the one that was
// picked (LayerMix::icon); with none, it's guessed from the layer's name. All drawn in code.
namespace LayerIcons
{
    struct Info { const char* id; const char* label; };
    const std::vector<Info>& all();                     // in the picker's order
    bool known (const juce::String& id);

    // The icon for a name: "Bass" or "Guitar_Rhythm.png" (a RiffWorks icon). Empty if nothing in it says.
    juce::String fromWords (const juce::String& words);
    // What a layer shows: its own icon, or the one its name suggests (an electric guitar if it doesn't).
    juce::String shown (const juce::String& icon, const juce::String& layerName);
    juce::String label (const juce::String& id);

    // ink: the instrument; paper: what it's drawn on (for strings, keys and holes).
    void draw (juce::Graphics&, juce::Rectangle<float> area, const juce::String& id, juce::Colour ink, juce::Colour paper);
}

// A layer's icon in its lane: click to pick another. (A right-click is left to the lane, for its menu.)
class LayerIconButton : public juce::Button
{
public:
    LayerIconButton() : juce::Button ("icon") {}
    void set (const juce::String& iconId) { id = iconId; repaint(); }
    std::function<void()> onPick;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked (const juce::ModifierKeys& mods) override { if (! mods.isPopupMenu() && onPick) onPick(); }
private:
    juce::String id;
};

// The box to pick one from. others: how many more layers have this name in the song's riffs; with any,
// they can get the icon too.
class LayerIconPicker : public juce::Component
{
public:
    LayerIconPicker (const juce::String& layerName, const juce::String& current, int others);
    ~LayerIconPicker() override;
    std::function<void (const juce::String& icon, bool everyRiff)> onChoose;   // ({}: go by the name)
    // 2.4.6: under the icons, the input the layer records from (several layers record at once, each from an input of
    // its own), as the INPUT strip's box has it for the armed layer. names: the audio device's inputs that are on;
    // current: the layer's (LayerMix::input); standard: the name of the one INPUT is set to, which a layer has until
    // another is chosen; device: the audio interface they're on, named beside the heading.
    void setInputs (const juce::StringArray& names, int current, const juce::String& standard, const juce::String& device);
    std::function<void (int input, bool everyRiff)> onInput;
    void resized() override;
private:
    struct Cell;
    struct InputCell;
    juce::OwnedArray<Cell> cells;
    juce::OwnedArray<InputCell> inputs;
    juce::Label title, inputTitle, inputDevice;
    juce::String layer;
    int inputHeight = 0;
    static constexpr int inputColumns = 3, inputH = 30;
    juce::ToggleButton everyRiff;
    static constexpr int columns = 6, cellW = 78, cellH = 64;
};
