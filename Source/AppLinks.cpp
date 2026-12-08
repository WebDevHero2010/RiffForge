// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "AppLinks.h"

namespace AppLinks
{
juce::String findLink (const juce::String& commandLine)
{
    for (auto arg : juce::StringArray::fromTokens (commandLine, true))
    {
        arg = arg.unquoted().trim();
        if (arg.startsWithIgnoreCase (juce::String (scheme) + "://")) return arg;
    }
    // macOS hands over the bare URL; some launchers don't quote it
    const auto at = commandLine.indexOfIgnoreCase (juce::String (scheme) + "://");
    if (at >= 0) return commandLine.substring (at).upToFirstOccurrenceOf (" ", false, false).unquoted();
    return {};
}

void postToInbox (const juce::File& inbox, const juce::String& link)
{
    inbox.getParentDirectory().createDirectory();
    inbox.appendText (link.trim() + "\n");
}

juce::StringArray takeFromInbox (const juce::File& inbox)
{
    if (! inbox.existsAsFile()) return {};
    auto lines = juce::StringArray::fromLines (inbox.loadFileAsString());
    inbox.deleteFile();
    lines.trim();
    lines.removeEmptyStrings();
    return lines;
}

void registerScheme()
{
   #if JUCE_WINDOWS
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    const juce::String key = "HKEY_CURRENT_USER\\Software\\Classes\\riffforge\\";
    const auto command = "\"" + exe + "\" \"%1\"";
    if (juce::WindowsRegistry::getValue (key + "shell\\open\\command\\") == command) return;
    juce::WindowsRegistry::setValue (key, "URL:RiffForge");
    juce::WindowsRegistry::setValue (key + "URL Protocol", "");
    juce::WindowsRegistry::setValue (key + "DefaultIcon\\", "\"" + exe + "\",0");
    juce::WindowsRegistry::setValue (key + "shell\\open\\command\\", command);
   #elif JUCE_LINUX || JUCE_BSD
    // AppImages run from a temporary mount: point at the AppImage itself.
    auto exe = juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {});
    if (exe.isEmpty()) exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    auto dataHome = juce::SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    const auto apps = (dataHome.isNotEmpty() ? juce::File (dataHome) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share"))
                          .getChildFile ("applications");
    const auto desktop = apps.getChildFile ("riffforge-links.desktop");
    juce::String text;
    text << "[Desktop Entry]\nType=Application\nName=RiffForge\nComment=Opens riffforge:// links (TONE3000 sign-in)\n"
         << "Exec=\"" << exe.replace ("\"", "\\\"") << "\" %u\n"
         << "Terminal=false\nNoDisplay=true\nMimeType=x-scheme-handler/riffforge;\n";
    if (desktop.existsAsFile() && desktop.loadFileAsString() == text) return;
    apps.createDirectory();
    if (! desktop.replaceWithText (text)) return;
    juce::ChildProcess p;
    if (p.start (juce::StringArray { "xdg-mime", "default", "riffforge-links.desktop", "x-scheme-handler/riffforge" }, 0)) p.waitForProcessToFinish (3000);
    juce::ChildProcess u;
    if (u.start (juce::StringArray { "update-desktop-database", apps.getFullPathName() }, 0)) u.waitForProcessToFinish (3000);
   #else
    // macOS: CFBundleURLTypes in Info.plist (see CMakeLists.txt)
   #endif
}
}
