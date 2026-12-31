// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>

// A small HTTPS client for web APIs (TONE3000, CloudForge). Call it from a background thread.
// On Linux RiffForge is built without libcurl, so requests go through the curl command
// (headers and bodies are passed in a private temp file, never on the command line).
namespace Http
{
    struct Response
    {
        int status = 0;                 // 0: no answer at all
        juce::MemoryBlock body;
        juce::String error;             // set when there was no answer
        juce::String text() const { return body.toString(); }
        juce::var json() const { return juce::JSON::parse (text()); }
    };

    // method: "GET" or "POST". headers: "Name: value" lines. body: sent as-is (POST).
    Response send (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
                   const juce::String& body = {}, int timeoutSec = 30, juce::int64 maxBytes = 64 * 1024 * 1024);

    // 2.4.5: sends a file as the body (CloudForge uploads, with PUT). Content-Length is set from the file.
    Response sendFile (const juce::String& method, const juce::String& url, const juce::StringArray& headers,
                       const juce::File& body, int timeoutSec = 600, const std::function<bool()>& stop = {});   // stop: asked while it sends; true gives up

    juce::String formEncode (const juce::StringPairArray&);
    juce::String withQuery (const juce::String& url, const juce::StringPairArray&);
}
