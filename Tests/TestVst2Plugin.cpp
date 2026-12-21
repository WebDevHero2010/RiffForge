// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// Minimal VST2 effect used only by the test program, to prove RiffForge-vsthost.exe works.
// Parameter 0 is the gain. Setting parameter 1 to 1 makes it crash while it plays; parameter 2 makes it hang.
// A MIDI note adds its number / 1000 to the block it arrives in.

#include <cstddef>
#include <cstring>
#include <cstdio>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace Vst2
{
struct AEffect;
#include <pluginterfaces/vst2.x/aeffect.h>
#include <pluginterfaces/vst2.x/aeffectx.h>
}
using namespace Vst2;

namespace
{
struct Plugin
{
    AEffect effect {};
    audioMasterCallback host = nullptr;
    float params[3] { 0.5f, 0.0f, 0.0f };
    float note = 0.0f;
    ERect rect { 0, 0, 180, 320 };      // top, left, bottom, right
    HWND window = nullptr;
};
Plugin& self (AEffect* e) { return *static_cast<Plugin*> (e->object); }

void put (void* dest, const char* text) { std::strcpy (static_cast<char*> (dest), text); }

VstIntPtr dispatcher (AEffect* e, int opcode, int index, VstIntPtr value, void* ptr, float)
{
    auto& p = self (e);
    switch (opcode)
    {
        case effClose:              delete &p; return 1;
        case effGetEffectName:
        case effGetProductString:   put (ptr, "RF Test VST2"); return 1;
        case effGetVendorString:    put (ptr, "RiffForge"); return 1;
        case effGetVstVersion:      return 2400;
        case effGetPlugCategory:    return kPlugCategEffect;
        case effGetParamName:       put (ptr, index == 0 ? "Gain" : index == 1 ? "Crash" : "Hang"); return 1;
        case effGetParamDisplay:    std::snprintf (static_cast<char*> (ptr), 8, "%.2f", (double) p.params[index]); return 1;
        case effCanBeAutomated:     return 1;
        case effCanDo:              return std::strcmp (static_cast<const char*> (ptr), "receiveVstMidiEvent") == 0 ? 1 : 0;
        case effGetChunk:           *static_cast<void**> (ptr) = p.params; return sizeof (p.params);
        case effSetChunk:           if (value == sizeof (p.params)) std::memcpy (p.params, ptr, sizeof (p.params)); return 1;
        case effEditGetRect:        *static_cast<ERect**> (ptr) = &p.rect; return 1;
        case effEditOpen:
            p.window = CreateWindowExA (0, "STATIC", "RF Test VST2", WS_CHILD | WS_VISIBLE, 0, 0, 320, 180, static_cast<HWND> (ptr), nullptr, nullptr, nullptr);
            return 1;
        case effEditClose:          if (p.window != nullptr) DestroyWindow (p.window); p.window = nullptr; return 1;
        case effProcessEvents:
        {
            const auto* events = static_cast<const VstEvents*> (ptr);
            for (int i = 0; i < events->numEvents; ++i)
                if (events->events[i]->type == kVstMidiType)
                {
                    const auto* m = reinterpret_cast<const VstMidiEvent*> (events->events[i])->midiData;
                    if ((m[0] & 0xf0) == 0x90) p.note = m[1] / 1000.0f;
                }
            return 1;
        }
        default: return 0;
    }
}

void setParameter (AEffect* e, int i, float v) { if (i >= 0 && i < 3) self (e).params[i] = v; }
float getParameter (AEffect* e, int i) { return i >= 0 && i < 3 ? self (e).params[i] : 0.0f; }

void process (AEffect* e, float** in, float** out, int n)
{
    auto& p = self (e);
    if (p.params[1] > 0.5f) *reinterpret_cast<volatile int*> (8) = 1;
    if (p.params[2] > 0.5f) Sleep (INFINITE);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) out[c][i] = in[c][i] * p.params[0] + p.note;
    p.note = 0.0f;
}
}

extern "C" __declspec (dllexport) AEffect* VSTPluginMain (audioMasterCallback host)
{
    if (host (nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) < 2400) return nullptr;
    auto* p = new Plugin();
    p->host = host;
    auto& e = p->effect;
    e.magic = kEffectMagic;
    e.dispatcher = dispatcher;
    e.setParameter = setParameter;
    e.getParameter = getParameter;
    e.process = process;
    e.processReplacing = process;
    e.numParams = 3;
    e.numInputs = e.numOutputs = 2;
    e.flags = effFlagsHasEditor | effFlagsCanReplacing | effFlagsProgramChunks;
    e.initialDelay = 32;
    e.object = p;
    e.uniqueID = 0x52467432;    // "RFt2"
    e.version = 1;
    return &e;
}
