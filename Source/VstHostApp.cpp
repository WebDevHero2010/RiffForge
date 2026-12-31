// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

// RiffForge-vsthost: runs one VST2 plugin for RiffForge, or looks at a plugin file and describes it (see VstBridge.h).
//   RiffForge-vsthost --scan <file>
//   RiffForge-vsthost --bridge <id> <RiffForge's process id>

#include "VstBridge.h"
#include <thread>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

using namespace VstBridge;

namespace
{
// RiffForge's play position, handed to the plugin.
struct PlayHead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
};

// The plugin's window, as a child of the one RiffForge made for it.
struct EditorHolder final : juce::Component
{
    EditorHolder (juce::AudioProcessorEditor* e, Shared& s, HWND parent) : editor (e), shared (s)
    {
        setOpaque (true);
        addAndMakeVisible (*editor);
        setSize (editor->getWidth(), editor->getHeight());
        addToDesktop (0, parent);
        setTopLeftPosition (0, 0);
        setVisible (true);
        publish();
    }
    ~EditorHolder() override { removeFromDesktop(); editor.reset(); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void childBoundsChanged (juce::Component*) override
    {
        if (editor == nullptr) return;
        editor->setTopLeftPosition (0, 0);
        setSize (editor->getWidth(), editor->getHeight());
        publish();
    }
    void publish()
    {
        const auto scale = getPeer() != nullptr ? getPeer()->getPlatformScaleFactor() : 1.0;
        shared.editorWidth.store (juce::roundToInt (getWidth() * scale));
        shared.editorHeight.store (juce::roundToInt (getHeight() * scale));
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    Shared& shared;
};

class Bridge final : private juce::AudioProcessorListener, private juce::Timer
{
public:
    ~Bridge() override
    {
        stopTimer();
        if (quitEvent != nullptr) SetEvent (quitEvent);
        if (audioThread.joinable()) audioThread.join();
        holder.reset();
        if (plugin != nullptr) { plugin->removeListener (this); plugin->releaseResources(); plugin.reset(); }
        // the pipe's thread ends with the process (it may be waiting in ReadFile)
        if (shared != nullptr) UnmapViewOfFile (shared);
    }

    bool start (const juce::String& id, DWORD parentPid)
    {
        const auto name = "Local\\" + id;
        auto map = OpenFileMappingW (FILE_MAP_ALL_ACCESS, FALSE, (name + "-memory").toWideCharPointer());
        if (map == nullptr) return false;
        shared = static_cast<Shared*> (MapViewOfFile (map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Shared)));
        CloseHandle (map);
        requestEvent = OpenEventW (EVENT_ALL_ACCESS, FALSE, (name + "-request").toWideCharPointer());
        replyEvent = OpenEventW (EVENT_ALL_ACCESS, FALSE, (name + "-reply").toWideCharPointer());
        quitEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);
        parent = OpenProcess (SYNCHRONIZE, FALSE, parentPid);
        if (shared == nullptr || shared->version != version || shared->size != sizeof (Shared)
            || requestEvent == nullptr || replyEvent == nullptr || parent == nullptr) return false;
        pipe = CreateFileW (("\\\\.\\pipe\\" + id).toWideCharPointer(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) return false;
        audioThread = std::thread ([this] { runAudio(); });
        std::thread ([this] { runPipe(); }).detach();
        startTimerHz (20);
        return true;
    }

private:
    // ------------------------------------------------------------ commands
    bool readAll (void* dest, size_t n)
    {
        for (auto* d = static_cast<char*> (dest); n > 0;)
        {
            DWORD got = 0;
            if (! ReadFile (pipe, d, (DWORD) juce::jmin (n, (size_t) 1 << 20), &got, nullptr) || got == 0) return false;
            d += got; n -= got;
        }
        return true;
    }
    bool writeAll (const void* src, size_t n)
    {
        for (auto* s = static_cast<const char*> (src); n > 0;)
        {
            DWORD put = 0;
            if (! WriteFile (pipe, s, (DWORD) juce::jmin (n, (size_t) 1 << 20), &put, nullptr) || put == 0) return false;
            s += put; n -= put;
        }
        return true;
    }

    void runPipe()
    {
        for (;;)
        {
            MessageHeader h;
            if (! readAll (&h, sizeof (h)) || h.size > maxMessage) break;
            juce::MemoryBlock in (h.size), out;
            if (h.size > 0 && ! readAll (in.getData(), h.size)) break;
            bool ok = true;
            if (h.code != cmdQuit)
            {   // plugins want all of this on the thread their window lives on
                juce::WaitableEvent finished;
                juce::MessageManager::callAsync ([&] { ok = handle (h.code, in, out); finished.signal(); });
                finished.wait();
            }
            const MessageHeader answer { ok ? 1u : 0u, (juce::uint32) out.getSize() };
            if (! writeAll (&answer, sizeof (answer)) || (out.getSize() > 0 && ! writeAll (out.getData(), out.getSize()))) break;
            if (h.code == cmdQuit) break;
        }
        // RiffForge is done with this plugin, or gone. A plugin that hangs while closing doesn't get to stay.
        juce::MessageManager::callAsync ([] { juce::JUCEApplicationBase::quit(); });
        Sleep (4000);
        TerminateProcess (GetCurrentProcess(), 1);
    }

    bool handle (juce::uint32 command, const juce::MemoryBlock& in, juce::MemoryBlock& result)
    {
        juce::MemoryInputStream args (in, false);
        juce::MemoryOutputStream out (result, false);
        if (command == cmdLoad) return load (args, out);
        if (plugin == nullptr) return false;
        { const juce::SpinLock::ScopedLockType l (paramLock); applyParams(); }
        switch (command)
        {
            case cmdPrepare:
            {
                const auto sr = args.readDouble(); const int block = args.readInt(); const bool offline = args.readBool();
                const juce::ScopedLock l (audioLock);
                plugin->setNonRealtime (offline);
                plugin->setRateAndBufferSizeDetails (sr, block);
                plugin->prepareToPlay (sr, block);
                prepared = true;
                shared->latency.store (plugin->getLatencySamples());
                return true;
            }
            case cmdRelease:
            {
                const juce::ScopedLock l (audioLock);
                if (prepared) plugin->releaseResources();
                prepared = false;
                return true;
            }
            case cmdGetState:
            {
                juce::MemoryBlock state;
                plugin->getStateInformation (state);
                out.write (state.getData(), state.getSize());
                return true;
            }
            case cmdSetState:
                plugin->setStateInformation (in.getData(), (int) in.getSize());
                publishParams();
                shared->latency.store (plugin->getLatencySamples());
                return true;
            case cmdParamText:
                if (auto* p = plugin->getParameters()[args.readInt()]) { out.writeString (p->getCurrentValueAsText()); return true; }
                return false;
            case cmdOpenEditor:
            {
                holder.reset();
                auto* parentWindow = reinterpret_cast<HWND> ((juce::pointer_sized_int) args.readInt64());
                if (! IsWindow (parentWindow)) return false;
                auto* e = plugin->hasEditor() ? plugin->createEditorIfNeeded() : nullptr;
                if (e == nullptr) return false;
                holder = std::make_unique<EditorHolder> (e, *shared, parentWindow);
                return true;
            }
            case cmdCloseEditor: holder.reset(); return true;
            default: return false;
        }
    }

    bool load (juce::MemoryInputStream& args, juce::MemoryOutputStream& out)
    {
        const auto xml = juce::parseXML (args.readString());
        const auto sr = args.readDouble(); const int block = args.readInt();
        juce::PluginDescription d;
        if (plugin != nullptr || xml == nullptr || ! d.loadFromXml (*xml)) { out.writeString ("Bad request"); return false; }
        juce::String error;
        plugin = format.createInstanceFromDescription (d, sr, block, error);
        if (plugin == nullptr) { out.writeString (error.isNotEmpty() ? error : juce::String ("The plugin didn't load")); return false; }
        if (juce::jmax (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()) > maxChannels)
        {
            plugin.reset();
            out.writeString ("The plugin has too many channels");
            return false;
        }
        plugin->setPlayHead (&playHead);
        plugin->addListener (this);
        publishParams();
        shared->latency.store (plugin->getLatencySamples());

        out.writeString (plugin->getName());
        for (const bool input : { true, false })
        {
            out.writeInt (plugin->getBusCount (input));
            for (int b = 0; b < plugin->getBusCount (input); ++b) out.writeInt (plugin->getChannelCountOfBus (input, b));
        }
        out.writeBool (plugin->hasEditor());
        out.writeBool (plugin->acceptsMidi());
        out.writeBool (plugin->producesMidi());
        out.writeDouble (plugin->getTailLengthSeconds());
        const auto& params = plugin->getParameters();
        const int n = juce::jmin (maxParams, params.size());
        out.writeInt (n);
        for (int i = 0; i < n; ++i)
        {
            out.writeString (params[i]->getName (128));
            out.writeString (params[i]->getLabel());
            out.writeFloat (params[i]->getDefaultValue());
            out.writeBool (params[i]->isAutomatable());
        }
        return true;
    }

    // ------------------------------------------------------------ parameters
    void tryApplyParams()
    {
        const juce::SpinLock::ScopedTryLockType l (paramLock);
        if (l.isLocked()) applyParams();
    }
    void applyParams()      // changes made in RiffForge (call with paramLock held)
    {
        const auto now = shared->paramsFromApp.load (std::memory_order_acquire);
        if (now == seenFromApp) return;
        seenFromApp = now;
        const auto& params = plugin->getParameters();
        for (int i = 0; i < juce::jmin (maxParams, params.size()); ++i)
        {
            const auto n = shared->params[i].fromApp.load (std::memory_order_acquire);
            if (n == seen[i]) continue;
            seen[i] = n;
            params[i]->setValue (shared->params[i].value.load());
        }
    }
    void publish (int i, float v)
    {
        if (i < 0 || i >= maxParams) return;
        shared->params[i].value.store (v);
        shared->params[i].fromHost.fetch_add (1, std::memory_order_release);
        shared->paramsFromHost.fetch_add (1, std::memory_order_release);
    }
    void publishParams()
    {
        const auto& params = plugin->getParameters();
        for (int i = 0; i < juce::jmin (maxParams, params.size()); ++i)
            if (const auto v = params[i]->getValue(); ! juce::exactlyEqual (v, shared->params[i].value.load())) publish (i, v);
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { publish (i, v); }
    void audioProcessorChanged (juce::AudioProcessor* p, const ChangeDetails&) override
    {
        shared->latency.store (p->getLatencySamples());
        refresh.store (true);
    }
    void timerCallback() override
    {
        if (plugin == nullptr) return;
        tryApplyParams();
        if (refresh.exchange (false)) publishParams();
    }

    // ------------------------------------------------------------ audio
    void runAudio()
    {
        SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        juce::MidiBuffer midi;
        midi.ensureSize (midiBytes);
        HANDLE events[] { requestEvent, quitEvent, parent };
        while (WaitForMultipleObjects (3, events, FALSE, INFINITE) == WAIT_OBJECT_0)
        {
            const auto wanted = shared->request.load (std::memory_order_acquire);
            if (wanted == shared->done.load()) continue;
            process (midi);
            shared->done.store (wanted, std::memory_order_release);
            SetEvent (replyEvent);
        }
    }

    void process (juce::MidiBuffer& midi)
    {
        const juce::ScopedNoDenormals noDenormals;
        const int n = juce::jlimit (0, maxBlock, (int) shared->numSamples), chans = juce::jlimit (0, maxChannels, (int) shared->numChannels);
        midi.clear();
        readMidi (shared->midiIn, shared->midiInBytes, midi, 0, n);
        shared->midiOutBytes = 0;
        const bool offline = shared->nonRealtime != 0;
        if (offline) audioLock.enter(); else if (! audioLock.tryEnter()) return;
        if (plugin != nullptr && prepared && chans >= juce::jmax (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()))
        {
            float* ptrs[maxChannels];
            for (int c = 0; c < chans; ++c) ptrs[c] = shared->audio[c];
            juce::AudioBuffer<float> buffer (ptrs, chans, n);
            tryApplyParams();
            readPosition();
            if (const auto r = shared->resets.load(); r != seenResets) { seenResets = r; plugin->reset(); }
            if (plugin->isNonRealtime() != offline) plugin->setNonRealtime (offline);
            const juce::ScopedLock cl (plugin->getCallbackLock());
            if (plugin->isSuspended()) buffer.clear();
            else plugin->processBlock (buffer, midi);
            shared->midiOutBytes = writeMidi (midi, shared->midiOut, 0, juce::jmax (1, n));
        }
        audioLock.exit();
    }

    void readPosition()
    {
        juce::AudioPlayHead::PositionInfo p;
        const auto f = shared->positionFlags;
        if (f & hasBpm) p.setBpm (shared->bpm);
        if (f & hasPpq) p.setPpqPosition (shared->ppq);
        if (f & hasBar) p.setPpqPositionOfLastBarStart (shared->barPpq);
        if (f & hasSeconds) p.setTimeInSeconds (shared->seconds);
        if (f & hasSamples) p.setTimeInSamples (shared->samplePosition);
        if (f & hasTimeSig) p.setTimeSignature (juce::AudioPlayHead::TimeSignature { shared->timeSigNumerator, shared->timeSigDenominator });
        p.setIsPlaying ((f & isPlaying) != 0);
        p.setIsRecording ((f & isRecording) != 0);
        playHead.info = p;
    }

    juce::VSTPluginFormat format;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<EditorHolder> holder;
    PlayHead playHead;
    Shared* shared = nullptr;
    HANDLE requestEvent = nullptr, replyEvent = nullptr, quitEvent = nullptr, parent = nullptr, pipe = INVALID_HANDLE_VALUE;
    std::thread audioThread;
    juce::CriticalSection audioLock;        // held while a block plays, and while the plugin is set up for a new rate
    bool prepared = false;
    juce::SpinLock paramLock;
    juce::uint32 seenFromApp = 0, seenResets = 0;
    juce::uint32 seen[maxParams] {};
    std::atomic<bool> refresh { false };
};

class VstHostApp final : public juce::JUCEApplicationBase
{
public:
    const juce::String getApplicationName() override { return "RiffForge"; }       // plugins ask which program they're in
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void suspended() override {}
    void resumed() override {}
    void systemRequestedQuit() override { quit(); }
    void unhandledException (const std::exception*, const juce::String&, int) override { TerminateProcess (GetCurrentProcess(), 3); }
    void shutdown() override { bridge.reset(); }

    void initialise (const juce::String&) override
    {
        // no Windows error boxes for a plugin with a missing DLL, or one that crashes
        SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        const auto args = getCommandLineParameterArray();
        if (args.size() == 2 && args[0] == "--scan") { scan (args[1]); return; }
        if (args.size() == 3 && args[0] == "--bridge")
        {
            bridge = std::make_unique<Bridge>();
            if (bridge->start (args[1], (DWORD) args[2].getLargeIntValue())) return;
            bridge.reset();
        }
        setApplicationReturnValue (2);
        quit();
    }

private:
    static void scan (const juce::String& file)
    {
        juce::OwnedArray<juce::PluginDescription> found;
        juce::VSTPluginFormat().findAllTypesForFile (found, file);
        juce::XmlElement xml ("LIST");
        for (auto* d : found) xml.addChildElement (d->createXml().release());
        const auto text = "\n" + juce::String (scanStart) + xml.toString (juce::XmlElement::TextFormat().singleLine()) + scanEnd + "\n";
        DWORD put = 0;
        WriteFile (GetStdHandle (STD_OUTPUT_HANDLE), text.toRawUTF8(), (DWORD) text.getNumBytesAsUTF8(), &put, nullptr);
        TerminateProcess (GetCurrentProcess(), 0);      // some plugins crash on the way out: the answer is already sent
    }

    std::unique_ptr<Bridge> bridge;
};
}

START_JUCE_APPLICATION (VstHostApp)
