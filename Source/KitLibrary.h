// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "SfzKit.h"
#include "Bass.h"

// =====================================================================================
// Optional Virtual Drummer kits: the catalogue, plus downloading, unpacking, checking and
// deleting them. Kits download straight from their authors' GitHub repositories (pinned to
// a known version) into RiffForge's settings folder: <settings>/Kits/<kit id>/.
// =====================================================================================
struct DownloadableKit
{
    juce::String id;             // also the name saved in songs (Project::drumKit)
    juce::String description;    // one line about the sound
    juce::String credit;         // who made it
    juce::String shortCredit;    // for the drum machine's display
    juce::String licence, licenceUrl, homepage;
    juce::String url;            // zip of the kit
    juce::String sha256;         // the zip's checksum, when the URL could change (a release file); empty: not checked
    juce::int64 downloadBytes = 0;   // about how big the download is
    juce::String sfzName;        // the kit file to look for once unpacked
    juce::String fixFrom, fixTo; // a correction made to the kit file after unpacking (empty: none)
    KitLaneMap map;
    bool isBass = false;         // a Virtual Bassist bass, not a drum kit (downloads the same way)
    BassInstrument bass;         // ...and how to play it
};

class KitLibrary : public juce::ChangeBroadcaster
{
public:
    static KitLibrary& get();
    static const std::vector<DownloadableKit>& catalogue();   // drum kits
    static const std::vector<DownloadableKit>& basses();      // Virtual Bassist basses
    static const DownloadableKit* find (const juce::String& id);   // either
    // A downloaded zip is the expected one (always true for kits without a checksum).
    static bool checksumMatches (const DownloadableKit&, const juce::File& zip);

    void setRoot (const juce::File& kitsFolder);
    juce::File getRoot() const { return root; }

    enum class State { notInstalled, downloading, unpacking, installed, failed };
    struct Status
    {
        State state = State::notInstalled;
        double progress = 0;         // 0..1 while downloading / unpacking (-1 if unknown)
        juce::int64 bytesOnDisk = 0;
        juce::String message;        // progress text or the reason it failed
    };
    Status status (const juce::String& id) const;
    bool isInstalled (const juce::String& id) const;
    juce::File sfzFile (const juce::String& id) const;     // the installed kit file, or {} if not installed

    // Message thread. Download runs in the background; listen for changes.
    void download (const juce::String& id);
    void cancel (const juce::String& id);
    bool remove (const juce::String& id, juce::String& error);
    bool busy() const;
    void cancelAll();
    void waitUntilIdle (int maxMs);      // after cancelAll(), before quitting

    // Unpack an already-downloaded kit zip and register it (used by download(); public for tests).
    bool installFromZip (const DownloadableKit& kit, const juce::File& zip, juce::String& error,
                         std::function<bool (double)> progress = {});

    static juce::String sizeText (juce::int64 bytes);
    void setStatusForTesting (const juce::String& id, Status s) { setStatus (id, s); }   // screenshots

private:
    KitLibrary() = default;
    juce::File kitFolder (const juce::String& id) const { return root.getChildFile (juce::File::createLegalFileName (id)); }
    void setStatus (const juce::String& id, Status s);
    void scan();

    juce::File root;
    mutable juce::CriticalSection lock;
    std::map<juce::String, Status> states;
    std::map<juce::String, std::shared_ptr<std::atomic<bool>>> cancels;
};
