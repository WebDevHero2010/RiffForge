// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Http.h"
#if JUCE_LINUX || JUCE_BSD
 #include <sys/stat.h>
#endif

namespace Http
{
static const char* kAgent = "RiffForge";

juce::String formEncode (const juce::StringPairArray& form)
{
    juce::StringArray parts;
    for (auto& k : form.getAllKeys()) parts.add (juce::URL::addEscapeChars (k, true) + "=" + juce::URL::addEscapeChars (form[k], true));
    return parts.joinIntoString ("&");
}

juce::String withQuery (const juce::String& url, const juce::StringPairArray& params)
{
    if (params.size() == 0) return url;
    return url + (url.containsChar ('?') ? "&" : "?") + formEncode (params);
}

#if JUCE_LINUX || JUCE_BSD
static juce::File findCurl()
{
    for (auto dir : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PATH", "/usr/bin:/bin"), ":", {}))
        if (auto f = juce::File (dir).getChildFile ("curl"); dir.isNotEmpty() && f.existsAsFile()) return f;
    for (auto d : { "/usr/bin", "/bin", "/usr/local/bin" })
        if (auto f = juce::File (d).getChildFile ("curl"); f.existsAsFile()) return f;
    return {};
}

static juce::String quoted (const juce::String& s)
{
    return "\"" + s.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("\n", "\\n").replace ("\r", "\\r") + "\"";
}

static Response run (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
                     const juce::String& body, const juce::File& bodyFile, int timeoutSec, juce::int64 maxBytes, const std::function<bool()>& stop)
{
    Response r;
    const auto curl = findCurl();
    if (! curl.exists()) { r.error = "RiffForge needs curl to go online on this system. Install it with your package manager (e.g. sudo apt install curl)."; return r; }

    juce::TemporaryFile cfg (".cfg"), out (".body");
    {
        // private config: holds the token and the body, so they never show in the process list
        juce::String c;
        c << "url = " << quoted (url) << "\n";
        c << "request = " << quoted (method) << "\n";
        c << "user-agent = " << quoted (kAgent) << "\n";
        for (auto& h : headers) c << "header = " << quoted (h) << "\n";
        if (bodyFile != juce::File()) c << "upload-file = " << quoted (bodyFile.getFullPathName()) << "\n";
        else if (method != "GET") c << "data-binary = " << quoted (body) << "\n";
        c << "output = " << quoted (out.getFile().getFullPathName()) << "\n";
        c << "max-filesize = " << juce::String (maxBytes) << "\n";
        cfg.getFile().replaceWithText (c);
        ::chmod (cfg.getFile().getFullPathName().toRawUTF8(), 0600);
    }
    juce::ChildProcess p;
    const juce::StringArray args { curl.getFullPathName(), "-sS", "-L", "--proto", "=https", "--proto-redir", "=https",
                                   "--max-time", juce::String (timeoutSec), "-K", cfg.getFile().getFullPathName(),
                                   "-w", "%{http_code}" };
    if (! p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr)) { r.error = "Couldn't start curl."; return r; }
    if (stop)   // (curl says nothing until it's done, so it can't be waiting for its few words to be read)
        while (p.isRunning())
        {
            if (stop()) { p.kill(); r.error = "Cancelled."; return r; }
            juce::Thread::sleep (50);
        }
    const auto said = p.readAllProcessOutput();
    p.waitForProcessToFinish ((timeoutSec + 10) * 1000);
    r.status = said.trim().getLastCharacters (3).getIntValue();
    if (out.getFile().existsAsFile()) out.getFile().loadFileAsData (r.body);
    if (r.status == 0) r.error = "Couldn't reach " + juce::URL (url).getDomain() + ". Are you online?";
    return r;
}
#else
static Response run (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
                     const juce::String& body, const juce::File& bodyFile, int timeoutSec, juce::int64 maxBytes, const std::function<bool()>& stop)
{
    Response r;
    juce::URL u (url);
    const bool post = method != "GET";
    if (bodyFile != juce::File())
    {
        juce::MemoryBlock data;
        if (! bodyFile.loadFileAsData (data)) { r.error = "Couldn't read " + bodyFile.getFileName(); return r; }
        u = u.withPOSTData (data);
    }
    else if (post) u = u.withPOSTData (body);
    auto opts = juce::URL::InputStreamOptions (post ? juce::URL::ParameterHandling::inPostData : juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders ("User-Agent: " + juce::String (kAgent) + "\r\n" + headers.joinIntoString ("\r\n"))
                    .withConnectionTimeoutMs (timeoutSec * 1000)
                    .withNumRedirectsToFollow (8)
                    .withHttpRequestCmd (method)
                    .withStatusCode (&r.status);
    if (stop) opts = opts.withProgressCallback ([&stop] (int, int) { return ! stop(); });
    auto in = u.createInputStream (opts);
    if (stop && stop()) { r.status = 0; r.error = "Cancelled."; return r; }
    if (in == nullptr)
    {
        if (r.status == 0) r.error = "Couldn't reach " + u.getDomain() + ". Are you online?";
        return r;
    }
    in->readIntoMemoryBlock (r.body, (juce::pointer_sized_int) maxBytes);
    if (r.status == 0) r.status = 200;
    return r;
}
#endif

Response send (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
               const juce::String& body, int timeoutSec, juce::int64 maxBytes)
{
    return run (method, url, headers, body, {}, timeoutSec, maxBytes, {});
}

Response sendFile (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
                   const juce::File& body, int timeoutSec, const std::function<bool()>& stop)
{
    return run (method, url, headers, {}, body, timeoutSec, 1024 * 1024, stop);
}
}
