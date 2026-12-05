// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <functional>

// Microphone / audio-input permission.
// On macOS this asks the system once (AVFoundation) before any input device is opened, so the
// user sees a single prompt instead of one per device open. Elsewhere it is always "granted".
namespace MicAccess
{
    enum class Status { granted, denied, undetermined };

    Status status();

    // Shows the system prompt if needed. `done` is always called on the message thread.
    void request (std::function<void (bool granted)> done);

    // Opens the OS privacy settings page for the microphone (macOS only).
    void openPrivacySettings();
}
