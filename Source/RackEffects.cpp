// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "RackEffects.h"
#include "AmpRack.h"

// ---- Airwindows (MIT), see ThirdParty/airwindows
#include "../ThirdParty/airwindows/effects/SoftGate.h"
#include "../ThirdParty/airwindows/effects/DigitalBlack.h"
#include "../ThirdParty/airwindows/effects/Gatelope.h"
#include "../ThirdParty/airwindows/effects/ChorusEnsemble.h"
#include "../ThirdParty/airwindows/effects/StereoChorus.h"
#include "../ThirdParty/airwindows/effects/Vibrato.h"
#include "../ThirdParty/airwindows/effects/TapeDelay2.h"
#include "../ThirdParty/airwindows/effects/Doublelay.h"
#include "../ThirdParty/airwindows/effects/kPlateA.h"
#include "../ThirdParty/airwindows/effects/kGuitarHall2.h"
#include "../ThirdParty/airwindows/effects/Chamber2.h"

// ---- Cloud Seed core (MIT), see ThirdParty/CloudSeedCore. Built here, in one place, with the
// block size it was written to be configured with.
#ifndef BUFFER_SIZE
 #define BUFFER_SIZE 256
#endif
#ifndef MAX_STR_SIZE
 #define MAX_STR_SIZE 32
#endif
#if defined (_MSC_VER)
 #pragma warning (push, 0)
#elif defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Weverything"
#elif defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
 #pragma GCC diagnostic ignored "-Wshadow"
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wfloat-conversion"
 #pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include "../ThirdParty/CloudSeedCore/DSP/ReverbController.h"
#include "../ThirdParty/CloudSeedCore/Programs.h"
#include "../ThirdParty/CloudSeedCore/Parameters.cpp"
#include "../ThirdParty/CloudSeedCore/DSP/Biquad.cpp"
#include "../ThirdParty/CloudSeedCore/DSP/RandomBuffer.cpp"
#if defined (_MSC_VER)
 #pragma warning (pop)
#elif defined (__clang__)
 #pragma clang diagnostic pop
#elif defined (__GNUC__)
 #pragma GCC diagnostic pop
#endif

namespace RackFx
{
const std::vector<Type>& gateTypes()
{
    static const std::vector<Type> t {
        { "classic",  "Classic", "RiffForge's gate: opens fast, closes smoothly" },
        { "soft",     "Soft",    "Fades out gently as you stop, darkening as it goes (Airwindows SoftGate)" },
        { "tight",    "Tight",   "Snaps shut between notes: for fast, chuggy metal (Airwindows DigitalBlack)" },
        { "tone",     "Tone",    "Lets the highs fade before the lows, like a real amp dying away (Airwindows Gatelope)" },
        { "metal",    "Metal",   "For tight, high-gain metal: listens to your clean guitar, snaps shut between chugs and stops, "
                                 "and cleans up after the amp too (a keyed gate)" } };
    return t;
}
const std::vector<Type>& chorusTypes()
{
    static const std::vector<Type> t {
        { "classic",  "Classic",  "RiffForge's stereo chorus" },
        { "ensemble", "Ensemble", "Several voices at once: rich and wide (Airwindows ChorusEnsemble)" },
        { "stereo",   "Stereo",   "A lush, smooth stereo chorus (Airwindows StereoChorus)" },
        { "vibrato",  "Vibrato",  "The pitch wobbles, like a Uni-Vibe or a whammy bar (Airwindows Vibrato)" },
        { "flanger",  "Flanger",  "The jet-plane swoosh (RiffForge)" } };
    return t;
}
const std::vector<Type>& delayTypes()
{
    static const std::vector<Type> t {
        { "classic",  "Digital",   "RiffForge's clean delay, darkening a little as it repeats" },
        { "pingpong", "Ping-Pong", "Echoes bounce between left and right (RiffForge)" },
        { "tape",     "Tape",      "Warm, wobbly repeats that wear away, like a tape echo (Airwindows TapeDelay2)" },
        { "doubler",  "Doubler",   "Two slightly detuned echoes, left and right: thick and wide (Airwindows Doublelay)" } };
    return t;
}
const std::vector<Type>& reverbTypes()
{
    static const std::vector<Type> t {
        { "classic",  "Room",    "RiffForge's room reverb" },
        { "plate",    "Plate",   "A bright, dense studio plate (Airwindows kPlateA)" },
        { "hall",     "Hall",    "A hall made for guitar (Airwindows kGuitarHall2)" },
        { "chamber",  "Chamber", "A warm echo chamber (Airwindows Chamber2)" },
        { "spring",   "Spring",  "The boingy amp spring: surf and clean amps (RiffForge)" },
        { "cloud",    "Cloud",   "Huge, shimmering ambience for swells and pads (Cloud Seed by Ghost Note Audio)" } };
    return t;
}
bool isType (const std::vector<Type>& types, const juce::String& id)
{
    for (auto& t : types) if (id == t.id) return true;
    return false;
}
}

// ================================================================= one Airwindows effect
struct RackEffects::Air
{
    explicit Air (AirwinConsolidatedBase* e) : fx (e) { std::fill (std::begin (p), std::end (p), -1.0f); }
    void prepare (double rate, int block)
    {
        fx->setSampleRate ((float) rate);
        inL.assign ((size_t) block, 0.0f); inR.assign ((size_t) block, 0.0f);
        // the parameters again (the effect works some out from the rate)
        for (int i = 0; i < 8; ++i) if (p[i] >= 0) fx->setParameter (i, p[i]);
    }
    void set (int i, float v) noexcept
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        if (std::abs (p[i] - v) > 1.0e-6f) { p[i] = v; fx->setParameter (i, v); }
    }
    void process (float* L, float* R, int n) noexcept
    {
        const int block = (int) inL.size();
        for (int done = 0; done < n;)
        {
            const int m = juce::jmin (block, n - done);
            std::copy (L + done, L + done + m, inL.begin());
            std::copy (R + done, R + done + m, inR.begin());
            float* in[2] = { inL.data(), inR.data() };
            float* out[2] = { L + done, R + done };
            fx->processReplacing (in, out, m);
            done += m;
        }
    }
    std::unique_ptr<AirwinConsolidatedBase> fx;
    float p[8];
    std::vector<float> inL, inR;
};

// ================================================================= Cloud Seed
struct RackEffects::Cloud
{
    Cloud() : rc (48000)
    {
        static std::once_flag once;
        std::call_once (once, [] { Cloudseed::initPrograms(); });
        // Built from Cloud Seed's Dark Plate, opened up into a long, shimmering space
        for (int i = 0; i < Cloudseed::Parameter::COUNT; ++i) rc.SetParameter (i, Cloudseed::ProgramDarkPlate[i]);
        rc.SetParameter (Cloudseed::Parameter::DryOut, 0.0);       // RiffForge mixes the wet in itself
        rc.SetParameter (Cloudseed::Parameter::EarlyOut, 0.0);
        rc.SetParameter (Cloudseed::Parameter::LateOut, 0.75);
        rc.SetParameter (Cloudseed::Parameter::LateLineModAmount, 0.45);
        rc.SetParameter (Cloudseed::Parameter::LateLineCount, 1.0);
        rc.ClearBuffers();
    }
    Cloudseed::ReverbController rc;
    juce::SpinLock lock;
    std::vector<float> inL, inR, outL, outR;
};

// ================================================================= the rack's extras
RackEffects::RackEffects()
{
    using namespace airwinconsolidated;
    AirwinConsolidatedBase::defaultSampleRate = 48000.0f;
    softGate = std::make_unique<Air> (new SoftGate::SoftGate (0));
    tightGate = std::make_unique<Air> (new DigitalBlack::DigitalBlack (0));
    toneGate = std::make_unique<Air> (new Gatelope::Gatelope (0));
    ensemble = std::make_unique<Air> (new ChorusEnsemble::ChorusEnsemble (0));
    stereoChorus = std::make_unique<Air> (new StereoChorus::StereoChorus (0));
    vibrato = std::make_unique<Air> (new Vibrato::Vibrato (0));
    tape = std::make_unique<Air> (new TapeDelay2::TapeDelay2 (0));
    doubler = std::make_unique<Air> (new Doublelay::Doublelay (0));
    plate = std::make_unique<Air> (new kPlateA::kPlateA (0));
    hall = std::make_unique<Air> (new kGuitarHall2::kGuitarHall2 (0));
    chamber = std::make_unique<Air> (new Chamber2::Chamber2 (0));
    cloud = std::make_unique<Cloud>();
}

RackEffects::~RackEffects() = default;

void RackEffects::prepare (double rate, int block)
{
    sr = rate; maxBlock = juce::jmax (16, block);
    for (auto* a : { softGate.get(), tightGate.get(), toneGate.get(), ensemble.get(), stereoChorus.get(), vibrato.get(),
                     tape.get(), doubler.get(), plate.get(), hall.get(), chamber.get() })
        a->prepare (sr, maxBlock);
    {
        const juce::SpinLock::ScopedLockType sl (cloud->lock);
        cloud->rc.SetSamplerate ((int) std::lround (sr));
        cloud->rc.ClearBuffers();
        for (auto* v : { &cloud->inL, &cloud->inR, &cloud->outL, &cloud->outR }) v->assign ((size_t) maxBlock, 0.0f);
    }
    cloudSizeApplied = -2.0f;
    messageThreadTick();

    flBuf.assign ((size_t) (sr * 0.05) + 4, 0.0f); flPos = 0;
    ppL.assign ((size_t) (sr * 2.6) + 4, 0.0f); ppR.assign (ppL.size(), 0.0f); ppPos = 0;
    const float springMs[] = { 37.1f, 41.3f };
    int k = 0;
    for (auto* s : { &springL, &springR })
    {
        s->ap.fill (0.0f);
        s->line.assign ((size_t) (sr * springMs[k++] / 1000.0) + 2, 0.0f);
        s->pos = 0; s->lp = s->hp = s->hpIn = 0;
    }
    dryL.assign ((size_t) maxBlock, 0.0f); dryR.assign ((size_t) maxBlock, 0.0f);
}

void RackEffects::messageThreadTick()
{
    // Cloud's size re-lays its delay lines, which allocates: never on the audio thread
    const float want = cloudSizeWanted.load();
    if (want < 0 || std::abs (want - cloudSizeApplied) < 0.02f) return;
    const juce::SpinLock::ScopedLockType sl (cloud->lock);
    cloud->rc.SetParameter (Cloudseed::Parameter::LateLineDecay, 0.45 + want * 0.45);
    cloud->rc.SetParameter (Cloudseed::Parameter::LateLineSize, 0.35 + want * 0.4);
    cloudSizeApplied = want;
}

// -------------------------------------------------------------- gate
bool RackEffects::gate (const RackSettings& s, float* mono, int n) noexcept
{
    const auto& t = s.gate.type;
    Air* g = t == "soft" ? softGate.get() : t == "tight" ? tightGate.get() : t == "tone" ? toneGate.get() : nullptr;
    if (g == nullptr) return false;
    const float thr = juce::Decibels::decibelsToGain (s.gate.threshold);   // as a level
    if (g == softGate.get()) { g->set (0, std::pow (thr, 1.0f / 6.0f)); g->set (1, 0.5f); g->set (2, 0.0f); }
    else if (g == tightGate.get()) { g->set (0, std::pow (juce::jmax (0.0f, (thr - 0.00018f) * 3.0f), 0.25f)); g->set (1, 1.0f); }
    else { g->set (0, std::sqrt (thr)); g->set (1, 0.85f); g->set (2, 0.55f); g->set (3, 0.0f); g->set (4, 1.0f); }
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (maxBlock, n - done);
        std::copy (mono + done, mono + done + m, dryR.begin());
        g->process (mono + done, dryR.data(), m);
        done += m;
    }
    return true;
}

// -------------------------------------------------------------- chorus
bool RackEffects::chorus (const RackSettings& s, float* L, float* R, int n) noexcept
{
    const auto& t = s.chorus.type;
    if (t == "classic" || ! RackFx::isType (RackFx::chorusTypes(), t)) return false;
    const float rate = s.chorus.rate / 10.0f, depth = s.chorus.depth / 10.0f, mix = s.chorus.mix / 10.0f;
    if (t == "flanger")
    {
        const int len = (int) flBuf.size();
        const double inc = (0.05 + rate * 0.8) / sr;
        const float base = (float) (sr * 0.0008), sweep = (float) (sr * (0.0005 + depth * 0.0045));
        const float fb = 0.6f;
        for (int i = 0; i < n; ++i)
        {
            const float lfoL = 0.5f + 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * flPhase);
            const float lfoR = 0.5f + 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * flPhase + 1.5707963);
            flPhase += inc; if (flPhase >= 1.0) flPhase -= 1.0;
            auto tap = [&] (float d)
            {
                float pos = (float) flPos - d;
                while (pos < 0) pos += (float) len;
                const int i0 = (int) pos; const float fr = pos - (float) i0;
                // (i0 % len: a pos just under 0 plus len can round up to len itself, one past the buffer)
                return flBuf[(size_t) (i0 % len)] * (1 - fr) + flBuf[(size_t) ((i0 + 1) % len)] * fr;
            };
            const float x = (L[i] + R[i]) * 0.5f;
            const float a = tap (base + sweep * lfoL), b = tap (base + sweep * lfoR);
            flBuf[(size_t) flPos] = x + fb * a;
            flPos = (flPos + 1) % len;
            L[i] = L[i] * (1.0f - 0.3f * mix) + a * mix * 0.8f;
            R[i] = R[i] * (1.0f - 0.3f * mix) + b * mix * 0.8f;
        }
        return true;
    }
    Air* fx = t == "ensemble" ? ensemble.get() : t == "stereo" ? stereoChorus.get() : vibrato.get();
    if (fx == ensemble.get()) { fx->set (0, 0.25f + rate * 0.5f); fx->set (1, 0.25f + depth * 0.5f); fx->set (2, 1.0f); }
    else if (fx == stereoChorus.get()) { fx->set (0, rate); fx->set (1, depth); }
    else { fx->set (0, 0.05f + rate * 0.35f); fx->set (1, depth * 0.5f); fx->set (2, 0.4f); fx->set (3, 0.0f); fx->set (4, 1.0f); }
    const float makeup = fx == ensemble.get() ? 2.0f : 1.0f;   // the ensemble's voices come out quieter
    // fully wet effects: blend with what came in by MIX
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (maxBlock, n - done);
        std::copy (L + done, L + done + m, dryL.begin());
        std::copy (R + done, R + done + m, dryR.begin());
        fx->process (L + done, R + done, m);
        for (int i = 0; i < m; ++i)
        {
            L[done + i] = dryL[(size_t) i] + (L[done + i] * makeup - dryL[(size_t) i]) * mix;
            R[done + i] = dryR[(size_t) i] + (R[done + i] * makeup - dryR[(size_t) i]) * mix;
        }
        done += m;
    }
    return true;
}

// -------------------------------------------------------------- delay
float RackEffects::tapeSpeedFor (float seconds)
{
    // TapeDelay2's "Time" knob sets the tape speed, so its echo time goes as 1 / (A^4 x 25 + 1)
    // of the longest. Measured (Tests.cpp): the longest is 1.84 s (at A = 0).
    const float longest = 1.84f;
    const float ratio = juce::jlimit (1.0f, 26.0f, longest / juce::jmax (0.02f, seconds));
    return std::pow ((ratio - 1.0f) / 25.0f, 0.25f);
}

bool RackEffects::delay (const RackSettings& s, float seconds, float* L, float* R, int n) noexcept
{
    const auto& t = s.delay.type;
    if (t == "classic" || ! RackFx::isType (RackFx::delayTypes(), t)) return false;
    const float fb = s.delay.feedback / 10.0f, mix = s.delay.mix / 10.0f;
    if (t == "pingpong")
    {
        const int len = (int) ppL.size();
        const int d = juce::jlimit (1, len - 2, (int) std::lround (seconds * sr));
        const float g = juce::jmin (0.85f, fb * 0.85f), k = mix * 0.8f;
        const float lpC = 0.35f;
        for (int i = 0; i < n; ++i)
        {
            int rp = ppPos - d; if (rp < 0) rp += len;
            ppLpL += lpC * (ppL[(size_t) rp] - ppLpL);
            ppLpR += lpC * (ppR[(size_t) rp] - ppLpR);
            const float in = (L[i] + R[i]) * 0.5f;
            ppL[(size_t) ppPos] = in + ppLpR * g;   // into the left, then across
            ppR[(size_t) ppPos] = ppLpL * g;
            ppPos = (ppPos + 1) % len;
            L[i] += ppLpL * k; R[i] += ppLpR * k;
        }
        return true;
    }
    if (t == "tape")
    {
        tape->set (0, tapeSpeedFor (seconds));
        tape->set (1, std::sqrt (juce::jmin (0.85f, fb * 0.85f)));
        tape->set (2, 0.5f); tape->set (3, 0.15f); tape->set (4, 0.35f);
        tape->set (5, mix * 0.4f);
        tape->process (L, R, n);
        return true;
    }
    doubler->set (0, 0.55f);
    doubler->set (1, juce::jlimit (0.0f, 0.99f, seconds));
    doubler->set (2, juce::jlimit (0.0f, 0.99f, seconds * 1.33f));
    doubler->set (3, fb * 0.8f);
    doubler->set (4, mix * 0.8f);
    doubler->process (L, R, n);
    return true;
}

// -------------------------------------------------------------- reverb
bool RackEffects::reverb (const RackSettings& s, float* L, float* R, int n) noexcept
{
    const auto& t = s.reverb.type;
    if (t == "classic" || ! RackFx::isType (RackFx::reverbTypes(), t)) return false;
    const float size = s.reverb.size / 10.0f, mix = s.reverb.mix / 10.0f;
    if (t == "plate") { plate->set (0, 1.0f); plate->set (1, size); plate->set (2, 1.0f); plate->set (3, 0.0f); plate->set (4, mix * 0.5f); plate->process (L, R, n); return true; }
    if (t == "hall")
    {
        hall->set (0, juce::jmin (0.9f, 0.25f + size * 0.65f)); hall->set (1, 0.5f); hall->set (2, 0.5f);
        hall->set (3, 0.5f); hall->set (4, 0.5f); hall->set (5, mix * 0.6f);
        hall->process (L, R, n);
        return true;
    }
    if (t == "chamber") { chamber->set (0, 0.15f + size * 0.8f); chamber->set (1, 0.2f + size * 0.6f); chamber->set (2, 0.28f); chamber->set (3, mix * 0.45f); chamber->process (L, R, n); return true; }
    if (t == "spring")
    {
        const float g = 0.55f + size * 0.33f, k = mix * 0.9f;
        const float hpC = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 150.0 / sr));
        const float lpC = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 4200.0 / sr));
        const float aL = 0.62f, aR = 0.59f;
        for (int i = 0; i < n; ++i)
        {
            const float x = (L[i] + R[i]) * 0.5f;
            float outs[2];
            int c = 0;
            for (auto* sp : { &springL, &springR })
            {
                auto& sg = *sp;
                // a little lows out (springs are thin), then around the loop
                sg.hp += hpC * (x - sg.hp);
                const float in = x - sg.hp;
                const int len = (int) sg.line.size();
                sg.lp += lpC * (sg.line[(size_t) sg.pos] - sg.lp);
                float v = in + sg.lp * g;
                const float a = c == 0 ? aL : aR;
                for (auto& st : sg.ap) { const float y = a * v + st; st = v - a * y; v = y; }   // the spring's chirp
                sg.line[(size_t) sg.pos] = v;
                sg.pos = (sg.pos + 1) % len;
                outs[c++] = v;
            }
            L[i] += outs[0] * k * 0.5f;
            R[i] += outs[1] * k * 0.5f;
        }
        return true;
    }
    // cloud
    cloudSizeWanted.store (size);
    const juce::SpinLock::ScopedTryLockType sl (cloud->lock);
    if (! sl.isLocked()) return true;   // its size is being changed right now: dry for one block
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (maxBlock, n - done);
        std::copy (L + done, L + done + m, cloud->inL.begin());
        std::copy (R + done, R + done + m, cloud->inR.begin());
        cloud->rc.Process (cloud->inL.data(), cloud->inR.data(), cloud->outL.data(), cloud->outR.data(), m);
        juce::FloatVectorOperations::addWithMultiply (L + done, cloud->outL.data(), mix * 0.9f, m);
        juce::FloatVectorOperations::addWithMultiply (R + done, cloud->outR.data(), mix * 0.9f, m);
        done += m;
    }
    return true;
}
