// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#import <AVFoundation/AVFoundation.h>
#include <JuceHeader.h>
#include "MicAccess.h"

namespace MicAccess
{
Status status()
{
    switch ([AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeAudio])
    {
        case AVAuthorizationStatusAuthorized:    return Status::granted;
        case AVAuthorizationStatusNotDetermined: return Status::undetermined;
        case AVAuthorizationStatusDenied:
        case AVAuthorizationStatusRestricted:
        default:                                 return Status::denied;
    }
}

void request (std::function<void (bool)> done)
{
    const auto current = status();
    if (current != Status::undetermined)
    {
        const bool ok = current == Status::granted;
        juce::MessageManager::callAsync ([done, ok] { done (ok); });
        return;
    }

    auto callback = std::make_shared<std::function<void (bool)>> (std::move (done));
    [AVCaptureDevice requestAccessForMediaType: AVMediaTypeAudio
                             completionHandler: ^(BOOL granted)
    {
        const bool ok = granted == YES;
        juce::MessageManager::callAsync ([callback, ok] { (*callback) (ok); });
    }];
}

void openPrivacySettings()
{
    juce::URL ("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone").launchInDefaultBrowser();
}
}
