// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// The tone library: NAM captures and cabinet impulse responses the Amp Rack can load.
//
// Files live in "Tones" next to RiffForge's settings, with an index (tones.json) holding
// where each came from (your own file, the built-in example, or TONE3000) and, for
// TONE3000 tones, the creator, licence and genre tags, so they can be credited and sorted.
// A tone's id is a hash of its file, so songs find the same capture on any computer that
// has it.
// =====================================================================================
struct ToneInfo
{
    juce::String id;                   // "t" + 16 hex digits of the file's SHA-256
    juce::String type;                 // "nam" or "ir"
    juce::String name, file;           // file: relative to the library folder
    juce::String source = "user";      // "user", "example" or "tone3000"
    juce::String creator, license, gear, url, image, arch, size;
    juce::String t3kTone, t3kModel;    // TONE3000 ids (as text)
    juce::StringArray genres;          // lower-case genre/tag names

    juce::var toVar() const;
    static ToneInfo fromVar (const juce::var&);
    bool isNam() const { return type == "nam"; }
};

class ToneLibrary : public juce::ChangeBroadcaster
{
public:
    static ToneLibrary& get();

    // Sets the folder and installs the built-in example capture if it isn't there yet.
    void setRoot (const juce::File& folder);
    juce::File getRoot() const;

    std::vector<ToneInfo> list (const juce::String& type = {}) const;   // sorted by name
    std::optional<ToneInfo> find (const juce::String& id) const;
    juce::File fileFor (const juce::String& id) const;                  // {} if it isn't here

    // Adds a file the user picked (copied into the library). Returns the tone's id, or {} with a reason.
    juce::String importFile (const juce::File& source, juce::String& error, ToneInfo meta = {});
    // Adds downloaded bytes (TONE3000) under the given name.
    juce::String addData (const juce::MemoryBlock& data, const juce::String& fileName, ToneInfo meta, juce::String& error);
    bool remove (const juce::String& id, juce::String& error);
    bool rename (const juce::String& id, const juce::String& newName);

    static juce::String typeForFile (const juce::File&);               // "nam", "ir" or {}
    static juce::String idForData (const void* data, size_t size);

private:
    ToneLibrary() = default;
    void load();
    void save() const;
    juce::String addPrepared (const juce::MemoryBlock& data, const juce::String& fileName, ToneInfo meta, juce::String& error);

    mutable juce::CriticalSection lock;
    juce::File root;
    std::vector<ToneInfo> tones;
};
