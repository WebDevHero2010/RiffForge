// RiffForge - a riff-based guitar recorder
// Copyright (C) 2026 Marcus Elliott
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

// Windows 11 (and 10, on laptops especially) slows programs that aren't in the foreground ("power
// throttling" / efficiency mode): their threads move to slower cores and their timers get coarser.
// Playback dragged ("slow-mo") whenever another window was in front. Audio programs opt out, and so
// does RiffForge, at start-up. Returns whether Windows took it (always true elsewhere: nothing to do).
//
// raiseAudioThread: called from the audio callback; once per thread, it puts the thread in Windows'
// "Pro Audio" scheduling class (MMCSS) and out of power throttling. JUCE does this for its Windows
// Audio threads, but an ASIO driver calls back on its own thread, which Windows otherwise treats like
// any other: on hybrid processors it could land on an efficiency core, with crackles and slow-mo.
// audioThreadRaised: 1 once done, -1 if Windows refused, 0 not yet (for the diagnostic log).
#if defined (_WIN32)
bool keepFullSpeedInBackground();
void raiseAudioThread() noexcept;
int audioThreadRaised() noexcept;
#else
inline bool keepFullSpeedInBackground() { return true; }
inline void raiseAudioThread() noexcept {}
inline int audioThreadRaised() noexcept { return 1; }
#endif
