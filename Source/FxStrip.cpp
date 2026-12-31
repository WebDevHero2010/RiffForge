// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "FxStrip.h"
#include "FxProcessor.h"

// =============================================================================== the settings
juce::String FxStrip::slotName (const juce::String& id)
{
    if (id == "filter") return "Filter";
    if (id == "drive")  return "Drive";
    if (id == "eq")     return "EQ";
    if (id == "comp")   return "Compressor";
    if (id == "mod")    return "Modulation";
    if (id == "delay")  return "Delay";
    if (id == "reverb") return "Reverb";
    return id;
}

bool FxStrip::isOn (const juce::String& s) const
{
    if (s == "filter") return filter.on;
    if (s == "drive")  return drive.on;
    if (s == "eq")     return eq.on;
    if (s == "comp")   return comp.on;
    if (s == "mod")    return mod.on;
    if (s == "delay")  return delay.on;
    if (s == "reverb") return reverb.on;
    return false;
}

void FxStrip::setOn (const juce::String& s, bool on)
{
    if (s == "filter") filter.on = on;
    else if (s == "drive")  drive.on = on;
    else if (s == "eq")     eq.on = on;
    else if (s == "comp")   comp.on = on;
    else if (s == "mod")    mod.on = on;
    else if (s == "delay")  delay.on = on;
    else if (s == "reverb") reverb.on = on;
}

juce::String FxStrip::summary() const
{
    juce::StringArray on;
    for (auto& id : slotIds()) if (isOn (id)) on.add (slotName (id));
    return on.joinIntoString (", ");
}

float FxStrip::delayMs (const Delay& d, double bpm)
{
    if (d.sync == "off" || bpm <= 0) return juce::jlimit (20.0f, 2000.0f, d.time);
    const double q = 60000.0 / bpm;   // a quarter note
    double ms = q;
    if (d.sync == "1/8")       ms = q / 2;
    else if (d.sync == "1/8d") ms = q * 0.75;
    else if (d.sync == "1/16") ms = q / 4;
    else if (d.sync == "1/4t") ms = q * 2.0 / 3.0;
    else if (d.sync == "1/8t") ms = q / 3.0;    // (2.4.5: three to a beat)
    else if (d.sync == "1/16t") ms = q / 6.0;
    return (float) juce::jlimit (20.0, 2000.0, ms);
}

float FxStrip::tapMs (const Delay& d, int tap, double bpm)
{
    const auto& t = d.taps[(size_t) juce::jlimit (0, 3, tap)];
    if (d.sync == "off" || bpm <= 0) return juce::jlimit (20.0f, 2000.0f, t.time);
    Delay one; one.sync = d.sync;
    return juce::jlimit (20.0f, 2000.0f, delayMs (one, bpm) * (float) juce::jlimit (1, 16, t.steps));
}

float FxStrip::modHz (const Mod& m, double bpm)
{
    if (m.sync == "off" || bpm <= 0) return juce::jlimit (0.05f, 10.0f, m.rate);
    const double beats = m.sync == "2/1" ? 8 : m.sync == "1/1" ? 4 : m.sync == "1/2" ? 2 : m.sync == "1/8" ? 0.5 : m.sync == "1/16" ? 0.25
                       : m.sync == "1/4t" ? 2.0 / 3.0 : m.sync == "1/8t" ? 1.0 / 3.0 : m.sync == "1/16t" ? 1.0 / 6.0 : 1;   // quarter notes a sweep
    return (float) juce::jlimit (0.01, 20.0, bpm / 60.0 / beats);
}

namespace
{
    float num (const juce::var& o, const char* key, float def, float lo, float hi)
    {
        const auto v = o.getProperty (key, juce::var());
        if (v.isVoid() || ! (v.isDouble() || v.isInt() || v.isInt64())) return def;
        const float f = (float) (double) v;
        return std::isfinite (f) ? juce::jlimit (lo, hi, f) : def;
    }
    juce::String pick (const juce::var& o, const char* key, const juce::String& def, const juce::StringArray& allowed)
    {
        const auto s = o.getProperty (key, def).toString();
        return allowed.contains (s) ? s : def;
    }
    bool flag (const juce::var& o, const char* key, bool def) { return (bool) o.getProperty (key, def); }
}

juce::var FxStrip::toVar() const
{
    const FxStrip def;
    auto* o = new juce::DynamicObject();
    auto slot = [&] (const char* key, std::function<void (juce::DynamicObject&)> fill)
    {
        auto* s = new juce::DynamicObject();
        fill (*s);
        o->setProperty (key, juce::var (s));
    };
    if (! (filter == def.filter)) slot ("filter", [&] (auto& s) { s.setProperty ("on", filter.on); s.setProperty ("type", filter.type); s.setProperty ("cutoff", filter.cutoff); s.setProperty ("resonance", filter.resonance); s.setProperty ("mode", filter.mode); s.setProperty ("sensitivity", filter.sensitivity);
                                                               s.setProperty ("numSteps", filter.numSteps); s.setProperty ("stepLength", filter.stepLength);
                                                               juce::Array<juce::var> st; for (auto v : filter.steps) st.add (v); s.setProperty ("steps", st); });
    if (! (drive == def.drive))   slot ("drive",  [&] (auto& s) { s.setProperty ("on", drive.on); s.setProperty ("type", drive.type); s.setProperty ("amount", drive.amount); s.setProperty ("tone", drive.tone); s.setProperty ("mix", drive.mix);
                                                               s.setProperty ("lowX", drive.lowX); s.setProperty ("highX", drive.highX); s.setProperty ("editBand", drive.editBand);
                                                               juce::Array<juce::var> bs;
                                                               for (auto& b : drive.bands)
                                                               {
                                                                   auto* o2 = new juce::DynamicObject();
                                                                   o2->setProperty ("level", b.level); o2->setProperty ("comp", b.comp); o2->setProperty ("drive", b.drive); o2->setProperty ("shape", b.shape);
                                                                   bs.add (juce::var (o2));
                                                               }
                                                               s.setProperty ("bands", bs); });
    if (! (eq == def.eq))         slot ("eq",     [&] (auto& s) { s.setProperty ("on", eq.on); s.setProperty ("low", eq.low); s.setProperty ("mid", eq.mid); s.setProperty ("midFreq", eq.midFreq); s.setProperty ("high", eq.high);
                                                       s.setProperty ("lowFreq", eq.lowFreq); s.setProperty ("highFreq", eq.highFreq); s.setProperty ("lowCut", eq.lowCut); s.setProperty ("highCut", eq.highCut); });
    if (! (comp == def.comp))     slot ("comp",   [&] (auto& s) { s.setProperty ("on", comp.on); s.setProperty ("threshold", comp.threshold); s.setProperty ("ratio", comp.ratio); s.setProperty ("attack", comp.attack); s.setProperty ("release", comp.release); s.setProperty ("makeup", comp.makeup); });
    if (! (mod == def.mod))       slot ("mod",    [&] (auto& s) { s.setProperty ("on", mod.on); s.setProperty ("type", mod.type); s.setProperty ("shape", mod.shape); s.setProperty ("sync", mod.sync); s.setProperty ("rate", mod.rate); s.setProperty ("depth", mod.depth); s.setProperty ("mix", mod.mix); });
    if (! (delay == def.delay))   slot ("delay",  [&] (auto& s) { s.setProperty ("on", delay.on); s.setProperty ("time", delay.time); s.setProperty ("sync", delay.sync); s.setProperty ("feedback", delay.feedback); s.setProperty ("mix", delay.mix); s.setProperty ("pingPong", delay.pingPong);
                                                               s.setProperty ("mode", delay.mode); s.setProperty ("damping", delay.damping);
                                                               juce::Array<juce::var> ts;
                                                               for (auto& t : delay.taps)
                                                               {
                                                                   auto* o2 = new juce::DynamicObject();
                                                                   o2->setProperty ("level", t.level); o2->setProperty ("time", t.time); o2->setProperty ("steps", t.steps);
                                                                   ts.add (juce::var (o2));
                                                               }
                                                               s.setProperty ("taps", ts); });
    if (! (reverb == def.reverb)) slot ("reverb", [&] (auto& s) { s.setProperty ("on", reverb.on); s.setProperty ("type", reverb.type); s.setProperty ("size", reverb.size); s.setProperty ("damping", reverb.damping); s.setProperty ("mix", reverb.mix); s.setProperty ("legacyDry", reverb.legacyDry); });
    return juce::var (o);
}

FxStrip FxStrip::fromVar (const juce::var& v)
{
    FxStrip f;
    if (! v.isObject()) return f;
    if (auto s = v["filter"]; s.isObject())
    {
        f.filter.on = flag (s, "on", false);
        f.filter.type = pick (s, "type", "low", { "low", "high", "band" });
        f.filter.cutoff = num (s, "cutoff", 4000, 40, 18000);
        f.filter.resonance = num (s, "resonance", 1, 0, 10);
        f.filter.sensitivity = num (s, "sensitivity", 5, 0, 10);
        f.filter.mode = pick (s, "mode", "fixed", { "fixed", "envelope", "sequence" });
        f.filter.numSteps = (int) num (s, "numSteps", 8, 4, 8);
        if (f.filter.numSteps != 4 && f.filter.numSteps != 6) f.filter.numSteps = 8;
        f.filter.stepLength = pick (s, "stepLength", "1/8", { "1/4", "1/8", "1/16" });
        if (auto* st = s["steps"].getArray())
            for (int i = 0; i < juce::jmin (8, st->size()); ++i)
                if (const auto v = (*st)[i]; v.isDouble() || v.isInt()) f.filter.steps[(size_t) i] = juce::jlimit (0.0f, 1.0f, (float) (double) v);
    }
    if (auto s = v["drive"]; s.isObject())
    {
        f.drive.on = flag (s, "on", false);
        f.drive.type = pick (s, "type", "soft", { "soft", "hard", "fuzz", "crush", "bands" });
        f.drive.lowX = num (s, "lowX", 400, 60, 2000);
        f.drive.highX = num (s, "highX", 4000, 800, 12000);
        f.drive.editBand = (int) num (s, "editBand", 1, 0, 2);
        if (auto* bs = s["bands"].getArray())
            for (int i = 0; i < juce::jmin (3, bs->size()); ++i)
            {
                const auto& b = (*bs)[i];
                auto& d = f.drive.bands[(size_t) i];
                d.level = num (b, "level", 0, -24, 12);
                d.comp = num (b, "comp", 0, 0, 10);
                d.drive = num (b, "drive", 12, 0, 36);
                d.shape = pick (b, "shape", "off", { "off", "soft", "hard", "fuzz" });
            }
        f.drive.amount = num (s, "amount", 4, 0, 10);
        f.drive.tone = num (s, "tone", 6, 0, 10);
        f.drive.mix = num (s, "mix", 100, 0, 100);
    }
    if (auto s = v["eq"]; s.isObject())
    {
        f.eq.on = flag (s, "on", false);
        f.eq.low = num (s, "low", 0, -15, 15);
        f.eq.mid = num (s, "mid", 0, -15, 15);
        f.eq.midFreq = num (s, "midFreq", 1000, 200, 5000);
        f.eq.high = num (s, "high", 0, -15, 15);
        f.eq.lowFreq = num (s, "lowFreq", 120, 40, 500);
        f.eq.highFreq = num (s, "highFreq", 6000, 1500, 12000);
        f.eq.lowCut = num (s, "lowCut", 0, 0, 500);
        f.eq.highCut = num (s, "highCut", 0, 0, 20000);
        if (f.eq.lowCut < 20) f.eq.lowCut = 0;
        if (f.eq.highCut < 1000) f.eq.highCut = 0;
    }
    if (auto s = v["comp"]; s.isObject())
    {
        f.comp.on = flag (s, "on", false);
        f.comp.threshold = num (s, "threshold", -18, -50, 0);
        f.comp.ratio = num (s, "ratio", 4, 1, 20);
        f.comp.attack = num (s, "attack", 10, 0.5f, 100);
        f.comp.release = num (s, "release", 150, 20, 1000);
        f.comp.makeup = num (s, "makeup", 0, 0, 24);
    }
    if (auto s = v["mod"]; s.isObject())
    {
        f.mod.on = flag (s, "on", false);
        f.mod.type = pick (s, "type", "chorus", { "chorus", "flanger", "tremolo", "vibrato", "phaser", "autopan", "lowpass", "bandpass", "highpass" });
        f.mod.shape = pick (s, "shape", "sine", { "sine", "triangle", "square", "saw", "random" });
        f.mod.sync = pick (s, "sync", "off", { "off", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4t", "1/8t", "1/16t" });
        f.mod.rate = num (s, "rate", 1, 0.05f, 10);
        f.mod.depth = num (s, "depth", 50, 0, 100);
        f.mod.mix = num (s, "mix", 50, 0, 100);
    }
    if (auto s = v["delay"]; s.isObject())
    {
        f.delay.on = flag (s, "on", false);
        f.delay.time = num (s, "time", 375, 20, 2000);
        f.delay.sync = pick (s, "sync", "off", { "off", "1/4", "1/8", "1/8d", "1/16", "1/4t", "1/8t", "1/16t" });
        f.delay.feedback = num (s, "feedback", 35, 0, 95);
        f.delay.mix = num (s, "mix", 25, 0, 100);
        f.delay.pingPong = flag (s, "pingPong", false);
        f.delay.mode = pick (s, "mode", "single", { "single", "taps" });
        f.delay.damping = num (s, "damping", 48, 0, 100);
        if (auto* ts = s["taps"].getArray())
            for (int i = 0; i < juce::jmin (4, ts->size()); ++i)
            {
                const auto& t = (*ts)[i];
                auto& d = f.delay.taps[(size_t) i];
                d.level = num (t, "level", d.level, 0, 100);
                d.time = num (t, "time", d.time, 20, 2000);
                d.steps = (int) num (t, "steps", (float) d.steps, 1, 16);
            }
    }
    if (auto s = v["reverb"]; s.isObject())
    {
        f.reverb.on = flag (s, "on", false);
        f.reverb.type = pick (s, "type", "room", { "room", "hall", "plate", "spring", "shiny" });
        f.reverb.size = num (s, "size", 50, 0, 100);
        f.reverb.damping = num (s, "damping", 50, 0, 100);
        f.reverb.mix = num (s, "mix", 25, 0, 100);
        f.reverb.legacyDry = flag (s, "legacyDry", true);   // saved before Beta 3 (no key): keep its old, louder dry
    }
    return f;
}

// =============================================================================== the sound
FxProcessor::FxProcessor() = default;
FxProcessor::~FxProcessor() = default;

void FxProcessor::prepare (double sampleRate, int block)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    maxBlock = juce::jmax (1, block);
    modL.assign ((size_t) (sr * 0.06) + 8, 0.0f);
    modR.assign (modL.size(), 0.0f);
    dlL.assign ((size_t) (sr * 2.05) + 8, 0.0f);
    dlR.assign (dlL.size(), 0.0f);
    dl2.assign (dlL.size(), 0.0f);
    dl3.assign (dlL.size(), 0.0f);
    // 2.4.5: the reverb gives only its wet sound (the dry is added here, at the level it always had), so its
    // dry level stays at 0: set before the sample rate, which settles its smoothed levels where they're set
    juce::Reverb::Parameters rp;
    rp.dryLevel = 0.0f; rp.wetLevel = 0.0f;
    reverb.setParameters (rp);
    revParams = rp;
    reverb.setSampleRate (sr);
    revL.assign ((size_t) maxBlock, 0.0f);
    revR.assign ((size_t) maxBlock, 0.0f);
    reset();
}

void FxProcessor::reset() noexcept
{
    for (int c = 0; c < 2; ++c) { svfIc1[c] = svfIc2[c] = 0; driveLp[c] = crushHold[c] = 0; modFb[c] = 0; dlDamp[c] = 0; }
    filterCut = -1; filterEnv = 0; seqPos = 0; crushCount = 0;
    for (int b = 0; b < 2; ++b) { xoLo[b].reset(); xoRest[b].reset(); xoMid[b].reset(); xoHi[b].reset(); }
    bandEnv[0] = bandEnv[1] = bandEnv[2] = 0; xoSetLo = xoSetHi = -1;
    eqLow.reset(); eqMid.reset(); eqHigh.reset(); eqLoCut.reset(); eqHiCut.reset(); eqSetValid = false;
    compEnv = 0;
    std::fill (modL.begin(), modL.end(), 0.0f); std::fill (modR.begin(), modR.end(), 0.0f);
    modPos = 0; modPhase = 0; modRandFrom = modRandTo = 0;
    for (int c = 0; c < 2; ++c) { apFb[c] = msvf1[c] = msvf2[c] = 0; for (auto& z : apZ[c]) z = 0; }
    std::fill (dlL.begin(), dlL.end(), 0.0f); std::fill (dlR.begin(), dlR.end(), 0.0f);
    dlPos = 0; dlTime = -1;
    std::fill (dl2.begin(), dl2.end(), 0.0f); std::fill (dl3.begin(), dl3.end(), 0.0f);
    for (int t = 0; t < 4; ++t) { tapTime[t] = -1; tapDamp[t] = 0; }
    reverb.reset();
    revA.reset(); revB.reset(); revC.reset(); revType = {};
    was = FxStrip();
}

void FxProcessor::process (const FxStrip& fx, float* L, float* R, int n, double bpm) noexcept
{
    if (sr <= 0 || n <= 0) return;
    // a slot that's just been switched on starts from silence (no tail left from when it was last on)
    if (fx.filter.on && ! was.filter.on) { for (int c = 0; c < 2; ++c) svfIc1[c] = svfIc2[c] = 0; filterCut = -1; filterEnv = 0; seqPos = 0; }
    if (fx.drive.on && ! was.drive.on)   { for (int c = 0; c < 2; ++c) driveLp[c] = crushHold[c] = 0; crushCount = 0;
                                           for (int b = 0; b < 2; ++b) { xoLo[b].reset(); xoRest[b].reset(); xoMid[b].reset(); xoHi[b].reset(); }
                                           bandEnv[0] = bandEnv[1] = bandEnv[2] = 0; }
    if (fx.eq.on && ! was.eq.on)         { eqLow.reset(); eqMid.reset(); eqHigh.reset(); eqLoCut.reset(); eqHiCut.reset(); }
    if (fx.comp.on && ! was.comp.on)     compEnv = 0;
    if (fx.mod.on && ! was.mod.on)       { std::fill (modL.begin(), modL.end(), 0.0f); std::fill (modR.begin(), modR.end(), 0.0f); modFb[0] = modFb[1] = 0;
                                           for (int c = 0; c < 2; ++c) { apFb[c] = msvf1[c] = msvf2[c] = 0; for (auto& z : apZ[c]) z = 0; } }
    if (fx.delay.on && ! was.delay.on)   { std::fill (dlL.begin(), dlL.end(), 0.0f); std::fill (dlR.begin(), dlR.end(), 0.0f); dlTime = -1; dlDamp[0] = dlDamp[1] = 0;
                                           std::fill (dl2.begin(), dl2.end(), 0.0f); std::fill (dl3.begin(), dl3.end(), 0.0f);
                                           for (int t = 0; t < 4; ++t) { tapTime[t] = -1; tapDamp[t] = 0; } }
    if (fx.reverb.on && ! was.reverb.on) { reverb.reset(); revA.reset(); revB.reset(); revC.reset(); }
    was.filter.on = fx.filter.on; was.drive.on = fx.drive.on; was.eq.on = fx.eq.on; was.comp.on = fx.comp.on;
    was.mod.on = fx.mod.on; was.delay.on = fx.delay.on; was.reverb.on = fx.reverb.on;

    if (fx.filter.on) filterBlock (fx.filter, bpm, L, R, n);
    if (fx.drive.on)  { if (fx.drive.type == "bands") bandsBlock (fx.drive, L, R, n); else driveBlock (fx.drive, L, R, n); }
    if (fx.eq.on)     eqBlock (fx.eq, L, R, n);
    if (fx.comp.on)   compBlock (fx.comp, L, R, n);
    if (fx.mod.on)    modBlock (fx.mod, bpm, L, R, n);
    if (fx.delay.on)  { if (fx.delay.mode == "taps") tapsBlock (fx.delay, bpm, L, R, n); else delayBlock (fx.delay, bpm, L, R, n); }
    if (fx.reverb.on) reverbBlock (fx.reverb, L, R, n);
}

// ---- filter: low-, high- or band-pass, with resonance (a TPT state-variable filter)
void FxProcessor::filterBlock (const FxStrip::Filter& f, double bpm, float* L, float* R, int n) noexcept
{
    const float q = 0.55f + f.resonance * 1.2f;
    const float k = 1.0f / q;
    const int mode = f.type == "high" ? 1 : f.type == "band" ? 2 : 0;
    const bool env = f.mode == "envelope", seq = f.mode == "sequence";
    // sequence: a step is a 1/4, 1/8 or 1/16 at the riff's tempo
    const double stepSec = 60.0 / juce::jmax (20.0, bpm > 0 ? bpm : 120.0) * (f.stepLength == "1/4" ? 1.0 : f.stepLength == "1/16" ? 0.25 : 0.5);
    const double seqInc = 16.0 / (stepSec * sr);   // steps, every 16 samples
    const int nSteps = f.numSteps == 4 || f.numSteps == 6 ? f.numSteps : 8;
    // envelope (an auto-wah): a hard note opens the filter up to 4 octaves above the cutoff, then it closes
    const float envAtt = 1.0f - std::exp (-1.0f / (0.004f * (float) sr)), envRel = 1.0f - std::exp (-1.0f / (0.12f * (float) sr));
    const float octaves = juce::jlimit (0.0f, 10.0f, f.sensitivity) * 0.4f;
    float* ch[2] = { L, R };
    for (int start = 0; start < n; start += 16)   // the cutoff is worked out every 16 samples
    {
        const int len = juce::jmin (16, n - start);
        float target = f.cutoff;
        if (env)
        {
            for (int i = start; i < start + len; ++i)
            {
                const float level = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                filterEnv += (level > filterEnv ? envAtt : envRel) * (level - filterEnv);
            }
            target *= std::pow (2.0f, octaves * juce::jlimit (0.0f, 1.0f, filterEnv * 2.5f));
        }
        else if (seq)
        {
            const int k = (int) seqPos % nSteps;
            target *= std::pow (2.0f, octaves * juce::jlimit (0.0f, 1.0f, f.steps[(size_t) k]));
            if ((seqPos += seqInc * len / 16.0) >= nSteps) seqPos -= nSteps * std::floor (seqPos / nSteps);
        }
        target = juce::jlimit (20.0f, (float) (sr * 0.45), target);
        filterCut = filterCut < 0 ? target : filterCut + (target - filterCut) * (env ? 0.6f : seq ? 0.25f : 0.35f);   // a turned knob glides
        const float g = (float) std::tan (juce::MathConstants<double>::pi * filterCut / sr);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        for (int c = 0; c < 2; ++c)
        {
            float ic1 = svfIc1[c], ic2 = svfIc2[c];
            for (int i = start; i < start + len; ++i)
            {
                const float x = ch[c][i];
                const float v3 = x - ic2;
                const float v1 = a1 * ic1 + a2 * v3;
                const float v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                ch[c][i] = mode == 0 ? v2 : mode == 1 ? x - k * v1 - v2 : v1 * k;   // (band-pass at unity in the middle)
            }
            svfIc1[c] = ic1; svfIc2[c] = ic2;
        }
    }
}

// ---- drive: soft saturation, hard clipping, a lopsided fuzz, or a bit-crusher
void FxProcessor::driveBlock (const FxStrip::Drive& d, float* L, float* R, int n) noexcept
{
    const float amt = juce::jlimit (0.0f, 10.0f, d.amount);
    const float pre = juce::Decibels::decibelsToGain (amt * 3.6f);             // up to +36 dB into the shaper
    const float post = juce::Decibels::decibelsToGain (-amt * 2.2f);           // roughly level-matched
    const float wet = d.mix / 100.0f;
    const float fc = 800.0f * std::pow (20.0f, juce::jlimit (0.0f, 10.0f, d.tone) / 10.0f);   // 800 Hz .. 16 kHz
    const float lp = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (fc, (float) (sr * 0.45)) / (float) sr);
    const int type = d.type == "hard" ? 1 : d.type == "fuzz" ? 2 : d.type == "crush" ? 3 : 0;
    // crush: fewer bits and a lower rate as the amount goes up
    const float levels = std::pow (2.0f, 15.0f - amt * 1.25f);
    const float hold = 1.0f + amt * 1.6f;
    float* ch[2] = { L, R };
    float count = crushCount;
    for (int c = 0; c < 2; ++c)
    {
        count = crushCount;
        float z = driveLp[c], held = crushHold[c];
        for (int i = 0; i < n; ++i)
        {
            const float x = ch[c][i];
            float y;
            if (type == 3)
            {
                if ((count += 1.0f) >= hold) { count -= hold; held = std::round (x * levels) / levels; }
                y = held;
            }
            else
            {
                const float v = x * pre;
                y = type == 0 ? std::tanh (v)
                  : type == 1 ? juce::jlimit (-1.0f, 1.0f, v)
                              : std::tanh (v + 0.35f) - 0.33638f;   // tanh (0.35): no DC at rest
                y *= post;
            }
            z += lp * (y - z);
            ch[c][i] = x + wet * (z - x);
        }
        driveLp[c] = z; crushHold[c] = held;
    }
    crushCount = count;
}

// ---- 2.4.5: three bands (RiffWorks' TripWire): the sound split at two crossovers, each band compressed,
// driven into its distortion (or not) and set to its level, then put back together
void FxProcessor::bandsBlock (const FxStrip::Drive& d, float* L, float* R, int n) noexcept
{
    const float lo = juce::jlimit (40.0f, (float) (sr * 0.2), d.lowX), hi = juce::jlimit (lo * 1.5f, (float) (sr * 0.4), d.highX);
    if (lo != xoSetLo || hi != xoSetHi)
    {
        for (int b = 0; b < 2; ++b)
        {
            xoLo[b].lowPass (sr, lo, 0.70710678); xoRest[b].highPass (sr, lo, 0.70710678);
            xoMid[b].lowPass (sr, hi, 0.70710678); xoHi[b].highPass (sr, hi, 0.70710678);
        }
        xoSetLo = lo; xoSetHi = hi;
    }
    const float wet = juce::jlimit (0.0f, 1.0f, d.mix / 100.0f);
    float pre[3], post[3], level[3], thr[3], slope[3], makeup[3]; int shape[3];
    for (int b = 0; b < 3; ++b)
    {
        const auto& band = d.bands[(size_t) b];
        shape[b] = band.shape == "soft" ? 1 : band.shape == "hard" ? 2 : band.shape == "fuzz" ? 3 : 0;
        pre[b] = juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 36.0f, band.drive));
        post[b] = juce::Decibels::decibelsToGain (-juce::jlimit (0.0f, 36.0f, band.drive) * 0.6f);
        level[b] = juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 12.0f, band.level));
        const float c = juce::jlimit (0.0f, 10.0f, band.comp);
        thr[b] = -c * 3.0f;                      // 10: from -30 dB
        slope[b] = c > 0 ? 1.0f - 1.0f / (1.0f + c * 0.7f) : 0.0f;
        makeup[b] = -thr[b] * slope[b] * 0.5f;   // (about half back: it's louder, not squashed quieter)
    }
    const float att = std::exp (-1.0f / (0.003f * (float) sr)), rel = std::exp (-1.0f / (0.12f * (float) sr));
    for (int i = 0; i < n; ++i)
    {
        float x[2] = { L[i], R[i] }, band[3][2];
        for (int c = 0; c < 2; ++c)
        {
            const float low = xoLo[1].run (xoLo[0].run (x[c], c), c);
            const float rest = xoRest[1].run (xoRest[0].run (x[c], c), c);
            band[0][c] = low;
            band[1][c] = xoMid[1].run (xoMid[0].run (rest, c), c);
            band[2][c] = xoHi[1].run (xoHi[0].run (rest, c), c);
        }
        float out[2] = { 0, 0 };
        for (int b = 0; b < 3; ++b)
        {
            float g = level[b];
            if (slope[b] > 0)
            {
                const float lv = juce::jmax (std::abs (band[b][0]), std::abs (band[b][1]));
                bandEnv[b] = lv > bandEnv[b] ? att * bandEnv[b] + (1 - att) * lv : rel * bandEnv[b] + (1 - rel) * lv;
                const float over = juce::Decibels::gainToDecibels (bandEnv[b], -120.0f) - thr[b];
                g *= juce::Decibels::decibelsToGain (makeup[b] - (over > 0 ? slope[b] * over : 0.0f));
            }
            for (int c = 0; c < 2; ++c)
            {
                float y = band[b][c];
                if (shape[b] != 0)
                {
                    const float v = y * pre[b];
                    y = (shape[b] == 1 ? std::tanh (v) : shape[b] == 2 ? juce::jlimit (-1.0f, 1.0f, v) : std::tanh (v + 0.35f) - 0.33638f) * post[b];
                }
                out[c] += y * g;
            }
        }
        L[i] = x[0] + wet * (out[0] - x[0]);
        R[i] = x[1] + wet * (out[1] - x[1]);
    }
}

// ---- EQ: low shelf (120 Hz), a sweepable mid, high shelf (6 kHz)
void FxProcessor::Biquad::lowShelf (double sr, double f, double dB) noexcept
{
    const double A = std::pow (10.0, dB / 40.0), w = juce::MathConstants<double>::twoPi * f / sr;
    const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    const double a0 = (A + 1) + (A - 1) * cw + sa;
    b0 = (float) (A * ((A + 1) - (A - 1) * cw + sa) / a0);
    b1 = (float) (2 * A * ((A - 1) - (A + 1) * cw) / a0);
    b2 = (float) (A * ((A + 1) - (A - 1) * cw - sa) / a0);
    a1 = (float) (-2 * ((A - 1) + (A + 1) * cw) / a0);
    a2 = (float) (((A + 1) + (A - 1) * cw - sa) / a0);
}

void FxProcessor::Biquad::highShelf (double sr, double f, double dB) noexcept
{
    const double A = std::pow (10.0, dB / 40.0), w = juce::MathConstants<double>::twoPi * f / sr;
    const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    const double a0 = (A + 1) - (A - 1) * cw + sa;
    b0 = (float) (A * ((A + 1) + (A - 1) * cw + sa) / a0);
    b1 = (float) (-2 * A * ((A - 1) + (A + 1) * cw) / a0);
    b2 = (float) (A * ((A + 1) + (A - 1) * cw - sa) / a0);
    a1 = (float) (2 * ((A - 1) - (A + 1) * cw) / a0);
    a2 = (float) (((A + 1) - (A - 1) * cw - sa) / a0);
}

void FxProcessor::Biquad::peak (double sr, double f, double q, double dB) noexcept
{
    const double A = std::pow (10.0, dB / 40.0), w = juce::MathConstants<double>::twoPi * f / sr;
    const double cw = std::cos (w), al = std::sin (w) / (2.0 * q);
    const double a0 = 1 + al / A;
    b0 = (float) ((1 + al * A) / a0);
    b1 = (float) (-2 * cw / a0);
    b2 = (float) ((1 - al * A) / a0);
    a1 = (float) (-2 * cw / a0);
    a2 = (float) ((1 - al / A) / a0);
}

void FxProcessor::Biquad::lowPass (double sr, double f, double q) noexcept
{
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
    const double a0 = 1 + al;
    b0 = (float) ((1 - cw) / 2 / a0); b1 = (float) ((1 - cw) / a0); b2 = b0;
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
}

void FxProcessor::Biquad::highPass (double sr, double f, double q) noexcept
{
    const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
    const double a0 = 1 + al;
    b0 = (float) ((1 + cw) / 2 / a0); b1 = (float) (-(1 + cw) / a0); b2 = b0;
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
}

void FxProcessor::eqBlock (const FxStrip::Eq& e, float* L, float* R, int n) noexcept
{
    if (! eqSetValid || ! (eqSet == e))
    {
        eqLow.lowShelf (sr, juce::jlimit (20.0, sr * 0.4, (double) e.lowFreq), e.low);
        eqMid.peak (sr, juce::jlimit (100.0, sr * 0.4, (double) e.midFreq), 0.9, e.mid);
        eqHigh.highShelf (sr, juce::jlimit (200.0, sr * 0.4, (double) e.highFreq), e.high);
        if (e.lowCut >= 20) eqLoCut.highPass (sr, juce::jmin ((double) e.lowCut, sr * 0.4), 0.707);
        if (e.highCut >= 1000) eqHiCut.lowPass (sr, juce::jmin ((double) e.highCut, sr * 0.45), 0.707);
        eqSet = e; eqSetValid = true;
    }
    const bool lo = e.low != 0, mi = e.mid != 0, hi = e.high != 0, lc = e.lowCut >= 20, hc = e.highCut >= 1000 && e.highCut < sr * 0.45;
    float* ch[2] = { L, R };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            float x = ch[c][i];
            if (lc) x = eqLoCut.run (x, c);
            if (lo) x = eqLow.run (x, c);
            if (mi) x = eqMid.run (x, c);
            if (hi) x = eqHigh.run (x, c);
            if (hc) x = eqHiCut.run (x, c);
            ch[c][i] = x;
        }
}

// ---- compressor: stereo-linked, peak-sensing, with a soft 6 dB knee
void FxProcessor::compBlock (const FxStrip::Comp& c, float* L, float* R, int n) noexcept
{
    const float att = std::exp (-1.0f / (juce::jmax (0.5f, c.attack) * 0.001f * (float) sr));
    const float rel = std::exp (-1.0f / (juce::jmax (20.0f, c.release) * 0.001f * (float) sr));
    const float slope = 1.0f - 1.0f / juce::jmax (1.0f, c.ratio), knee = 6.0f;
    float env = compEnv;
    for (int i = 0; i < n; ++i)
    {
        const float level = juce::jmax (std::abs (L[i]), std::abs (R[i]));
        env = level > env ? att * env + (1 - att) * level : rel * env + (1 - rel) * level;
        const float over = juce::Decibels::gainToDecibels (env, -120.0f) - c.threshold;
        float gr = 0;
        if (over >= knee / 2) gr = slope * over;
        else if (over > -knee / 2) gr = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
        const float g = juce::Decibels::decibelsToGain (c.makeup - gr);
        L[i] *= g; R[i] *= g;
    }
    compEnv = env;
}

// ---- modulation: chorus, flanger and vibrato (a short swept delay line), tremolo (volume), and 2.4.5's
// phaser (all-pass stages), autopan, and swept low-, band- and high-pass filters; any of them on one of five shapes
float FxProcessor::lfo (const juce::String& shape, double phase) noexcept
{
    const double t = phase / juce::MathConstants<double>::twoPi;   // 0 .. 1
    if (shape == "triangle") return (float) (t < 0.5 ? 4 * t - 1 : 3 - 4 * t);
    if (shape == "square") return std::tanh ((float) std::sin (phase) * 6.0f) / std::tanh (6.0f);   // (soft edges: no clicks)
    if (shape == "saw") return (float) (2 * t - 1);
    if (shape == "random")
    {   // a new level each sweep, glided into
        const float x = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * juce::jmin (1.0, t * 4)));
        return modRandFrom + (modRandTo - modRandFrom) * x;
    }
    return (float) std::sin (phase);
}

void FxProcessor::modBlock (const FxStrip::Mod& m, double bpm, float* L, float* R, int n) noexcept
{
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double inc = twoPi * FxStrip::modHz (m, bpm) / sr;
    const float depth = juce::jlimit (0.0f, 100.0f, m.depth) / 100.0f, mix = juce::jlimit (0.0f, 100.0f, m.mix) / 100.0f;
    const bool random = m.shape == "random";
    auto step = [&]
    {
        if ((modPhase += inc) > twoPi)
        {
            modPhase -= twoPi;
            if (random) { modRandFrom = modRandTo; modRandTo = juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f; }
        }
    };
    auto right = [&] (double offset) { double p = modPhase + offset; if (p > twoPi) p -= twoPi; return lfo (m.shape, p); };
    if (m.type == "tremolo")
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = 1.0f - mix * depth * (0.5f + 0.5f * lfo (m.shape, modPhase));
            L[i] *= g; R[i] *= g;
            step();
        }
        return;
    }
    if (m.type == "autopan")
    {   // the sound moves between left and right (equal power); depth sets how far, mix how much of it
        for (int i = 0; i < n; ++i)
        {
            const float p = juce::jlimit (-1.0f, 1.0f, lfo (m.shape, modPhase) * depth);
            const float a = (p + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float mono = (L[i] + R[i]) * 0.5f;
            const float gl = std::cos (a) * 1.41421356f, gr = std::sin (a) * 1.41421356f;
            L[i] = L[i] + mix * (mono * gl - L[i]);
            R[i] = R[i] + mix * (mono * gr - R[i]);
            step();
        }
        return;
    }
    if (m.type == "phaser")
    {   // four all-pass stages swept between about 200 Hz and 200 Hz * 2^(depth * 4)
        for (int i = 0; i < n; ++i)
        {
            const float lfoL = 0.5f + 0.5f * lfo (m.shape, modPhase), lfoR = 0.5f + 0.5f * right (twoPi * 0.25);
            float* ch[2] = { L + i, R + i };
            const float sweep[2] = { lfoL, lfoR };
            for (int c = 0; c < 2; ++c)
            {
                const float fc = juce::jmin (200.0f * std::pow (2.0f, 0.5f + depth * 4.0f * sweep[c]), (float) (sr * 0.4));
                const float t = (float) std::tan (juce::MathConstants<double>::pi * fc / sr);
                const float a = (t - 1.0f) / (t + 1.0f);
                float x = *ch[c] + 0.5f * apFb[c];
                for (auto& z : apZ[c]) { const float y = a * x + z; z = x - a * y; x = y; }
                apFb[c] = x;
                *ch[c] += mix * (0.5f * (*ch[c] + x) - *ch[c]);   // dry + all-passed, half each: the notches
            }
            step();
        }
        return;
    }
    if (m.type == "lowpass" || m.type == "bandpass" || m.type == "highpass")
    {   // a resonant filter swept by the shape, from 150 Hz up to 6 octaves with depth
        const int mode = m.type == "highpass" ? 1 : m.type == "bandpass" ? 2 : 0;
        const float k = 1.0f / 2.2f;
        for (int start = 0; start < n; start += 16)
        {
            const int len = juce::jmin (16, n - start);
            const float sw[2] = { 0.5f + 0.5f * lfo (m.shape, modPhase), 0.5f + 0.5f * right (twoPi * 0.1) };
            float* ch[2] = { L, R };
            for (int c = 0; c < 2; ++c)
            {
                const float fc = juce::jmin (150.0f * std::pow (2.0f, 0.3f + depth * 6.0f * sw[c]), (float) (sr * 0.45));
                const float g = (float) std::tan (juce::MathConstants<double>::pi * fc / sr);
                const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                float ic1 = msvf1[c], ic2 = msvf2[c];
                for (int i = start; i < start + len; ++i)
                {
                    const float x = ch[c][i];
                    const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                    const float y = mode == 0 ? v2 : mode == 1 ? x - k * v1 - v2 : v1 * k;
                    ch[c][i] = x + mix * (y - x);
                }
                msvf1[c] = ic1; msvf2[c] = ic2;
            }
            for (int i = 0; i < len; ++i) step();
        }
        return;
    }
    const int type = m.type == "flanger" ? 1 : m.type == "vibrato" ? 2 : 0;
    const float base = (type == 1 ? 0.0012f : type == 2 ? 0.006f : 0.012f) * (float) sr;
    const float swing = (type == 1 ? 0.0035f : type == 2 ? 0.005f : 0.008f) * (float) sr * depth;
    const float fb = type == 1 ? 0.55f * depth + 0.15f : 0.0f;
    const float wet = type == 2 ? 1.0f : mix;
    const int size = (int) modL.size();
    if (size < 8) return;
    auto read = [size] (const std::vector<float>& buf, int pos, float delay)
    {
        float rp = (float) pos - delay;
        while (rp < 0) rp += (float) size;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const float a = buf[(size_t) (i0 % size)], b = buf[(size_t) ((i0 + 1) % size)];
        return a + fr * (b - a);
    };
    for (int i = 0; i < n; ++i)
    {
        const float lfoL = lfo (m.shape, modPhase), lfoR = type == 2 ? lfoL : right (juce::MathConstants<double>::halfPi);
        const float dL = juce::jlimit (1.0f, (float) size - 3, base + swing * (0.5f + 0.5f * lfoL));
        const float dR = juce::jlimit (1.0f, (float) size - 3, base + swing * (0.5f + 0.5f * lfoR));
        modL[(size_t) modPos] = L[i] + fb * modFb[0];
        modR[(size_t) modPos] = R[i] + fb * modFb[1];
        const float yL = read (modL, modPos, dL), yR = read (modR, modPos, dR);
        modFb[0] = yL; modFb[1] = yR;
        L[i] += wet * (yL - L[i]);
        R[i] += wet * (yR - R[i]);
        if (++modPos >= size) modPos = 0;
        step();
    }
}

// ---- delay: stereo or ping-pong, free or in time with the riff, each repeat a little darker
void FxProcessor::delayBlock (const FxStrip::Delay& d, double bpm, float* L, float* R, int n) noexcept
{
    const int size = (int) dlL.size();
    if (size < 8) return;
    const float target = juce::jlimit (1.0f, (float) size - 4, FxStrip::delayMs (d, bpm) * 0.001f * (float) sr);
    if (dlTime < 0) dlTime = target;
    const float fb = juce::jlimit (0.0f, 0.95f, d.feedback / 100.0f), mix = juce::jlimit (0.0f, 1.0f, d.mix / 100.0f);
    const float dampHz = 18000.0f * std::pow (1500.0f / 18000.0f, juce::jlimit (0.0f, 100.0f, d.damping) / 100.0f);   // 48%: about 5.5 kHz
    const float damp = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (dampHz, (float) (sr * 0.45)) / (float) sr);
    auto read = [size] (const std::vector<float>& buf, int pos, float delay)
    {
        float rp = (float) pos - delay;
        while (rp < 0) rp += (float) size;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const float a = buf[(size_t) (i0 % size)], b = buf[(size_t) ((i0 + 1) % size)];
        return a + fr * (b - a);
    };
    for (int i = 0; i < n; ++i)
    {
        dlTime += (target - dlTime) * 0.0007f;   // a changed time glides, like tape
        float yL = read (dlL, dlPos, dlTime), yR = read (dlR, dlPos, dlTime);
        dlDamp[0] += damp * (yL - dlDamp[0]); dlDamp[1] += damp * (yR - dlDamp[1]);
        yL = dlDamp[0]; yR = dlDamp[1];
        const float inL = L[i], inR = R[i];
        if (d.pingPong)
        {   // the input goes in on the left; each repeat crosses to the other side
            dlL[(size_t) dlPos] = std::tanh ((inL + inR) * 0.5f + fb * yR);
            dlR[(size_t) dlPos] = std::tanh (fb * yL);
        }
        else
        {
            dlL[(size_t) dlPos] = std::tanh (inL + fb * yL);
            dlR[(size_t) dlPos] = std::tanh (inR + fb * yR);
        }
        L[i] = inL + mix * yL;
        R[i] = inR + mix * yR;
        if (++dlPos >= size) dlPos = 0;
    }
}

// ---- 2.4.5: four taps (RiffWorks' 4x4). Each line is one tap: a tap's level is how much of the sound
// goes into it. Lines 1 (left) and 4 (right) feed back into themselves; 2 (left) and 3 (right) feed each
// other, so their echoes bounce from side to side, at tap 2's time on the left and tap 3's on the right.
void FxProcessor::tapsBlock (const FxStrip::Delay& d, double bpm, float* L, float* R, int n) noexcept
{
    const int size = (int) dlL.size();
    if (size < 8 || (int) dl2.size() != size || (int) dl3.size() != size) return;
    float target[4], lvl[4];
    for (int t = 0; t < 4; ++t)
    {
        target[t] = juce::jlimit (1.0f, (float) size - 4, FxStrip::tapMs (d, t, bpm) * 0.001f * (float) sr);
        if (tapTime[t] < 0) tapTime[t] = target[t];
        lvl[t] = juce::jlimit (0.0f, 1.0f, d.taps[(size_t) t].level / 100.0f);
    }
    const float fb = juce::jlimit (0.0f, 0.95f, d.feedback / 100.0f), mix = juce::jlimit (0.0f, 1.0f, d.mix / 100.0f);
    const float dampHz = 18000.0f * std::pow (1500.0f / 18000.0f, juce::jlimit (0.0f, 100.0f, d.damping) / 100.0f);
    const float damp = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (dampHz, (float) (sr * 0.45)) / (float) sr);
    auto read = [size] (const std::vector<float>& buf, int pos, float delay)
    {
        float rp = (float) pos - delay;
        while (rp < 0) rp += (float) size;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const float a = buf[(size_t) (i0 % size)], b = buf[(size_t) ((i0 + 1) % size)];
        return a + fr * (b - a);
    };
    std::vector<float>* lines[4] = { &dlL, &dl2, &dl3, &dlR };
    for (int i = 0; i < n; ++i)
    {
        float e[4];
        for (int t = 0; t < 4; ++t)
        {
            tapTime[t] += (target[t] - tapTime[t]) * 0.0007f;
            const float y = read (*lines[t], dlPos, tapTime[t]);
            tapDamp[t] += damp * (y - tapDamp[t]);
            e[t] = tapDamp[t];
        }
        const float inL = L[i], inR = R[i];
        dlL[(size_t) dlPos] = std::tanh (lvl[0] * inL + fb * e[0]);
        dl2[(size_t) dlPos] = std::tanh (lvl[1] * inL + fb * e[2]);
        dl3[(size_t) dlPos] = std::tanh (lvl[2] * inR + fb * e[1]);
        dlR[(size_t) dlPos] = std::tanh (lvl[3] * inR + fb * e[3]);
        L[i] = inL + mix * (e[0] + e[1]);
        R[i] = inR + mix * (e[2] + e[3]);
        if (++dlPos >= size) dlPos = 0;
    }
}

// ---- reverb (JUCE's Freeverb). 2.4.5: types, like RiffWorks' SuperTanker. A room is the plain reverb as
// before; the others shape its size and colour the wet sound: a hall is bigger and darker, a plate dense and
// bright, a spring boxy and boingy (no lows, no highs, a peak around 1.5 kHz), shiny long with a lot of top.
void FxProcessor::reverbBlock (const FxStrip::Reverb& r, float* L, float* R, int n) noexcept
{
    const float m = juce::jlimit (0.0f, 1.0f, r.mix / 100.0f);
    const float size = juce::jlimit (0.0f, 1.0f, r.size / 100.0f), damp = juce::jlimit (0.0f, 1.0f, r.damping / 100.0f);
    juce::Reverb::Parameters p;
    p.roomSize = r.type == "hall" ? 0.55f + 0.44f * size : r.type == "plate" ? 0.45f + 0.5f * size : r.type == "spring" ? 0.35f + 0.5f * size
               : r.type == "shiny" ? 0.6f + 0.39f * size : 0.3f + 0.68f * size;
    p.damping = r.type == "plate" || r.type == "shiny" ? damp * 0.45f : r.type == "hall" ? 0.2f + damp * 0.8f : damp;
    p.wetLevel = m * 0.45f;
    p.dryLevel = 0.0f;
    p.width = r.type == "spring" ? 0.6f : 1.0f;
    p.freezeMode = 0.0f;
    if (p.roomSize != revParams.roomSize || p.damping != revParams.damping || p.wetLevel != revParams.wetLevel || p.dryLevel != revParams.dryLevel || p.width != revParams.width)
    {
        reverb.setParameters (p);
        revParams = p;
    }
    if (r.type != revType)
    {
        revType = r.type;
        revA.reset(); revB.reset(); revC.reset();
        if (r.type == "spring")     { revA.highPass (sr, 300, 0.7); revB.lowPass (sr, juce::jmin (4000.0, sr * 0.4), 0.9); revC.peak (sr, 1500, 1.4, 6); }
        else if (r.type == "plate") { revA.highPass (sr, 150, 0.7); revB.highShelf (sr, juce::jmin (5000.0, sr * 0.4), 2); revC = Biquad(); }
        else if (r.type == "shiny") { revA.highPass (sr, 200, 0.7); revB.highShelf (sr, juce::jmin (4000.0, sr * 0.4), 6); revC.peak (sr, juce::jmin (9000.0, sr * 0.4), 1.0, 3); }
        else if (r.type == "hall")  { revA.highPass (sr, 60, 0.7); revB.highShelf (sr, juce::jmin (5000.0, sr * 0.4), -3); revC = Biquad(); }
        else                        { revA = Biquad(); revB = Biquad(); revC = Biquad(); }   // room: as it comes
    }
    // the dry: at its real level, a little lower as the mix goes up. Reverbs saved before 2.4.5 Beta 3 keep the
    // level they always had (JUCE's reverb doubled its dry level, about +5 dB at a 25% mix)
    const float dry = (r.legacyDry ? 2.0f : 1.0f) * (1.0f - m * 0.35f);
    for (int start = 0; start < n; start += juce::jmax (1, maxBlock))
    {
        const int len = juce::jmin (juce::jmax (1, maxBlock), n - start, (int) revL.size());
        if (len <= 0) return;
        std::copy (L + start, L + start + len, revL.begin());
        std::copy (R + start, R + start + len, revR.begin());
        reverb.processStereo (revL.data(), revR.data(), len);
        for (int i = 0; i < len; ++i)
        {
            float wl = revL[(size_t) i], wr = revR[(size_t) i];
            wl = revC.run (revB.run (revA.run (wl, 0), 0), 0);
            wr = revC.run (revB.run (revA.run (wr, 1), 1), 1);
            L[start + i] = L[start + i] * dry + wl;
            R[start + i] = R[start + i] * dry + wr;
        }
    }
}

// ---- 2.4.5: FX presets
namespace FxPresets
{
const std::vector<Preset>& builtIn()
{
    static const std::vector<Preset> list = []
    {
        std::vector<Preset> v;
        auto add = [&v] (const char* name, auto&& set) { FxStrip f; set (f); v.push_back ({ name, f }); };
        add ("Slapback", [] (FxStrip& f) { f.delay.on = true; f.delay.time = 110; f.delay.feedback = 10; f.delay.mix = 30; });
        add ("Dotted-eighth echo", [] (FxStrip& f) { f.delay.on = true; f.delay.sync = "1/8d"; f.delay.feedback = 40; f.delay.mix = 28; });
        add ("Dub echo", [] (FxStrip& f) { f.filter.on = true; f.filter.type = "low"; f.filter.cutoff = 3200; f.filter.resonance = 2;
                                           f.delay.on = true; f.delay.sync = "1/4"; f.delay.feedback = 62; f.delay.mix = 35; f.delay.pingPong = true; });
        add ("Big room", [] (FxStrip& f) { f.reverb.on = true; f.reverb.size = 80; f.reverb.damping = 40; f.reverb.mix = 35; });
        add ("Ambient swell", [] (FxStrip& f) { f.delay.on = true; f.delay.sync = "1/4"; f.delay.feedback = 60; f.delay.mix = 30;
                                                f.reverb.on = true; f.reverb.size = 92; f.reverb.damping = 30; f.reverb.mix = 45; });
        add ("Wide chorus", [] (FxStrip& f) { f.mod.on = true; f.mod.type = "chorus"; f.mod.rate = 0.8f; f.mod.depth = 60; f.mod.mix = 50; });
        add ("Jet flanger", [] (FxStrip& f) { f.mod.on = true; f.mod.type = "flanger"; f.mod.rate = 0.25f; f.mod.depth = 75; f.mod.mix = 50; });
        add ("Tremolo", [] (FxStrip& f) { f.mod.on = true; f.mod.type = "tremolo"; f.mod.rate = 5; f.mod.depth = 70; f.mod.mix = 100; });
        add ("Tight comp", [] (FxStrip& f) { f.comp.on = true; f.comp.threshold = -24; f.comp.ratio = 4; f.comp.attack = 5; f.comp.release = 120; f.comp.makeup = 6; });
        add ("Telephone", [] (FxStrip& f) { f.filter.on = true; f.filter.type = "band"; f.filter.cutoff = 1500; f.filter.resonance = 3;
                                            f.drive.on = true; f.drive.type = "soft"; f.drive.amount = 3; f.drive.tone = 7; });
        add ("Lo-fi", [] (FxStrip& f) { f.drive.on = true; f.drive.type = "crush"; f.drive.amount = 5; f.drive.mix = 60;
                                        f.filter.on = true; f.filter.type = "low"; f.filter.cutoff = 5000; f.filter.resonance = 1; });
        add ("Bright and present", [] (FxStrip& f) { f.eq.on = true; f.eq.low = -3; f.eq.mid = 2; f.eq.midFreq = 2500; f.eq.high = 4; });
        return v;
    }();
    return list;
}

std::vector<Preset> mine (juce::PropertySet& s)
{
    std::vector<Preset> v;
    const auto all = juce::JSON::parse (s.getValue (settingsKey, "[]"));
    if (auto* a = all.getArray())
        for (auto& p : *a)
        {
            const auto name = p.getProperty ("name", "").toString().trim();
            if (name.isNotEmpty()) v.push_back ({ name, FxStrip::fromVar (p["fx"]) });
        }
    std::sort (v.begin(), v.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
    return v;
}

static void write (juce::PropertySet& s, const std::vector<Preset>& v)
{
    juce::Array<juce::var> a;
    for (auto& p : v)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", p.name);
        o->setProperty ("fx", p.fx.toVar());
        a.add (juce::var (o));
    }
    s.setValue (settingsKey, juce::JSON::toString (juce::var (a), true));
}

void save (juce::PropertySet& s, const juce::String& name, const FxStrip& fx)
{
    auto v = mine (s);
    const auto n = name.trim();
    if (n.isEmpty()) return;
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const Preset& p) { return p.name.equalsIgnoreCase (n); }), v.end());
    v.push_back ({ n, fx });
    write (s, v);
}

void remove (juce::PropertySet& s, const juce::String& name)
{
    auto v = mine (s);
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const Preset& p) { return p.name == name; }), v.end());
    write (s, v);
}
}
