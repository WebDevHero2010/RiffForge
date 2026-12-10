// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "KitLibrary.h"
#include "Updater.h"

static const char* kMarker = "riffforge-kit.json";

// ------------------------------------------------------------------ catalogue
static juce::String kitReleaseUrl (const juce::String& file)
{
    return "https://github.com/WebDevHero2010/RiffForge/releases/download/drum-kits/" + file;
}
// the converted kits' zips (Tools/kits), as uploaded
#define BLACK_FREITAG_SHA256 "f62e753e47274f293a630f348fb8b7d236ec9f58b0880815518f781d77d119d3"
#define BLACK_FREITAG_BYTES 51'893'777
#define CROCELL_SHA256 "b12bb04de6b51372917dcf839e59511ab99f1a2bbda6e8f27ed4d5a184ea2a3b"
#define CROCELL_BYTES 88'970'123
const std::vector<DownloadableKit>& KitLibrary::catalogue()
{
    static const std::vector<DownloadableKit> kits = []
    {
        std::vector<DownloadableKit> v;
        {
            DownloadableKit k;
            k.id = "Muldjord Kit";
            k.description = "Tama Superstar rock and metal kit, 16 microphones mixed to stereo";
            k.credit = "Lars Muldjord and the DrumGizmo team; SFZ mapping by kinwie";
            k.shortCredit = "by Lars Muldjord / DrumGizmo";
            k.licence = "CC BY 4.0"; k.licenceUrl = "https://creativecommons.org/licenses/by/4.0/";
            k.homepage = "https://github.com/sfzinstruments/DrumGizmo.MuldjordKit";
            k.url = "https://github.com/sfzinstruments/DrumGizmo.MuldjordKit/archive/fc165714974aa843125ce88597f341b31376e1d5.zip";
            k.downloadBytes = 346'000'000;
            k.sfzName = "DrumGizmo MuldjordKit.sfz";
            k.map.kick = 36; k.map.snare = 38; k.map.hatClosed = 42; k.map.hatOpen = 46; k.map.ride = 51;
            k.map.crash1 = 49; k.map.crash2 = 57; k.map.tomHigh = 48; k.map.tomMid = 45; k.map.tomFloor = 41;
            k.map.trim = 2.0f;      // level-matched to the other kits
            v.push_back (k);
        }
        {
            DownloadableKit k;
            k.id = "Salamander Drumkit";
            k.description = "Natural-sounding kit with Paiste and Stagg cymbals and random hit variations";
            k.credit = "Alexander Holm; SFZ mapping by kinwie";
            k.shortCredit = "by Alexander Holm";
            k.licence = "CC BY-SA 3.0"; k.licenceUrl = "https://creativecommons.org/licenses/by-sa/3.0/";
            k.homepage = "https://github.com/studiorack/salamander-drumkit";
            k.url = "https://github.com/studiorack/salamander-drumkit/archive/8b6faa8847b4c02f4b5dd42c1836c28ffbe89d33.zip";
            k.downloadBytes = 270'000'000;
            k.sfzName = "Salamander Drumkit.sfz";
            // Its kit file looks for the samples in "OH\", but the repository keeps them in "Samples".
            k.fixFrom = "default_path=OH\\"; k.fixTo = "default_path=Samples/";
            // 49-51 are a second ride and its choke here; the crashes are 55 and 57
            k.map.kick = 36; k.map.snare = 38; k.map.hatClosed = 42; k.map.hatOpen = 46; k.map.ride = 52;
            k.map.crash1 = 55; k.map.crash2 = 57; k.map.tomHigh = 45; k.map.tomMid = 45; k.map.tomFloor = 43;
            k.map.trim = 3.5f;
            v.push_back (k);
        }
        {
            DownloadableKit k;
            k.id = "DRS Kit";
            k.description = "Handcrafted DRSDrums studio kit with Paiste cymbals, 13 microphones mixed to stereo";
            k.credit = "the DrumGizmo team and Jes Eiler of DRSDrums; SFZ mapping by kinwie";
            k.shortCredit = "by DrumGizmo and DRSDrums";
            k.licence = "CC BY 4.0"; k.licenceUrl = "https://creativecommons.org/licenses/by/4.0/";
            k.homepage = "https://github.com/sfzinstruments/DrumGizmo.DRSKit";
            k.url = "https://github.com/sfzinstruments/DrumGizmo.DRSKit/archive/b01448990a31f722542f1812e56159a97a6a2a82.zip";
            k.downloadBytes = 755'000'000;
            k.sfzName = "DrumGizmo DRSKit.sfz";
            k.map.kick = 36; k.map.snare = 38; k.map.hatClosed = 42; k.map.hatOpen = 58; k.map.ride = 51;
            k.map.crash1 = 49; k.map.crash2 = 57; k.map.tomHigh = 47; k.map.tomMid = 43; k.map.tomFloor = 41;
            k.map.trim = 3.2f;
            v.push_back (k);
        }
        // Metal kits, converted by RiffForge to SFZ (Tools/kits) and kept on the "drum-kits"
        // pre-release of RiffForge's GitHub repository.
        {
            DownloadableKit k;
            k.id = "Black Freitag Kit";
            k.description = "Pre-mixed rock and metal kit: Pearl Forum drums, Zildjian cymbals and a china";
            k.credit = "The Maledict (Ian McLean, Karl Freitag); SFZ version by RiffForge";
            k.shortCredit = "by The Maledict";
            k.licence = "CC BY 4.0"; k.licenceUrl = "https://creativecommons.org/licenses/by/4.0/";
            k.homepage = "https://musical-artifacts.com/artifacts/7379";
            k.url = kitReleaseUrl ("Black-Freitag-Kit-1.1-sfz.zip");
            k.sha256 = BLACK_FREITAG_SHA256;
            k.downloadBytes = BLACK_FREITAG_BYTES;
            k.sfzName = "Black Freitag Rock and Metal Kit.sfz";
            // 35 is the kick as recorded (36: a semitone up); 57 is the crash a semitone up, so
            // alternating crashes sound like two; 52 is the china
            k.map.kick = 35; k.map.snare = 38; k.map.hatClosed = 42; k.map.hatOpen = 46; k.map.ride = 51;
            k.map.crash1 = 49; k.map.crash2 = 57; k.map.tomHigh = 50; k.map.tomMid = 47; k.map.tomFloor = 43;
            k.map.trim = 3.6f;   // level-matched to the other kits, peaks kept clear of clipping
            v.push_back (k);
        }
        {
            DownloadableKit k;
            k.id = "Crocell Kit";
            k.description = "Metal band Crocell's kit: double kick, chinas, splashes; 15 mics mixed to stereo";
            k.credit = "Lars Muldjord / DrumGizmo, Crocell and JBOSound; stereo mix by RiffForge";
            k.shortCredit = "by DrumGizmo and Crocell";
            k.licence = "CC BY 4.0"; k.licenceUrl = "https://creativecommons.org/licenses/by/4.0/";
            k.homepage = "https://www.drumgizmo.org/wiki/doku.php?id=kits:crocellkit";
            k.url = kitReleaseUrl ("Crocell-Kit-1.1-sfz.zip");
            k.sha256 = CROCELL_SHA256;
            k.downloadBytes = CROCELL_BYTES;
            k.sfzName = "Crocell Kit.sfz";
            // its own MIDI map: 36 the right foot's kick, 49/57 left and right crashes
            k.map.kick = 36; k.map.snare = 38; k.map.hatClosed = 42; k.map.hatOpen = 46; k.map.ride = 51;
            k.map.crash1 = 49; k.map.crash2 = 57; k.map.tomHigh = 48; k.map.tomMid = 47; k.map.tomFloor = 43;
            k.map.trim = 4.6f;   // level-matched to the other kits, peaks kept clear of clipping
            v.push_back (k);
        }
        return v;
    }();
    return kits;
}

bool KitLibrary::checksumMatches (const DownloadableKit& def, const juce::File& zip)
{
    if (def.sha256.isEmpty()) return true;
    juce::FileInputStream in (zip);
    return in.openedOk() && juce::SHA256 (in).toHexString() == def.sha256;
}

const std::vector<DownloadableKit>& KitLibrary::basses()
{
    static const std::vector<DownloadableKit> v = []
    {
        std::vector<DownloadableKit> b;
        {
            DownloadableKit k;
            k.id = "Growlybass";
            k.description = "The whole Growlybass: Squier Jazz bass, four round robins per note and long sustains";
            k.credit = "Karoryfer Samples (Karoryfer Lecolds)";
            k.shortCredit = "by Karoryfer Samples";
            k.licence = "CC0 1.0"; k.licenceUrl = "https://creativecommons.org/publicdomain/zero/1.0/";
            k.homepage = "https://github.com/sfzinstruments/karoryfer.growlybass";
            k.url = "https://github.com/sfzinstruments/karoryfer.growlybass/archive/4f483268fc66b5a6d5781d421c0d11b8d08d3fc6.zip";
            k.downloadBytes = 165'000'000;
            k.sfzName = "growlybass_dirty.sfz";
            k.isBass = true;
            k.bass.id = k.id; k.bass.description = k.description; k.bass.credit = k.credit;
            k.bass.licence = k.licence; k.bass.licenceUrl = k.licenceUrl; k.bass.homepage = k.homepage;
            k.bass.sfzName = k.sfzName; k.bass.keyOffset = 12; k.bass.lowest = 25; k.bass.trim = 1.9f;   // the same samples as Growlybass Lite
            b.push_back (k);
        }
        {
            DownloadableKit k;
            k.id = "Black And Blue Basses";
            k.description = "5-string bass with a low B for drop-tuned metal: fingered, four velocity layers";
            k.credit = "Karoryfer Samples (Karoryfer Lecolds)";
            k.shortCredit = "by Karoryfer Samples";
            k.licence = "CC0 1.0"; k.licenceUrl = "https://creativecommons.org/publicdomain/zero/1.0/";
            k.homepage = "https://github.com/sfzinstruments/karoryfer.black-and-blue-basses";
            k.url = "https://github.com/sfzinstruments/karoryfer.black-and-blue-basses/archive/6e7d674cdb41be7a54dbccb15472401ad01099b9.zip";
            k.downloadBytes = 1'010'000'000;
            k.sfzName = "05-darkblack_pluck.sfz";
            k.isBass = true;
            k.bass.id = k.id; k.bass.description = k.description; k.bass.credit = k.credit;
            k.bass.licence = k.licence; k.bass.licenceUrl = k.licenceUrl; k.bass.homepage = k.homepage;
            k.bass.sfzName = k.sfzName; k.bass.keyOffset = 12; k.bass.lowest = 23; k.bass.trim = 1.0f;
            b.push_back (k);
        }
        return b;
    }();
    return v;
}

const DownloadableKit* KitLibrary::find (const juce::String& id)
{
    for (auto& k : catalogue()) if (k.id == id) return &k;
    for (auto& k : basses()) if (k.id == id) return &k;
    return nullptr;
}

KitLibrary& KitLibrary::get()
{
    static KitLibrary lib;
    return lib;
}

juce::String KitLibrary::sizeText (juce::int64 bytes)
{
    if (bytes >= 1'000'000'000) return juce::String (bytes / 1.0e9, 2) + " GB";
    return juce::String ((int) std::lround (bytes / 1.0e6)) + " MB";
}

// ------------------------------------------------------------------ state
void KitLibrary::setRoot (const juce::File& folder)
{
    {
        const juce::ScopedLock sl (lock);
        root = folder;
        states.clear();
    }
    scan();
}

void KitLibrary::scan()
{
    if (root == juce::File()) { sendChangeMessage(); return; }
    std::vector<const DownloadableKit*> everything;
    for (auto& k : catalogue()) everything.push_back (&k);
    for (auto& k : basses()) everything.push_back (&k);
    for (auto* kp : everything)
    {
        const auto& k = *kp;
        if (const auto now = status (k.id).state; now == State::downloading || now == State::unpacking) continue;
        Status s;
        const auto marker = kitFolder (k.id).getChildFile (kMarker);
        if (marker.existsAsFile())
        {
            auto j = juce::JSON::parse (marker.loadFileAsString());
            const auto sfz = kitFolder (k.id).getChildFile (j["sfz"].toString());
            if (j["sfz"].toString().isNotEmpty() && sfz.existsAsFile())
            {
                s.state = State::installed;
                s.bytesOnDisk = (juce::int64) j["bytes"];
            }
        }
        // leftovers from an interrupted download or a delete that couldn't finish
        const auto legal = juce::File::createLegalFileName (k.id);
        root.getChildFile (legal + ".download.zip").deleteFile();
        root.getChildFile (legal + ".unpacking").deleteRecursively();
        for (auto& f : root.findChildFiles (juce::File::findDirectories, false, legal + ".deleting-*")) f.deleteRecursively();
        if (s.state != State::installed && kitFolder (k.id).isDirectory() && ! kitFolder (k.id).isSymbolicLink())
            kitFolder (k.id).deleteRecursively();       // a kit folder without its marker is unfinished
        const juce::ScopedLock sl (lock);
        states[k.id] = s;
    }
    sendChangeMessage();
}

KitLibrary::Status KitLibrary::status (const juce::String& id) const
{
    const juce::ScopedLock sl (lock);
    if (auto it = states.find (id); it != states.end()) return it->second;
    return {};
}

void KitLibrary::setStatus (const juce::String& id, Status s)
{
    { const juce::ScopedLock sl (lock); states[id] = s; }
    sendChangeMessage();
}

bool KitLibrary::isInstalled (const juce::String& id) const { return status (id).state == State::installed; }

juce::File KitLibrary::sfzFile (const juce::String& id) const
{
    if (! isInstalled (id)) return {};
    auto j = juce::JSON::parse (kitFolder (id).getChildFile (kMarker).loadFileAsString());
    return kitFolder (id).getChildFile (j["sfz"].toString());
}

bool KitLibrary::busy() const
{
    const juce::ScopedLock sl (lock);
    for (auto& [id, s] : states) if (s.state == State::downloading || s.state == State::unpacking) return true;
    return false;
}

// ------------------------------------------------------------------ download / install / delete
void KitLibrary::download (const juce::String& id)
{
    const auto* kit = find (id);
    if (kit == nullptr || root == juce::File()) return;
    const auto st = status (id).state;
    if (st == State::downloading || st == State::unpacking || st == State::installed) return;

    root.createDirectory();
    // room for the zip plus the unpacked kit
    const auto needed = (juce::int64) ((double) kit->downloadBytes * 2.2);
    if (root.getBytesFreeOnVolume() > 0 && root.getBytesFreeOnVolume() < needed)
    {
        Status s; s.state = State::failed;
        s.message = "Not enough free disk space: the " + id + " needs about " + sizeText (needed) + " while installing.";
        setStatus (id, s);
        return;
    }
    auto flag = std::make_shared<std::atomic<bool>> (false);
    { const juce::ScopedLock sl (lock); cancels[id] = flag; }
    Status s; s.state = State::downloading; s.message = "Starting download..."; setStatus (id, s);

    const auto def = *kit;
    juce::Thread::launch ([this, def, flag]
    {
        const auto zip = root.getChildFile (juce::File::createLegalFileName (def.id) + ".download.zip");
        juce::String err;
        auto lastSent = juce::Time::getMillisecondCounter();
        const bool ok = Update::download (def.url, zip, def.downloadBytes, [&] (juce::int64 done, juce::int64 total)
        {
            if (flag->load()) return false;
            if (juce::Time::getMillisecondCounter() - lastSent > 150)
            {
                lastSent = juce::Time::getMillisecondCounter();
                Status p; p.state = State::downloading;
                const auto t = total > 0 ? total : def.downloadBytes;
                p.progress = juce::jlimit (0.0, 1.0, (double) done / (double) t);
                p.message = "Downloading " + sizeText (done) + " of about " + sizeText (t);
                setStatus (def.id, p);
            }
            return true;
        }, err, 6 * 3600);
        if (! ok || flag->load())
        {
            zip.deleteFile();
            Status f; f.state = flag->load() ? State::notInstalled : State::failed; f.message = flag->load() ? juce::String() : err;
            setStatus (def.id, f);
            return;
        }
        if (def.sha256.isNotEmpty())
        {
            Status c; c.state = State::unpacking; c.progress = 0; c.message = "Checking the download...";
            setStatus (def.id, c);
            if (! checksumMatches (def, zip))
            {
                zip.deleteFile();
                Status f; f.state = State::failed; f.message = "The download was damaged or isn't the expected kit. Please try again.";
                setStatus (def.id, f);
                return;
            }
        }
        if (! installFromZip (def, zip, err, [&] (double p)
        {
            if (flag->load()) return false;
            Status u; u.state = State::unpacking; u.progress = p;
            u.message = "Unpacking " + juce::String ((int) std::lround (p * 100)) + "%";
            setStatus (def.id, u);
            return true;
        }))
        {
            Status f; f.state = flag->load() ? State::notInstalled : State::failed; f.message = flag->load() ? juce::String() : err;
            setStatus (def.id, f);
        }
        zip.deleteFile();
    });
}

bool KitLibrary::installFromZip (const DownloadableKit& def, const juce::File& zipFile, juce::String& err, std::function<bool (double)> progress)
{
    const auto work = root.getChildFile (juce::File::createLegalFileName (def.id) + ".unpacking");
    work.deleteRecursively();
    work.createDirectory();
    {
        juce::ZipFile zip (zipFile);
        const int n = zip.getNumEntries();
        if (n == 0) { err = "The download isn't a valid zip file. Please try again."; work.deleteRecursively(); return false; }
        // GitHub puts everything in one "<repository>-<commit>/" folder; leave that out to keep
        // paths short (Windows has a 260-character limit on many systems).
        juce::String prefix = zip.getEntry (0)->filename.upToFirstOccurrenceOf ("/", true, false);
        if (! prefix.endsWithChar ('/')) prefix.clear();
        for (int i = 0; i < n && prefix.isNotEmpty(); ++i)
            if (! zip.getEntry (i)->filename.startsWith (prefix)) prefix.clear();
        for (int i = 0; i < n; ++i)
        {
            if (progress && (i % 32 == 0) && ! progress ((double) i / n)) { work.deleteRecursively(); return false; }
            const auto* e = zip.getEntry (i);
            auto name = e->filename.substring (prefix.length()).replaceCharacter ('\\', '/');
            if (name.isEmpty()) continue;
            if (name.startsWithChar ('/') || name.contains (":") || ("/" + name + "/").contains ("/../"))
            {
                err = "The download contains an unsafe file name.";
                work.deleteRecursively();
                return false;
            }
            const auto target = work.getChildFile (name);
            if (name.endsWithChar ('/')) { target.createDirectory(); continue; }
            target.getParentDirectory().createDirectory();
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            bool ok = in != nullptr;
            if (ok)
            {
                target.deleteFile();
                juce::FileOutputStream out (target);
                ok = out.openedOk() && out.writeFromInputStream (*in, -1) == e->uncompressedSize;
                out.flush();
                ok = ok && ! out.getStatus().failed();
            }
            if (! ok)
            {
                err = "Couldn't unpack the kit (" + name + "). Is the disk full?";
                work.deleteRecursively();
                return false;
            }
        }
    }
    if (progress) progress (1.0);
    // The kit file can sit a folder or two down (GitHub zips add the repository folder).
    juce::File sfz;
    for (auto& f : work.findChildFiles (juce::File::findFiles, true, def.sfzName))
        if (sfz == juce::File() || f.getFullPathName().length() < sfz.getFullPathName().length()) sfz = f;
    if (! sfz.existsAsFile())
    {
        err = "The download doesn't contain \"" + def.sfzName + "\".";
        work.deleteRecursively();
        return false;
    }
    if (def.fixFrom.isNotEmpty())
    {
        const auto text = sfz.loadFileAsString();
        if (text.contains (def.fixFrom) && ! sfz.replaceWithText (text.replace (def.fixFrom, def.fixTo), false, false, nullptr))
        {
            err = "Couldn't set up the kit file. Is the disk full?";
            work.deleteRecursively();
            return false;
        }
    }
    juce::int64 bytes = 0;
    for (auto& f : work.findChildFiles (juce::File::findFiles, true)) bytes += f.getSize();

    const auto dest = kitFolder (def.id);
    dest.deleteRecursively();
    if (! work.moveFileTo (dest)) { err = "Couldn't move the kit into place."; work.deleteRecursively(); return false; }
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", def.id);
    o->setProperty ("sfz", sfz.getRelativePathFrom (work).replaceCharacter ('\\', '/'));
    o->setProperty ("bytes", bytes);
    o->setProperty ("source", def.url);
    o->setProperty ("licence", def.licence);
    o->setProperty ("credit", def.credit);
    dest.getChildFile (kMarker).replaceWithText (juce::JSON::toString (juce::var (o)));

    Status s; s.state = State::installed; s.bytesOnDisk = bytes;
    setStatus (def.id, s);
    return true;
}

void KitLibrary::cancel (const juce::String& id)
{
    const juce::ScopedLock sl (lock);
    if (auto it = cancels.find (id); it != cancels.end()) it->second->store (true);
}

void KitLibrary::cancelAll()
{
    const juce::ScopedLock sl (lock);
    for (auto& [id, f] : cancels) f->store (true);
}

void KitLibrary::waitUntilIdle (int maxMs)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) maxMs;
    while (busy() && juce::Time::getMillisecondCounter() < until) juce::Thread::sleep (20);
}

bool KitLibrary::remove (const juce::String& id, juce::String& err)
{
    if (find (id) == nullptr) return false;
    cancel (id);
    const auto folder = kitFolder (id);
    if (folder.exists())
    {
        // Unregister first, so a half-deleted kit is never used.
        folder.getChildFile (kMarker).deleteFile();
        // Windows can hold a just-used file open for a moment (virus scanners, the file cache),
        // so try a few times before giving up.
        bool gone = folder.deleteRecursively();
        for (int i = 0; i < 10 && ! gone; ++i) { juce::Thread::sleep (200); gone = folder.deleteRecursively(); }
        if (! gone)
        {
            // Move what's left out of the way; it's deleted next time RiffForge starts.
            const auto trash = root.getChildFile (juce::File::createLegalFileName (id) + ".deleting-"
                                                  + juce::String (juce::Time::currentTimeMillis()));
            if (! folder.moveFileTo (trash) && folder.exists())
            {
                err = "Some of the kit's files couldn't be deleted (are they open in another program?). They'll be removed "
                      "next time RiffForge starts, or you can delete the folder yourself: " + folder.getFullPathName();
                setStatus (id, {});
                return false;
            }
        }
    }
    setStatus (id, {});
    return true;
}
