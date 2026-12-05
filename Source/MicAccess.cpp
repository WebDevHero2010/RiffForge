// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// Non-Apple platforms don't gate audio input behind a runtime permission prompt.
#include <JuceHeader.h>
#include "MicAccess.h"

namespace MicAccess
{
Status status() { return Status::granted; }

void request (std::function<void (bool)> done)
{
    juce::MessageManager::callAsync ([done] { done (true); });
}

void openPrivacySettings() {}
}
