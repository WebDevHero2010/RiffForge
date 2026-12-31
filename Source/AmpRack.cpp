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
        // pedals (2.4.2): an overdrive pushing a crunchy amp, and a fuzz into a clean one
        auto withPedals = [&v] (const char* name, const char* from, std::vector<PedalSettings> ps, std::function<void (RackSettings&)> f = {})
        {
            for (auto& p : v)
                if (p.first == from) { auto s = p.second; s.pedals = std::move (ps); if (f) f (s); v.insert (v.end() - 1, { name, s }); return; }   // (DI stays last)
        };
        auto pedal = [] (const char* type, float drive, float tone, float level) { PedalSettings p; p.type = type; p.drive = drive; p.tone = tone; p.level = level; return p; };
        withPedals ("Pushed Crunch", "Classic Rock", { pedal ("overdrive", 3, 6, 7) }, [] (RackSettings& r) { r.amp.gain = 5; });
        withPedals ("Fuzz Lead", "Blues Crunch", { pedal ("boost", 2, 6, 5), pedal ("fuzz", 7, 5, 5) }, [] (RackSettings& r) { r.amp.model = "clean"; r.amp.gain = 4; r.delay.on = true; });
        // AMP FORGE chains (2.4.3): a boost in the amp's effects loop, and one amp pushing another
        withPedals ("Loop Boost", "Classic Rock", { pedal ("overdrive", 3, 6, 6) }, [] (RackSettings& r)
        {
            r.amp.gain = 5;
            PedalSettings b; b.type = "boost"; b.drive = 3; b.tone = 5; b.level = 5;   // after the amp: louder, not dirtier (for solos)
            r.addBlock ("pedal", r.chain().indexOf ("cab"), b);
            r.delay.on = true; r.delay.type = "tape"; r.delay.sync = "1/8."; r.delay.mix = 2;
        });
        withPedals ("Amp Stack", "Soaring Lead", {}, [] (RackSettings& r)
        {
            r.amp.model = "clean"; r.amp.gain = 6; r.amp.volume = 7; r.amp.bass = 4; r.amp.treble = 6;   // a clean amp turned up, pushing...
            r.addBlock ("amp2", r.chain().indexOf ("amp") + 1);
            r.amp2.model = "lead"; r.amp2.gain = 4; r.amp2.mid = 6; r.amp2.volume = 6;                     // ...a lead amp
            r.cab.type = "2x12";
            r.moveBlock ("reverb", r.chain().indexOf ("delay"));   // reverb into the delay: washy echoes
        });
        return v;
    }();
    return list;
}

// ---------------------------------------------------------------- AMP FORGE: the chain
namespace
{
// where a block goes in the standard order (pedals between the compressor and the amp, in their order)
double rankOf (const juce::String& id)
{
    if (RackSettings::isPedal (id)) return 2.0 + id.getTrailingIntValue() * 0.01;
    static const std::map<juce::String, double> r { { "gate", 0 }, { "comp", 1 }, { "amp", 3 }, { "amp2", 3.5 }, { "cab", 4 }, { "cab2", 4.5 },
                                                    { "chorus", 5 }, { "delay", 6 }, { "reverb", 7 } };
    auto it = r.find (id);
    return it != r.end() ? it->second : -1.0;
}
const juce::StringArray& singles() { static const juce::StringArray s { "gate", "comp", "amp", "cab", "chorus", "delay", "reverb" }; return s; }
}

juce::StringArray RackSettings::standardChain (int pedalCount)
{
    juce::StringArray c { "gate", "comp" };
    for (int i = 0; i < juce::jmin (pedalCount, PedalSettings::kMax); ++i) c.add ("p" + juce::String (i));
    c.addArray (juce::StringArray { "amp", "cab", "chorus", "delay", "reverb" });
    return c;
}

bool* RackSettings::onFlag (const juce::String& id)
{
    if (id == "gate") return &gate.on;
    if (id == "comp") return &comp.on;
    if (id == "amp") return &amp.on;
    if (id == "amp2") return &amp2.on;
    if (id == "cab") return &cab.on;
    if (id == "cab2") return &cab2.on;
    if (id == "chorus") return &chorus.on;
    if (id == "delay") return &delay.on;
    if (id == "reverb") return &reverb.on;
    if (isPedal (id)) { const int i = id.getTrailingIntValue(); if (i < (int) pedals.size()) return &pedals[(size_t) i].on; }
    return nullptr;
}

bool RackSettings::isOn (const juce::String& id) const { auto* f = const_cast<RackSettings*> (this)->onFlag (id); return f != nullptr && *f; }

juce::StringArray RackSettings::chain() const
{
    const int np = juce::jmin ((int) pedals.size(), PedalSettings::kMax);
    if (order.isEmpty()) return standardChain (np);
    juce::StringArray c;
    for (auto& id : order)
    {
        const bool known = singles().contains (id) || id == "amp2" || id == "cab2" || (isPedal (id) && id.getTrailingIntValue() < np);
        if (known && ! c.contains (id)) c.add (id);
    }
    // put back where it goes: anything switched on that isn't there, and every pedal
    auto insertByRank = [&c] (const juce::String& id)
    {
        const double r = rankOf (id);
        int at = c.size();
        for (int i = 0; i < c.size(); ++i) if (rankOf (c[i]) > r) { at = i; break; }
        c.insert (at, id);
    };
    for (auto& id : singles()) if (! c.contains (id) && isOn (id)) insertByRank (id);
    for (int i = 0; i < np; ++i) if (! c.contains ("p" + juce::String (i))) insertByRank ("p" + juce::String (i));
    // the mono blocks first, then the stereo ones (each keeping its order)
    juce::StringArray mono, stereo;
    for (auto& id : c) (isStereo (id) ? stereo : mono).add (id);
    mono.addArray (stereo);
    return mono;
}

bool RackSettings::isStandard() const
{
    if ((int) pedals.size() > kRackPedals) return false;
    const auto c = chain();
    if (c.contains ("amp2") || c.contains ("cab2")) return false;
    for (int i = 1; i < c.size(); ++i) if (rankOf (c[i]) < rankOf (c[i - 1])) return false;
    return true;
}

void RackSettings::setOrder (const juce::StringArray& c)
{
    // the pedals, renumbered in the order they play (so p0 is always the first)
    std::vector<PedalSettings> ps;
    juce::StringArray out;
    for (auto& id : c)
    {
        if (isPedal (id))
        {
            const int i = id.getTrailingIntValue();
            if (i >= (int) pedals.size()) continue;
            out.add ("p" + juce::String ((int) ps.size()));
            ps.push_back (pedals[(size_t) i]);
        }
        else out.add (id);
    }
    pedals = std::move (ps);
    order = out;
}

bool RackSettings::moveBlock (const juce::String& id, int toIndex)
{
    auto c = chain();
    const int from = c.indexOf (id);
    if (from < 0) return false;
    c.remove (from);
    if (from < toIndex) --toIndex;   // (toIndex: before the block that's there now, as when dropping it)
    toIndex = juce::jlimit (0, c.size(), toIndex);
    // the mono blocks stay before the stereo ones
    int firstStereo = c.size();
    for (int i = 0; i < c.size(); ++i) if (isStereo (c[i])) { firstStereo = i; break; }
    if (isStereo (id) ? toIndex < firstStereo : toIndex > firstStereo) return false;
    c.insert (toIndex, id);
    setOrder (c);
    return true;
}

void RackSettings::removeBlock (const juce::String& id)
{
    auto c = chain();
    if (! c.contains (id)) return;
    if (auto* f = onFlag (id)) *f = false;
    c.removeString (id);
    setOrder (c);   // (a pedal left out of it is gone)
}

juce::StringArray RackSettings::addable() const
{
    juce::StringArray k;
    const auto c = chain();
    if ((int) pedals.size() < PedalSettings::kMax) k.add ("pedal");
    for (auto& id : { "gate", "comp", "amp", "amp2", "cab", "cab2", "chorus", "delay", "reverb" })
        if (! c.contains (id)) k.add (id);
    return k;
}

juce::String RackSettings::addBlock (const juce::String& kind, int atIndex, const PedalSettings& pedal)
{
    if (! addable().contains (kind)) return {};
    auto c = chain();
    juce::String id = kind;
    if (kind == "pedal")
    {
        id = "p" + juce::String ((int) pedals.size());
        pedals.push_back (pedal);
    }
    else if (auto* f = onFlag (kind)) *f = true;
    atIndex = juce::jlimit (0, c.size(), atIndex);
    int firstStereo = c.size();
    for (int i = 0; i < c.size(); ++i) if (isStereo (c[i])) { firstStereo = i; break; }
    atIndex = isStereo (id) ? juce::jmax (atIndex, firstStereo) : juce::jmin (atIndex, firstStereo);
    c.insert (atIndex, id);
    setOrder (c);
    // the id it has now (pedals are renumbered in chain order)
    return order[juce::jlimit (0, order.size() - 1, atIndex)];
}

bool RackSettings::canDuplicate (const juce::String& id) const
{
    const auto c = chain();
    if (! c.contains (id)) return false;
    if (isPedal (id)) return (int) pedals.size() < PedalSettings::kMax;
    if (id == "amp") return ! c.contains ("amp2");
    if (id == "cab") return ! c.contains ("cab2");
    return false;
}

juce::String RackSettings::duplicateBlock (const juce::String& id)
{
    if (! canDuplicate (id)) return {};
    const int at = chain().indexOf (id) + 1;
    if (isPedal (id)) return addBlock ("pedal", at, pedals[(size_t) id.getTrailingIntValue()]);
    if (id == "amp") { amp2 = amp; return addBlock ("amp2", at); }
    cab2 = cab;
    return addBlock ("cab2", at);
}

void RackSettings::removePedal (int index)
{
    if (index < 0 || index >= (int) pedals.size()) return;
    if (order.isEmpty()) { pedals.erase (pedals.begin() + index); return; }
    removeBlock ("p" + juce::String (index));
}

void RackSettings::swapPedals (int a, int b)
{
    if (a < 0 || b < 0 || a >= (int) pedals.size() || b >= (int) pedals.size()) return;
    std::swap (pedals[(size_t) a], pedals[(size_t) b]);   // (the ids in `order` stay where they are, so the two trade places)
}

// ---------------------------------------------------------------- serialization
juce::var RackSettings::toVar() const
{
    auto obj = [] { return new juce::DynamicObject(); };
    auto* root = obj();
    auto* g = obj(); g->setProperty ("on", gate.on); g->setProperty ("threshold", gate.threshold); g->setProperty ("type", gate.type); root->setProperty ("gate", g);
    auto* c = obj(); c->setProperty ("on", comp.on); c->setProperty ("amount", comp.amount); root->setProperty ("comp", c);
    if (! pedals.empty())
    {
        juce::Array<juce::var> ps;
        for (auto& p : pedals) ps.add (p.toVar());
        root->setProperty ("pedals", ps);
    }
    auto ampVar = [&obj] (const AmpBlock& A)
    {
        auto* a = obj(); a->setProperty ("on", A.on); a->setProperty ("model", A.model); a->setProperty ("gain", A.gain); a->setProperty ("bass", A.bass);
        a->setProperty ("mid", A.mid); a->setProperty ("treble", A.treble); a->setProperty ("presence", A.presence); a->setProperty ("volume", A.volume);
        a->setProperty ("source", A.source); if (A.nam.isNotEmpty()) { a->setProperty ("nam", A.nam); a->setProperty ("namName", A.namName); }
        return juce::var (a);
    };
    auto cabVar = [&obj] (const CabBlock& C)
    {
        auto* cb = obj(); cb->setProperty ("on", C.on); cb->setProperty ("type", C.type);
        cb->setProperty ("source", C.source); if (C.ir.isNotEmpty()) { cb->setProperty ("ir", C.ir); cb->setProperty ("irName", C.irName); }
        return juce::var (cb);
    };
    root->setProperty ("amp", ampVar (amp));
    root->setProperty ("cab", cabVar (cab));
    // AMP FORGE (2.4.3): its order, and the second amp and cab when it has them
    if (! order.isEmpty())
    {
        juce::Array<juce::var> o;
        for (auto& id : order) o.add (id);
        root->setProperty ("order", o);
        if (order.contains ("amp2")) root->setProperty ("amp2", ampVar (amp2));
        if (order.contains ("cab2")) root->setProperty ("cab2", cabVar (cab2));
    }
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
    if (auto* ps = v["pedals"].getArray())
        for (auto& p : *ps)
            if ((int) s.pedals.size() < PedalSettings::kMax) s.pedals.push_back (PedalSettings::fromVar (p));
    auto readAmp = [&] (const juce::var& a, AmpBlock& A)
    {
        A.on = b (a, "on", A.on); A.model = str (a, "model", A.model); A.gain = f (a, "gain", A.gain);
        A.bass = f (a, "bass", A.bass); A.mid = f (a, "mid", A.mid); A.treble = f (a, "treble", A.treble);
        A.presence = f (a, "presence", A.presence); A.volume = f (a, "volume", A.volume);
        A.source = str (a, "source", "classic"); A.nam = str (a, "nam", {}); A.namName = str (a, "namName", {});
        if (A.source != "nam" || A.nam.isEmpty()) A.source = "classic";
    };
    auto readCab = [&] (const juce::var& cb, CabBlock& C)
    {
        C.on = b (cb, "on", C.on); C.type = str (cb, "type", C.type);
        if (C.type == "off") { C.on = false; C.type = "4x12"; }
        C.source = str (cb, "source", "classic"); C.ir = str (cb, "ir", {}); C.irName = str (cb, "irName", {});
        if (C.source != "ir" || C.ir.isEmpty()) C.source = "classic";
    };
    readAmp (v["amp"], s.amp);
    readCab (v["cab"], s.cab);
    auto ch = v["chorus"]; s.chorus.on = b (ch, "on", s.chorus.on); s.chorus.rate = f (ch, "rate", s.chorus.rate); s.chorus.depth = f (ch, "depth", s.chorus.depth); s.chorus.mix = f (ch, "mix", s.chorus.mix);
    auto d = v["delay"];  s.delay.on = b (d, "on", s.delay.on); s.delay.time = f (d, "time", s.delay.time); s.delay.feedback = f (d, "feedback", s.delay.feedback);
    s.delay.mix = f (d, "mix", s.delay.mix); s.delay.sync = str (d, "sync", s.delay.sync);
    auto r = v["reverb"]; s.reverb.on = b (r, "on", s.reverb.on); s.reverb.size = f (r, "size", s.reverb.size); s.reverb.mix = f (r, "mix", s.reverb.mix);
    // types (from 1.9.7); anything unknown plays the classic effect
    auto type = [&] (const juce::var& o, const std::vector<RackFx::Type>& types) { const auto t = str (o, "type", "classic"); return RackFx::isType (types, t) ? t : juce::String ("classic"); };
    s.gate.type = type (g, RackFx::gateTypes()); s.chorus.type = type (ch, RackFx::chorusTypes());
    s.delay.type = type (d, RackFx::delayTypes()); s.reverb.type = type (r, RackFx::reverbTypes());
    // AMP FORGE's chain (2.4.3)
    if (auto* o = v["order"].getArray())
    {
        for (auto& id : *o) s.order.add (id.toString());
        if (v.hasProperty ("amp2")) readAmp (v["amp2"], s.amp2);
        if (v.hasProperty ("cab2")) readCab (v["cab2"], s.cab2);
        s.order = s.chain();   // (cleaned up)
    }
    return s;
}

// ---------------------------------------------------------------- processor
AmpRackProcessor::AmpRackProcessor()
    : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Out", juce::AudioChannelSet::stereo(), true))
{
    for (auto& a : amps) a.os = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    pendingPlan = plan = planFor (pending);
}

AmpRackProcessor::Plan AmpRackProcessor::planFor (const RackSettings& s)
{
    Plan p;
    for (auto& id : s.chain())
    {
        if (p.count >= (int) p.stages.size()) break;
        juce::uint8 st = 255;
        if (id == "gate") st = stGate;
        else if (id == "comp") st = stComp;
        else if (RackSettings::isPedal (id)) st = (juce::uint8) (stPedal + id.getTrailingIntValue());
        else if (id == "amp") st = stAmp;
        else if (id == "amp2") st = stAmp + 1;
        else if (id == "cab") st = stCab;
        else if (id == "cab2") st = stCab + 1;
        else if (id == "chorus") st = stChorus;
        else if (id == "delay") st = stDelay;
        else if (id == "reverb") st = stReverb;
        if (st != 255) p.stages[(size_t) p.count++] = st;
    }
    return p;
}

void AmpRackProcessor::setSettings (const RackSettings& s)
{
    const auto newPlan = planFor (s);
    { const juce::SpinLock::ScopedLockType l (lock); pending = s; pendingPlan = newPlan; }
    dirty.store (true);
    // pedals playing captures add resampling delay at rates other than 48 kHz: say so, so takes still line up
    // (riffs switch their rack from the audio thread mid-song: only the message thread tells the host)
    if (prepared.load())
    {
        const int lat = latencyFor (s);
        reportedLatency.store (lat);
        if (lat != getLatencySamples() && juce::MessageManager::existsAndIsCurrentThread()) setLatencySamples (lat);
    }
}

int AmpRackProcessor::latencyFor (const RackSettings& s) const
{
    // every amp in the chain is padded to the same delay (so takes line up whichever amp plays), and
    // pedals playing captures add their resampling
    const auto c = s.chain();
    const int ampsOn = (c.contains ("amp") && s.amp.on ? 1 : 0) + (c.contains ("amp2") && s.amp2.on ? 1 : 0);
    return fixedLatency() * juce::jmax (1, ampsOn) + PedalChain::latencyFor (s.pedals, sr);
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
    for (auto& a : amps)
    {
        a.os->reset();
        a.os->initProcessing ((size_t) juce::jmax (maxBlock, 16));
    }
    osLatency = (int) std::lround (amps[0].os->getLatencyInSamples());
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
    {
        const int lat = latencyFor (getSettings());
        reportedLatency.store (lat);
        setLatencySamples (lat);
    }
    pedalChain.prepare (sr);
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
    // Metal gate: opens in 0.1 ms, holds 12 ms past the last note, closes in 18 ms
    mAtk = 1.0f - std::exp (-1.0f / (float) (sr * 0.0001));
    mRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.018));
    mEnvRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.004));
    metalHoldLen = (int) (sr * 0.012);
    metalKeyHp.set (rf::Biquad::highpass, sr, 70.0, 0.707); metalKeyHp.reset();   // (hum and rumble don't hold it open)
    metalRing.assign ((size_t) juce::nextPowerOfTwo (juce::jmax (maxBlock, 16) + 8192), 0.0f); metalPos = 0; metalEnv = metalGain = 0; metalHold = 0; metalOpen = false;
    cAtk = 1.0f - std::exp (-1.0f / (float) (sr * 0.004));
    cRel = 1.0f - std::exp (-1.0f / (float) (sr * 0.18));
    for (auto& a : amps) for (auto* f : { &a.preHP, &a.preMid, &a.bass, &a.mid, &a.treble, &a.presence }) f->reset();
    for (auto& c : cabs) for (auto* f : { &c.hp, &c.peak, &c.notch, &c.lp, &c.lp2 }) f->reset();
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
        plan = pendingPlan;
        dirty.store (false);
    }
    const auto& s = cur;
    gateThr = dbToGain (s.gate.threshold);
    compThrDb = -8.0f - s.comp.amount * 4.0f;
    compMakeup = dbToGain (s.comp.amount * 1.0f);

    amps[0].set (s.amp, sr);
    amps[1].set (s.amp2, sr);
    cabs[0].set (s.cab, sr);
    cabs[1].set (s.cab2, sr);
    pedalChain.set (s.pedals);
    resolvedGen = -1;   // look the captures / IRs up again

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
    // ---- the mono part of the chain, in its order (AMP FORGE; the standard order otherwise)
    const bool metal = s.gate.on && s.gate.type == "metal" && ! metalRing.empty();
    if (metal) metalGate (in, n);   // (from the clean guitar, before anything changes it)
    juce::FloatVectorOperations::copy (m, in, n);
    int pathLatency = 0, k = 0;
    for (; k < plan.count; ++k)
    {
        const auto st = plan.stages[(size_t) k];
        if (st >= stChorus) break;   // the stereo part starts
        if (st == stGate && s.gate.on)
        {
            if (metal) applyMetal (m, n, pathLatency);
            else if (s.gate.type != "classic") effects.gate (s, m, n);
            else
                for (int i = 0; i < n; ++i)
                {
                    const float a = std::fabs (m[i]);
                    gateEnv += (a > gateEnv ? 1.0f : gEnvRel) * (a - gateEnv);
                    const float target = gateEnv > gateThr ? 1.0f : 0.0f;
                    gateGain += (target > gateGain ? gAtk : gRel) * (target - gateGain);
                    m[i] *= gateGain;
                }
        }
        else if (st == stComp && s.comp.on)
        {
            for (int i = 0; i < n; ++i)
            {
                const float a = std::fabs (m[i]);
                compEnv += (a > compEnv ? cAtk : cRel) * (a - compEnv);
                const float over = gainToDb (compEnv) - compThrDb;
                const float gr = over > 0 ? over * 0.75f : 0.0f;   // 4:1
                m[i] *= dbToGain (-gr) * compMakeup;
            }
        }
        else if (st >= stPedal && st < stPedal + PedalSettings::kMax) pathLatency += pedalChain.processOne (st - stPedal, m, n);
        else if (st == stAmp || st == stAmp + 1) pathLatency += processAmp (st - stAmp, st == stAmp ? s.amp : s.amp2, n);
        else if (st == stCab || st == stCab + 1) processCab (st - stCab, st == stCab ? s.cab : s.cab2, n);
    }

    // the Metal gate again, after the amps and cabs: their hiss and hum stop with the guitar
    if (metal)
    {
        applyMetal (m, n, pathLatency);
        metalPos = (metalPos + n) & ((int) metalRing.size() - 1);
    }

    // the padding that keeps every path at the same latency
    const int pad = juce::jlimit (0, (int) padBuf.size() - 1, reportedLatency.load() - pathLatency);
    const int padMask = (int) padBuf.size() - 1;
    for (int i = 0; i < n; ++i)
    {
        padBuf[(size_t) padPos] = m[i];
        m[i] = padBuf[(size_t) ((padPos - pad) & padMask)];
        padPos = (padPos + 1) & padMask;
    }

    // split to stereo
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    juce::FloatVectorOperations::copy (L, m, n);
    if (R) juce::FloatVectorOperations::copy (R, m, n);
    if (! R) return;

    // ---- the stereo part: chorus, delay and reverb, in their order
    // (the classic delay line keeps ticking, quietly, when it isn't playing, so it never starts with old echoes)
    bool delayTicked = false;
    for (; k < plan.count; ++k)
    {
        const auto st = plan.stages[(size_t) k];
        if (st == stChorus && s.chorus.on)
        {
            if (s.chorus.type != "classic") effects.chorus (s, L, R, n);
            else processChorus (L, R, n);
        }
        else if (st == stDelay)
        {
            const bool classic = s.delay.on && s.delay.type == "classic";
            processDelay (L, R, n, classic);
            delayTicked = true;
            if (s.delay.on && ! classic) effects.delay (s, juce::jmin (2.4f, delaySeconds()), L, R, n);
        }
        else if (st == stReverb && s.reverb.on && ! effects.reverb (s, L, R, n))
        {
            juce::dsp::AudioBlock<float> block (buffer);
            auto sub = block.getSubsetChannelBlock (0, 2).getSubBlock (0, (size_t) n);
            reverb.process (juce::dsp::ProcessContextReplacing<float> (sub));
        }
    }
    if (! delayTicked) processDelay (L, R, n, false);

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

// ---------------------------------------------------------------- the Metal gate
void AmpRackProcessor::metalGate (const float* key, int n) noexcept
{
    const float open = gateThr, close = gateThr * 0.5f;   // closes 6 dB below where it opens: no chatter
    const int mask = (int) metalRing.size() - 1;
    for (int i = 0; i < n; ++i)
    {
        const float a = std::fabs (metalKeyHp.process (key[i]));
        metalEnv += (a > metalEnv ? 1.0f : mEnvRel) * (a - metalEnv);
        if (metalEnv > open) { metalOpen = true; metalHold = metalHoldLen; }
        else if (metalEnv < close && metalOpen && --metalHold <= 0) metalOpen = false;
        const float target = metalOpen ? 1.0f : 0.0f;
        metalGain += (target > metalGain ? mAtk : mRel) * (target - metalGain);
        metalRing[(size_t) ((metalPos + i) & mask)] = metalGain;
    }
}

void AmpRackProcessor::applyMetal (float* m, int n, int latency) const noexcept
{
    // the gain from `latency` samples ago, so it lines up with audio that a stage (NAM, oversampling) delayed
    const int mask = (int) metalRing.size() - 1, lat = juce::jlimit (0, mask - 512, latency);
    for (int i = 0; i < n; ++i) m[i] *= metalRing[(size_t) ((metalPos + i - lat) & mask)];
}

// ---------------------------------------------------------------- the stages
void AmpRackProcessor::AmpStage::set (const AmpBlock& A, double rate)
{
    const auto& m = modelFor (A.model);
    k = m.kBase + A.gain * m.kPerGain;
    kNorm = 1.0f / std::tanh (k);
    asym = m.asym;
    level = 0.32f * m.level * dbToGain ((A.volume - 6.0f) * 3.0f);   // leaves headroom for EQ, cab and effects
    preHP.set (Biquad::highpass, rate, m.hp, 0.707);
    preMid.set (Biquad::peaking, rate, 900, 0.7, m.mid);
    bass.set (Biquad::lowshelf, rate, 110, 0.707, (A.bass - 5) * 2.6);
    mid.set (Biquad::peaking, rate, 750, 0.8, (A.mid - 5) * 2.4);
    treble.set (Biquad::highshelf, rate, 3000, 0.707, (A.treble - 5) * 2.4);
    presence.set (Biquad::highshelf, rate, 6000, 0.707, (A.presence - 5) * 1.8);
    namIn = dbToGain ((A.gain - 5.0f) * 2.4f);
    namOut = dbToGain ((A.volume - 6.0f) * 3.0f);
}

void AmpRackProcessor::CabStage::set (const CabBlock& C, double rate)
{
    const auto& c = cabFor (C.type);
    hp.set (Biquad::highpass, rate, c.hp, 0.707);
    peak.set (Biquad::peaking, rate, c.peakF, 1.0, c.peakG);
    notch.set (Biquad::peaking, rate, c.notchF, 1.2, c.notchG);
    lp.set (Biquad::lowpass, rate, c.lp, c.lpQ);
    lp2.set (Biquad::lowpass, rate, c.lp * 1.4, 0.707);
}

int AmpRackProcessor::processAmp (int which, const AmpBlock& A, int n)
{
    auto& a = amps[(size_t) which];
    if (! A.on || a.blocked) return 0;
    auto* m = mono.getWritePointer (0);
    NamCapture* cap = A.source == "nam" ? a.cap : nullptr;   // null: the classic model (or the capture's still loading)
    int latency = 0;
    if (cap != nullptr)
    {
        juce::FloatVectorOperations::multiply (m, a.namIn, n);
        cap->process (m, n);
        latency = cap->latencySamples();
    }
    else
    {
        // the classic drive stage, 4x oversampled
        for (int i = 0; i < n; ++i) m[i] = a.preMid.process (a.preHP.process (m[i]));
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubBlock (0, (size_t) n);
        auto up = a.os->processSamplesUp (sub);
        auto* u = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float x = juce::jlimit (-1.5f, 1.5f, u[i]);
            x = x + a.asym * x * x;
            u[i] = std::tanh (a.k * x) * a.kNorm;
        }
        a.os->processSamplesDown (sub);
        latency = osLatency;
    }
    // the tone stack
    const float level = cap != nullptr ? a.namOut : a.level;
    for (int i = 0; i < n; ++i) m[i] = a.presence.process (a.treble.process (a.mid.process (a.bass.process (m[i])))) * level;
    return latency;
}

void AmpRackProcessor::processCab (int which, const CabBlock& C, int n)
{
    auto& c = cabs[(size_t) which];
    if (! C.on || c.blocked) return;
    if (C.source == "ir" && c.ir != nullptr)
    {
        juce::dsp::AudioBlock<float> block (mono);
        auto sub = block.getSubBlock (0, (size_t) n);
        c.ir->process (juce::dsp::ProcessContextReplacing<float> (sub));
        return;
    }
    auto* m = mono.getWritePointer (0);   // the classic voicing (or the IR's missing)
    for (int i = 0; i < n; ++i) m[i] = c.lp2.process (c.lp.process (c.notch.process (c.peak.process (c.hp.process (m[i])))));
}

void AmpRackProcessor::processChorus (float* L, float* R, int n)
{
    const int chLen = (int) chBuf.size();
    for (int i = 0; i < n; ++i)
    {
        chBuf[(size_t) chPos] = (L[i] + R[i]) * 0.5f;
        const float lfo = std::sin (2.0f * pi * (float) lfoPhase);
        lfoPhase += lfoInc; if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        auto tap = [&] (float delaySamples)
        {
            float pos = (float) chPos - delaySamples;
            while (pos < 0) pos += (float) chLen;
            const int i0 = (int) pos; const float fr = pos - (float) i0;
            // (i0 % chLen: a pos just under 0 plus chLen can round up to chLen itself, one past the buffer)
            return chBuf[(size_t) (i0 % chLen)] * (1 - fr) + chBuf[(size_t) ((i0 + 1) % chLen)] * fr;
        };
        const float base = (float) sr * 0.012f;
        L[i] += tap (base + chDepth * lfo) * chMix;
        R[i] += tap (base * 1.15f - chDepth * lfo) * chMix;
        chPos = (chPos + 1) % chLen;
    }
}

void AmpRackProcessor::processDelay (float* L, float* R, int n, bool classicOn)
{
    const int dlLen = (int) dlBuf.size();
    for (int i = 0; i < n; ++i)
    {
        const float dt = dlTime.getNextValue() * (float) sr;
        float pos = (float) dlPos - dt;
        while (pos < 0) pos += (float) dlLen;
        const int i0 = (int) pos; const float fr = pos - (float) i0;
        // (i0 % dlLen: a pos just under 0 plus dlLen can round up to dlLen itself, as a float near 124,804 moves in
        // steps of 1/128: that read one sample past the buffer, and played whatever lay there as the echo)
        const float echo = dlBuf[(size_t) (i0 % dlLen)] * (1 - fr) + dlBuf[(size_t) ((i0 + 1) % dlLen)] * fr;
        dlLp += dlLpCoef * (echo - dlLp);
        dlBuf[(size_t) dlPos] = (classicOn ? (L[i] + R[i]) * 0.5f : 0.0f) + dlLp * dlFb;
        dlPos = (dlPos + 1) % dlLen;
        if (classicOn) { L[i] += dlLp * dlMix; R[i] += dlLp * dlMix; }
    }
}

// ---------------------------------------------------------------- captures and IRs
void AmpRackProcessor::resolveTones (const ToneTable* table)
{
    // audio thread: find the captures and IRs in the loaded set (no allocation)
    resolvedGen = table != nullptr ? table->gen : 0;
    auto find = [table] (const juce::String& id, bool ir) -> LoadedTone*
    {
        if (table == nullptr || id.isEmpty()) return nullptr;
        for (auto& t : table->tones) if (t->id == id && (ir ? t->ir != nullptr : t->nam != nullptr)) return t.get();
        return nullptr;
    };
    auto inChain = [this] (juce::uint8 st) { for (int i = 0; i < plan.count; ++i) if (plan.stages[(size_t) i] == st) return true; return false; };
    // A capture or an IR keeps its own state, so it can play in one place only. The amps come first (the
    // second amp is bypassed if it plays the first one's capture), then the pedals in the order they play
    // (a pedal playing a capture that already plays somewhere is bypassed). The same for the cabs' IRs.
    std::array<NamCapture*, 2 + PedalSettings::kMax> used {};
    int nUsed = 0;
    auto taken = [&] (NamCapture* c) { for (int i = 0; i < nUsed; ++i) if (used[(size_t) i] == c) return true; return false; };
    for (int w = 0; w < 2; ++w)
    {
        const auto& A = w == 0 ? cur.amp : cur.amp2;
        auto& a = amps[(size_t) w];
        a.cap = nullptr; a.blocked = false;
        if (! inChain ((juce::uint8) (stAmp + w)) || A.source != "nam") continue;
        if (auto* t = find (A.nam, false))
        {
            if (A.on && taken (t->nam.get())) { a.blocked = true; continue; }
            a.cap = t->nam.get();
            if (A.on) used[(size_t) nUsed++] = a.cap;
        }
    }
    curPedalNam.fill (nullptr);
    for (int k = 0; k < plan.count; ++k)
    {
        const int pi = plan.stages[(size_t) k] - stPedal;
        if (pi < 0 || pi >= juce::jmin ((int) cur.pedals.size(), PedalSettings::kMax) || ! cur.pedals[(size_t) pi].isNam()) continue;
        if (auto* t = find (cur.pedals[(size_t) pi].nam, false))
            if (! taken (t->nam.get())) { curPedalNam[(size_t) pi] = t->nam.get(); if (cur.pedals[(size_t) pi].on) used[(size_t) nUsed++] = t->nam.get(); }
    }
    pedalChain.setCaptures (curPedalNam);
    for (int w = 0; w < 2; ++w)
    {
        const auto& C = w == 0 ? cur.cab : cur.cab2;
        auto& c = cabs[(size_t) w];
        c.ir = nullptr; c.blocked = false;
        if (! inChain ((juce::uint8) (stCab + w)) || C.source != "ir") continue;
        if (auto* t = find (C.ir, true)) c.ir = t->ir.get();
        if (w == 1 && c.ir != nullptr && c.ir == cabs[0].ir && cur.cab.on) { c.ir = nullptr; c.blocked = true; }
    }
}

void AmpRackProcessor::useTones (const std::vector<RackSettings>& tones)
{
    std::map<juce::String, juce::String> wanted;   // id -> "nam" / "ir"
    for (auto& r : tones)
    {
        const auto c = r.chain();
        for (auto* A : { &r.amp, &r.amp2 }) if ((A == &r.amp || c.contains ("amp2")) && A->source == "nam" && A->nam.isNotEmpty()) wanted[A->nam] = "nam";
        for (auto* C : { &r.cab, &r.cab2 }) if ((C == &r.cab || c.contains ("cab2")) && C->source == "ir" && C->ir.isNotEmpty()) wanted[C->ir] = "ir";
        for (auto& p : r.pedals) if (p.isNam()) wanted[p.nam] = "nam";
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
