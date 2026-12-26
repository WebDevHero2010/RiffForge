// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "FxStrip.h"
#include <JuceHeader.h>
#include "Project.h"

// =====================================================================================
// RiffWorks songs (.rws), opened as RiffForge songs.
//
// RiffWorks (Sonoma Wire Works, discontinued in 2022) kept a song as a zip archive:
//
//   song.sng                      the song: its name, master volume and timeline (which riff
//                                 plays where, in samples at 44.1 kHz)
//   riffs/<riff>/<riff>.rif       a riff: tempo (BPM x 1000), length in bars, time signature,
//                                 its layers (file, volume, pan, mute, solo) and InstantDrummer's
//                                 settings (drummer, part, intensity)
//   riffs/<riff>/*.psi            a layer's take: 16-bit stereo, no header
//   riffs/<riff>/*.psf            a 32-bit float take, or a "Mix To Riff" bounce
//
// The .sng and .rif files are lines of "key":value.
//
// Everything a song's riffs, layers, mix and timeline need comes across as it was. InstantDrummer
// isn't in the file (only which drummer and part played), so each riff gets drums like this:
//
//   - When the song has a bounce of the whole song (Mix To Riff), the drums are in it. Taking away
//     the guitars (rebuilt from the layers) leaves them, and they're transcribed into the riff's
//     Virtual Drummer part, as it was played.
//   - Otherwise, a RiffForge pattern in the drummer's style, for the part that was used.
//
// Nothing from InstantDrummer's own library is read or kept: only what's in the song file.
// =====================================================================================
namespace RiffWorks
{
    bool isSongFile (const juce::File&);   // .rws songs, and .rwr riffs (exported one at a time)
    bool isRiffFile (const juce::File&);   // .rwr

    struct Import
    {
        Project project;
        int riffs = 0, layers = 0, blocks = 0;
        int drumsFromBounce = 0;           // riffs whose drums were transcribed from the song's bounce (or its export)
        int drumsFromStems = 0;            // riffs whose drums were transcribed from RiffWorks' drum stems (its Layers export)
        bool usedExport = false;           // the drums came from the song's export (songExport), not a bounce in the file
        juce::File songExport;             // the export that was tried (given, or found next to the song)
        int drumsMatched = 0;              // riffs given a RiffForge pattern in the drummer's style
        int drumsFromImported = 0;         // riffs playing the person's own imported InstantDrummer part (2.4.6)
        juce::StringArray notes;           // what didn't come across exactly, for the person to know
        // Each RiffForge riff made, in order, for the import summary (2.4.0).
        enum class Drums { off, countIn, stems, bounce, songExport, pattern, imported };
        struct RiffInfo
        {
            juce::String riffId, name;
            double bpm = 120, rwBpm = 120;       // here, and as RiffWorks showed it (they differ for 7/8 and the like)
            int beats = 4, unit = 4, bars = 4, layers = 0;   // (unit: the bottom number here, 2.4.5)
            juce::String rwMeter = "4/4";        // the time signature in RiffWorks
            double seconds = 0;
            Drums drums = Drums::off;
            juce::String drummer;                // InstantDrummer's drummer and part, if it had one
            juce::String pattern;                // the RiffForge pattern it plays (Drums::pattern)
            juce::String riffFx;                 // 2.4.5: its RIFF FX from RiffWorks' riff effects ("Compressor, Reverb")
            int layersWithFx = 0;                // 2.4.5: its layers with FX from RiffWorks
            juce::StringArray fxDetails;         // 2.4.5: "RIFF FX: Compressor (-9 dB, 4:1)", "Bass: EQ (...)": for the summary's Effects section
        };
        std::vector<RiffInfo> riffInfo;
        // What was looked for to get InstantDrummer's real drums (the summary's Drums section)
        juce::String bounceRiff;           // the Mix To Riff bounce of the whole song in the file, if any
        juce::StringArray exportsTried;    // audio files next to the song that could have been its export
        bool riffFile = false;             // a riff RiffWorks exported on its own (.rwr): no song, export or bounce to look for
        bool exportChosen = false;         // the person chose the export (Use the song's export...)
        bool exportRejected = false;       // an export was read, but its guitars aren't this song's (a different mix or version?)
        bool layersFolder = false;         // a Layers folder (RiffWorks' layer export) next to the song
        int takesTotal = 0, takesMissing = 0;   // takes in the song, and ones missing or unreadable
        int tempoRounded = 0;              // riffs whose tempo had to change (outside 40-300 BPM)
        bool tooManyLayers = false;
        // 2.4.5: RiffWorks' effects that were on (riff and layer), and how well they came across: 1 each
        // when exact, less when read by the manual's names or set differently (see effectsFrom)
        int fxEffects = 0;
        double fxPoints = 0;
        // How well it came across, out of 100: the takes (35), the drums (35), the timing (15) and, 2.4.5, the
        // effects (15; a song without any loses nothing). (Before 2.4.5: takes 40, drums 40, timing 20.)
        struct Grade { int percent = 100, takes = 100, drums = 100, timing = 100, fx = 100; juce::String letter; };
        Grade grade() const;
        std::vector<std::pair<juce::String, double>> songMap;   // the arrangement: riff id and seconds, block by block
        // Everything the import read and decided, for a bug report (settings and file names only,
        // no audio). Saved with saveLog when asked.
        juce::StringArray log;
        juce::StringArray files;           // the RiffWorks files it came from (more than one: riffs put together in one song)
        juce::String summary() const;      // "4 riffs, 9 layers, 13 song blocks. Drums ..."
    };

    // progress (any thread): 0..1, with what it's doing. Slow songs: a few seconds (the drums).
    // songExport: optional, the song as RiffWorks exported it (WAV, MP3, AIFF, FLAC...). When the song
    // file has no bounce of its own, the export is used like one, to transcribe what InstantDrummer
    // actually played (after a check that it really is this song). Opening a song file without one
    // looks for it next to the song: an audio file as long as the song (within 3 s), the closest name
    // first ("a river tears mud.wav" for "a river of tears and mud c#.rws").
    std::optional<Import> importSong (const juce::File&, juce::String& error,
                                      std::function<void (float, const juce::String&)> progress = {},
                                      const juce::File& songExport = {});
    // Several imports of .rwr riffs (in order) as one song: every riff once in the song, in that
    // order, each with its own tempo, layers and drums (2.4.2). Riff ids that clash are renewed.
    Import combine (std::vector<Import> parts, const juce::String& songName);
    std::optional<Import> importSong (juce::InputStream&, const juce::String& fileName, juce::String& error,
                                      std::function<void (float, const juce::String&)> progress = {},
                                      const juce::File& songExport = {});

    // The import log as a text file on the Desktop (or Documents): "RiffForge import log - <song>.txt".
    // Returns the file, or none if it couldn't be written.
    juce::File saveLog (const Import&, const juce::File& songFile, const juce::String& appVersion);
    void setLogFolderForTesting (const juce::File&);

    // ---- the pieces (for tests)
    // 2.4.5: RiffWorks' effects on a riff or a layer as a RiffForge FX strip. fx: the riff's "rifffx." or a
    // layer's "layerN." keys, without that ("Compressor.threshold" -> "10.0"). What doesn't come across
    // exactly goes in notes (for the import log).
    FxStrip effectsFrom (const std::map<juce::String, juce::String>& fx, juce::StringArray& notes);
    // 2.4.5: the effects that are on, with their main settings, in words: "Compressor (-15 dB, 4:1), Reverb (shiny, 95% size, 9% mix)"
    juce::String describeFx (const FxStrip&);
    // 2.4.5: the import report card, kept with the song as project.importedFrom.report (CloudForge shows it):
    // grade, counts, drums, a row per riff and the notes. No file names or paths (notes that look like one are left out).
    juce::var reportVar (const Import&);
    void attachReport (Import&);   // (done at the end of every import)
    // "key":value lines (values unquoted).
    std::map<juce::String, juce::String> readKeys (const juce::String& text);
    // The RiffForge pattern closest to an InstantDrummer drummer and part ("rf:metal"), in a
    // riff of beatsPerBar beats.
    juce::String matchPattern (const juce::String& drummer, const juce::String& part, int beatsPerBar);
    // The audio files in `folder` about `seconds` long (within 3 s), closest name to any of `names` first.
    juce::Array<juce::File> exportCandidates (const juce::File& folder, double seconds, const juce::StringArray& names);
    // "Guitar_Rhythm.png" -> "Rhythm Guitar"
    juce::String layerName (const juce::String& icon);
}
