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
    const bool own = segs == p.songSegments();
    const auto plain = own ? p.songPlainSegments() : std::vector<bool>();   // 2.4.6
    const auto ends = own ? p.songBlockEnds() : std::vector<bool>();
    const bool inSong = segs.size() > 1;
    for (auto& id : segs)
    {
        const auto* r = p.findRiff (id);
        if (r == nullptr) continue;
        if (r->bpm != lastBpm) { seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, r->bpm))), tick); lastBpm = r->bpm; }
        if (r->beatsPerBar != lastBeats || r->beatUnit != lastUnit)
        { seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (r->beatsPerBar, r->beatUnit), tick); lastBeats = r->beatsPerBar; lastUnit = r->beatUnit; }
        if (id != prevRiff) seq.addEvent (juce::MidiMessage::textMetaEvent (6, r->name), tick);   // a marker where each riff starts
        auto d = r->drums;
        d.beatUnit = r->beatUnit;   // (2.4.6: x/8 swing and fills)
        const int res = juce::jmax (1, d.res);
        const int steps = r->beatsPerBar * res;
        const double beatTicks = ticksPerQuarter * 4.0 / r->beatUnit, stepTicks = beatTicks / res;
        // as the engine plays it (Engine.cpp, SongRenderer): the pattern loops through the riff
        if (d.enabled && d.stepsPerBar() == steps && d.length() > 0)
        {
            const int total = steps * r->bars;
            for (int k = 0; k < total; ++k)
            {
                const int i = k % steps;
                const double onGrid = tick + k * stepTicks + drumSwing (d, i, stepTicks);
                for (int lane = 0; lane < Lane::count; ++lane)
                {
                    const auto hit = riffStep (d, r->bars, lane, k, pass, (id != prevRiff || (inSong && d.songFills && newBlockAt (ends, pass))) && crashAllowedAt (plain, pass),
                                              inSong && songFillAt (segs, plain, pass, ends));   // (as the engine plays it)
                    if (! hit.value) continue;
                    // HUMANIZE (2.4.6): off the grid as it plays (seconds to ticks at the riff's tempo, in quarters)
                    const double at = juce::jmax (0.0, onGrid + humanTiming (d, lane, k, pass) * r->bpm / 60.0 * ticksPerQuarter
                                                       + d.feelAt (lane, k) * stepTicks);   // and FEEL
                    const float vel = hit.velocity;
                    const float barPos = (float) i / (float) steps;
                    const int note = m.noteFor (lane, barPos, lane == Lane::crash ? (juce::uint32) crashes++ : 0u);
                    if (note < 0 || note > 127) continue;
                    const auto velocity = (juce::uint8) juce::jlimit (1, 127, (int) std::lround (24.0f + vel * 96.0f));
                    // 2.4.6: the open hat's openness on the hat controller, where the map has one
                    if (m.hatCC >= 0 && Lane::family (lane) == Lane::chh) seq.addEvent (juce::MidiMessage::controllerEvent (channel, m.hatCC, m.hatClosedValue), at);
                    if (m.hatCC >= 0 && lane == Lane::ohh)
                    {
                        const float shut = hit.art == Art::half ? 0.5f : hit.art == Art::crack ? 0.8f : 0.0f;
                        seq.addEvent (juce::MidiMessage::controllerEvent (channel, m.hatCC, juce::roundToInt ((float) m.hatOpenValue + ((float) m.hatClosedValue - (float) m.hatOpenValue) * shut)), at);
                    }
                    seq.addEvent (juce::MidiMessage::noteOn (channel, note, velocity), at);
                    seq.addEvent (juce::MidiMessage::noteOff (channel, note), at + stepTicks / 2);
                    // a choked cymbal: grabbed on the next step (polyphonic aftertouch, as Toontrack, Addictive Drums and others read it)
                    if (hit.art == Art::choke) seq.addEvent (juce::MidiMessage::aftertouchChange (channel, note, 127), tick + (k + 1) * stepTicks + drumSwing (d, (i + 1) % steps, stepTicks));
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
