// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PowerThrottling.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <atomic>

void endProcessNow() noexcept { TerminateProcess (GetCurrentProcess(), 0); }

bool keepFullSpeedInBackground()
{
    // SetProcessInformation (Windows 8+) with ProcessPowerThrottling (Windows 10 1709+), looked up at
    // run time so RiffForge still starts on Windows that don't have it.
    struct ThrottlingState { ULONG version, controlMask, stateMask; };
    constexpr int processPowerThrottling = 4;
    constexpr ULONG executionSpeed = 0x1, ignoreTimerResolution = 0x4;   // (the timer flag: Windows 11)
    using SetInfo = BOOL (WINAPI*) (HANDLE, int, LPVOID, DWORD);
    auto* k32 = GetModuleHandleW (L"kernel32.dll");
    auto set = k32 != nullptr ? reinterpret_cast<SetInfo> (reinterpret_cast<void*> (GetProcAddress (k32, "SetProcessInformation"))) : nullptr;
    if (set == nullptr) return false;
    // controlMask: what we decide; stateMask 0: those throttlings off
    ThrottlingState s { 1, executionSpeed | ignoreTimerResolution, 0 };
    if (set (GetCurrentProcess(), processPowerThrottling, &s, sizeof (s))) return true;
    s.controlMask = executionSpeed;
    return set (GetCurrentProcess(), processPowerThrottling, &s, sizeof (s)) != FALSE;
}

static std::atomic<int> raised { 0 };
int audioThreadRaised() noexcept { return raised.load(); }

void raiseAudioThread() noexcept
{
    thread_local bool done = false;
    if (done) return;
    done = true;
    bool ok = false;
    // MMCSS "Pro Audio" (avrt.dll, loaded once)
    using AvSet = HANDLE (WINAPI*) (LPCWSTR, LPDWORD);
    static const AvSet avSet = []
    {
        auto* avrt = LoadLibraryW (L"avrt.dll");
        return avrt != nullptr ? reinterpret_cast<AvSet> (reinterpret_cast<void*> (GetProcAddress (avrt, "AvSetMmThreadCharacteristicsW"))) : nullptr;
    }();
    if (avSet != nullptr)
    {
        DWORD task = 0;
        ok = avSet (L"Pro Audio", &task) != nullptr;
    }
    // and no power throttling for this thread (Windows 11: SetThreadInformation, ThreadPowerThrottling = 3)
    struct ThrottlingState { ULONG version, controlMask, stateMask; };
    using SetThreadInfo = BOOL (WINAPI*) (HANDLE, int, LPVOID, DWORD);
    if (auto* k32 = GetModuleHandleW (L"kernel32.dll"))
        if (auto set = reinterpret_cast<SetThreadInfo> (reinterpret_cast<void*> (GetProcAddress (k32, "SetThreadInformation"))))
        {
            ThrottlingState st { 1, 0x1, 0 };
            set (GetCurrentThread(), 3, &st, sizeof (st));
        }
    raised.store (ok ? 1 : -1);
}
