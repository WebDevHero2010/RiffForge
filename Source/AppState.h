// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Engine.h"
#include "FootSwitch.h"
#include "History.h"
#include "Widgets.h"

enum RefreshFlags
{
    R_RIFFS = 1, R_SONG = 2, R_EDITOR = 4, R_AMP = 8, R_DRUMS = 16, R_SETUP = 32,
    R_TRANSPORT = 64, R_PLUGINS = 128, R_ALL = 0xffff
};

// Shared state + actions that every panel can reach.
struct AppState
{
    AppState (AudioEngine& e, juce::ApplicationProperties& p) : engine (e), props (p) {}

    AudioEngine& engine;
    juce::ApplicationProperties& props;
    Project project;
    juce::String selRiff;
    int armed = -1;                // the layer that records next; -1 when none is armed
    // 2.4.6: more layers that record at the same time as the armed one (AudioEngine::maxAlso more at most). Each layer
    // records from the input chosen for it (LayerMix::input), or from the one INPUT is set to, and no two that record
    // together from the same one.
    std::vector<int> alsoArmed;
    bool isAlsoArmed (int layer) const { return std::find (alsoArmed.begin(), alsoArmed.end(), layer) != alsoArmed.end(); }
    bool records (int layer) const { return layer >= 0 && (layer == armed || isAlsoArmed (layer)); }
    int ownInput (int layer) { auto& r = riff(); return layer >= 0 && layer < r.numLayers() ? r.mix[(size_t) layer].input : LayerMix::defaultInput; }
    // The input a layer records from: an index into the engine's active inputs, or -1: the mix of the first two
    int inputOf (int layer)
    {
        if (const int own = ownInput (layer); own != LayerMix::defaultInput) return own;
        const int inputs = engine.activeInputNames().size(), in = engine.getInputChannel();
        return in < 0 ? (inputs == 1 ? 0 : in) : juce::jlimit (0, juce::jmax (0, inputs - 1), in);   // (as the engine takes it)
    }
    bool sameInput (int layerA, int layerB)
    {
        const int a = inputOf (layerA), b = inputOf (layerB);
        return a == b || (a == LayerMix::mixInput && b < 2) || (b == LayerMix::mixInput && a < 2);
    }
    // The armed layer moves (1-9, the ARM list, a new layer...): the ones that would have recorded along with it don't any more
    void arm (int layer)
    {
        if (layer != armed || layer < 0) alsoArmed.clear();
        armed = layer;
    }
    bool inputTaken (int layer)   // by another layer that's armed
    {
        bool taken = armed >= 0 && armed != layer && sameInput (armed, layer);
        for (int a : alsoArmed) taken |= a != layer && sameInput (a, layer);
        return taken;
    }
    // (an input that's taken: the arming moves to the layer, as it does with one layer armed)
    void armOnly (int layer)
    {
        if (! alsoArmed.empty())
            say (TRANS ("Only LAYER is armed now: its input was taken. Click a layer's icon to choose another input for it").replace ("LAYER", riff().layerName (layer)));
        armed = layer;
        alsoArmed.clear();
    }
    bool busyRecording()   // a take in progress keeps its layers and inputs
    {
        if (! engine.isRecording()) return false;
        say (TRANS ("Stop recording first, then choose the layers and their inputs"));
        return true;
    }
    juce::String tidiedRiff;   // the riff tidyAlso saw last
    // Without what can't be: layers that are gone, a layer twice, more than the engine takes, two on one input. With no
    // layer armed, the first of the others is the armed one. Then the engine has them, and their inputs. While it
    // records, it all stays as it is until the take is done. Returns false if a layer had to go because of its input.
    bool tidyAlso()
    {
        if (engine.isRecording()) return true;
        const int layers = riff().numLayers();
        if (armed >= layers) armed = layers - 1;
        if (armed < 0 && ! alsoArmed.empty())
        {
            const int first = alsoArmed.front();
            alsoArmed.erase (alsoArmed.begin());
            if (first < layers) armed = first;
        }
        std::vector<int> kept;
        juce::String lost;
        for (int a : alsoArmed)
        {
            if (a < 0 || a >= layers || a == armed || (int) kept.size() >= AudioEngine::maxAlso) continue;
            bool twice = false, taken = armed >= 0 && sameInput (a, armed);
            for (int k : kept) { twice |= k == a; taken |= sameInput (a, k); }
            if (taken && ! twice) lost = riff().layerName (a);
            if (! twice && ! taken) kept.push_back (a);
        }
        alsoArmed = kept;
        engine.setArmedInput (ownInput (armed));
        std::vector<AudioEngine::AlsoInput> ins;
        for (int a : alsoArmed) ins.push_back ({ a, inputOf (a) });
        engine.setAlsoInputs (ins);
        const bool sameRiff = std::exchange (tidiedRiff, selRiff) == selRiff;   // (another riff's layers have inputs of their own)
        if (lost.isEmpty() || ! sameRiff) return true;
        say (TRANS ("LAYER isn't armed any more: another armed layer records from its input").replace ("LAYER", lost));
        return false;
    }
    // A click on a layer's REC key: the layer records as well as the ones that are armed already, or no longer does. If
    // one of them has its input, the arming moves to it instead: an input is only ever recorded onto one layer.
    void armClicked (int layer)
    {
        if (busyRecording()) return;
        if (armed == layer) armed = -1;   // (tidyAlso: the next one takes its place)
        else if (isAlsoArmed (layer)) alsoArmed.erase (std::remove (alsoArmed.begin(), alsoArmed.end(), layer), alsoArmed.end());
        else if (armed < 0) armed = layer;
        else if (inputTaken (layer)) armOnly (layer);
        else if ((int) alsoArmed.size() >= AudioEngine::maxAlso)
            say (TRANS ("Up to NUM layers can record at once").replace ("NUM", juce::String (AudioEngine::maxAlso + 1)));
        else alsoArmed.push_back (layer);
        if (refresh) refresh (R_EDITOR | R_SETUP);
    }
    // The input a layer records from (chosen where its icon is: LayerIconPicker), with everyRiff the other layers with
    // its name too. A layer that gets one of its own is armed from then on.
    void setLayerInput (int layer, int input, bool everyRiff)
    {
        auto& r = riff();
        if (layer < 0 || layer >= r.numLayers() || busyRecording()) return;
        const auto name = r.layerName (layer);
        r.mix[(size_t) layer].input = input;
        if (everyRiff)
            for (auto& x : project.riffs)
                for (int i = 0; i < x.numLayers(); ++i)
                    if (x.names[(size_t) i] == name) x.mix[(size_t) i].input = input;
        history.name ("Input of " + name);
        if (records (layer)) { if (inputTaken (layer)) armOnly (layer); }
        else if (input != LayerMix::defaultInput) armClicked (layer);
        changed (R_EDITOR | R_SETUP, false);
    }
    PlayMode mode = PlayMode::loop;
    // What Space and the foot switch play: the song if it was played last, or the riff (an empty song has nothing to play)
    bool playsSong() const { return mode == PlayMode::song && ! project.songSegments().empty(); }
    bool dirty = false;
    juce::File file;

    // Punch-in: drag across the riff tape to record only these beats of a riff (the rest of the take stays)
    struct Punch
    {
        juce::String riffId;
        double fromBeat = 0, toBeat = 0;
        bool activeFor (const juce::String& id) const { return id == riffId && toBeat > fromBeat; }
    } punch;

    FootSwitch* footSwitch = nullptr;   // MIDI pedals (owned by MainComponent)
    float meterIn = 0, meterOut = 0;    // the latest input and output peaks (MainComponent's meters; AMP FORGE shows them too)

    // Layer clipboard (holds a take id; takes are immutable, so slots can share one)
    juce::String layerClipboard, layerClipboardLabel;
    // FX clipboard: a layer's FX and plugins without its recording, the plugins with their settings as they
    // were when it was copied (each paste gets plugins of its own)
    struct FxClipboard
    {
        bool full = false;   // anything copied yet
        juce::String label;
        FxStrip fx;
        bool fxOff = false;
        std::vector<PluginSlotState> plugins;
    } fxClipboard;
    Take editClip; juce::String editClipLabel;   // 2.4.5: part of a layer, cut or copied (LayerEdit.h)

    // wired up by MainComponent
    std::function<void()> onDirty;
    std::function<void (int)> refresh;
    std::function<void (const juce::String&, const juce::String&, std::function<void()>)> toast;
    std::function<void (const juce::String&)> toastWithUndo;   // sayWithUndo
    std::function<void (bool redo)> undo;                      // one step back (or forward again) in the song's history
    std::function<void (const juce::String&)> selectRiff;
    std::function<void (int)> playSong;
    std::function<void (const juce::String&)> showTab;
    std::function<void (const juce::String&)> switchOn;   // "drums" or "bass": the Virtual Drummer or Bassist on in the selected riff (+ DRUMMER, + BASSIST)
    std::function<void (const juce::File&, int)> importAudio;   // an audio file or REX loop into a layer of the selected riff (-1: the first empty one)
    std::function<void (int)> openLayerEditor;
    // 2.4.5 Beta 2: the LAYER EDITOR's play keys. 0: play or pause the song, 1: back a block of the song,
    // 2: on to the next block, 3: play or stop the riff being edited
    enum Transport { songPlayPause, songBack, songNext, riffPlayStop };
    std::function<void (Transport)> transport;   // 2.4.5: the LAYER EDITOR window, showing that layer of the selected riff
    std::function<void (int)> openComp;   // COMP TAKES for a layer of the selected riff (the lane's COMP, C, the loop toast)
    // A plugin's own window (the PLUGINS tab keeps them), closing it, and the plugin scanner (layers' PLUGINS drawer)
    std::function<void (juce::AudioProcessor*)> openPluginEditor, closePluginEditor;
    std::function<void()> scanPlugins;
    // The PLUGINS tab's menu of effects (by maker, and where a plugin is when two have the same name), at anchor
    std::function<void (juce::Component& anchor, std::function<void (const juce::PluginDescription&)> picked)> choosePlugin;

    // Undo and redo. An edit needs nothing more than changed(): what changed becomes a step, named after it.
    // history.name ("Record Lead") says it better where the change alone can't.
    History history;

    // Call after editing the project. playback=false for edits that don't affect audio (names etc.)
    int changeCount = 0;   // counts changes (the background copy for crash recovery saves when it moves)
    void changed (int flags, bool playback = true)
    {
        dirty = true;
        ++changeCount;
        if (playback) engine.projectChanged();
        if (onDirty) onDirty();
        if (refresh && flags) refresh (flags);
    }

    Riff& riff()
    {
        if (auto* r = project.findRiff (selRiff)) return *r;
        selRiff = project.riffs.front().id;
        return project.riffs.front();
    }

    juce::Colour riffColour (const juce::String& id) const
    {
        const auto slots = project.riffSlots();   // (without a colour of its own: its slot's, as before)
        for (size_t i = 0; i < project.riffs.size(); ++i)
            if (project.riffs[i].id == id) return Theme::trackColour (project.riffs[i].colour >= 0 ? project.riffs[i].colour : slots[i] % 6);
        return Theme::muted;
    }

    // Moves a riff to another place in the riff bank (Project::moveRiff: the colours go with the riffs, as in
    // RiffWorks), as one undo step
    bool moveRiff (int from, int toSlot)
    {
        if (from < 0 || from >= (int) project.riffs.size()) return false;
        const auto name = project.riffs[(size_t) from].name;
        if (! project.moveRiff (from, toSlot)) return false;
        history.name ("Move riff " + name);
        changed (R_RIFFS | R_SONG);
        sayWithUndo ("Moved " + name);
        return true;
    }

    // 2.4.5: SORT in the riff bank (Project::sortRiffs): one undo step
    bool sortRiffs (Project::RiffSort how)
    {
        if (! project.sortRiffs (how))
        {
            say (how == Project::RiffSort::closeGaps ? "The riff bank has no gaps to close" : "The riffs are already in that order");
            return false;
        }
        history.name (how == Project::RiffSort::byName ? "Sort riffs by name" : how == Project::RiffSort::bySong ? "Sort riffs by song order" : "Close gaps in the riff bank");
        changed (R_RIFFS | R_SONG);
        sayWithUndo (how == Project::RiffSort::byName ? "Sorted the riffs by name" : how == Project::RiffSort::bySong ? "Sorted the riffs in song order" : "Closed the gaps in the riff bank");
        return true;
    }

    void say (const juce::String& m) { if (toast) toast (m, {}, {}); }
    // Says what an edit did, with an UNDO button, while that edit is the last one. Call it right after changed().
    void sayWithUndo (const juce::String& m) { if (toastWithUndo) toastWithUndo (m); }

    // ---- layers (each riff has its own: these act on the selected riff)
    void addLayer()
    {
        engine.stop();
        const int i = Project::addLayer (riff());
        if (i < 0) { say ("A riff can have up to " + juce::String (kMaxLayers) + " layers"); return; }
        arm (i);
        changed (R_EDITOR | R_RIFFS);
    }

    // 2.4.5: a copy of a layer of the selected riff, right below it: the same recording, volume, pan, icon,
    // volume envelope, FX and plugins (plugins of its own, loaded with the same settings), with undo
    void duplicateLayer (int index)
    {
        auto& r = riff();
        if (index < 0 || index >= r.numLayers()) return;
        if (r.numLayers() >= kMaxLayers) { say ("A riff can have up to " + juce::String (kMaxLayers) + " layers"); return; }
        engine.stop();
        const auto base = r.names[(size_t) index];
        auto name = base + " copy";
        for (int n = 2; std::find (r.names.begin(), r.names.end(), name) != r.names.end(); ++n) name = base + " copy " + juce::String (n);
        auto mix = r.mix[(size_t) index];
        mix.id = newLayerId();   // a layer of its own
        mix.solo = false;
        mix.plugins.clear();
        for (auto& ps : r.mix[(size_t) index].plugins)
        {
            auto copy = engine.layerPluginState (ps);   // its settings as they are now
            copy.uid = newId();
            mix.plugins.push_back (copy);
        }
        const auto at = (size_t) index + 1;
        r.names.insert (r.names.begin() + (std::ptrdiff_t) at, name);
        r.takes.insert (r.takes.begin() + (std::ptrdiff_t) at, r.takes[(size_t) index]);
        r.mix.insert (r.mix.begin() + (std::ptrdiff_t) at, std::move (mix));
        if (armed > index) ++armed;
        for (auto& a : alsoArmed) if (a > index) ++a;
        history.name ("Duplicate layer " + base);
        changed (R_EDITOR | R_RIFFS);
        sayWithUndo ("Duplicated " + base + " as " + name);
    }

    // Removes a layer from the selected riff (with its recording), with undo.
    void deleteLayer (int index, bool confirmIfRecorded = true)
    {
        auto& r = riff();
        if (index < 0 || index >= r.numLayers()) return;
        const auto name = r.names[(size_t) index];
        if (r.takes[(size_t) index].isNotEmpty() && confirmIfRecorded)
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete layer",
                "Delete the layer \"" + name + "\" and its recording in " + r.name + "?", "Delete", "Cancel"),
                [this, index] (int res) { if (res == 1) deleteLayer (index, false); });
            return;
        }
        engine.stop();
        Project::removeLayer (r, index);
        if (armed == index) alsoArmed.clear();   // (the armed layer moves to the one in its place, and that has its own input)
        alsoArmed.erase (std::remove (alsoArmed.begin(), alsoArmed.end(), index), alsoArmed.end());
        for (auto& a : alsoArmed) if (a > index) --a;
        if (armed >= 0) armed = r.numLayers() == 0 ? -1 : juce::jlimit (0, r.numLayers() - 1, armed > index ? armed - 1 : armed);   // -1: nothing armed
        changed (R_EDITOR | R_RIFFS);
        sayWithUndo ("Deleted layer " + name);
    }

    // ---- a lane's own FX and plugins, without its recording or notes: copied from one lane, pasted onto others
    // lane: a layer of the selected riff (0, 1, ...), or the Virtual Drummer's or Bassist's (as LayerDrawer::drums, ::bass)
    static constexpr int laneDrums = -2, laneBass = -3;
    struct LaneFx { FxStrip* fx = nullptr; bool* off = nullptr; std::vector<PluginSlotState>* plugins = nullptr; juce::String name; };
    LaneFx laneFx (int lane)
    {
        auto& r = riff();
        if (lane == laneDrums) return { &r.drumFx, &r.drumFxOff, &r.drumPlugins, "Drums" };
        if (lane == laneBass) return { &r.bassFx, &r.bassFxOff, &r.bassPlugins, "Bass" };
        if (lane < 0 || lane >= r.numLayers()) return {};
        auto& mx = r.mix[(size_t) lane];
        return { &mx.fx, &mx.fxOff, &mx.plugins, r.names[(size_t) lane] };
    }
    bool laneHasFx (int lane)   // anything to copy
    {
        const auto l = laneFx (lane);
        return l.fx != nullptr && (! (*l.fx == FxStrip()) || *l.off || ! l.plugins->empty());
    }

    // A lane's FX and plugins onto the FX clipboard, the plugins as they sound now
    void copyLaneFx (int lane)
    {
        const auto l = laneFx (lane);
        if (l.fx == nullptr) return;
        auto& c = fxClipboard;
        c.full = true;
        c.label = riff().name + " / " + l.name;
        c.fx = *l.fx;
        c.fxOff = *l.off;
        c.plugins.clear();
        for (auto& ps : *l.plugins) c.plugins.push_back (engine.layerPluginState (ps));
        say ("Copied the FX and plugins of " + c.label + " - right-click another lane to paste");
    }

    // The FX clipboard's FX, its plugins, or both, in place of a lane's own (one undo step)
    void pasteLaneFx (int lane, bool fx, bool plugins)
    {
        const auto l = laneFx (lane);
        const auto& c = fxClipboard;
        if (! c.full || l.fx == nullptr || ! (fx || plugins)) return;
        if (fx) { *l.fx = c.fx; *l.off = c.fxOff; }
        if (plugins)
        {
            for (auto& ps : *l.plugins)   // the ones it had leave, as REMOVE does
            {
                if (auto* p = engine.layerPlugin (ps.uid)) if (closePluginEditor) closePluginEditor (p);
                history.park (engine.layerPluginState (ps));   // (so undo can load them again as they were)
            }
            *l.plugins = c.plugins;
            for (auto& ps : *l.plugins) ps.uid = newId();   // plugins of its own, loaded with the copied settings
        }
        const auto what = juce::String (fx && plugins ? "Paste FX and plugins" : fx ? "Paste FX" : "Paste plugins") + " onto " + l.name;
        history.name (what);
        changed (R_EDITOR);
        sayWithUndo (what + " (from " + c.label + ")");
    }
};

inline juce::String fmtTime (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); }
