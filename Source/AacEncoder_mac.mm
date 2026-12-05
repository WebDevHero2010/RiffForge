// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// AAC / M4A export using macOS's built-in encoder (AudioToolbox ExtAudioFile).
#include <AudioToolbox/AudioToolbox.h>
#include "Encoders.h"

bool writeAacPlatform (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, juce::String& err)
{
    f.deleteFile();
    const auto path = f.getFullPathName();
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(),
                                                            (CFIndex) path.getNumBytesAsUTF8(), false);
    AudioStreamBasicDescription dst {};
    dst.mFormatID = kAudioFormatMPEG4AAC;
    dst.mSampleRate = sr;
    dst.mChannelsPerFrame = 2;
    ExtAudioFileRef file = nullptr;
    OSStatus st = ExtAudioFileCreateWithURL (url, kAudioFileM4AType, &dst, nullptr, kAudioFileFlags_EraseFile, &file);
    CFRelease (url);
    if (st != noErr || file == nullptr) { err = "Couldn't create the M4A file (" + juce::String ((int) st) + ")"; return false; }

    AudioStreamBasicDescription client {};
    client.mFormatID = kAudioFormatLinearPCM;
    client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    client.mSampleRate = sr;
    client.mChannelsPerFrame = 2;
    client.mBitsPerChannel = 32;
    client.mBytesPerFrame = 8;
    client.mFramesPerPacket = 1;
    client.mBytesPerPacket = 8;
    st = ExtAudioFileSetProperty (file, kExtAudioFileProperty_ClientDataFormat, sizeof (client), &client);
    if (st != noErr) { ExtAudioFileDispose (file); err = "AAC encoder rejected the audio format"; return false; }

    // 256 kbps
    AudioConverterRef conv = nullptr;
    UInt32 size = sizeof (conv);
    if (ExtAudioFileGetProperty (file, kExtAudioFileProperty_AudioConverter, &size, &conv) == noErr && conv != nullptr)
    {
        UInt32 bitrate = 256000;
        AudioConverterSetProperty (conv, kAudioConverterEncodeBitRate, sizeof (bitrate), &bitrate);
        CFArrayRef config = nullptr;
        ExtAudioFileSetProperty (file, kExtAudioFileProperty_ConverterConfig, sizeof (config), &config);
    }

    const int n = b.getNumSamples(), chunk = 4096;
    std::vector<float> inter ((size_t) chunk * 2);
    const float* inL = b.getReadPointer (0);
    const float* inR = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    for (int pos = 0; pos < n; pos += chunk)
    {
        const int m = juce::jmin (chunk, n - pos);
        for (int i = 0; i < m; ++i) { inter[(size_t) i * 2] = inL[pos + i]; inter[(size_t) i * 2 + 1] = inR[pos + i]; }
        AudioBufferList abl;
        abl.mNumberBuffers = 1;
        abl.mBuffers[0].mNumberChannels = 2;
        abl.mBuffers[0].mDataByteSize = (UInt32) (m * 8);
        abl.mBuffers[0].mData = inter.data();
        st = ExtAudioFileWrite (file, (UInt32) m, &abl);
        if (st != noErr) { ExtAudioFileDispose (file); err = "AAC encoding failed (" + juce::String ((int) st) + ")"; return false; }
    }
    st = ExtAudioFileDispose (file);
    if (st != noErr) { err = "Couldn't finish the M4A file"; return false; }
    return true;
}
