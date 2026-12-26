// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "DrumPatterns.h"

// =====================================================================================
// 2.4.6: your own InstantDrummer sessions, imported.
//
// RiffForge never ships or downloads InstantDrummer content. Players who own RiffWorks can
// export their InstantDrummer parts and convert them (a REX2 loop + a MIDI file per part), and
// import the folder here exactly as the converter left it:
//
//   DiscreteDrums/                          a collection (optional)
//     6CYLINDER converted/                  a session
//       120bpm_6CYLINDER_VER7/              a part: tempo, session, part code, export number
//         drums_120bpm_6CYLINDER_VER7.mid
//         drums_120bpm_6CYLINDER_VER7.rx2
//
// Each session becomes a pack in the drummer's "RiffWorks / InstantDrummer" menu, its parts
// as patterns played exactly as in the MIDI (all their bars, not cut to a loop). The RX2 loops
// are copied next to them, for playing the real recording. The RiffWorks importer then uses
// these when a song's drummer and part match one (see find()).
// =====================================================================================
namespace InstantDrummer
{
    struct Part
    {
        juce::String raw;          // the part's code as the folder has it, e.g. "VER", "BRE(1)", "MEHANICB"
        juce::String label;        // shown: "Verse", "Bridge 2", "Mehanicb"
        int order = 0;             // the export number (the parts' order in the session)
        int variant = 1;           // "(1)" in the name: the second part with that code
        int bpm = 0;
        juce::File midi, loop;     // loop: the .rx2 (may be missing)
    };
    struct Session
    {
        juce::String collection;   // "DiscreteDrums" (or empty)
        juce::String name;         // "6Cylinder"
        juce::File folder;
        std::vector<Part> parts;   // in export order
        juce::String packId() const;
    };

    // ---- names (public for the tests)
    juce::String tidy (const juce::String& allCaps);                 // "6CYLINDER" -> "6Cylinder"; mixed case stays
    juce::String sessionName (const juce::String& folderName);       // "6CYLINDER converted" -> "6Cylinder"
    Part parsePart (const juce::String& partFolder, const juce::String& sessionFolder);
    juce::String labelFor (const juce::String& code, int variant);   // "VER", 1 -> "Verse"; unknown: tidied
    juce::String squash (const juce::String&);                       // lower-case letters and digits only

    // All the sessions under a folder (the folder itself may be one session).
    std::vector<Session> scan (const juce::File& root);

    struct Result { int sessions = 0, parts = 0, loops = 0; juce::StringArray problems; };
    // Imports every session under root into the user's drum library (replacing earlier imports of
    // the same sessions). DrumPatterns' user folder must be set.
    Result importFolder (const juce::File& root);

    // Packs this made are named "id-...".
    bool isInstantDrummerPack (const juce::String& packId);
    // The imported part's REX2 loop, if it was copied in.
    juce::File loopFor (const juce::String& patternId);

    // For the RiffWorks importer: the imported part that best matches a song's InstantDrummer
    // setting (drumbay.Drummer, e.g. "DiscreteDrums.6Cylinder", and drumbay.Part).
    struct Match { juce::String patternId, session, part; bool exactPart = false; };
    std::optional<Match> find (const juce::String& drummer, const juce::String& part);
}
