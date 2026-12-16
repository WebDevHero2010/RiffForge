// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// =====================================================================================
// Interface text, in the language chosen in SETTINGS.
//
// Every piece of text someone reads in RiffForge goes through TR ("..."), written in English.
// The English is the key: a language file maps it to the translation, and anything it doesn't
// have stays English. Text with values in it uses numbered places, so a translation can put
// them where its grammar wants them:
//
//     TR ("Imported {1} riffs from {2}", count, file.getFileName())
//
// Not for text that's data: pattern ids, genre names saved in songs, file names, JSON keys.
// (Shown to someone, they're translated where they're shown.)
//
// Language files are Resources/Translations/<code>.txt in JUCE's LocalisedStrings format:
//     language: Nederlands
//     countries: nl be
//     "Save" = "Opslaan"
// The tests check every TR text in the source is in every language file.
//
// The language is set once at startup (from the saved setting, else the computer's); a change
// in SETTINGS takes effect when RiffForge restarts, since much of the text is set as it opens.
// =====================================================================================
namespace Tr
{
    // English (the text itself) when no translation is loaded or it has none for this text.
    juce::String text (const char* english);
    juce::String text (const juce::String& english);

    // {1}, {2}... replaced, after translating.
    template <typename... Args>
    juce::String text (const char* english, Args&&... args)
    {
        auto s = text (english);
        int n = 0;
        ((s = s.replace ("{" + juce::String (++n) + "}", juce::String (std::forward<Args> (args)))), ...);
        return s;
    }

    struct Language { juce::String code, name; };
    std::vector<Language> available();               // English first, then each translation bundled
    juce::String current();                          // "en", "nl"...
    // Loads a language ("" = the computer's, if there's a translation for it; else English).
    void set (const juce::String& code);
    // The language for a computer set to `systemLanguage` ("nl-NL", "pt_BR"...), or "en".
    juce::String bestFor (const juce::String& systemLanguage);

    // For tests: a language file's text, to load in place of the bundled ones.
    void setFromTextForTesting (const juce::String& fileText);
}

#define TR(...) Tr::text (__VA_ARGS__)
