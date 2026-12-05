// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// AAC / M4A export using Windows' built-in encoder (Media Foundation sink writer).
#include "Encoders.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

namespace
{
template <typename T> struct ComPtr
{
    T* p = nullptr;
    ~ComPtr() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
    operator T*() const { return p; }
};

struct ComScope
{
    bool uninit = false, mfOk = false;
    ComScope()
    {
        const HRESULT hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        uninit = SUCCEEDED (hr);                 // RPC_E_CHANGED_MODE: COM already set up on this thread
        mfOk = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
    }
    ~ComScope()
    {
        if (mfOk) MFShutdown();
        if (uninit) CoUninitialize();
    }
};
}

bool writeAacPlatform (const juce::AudioBuffer<float>& b, double sr, const juce::File& f, juce::String& err)
{
    ComScope com;
    if (! com.mfOk) { err = "Windows Media Foundation isn't available"; return false; }
    f.deleteFile();

    const UINT32 rate = (UINT32) std::lround (sr);
    ComPtr<IMFSinkWriter> writer;
    HRESULT hr = MFCreateSinkWriterFromURL (f.getFullPathName().toWideCharPointer(), nullptr, nullptr, &writer);
    if (FAILED (hr)) { err = "Couldn't create the M4A file"; return false; }

    ComPtr<IMFMediaType> outType;
    MFCreateMediaType (&outType);
    outType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    outType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
    outType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    outType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
    outType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    outType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kbps (the encoder's highest setting)
    DWORD stream = 0;
    hr = writer->AddStream (outType, &stream);
    if (FAILED (hr)) { err = "The Windows AAC encoder rejected the format"; return false; }

    ComPtr<IMFMediaType> inType;
    MFCreateMediaType (&inType);
    inType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    inType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
    inType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    inType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
    inType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    inType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    inType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * 4);
    hr = writer->SetInputMediaType (stream, inType, nullptr);
    if (FAILED (hr)) { err = "The Windows AAC encoder rejected the input"; return false; }
    if (FAILED (writer->BeginWriting())) { err = "Couldn't start writing the M4A file"; return false; }

    const int n = b.getNumSamples(), chunk = 4410;
    const float* inL = b.getReadPointer (0);
    const float* inR = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    LONGLONG time = 0;
    for (int pos = 0; pos < n; pos += chunk)
    {
        const int m = juce::jmin (chunk, n - pos);
        const DWORD bytes = (DWORD) m * 4;
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED (MFCreateMemoryBuffer (bytes, &buffer))) { err = "Out of memory while encoding"; return false; }
        BYTE* data = nullptr;
        buffer->Lock (&data, nullptr, nullptr);
        auto* s16 = reinterpret_cast<int16_t*> (data);
        for (int i = 0; i < m; ++i)
        {
            s16[i * 2]     = (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (inL[pos + i] * 32767.0f));
            s16[i * 2 + 1] = (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (inR[pos + i] * 32767.0f));
        }
        buffer->Unlock();
        buffer->SetCurrentLength (bytes);
        ComPtr<IMFSample> sample;
        MFCreateSample (&sample);
        sample->AddBuffer (buffer);
        const LONGLONG dur = (LONGLONG) m * 10000000LL / rate;
        sample->SetSampleTime (time);
        sample->SetSampleDuration (dur);
        time += dur;
        if (FAILED (writer->WriteSample (stream, sample))) { err = "AAC encoding failed"; return false; }
    }
    if (FAILED (writer->Finalize())) { err = "Couldn't finish the M4A file"; return false; }
    return true;
}
