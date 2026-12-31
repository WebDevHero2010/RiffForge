// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Feedback.h"
#include "CloudShare.h"
#include "Http.h"

namespace Feedback
{
juce::String kindId (Kind k) { return k == Kind::bug ? "bug" : k == Kind::idea ? "idea" : "other"; }

juce::String osName()
{
    return juce::SystemStats::getOperatingSystemName() + (juce::SystemStats::isOperatingSystem64Bit() ? " (64-bit)" : " (32-bit)");
}

juce::String appVersion()
{
    auto* app = juce::JUCEApplicationBase::getInstance();
    return app != nullptr ? app->getApplicationVersion() : juce::String (ProjectInfo::versionString);
}

static juce::String channels (const juce::BigInteger& bits, const juce::StringArray& names)
{
    juce::StringArray on;
    for (int i = 0; i < names.size(); ++i)
        if (bits[i]) on.add (names[i]);
    return on.isEmpty() ? juce::String ("none") : on.joinIntoString (", ");
}

Items collect (juce::AudioDeviceManager& dm, int offsetMs, bool calibrated)
{
    using S = juce::SystemStats;
    Items items;
    auto add = [&items] (const char* key, const char* label, juce::var v) { items.push_back ({ key, label, std::move (v) }); };
    add ("audio_driver", "Audio driver", dm.getCurrentAudioDeviceType().isNotEmpty() ? dm.getCurrentAudioDeviceType() : juce::String ("none"));
    const auto setup = dm.getAudioDeviceSetup();
    if (auto* dev = dm.getCurrentAudioDevice())
    {
        add ("audio_device", "Audio device", dev->getName());
        if (setup.inputDeviceName.isNotEmpty() && setup.inputDeviceName != dev->getName())
            add ("input_device", "Input device", setup.inputDeviceName);
        add ("sample_rate", "Sample rate (Hz)", dev->getCurrentSampleRate());
        add ("buffer_size", "Buffer size (samples)", dev->getCurrentBufferSizeSamples());
        add ("bit_depth", "Bit depth", dev->getCurrentBitDepth());
        add ("input_latency", "Input latency (samples)", dev->getInputLatencyInSamples());
        add ("output_latency", "Output latency (samples)", dev->getOutputLatencyInSamples());
        add ("inputs_on", "Inputs on", channels (dev->getActiveInputChannels(), dev->getInputChannelNames()));
        add ("outputs_on", "Outputs on", channels (dev->getActiveOutputChannels(), dev->getOutputChannelNames()));
        add ("xruns", "Dropouts (xruns)", dev->getXRunCount());
    }
    else
    {
        add ("audio_device", "Audio device", "none open");
    }
    add ("latency_offset_ms", "Extra latency offset (ms)", offsetMs);
    add ("latency_calibrated", "Latency calibrated", calibrated);
    add ("cpu", "Processor", S::getCpuModel().isNotEmpty() ? S::getCpuModel() : S::getCpuVendor());
    add ("cpu_threads", "Processor threads", S::getNumCpus());
    add ("memory_mb", "Memory (MB)", S::getMemorySizeInMegabytes());
    if (S::getUserLanguage().isNotEmpty())
        add ("language", "Language", S::getUserLanguage() + (S::getUserRegion().isNotEmpty() ? "-" + S::getUserRegion() : juce::String()));
    return items;
}

juce::String describe (const Items& items)
{
    juce::String r;
    for (auto& i : items)
    {
        juce::String v;
        if (i.value.isBool()) v = (bool) i.value ? "yes" : "no";
        else if (i.value.isDouble() && std::abs ((double) i.value - std::round ((double) i.value)) < 1.0e-9) v = juce::String ((juce::int64) std::llround ((double) i.value));
        else v = i.value.toString();
        r << i.label << ": " << v << "\n";
    }
    return r.trimEnd();
}

juce::String logTail (const juce::File& f, int maxChars)
{
    if (! f.existsAsFile()) return {};
    const auto size = f.getSize();
    juce::FileInputStream in (f);
    if (! in.openedOk()) return {};
    // (read a little more than needed in bytes, since UTF-8 characters can be longer than one)
    const juce::int64 want = juce::jmin (size, (juce::int64) maxChars * 2);
    in.setPosition (size - want);
    juce::MemoryBlock mb;
    in.readIntoMemoryBlock (mb, (size_t) want);
    auto text = juce::String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize());
    if (text.length() > maxChars) text = text.substring (text.length() - maxChars);
    if (size > want || text.length() == maxChars)
        text = text.fromFirstOccurrenceOf ("\n", false, false);   // start at a whole line
    return text;
}

bool validEmail (const juce::String& e)
{
    const auto at = e.indexOfChar ('@');
    if (e.length() < 3 || e.length() > 254 || at < 1 || e.containsAnyOf (" \t\r\n") || e.indexOfChar (at + 1, '@') >= 0) return false;
    const auto domain = e.substring (at + 1);
    const auto dot = domain.lastIndexOfChar ('.');
    return dot > 0 && domain.length() - dot - 1 >= 2;
}

juce::String requestJson (Kind kind, const juce::String& message, const juce::String& email,
                          const juce::String& version, const juce::String& os, const Items& items, const juce::String& log)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("kind", kindId (kind));
    o->setProperty ("message", message.trim().substring (0, maxMessage));
    if (email.trim().isNotEmpty()) o->setProperty ("email", email.trim());
    o->setProperty ("app_version", version);
    o->setProperty ("os", os);
    auto* d = new juce::DynamicObject();
    for (auto& i : items) d->setProperty (i.key, i.value);
    o->setProperty ("diagnostics", juce::var (d));
    if (log.isNotEmpty()) o->setProperty ("log", log);
    return juce::JSON::toString (juce::var (o), true);
}

Result send (const juce::String& json, const juce::String& appKey)
{
    juce::StringArray headers { "Content-Type: application/json", "Accept: application/json",
                                "User-Agent: RiffForge/" + appVersion() };
    if (appKey.isNotEmpty()) headers.add ("Authorization: Bearer " + appKey);
    const auto r = Http::send ("POST", CloudShare::siteUrl() + "/api/app/feedback", headers, json, 30, 64 * 1024);
    if (r.status == 201 || r.status == 200) return { true, {} };
    if (r.status == 0) return { false, "Couldn't reach CloudForge. Check your internet connection and try again." + (r.error.isNotEmpty() ? " (" + r.error + ")" : juce::String()) };
    const auto msg = r.json().getProperty ("error", juce::var()).toString();
    return { false, msg.isNotEmpty() ? msg : "CloudForge couldn't take your feedback (error " + juce::String (r.status) + "). Please try again later." };
}
}
