// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Bass.h"
#include "KitLibrary.h"
#include "BassData.h"
#include <sfizz.hpp>
#include <mutex>

// ------------------------------------------------------------------ the basses
namespace Basses
{
    const juce::String& defaultBass() { static const juce::String s = "Growlybass Lite"; return s; }

    const BassInstrument& builtIn()
    {
        static const BassInstrument b = []
        {
            BassInstrument i;
            i.id = defaultBass();
            i.description = "Squier Jazz bass, played with fingers: every note, four velocity layers";
            i.credit = "Karoryfer Samples (Growlybass); trimmed for RiffForge";
            i.licence = "CC0 1.0"; i.licenceUrl = "https://creativecommons.org/publicdomain/zero/1.0/";
            i.homepage = "https://github.com/sfzinstruments/karoryfer.growlybass";
            i.sfzName = "Growlybass Lite.sfz";
            i.keyOffset = 12; i.lowest = 25;   // its low E string was also sampled tuned down to C#
            i.trim = 1.9f;                     // about 1.5 dB under the drums, as in a rock mix
            i.builtIn = true;
            return i;
        }();
        return b;
    }

    std::vector<const BassInstrument*> all()
    {
        std::vector<const BassInstrument*> v { &builtIn() };
        for (auto& b : KitLibrary::basses()) v.push_back (&b.bass);
        return v;
    }

    const BassInstrument* find (const juce::String& id)
    {
        for (auto* b : all()) if (b->id == id) return b;
        return nullptr;
    }

    static juce::File testFolder;
    void setFolderForTesting (const juce::File& f) { testFolder = f; }

    juce::File builtInFile (juce::String& error)
    {
        static std::mutex lock;
        const std::lock_guard<std::mutex> l (lock);
        const auto dir = testFolder != juce::File() ? testFolder
                       : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("RiffForge").getChildFile ("Basses").getChildFile ("Growlybass Lite");
        // what's built into this version (so an update with new samples writes them out again)
        juce::int64 total = 0;
        for (int i = 0; i < BassData::namedResourceListSize; ++i)
        {
            int size = 0;
            BassData::getNamedResource (BassData::namedResourceList[i], size);
            total += size;
        }
        const auto stamp = dir.getChildFile (".built-in");
        const auto sfz = dir.getChildFile (builtIn().sfzName);
        if (sfz.existsAsFile() && stamp.loadFileAsString().trim() == juce::String (total)) return sfz;
        dir.deleteRecursively();
        if (! dir.getChildFile ("samples").createDirectory()) { error = "Couldn't write the bass to " + dir.getFullPathName(); return {}; }
        for (int i = 0; i < BassData::namedResourceListSize; ++i)
        {
            int size = 0;
            const auto* data = BassData::getNamedResource (BassData::namedResourceList[i], size);
            const juce::String name = BassData::originalFilenames[i];
            const auto f = name.endsWithIgnoreCase (".flac") ? dir.getChildFile ("samples").getChildFile (name) : dir.getChildFile (name);
            if (! f.replaceWithData (data, (size_t) size)) { error = "Couldn't write the bass to " + dir.getFullPathName(); return {}; }
        }
        stamp.replaceWithText (juce::String (total));
        return sfz;
    }
}

// ------------------------------------------------------------------ player
BassPlayer::BassPlayer() : synth (std::make_unique<sfz::Sfizz>())
{
    synth->setNumVoices (32);           // one note at a time, plus release noises and tails
    synth->setPreloadSize (16384);
    prepare (48000.0, 512);
}

BassPlayer::~BassPlayer() = default;

bool BassPlayer::load (const juce::File& sfz, const BassInstrument& b, juce::String& error)
{
    loaded = false;
    inst = b;
    id = b.id;
    if (! sfz.existsAsFile()) { error = "The bass's file is missing: " + sfz.getFullPathName(); return false; }
    if (! synth->loadSfzFile (sfz.getFullPathName().toStdString()) || synth->getNumRegions() == 0)
    {
        error = "This bass couldn't be read. Try deleting it and downloading it again.";
        return false;
    }
    loaded = true;
    return true;
}

void BassPlayer::prepare (double sampleRate, int block)
{
    maxBlock = juce::jmax (32, block);
    rate = sampleRate;
    synth->setSampleRate ((float) sampleRate);
    synth->setSamplesPerBlock (maxBlock);
    bufL.assign ((size_t) maxBlock, 0.0f);
    bufR.assign ((size_t) maxBlock, 0.0f);
}

void BassPlayer::setOffline (bool offline)
{
    if (offline) synth->enableFreeWheeling(); else synth->disableFreeWheeling();
}

int BassPlayer::numRegions() const { return synth->getNumRegions(); }
int BassPlayer::numActiveVoices() const { return synth->getNumActiveVoices(); }

void BassPlayer::noteOn (int pitch, int velocity)
{
    if (! loaded) return;
    const int note = pitch + inst.keyOffset;
    if (note < 0 || note > 127) return;
    synth->noteOn (0, note, juce::jlimit (1, 127, velocity));
}

void BassPlayer::noteOff (int pitch)
{
    if (! loaded) return;
    const int note = pitch + inst.keyOffset;
    if (note < 0 || note > 127) return;
    synth->noteOff (0, note, 64);
}

void BassPlayer::render (float* L, float* R, int n, float gain)
{
    if (! loaded) return;
    gain *= inst.trim;
    int done = 0;
    while (done < n)
    {
        const int chunk = juce::jmin (maxBlock, n - done);
        std::fill (bufL.begin(), bufL.begin() + chunk, 0.0f);
        std::fill (bufR.begin(), bufR.begin() + chunk, 0.0f);
        float* outs[2] = { bufL.data(), bufR.data() };
        synth->renderBlock (outs, (size_t) chunk, 1);
        juce::FloatVectorOperations::addWithMultiply (L + done, bufL.data(), gain, chunk);
        juce::FloatVectorOperations::addWithMultiply (R + done, bufR.data(), gain, chunk);
        done += chunk;
    }
}

void BassPlayer::silence() { synth->allSoundOff(); }
