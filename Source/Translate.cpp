// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Translate.h"
#include "TranslationData.h"

namespace Tr
{
namespace
{
    juce::String& currentCode() { static juce::String c ("en"); return c; }

    // the bundled language files (Resources/Translations/<code>.txt; _template.txt isn't a language)
    struct Bundled { juce::String code, name, text; };
    const std::vector<Bundled>& bundled()
    {
        static const std::vector<Bundled> list = []
        {
            std::vector<Bundled> out;
            for (int i = 0; i < TranslationData::namedResourceListSize; ++i)
            {
                const juce::String file (TranslationData::originalFilenames[i]);
                if (! file.endsWithIgnoreCase (".txt") || file.startsWithChar ('_')) continue;
                int size = 0;
                const char* data = TranslationData::getNamedResource (TranslationData::namedResourceList[i], size);
                if (data == nullptr) continue;
                const auto text = juce::String::fromUTF8 (data, size);
                juce::LocalisedStrings ls (text, false);
                out.push_back ({ file.upToLastOccurrenceOf (".", false, false), ls.getLanguageName(), text });
            }
            std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
            return out;
        }();
        return list;
    }
}

juce::String text (const char* english) { return juce::translate (juce::String::fromUTF8 (english)); }
juce::String text (const juce::String& english) { return juce::translate (english); }

std::vector<Language> available()
{
    std::vector<Language> out { { "en", "English" } };
    for (auto& b : bundled()) out.push_back ({ b.code, b.name });
    return out;
}

juce::String current() { return currentCode(); }

juce::String bestFor (const juce::String& systemLanguage)
{
    const auto lang = systemLanguage.toLowerCase().replaceCharacter ('_', '-');
    const auto base = lang.upToFirstOccurrenceOf ("-", false, false);
    for (auto& b : bundled()) if (b.code.toLowerCase() == lang) return b.code;           // "pt-br"
    for (auto& b : bundled()) if (b.code.toLowerCase() == base) return b.code;           // "nl"
    for (auto& b : bundled()) if (b.code.toLowerCase().startsWith (base + "-")) return b.code;   // "pt" -> "pt-br"
    return "en";
}

void set (const juce::String& code)
{
    auto want = code.isEmpty() ? bestFor (juce::SystemStats::getUserLanguage() + "-" + juce::SystemStats::getUserRegion()) : code;
    for (auto& b : bundled())
        if (b.code == want)
        {
            juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (b.text, false));
            currentCode() = b.code;
            return;
        }
    juce::LocalisedStrings::setCurrentMappings (nullptr);   // English
    currentCode() = "en";
}

void setFromTextForTesting (const juce::String& fileText)
{
    juce::LocalisedStrings::setCurrentMappings (fileText.isEmpty() ? nullptr : new juce::LocalisedStrings (fileText, false));
    currentCode() = fileText.isEmpty() ? "en" : "test";
}
}
