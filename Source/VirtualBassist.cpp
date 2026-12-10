// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "VirtualBassist.h"
#include "AiDrummer.h"
#include <random>

namespace Bassist
{
// ======================================================================== hear
float lowestPitch (const float* x, int n, double sr, float loHz, float hiHz, float* confidence)
{
    if (confidence) *confidence = 0;
    if (n < 256 || sr <= 0) return 0;
    // zero-padded to ~1.5 Hz resolution: the low E of a bass (41 Hz) and its neighbours are
    // 2.4 Hz apart
    int order = 10;
    while ((1 << order) < juce::jmax (n, (int) (sr / 1.5)) && order < 16) ++order;
    const int size = 1 << order;
    const int use = juce::jmin (n, size);
    std::vector<float> buf ((size_t) size * 2, 0.0f);
    double e = 0;
    for (int i = 0; i < use; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (use - 1));
        buf[(size_t) i] = x[i] * w;
        e += (double) x[i] * x[i];
    }
    if (e / use < 1.0e-9) return 0;   // silence (below -90 dB)
    juce::dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    const double binHz = sr / size;
    const int bins = size / 2;
    std::vector<float> m ((size_t) bins);
    for (int b = 0; b < bins; ++b) m[(size_t) b] = std::sqrt (buf[(size_t) b]);   // compressed, so one loud harmonic doesn't rule

    auto peakAt = [&] (double hz) -> float
    {
        const double c = hz / binHz;
        const int w = juce::jmax (1, (int) std::ceil (c * 0.025));   // +-2.5% (less than half a semitone)
        const int b0 = juce::jmax (1, (int) c - w), b1 = juce::jmin (bins - 1, (int) c + w + 1);
        float best = 0;
        for (int b = b0; b <= b1; ++b) best = juce::jmax (best, m[(size_t) b]);
        return best;
    };
    // Subharmonic summation: a candidate's score is its harmonics' strength, the higher ones
    // counting a little less.
    constexpr int H = 8;
    // ...minus what's halfway between them: a harmonic of the real note picked as the "note"
    // (E4 for a low E2, whose flat harmonics would support it as well) has the real note's other
    // harmonics in its gaps.
    auto score = [&] (double f0)
    {
        double s = 0, w = 1;
        for (int h = 1; h <= H && f0 * h < sr * 0.45; ++h, w *= 0.84)
            s += w * (peakAt (f0 * h) - 0.7 * peakAt (f0 * (h - 0.5)));
        return s;
    };
    // (without the penalty: for checking a chord's root, whose fifth's harmonics sit exactly
    // halfway between its own)
    auto plainScore = [&] (double f0)
    {
        double s = 0, w = 1;
        for (int h = 1; h <= H && f0 * h < sr * 0.45; ++h, w *= 0.84) s += w * peakAt (f0 * h);
        return s;
    };
    std::vector<std::pair<double, double>> cands;   // (score, hz), every 1/10 semitone
    for (double f = loHz; f <= hiHz; f *= std::pow (2.0, 1.0 / 120.0)) cands.push_back ({ score (f), f });
    if (cands.empty()) return 0;
    auto best = *std::max_element (cands.begin(), cands.end());
    std::vector<double> all;
    for (auto& c : cands) all.push_back (c.first);
    std::nth_element (all.begin(), all.begin() + (long) all.size() / 2, all.end());
    const double median = all[all.size() / 2];
    // Refine: each strong harmonic's exact peak (interpolated), divided by its number. The higher
    // ones pin the pitch down far better than the fundamental's wide peak in a short window.
    auto refineOnce = [&] (double f0, double tolerance)
    {
        double sumW = 0, sumF = 0;
        for (int h = 1; h <= H && f0 * h < sr * 0.45; ++h)
        {
            const double c = f0 * h / binHz;
            const int w = juce::jmax (1, (int) std::ceil (c * 0.03));
            int bb = -1; float bm = 0;
            for (int b = juce::jmax (1, (int) c - w); b <= juce::jmin (bins - 2, (int) c + w + 1); ++b)
                if (m[(size_t) b] > bm && m[(size_t) b] >= m[(size_t) b - 1] && m[(size_t) b] >= m[(size_t) b + 1]) { bm = m[(size_t) b]; bb = b; }
            if (bb < 0) continue;
            const double a = m[(size_t) bb - 1], bv = m[(size_t) bb], cv = m[(size_t) bb + 1];
            const double den = a - 2 * bv + cv;
            const double d = std::abs (den) > 1e-12 ? 0.5 * (a - cv) / den : 0.0;
            const double hz = (bb + juce::jlimit (-0.5, 0.5, d)) * binHz / h;
            if (std::abs (std::log2 (hz / f0)) > tolerance) continue;   // too far off: not this harmonic (another note's)
            const double weight = bm * h;
            sumW += weight; sumF += weight * hz;
        }
        return sumW > 0 ? sumF / sumW : f0;
    };
    // first within half a semitone (the search grid's guess can be that far off), then within
    // a sixth of one, so a chord's other notes' harmonics nearby don't pull it sharp or flat
    auto refine = [&] (double f0) { return refineOnce (refineOnce (f0, 0.04), 0.014); };
    double f0 = refine (best.second);
    // A lower note really sounding under it? A fifth below (the root of a power chord, whose
    // fifth has its own full set of harmonics), a third below (a full chord's root under its
    // third), an octave, or an octave and a fifth below (the winner was one of the real note's
    // harmonics). It counts when its own fundamental is there.
    auto strongestHarmonic = [&] (double f)
    {
        float st = 0;
        for (int h = 1; h <= H && f * h < sr * 0.45; ++h) st = juce::jmax (st, peakAt (f * h));
        return st;
    };
    for (int k = 0; k < 3; ++k)
    {
        bool moved = false;
        for (double ratio : { 1.0 / 3.0, 1.0 / 2.0, 2.0 / 3.0, 4.0 / 5.0, 5.0 / 6.0 })   // lowest first: 12th, octave, fifth, major and minor third
        {
            const double f = f0 * ratio;
            if (f < loHz) continue;
            // too close to tell apart in a window this short (a Hann window's peak is about
            // 2 / length wide): it would just be f0's own peak spilling over
            if (f0 - f < 2.5 * sr / use) continue;
            const float need = ratio > 0.7 ? 0.4f : 0.2f;   // a third below is easily faked by stray low sound: needs more
            if (peakAt (f) >= need * strongestHarmonic (f) && peakAt (f) >= need * peakAt (f0) && plainScore (f) > 0.5 * plainScore (f0))
            { f0 = refine (f); moved = true; break; }
        }
        if (! moved) break;
    }
    // An octave too low? (a "root" whose own fundamental is missing, supported only by the real
    // note's harmonics.) A power chord's implied root is like that too, but its note name is
    // the same, which is what a bassist needs.
    for (int k = 0; k < 2; ++k)
    {
        if (peakAt (f0) < 0.2f * strongestHarmonic (f0) && 2 * f0 <= hiHz && score (2 * f0) > 0.6 * best.first) f0 = refine (f0 * 2);
        else break;
    }
    if (confidence) *confidence = (float) juce::jlimit (0.0, 1.0, (best.first / juce::jmax (1.0e-9, std::abs (median) + 0.15 * best.first) - 1.3) / 2.5);
    f0 = refine (f0);
    return (float) f0;
}

std::vector<HeardNote> hear (const juce::AudioBuffer<float>& audio, double sr, double stepSeconds, int numSteps, double startSeconds)
{
    std::vector<HeardNote> out;
    if (numSteps <= 0 || sr <= 0 || audio.getNumSamples() == 0) return out;
    const auto onsets = AiDrummer::detect (audio, sr, stepSeconds, numSteps, startSeconds);
    const int start = juce::jmax (0, (int) std::lround (startSeconds * sr));
    const int total = audio.getNumSamples() - start;
    if (total <= 0) return out;
    std::vector<float> mono ((size_t) total, 0.0f);
    for (int c = 0; c < audio.getNumChannels(); ++c)
    {
        auto* d = audio.getReadPointer (c, start);
        for (int i = 0; i < total; ++i) mono[(size_t) i] += d[i] / (float) audio.getNumChannels();
    }
    auto timeOf = [&] (int s) { return (s + onsets.offset[(size_t) s]) * stepSeconds; };
    auto level = [&] (double t0, double t1)
    {
        const int a = juce::jlimit (0, total, (int) (t0 * sr)), b = juce::jlimit (0, total, (int) (t1 * sr));
        double e = 0;
        for (int i = a; i < b; ++i) e += (double) mono[(size_t) i] * mono[(size_t) i];
        return b > a ? std::sqrt (e / (b - a)) : 0.0;
    };
    std::vector<int> starts;
    for (int s = 0; s < numSteps; ++s) if (onsets.strength[(size_t) s] > 0) starts.push_back (s);
    for (size_t k = 0; k < starts.size(); ++k)
    {
        const int s = starts[k];
        const int next = k + 1 < starts.size() ? starts[k + 1] : numSteps;
        const double t = timeOf (s), tNext = k + 1 < starts.size() ? timeOf (next) : numSteps * stepSeconds;
        // listen past the pick's attack, before the next note
        double a = t + 0.03, b = juce::jmin (tNext - 0.005, t + 0.35);
        if (b - a < 0.045) { a = t + 0.008; b = juce::jmin (tNext - 0.002, t + 0.35); }
        HeardNote h;
        h.step = s;
        h.strength = onsets.strength[(size_t) s];
        const int ia = juce::jlimit (0, total, (int) (a * sr)), ib = juce::jlimit (0, total, (int) (b * sr));
        float conf = 0;
        const float hz = ib - ia > 256 ? lowestPitch (mono.data() + ia, ib - ia, sr, 38.0f, 420.0f, &conf) : 0.0f;
        if (hz > 0 && conf > 0.08f)
        {
            h.pitch = 69.0f + 12.0f * std::log2 (hz / 440.0f);
            h.confidence = conf;
        }
        // held until the next note, or until it dies away (a palm-muted chug is short)
        const double peak = level (t, t + juce::jmin (0.06, tNext - t));
        int len = 1;
        while (s + len < next)
        {
            const double l = level ((s + len) * stepSeconds, (s + len + 1) * stepSeconds);
            if (l < peak * 0.12) break;
            ++len;
        }
        h.length = len;
        out.push_back (h);
    }
    return out;
}

std::vector<HeardNote> combine (const std::vector<std::vector<HeardNote>>& layers, int numSteps)
{
    std::vector<HeardNote> byStep ((size_t) juce::jmax (0, numSteps));
    std::vector<bool> has ((size_t) juce::jmax (0, numSteps), false);
    for (auto& layer : layers)
        for (auto& h : layer)
        {
            if (h.step < 0 || h.step >= numSteps) continue;
            auto& cur = byStep[(size_t) h.step];
            if (! has[(size_t) h.step]) { cur = h; has[(size_t) h.step] = true; continue; }
            // the lowest pitched note wins (the bass follows the bottom of the band)
            if (h.pitch > 0 && (cur.pitch <= 0 || h.pitch < cur.pitch - 0.5f)) { auto st = juce::jmax (cur.strength, h.strength); cur = h; cur.strength = st; }
            else { cur.strength = juce::jmax (cur.strength, h.strength); cur.length = juce::jmax (cur.length, h.length); }
        }
    std::vector<HeardNote> out;
    for (int s = 0; s < numSteps; ++s) if (has[(size_t) s]) out.push_back (byStep[(size_t) s]);
    // a note lasts until the next one at most
    for (size_t k = 0; k + 1 < out.size(); ++k) out[k].length = juce::jmin (out[k].length, out[k + 1].step - out[k].step);
    return out;
}

bool isBassLayer (const Project& p, int layer)
{
    return layer >= 0 && layer < p.numTracks() && p.tracks[(size_t) layer].name.containsIgnoreCase ("bass");
}

std::vector<HeardNote> listen (const Project& p, const Riff& r, int layer, int maxBars)
{
    const int bars = juce::jmin (r.bars, maxBars);
    const int steps = r.beatsPerBar * 4 * bars;
    const double stepSeconds = 60.0 / juce::jmax (1, r.bpm) / 4.0;
    std::vector<std::vector<HeardNote>> heard;
    for (int i = 0; i < (int) r.takes.size(); ++i)
    {
        if ((layer >= 0 && i != layer) || r.takes[(size_t) i].isEmpty()) continue;
        if (layer < 0 && isBassLayer (p, i)) continue;   // all layers: the guitars, not a bass that's already there
        auto t = p.takes.find (r.takes[(size_t) i]);
        if (t == p.takes.end() || t->second.audio == nullptr) continue;
        heard.push_back (hear (*t->second.audio, t->second.sampleRate, stepSeconds, steps));
    }
    return combine (heard, steps);
}

// ======================================================================== write
const std::vector<StyleInfo>& styles()
{
    static const std::vector<StyleInfo> s {
        { Style::followRiff,  "Follow the riff", "Doubles your riff an octave down, note for note: the classic rock and metal bass" },
        { Style::rootEighths, "Root eighths",    "Driving 8th notes on each chord's root: punk, hard rock, pop-punk" },
        { Style::lockToKick,  "Lock to the kick", "Plays the root with every kick drum, so bass and drums hit as one" },
        { Style::longNotes,   "Long notes",      "One held note per chord: ballads, slow and spacious parts" },
        { Style::groove,      "Groove",          "Roots with octaves, fifths and passing notes: funk, disco, blues" } };
    return s;
}

Style styleFromName (const juce::String& n)
{
    for (auto& s : styles()) if (n == s.name) return s.style;
    return Style::followRiff;
}

// Notes heard without a clear pitch (often the first hit of a new chord, with the old one
// still ringing) take the next clear note's pitch if it's within an 8th, else the last one's.
static std::vector<HeardNote> settle (const std::vector<HeardNote>& heard)
{
    constexpr float clear = 0.3f;
    auto out = heard;
    float last = 0;
    for (size_t k = 0; k < out.size(); ++k)
    {
        float next = 0, nextConf = 0;
        for (size_t j = k + 1; j < out.size() && out[j].step - out[k].step <= 2; ++j)
            if (out[j].pitch > 0 && out[j].confidence >= clear) { next = out[j].pitch; nextConf = out[j].confidence; break; }
        // A semitone from its neighbour, less sure than the next note: a slide into that note, or
        // the last chord still ringing under the new one. (A real chromatic run is heard clearly.)
        auto semitone = [] (float a, float b) { return a > 0 && b > 0 && std::abs (std::lround (a) - std::lround (b)) == 1; };
        const bool slide = out[k].pitch > 0 && out[k].confidence < 0.8f && next > 0 && nextConf > out[k].confidence + 0.15f
                           && (semitone (out[k].pitch, next) || semitone (out[k].pitch, last));
        if (out[k].pitch > 0 && out[k].confidence >= clear && ! slide) { last = out[k].pitch; continue; }
        if (next > 0) out[k].pitch = next;
        else if (last > 0) out[k].pitch = last;
        if (out[k].pitch > 0) last = out[k].pitch;
        // else: keep its own (unclear) guess, the best there is
    }
    return out;
}

std::vector<int> roots (const std::vector<HeardNote>& heardIn, int numSteps)
{
    const auto heard = settle (heardIn);
    // each 8th's root: the pitch class that sounds most in it (how hard x how long x how clear)
    std::vector<int> r ((size_t) juce::jmax (0, numSteps), -1);
    int cur = -1;
    for (int s = 0; s < numSteps; s += 2)
    {
        std::array<float, 12> weight {};
        bool any = false;
        for (auto& h : heard)
            if (h.step >= s && h.step < s + 2 && h.pitch > 0)
            {
                const int pc = ((int) std::lround (h.pitch) % 12 + 12) % 12;
                weight[(size_t) pc] += (0.3f + h.strength) * (float) h.length * (0.3f + h.confidence);
                any = true;
            }
        if (any) cur = (int) (std::max_element (weight.begin(), weight.end()) - weight.begin());
        for (int k = s; k < s + 2 && k < numSteps; ++k) r[(size_t) k] = cur;
    }
    // before the first pitched note: that note's root (a pickup is played on the chord it leads into)
    int first = -1;
    for (int v : r) if (v >= 0) { first = v; break; }
    for (auto& v : r) if (v < 0) v = first;
    return r;
}

juce::String noteName (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
}

std::optional<BassPart> write (const std::vector<HeardNote>& heardIn, int beats, int bars, const Options& o, juce::String& error)
{
    if (beats < 1 || bars < 1) { error = "This riff has no length"; return {}; }
    const int useBars = juce::jmin (bars, o.maxBars);
    const int spb = beats * 4, steps = spb * useBars;
    std::vector<HeardNote> heard;
    for (auto& h : settle (heardIn)) if (h.step >= 0 && h.step < steps) heard.push_back (h);
    int pitched = 0;
    for (auto& h : heard) pitched += h.pitch > 0;
    if (pitched == 0) { error = "Couldn't hear any notes in this riff. Record a layer first, or pick another one to listen to."; return {}; }

    std::mt19937 rng ((uint32_t) o.seed);
    std::uniform_real_distribution<float> uni (0.0f, 1.0f);
    const auto root = roots (heard, steps);
    // a root's bass note: the lowest octave of it the instrument has (where a bassist plays roots)
    const int low = o.lowest + 12 * o.octave;
    auto bassRoot = [&] (int pc) { int p = low + (((pc - low) % 12) + 12) % 12; return p; };
    // a riff's own note, an octave down, kept in the bass's range
    auto bassOf = [&] (float guitar) { int p = (int) std::lround (guitar) - 12 + 12 * o.octave; while (p < low) p += 12; while (p > low + 24) p -= 12; return p; };
    // drummer's kicks, where there are any
    std::vector<int> kickVel ((size_t) steps, 0);
    if (o.drums != nullptr && o.drums->enabled && o.drums->length() > 0 && o.drums->stepsPerBar() == spb)
        for (int s = 0; s < steps; ++s) kickVel[(size_t) s] = o.drums->pattern[Lane::kick][(size_t) (s % o.drums->length())];
    auto vel = [&] (int s, float strength)
    {
        int v = 78 + (int) std::lround (strength * 34.0f);
        if (s % spb == 0) v += 8;            // the one
        else if (s % 4 == 0) v += 3;         // on the beat
        if (kickVel[(size_t) s]) v += 6;     // with the kick
        return (uint8_t) juce::jlimit (40, 127, v + (int) std::lround ((uni (rng) - 0.5f) * 8.0f));
    };

    BassPart part;
    part.enabled = true;
    part.bars = useBars;
    part.stepsPerBar = spb;
    for (auto& s : styles()) if (s.style == o.style) part.style = s.name;
    auto add = [&] (int step, int len, int pitch, uint8_t v)
    {
        len = juce::jlimit (1, steps - step, len);
        if (step < 0 || step >= steps || pitch < 0 || pitch > 127) return;
        part.notes.push_back ({ step, len, pitch, v });
    };

    switch (o.style)
    {
        case Style::followRiff:
        {
            for (size_t k = 0; k < heard.size(); ++k)
            {
                const auto& h = heard[k];
                const int pitch = h.pitch > 0 ? bassOf (h.pitch) : (root[(size_t) h.step] >= 0 ? bassRoot (root[(size_t) h.step]) : -1);
                // a chug that dies quickly stays short; a ringing note is held (a touch short of the next)
                add (h.step, h.length, pitch, vel (h.step, h.strength));
            }
            break;
        }
        case Style::rootEighths:
            for (int s = 0; s < steps; s += 2)
            {
                if (root[(size_t) s] < 0) continue;
                int p = bassRoot (root[(size_t) s]);
                // now and then an octave jump on an off-beat 8th, as a bassist does to keep it moving
                if (s % 4 == 2 && uni (rng) < 0.25f * o.variation) p += 12;
                add (s, 2, p, vel (s, 0.7f));
            }
            break;
        case Style::lockToKick:
        {
            std::vector<int> hits;
            for (int s = 0; s < steps; ++s) if (kickVel[(size_t) s]) hits.push_back (s);
            if (hits.empty()) for (int s = 0; s < steps; s += 4) hits.push_back (s);   // no drums: on the beat
            if (hits.front() != 0) hits.insert (hits.begin(), 0);
            for (size_t k = 0; k < hits.size(); ++k)
            {
                const int s = hits[k], next = k + 1 < hits.size() ? hits[k + 1] : steps;
                if (root[(size_t) s] < 0) continue;
                add (s, juce::jmin (next - s, 4), bassRoot (root[(size_t) s]), vel (s, 0.75f));
            }
            break;
        }
        case Style::longNotes:
        {
            int s = 0;
            while (s < steps)
            {
                if (root[(size_t) s] < 0) { ++s; continue; }
                int e = s + 1;
                // held until the root changes or the bar ends (a new bar: played again)
                while (e < steps && root[(size_t) e] == root[(size_t) s] && e % spb != 0) ++e;
                // a quick passing note in the riff doesn't move a long-notes bass
                add (s, e - s, bassRoot (root[(size_t) s]), vel (s, 0.6f));
                s = e;
            }
            break;
        }
        case Style::groove:
            for (int s = 0; s < steps; s += 2)
            {
                if (root[(size_t) s] < 0) continue;
                const int r = bassRoot (root[(size_t) s]);
                const int nextRoot = s + 2 < steps ? root[(size_t) s + 2] : root[0];
                const bool beat = s % 4 == 0;
                int p = r;
                if (! beat)
                {
                    // the "and": octave or fifth, or a step into the next chord
                    const float u = uni (rng);
                    if (nextRoot >= 0 && nextRoot != root[(size_t) s] && u < 0.3f + 0.5f * o.variation)
                    {
                        const int target = bassRoot (nextRoot);
                        p = target + (target > r ? -1 : 1);   // chromatic approach
                    }
                    else p = u < 0.55f ? r + 12 : r + 7;
                }
                add (s, beat ? 2 : 1, p, vel (s, beat ? 0.8f : 0.55f));
                // busier: a ghosted 16th before the next beat
                if (! beat && s + 1 < steps && uni (rng) < 0.35f * o.variation) add (s + 1, 1, r, (uint8_t) 58);
            }
            break;
    }
    std::sort (part.notes.begin(), part.notes.end(), [] (auto& a, auto& b) { return a.step < b.step; });
    // one note at a time (a bassist's monophonic line): each ends where the next begins
    for (size_t k = 0; k + 1 < part.notes.size(); ++k)
        part.notes[k].length = juce::jmax (1, juce::jmin (part.notes[k].length, part.notes[k + 1].step - part.notes[k].step));
    if (part.notes.empty()) { error = "Couldn't write a bass line for this riff"; return {}; }
    return part;
}
}
