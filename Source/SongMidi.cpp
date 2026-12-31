// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SongMidi.h"
#include "Drums.h"

namespace SongMidi
{
juce::MidiFile drums (const Project& p, const std::vector<juce::String>& segs, Mapping mapping)
{
    const KitLaneMap m = mapping == Mapping::drumPlugin ? p.drumNotes : KitLaneMap();
    const int channel = mapping == Mapping::drumPlugin ? juce::jlimit (1, 16, p.drumMidiChannel) : 10;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "Drums"), 0);   // track name
    double tick = 0;                 // where this riff starts (a beat is the bottom number's note: a quarter in x/4, an eighth in x/8)
    double lastBpm = -1;
    int lastBeats = -1, lastUnit = -1, crashes = 0;
    juce::String prevRiff;
    int pass = 0;   // as the engine counts them (Transport::segIndex), so VARIATION plays the same
    for (auto& id : segs)
    {
        const auto* r = p.findRiff (id);
        if (r == nullptr) continue;
        if (r->bpm != lastBpm) { seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, r->bpm))), tick); lastBpm = r->bpm; }
        if (r->beatsPerBar != lastBeats || r->beatUnit != lastUnit)
        { seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (r->beatsPerBar, r->beatUnit), tick); lastBeats = r->beatsPerBar; lastUnit = r->beatUnit; }
        if (id != prevRiff) seq.addEvent (juce::MidiMessage::textMetaEvent (6, r->name), tick);   // a marker where each riff starts
        const int steps = r->beatsPerBar * 4;
        const double beatTicks = ticksPerQuarter * 4.0 / r->beatUnit, stepTicks = beatTicks / 4.0;
        const auto& d = r->drums;
        // as the engine plays it (Engine.cpp, SongRenderer): the pattern loops through the riff
        if (d.enabled && d.stepsPerBar() == steps && d.length() > 0)
        {
            const int total = steps * r->bars;
            for (int k = 0; k < total; ++k)
            {
                const int i = k % steps;
                const double at = tick + k * stepTicks + swingOffset (i, stepTicks, d.swing, d.unit);
                for (int lane = 0; lane < Lane::count; ++lane)
                {
                    const auto hit = riffStep (d, r->bars, lane, k, pass, id != prevRiff);
                    if (! hit.value) continue;
                    const float vel = hit.velocity;
                    const float barPos = (float) i / (float) steps;
                    int note = -1;
                    switch (lane)
                    {
                        case Lane::kick:  note = m.kick; break;
                        case Lane::snare: note = m.snare; break;
                        case Lane::chh:   note = m.hatClosed; break;
                        case Lane::ohh:   note = m.hatOpen; break;
                        case Lane::ride:  note = m.ride; break;
                        case Lane::crash: note = (crashes++ & 1) ? m.crash2 : m.crash1; break;
                        case Lane::tom:   note = barPos < 0.5f ? m.tomHigh : barPos < 0.9f ? m.tomMid : m.tomFloor; break;
                        default: break;
                    }
                    if (note < 0 || note > 127) continue;
                    const auto velocity = (juce::uint8) juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f));
                    seq.addEvent (juce::MidiMessage::noteOn (channel, note, velocity), at);
                    seq.addEvent (juce::MidiMessage::noteOff (channel, note), at + stepTicks / 2);
                }
            }
        }
        tick += (double) r->bars * r->beatsPerBar * beatTicks;
        prevRiff = id;
        ++pass;
    }
    seq.addEvent (juce::MidiMessage::endOfTrack(), tick);
    seq.sort();
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ticksPerQuarter);
    mf.addTrack (seq);
    return mf;
}

bool write (const juce::MidiFile& mf, const juce::File& f, juce::String& error)
{
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (! out.openedOk() || ! mf.writeTo (out)) { error = "Couldn't write " + f.getFullPathName(); return false; }
    return true;
}
}
