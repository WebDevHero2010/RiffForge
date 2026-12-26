// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Encoders.h"

extern "C"
{
#include <layer3.h>      // shine
}
#include <opusenc.h>     // libopusenc (+ libopus)

namespace Export
{
bool aacAvailable()
{
   #if JUCE_MAC || JUCE_WINDOWS
    return true;
   #else
    return false;
   #endif
}

const std::vector<Info>& formats()
{
    static const std::vector<Info> list = []
    {
        std::vector<Info> v {
            { Format::wav24, "WAV  24-bit",           ".wav",  0.0 },
            { Format::wav16, "WAV  16-bit",           ".wav",  0.0 },
            { Format::flac,  "FLAC  24-bit",          ".flac", 0.0 },
            { Format::mp3,   "MP3  320 kbps",         ".mp3",  44100.0 },
            { Format::opus,  "Opus  192 kbps",        ".opus", 48000.0 },
            { Format::ogg,   "OGG Vorbis",            ".ogg",  44100.0 } };
       #if JUCE_MAC
        v.push_back ({ Format::aac, "AAC / M4A  256 kbps", ".m4a", 44100.0 });
       #elif JUCE_WINDOWS
        v.push_back ({ Format::aac, "AAC / M4A  192 kbps", ".m4a", 44100.0 });
       #endif
        v.push_back ({ Format::wav32, "WAV  32-bit float", ".wav", 0.0 });   // (last, so the saved choice of the others stays put)
        return v;
    }();
    return list;
}

const Info* find (Format f)
{
    for (auto& i : formats()) if (i.format == f) return &i;
    return nullptr;
}

static inline int16_t toS16 (float v)
{
    return (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (v * 32767.0f));
}

// ---------------------------------------------------------------- JUCE-native formats
static bool writeJuce (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, Format fmt, juce::String& err, int oggKbps = 0)
{
    std::unique_ptr<juce::AudioFormat> format;
    if (fmt == Format::flac) format = std::make_unique<juce::FlacAudioFormat>();
    else if (fmt == Format::ogg) format = std::make_unique<juce::OggVorbisAudioFormat>();
    else format = std::make_unique<juce::WavAudioFormat>();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) { err = "Can't write " + f.getFullPathName(); return false; }
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2)
                                                .withBitsPerSample (fmt == Format::wav16 || fmt == Format::ogg ? 16 : fmt == Format::wav32 ? 32 : 24);
    if (fmt == Format::wav32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    if (fmt == Format::ogg)
    {
        const auto q = format->getQualityOptions();
        int index = juce::jmax (0, q.size() - 3);
        if (oggKbps > 0)   // the option nearest that bit rate ("160 kbps")
            for (int i = 0; i < q.size(); ++i)
                if (std::abs (q[i].getIntValue() - oggKbps) < std::abs (q[index].getIntValue() - oggKbps)) index = i;
        opts = opts.withQualityOptionIndex (index);
    }
    auto w = format->createWriterFor (os, opts);
    if (! w) { err = "Couldn't create the " + format->getFormatName() + " writer"; return false; }
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

// ---------------------------------------------------------------- MP3 (shine)
static bool writeMp3 (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, juce::String& err)
{
    shine_config_t cfg {};
    shine_set_config_mpeg_defaults (&cfg.mpeg);
    cfg.wave.channels = PCM_STEREO;
    cfg.wave.samplerate = (int) sr;
    cfg.mpeg.mode = JOINT_STEREO;
    cfg.mpeg.bitr = 320;
    if (shine_check_config (cfg.wave.samplerate, cfg.mpeg.bitr) < 0) { err = "MP3 can't use " + juce::String ((int) sr) + " Hz"; return false; }
    shine_t enc = shine_initialise (&cfg);
    if (! enc) { err = "Couldn't start the MP3 encoder"; return false; }
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (! out.openedOk()) { shine_close (enc); err = "Can't write " + f.getFullPathName(); return false; }

    const int spp = shine_samples_per_pass (enc);
    std::vector<int16_t> L ((size_t) spp), R ((size_t) spp);
    int16_t* data[2] = { L.data(), R.data() };
    const float* inL = b.getReadPointer (0);
    const float* inR = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    const int n = b.getNumSamples();
    for (int pos = 0; pos < n; pos += spp)
    {
        for (int i = 0; i < spp; ++i)
        {
            const int k = pos + i;
            L[(size_t) i] = k < n ? toS16 (inL[k]) : 0;
            R[(size_t) i] = k < n ? toS16 (inR[k]) : 0;
        }
        int written = 0;
        if (auto* bytes = shine_encode_buffer (enc, data, &written); bytes && written > 0) out.write (bytes, (size_t) written);
    }
    int written = 0;
    if (auto* bytes = shine_flush (enc, &written); bytes && written > 0) out.write (bytes, (size_t) written);
    shine_close (enc);
    out.flush();
    return out.getStatus().wasOk();
}

// ---------------------------------------------------------------- Opus (libopusenc)
static bool writeOpus (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, juce::String& err)
{
    if (std::abs (sr - 48000.0) > 0.5) { err = "Opus export expects 48 kHz audio"; return false; }
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (! out.openedOk()) { err = "Can't write " + f.getFullPathName(); return false; }

    OpusEncCallbacks callbacks {
        [] (void* user, const unsigned char* ptr, opus_int32 len) -> int
        { return static_cast<juce::FileOutputStream*> (user)->write (ptr, (size_t) len) ? 0 : 1; },
        [] (void* user) -> int { static_cast<juce::FileOutputStream*> (user)->flush(); return 0; } };
    OggOpusComments* comments = ope_comments_create();
    ope_comments_add (comments, "ENCODER", "RiffForge");
    int e = 0;
    OggOpusEnc* enc = ope_encoder_create_callbacks (&callbacks, &out, comments, 48000, 2, 0, &e);
    if (! enc) { ope_comments_destroy (comments); err = "Couldn't start the Opus encoder (" + juce::String (ope_strerror (e)) + ")"; return false; }
    ope_encoder_ctl (enc, OPUS_SET_BITRATE (192000));

    const int n = b.getNumSamples(), chunk = 4800;
    std::vector<float> inter ((size_t) chunk * 2);
    const float* inL = b.getReadPointer (0);
    const float* inR = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    bool ok = true;
    for (int pos = 0; pos < n && ok; pos += chunk)
    {
        const int m = juce::jmin (chunk, n - pos);
        for (int i = 0; i < m; ++i) { inter[(size_t) i * 2] = inL[pos + i]; inter[(size_t) i * 2 + 1] = inR[pos + i]; }
        ok = ope_encoder_write_float (enc, inter.data(), m) == OPE_OK;
    }
    ok = ope_encoder_drain (enc) == OPE_OK && ok;
    ope_encoder_destroy (enc);
    ope_comments_destroy (comments);
    out.flush();
    if (! ok) err = "Opus encoding failed";
    return ok && out.getStatus().wasOk();
}

bool write (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, Format fmt, juce::String& err)
{
    switch (fmt)
    {
        case Format::mp3:  return writeMp3 (b, sr, f, err);
        case Format::opus: return writeOpus (b, sr, f, err);
        case Format::aac:
            if (! aacAvailable()) { err = "AAC export needs macOS or Windows"; return false; }
            return writeAacPlatform (b, sr, f, err);
        case Format::wav24: case Format::wav16: case Format::wav32: case Format::flac: case Format::ogg:
        default: return writeJuce (b, sr, f, fmt, err);
    }
}

bool writeOgg (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, int kbps, juce::String& err)
{
    return writeJuce (b, sr, f, Format::ogg, err, kbps);
}

const juce::StringArray& endingNames()
{
    static const juce::StringArray n { "Let it ring out (up to 2 s)", "Exactly the song's length (for loops)" };
    return n;
}

int endingLength (const juce::AudioBuffer<float>& b, double sr, juce::int64 musicEnds, Ending e)
{
    if (e == Ending::exactLength) return (int) juce::jlimit<juce::int64> (1, b.getNumSamples(), musicEnds);
    return soundEnds (b, sr, musicEnds);
}

int soundEnds (const juce::AudioBuffer<float>& b, double sr, juce::int64 musicEnds, double room)
{
    const int n = b.getNumSamples();
    const float silent = juce::Decibels::decibelsToGain (tailSilenceDb);
    int last = (int) juce::jlimit<juce::int64> (0, n, musicEnds);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = n; --i >= last;)
            if (std::abs (b.getSample (ch, i)) > silent) { last = i + 1; break; }
    return juce::jmin (n, last + (int) (room * sr));
}

void cutTo (juce::AudioBuffer<float>& b, int length, double sr, bool fade)
{
    length = juce::jlimit (1, juce::jmax (1, b.getNumSamples()), length);
    if (length < b.getNumSamples()) b.setSize (b.getNumChannels(), length, true);
    if (fade)
    {
        const int f = juce::jmin (length, (int) (tailFadeSeconds * sr));
        for (int ch = 0; ch < b.getNumChannels() && f > 1; ++ch)
        {
            b.applyGainRamp (ch, length - f, f - 1, 1.0f, 0.0f);
            b.setSample (ch, length - 1, 0.0f);   // (the very last sample is silent)
        }
    }
}

}

#if ! (JUCE_MAC || JUCE_WINDOWS)
bool writeAacPlatform (const juce::AudioBuffer<float>&, double, const juce::File&, juce::String& err)
{
    err = "AAC export needs macOS or Windows";
    return false;
}
#endif
