// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SfzKit.h"
#include "Project.h"
#include <sfizz.hpp>

SfzKitPlayer::SfzKitPlayer() : synth (std::make_unique<sfz::Sfizz>())
{
    synth->setNumVoices (256);          // multi-mic kits start a dozen or more voices per hit
    synth->setPreloadSize (8192);
    prepare (48000.0, 512);
}

SfzKitPlayer::~SfzKitPlayer() = default;

bool SfzKitPlayer::load (const juce::File& sfzFile, const KitLaneMap& m, juce::String& error)
{
    map = m;
    loaded = false;
    if (! sfzFile.existsAsFile()) { error = "The kit file is missing: " + sfzFile.getFullPathName(); return false; }
    if (! synth->loadSfzFile (sfzFile.getFullPathName().toStdString()) || synth->getNumRegions() == 0)
    {
        error = "This kit couldn't be read. Try deleting it and downloading it again.";
        return false;
    }
    loaded = true;
    return true;
}

void SfzKitPlayer::prepare (double sampleRate, int block)
{
    maxBlock = juce::jmax (32, block);
    rate = sampleRate;
    synth->setSampleRate ((float) sampleRate);
    synth->setSamplesPerBlock (maxBlock);
    bufL.assign ((size_t) maxBlock, 0.0f);
    bufR.assign ((size_t) maxBlock, 0.0f);
}

void SfzKitPlayer::setOffline (bool offline)
{
    if (offline) synth->enableFreeWheeling(); else synth->disableFreeWheeling();
}

int SfzKitPlayer::numRegions() const { return synth->getNumRegions(); }
int SfzKitPlayer::numActiveVoices() const { return synth->getNumActiveVoices(); }

void SfzKitPlayer::trigger (int lane, int vel, float barPos, juce::uint32 hit)
{
    if (! loaded) return;
    int note = -1;
    switch (lane)
    {
        case Lane::kick:  note = map.kick; break;
        case Lane::snare: note = map.snare; break;
        case Lane::chh:
            if (map.hatCC >= 0) synth->cc (0, map.hatCC, map.hatClosedValue);
            note = map.hatClosed; break;
        case Lane::ohh:
            if (map.hatCC >= 0) synth->cc (0, map.hatCC, map.hatOpenValue);
            note = map.hatOpen; break;
        case Lane::ride:  note = map.ride; break;
        case Lane::crash: note = (hit & 1) ? map.crash2 : map.crash1; break;
        case Lane::tom:   note = barPos < 0.5f ? map.tomHigh : barPos < 0.9f ? map.tomMid : map.tomFloor; break;
        default: break;
    }
    if (note < 0) return;
    // No note-off: drum hits ring out on their own (and some kits' cymbals aren't one-shots,
    // so a note-off would cut them short).
    synth->noteOn (0, note, juce::jlimit (1, 127, vel));
}

void SfzKitPlayer::render (float* L, float* R, int n, float gain)
{
    if (! loaded) return;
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

void SfzKitPlayer::silence() { synth->allSoundOff(); }
