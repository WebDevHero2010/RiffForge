// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "AmpRack.h"
#include "ToneLibrary.h"

using namespace rf;

const std::vector<AmpModelInfo>& ampModels()
{
    static const std::vector<AmpModelInfo> m {
        { "clean",  "Clean",   40.0f,  0.6f, 0.35f, 0.0f,  0.0f, 1.4f },
        { "crunch", "Crunch",  70.0f,  2.0f, 3.2f,  0.15f, 2.0f, 0.6f },
        { "lead",   "Lead",    90.0f,  5.0f, 9.0f,  0.1f,  4.0f, 0.45f },
        { "higain", "Hi-Gain", 140.0f, 12.0f, 24.0f, 0.05f, -2.0f, 1.2f } };
    return m;
}

const std::vector<CabInfo>& cabTypes()
{
    static const std::vector<CabInfo> c {
        { "4x12", "4x12 Closed", 85, 4800, 0.9f, 110, 3, 420, -4 },
        { "2x12", "2x12 Combo",  75, 5800, 0.8f, 140, 2, 500, -2.5f },
        { "1x12", "1x12 Open",   95, 6800, 0.7f, 2500, 2, 600, -2 } };
    return c;
}

static const AmpModelInfo& modelFor (const juce::String& id)
{
    for (auto& m : ampModels()) if (id == m.id) return m;
    return ampModels()[1];
}
static const CabInfo& cabFor (const juce::String& id)
{
    for (auto& c : cabTypes()) if (id == c.id) return c;
    return cabTypes()[0];
}

const std::vector<std::pair<juce::String, RackSettings>>& factoryPresets()
{
    static const auto list = []
    {
        std::vector<std::pair<juce::String, RackSettings>> v;
        auto make = [] (bool gOn, float gThr, bool cOn, float cAmt, bool aOn, const char* model, float gain, float bass, float mid, float treb, float pres, float vol,
                        bool cabOn, const char* cab, bool chOn, float chRate, float chDepth, float chMix,
                        bool dOn, float dTime, float dFb, float dMix, const char* dSync, bool rOn, float rSize, float rMix)
        {
            RackSettings s;
            s.gate.on = gOn; s.gate.threshold = gThr; s.comp = { cOn, cAmt };
            s.amp.on = aOn; s.amp.model = model; s.amp.gain = gain; s.amp.bass = bass; s.amp.mid = mid; s.amp.treble = treb; s.amp.presence = pres; s.amp.volume = vol;
            s.cab.on = cabOn; s.cab.type = cab;
            s.chorus.on = chOn; s.chorus.rate = chRate; s.chorus.depth = chDepth; s.chorus.mix = chMix;
            s.delay.on = dOn; s.delay.time = dTime; s.delay.feedback = dFb; s.delay.mix = dMix; s.delay.sync = dSync;
            s.reverb.on = rOn; s.reverb.size = rSize; s.reverb.mix = rMix;
            return s;
        };
        v.push_back ({ "Clean Sparkle",  make (false, -65, true, 5,  true, "clean", 3, 5, 4, 7, 6, 6,  true, "2x12", true, 2, 5, 4,  false, 380, 3, 2, "off", true, 5, 3) });
        v.push_back ({ "Blues Crunch",   make (true, -62, false, 3,  true, "crunch", 4, 5, 6, 5, 5, 6, true, "1x12", false, 3, 4, 4, true, 320, 2, 2, "off", true, 4, 2) });
        v.push_back ({ "Classic Rock",   make (true, -58, false, 4,  true, "crunch", 7, 6, 6, 6, 6, 6, true, "4x12", false, 3, 4, 4, false, 380, 3, 3, "off", true, 3, 2) });
        v.push_back ({ "Modern Metal",   make (true, -50, false, 4,  true, "higain", 7, 7, 3, 6, 7, 5, true, "4x12", false, 3, 4, 4, false, 380, 3, 3, "off", false, 3, 1) });
        v.push_back ({ "Soaring Lead",   make (true, -55, true, 3,   true, "lead", 7, 5, 7, 6, 5, 6,   true, "4x12", false, 3, 4, 4, true, 450, 4, 3, "1/8.", true, 6, 3) });
        v.push_back ({ "Ambient Swells", make (false, -65, true, 6,  true, "clean", 4, 4, 5, 6, 5, 6,  true, "2x12", true, 1, 6, 5,  true, 600, 6, 4, "1/4", true, 9, 6) });
        v.push_back ({ "DI (No Amp)",    make (false, -65, false, 4, false, "clean", 3, 5, 5, 5, 5, 6, false, "4x12", false, 3, 4, 4, false, 380, 3, 3, "off", false, 3, 2) });
        // the newer effect types (1.9.7)
        auto set = [&v] (const char* name, std::function<void (RackSettings&)> f) { for (auto& p : v) if (p.first == name) f (p.second); };
        set ("Clean Sparkle",  [] (RackSettings& r) { r.chorus.type = "ensemble"; r.reverb.type = "plate"; });
        set ("Blues Crunch",   [] (RackSettings& r) { r.reverb.type = "spring"; r.reverb.mix = 3; });
        set ("Modern Metal",   [] (RackSettings& r) { r.gate.type = "tight"; });
        set ("Soaring Lead",   [] (RackSettings& r) { r.delay.type = "tape"; r.reverb.type = "hall"; });
        set ("Ambient Swells", [] (RackSettings& r) { r.chorus.type = "stereo"; r.delay.type = "pingpong"; r.reverb.type = "cloud"; });
        return v;
    }();
    return list;
}

// ---------------------------------------------------------------- serialization
juce::var RackSettings::toVar() const
{
    auto obj = [] { return new juce::DynamicObject(); };
    auto* root = obj();
    auto* g = obj(); g->setProperty ("on", gate.on); g->setProperty ("threshold", gate.threshold); g->setProperty ("type", gate.type); root->setProperty ("gate", g);
    auto* c = obj(); c->setProperty ("on", comp.on); c->setProperty ("amount", comp.amount); root->setProperty ("comp", c);
    auto* a = obj(); a->setProperty ("on", amp.on); a->setProperty ("model", amp.model); a->setProperty ("gain", amp.gain); a->setProperty ("bass", amp.bass);
    a->setProperty ("mid", amp.mid); a->setProperty ("treble", amp.treble); a->setProperty ("presence", amp.presence); a->setProperty ("volume", amp.volume);
    a->setProperty ("source", amp.source); if (amp.nam.isNotEmpty()) { a->setProperty ("nam", amp.nam); a->setProperty ("namName", amp.namName); }
    root->setProperty ("amp", a);
    auto* cb = obj(); cb->setProperty ("on", cab.on); cb->setProperty ("type", cab.type);
    cb->setProperty ("source", cab.source); if (cab.ir.isNotEmpty()) { cb->setProperty ("ir", cab.ir); cb->setProperty ("irName", cab.irName); }
    root->setProperty ("cab", cb);
    auto* ch = obj(); ch->setProperty ("on", chorus.on); ch->setProperty ("rate", chorus.rate); ch->setProperty ("depth", chorus.depth); ch->setProperty ("mix", chorus.mix); ch->setProperty ("type", chorus.type); root->setProperty ("chorus", ch);
    auto* d = obj(); d->setProperty ("on", delay.on); d->setProperty ("time", delay.time); d->setProperty ("feedback", delay.feedback); d->setProperty ("mix", delay.mix); d->setProperty ("sync", delay.sync); d->setProperty ("type", delay.type); root->setProperty ("delay", d);
    auto* r = obj(); r->setProperty ("on", reverb.on); r->setProperty ("size", reverb.size); r->setProperty ("mix", reverb.mix); r->setProperty ("type", reverb.type); root->setProperty ("reverb", r);
    return juce::var (root);
}

RackSettings RackSettings::fromVar (const juce::var& v)
{
    RackSettings s;
    auto f = [] (const juce::var& o, const char* k, float def) { return o.hasProperty (k) ? (float) o[k] : def; };
    auto b = [] (const juce::var& o, const char* k, bool def) { return o.hasProperty (k) ? (bool) o[k] : def; };
    auto str = [] (const juce::var& o, const char* k, const juce::String& def) { return o.hasProperty (k) ? o[k].toString() : def; };
    auto g = v["gate"];   s.gate.on = b (g, "on", s.gate.on); s.gate.threshold = f (g, "threshold", s.gate.threshold);
    auto c = v["comp"];   s.comp.on = b (c, "on", s.comp.on); s.comp.amount = f (c, "amount", s.comp.amount);
    auto a = v["amp"];    s.amp.on = b (a, "on", s.amp.on); s.amp.model = str (a, "model", s.amp.model); s.amp.gain = f (a, "gain", s.amp.gain);
    s.amp.bass = f (a, "bass", s.amp.bass); s.amp.mid = f (a, "mid", s.amp.mid); s.amp.treble = f (a, "treble", s.amp.treble);
    s.amp.presence = f (a, "presence", s.amp.presence); s.amp.volume = f (a, "volume", s.amp.volume);
    s.amp.source = str (a, "source", "classic"); s.amp.nam = str (a, "nam", {}); s.amp.namName = str (a, "namName", {});
    if (s.amp.source != "nam" || s.amp.nam.isEmpty()) s.amp.source = "classic";
    auto cb = v["cab"];   s.cab.on = b (cb, "on", s.cab.on); s.cab.type = str (cb, "type", s.cab.type);
    if (s.cab.type == "off") { s.cab.on = false; s.cab.type = "4x12"; }
    s.cab.source = str (cb, "source", "classic"); s.cab.ir = str (cb, "ir", {}); s.cab.irName = str (cb, "irName", {});
    if (s.cab.source != "ir" || s.cab.ir.isEmpty()) s.cab.source = "classic";
    auto ch = v["chorus"]; s.chorus.on = b (ch, "on", s.chorus.on); s.chorus.rate = f (ch, "rate", s.chorus.rate); s.chorus.depth = f (ch, "depth", s.chorus.depth); s.chorus.mix = f (ch, "mix", s.chorus.mix);
    auto d = v["delay"];  s.delay.on = b (d, "on", s.delay.on); s.delay.time = f (d, "time", s.delay.time); s.delay.feedback = f (d, "feedback", s.delay.feedback);
    s.delay.mix = f (d, "mix", s.delay.mix); s.delay.sync = str (d, "sync", s.delay.sync);
    auto r = v["reverb"]; s.reverb.on = b (r, "on", s.reverb.on); s.reverb.size = f (r, "size", s.reverb.size); s.reverb.mix = f (r, "mix", s.reverb.mix);
    // types (from 1.9.7); anything unknown plays the classic effect
    auto type = [&] (const juce::var& o, const std::vector<RackFx::Type>& types) { const auto t = str (o, "type", "classic"); return RackFx::isType (types, t) ? t : juce::String ("classic"); };
    s.gate.type = type (g, RackFx::gateTypes()); s.chorus.type = type (ch, RackFx::chorusTypes());
    s.delay.type = type (d, RackFx::delayTypes()); s.reverb.type = type (r, RackFx::reverbTypes());
    return s;
}

// ---------------------------------------------------------------- processor
AmpRackProcessor::AmpRackProcessor()
    : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Out", juce::AudioChannelSet::stereo(), true))
{
    os = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
}

void AmpRackProcessor::setSettings (const RackSettings& s)
{
    { const juce::SpinLock::ScopedLockType l (lock); pending = s; }
    dirty.store (true);
}

RackSettings AmpRackProcessor::getSettings() const
{
    const juce::SpinLock::ScopedLockType l (lock);
    return pending;
}

void AmpRackProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    auto json = juce::JSON::toString (getSettings().toVar());
    mb.replaceAll (json.toRawUTF8(), json.getNumBytesAsUTF8());
}

void AmpRackProcessor::setStateInformation (const void* data, int size)
{
    setSettings (RackSettings::fromVar (juce::JSON::parse (juce::String::fromUTF8 ((const char*) data, size))));
}

void AmpRackProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    mono.setSize (1, juce::jmax (maxBlock, 16));
    os->reset();
    os->initProcessing ((size_t) juce::jmax (maxBlock, 16));
    osLatency = (int) std::lround (os->getLatencyInSamples());
    {
        // captures and IRs follow the device's rate and block size
        const juce::ScopedLock sl (toneLock);
        maxBlockSize = juce::jmax (maxBlock, 16);
        const juce::dsp::ProcessSpec monoSpec { sr, (juce::uint32) maxBlockSize, 1 };
        for (auto& t : loaded)
        {
            if (t->nam) t->nam->prepare (sr, maxBlockSize);
            if (t->ir) t->ir->prepare (monoSpec);
        }
    }
    rackLatency = fixedLatency();
    setLatencySamples (rackLatency);
    padBuf.assign (4096, 0.0f); padPos = 0;
    resolvedGen = -1;
    prepared.store (true);
    chBuf.assign ((size_t) (sr * 0.06) + 4, 0.0f); chPos = 0;
    dlBuf.assign ((size_t) (sr * 2.6) + 4, 0.0f); dlPos = 0;
    dlTime.reset (sr, 0.08);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (maxBlock, 16), 2 };
    reverb.prepare (spec);
    reverb.reset();
    effects.prepare (sr, juce::jmax (maxBlock, 16));
    gAtk = 1.0f - std::exp (-1.0f / (float) (sr * 0.001));
    gRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.08));
    gEnvRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.02));
    cAtk = 1.0f - std::exp (-1.0f / (float) (sr * 0.004));
    cRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.18));
    for (auto* f : { &preHP, &preMid, &bass, &mid, &treble, &presence, &cabHP, &cabPeak, &cabNotch, &cabLP, &cabLP2 }) f->reset();
    dirty.store (true);
    applySettings();
    dlTime.setCurrentAndTargetValue (delaySeconds());
}

float AmpRackProcessor::delaySeconds() const
{
    const double beat = 60.0 / tempo.load();
    const auto& s = cur.delay.sync;
    if (s == "1/4") return (float) beat;
    if (s == "1/8.") return (float) (beat * 0.75);
    if (s == "1/8") return (float) (beat * 0.5);
    if (s == "1/16") return (float) (beat * 0.25);
    return cur.delay.time / 1000.0f;
}

int AmpRackProcessor::fixedLatency() const
{
    // Every path through the amp is padded to the same delay, so recordings line up the same
    // whichever amp (or none) is on: the larger of the oversampler's and the capture resampler's.
    return juce::jmax (osLatency, NamCapture::resampleLatency (sr, 48000.0));
}

void AmpRackProcessor::applySettings()
{
    {
        const juce::SpinLock::ScopedTryLockType l (lock);
        if (! l.isLocked()) return;   // try again next block
        cur = pending;
        dirty.store (false);
    }
    const auto& s = cur;
    gateThr = dbToGain (s.gate.threshold);
    compThrDb = -8.0f - s.comp.amount * 4.0f;
    compMakeup = dbToGain (s.comp.amount * 1.0f);

    const auto& m = modelFor (s.amp.model);
    k = m.kBase + s.amp.gain * m.kPerGain;
    kNorm = 1.0f / std::tanh (k);
    asym = m.asym;
    ampLevel = 0.32f * m.level * dbToGain ((s.amp.volume - 6.0f) * 3.0f);   // leaves headroom for EQ, cab and effects
    preHP.set (Biquad::highpass, sr, m.hp, 0.707);
    preMid.set (Biquad::peaking, sr, 900, 0.7, m.mid);
    bass.set (Biquad::lowshelf, sr, 110, 0.707, (s.amp.bass - 5) * 2.6);
    mid.set (Biquad::peaking, sr, 750, 0.8, (s.amp.mid - 5) * 2.4);
    treble.set (Biquad::highshelf, sr, 3000, 0.707, (s.amp.treble - 5) * 2.4);
    presence.set (Biquad::highshelf, sr, 6000, 0.707, (s.amp.presence - 5) * 1.8);
    namIn = dbToGain ((s.amp.gain - 5.0f) * 2.4f);
    namOut = dbToGain ((s.amp.volume - 6.0f) * 3.0f);
    resolvedGen = -1;   // look the capture / IR up again

    const auto& c = cabFor (s.cab.type);
    cabHP.set (Biquad::highpass, sr, c.hp, 0.707);
    cabPeak.set (Biquad::peaking, sr, c.peakF, 1.0, c.peakG);
    cabNotch.set (Biquad::peaking, sr, c.notchF, 1.2, c.notchG);
    cabLP.set (Biquad::lowpass, sr, c.lp, c.lpQ);
    cabLP2.set (Biquad::lowpass, sr, c.lp * 1.4, 0.707);

    lfoInc = (float) ((0.15 + s.chorus.rate * 0.45) / sr);
    chDepth = (float) ((0.0003 + s.chorus.depth * 0.00035) * sr);
    chMix = s.chorus.mix / 10.0f * 0.9f;

    dlTime.setTargetValue (juce::jmin (2.4f, delaySeconds()));
    dlFb = juce::jmin (0.85f, s.delay.feedback / 10.0f * 0.85f);
    dlMix = s.delay.mix / 10.0f * 0.8f;
    dlLpCoef = 1.0f - std::exp (-2.0f * pi * 3800.0f / (float) sr);

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = juce::jlimit (0.0f, 0.98f, 0.3f + s.reverb.size * 0.068f);
    rp.damping = 0.45f;
    rp.wetLevel = s.reverb.mix / 10.0f * 0.55f;
    rp.dryLevel = 1.0f;
    rp.width = 1.0f;
    reverb.setParameters (rp);
}

void AmpRackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    if (dirty.load()) applySettings();
    const int n = buffer.getNumSamples();
    if (n > mono.getNumSamples() || buffer.getNumChannels() < 1) return;
    const auto& s = cur;
    auto* m = mono.getWritePointer (0);
    const float* in = buffer.getReadPointer (0);

    auto* table = live.load();
    audioGen.store (table != nullptr ? table->gen : 0);
    if (table == nullptr || table->gen != resolvedGen) resolveTones (table);
    NamCapture* namAmp = (s.amp.on && s.amp.source == "nam") ? curNam : nullptr;   // null: classic (or still loading)
    const bool classicAmp = s.amp.on && namAmp == nullptr;

    // 1. gate + compressor + pre-amp filters (mono)
    const bool otherGate = s.gate.on && s.gate.type != "classic";
    if (otherGate)
    {
        juce::FloatVectorOperations::copy (m, in, n);
        if (effects.gate (s, m, n)) in = m;
    }
    for (int i = 0; i < n; ++i)
    {
        float x = in[i];
        if (s.gate.on && ! otherGate)
        {
            const float a = std::fabs (x);
            gateEnv += (a > gateEnv ? 1.0f : gEnvRel) * (a - gateEnv);
            const float target = gateEnv > gateThr ? 1.0f : 0.0f;
            gateGain += (target > gateGain ? gAtk : gRel) * (target - gateGain);
            x *= gateGain;
        }
        if (s.comp.on)
        {
            const float a = std::fabs (x);
            compEnv += (a > compEnv ? cAtk : cRel) * (a - compEnv);
            const float over = gainToDb (compEnv) - compThrDb;
            const float gr = over > 0 ? over * 0.75f : 0.0f;   // 4:1
            x *= dbToGain (-gr) * compMakeup;
        }
        if (classicAmp) x = preMid.process (preHP.process (x));
        else if (namAmp != nullptr) x *= namIn;
        m[i] = x;
    }

    // 2. the amp: a NAM capture, or the classic 4x oversampled drive stage
    int pathLatency = 0;
    if (namAmp != nullptr)
    {
        namAmp->process (m, n);
        pathLatency = namAmp->latencySamples();
    }
    else if (classicAmp)
    {
        pathLatency = osLatency;
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubBlock (0, (size_t) n);
        auto up = os->processSamplesUp (sub);
        auto* u = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float x = juce::jlimit (-1.5f, 1.5f, u[i]);
            x = x + asym * x * x;
            u[i] = std::tanh (k * x) * kNorm;
        }
        os->processSamplesDown (sub);
    }

    // 3. tone stack (+ the padding that keeps every path at the same latency)
    const int pad = juce::jlimit (0, (int) padBuf.size() - 1, rackLatency - pathLatency);
    const int padMask = (int) padBuf.size() - 1;
    const float level = namAmp != nullptr ? namOut : ampLevel;
    for (int i = 0; i < n; ++i)
    {
        float x = m[i];
        if (s.amp.on) x = presence.process (treble.process (mid.process (bass.process (x)))) * level;
        padBuf[(size_t) padPos] = x;
        m[i] = padBuf[(size_t) ((padPos - pad) & padMask)];
        padPos = (padPos + 1) & padMask;
    }

    // 4. the cab: an impulse response, or the classic voicing
    if (s.cab.on && s.cab.source == "ir" && curIr != nullptr)
    {
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubBlock (0, (size_t) n);
        curIr->process (juce::dsp::ProcessContextReplacing<float> (sub));
    }
    else if (s.cab.on)
    {
        for (int i = 0; i < n; ++i)
            m[i] = cabLP2.process (cabLP.process (cabNotch.process (cabPeak.process (cabHP.process (m[i])))));
    }

    // split to stereo
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    juce::FloatVectorOperations::copy (L, m, n);
    if (R) juce::FloatVectorOperations::copy (R, m, n);
    if (! R) return;

    // 5. stereo chorus + delay (the classic ones here; the other types after)
    const bool otherChorus = s.chorus.on && s.chorus.type != "classic";
    const bool classicDelay = s.delay.on && s.delay.type == "classic";
    const bool otherDelay = s.delay.on && s.delay.type != "classic";
    if (otherChorus || otherDelay)
    {
        // one stage at a time: chorus, then delay (the classic delay line keeps ticking, quietly)
        if (otherChorus) effects.chorus (s, L, R, n);
        const int dlLen = (int) dlBuf.size();
        for (int i = 0; i < n; ++i)
        {
            const float dt = dlTime.getNextValue() * (float) sr;
            float pos = (float) dlPos - dt;
            while (pos < 0) pos += (float) dlLen;
            const int i0 = (int) pos; const float fr = pos - (float) i0;
            const float echo = dlBuf[(size_t) i0] * (1 - fr) + dlBuf[(size_t) ((i0 + 1) % dlLen)] * fr;
            dlLp += dlLpCoef * (echo - dlLp);
            dlBuf[(size_t) dlPos] = (classicDelay ? (L[i] + R[i]) * 0.5f : 0.0f) + dlLp * dlFb;
            dlPos = (dlPos + 1) % dlLen;
            if (classicDelay) { L[i] += dlLp * dlMix; R[i] += dlLp * dlMix; }
        }
        if (otherDelay) effects.delay (s, juce::jmin (2.4f, delaySeconds()), L, R, n);
    }
    else
    {
    const int chLen = (int) chBuf.size(), dlLen = (int) dlBuf.size();
    for (int i = 0; i < n; ++i)
    {
        const float x = L[i];
        float l = x, r = x;
        chBuf[(size_t) chPos] = x;
        if (s.chorus.on && s.chorus.type == "classic")
        {
            const float lfo = std::sin (2.0f * pi * (float) lfoPhase);
            lfoPhase += lfoInc; if (lfoPhase >= 1.0) lfoPhase -= 1.0;
            auto tap = [&] (float delaySamples)
            {
                float pos = (float) chPos - delaySamples;
                while (pos < 0) pos += (float) chLen;
                const int i0 = (int) pos; const float fr = pos - (float) i0;
                return chBuf[(size_t) i0] * (1 - fr) + chBuf[(size_t) ((i0 + 1) % chLen)] * fr;
            };
            const float base = (float) sr * 0.012f;
            l += tap (base + chDepth * lfo) * chMix;
            r += tap (base * 1.15f - chDepth * lfo) * chMix;
        }
        chPos = (chPos + 1) % chLen;

        const float dt = dlTime.getNextValue() * (float) sr;
        float pos = (float) dlPos - dt;
        while (pos < 0) pos += (float) dlLen;
        const int i0 = (int) pos; const float fr = pos - (float) i0;
        const float echo = dlBuf[(size_t) i0] * (1 - fr) + dlBuf[(size_t) ((i0 + 1) % dlLen)] * fr;
        dlLp += dlLpCoef * (echo - dlLp);
        dlBuf[(size_t) dlPos] = (classicDelay ? (l + r) * 0.5f : 0.0f) + dlLp * dlFb;
        dlPos = (dlPos + 1) % dlLen;
        if (classicDelay) { l += dlLp * dlMix; r += dlLp * dlMix; }

        L[i] = l; R[i] = r;
    }
    }

    // 6. reverb
    if (s.reverb.on && ! effects.reverb (s, L, R, n))
    {
        juce::dsp::AudioBlock<float> block (buffer);
        auto sub = block.getSubsetChannelBlock (0, 2).getSubBlock (0, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (sub));
    }

    // 7. soft safety clip so recorded takes never exceed full scale
    for (int c = 0; c < 2; ++c)
    {
        float* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
        {
            const float a = std::fabs (d[i]);
            if (a > 0.9f) d[i] = std::copysign (0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f), d[i]);
        }
    }
}

// ---------------------------------------------------------------- captures and IRs
void AmpRackProcessor::resolveTones (const ToneTable* table)
{
    // audio thread: find this tone's capture and IR in the loaded set (no allocation)
    curNam = nullptr; curIr = nullptr;
    resolvedGen = table != nullptr ? table->gen : 0;
    if (table == nullptr) return;
    for (auto& t : table->tones)
    {
        if (cur.amp.source == "nam" && t->nam && t->id == cur.amp.nam) curNam = t->nam.get();
        if (cur.cab.source == "ir" && t->ir && t->id == cur.cab.ir) curIr = t->ir.get();
    }
}

void AmpRackProcessor::useTones (const std::vector<RackSettings>& tones)
{
    std::map<juce::String, juce::String> wanted;   // id -> "nam" / "ir"
    for (auto& r : tones)
    {
        if (r.amp.source == "nam" && r.amp.nam.isNotEmpty()) wanted[r.amp.nam] = "nam";
        if (r.cab.source == "ir" && r.cab.ir.isNotEmpty()) wanted[r.cab.ir] = "ir";
    }
    std::vector<std::pair<juce::String, juce::String>> toLoad;
    {
        const juce::ScopedLock sl (toneLock);
        const auto before = loaded.size();
        loaded.erase (std::remove_if (loaded.begin(), loaded.end(), [&] (auto& t) { return wanted.count (t->id) == 0; }), loaded.end());
        for (auto it = states.begin(); it != states.end();)
            it = wanted.count (it->first) == 0 && it->second.first != ToneState::loading ? states.erase (it) : std::next (it);
        for (auto& [id, type] : wanted)
        {
            auto st = states.find (id);
            if (st != states.end() && st->second.first != ToneState::missing && st->second.first != ToneState::failed) continue;
            states[id] = { ToneState::loading, {} };
            toLoad.push_back ({ id, type });
        }
        if (loaded.size() != before) publish();
    }
    for (auto& [id, type] : toLoad)
    {
        ++pendingJobs;
        loader.addJob ([this, id = id, type = type] { loadTone (id, type); --pendingJobs; });
    }
}

void AmpRackProcessor::loadTone (const juce::String& id, const juce::String& type)
{
    auto fail = [&] (ToneState st, const juce::String& why)
    {
        const juce::ScopedLock sl (toneLock);
        states[id] = { st, why };
    };
    const auto file = ToneLibrary::get().fileFor (id);
    if (! file.existsAsFile()) { fail (ToneState::missing, "This tone isn't in your tone library."); return; }

    auto t = std::make_shared<LoadedTone>();
    t->id = id;
    if (type == "nam")
    {
        juce::String err;
        t->nam = NamCapture::load (file, err);
        if (t->nam == nullptr) { fail (ToneState::failed, err); return; }
    }
    else
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0) { fail (ToneState::failed, "Couldn't read the impulse response " + file.getFileName()); return; }
        const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 1.0));   // cabs are short; 1 s is plenty
        juce::AudioBuffer<float> ir (1, len);
        reader->read (&ir, 0, len, 0, true, false);
        t->ir = std::make_unique<juce::dsp::Convolution> (convQueue);
        t->ir->loadImpulseResponse (std::move (ir), reader->sampleRate, juce::dsp::Convolution::Stereo::no,
                                    juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::yes);
    }

    const juce::ScopedLock sl (toneLock);
    auto st = states.find (id);
    if (st == states.end()) return;       // no longer wanted
    if (t->nam) t->nam->prepare (sr, maxBlockSize);
    if (t->ir) t->ir->prepare ({ sr, (juce::uint32) maxBlockSize, 1 });
    loaded.erase (std::remove_if (loaded.begin(), loaded.end(), [&] (auto& x) { return x->id == id; }), loaded.end());
    loaded.push_back (t);
    st->second = { ToneState::ready, {} };
    publish();
}

void AmpRackProcessor::publish()
{
    auto table = std::make_shared<ToneTable>();
    table->gen = nextGen++;
    table->tones = loaded;
    if (published) retired.push_back (published);
    published = table;
    live.store (table.get());
}

void AmpRackProcessor::collectGarbage()
{
    effects.messageThreadTick();
    std::vector<std::shared_ptr<ToneTable>> drop;
    {
        const juce::ScopedLock sl (toneLock);
        const int seen = audioGen.load();
        // tables older than the one the audio thread last picked up are no longer in use
        for (auto it = retired.begin(); it != retired.end();)
            if ((*it)->gen < seen || ! isPrepared()) { drop.push_back (*it); it = retired.erase (it); }
            else ++it;
    }
    // freed here, outside the lock
}

bool AmpRackProcessor::isPrepared() const { return prepared.load(); }

AmpRackProcessor::ToneState AmpRackProcessor::toneState (const juce::String& id, juce::String* message) const
{
    const juce::ScopedLock sl (toneLock);
    auto it = states.find (id);
    if (it == states.end()) return ToneState::none;
    if (message != nullptr) *message = it->second.second;
    return it->second.first;
}

bool AmpRackProcessor::waitForTones (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (pendingJobs.load() > 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (5);
    const juce::ScopedLock sl (toneLock);
    for (auto& [id, st] : states) if (st.first != ToneState::ready) return false;
    return pendingJobs.load() == 0;
}
