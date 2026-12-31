// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <functional>
#include <string>

// 2.4.5: keeps a secret (the CloudForge key) in the system's own password store instead of RiffForge's settings file:
// Windows Credential Manager, the macOS Keychain, or on Linux the Secret Service (GNOME Keyring, KWallet...) when
// libsecret is installed. Text is UTF-8. A computer may have no store, or it may be locked: write then says false
// and read gives nothing. The system may show its own "unlock" window while these wait.
namespace SecretStore
{
    struct Store
    {
        std::function<bool (const std::string& name, const std::string& value)> write;   // true only if it can be read back
        std::function<std::string (const std::string& name)> read;                       // empty: not there
        std::function<void (const std::string& name)> remove;
    };
    Store& store();   // the system's; tests put their own here
}
