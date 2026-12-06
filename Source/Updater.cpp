// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Updater.h"

#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <unistd.h>
#endif

namespace Update
{
// ------------------------------------------------------------------ basics
juce::int64 currentProcessId()
{
   #if JUCE_WINDOWS
    return (juce::int64) _getpid();
   #else
    return (juce::int64) getpid();
   #endif
}

juce::File workDir()
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RiffForgeUpdate");
}

Kind currentKind()
{
   #if JUCE_WINDOWS
    return Kind::windowsZip;
   #elif JUCE_MAC
    return Kind::macZip;
   #else
    return juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {}).isNotEmpty() ? Kind::linuxAppImage : Kind::linuxZip;
   #endif
}

juce::String kindName (Kind k)
{
    switch (k)
    {
        case Kind::windowsZip:    return "Windows";
        case Kind::macZip:        return "macOS";
        case Kind::linuxAppImage: return "Linux AppImage";
        case Kind::linuxZip:      return "Linux";
    }
    return {};
}

juce::String normaliseVersion (const juce::String& s)
{
    int i = 0;
    while (i < s.length() && ! juce::CharacterFunctions::isDigit (s[i])) ++i;
    juce::String v;
    for (; i < s.length() && (juce::CharacterFunctions::isDigit (s[i]) || s[i] == '.'); ++i) v << juce::String::charToString (s[i]);
    while (v.endsWithChar ('.')) v = v.dropLastCharacters (1);
    return v;
}

int compareVersions (const juce::String& a, const juce::String& b)
{
    auto pa = juce::StringArray::fromTokens (normaliseVersion (a), ".", {});
    auto pb = juce::StringArray::fromTokens (normaliseVersion (b), ".", {});
    for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
    {
        const int x = i < pa.size() ? pa[i].getIntValue() : 0;
        const int y = i < pb.size() ? pb[i].getIntValue() : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

// ------------------------------------------------------------------ release JSON
Release parseRelease (const juce::var& j)
{
    Release r;
    if (! j.isObject()) return r;
    r.tag = j["tag_name"].toString();
    r.title = j["name"].toString();
    r.notes = j["body"].toString();
    r.pageUrl = j["html_url"].toString();
    r.version = normaliseVersion (r.tag.isNotEmpty() ? r.tag : r.title);
    if (auto* arr = j["assets"].getArray())
        for (auto& a : *arr)
        {
            Asset as;
            as.name = a["name"].toString();
            as.url = a["browser_download_url"].toString();
            as.size = (juce::int64) a["size"];
            const auto digest = a["digest"].toString();
            if (digest.startsWithIgnoreCase ("sha256:")) as.sha256 = digest.substring (7).trim().toLowerCase();
            if (as.name.isNotEmpty() && as.url.startsWith ("https://")) r.assets.push_back (as);
        }
    r.valid = r.version.isNotEmpty() && ! (bool) j["draft"] && ! (bool) j["prerelease"];
    return r;
}

Release parseRelease (const juce::String& text) { return parseRelease (juce::JSON::parse (text)); }

const Asset* pickAsset (const Release& r, Kind k)
{
    for (auto& a : r.assets)
    {
        const auto n = a.name;
        const bool match = k == Kind::windowsZip    ? n.endsWithIgnoreCase ("-Windows.zip")
                         : k == Kind::macZip        ? n.endsWithIgnoreCase ("-macOS.zip")
                         : k == Kind::linuxAppImage ? (n.endsWithIgnoreCase (".AppImage") && n.containsIgnoreCase ("x86_64"))
                                                    : n.endsWithIgnoreCase ("-Linux.zip");
        if (match) return &a;
    }
    return nullptr;
}

juce::String plainNotes (const juce::String& md)
{
    juce::StringArray out;
    for (auto line : juce::StringArray::fromLines (md))
    {
        line = line.trimEnd();
        auto t = line.trimStart();
        if (t.startsWith ("```")) continue;
        if (t.startsWith ("#"))
        {
            t = t.trimCharactersAtStart ("#").trim();
            if (out.size() > 0 && out[out.size() - 1].isNotEmpty()) out.add ({});
            out.add (t.toUpperCase());
            continue;
        }
        const int indent = line.length() - t.length();
        if (t.startsWith ("- ") || t.startsWith ("* ")) t = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 ")) + t.substring (2);
        // [text](url) -> text
        for (int guard = 0; guard < 20; ++guard)
        {
            const int open = t.indexOf ("](");
            if (open < 0) break;
            const int start = t.substring (0, open).lastIndexOfChar ('[');
            const int close = t.indexOfChar (open, ')');
            if (start < 0 || close < 0) break;
            t = t.substring (0, start) + t.substring (start + 1, open) + t.substring (close + 1);
        }
        t = t.replace ("**", "").replace ("__", "").replace ("`", "");
        out.add (juce::String::repeatedString (" ", juce::jmin (indent, 6)) + t);
    }
    return out.joinIntoString ("\n").trim();
}

// ------------------------------------------------------------------ network
static const char* kUserAgent = "RiffForge-Updater";

#if JUCE_LINUX || JUCE_BSD
static juce::File findTool (const juce::String& name)
{
    for (auto dir : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PATH", "/usr/bin:/bin"), ":", {}))
    {
        auto f = juce::File (dir).getChildFile (name);
        if (dir.isNotEmpty() && f.existsAsFile()) return f;
    }
    for (auto d : { "/usr/bin", "/bin", "/usr/local/bin" })
        if (auto f = juce::File (d).getChildFile (name); f.existsAsFile()) return f;
    return {};
}

static bool runFetchTool (const juce::String& url, const juce::File& dest, bool api, int timeoutSec, juce::int64 expected,
                          std::function<bool (juce::int64, juce::int64)> progress, juce::String& error)
{
    juce::StringArray args;
    if (auto curl = findTool ("curl"); curl.exists())
    {
        args = { curl.getFullPathName(), "-fsSL", "--proto", "=https", "--proto-redir", "=https", "--max-time", juce::String (timeoutSec),
                 "-A", kUserAgent };
        if (api) args.addArray ({ "-H", "Accept: application/vnd.github+json" });
        args.addArray ({ "-o", dest.getFullPathName(), url });
    }
    else if (auto wget = findTool ("wget"); wget.exists())
    {
        args = { wget.getFullPathName(), "-q", "--https-only", "--timeout=30", "-U", kUserAgent };
        if (api) args.add ("--header=Accept: application/vnd.github+json");
        args.addArray ({ "-O", dest.getFullPathName(), url });
    }
    else { error = "Neither curl nor wget is installed, so RiffForge can't download updates on this system."; return false; }

    dest.deleteFile();
    juce::ChildProcess p;
    if (! p.start (args, 0)) { error = "Couldn't start " + juce::File (args[0]).getFileName() + "."; return false; }
    const auto started = juce::Time::getMillisecondCounter();
    while (p.isRunning())
    {
        if (progress && ! progress (dest.getSize(), expected)) { p.kill(); dest.deleteFile(); error = "Cancelled."; return false; }
        if (juce::Time::getMillisecondCounter() - started > (juce::uint32) (timeoutSec + 15) * 1000) { p.kill(); error = "The download timed out."; return false; }
        juce::Thread::sleep (100);
    }
    if (p.getExitCode() != 0 || ! dest.existsAsFile())
    {
        error = "Couldn't reach GitHub (" + juce::File (args[0]).getFileName() + " exit code " + juce::String ((int) p.getExitCode()) + "). Check your internet connection.";
        dest.deleteFile();
        return false;
    }
    if (progress) progress (dest.getSize(), expected);
    return true;
}
#else
static std::unique_ptr<juce::InputStream> openStream (const juce::String& url, bool api, juce::String& error)
{
    int status = 0;
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders (juce::String ("User-Agent: ") + kUserAgent + (api ? "\r\nAccept: application/vnd.github+json" : ""))
                    .withConnectionTimeoutMs (20000)
                    .withNumRedirectsToFollow (8)
                    .withStatusCode (&status);
    auto in = juce::URL (url).createInputStream (opts);
    if (in == nullptr) { error = "Couldn't reach GitHub. Check your internet connection."; return {}; }
    if (status != 0 && (status < 200 || status >= 300)) { error = "GitHub answered with HTTP " + juce::String (status) + "."; return {}; }
    return in;
}
#endif

bool fetchText (const juce::String& url, juce::String& out, juce::String& error)
{
   #if JUCE_LINUX || JUCE_BSD
    auto tmp = juce::File::createTempFile (".json");
    const bool ok = runFetchTool (url, tmp, true, 30, -1, {}, error);
    if (ok) out = tmp.loadFileAsString();
    tmp.deleteFile();
    return ok;
   #else
    auto in = openStream (url, true, error);
    if (in == nullptr) return false;
    out = in->readEntireStreamAsString();
    return true;
   #endif
}

bool download (const juce::String& url, const juce::File& dest, juce::int64 expectedSize,
               std::function<bool (juce::int64, juce::int64)> progress, juce::String& error, int timeoutSec)
{
    dest.getParentDirectory().createDirectory();
   #if JUCE_LINUX || JUCE_BSD
    return runFetchTool (url, dest, false, timeoutSec, expectedSize, std::move (progress), error);
   #else
    juce::ignoreUnused (timeoutSec);
    auto in = openStream (url, false, error);
    if (in == nullptr) return false;
    dest.deleteFile();
    const juce::int64 knownTotal = in->getTotalLength();     // -1 for chunked answers (GitHub's source zips)
    const juce::int64 total = knownTotal > 0 ? knownTotal : expectedSize;
    {
        juce::FileOutputStream out (dest);
        if (out.failedToOpen()) { error = "Couldn't write " + dest.getFullPathName(); return false; }
        juce::HeapBlock<char> buf (65536);
        juce::int64 done = 0;
        for (;;)
        {
            const int n = in->read (buf.getData(), 65536);
            if (n < 0) { error = "The download was interrupted."; return false; }
            if (n == 0) { if (in->isExhausted() || (knownTotal > 0 && done >= knownTotal)) break; juce::Thread::sleep (5); continue; }
            if (! out.write (buf.getData(), (size_t) n)) { error = "Couldn't write the download (disk full?)."; return false; }
            done += n;
            if (progress && ! progress (done, total)) { error = "Cancelled."; return false; }
        }
        out.flush();
    }
    if (progress) progress (dest.getSize(), total);
    return true;
   #endif
}

bool checkLatest (Release& out, juce::String& error)
{
    juce::String text;
    if (! fetchText (latestReleaseApi(), text, error)) return false;
    out = parseRelease (text);
    if (! out.valid) { error = "GitHub's answer didn't look like a release."; return false; }
    return true;
}

// ------------------------------------------------------------------ verify
juce::String sha256Of (const juce::File& f) { return juce::SHA256 (f).toHexString().toLowerCase(); }

bool verify (const juce::File& f, const Asset& a, juce::String& error)
{
    if (! f.existsAsFile()) { error = "The download is missing."; return false; }
    if (a.size > 0 && f.getSize() != a.size)
    {
        error = "The download is incomplete (" + juce::String (f.getSize()) + " of " + juce::String (a.size) + " bytes).";
        return false;
    }
    if (a.sha256.isNotEmpty() && sha256Of (f) != a.sha256)
    {
        error = "The download doesn't match the checksum GitHub lists for " + a.name + ", so it wasn't installed.";
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ install plan
static bool canWriteIn (const juce::File& dir)
{
    if (! dir.isDirectory()) return false;
    auto probe = dir.getNonexistentChildFile (".riffforge-write-test", "");
    const bool ok = probe.create().wasOk() && probe.existsAsFile();
    probe.deleteFile();
    return ok;
}

Plan planInstallFor (Kind k, const juce::File& installed, const Asset& asset, const juce::String& currentVersion)
{
    Plan p;
    switch (k)
    {
        case Kind::macZip:
            p.target = p.newTarget = installed;
            if (installed.getFullPathName().contains ("/AppTranslocation/"))
                p.reason = "macOS is running RiffForge from a temporary read-only copy. Drag RiffForge.app into your Applications folder, open it from there, and update again.";
            else if (! installed.isDirectory() || ! installed.hasFileExtension ("app"))
                p.reason = "RiffForge isn't running from RiffForge.app, so it can't replace itself.";
            else if (installed.getFullPathName().startsWith ("/Volumes/"))
                p.reason = "RiffForge is running from a disk image or external drive. Copy it into your Applications folder first.";
            break;
        case Kind::windowsZip:
            p.target = p.newTarget = installed.getParentDirectory();
            break;
        case Kind::linuxAppImage:
        {
            p.target = installed;
            p.newTarget = installed;
            // RiffForge-1.3.0-x86_64.AppImage -> RiffForge-1.4.0-x86_64.AppImage, so the name doesn't lie.
            if (currentVersion.isNotEmpty() && installed.getFileName().contains (currentVersion) && asset.name.endsWithIgnoreCase (".AppImage")
                && ! asset.name.containsAnyOf ("/\\"))
                p.newTarget = installed.getParentDirectory().getChildFile (asset.name);
            if (! installed.existsAsFile()) p.reason = "Couldn't find the AppImage RiffForge was started from.";
            break;
        }
        case Kind::linuxZip:
            p.target = p.newTarget = installed;
            if (! installed.existsAsFile()) p.reason = "Couldn't find the RiffForge program file.";
            break;
    }
    if (p.reason.isEmpty())
    {
        const auto dir = (k == Kind::windowsZip) ? p.target : p.target.getParentDirectory();
        if (! canWriteIn (dir) || (k == Kind::windowsZip && p.target.getChildFile ("RiffForge.exe").existsAsFile() && ! p.target.getChildFile ("RiffForge.exe").hasWriteAccess()))
            p.reason = "RiffForge doesn't have permission to replace itself in \"" + dir.getFullPathName() + "\".";
    }
    p.canInstall = p.reason.isEmpty();
    return p;
}

Plan planInstall (Kind k, const Asset& asset, const juce::String& currentVersion)
{
    juce::File installed;
    switch (k)
    {
        case Kind::macZip:        installed = juce::File::getSpecialLocation (juce::File::currentApplicationFile); break;
        case Kind::windowsZip:    installed = juce::File::getSpecialLocation (juce::File::currentExecutableFile); break;
        case Kind::linuxAppImage: installed = juce::File (juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {})); break;
        case Kind::linuxZip:      installed = juce::File::getSpecialLocation (juce::File::currentExecutableFile); break;
    }
    return planInstallFor (k, installed, asset, currentVersion);
}

// ------------------------------------------------------------------ staging
static juce::File findIn (const juce::File& dir, const juce::String& name, bool wantDir)
{
    auto found = dir.findChildFiles (wantDir ? juce::File::findDirectories : juce::File::findFiles, true, name);
    juce::File best;
    for (auto& f : found)   // shallowest match wins
        if (best == juce::File() || f.getFullPathName().length() < best.getFullPathName().length()) best = f;
    return best;
}

bool stage (Kind k, const juce::File& downloaded, const juce::File& stagingDir, juce::File& staged, juce::String& error)
{
    stagingDir.deleteRecursively();
    if (! stagingDir.createDirectory()) { error = "Couldn't create " + stagingDir.getFullPathName(); return false; }

    if (k == Kind::linuxAppImage)
    {
        staged = stagingDir.getChildFile ("RiffForge.AppImage");
        if (! downloaded.copyFileTo (staged)) { error = "Couldn't prepare the new AppImage."; return false; }
        staged.setExecutePermission (true);
        return true;
    }

    if (k == Kind::macZip)
    {
        // ditto keeps the bundle's permissions and signature intact (JUCE's unzip doesn't).
        juce::ChildProcess p;
        if (! p.start (juce::StringArray { "/usr/bin/ditto", "-x", "-k", downloaded.getFullPathName(), stagingDir.getFullPathName() }, 0)
            || ! p.waitForProcessToFinish (180000) || p.getExitCode() != 0)
        { error = "Couldn't unpack the update."; return false; }
        staged = findIn (stagingDir, "RiffForge.app", true);
        if (! staged.getChildFile ("Contents/MacOS/RiffForge").existsAsFile()) { error = "The update doesn't contain RiffForge.app."; return false; }
        return true;
    }

    juce::ZipFile zip (downloaded);
    if (zip.getNumEntries() == 0) { error = "The update isn't a valid zip file."; return false; }
    if (auto r = zip.uncompressTo (stagingDir, true); r.failed()) { error = "Couldn't unpack the update: " + r.getErrorMessage(); return false; }

    if (k == Kind::windowsZip)
    {
        auto exe = findIn (stagingDir, "RiffForge.exe", false);
        if (! exe.existsAsFile()) { error = "The update doesn't contain RiffForge.exe."; return false; }
        staged = exe.getParentDirectory();
        return true;
    }
    // linuxZip
    staged = findIn (stagingDir, "RiffForge", false);
    if (! staged.existsAsFile()) { error = "The update doesn't contain the RiffForge program."; return false; }
    staged.setExecutePermission (true);
    return true;
}

// ------------------------------------------------------------------ the swap script
static juce::String shQuote (const juce::String& s) { return "'" + s.replace ("'", "'\\''") + "'"; }

juce::String makeScript (Kind k, juce::int64 pid, const juce::File& staged, const Plan& plan, bool relaunch)
{
    const auto log = workDir().getChildFile ("update.log").getFullPathName();
    if (k == Kind::windowsZip)
    {
        juce::StringArray s;
        s.add ("@echo off");
        s.add ("chcp 65001 >NUL");
        s.add ("setlocal EnableExtensions");
        s.add ("rem RiffForge updater: waits for RiffForge to quit, then copies the new version over the old one.");
        s.add ("set \"PID=" + juce::String (pid) + "\"");
        s.add ("set \"NEW=" + staged.getFullPathName() + "\"");
        s.add ("set \"TARGETDIR=" + plan.target.getFullPathName() + "\"");
        s.add ("set \"RELAUNCH=" + juce::String (relaunch ? 1 : 0) + "\"");
        s.add ("set \"LOG=" + log + "\"");
        s.add ("for %%I in (\"%LOG%\") do if not exist \"%%~dpI\" mkdir \"%%~dpI\"");
        s.add ("echo update started %DATE% %TIME%>>\"%LOG%\"");
        s.add ("set /a N=0");
        s.add (":wait");
        s.add ("tasklist /FI \"PID eq %PID%\" /NH 2>NUL | find \"%PID%\" >NUL");
        s.add ("if errorlevel 1 goto ready");
        s.add ("set /a N+=1");
        s.add ("if %N% GTR 240 goto failed");
        s.add ("ping -n 2 127.0.0.1 >NUL");
        s.add ("goto wait");
        s.add (":ready");
        s.add ("robocopy \"%NEW%\" \"%TARGETDIR%\" /E /R:20 /W:1 /NFL /NDL /NJH /NJS /NP >>\"%LOG%\" 2>&1");
        s.add ("if errorlevel 8 goto failed");
        s.add ("echo installed>>\"%LOG%\"");
        s.add ("rmdir /S /Q \"%NEW%\" 2>NUL");
        s.add ("if \"%RELAUNCH%\"==\"1\" start \"\" \"%TARGETDIR%\\RiffForge.exe\"");
        s.add ("exit /b 0");
        s.add (":failed");
        s.add ("echo failed>>\"%LOG%\"");
        s.add ("exit /b 1");
        return s.joinIntoString ("\r\n") + "\r\n";
    }

    juce::String s;
    s << "#!/bin/sh\n"
      << "# RiffForge updater: waits for RiffForge to quit, then swaps in the new version.\n"
      << "PID=" << pid << "\n"
      << "NEW=" << shQuote (staged.getFullPathName()) << "\n"
      << "TARGET=" << shQuote (plan.target.getFullPathName()) << "\n"
      << "FINAL=" << shQuote (plan.newTarget.getFullPathName()) << "\n"
      << "RELAUNCH=" << (relaunch ? 1 : 0) << "\n"
      << "LOG=" << shQuote (log) << "\n"
      << "mkdir -p \"$(dirname \"$LOG\")\" 2>/dev/null\n"
      << "exec >>\"$LOG\" 2>&1 || exec >/dev/null 2>&1\n"
      << "echo \"update started $(date)\"\n"
      << "echo \"waiting for process $PID ($(ps -o stat= -p \"$PID\" 2>/dev/null))\"\n"
      << "n=0\n"
      << "while kill -0 \"$PID\" 2>/dev/null; do\n"
      << "  case \"$(ps -o stat= -p \"$PID\" 2>/dev/null)\" in Z*) break ;; esac   # exited, just not reaped yet\n"
      << "  n=$((n+1)); if [ \"$n\" -gt 1200 ]; then echo 'RiffForge did not quit'; exit 1; fi\n"
      << "  sleep 0.2\n"
      << "done\n"
      << "if [ -d \"$NEW\" ]; then\n"
      << "  rm -rf \"$TARGET.updating-old\"\n"
      << "  mv \"$TARGET\" \"$TARGET.updating-old\" || { echo 'could not move the old app aside'; exit 1; }\n"
      << "  if /usr/bin/ditto \"$NEW\" \"$FINAL\" 2>/dev/null || cp -R \"$NEW\" \"$FINAL\"; then\n"
      << "    rm -rf \"$TARGET.updating-old\"\n"
      << "  else\n"
      << "    echo 'copy failed, restoring the old version'; rm -rf \"$FINAL\"; mv \"$TARGET.updating-old\" \"$TARGET\"; exit 1\n"
      << "  fi\n"
      << "  xattr -dr com.apple.quarantine \"$FINAL\" 2>/dev/null\n"
      << "else\n"
      << "  cp \"$NEW\" \"$FINAL.updating-new\" && chmod 755 \"$FINAL.updating-new\" && mv -f \"$FINAL.updating-new\" \"$FINAL\" \\\n"
      << "    || { echo 'could not replace the program'; rm -f \"$FINAL.updating-new\"; exit 1; }\n"
      << "  if [ \"$TARGET\" != \"$FINAL\" ]; then rm -f \"$TARGET\"; fi\n"
      << "fi\n"
      << "rm -rf \"$NEW\"\n"
      << "echo installed\n"
      << "if [ \"$RELAUNCH\" = 1 ]; then\n"
      << "  if [ -d \"$FINAL\" ]; then open \"$FINAL\"\n"
      << "  else unset APPDIR APPIMAGE ARGV0 OWD; nohup \"$FINAL\" >/dev/null 2>&1 &\n"
      << "  fi\n"
      << "fi\n"
      << "exit 0\n";
    return s;
}

juce::File writeScript (Kind k, const juce::String& script, const juce::File& dir)
{
    dir.createDirectory();
    auto f = dir.getChildFile (k == Kind::windowsZip ? "install-update.cmd" : "install-update.sh");
    f.deleteFile();
    if (! f.replaceWithText (script, false, false, k == Kind::windowsZip ? "\r\n" : "\n")) return {};
    if (k != Kind::windowsZip) f.setExecutePermission (true);
    return f;
}

bool launchScript (Kind k, const juce::File& script, juce::String& error)
{
    // Deliberately leaked: the script must outlive this process, and ChildProcess never kills on destruction anyway.
    auto* p = new juce::ChildProcess();
    const bool ok = k == Kind::windowsZip
        ? p->start ("cmd.exe /d /c \"\"" + script.getFullPathName() + "\"\"", 0)
        : p->start (juce::StringArray { "/bin/sh", script.getFullPathName() }, 0);
    if (! ok) { delete p; error = "Couldn't start the installer."; return false; }
    return true;
}
}
