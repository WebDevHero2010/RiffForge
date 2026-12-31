// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include <JuceHeader.h>
#include <atomic>

// A few real-time threads that share a batch of jobs with the audio thread: the lanes' FX and plugins. Lanes
// don't depend on each other, so a riff with plugins on several lanes then takes about as long as its slowest
// lane, not all of them added up (on the audio thread alone, LOAD could reach 100% while the computer was mostly
// idle). The audio thread takes jobs too, and nothing here allocates once the threads run.
class LaneWorkers
{
public:
    // Tried on Windows only so far. Elsewhere the engine doesn't start any, and lanes play one after another as before.
   #if JUCE_WINDOWS
    static constexpr bool available = true;
   #else
    static constexpr bool available = false;
   #endif
    static constexpr int maxThreads = 7;
    // A core each, with one left for the audio thread
    static int sensibleNumber() { return juce::jlimit (1, maxThreads, juce::SystemStats::getNumPhysicalCpus() - 1); }

    explicit LaneWorkers (int numThreads)
    {
        for (int i = 0; i < juce::jlimit (1, maxThreads, numThreads); ++i) threads.add (new Worker (*this, i + 1));
        for (auto* t : threads)
            if (! t->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9))) t->startThread (juce::Thread::Priority::highest);
    }
    ~LaneWorkers()
    {
        for (auto* t : threads) t->signalThreadShouldExit();
        for (auto* t : threads) t->wake.signal();
        for (auto* t : threads) t->stopThread (2000);
    }
    int numThreads() const { return threads.size(); }

    // Calls job (index, thread) once for every index in 0 .. n - 1, on the workers and on this thread, and returns
    // when all of them are done. thread: 0 for the caller, 1 .. numThreads() for a worker (for scratch buffers).
    // For the audio thread, one batch at a time.
    template <typename Job>
    void run (int n, Job& job)
    {
        if (n <= 0) return;
        context = &job;
        call = [] (void* c, int index, int thread) { (*static_cast<Job*> (c)) (index, thread); };
        remaining.store (n, std::memory_order_relaxed);
        todo.store (n, std::memory_order_release);          // (from here on the workers may take jobs)
        for (int i = 0; i < juce::jmin (n - 1, threads.size()); ++i) threads.getUnchecked (i)->wake.signal();
        take (0);
        while (remaining.load (std::memory_order_acquire) > 0) done.wait (1);   // (a worker is still on its job)
    }

private:
    void take (int thread)
    {
        for (;;)
        {
            int left = todo.load (std::memory_order_acquire);
            while (left > 0 && ! todo.compare_exchange_weak (left, left - 1, std::memory_order_acq_rel)) {}
            if (left <= 0) return;
            call (context, left - 1, thread);
            if (remaining.fetch_sub (1, std::memory_order_acq_rel) == 1 && thread != 0) done.signal();
        }
    }

    struct Worker : juce::Thread
    {
        Worker (LaneWorkers& o, int i) : juce::Thread ("RiffForge lane " + juce::String (i)), owner (o), index (i) {}
        void run() override
        {
            juce::ScopedNoDenormals noDenormals;
            while (! threadShouldExit())
            {
                wake.wait (-1);
                if (! threadShouldExit()) owner.take (index);
            }
        }
        LaneWorkers& owner;
        const int index;
        juce::WaitableEvent wake;
    };

    juce::OwnedArray<Worker> threads;
    std::atomic<int> todo { 0 }, remaining { 0 };            // jobs nobody has taken yet, and jobs that aren't finished
    void* context = nullptr;
    void (*call) (void*, int, int) = nullptr;
    juce::WaitableEvent done;
};
