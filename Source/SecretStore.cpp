// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SecretStore.h"
#include <type_traits>

#if defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <wincred.h>
 #ifdef _MSC_VER
  #pragma comment (lib, "Advapi32.lib")
 #endif
#elif defined (__APPLE__)
 #include <Security/Security.h>
#else
 #include <dlfcn.h>
#endif

namespace SecretStore
{
#if defined (_WIN32)
static std::wstring target (const std::string& name)
{
    const std::string s = "RiffForge/" + name;   // (names are plain ASCII)
    return { s.begin(), s.end() };
}

static bool put (const std::string& name, const std::string& value)
{
    auto t = target (name);
    std::wstring user = L"RiffForge";
    CREDENTIALW c {};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = t.data();
    c.UserName = user.data();
    c.CredentialBlob = reinterpret_cast<LPBYTE> (const_cast<char*> (value.data()));
    c.CredentialBlobSize = (DWORD) value.size();
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;   // (this computer only: it doesn't roam with the Windows account)
    return CredWriteW (&c, 0) != FALSE;
}

static std::string get (const std::string& name)
{
    PCREDENTIALW c = nullptr;
    if (! CredReadW (target (name).c_str(), CRED_TYPE_GENERIC, 0, &c) || c == nullptr) return {};
    std::string s;
    if (c->CredentialBlob != nullptr) s.assign (reinterpret_cast<const char*> (c->CredentialBlob), c->CredentialBlobSize);
    CredFree (c);
    return s;
}

static void drop (const std::string& name) { CredDeleteW (target (name).c_str(), CRED_TYPE_GENERIC, 0); }

#elif defined (__APPLE__)
static CFMutableDictionaryRef makeItem (const std::string& name)
{
    auto d = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    auto account = CFStringCreateWithCString (nullptr, name.c_str(), kCFStringEncodingUTF8);
    CFDictionarySetValue (d, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue (d, kSecAttrService, CFSTR ("RiffForge"));
    CFDictionarySetValue (d, kSecAttrAccount, account);
    CFRelease (account);
    return d;
}

static void drop (const std::string& name)
{
    auto item = makeItem (name);
    SecItemDelete (item);
    CFRelease (item);
}

static bool put (const std::string& name, const std::string& value)
{
    drop (name);   // (a new item, not a change to the old one: that could belong to an earlier version of RiffForge, and ask)
    auto item = makeItem (name);
    auto data = CFDataCreate (nullptr, reinterpret_cast<const UInt8*> (value.data()), (CFIndex) value.size());
    CFDictionarySetValue (item, kSecValueData, data);
    const auto result = SecItemAdd (item, nullptr);
    CFRelease (data);
    CFRelease (item);
    return result == errSecSuccess;
}

static std::string get (const std::string& name)
{
    auto item = makeItem (name);
    CFDictionarySetValue (item, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue (item, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef found = nullptr;
    std::string s;
    if (SecItemCopyMatching (item, &found) == errSecSuccess && found != nullptr)
    {
        if (CFGetTypeID (found) == CFDataGetTypeID())
        {
            auto data = static_cast<CFDataRef> (found);
            s.assign (reinterpret_cast<const char*> (CFDataGetBytePtr (data)), (size_t) CFDataGetLength (data));
        }
        CFRelease (found);
    }
    CFRelease (item);
    return s;
}

#else
// libsecret, if it's installed: loaded when first needed, so RiffForge doesn't depend on it.
namespace
{
    struct Schema   // (libsecret's SecretSchema)
    {
        const char* name; int flags;
        struct { const char* name; int type; } attributes[32];
        int reserved; void* reserved1; void* reserved2; void* reserved3; void* reserved4; void* reserved5; void* reserved6; void* reserved7;
    };
    const Schema schema { "io.thecloudforge.RiffForge", 0, { { "name", 0 }, { nullptr, 0 } }, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };

    struct Lib
    {
        int   (*store) (const Schema*, const char* collection, const char* label, const char* password, void* cancellable, void** error, ...) = nullptr;
        char* (*lookup) (const Schema*, void* cancellable, void** error, ...) = nullptr;
        int   (*clear) (const Schema*, void* cancellable, void** error, ...) = nullptr;
        void  (*freePassword) (char*) = nullptr;
        void  (*freeError) (void*) = nullptr;
        bool ok = false;

        Lib()
        {
            auto* h = dlopen ("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);   // (never closed: GLib can't be unloaded)
            if (h == nullptr) return;
            auto load = [h] (auto& f, const char* symbol) { f = reinterpret_cast<std::remove_reference_t<decltype (f)>> (dlsym (h, symbol)); return f != nullptr; };
            ok = load (store, "secret_password_store_sync") && load (lookup, "secret_password_lookup_sync") && load (clear, "secret_password_clear_sync")
              && load (freePassword, "secret_password_free") && load (freeError, "g_error_free");
        }
    };
    const Lib& lib() { static const Lib l; return l; }
}

static bool put (const std::string& name, const std::string& value)
{
    if (! lib().ok) return false;
    void* error = nullptr;
    const int done = lib().store (&schema, nullptr, "RiffForge: CloudForge", value.c_str(), nullptr, &error, "name", name.c_str(), (const char*) nullptr);
    if (error != nullptr) { lib().freeError (error); return false; }
    return done != 0;
}

static std::string get (const std::string& name)
{
    if (! lib().ok) return {};
    void* error = nullptr;
    auto* found = lib().lookup (&schema, nullptr, &error, "name", name.c_str(), (const char*) nullptr);
    if (error != nullptr) lib().freeError (error);
    if (found == nullptr) return {};
    std::string s (found);
    lib().freePassword (found);
    return s;
}

static void drop (const std::string& name)
{
    if (! lib().ok) return;
    void* error = nullptr;
    lib().clear (&schema, nullptr, &error, "name", name.c_str(), (const char*) nullptr);
    if (error != nullptr) lib().freeError (error);
}
#endif

Store& store()
{
    static Store s { [] (const std::string& name, const std::string& value) { return put (name, value) && get (name) == value; }, get, drop };
    return s;
}
}
