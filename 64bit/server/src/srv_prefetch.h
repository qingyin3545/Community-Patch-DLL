// srv_prefetch.h - read the server's own modules into memory at start, in large reads, before their code first runs
// (ticket 0922, step 2 item 2). Written 2026-11-29 for this repository (GPL-3.0-or-later).
//
// Why: the first launch after an install executes freshly written code of server.exe and the DLLs through page faults
// on the disk the patch is installed on; with that disk busy one frame took 48 s and the composite ended the game
// (research/05-graphics-composition/renderer-in-server-design.md 3.2.3). One PrefetchVirtualMemory call per module image
// (its SizeOfImage range) turns thousands of small random reads into a few large ones, ahead of the code's first use. The
// pages go to the standby list (not the working set): the later faults are soft. This is the complement of the busy
// watch (srv_frame_jobs.h BusyWatch), not a replacement: it does not cover the game's own files or a slow disk later.
//
// The modules: server.exe (at once) and, as they load (LdrRegisterDllNotification), lua51_x64.dll,
// CvLocalization_x64.dll, CvGameDatabase_x64.dll, CvGameCore_Expansion2_x64.dll and any extra base name given (the
// configured DLL's, when its name differs). A thread of its own at THREAD_PRIORITY_LOWEST (CPU); its reads keep the
// normal I/O priority (background mode would make them very low, and a busy disk, the case this exists for, would starve
// them). Each module's time goes to server.log: "prefetch: <name> <MB> MB in <ms> ms".
#pragma once
#include <string>
#include <vector>

// The thread's log lines (one line, no newline; called on the prefetch thread: server.exe passes SrvLog's queue).
typedef void (*SrvPrefetchLog)(const char* line);
// Starts the thread (once per process; a second call does nothing). extraNames: more module base names (ASCII). False
// (why) when nothing could be started (no PrefetchVirtualMemory on this Windows, no thread): the server runs as before.
bool SrvPrefetchStart(const std::vector<std::string>& extraNames, SrvPrefetchLog log, std::string& why);
// Waits up to ms until the thread has prefetched every listed module loaded so far (the evidence harness). The thread
// itself waits for the modules not loaded yet for up to 600 s from its start, then logs what never came and ends.
bool SrvPrefetchWaitIdle(unsigned long ms);
// One line: the modules prefetched so far, their sizes and times (for the final report).
std::string SrvPrefetchSummary();
