// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "VstFormat.h"

#if ! JUCE_WINDOWS
namespace VstFormat
{
void addFormats (juce::AudioPluginFormatManager& m) { m.addDefaultFormats(); }
bool isAvailable() { return false; }
void setHelperFolder (const juce::File&) {}
DllInfo inspectDll (const juce::File&) { return {}; }
bool is32Bit (const juce::PluginDescription&) { return false; }
}
#else

#include "VstBridge.h"
#include <thread>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace VstFormat
{
using namespace VstBridge;

// ------------------------------------------------------------------ the helper programs
static juce::File& helperFolder()
{
    static juce::File f = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    return f;
}
void setHelperFolder (const juce::File& f) { helperFolder() = f; }
static juce::File helper (bool is64Bit) { return helperFolder().getChildFile (is64Bit ? "RiffForge-vsthost.exe" : "RiffForge-vsthost32.exe"); }
bool isAvailable() { return helper (true).existsAsFile() || helper (false).existsAsFile(); }

// ------------------------------------------------------------------ what's in a DLL
// Plugin folders are full of other DLLs, so a file only counts when it offers a VST entry point.
DllInfo inspectDll (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) return {};
    const auto size = in.getTotalLength();
    auto seek = [&] (juce::int64 pos) { return pos >= 0 && pos < size && in.setPosition (pos); };
    auto u16 = [&] { return (juce::uint32) (juce::uint16) in.readShort(); };
    auto u32 = [&] { return (juce::uint32) in.readInt(); };

    if (u16() != 0x5a4d || ! seek (0x3c)) return {};                    // "MZ"
    const juce::int64 pe = u32();
    if (! seek (pe) || u32() != 0x4550) return {};                      // "PE"
    const auto machine = u16();
    const int numSections = (int) u16();
    if (! seek (pe + 20)) return {};
    const auto optionalSize = u16();
    if (! seek (pe + 24)) return {};
    const bool plus = u16() == 0x20b;
    if ((machine != 0x8664 || ! plus) && (machine != 0x14c || plus)) return {};
    if (! seek (pe + 24 + (plus ? 112 : 96))) return {};
    const auto exportRva = u32();
    if (exportRva == 0 || ! seek (pe + 24 + (juce::int64) optionalSize)) return {};

    struct Section { juce::uint32 rva, size, offset; };
    std::vector<Section> sections;
    for (int i = 0; i < juce::jmin (96, numSections); ++i)
    {
        in.skipNextBytes (8);
        const auto virtualSize = u32(), rva = u32(), rawSize = u32(), offset = u32();
        in.skipNextBytes (16);
        sections.push_back ({ rva, juce::jmax (virtualSize, rawSize), offset });
    }
    auto toFile = [&] (juce::uint32 rva) -> juce::int64
    {
        for (auto& s : sections) if (rva >= s.rva && rva - s.rva < s.size) return (juce::int64) s.offset + (rva - s.rva);
        return -1;
    };
    const auto exports = toFile (exportRva);
    if (exports < 0 || ! seek (exports + 24)) return {};
    const auto numNames = juce::jmin (u32(), 65536u);
    in.skipNextBytes (4);
    const auto names = toFile (u32());
    if (names < 0) return {};
    DllInfo info;
    info.is64Bit = machine == 0x8664;
    for (juce::uint32 i = 0; i < numNames && ! info.isPlugin; ++i)
    {
        if (! seek (names + (juce::int64) i * 4) || ! seek (toFile (u32()))) break;
        char name[16] {};
        in.read (name, 15);
        info.isPlugin = std::strcmp (name, "VSTPluginMain") == 0 || std::strcmp (name, "main") == 0;
    }
    return info;
}

bool is32Bit (const juce::PluginDescription& d)
{
    if (d.pluginFormatName != "VST" || ! juce::File::isAbsolutePath (d.fileOrIdentifier)) return false;
    static juce::CriticalSection lock;
    static std::map<juce::String, std::pair<juce::int64, bool>> known;   // by file: when it was last changed, and the answer
    const juce::File f (d.fileOrIdentifier);
    const auto changed = f.getLastModificationTime().toMilliseconds();
    const juce::ScopedLock sl (lock);
    if (const auto it = known.find (d.fileOrIdentifier); it != known.end() && it->second.first == changed) return it->second.second;
    const auto dll = inspectDll (f);
    const bool answer = dll.isPlugin && ! dll.is64Bit;
    known[d.fileOrIdentifier] = { changed, answer };
    return answer;
}

// ------------------------------------------------------------------ one helper process
class Client
{
public:
    Client() = default;
    ~Client()
    {
        if (process != nullptr)
        {
            juce::MemoryBlock none;
            if (call (cmdQuit, {}, none, 5000)) WaitForSingleObject (process, 2000);
            kill();
        }
        if (shared != nullptr) UnmapViewOfFile (shared);
        for (auto h : { process, pipe, requestEvent, replyEvent, ioEvent, map }) if (h != nullptr && h != INVALID_HANDLE_VALUE) CloseHandle (h);
    }

    bool launch (const juce::File& exe)
    {
        const auto id = "RiffForge-vst-" + juce::Uuid().toString();
        const auto name = "Local\\" + id;
        map = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof (Shared), (name + "-memory").toWideCharPointer());
        if (map == nullptr) return false;
        shared = static_cast<Shared*> (MapViewOfFile (map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Shared)));
        requestEvent = CreateEventW (nullptr, FALSE, FALSE, (name + "-request").toWideCharPointer());
        replyEvent = CreateEventW (nullptr, FALSE, FALSE, (name + "-reply").toWideCharPointer());
        ioEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);
        pipe = CreateNamedPipeW (("\\\\.\\pipe\\" + id).toWideCharPointer(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                 PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, nullptr);
        if (shared == nullptr || requestEvent == nullptr || replyEvent == nullptr || ioEvent == nullptr || pipe == INVALID_HANDLE_VALUE) return false;
        shared->version = VstBridge::version;
        shared->size = sizeof (Shared);

        const auto command = "\"" + exe.getFullPathName() + "\" --bridge " + id + " " + juce::String ((juce::int64) GetCurrentProcessId());
        std::vector<wchar_t> line (command.toWideCharPointer(), command.toWideCharPointer() + command.length() + 1);
        STARTUPINFOW si {};
        si.cb = sizeof (si);
        PROCESS_INFORMATION pi {};
        if (! CreateProcessW (exe.getFullPathName().toWideCharPointer(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                              nullptr, nullptr, &si, &pi)) return false;
        process = pi.hProcess;
        if (auto job = helperJob()) AssignProcessToJobObject (job, process);
        ResumeThread (pi.hThread);
        CloseHandle (pi.hThread);

        OVERLAPPED o {};
        o.hEvent = ioEvent;
        if (ConnectNamedPipe (pipe, &o)) return true;
        const auto e = GetLastError();
        DWORD n = 0;
        return e == ERROR_PIPE_CONNECTED || (e == ERROR_IO_PENDING && finish (o, n, 20000));
    }

    bool isAlive() const { return process != nullptr && ! failed.load() && WaitForSingleObject (process, 0) == WAIT_TIMEOUT; }

    // Sends a command and waits for its answer. False: the plugin refused, or it's gone.
    bool call (Command command, const juce::MemoryBlock& args, juce::MemoryBlock& answer, int timeoutMs = 60000)
    {
        const juce::ScopedLock l (callLock);
        if (busy || ! isAlive()) return false;
        const juce::ScopedValueSetter<bool> s (busy, true);
        const auto deadline = (juce::int64) GetTickCount64() + timeoutMs;
        MessageHeader h { command, (juce::uint32) args.getSize() };
        if (transfer (true, &h, sizeof (h), deadline) && transfer (true, const_cast<void*> (args.getData()), args.getSize(), deadline)
            && transfer (false, &h, sizeof (h), deadline) && h.size <= maxMessage)
        {
            answer.setSize (h.size);
            if (transfer (false, answer.getData(), h.size, deadline)) return h.code == 1;
        }
        answer.reset();
        kill();                 // crashed or stuck: there's no way back into step
        return false;
    }

    // Is the helper finished with the last block (so the shared memory is ours)?
    bool isReady() const { return ! failed.load (std::memory_order_relaxed) && shared->done.load (std::memory_order_acquire) == asked; }

    // Plays one block that's in shared memory. Called from the audio thread: it waits for the plugin as it would
    // for one in this process, but no longer than this. False: no result (yet).
    bool play (bool offline)
    {
        shared->request.store (++asked, std::memory_order_release);
        SetEvent (requestEvent);
        HANDLE events[] { replyEvent, process };
        const auto deadline = (juce::int64) GetTickCount64() + (offline ? 60000 : 250);
        for (;;)
        {
            const auto left = juce::jmax ((juce::int64) 0, deadline - (juce::int64) GetTickCount64());
            const auto r = WaitForMultipleObjects (2, events, FALSE, (DWORD) left);
            if (shared->done.load (std::memory_order_acquire) == asked) return true;
            if (r == WAIT_OBJECT_0) continue;               // an answer to an earlier block
            if (r != WAIT_TIMEOUT) failed.store (true);
            return false;
        }
    }

    void kill() { failed.store (true); if (process != nullptr) TerminateProcess (process, 1); }

    Shared* shared = nullptr;

private:
    // Waits for a pipe operation. The plugin's window is inside one of ours, so Windows may need this thread to
    // answer its messages meanwhile: not doing so would lock up both programs.
    bool finish (OVERLAPPED& o, DWORD& n, juce::int64 timeoutMs)
    {
        HANDLE events[] { o.hEvent, process };
        const auto deadline = (juce::int64) GetTickCount64() + timeoutMs;
        for (;;)
        {
            const auto left = juce::jmax ((juce::int64) 0, deadline - (juce::int64) GetTickCount64());
            const auto r = MsgWaitForMultipleObjectsEx (2, events, (DWORD) left, QS_SENDMESSAGE, 0);
            if (r == WAIT_OBJECT_0) return GetOverlappedResult (pipe, &o, &n, FALSE) != 0;
            if (r == WAIT_OBJECT_0 + 2 && left > 0)
            {
                MSG m;
                PeekMessageW (&m, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
                continue;
            }
            CancelIoEx (pipe, &o);
            GetOverlappedResult (pipe, &o, &n, TRUE);
            return false;
        }
    }

    bool transfer (bool write, void* data, size_t size, juce::int64 deadline)
    {
        for (auto* d = static_cast<char*> (data); size > 0;)
        {
            OVERLAPPED o {};
            o.hEvent = ioEvent;
            ResetEvent (ioEvent);
            const auto part = (DWORD) juce::jmin (size, (size_t) 1 << 20);
            DWORD n = 0;
            const auto done = write ? WriteFile (pipe, d, part, nullptr, &o) : ReadFile (pipe, d, part, nullptr, &o);
            if (! done && GetLastError() != ERROR_IO_PENDING) return false;
            if (! finish (o, n, deadline - (juce::int64) GetTickCount64()) || n == 0) return false;
            d += n;
            size -= n;
        }
        return true;
    }

    // Windows closes the helpers when RiffForge ends, however that happens. (Programs a plugin starts itself aren't part of it.)
    static HANDLE helperJob()
    {
        static HANDLE job = []
        {
            auto j = CreateJobObjectW (nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
            info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
            if (j != nullptr) SetInformationJobObject (j, JobObjectExtendedLimitInformation, &info, sizeof (info));
            return j;
        }();
        return job;
    }

    HANDLE map = nullptr, requestEvent = nullptr, replyEvent = nullptr, ioEvent = nullptr, pipe = INVALID_HANDLE_VALUE, process = nullptr;
    std::atomic<bool> failed { false };
    juce::CriticalSection callLock;
    bool busy = false;
    juce::uint32 asked = 0;
};

// ------------------------------------------------------------------ the plugin, as RiffForge sees it
class Instance final : public juce::AudioPluginInstance, private juce::Timer
{
    struct Parameter final : HostedParameter
    {
        Parameter (Instance& o, int i, juce::String n, juce::String l, float def, bool a)
            : owner (o), index (i), name (std::move (n)), label (std::move (l)), defaultValue (def), automatable (a) {}
        Param& slot() const { return owner.client->shared->params[index]; }
        float getValue() const override { return slot().value.load (std::memory_order_relaxed); }
        void setValue (float v) override
        {
            slot().value.store (v);
            slot().fromApp.fetch_add (1, std::memory_order_release);
            owner.client->shared->paramsFromApp.fetch_add (1, std::memory_order_release);
        }
        float getDefaultValue() const override { return defaultValue; }
        juce::String getName (int max) const override { return name.substring (0, max); }
        juce::String getLabel() const override { return label; }
        float getValueForText (const juce::String& t) const override { return t.getFloatValue(); }
        juce::String getCurrentValueAsText() const override
        {
            juce::MemoryBlock args, answer;
            juce::MemoryOutputStream (args, false).writeInt (index);
            if (! owner.client->call (cmdParamText, args, answer)) return {};
            return juce::MemoryInputStream (answer, false).readString();
        }
        juce::String getText (float v, int max) const override
        {   // a VST2 plugin only describes the value it has now
            return juce::exactlyEqual (v, getValue()) ? getCurrentValueAsText().substring (0, max) : juce::String (v, 2);
        }
        bool isAutomatable() const override { return automatable; }
        juce::String getParameterID() const override { return juce::String (index); }

        Instance& owner;
        const int index;
        const juce::String name, label;
        const float defaultValue;
        const bool automatable;
        juce::uint32 seen = 0;
    };

    struct Info
    {
        juce::String name;
        juce::Array<int> buses[2];      // channels of each output, and of each input
        bool editor = false, midiIn = false, midiOut = false;
        double tail = 0.0;
    };

    static BusesProperties makeBuses (const Info& info)
    {
        BusesProperties p;
        for (const bool input : { true, false })
        {
            int i = 0;
            for (const int channels : info.buses[input ? 1 : 0])
                p.addBus (input, (input ? "Input " : "Output ") + juce::String (++i), juce::AudioChannelSet::canonicalChannelSet (juce::jmax (1, channels)), channels > 0);
        }
        return p;
    }

    Instance (std::unique_ptr<Client> c, const juce::PluginDescription& d, const Info& i)
        : AudioPluginInstance (makeBuses (i)), client (std::move (c)), desc (d), info (i)
    {
        midiOut.ensureSize (midiBytes);
    }

public:
    static std::unique_ptr<Instance> create (const juce::PluginDescription& d, double sr, int block, juce::String& error)
    {
        const auto file = juce::File::createFileWithoutCheckingPath (d.fileOrIdentifier);
        if (! file.existsAsFile()) { error = "Couldn't find " + d.fileOrIdentifier; return {}; }
        const auto dll = inspectDll (file);
        if (! dll.isPlugin) { error = file.getFileName() + " isn't a Legacy VST plugin"; return {}; }
        const auto exe = helper (dll.is64Bit);
        if (! exe.existsAsFile())
        {
            error = dll.is64Bit ? "Legacy VST plugins need " + exe.getFileName() + " next to RiffForge"
                                : d.name + " is a 32-bit plugin: it needs " + exe.getFileName() + " next to RiffForge";
            return {};
        }
        auto client = std::make_unique<Client>();
        if (! client->launch (exe)) { error = "Couldn't start " + exe.getFileName(); return {}; }

        juce::MemoryBlock args, answer;
        {
            juce::MemoryOutputStream out (args, false);
            out.writeString (d.createXml()->toString());
            out.writeDouble (sr);
            out.writeInt (block);
        }
        // Big instruments, and plugins asking for a licence, take their time.
        const bool ok = client->call (cmdLoad, args, answer, 180000);
        juce::MemoryInputStream in (answer, false);
        if (! ok)
        {
            error = "Couldn't load " + d.name + ": " + (answer.isEmpty() ? juce::String ("it stopped working") : in.readString());
            return {};
        }
        Info info;
        info.name = in.readString();
        for (const bool input : { true, false })
            for (int b = juce::jlimit (0, maxChannels, in.readInt()); --b >= 0;) info.buses[input ? 1 : 0].add (juce::jlimit (0, maxChannels, in.readInt()));
        info.editor = in.readBool();
        info.midiIn = in.readBool();
        info.midiOut = in.readBool();
        info.tail = in.readDouble();

        std::unique_ptr<Instance> p (new Instance (std::move (client), d, info));
        const int n = juce::jlimit (0, maxParams, in.readInt());
        for (int i = 0; i < n; ++i)
        {
            const auto name = in.readString();
            const auto label = in.readString();
            const auto def = in.readFloat();
            const auto automatable = in.readBool();
            auto param = std::make_unique<Parameter> (*p, i, name, label, def, automatable);
            param->seen = param->slot().fromHost.load();
            p->addHostedParameter (std::move (param));
        }
        p->seenFromHost = p->client->shared->paramsFromHost.load();
        p->setLatencySamples (p->client->shared->latency.load());
        p->setRateAndBufferSizeDetails (sr, block);
        p->startTimerHz (20);
        return p;
    }

    ~Instance() override { stopTimer(); }

    void fillInPluginDescription (juce::PluginDescription& d) const override { d = desc; }
    const juce::String getName() const override { return info.name; }
    bool acceptsMidi() const override { return info.midiIn; }
    bool producesMidi() const override { return info.midiOut; }
    double getTailLengthSeconds() const override { return info.tail; }
    int getNumPrograms() override { return 1; }             // presets are in the plugin's own window
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        for (const bool input : { true, false })
        {
            const auto& wanted = info.buses[input ? 1 : 0];
            const auto& sets = input ? l.inputBuses : l.outputBuses;
            if (sets.size() != wanted.size()) return false;
            for (int i = 0; i < sets.size(); ++i) if (sets.getReference (i).size() != wanted[i]) return false;
        }
        return true;
    }

    void prepareToPlay (double sr, int block) override
    {
        juce::MemoryBlock args, answer;
        {
            juce::MemoryOutputStream out (args, false);
            out.writeDouble (sr);
            out.writeInt (juce::jmin (maxBlock, block));
            out.writeBool (isNonRealtime());
        }
        if (client->call (cmdPrepare, args, answer)) setLatencySamples (client->shared->latency.load());
    }
    void releaseResources() override { juce::MemoryBlock answer; client->call (cmdRelease, {}, answer); }
    void reset() override { client->shared->resets.fetch_add (1); }        // (done before the next block)

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        auto& s = *client->shared;
        const int chans = juce::jmin (maxChannels, buffer.getNumChannels()), total = buffer.getNumSamples();
        // (a side chain nobody feeds is silent: Guitar Rig has four inputs, for example)
        const int needed = juce::jmin (maxChannels, juce::jmax (chans, getTotalNumInputChannels(), getTotalNumOutputChannels()));
        const bool offline = isNonRealtime();
        midiOut.clear();
        for (int at = 0; at < total; at += maxBlock)
        {
            const int n = juce::jmin (maxBlock, total - at);
            bool ok = client->isReady();
            if (ok)
            {
                for (int c = 0; c < chans; ++c) std::memcpy (s.audio[c], buffer.getReadPointer (c, at), sizeof (float) * (size_t) n);
                for (int c = chans; c < needed; ++c) std::memset (s.audio[c], 0, sizeof (float) * (size_t) n);
                s.midiInBytes = writeMidi (midi, s.midiIn, at, n);
                s.numSamples = n;
                s.numChannels = needed;
                s.nonRealtime = offline ? 1 : 0;
                writePosition (s, at);
                ok = client->play (offline);
            }
            if (ok)
            {
                for (int c = 0; c < chans; ++c) std::memcpy (buffer.getWritePointer (c, at), s.audio[c], sizeof (float) * (size_t) n);
                readMidi (s.midiOut, s.midiOutBytes, midiOut, at, n);
            }
            else if (getTotalNumInputChannels() == 0) buffer.clear (at, n);
            // (an effect that stopped working lets the guitar through as it came in)
        }
        midi.swapWith (midiOut);
    }
    using juce::AudioPluginInstance::processBlock;

    void getStateInformation (juce::MemoryBlock& mb) override
    {
        if (client->call (cmdGetState, {}, mb)) lastState = mb;
        else mb = lastState;            // it crashed: saving the song keeps the settings from before
    }
    void setStateInformation (const void* data, int size) override
    {
        if (data == nullptr || size <= 0) return;
        lastState = juce::MemoryBlock (data, (size_t) size);
        juce::MemoryBlock answer;
        client->call (cmdSetState, lastState, answer);
    }

    bool hasEditor() const override { return info.editor; }
    juce::AudioProcessorEditor* createEditor() override;

    std::unique_ptr<Client> client;

private:
    void writePosition (Shared& s, int offset)
    {
        s.positionFlags = 0;
        auto* head = getPlayHead();
        const auto p = head != nullptr ? head->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
        if (! p.hasValue()) return;
        juce::int32 f = (p->getIsPlaying() ? isPlaying : 0) | (p->getIsRecording() ? isRecording : 0);
        const double later = p->getIsPlaying() && getSampleRate() > 0 ? offset / getSampleRate() : 0.0;
        if (auto v = p->getBpm()) { s.bpm = *v; f |= hasBpm; }
        if (auto v = p->getPpqPosition()) { s.ppq = *v + later * p->getBpm().orFallback (0.0) / 60.0; f |= hasPpq; }
        if (auto v = p->getPpqPositionOfLastBarStart()) { s.barPpq = *v; f |= hasBar; }
        if (auto v = p->getTimeInSeconds()) { s.seconds = *v + later; f |= hasSeconds; }
        if (auto v = p->getTimeInSamples()) { s.samplePosition = *v + (later > 0.0 ? offset : 0); f |= hasSamples; }
        if (auto v = p->getTimeSignature()) { s.timeSigNumerator = v->numerator; s.timeSigDenominator = v->denominator; f |= hasTimeSig; }
        s.positionFlags = f;
    }

    void timerCallback() override
    {
        auto& s = *client->shared;
        if (const int l = s.latency.load(); l != getLatencySamples()) setLatencySamples (l);
        const auto now = s.paramsFromHost.load (std::memory_order_acquire);
        if (now == seenFromHost) return;
        seenFromHost = now;
        for (auto* p : getParameters())
        {
            auto* param = static_cast<Parameter*> (p);
            const auto n = param->slot().fromHost.load();
            if (n == param->seen) continue;
            param->seen = n;
            param->sendValueChangedMessageToListeners (param->getValue());
        }
    }

    const juce::PluginDescription desc;
    const Info info;
    juce::MidiBuffer midiOut;
    juce::MemoryBlock lastState;
    juce::uint32 seenFromHost = 0;
};

// ------------------------------------------------------------------ the plugin's window
// A plain window of ours inside the editor, which the helper puts the plugin's window into.
class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Instance& i) : AudioProcessorEditor (i), instance (i)
    {
        setOpaque (true);
        addAndMakeVisible (view);
        window = CreateWindowExW (0, windowClass(), L"", WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 400, 300,
                                  nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        juce::MemoryBlock args, answer;
        juce::MemoryOutputStream (args, false).writeInt64 ((juce::int64) (juce::pointer_sized_int) window);
        opened = window != nullptr && instance.client->call (cmdOpenEditor, args, answer);
        setSize (400, 300);
        fit();
        if (window != nullptr) view.setHWND (window);
        startTimerHz (30);
    }
    ~Editor() override
    {
        stopTimer();
        juce::MemoryBlock answer;
        if (opened) instance.client->call (cmdCloseEditor, {}, answer);      // first: our window takes everything in it along
        view.setHWND (nullptr);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        if (view.isVisible()) return;           // (the plugin's own window covers this)
        g.setColour (juce::Colours::white);
        g.drawFittedText (opened ? "This plugin stopped working. Remove it and add it again to go on." : "This plugin's window couldn't be opened.",
                          getLocalBounds().reduced (20), juce::Justification::centred, 4);
    }
    void resized() override { view.setBounds (getLocalBounds()); }

private:
    void timerCallback() override
    {
        fit();
        if ((! opened || ! instance.client->isAlive()) && view.isVisible()) { view.setVisible (false); repaint(); }
    }
    void fit()
    {
        const auto& s = *instance.client->shared;
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const double scale = getPeer() != nullptr ? getPeer()->getPlatformScaleFactor() : display != nullptr ? display->scale : 1.0;
        const int w = juce::roundToInt (s.editorWidth.load() / scale), h = juce::roundToInt (s.editorHeight.load() / scale);
        if (opened && w > 0 && h > 0 && (w != getWidth() || h != getHeight())) setSize (w, h);
    }
    static const wchar_t* windowClass()
    {
        static const auto* name = []
        {
            WNDCLASSW c {};
            c.lpfnWndProc = DefWindowProcW;
            c.hInstance = GetModuleHandleW (nullptr);
            c.lpszClassName = L"RiffForgeVstView";
            RegisterClassW (&c);
            return L"RiffForgeVstView";
        }();
        return name;
    }

    Instance& instance;
    juce::HWNDComponent view;
    HWND window = nullptr;
    bool opened = false;
};

juce::AudioProcessorEditor* Instance::createEditor() { return new Editor (*this); }

// ------------------------------------------------------------------ the format
class Format final : public juce::AudioPluginFormat
{
public:
    juce::String getName() const override { return "VST"; }
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return juce::File::createFileWithoutCheckingPath (f).getFileNameWithoutExtension(); }
    bool doesPluginStillExist (const juce::PluginDescription& d) override { return juce::File::createFileWithoutCheckingPath (d.fileOrIdentifier).exists(); }
    bool pluginNeedsRescanning (const juce::PluginDescription& d) override
    {
        return juce::File::createFileWithoutCheckingPath (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime;
    }
    // (A plugin whose helper program is missing counts too, so that loading it says what's missing: JUCE would
    // only say "No compatible plug-in format exists for this plug-in". Scanning asks canRun.)
    bool fileMightContainThisPluginType (const juce::String& f) override
    {
        return f.endsWithIgnoreCase (".dll") && juce::File::isAbsolutePath (f) && inspectDll (juce::File (f)).isPlugin;
    }
    // ...and its helper program, the 64-bit or the 32-bit one, is next to RiffForge
    bool canRun (const juce::String& f)
    {
        if (! fileMightContainThisPluginType (f)) return false;
        return helper (inspectDll (juce::File (f)).is64Bit).existsAsFile();
    }

    juce::FileSearchPath getDefaultLocationsToSearch() override
    {
        juce::FileSearchPath paths;
        auto add = [&paths] (const juce::String& f) { if (juce::File::isAbsolutePath (f) && juce::File (f).isDirectory()) paths.addIfNotAlreadyThere (juce::File (f)); };
        auto addProgramFiles = [&add] (const juce::String& root)
        {
            if (root.isEmpty()) return;
            for (auto* sub : { "\\VstPlugins", "\\Steinberg\\VstPlugins", "\\Common Files\\VST2", "\\Common Files\\Steinberg\\VST2" }) add (root + sub);
        };
        const juce::String key ("HKEY_LOCAL_MACHINE\\Software\\VST\\VSTPluginsPath");
        if (helper (true).existsAsFile())
        {
            add (juce::WindowsRegistry::getValue (key, {}, juce::WindowsRegistry::WoW64_64bit));
            addProgramFiles (juce::SystemStats::getEnvironmentVariable ("ProgramW6432", juce::SystemStats::getEnvironmentVariable ("ProgramFiles", {})));
        }
        if (helper (false).existsAsFile())
        {
            add (juce::WindowsRegistry::getValue (key, {}, juce::WindowsRegistry::WoW64_32bit));
            addProgramFiles (juce::SystemStats::getEnvironmentVariable ("ProgramFiles(x86)", {}));
        }
        paths.removeRedundantPaths();
        return paths;
    }

    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath& paths, bool recursive, bool) override
    {
        juce::StringArray found;
        for (int i = 0; i < paths.getNumPaths(); ++i)
            for (const auto& f : juce::RangedDirectoryIterator (paths[i], recursive, "*.dll", juce::File::findFiles))
                if (canRun (f.getFile().getFullPathName())) found.addIfNotAlreadyThere (f.getFile().getFullPathName());
        return found;
    }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& results, const juce::String& file) override
    {
        if (! canRun (file)) return;
        juce::ChildProcess scan;
        const auto exe = helper (inspectDll (juce::File (file)).is64Bit).getFullPathName();
        if (! scan.start (juce::StringArray { exe, "--scan", file }, juce::ChildProcess::wantStdOut)) return;
        // a plugin that hangs is stopped a little before the scanner process itself would be (see PluginScanner.cpp)
        juce::WaitableEvent finished;
        std::thread watchdog ([&] { if (! finished.wait (150000)) scan.kill(); });
        const auto text = scan.readAllProcessOutput();
        finished.signal();
        watchdog.join();
        const auto xml = juce::parseXML (text.fromFirstOccurrenceOf (scanStart, false, false).upToLastOccurrenceOf (scanEnd, false, false));
        if (xml == nullptr) return;
        for (auto* e : xml->getChildIterator())
        {
            auto d = std::make_unique<juce::PluginDescription>();
            if (d->loadFromXml (*e)) results.add (std::move (d));
        }
    }

private:
    void createPluginInstance (const juce::PluginDescription& d, double sr, int block, PluginCreationCallback done) override
    {
        juce::String error;
        auto p = Instance::create (d, sr, block, error);
        done (std::move (p), error);
    }
};

void addFormats (juce::AudioPluginFormatManager& m)
{
    m.addDefaultFormats();
    if (isAvailable()) m.addFormat (new Format());
}
}
#endif
