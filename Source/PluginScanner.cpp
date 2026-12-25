// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PluginScanner.h"
#include "VstFormat.h"
#include <condition_variable>
#include <queue>

namespace PluginScan
{
// ------------------------------------------------------------------ the scanner process
namespace
{
    class Worker final : private juce::ChildProcessWorker, private juce::AsyncUpdater
    {
    public:
        Worker() { VstFormat::addFormats (formats); }
        bool start (const juce::String& cmd) { return initialiseFromCommandLine (cmd, processId, 20000); }

    private:
        void handleMessageFromCoordinator (const juce::MemoryBlock& mb) override
        {
            if (mb.isEmpty()) return;
            { const std::lock_guard<std::mutex> l (mutex); pending.push (mb); }
            triggerAsyncUpdate();          // plugins are examined on the message thread (AUs need it)
        }

        void handleConnectionLost() override { juce::JUCEApplicationBase::quit(); }

        void handleAsyncUpdate() override
        {
            for (;;)
            {
                juce::MemoryBlock block;
                {
                    const std::lock_guard<std::mutex> l (mutex);
                    if (pending.empty()) return;
                    block = pending.front(); pending.pop();
                }
                juce::MemoryInputStream in (block, false);
                const auto formatName = in.readString();
                const auto identifier = in.readString();
                if (formatName == crashForTesting) std::_Exit (3);    // behave like a plugin that crashed the scanner

                juce::OwnedArray<juce::PluginDescription> found;
                for (auto* f : formats.getFormats())
                    if (f->getName() == formatName) { f->findAllTypesForFile (found, identifier); break; }

                juce::XmlElement xml ("LIST");
                for (auto* d : found) xml.addChildElement (d->createXml().release());
                const auto text = xml.toString();
                sendMessageToCoordinator ({ text.toRawUTF8(), text.getNumBytesAsUTF8() });
            }
        }

        juce::AudioPluginFormatManager formats;
        std::mutex mutex;
        std::queue<juce::MemoryBlock> pending;
    };

    std::unique_ptr<Worker>& workerInstance() { static std::unique_ptr<Worker> w; return w; }
}

bool startWorkerIfAsked (const juce::String& commandLine)
{
    if (! commandLine.contains (processId)) return false;
    auto w = std::make_unique<Worker>();
    if (! w->start (commandLine)) return false;
   #if JUCE_MAC
    juce::Process::setDockIconVisible (false);
   #endif
    workerInstance() = std::move (w);
    return true;
}

bool isWorker() { return workerInstance() != nullptr; }

// ------------------------------------------------------------------ the main app's side
namespace
{
    class Coordinator final : private juce::ChildProcessCoordinator
    {
    public:
        explicit Coordinator (const juce::File& exe)
        {
            ok = launchWorkerProcess (exe, processId, 20000, 0);
        }
        ~Coordinator() override { killWorkerProcess(); }

        bool launched() const { return ok; }

        enum class State { waiting, gotResult, lost };
        bool send (const juce::String& format, const juce::String& identifier)
        {
            {
                const std::lock_guard<std::mutex> l (mutex);
                result.reset(); gotResult = false;
            }
            juce::MemoryBlock block;
            {
                juce::MemoryOutputStream out (block, false);
                out.writeString (format);
                out.writeString (identifier);
            }
            return sendMessageToWorker (block);
        }

        // Waits a little for the answer.
        State poll (std::unique_ptr<juce::XmlElement>& xml)
        {
            std::unique_lock<std::mutex> l (mutex);
            cv.wait_for (l, std::chrono::milliseconds (50), [this] { return gotResult || lost; });
            if (gotResult) { xml = std::move (result); gotResult = false; return State::gotResult; }
            return lost ? State::lost : State::waiting;
        }

    private:
        void handleMessageFromWorker (const juce::MemoryBlock& mb) override
        {
            const std::lock_guard<std::mutex> l (mutex);
            result = juce::parseXML (mb.toString());
            gotResult = true;
            cv.notify_one();
        }
        void handleConnectionLost() override
        {
            const std::lock_guard<std::mutex> l (mutex);
            lost = true;
            cv.notify_one();
        }

        bool ok = false;
        std::mutex mutex;
        std::condition_variable cv;
        std::unique_ptr<juce::XmlElement> result;
        bool gotResult = false, lost = false;
    };

    class OutOfProcess final : public juce::KnownPluginList::CustomScanner
    {
    public:
        explicit OutOfProcess (juce::File exe) : executable (std::move (exe)) {}

        bool findPluginTypesFor (juce::AudioPluginFormat& format, juce::OwnedArray<juce::PluginDescription>& out,
                                 const juce::String& fileOrIdentifier) override
        {
            const std::lock_guard<std::mutex> l (scanMutex);
            if (coordinator == nullptr || ! coordinator->launched())
            {
                coordinator = std::make_unique<Coordinator> (executable);
                if (! coordinator->launched())
                {   // couldn't start a scanner: fall back to scanning here, as before
                    coordinator.reset();
                    format.findAllTypesForFile (out, fileOrIdentifier);
                    return true;
                }
            }
            if (! coordinator->send (format.getName(), fileOrIdentifier)) { coordinator.reset(); return false; }
            // Big instruments can take a long time to answer; give them up to 3 minutes.
            const auto started = juce::Time::getMillisecondCounter();
            for (;;)
            {
                if (shouldExit()) return true;
                std::unique_ptr<juce::XmlElement> xml;
                const auto state = coordinator->poll (xml);
                if (state == Coordinator::State::gotResult)
                {
                    if (xml != nullptr)
                        for (auto* e : xml->getChildIterator())
                        {
                            auto d = std::make_unique<juce::PluginDescription>();
                            if (d->loadFromXml (*e)) out.add (std::move (d));
                        }
                    return true;
                }
                if (state == Coordinator::State::lost || juce::Time::getMillisecondCounter() - started > 180000)
                {   // the plugin took the scanner down (or hung): mark it failed, start afresh next time
                    coordinator.reset();
                    return false;
                }
            }
        }

        void scanFinished() override
        {
            const std::lock_guard<std::mutex> l (scanMutex);
            coordinator.reset();
        }

    private:
        juce::File executable;
        std::mutex scanMutex;
        std::unique_ptr<Coordinator> coordinator;
    };
}

bool findInList (const juce::KnownPluginList& list, juce::PluginDescription& wanted)
{
    const auto fileName = [] (const juce::PluginDescription& d)
    { return d.fileOrIdentifier.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false); };
    const juce::PluginDescription* best = nullptr;
    int bestScore = -1;
    const auto types = list.getTypes();
    for (auto& d : types)
    {
        if (d.pluginFormatName != wanted.pluginFormatName) continue;
        const bool sameId = (d.uniqueId != 0 && d.uniqueId == wanted.uniqueId) || (d.deprecatedUid != 0 && d.deprecatedUid == wanted.deprecatedUid);
        const bool noId = wanted.uniqueId == 0 && wanted.deprecatedUid == 0;
        if (! sameId && ! (noId && d.name == wanted.name && d.manufacturerName == wanted.manufacturerName)) continue;
        // (a plugin can be installed twice, say in 32 and 64 bits: the one the song was made with first)
        const int score = (d.fileOrIdentifier == wanted.fileOrIdentifier ? 4 : 0) + (fileName (d).equalsIgnoreCase (fileName (wanted)) ? 2 : 0) + (d.name == wanted.name ? 1 : 0);
        if (score > bestScore) { best = &d; bestScore = score; }
    }
    if (best == nullptr) return false;
    wanted = *best;
    return true;
}

std::unique_ptr<juce::KnownPluginList::CustomScanner> makeOutOfProcessScanner (const juce::File& executable)
{
    return std::make_unique<OutOfProcess> (executable);
}

// which of them are 32-bit Legacy VST plugins
static std::vector<bool> bits32 (const juce::Array<juce::PluginDescription>& plugins, const Is32Bit& is32Bit)
{
    std::vector<bool> out;
    for (auto& d : plugins) out.push_back (is32Bit ? is32Bit (d) : VstFormat::is32Bit (d));
    return out;
}

juce::Array<juce::PluginDescription> forMenus (const juce::Array<juce::PluginDescription>& plugins, Is32Bit is32Bit)
{
    const auto is32 = bits32 (plugins, is32Bit);
    juce::Array<juce::PluginDescription> out;
    for (int i = 0; i < plugins.size(); ++i)
    {
        const auto& d = plugins.getReference (i);
        bool has64BitCopy = false;
        if (is32[(size_t) i])
            for (int j = 0; j < plugins.size() && ! has64BitCopy; ++j)
            {
                const auto& o = plugins.getReference (j);
                has64BitCopy = ! is32[(size_t) j] && o.pluginFormatName == d.pluginFormatName && o.name == d.name
                               && o.manufacturerName == d.manufacturerName && o.uniqueId == d.uniqueId;
            }
        if (! has64BitCopy) out.add (d);
    }
    return out;
}

juce::Array<juce::PluginDescription> withMenuNames (const juce::Array<juce::PluginDescription>& plugins, Is32Bit is32Bit)
{
    const auto is32 = bits32 (plugins, is32Bit);
    const auto formatName = [] (const juce::PluginDescription& d) { return d.pluginFormatName == "VST" ? juce::String ("Legacy VST") : d.pluginFormatName; };
    // Where it is: its folder, or the whole path when another copy is in the same folder ({} for Audio Units)
    const auto place = [] (const juce::PluginDescription& d, bool wholePath)
    {
        if (! juce::File::isAbsolutePath (d.fileOrIdentifier)) return juce::String();
        const juce::File f (d.fileOrIdentifier);
        return wholePath ? f.getFullPathName() : f.getParentDirectory().getFullPathName();
    };
    auto out = plugins;
    for (int i = 0; i < plugins.size(); ++i)
    {
        const auto& d = plugins.getReference (i);
        bool otherFormat = false, sameFormat = false, sameFolder = false;
        for (int j = 0; j < plugins.size(); ++j)
        {
            const auto& o = plugins.getReference (j);
            if (j == i || o.name != d.name || o.manufacturerName != d.manufacturerName) continue;
            if (o.pluginFormatName != d.pluginFormatName) { otherFormat = true; continue; }
            if (is32[(size_t) j] != is32[(size_t) i]) continue;   // (its 32-bit or 64-bit copy: "32-bit" tells them apart)
            sameFormat = true;
            if (place (o, false) == place (d, false)) sameFolder = true;
        }
        juce::StringArray tell;
        if (otherFormat) tell.add (formatName (d));
        if (is32[(size_t) i]) tell.add ("32-bit");
        if (const auto p = place (d, sameFolder); sameFormat && p.isNotEmpty()) tell.add (p);
        if (! tell.isEmpty()) out.getReference (i).name = d.name + " (" + tell.joinIntoString (", ") + ")";
    }
    return out;
}
}
