// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "ToneLibrary.h"
#include <ToneData.h>

static const char* kIndex = "tones.json";

juce::var ToneInfo::toVar() const
{
    auto* o = new juce::DynamicObject();
    auto set = [o] (const char* k, const juce::String& v) { if (v.isNotEmpty()) o->setProperty (k, v); };
    set ("id", id); set ("type", type); set ("name", name); set ("file", file); set ("source", source);
    set ("creator", creator); set ("license", license); set ("gear", gear); set ("url", url); set ("image", image);
    set ("arch", arch); set ("size", size); set ("t3kTone", t3kTone); set ("t3kModel", t3kModel);
    if (! genres.isEmpty())
    {
        juce::Array<juce::var> g;
        for (auto& x : genres) g.add (x);
        o->setProperty ("genres", g);
    }
    return o;
}

ToneInfo ToneInfo::fromVar (const juce::var& v)
{
    ToneInfo t;
    auto get = [&v] (const char* k) { return v.getProperty (k, {}).toString(); };
    t.id = get ("id"); t.type = get ("type"); t.name = get ("name"); t.file = get ("file");
    t.source = v.hasProperty ("source") ? get ("source") : juce::String ("user");
    t.creator = get ("creator"); t.license = get ("license"); t.gear = get ("gear"); t.url = get ("url"); t.image = get ("image");
    t.arch = get ("arch"); t.size = get ("size"); t.t3kTone = get ("t3kTone"); t.t3kModel = get ("t3kModel");
    if (auto* a = v["genres"].getArray()) for (auto& g : *a) t.genres.add (g.toString().toLowerCase());
    return t;
}

ToneLibrary& ToneLibrary::get() { static ToneLibrary lib; return lib; }

juce::String ToneLibrary::typeForFile (const juce::File& f)
{
    const auto ext = f.getFileExtension().toLowerCase();
    if (ext == ".nam") return "nam";
    if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac") return "ir";
    return {};
}

juce::String ToneLibrary::idForData (const void* data, size_t size)
{
    return "t" + juce::SHA256 (data, size).toHexString().substring (0, 16);
}

void ToneLibrary::setRoot (const juce::File& folder)
{
    {
        const juce::ScopedLock sl (lock);
        root = folder;
        tones.clear();
    }
    if (folder == juce::File()) { sendChangeMessage(); return; }
    folder.createDirectory();
    load();
    // the built-in example capture (MIT, from NeuralAmpModelerCore)
    juce::MemoryBlock ex (ToneData::NAM_Example_A2_nam, (size_t) ToneData::NAM_Example_A2_namSize);
    if (! find (idForData (ex.getData(), ex.getSize())).has_value())
    {
        ToneInfo meta;
        meta.name = "NAM Example (A2)";
        meta.source = "example";
        meta.creator = "Steven Atkinson";
        meta.license = "MIT";
        meta.gear = "amp";
        meta.url = "https://github.com/sdatkinson/NeuralAmpModelerCore";
        meta.arch = "A2";
        juce::String err;
        addPrepared (ex, "NAM Example A2.nam", meta, err);
    }
    sendChangeMessage();
}

juce::File ToneLibrary::getRoot() const { const juce::ScopedLock sl (lock); return root; }

void ToneLibrary::load()
{
    const juce::ScopedLock sl (lock);
    tones.clear();
    auto v = juce::JSON::parse (root.getChildFile (kIndex).loadFileAsString());
    if (auto* a = v["tones"].getArray())
        for (auto& t : *a)
        {
            auto info = ToneInfo::fromVar (t);
            if (info.id.isNotEmpty() && root.getChildFile (info.file).existsAsFile()) tones.push_back (info);
        }
    // files dropped into the folder by hand
    for (auto& f : root.findChildFiles (juce::File::findFiles, true))
    {
        const auto type = typeForFile (f);
        if (type.isEmpty()) continue;
        const auto rel = f.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        if (std::any_of (tones.begin(), tones.end(), [&rel] (const ToneInfo& t) { return t.file == rel; })) continue;
        juce::MemoryBlock mb;
        if (! f.loadFileAsData (mb)) continue;
        ToneInfo t; t.id = idForData (mb.getData(), mb.getSize()); t.type = type; t.name = f.getFileNameWithoutExtension(); t.file = rel;
        if (std::none_of (tones.begin(), tones.end(), [&t] (const ToneInfo& x) { return x.id == t.id; })) tones.push_back (t);
    }
}

void ToneLibrary::save() const
{
    juce::Array<juce::var> a;
    for (auto& t : tones) a.add (t.toVar());
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("tones", a);
    root.getChildFile (kIndex).replaceWithText (juce::JSON::toString (juce::var (o)));
}

std::vector<ToneInfo> ToneLibrary::list (const juce::String& type) const
{
    const juce::ScopedLock sl (lock);
    std::vector<ToneInfo> out;
    for (auto& t : tones) if (type.isEmpty() || t.type == type) out.push_back (t);
    std::sort (out.begin(), out.end(), [] (const ToneInfo& a, const ToneInfo& b) { return a.name.compareNatural (b.name) < 0; });
    return out;
}

std::optional<ToneInfo> ToneLibrary::find (const juce::String& id) const
{
    const juce::ScopedLock sl (lock);
    for (auto& t : tones) if (t.id == id) return t;
    return std::nullopt;
}

juce::File ToneLibrary::fileFor (const juce::String& id) const
{
    const juce::ScopedLock sl (lock);
    for (auto& t : tones) if (t.id == id) return root.getChildFile (t.file);
    return {};
}

juce::String ToneLibrary::addPrepared (const juce::MemoryBlock& data, const juce::String& fileName, ToneInfo meta, juce::String& error)
{
    const auto type = typeForFile (juce::File::getCurrentWorkingDirectory().getChildFile (fileName));
    if (type.isEmpty()) { error = "RiffForge plays .nam captures and .wav impulse responses."; return {}; }
    if (data.getSize() < 16) { error = fileName + " is empty."; return {}; }
    const auto id = idForData (data.getData(), data.getSize());
    {
        const juce::ScopedLock sl (lock);
        if (root == juce::File()) { error = "The tone library isn't set up."; return {}; }
        for (auto& t : tones) if (t.id == id) return id;          // already here
        const auto folder = root.getChildFile (type == "nam" ? "NAM" : "IR");
        folder.createDirectory();
        auto dest = folder.getChildFile (juce::File::createLegalFileName (fileName));
        if (dest.exists()) dest = dest.getNonexistentSibling();
        if (! dest.replaceWithData (data.getData(), data.getSize())) { error = "Couldn't save " + fileName + ". Is the disk full?"; return {}; }
        meta.id = id;
        meta.type = type;
        meta.file = dest.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        if (meta.name.isEmpty()) meta.name = juce::File::createLegalFileName (fileName).upToLastOccurrenceOf (".", false, false);
        tones.push_back (meta);
        save();
    }
    sendChangeMessage();
    return id;
}

juce::String ToneLibrary::importFile (const juce::File& src, juce::String& error, ToneInfo meta)
{
    juce::MemoryBlock mb;
    if (! src.loadFileAsData (mb)) { error = "Couldn't read " + src.getFileName(); return {}; }
    if (meta.name.isEmpty()) meta.name = src.getFileNameWithoutExtension();
    return addPrepared (mb, src.getFileName(), meta, error);
}

juce::String ToneLibrary::addData (const juce::MemoryBlock& data, const juce::String& fileName, ToneInfo meta, juce::String& error)
{
    return addPrepared (data, fileName, meta, error);
}

bool ToneLibrary::remove (const juce::String& id, juce::String& error)
{
    {
        const juce::ScopedLock sl (lock);
        auto it = std::find_if (tones.begin(), tones.end(), [&id] (const ToneInfo& t) { return t.id == id; });
        if (it == tones.end()) return false;
        const auto f = root.getChildFile (it->file);
        if (f.existsAsFile() && ! f.deleteFile()) { error = "Couldn't delete " + f.getFullPathName(); return false; }
        tones.erase (it);
        save();
    }
    sendChangeMessage();
    return true;
}

bool ToneLibrary::rename (const juce::String& id, const juce::String& newName)
{
    {
        const juce::ScopedLock sl (lock);
        auto it = std::find_if (tones.begin(), tones.end(), [&id] (const ToneInfo& t) { return t.id == id; });
        if (it == tones.end() || newName.trim().isEmpty()) return false;
        it->name = newName.trim();
        save();
    }
    sendChangeMessage();
    return true;
}
